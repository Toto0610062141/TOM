#!/bin/sh
# Vérification de « tomc test » (jalon 0.5, OD-070, spec/cli.toml).
# Usage : check_tomc_test.sh <tomc>
# 1. Le projet tests/projet passe entièrement (code 0, lignes PASS et
#    résumé comparés exactement).
# 2. Un fichier de test donné directement est accepté.
# 3. Une copie du projet avec un test faux échoue (code 1, ligne FAIL).
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)

# 1. Projet complet.
expected="$ROOT/tests/projet/expected.txt"
( cd "$ROOT" && "$TOMC" test tests/projet > "$TMP/out1" 2> "$TMP/err1" ); code=$?
if [ "$code" -eq 0 ] && cmp -s "$TMP/out1" "$expected" && [ ! -s "$TMP/err1" ]; then
    pass=$((pass + 1))
else
    fail=$((fail + 1)); echo "FAIL tomc test (projet) : code $code"; diff "$expected" "$TMP/out1" | head -20; cat "$TMP/err1"
fi

# 2. Fichier de test direct.
( cd "$ROOT" && "$TOMC" test tests/projet/tests/tests_util.tom > "$TMP/out2" 2> "$TMP/err2" ); code=$?
if [ "$code" -eq 0 ] && grep -q '^tests : ' "$TMP/out2"; then
    pass=$((pass + 1))
else
    fail=$((fail + 1)); echo "FAIL tomc test (fichier) : code $code"; cat "$TMP/out2" "$TMP/err2"
fi

# 3. Projet avec un test faux : code 1 et ligne FAIL.
cp -r "$ROOT/tests/projet" "$TMP/projet"
cat > "$TMP/projet/tests/tests_faux.tom" <<'EOF'
pub def test_faux() -> Bool:
    return 1 == 2
EOF
( cd "$ROOT" && "$TOMC" test "$TMP/projet" > "$TMP/out3" 2> "$TMP/err3" ); code=$?
if [ "$code" -eq 1 ] && grep -q '^FAIL tests_faux::test_faux$' "$TMP/out3"; then
    pass=$((pass + 1))
else
    fail=$((fail + 1)); echo "FAIL tomc test (échec attendu) : code $code"; cat "$TMP/out3" "$TMP/err3"
fi

rm -rf "$TMP"
echo "tomc test : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
