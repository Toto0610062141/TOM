#!/bin/sh
# Contrôles d'outillage (audit 2026-12-09). Usage : check_tooling.sh <tomc>
#   1. Le C produit compile sans avertissement avec gcc/clang en mode strict
#      (AUD-BACK-005). Exclus : fonctions et variables inutilisées (le runtime
#      est un en-tête de fonctions statiques ; une variable TOM inutilisée
#      reste inutilisée en C) et récursion infinie voulue (X025).
#   2. Reproductibilité (AUD-BACK-004) : même C, même binaire, binaire
#      indépendant du nom passé à --emit-c.
#   3. Pas de shell (AUD-BACK-003) : chemins avec espace et apostrophe,
#      TOM_CC avec options, arguments de programme transmis tels quels.
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CC=${CC:-cc}
pass=0; fail=0
ok() { pass=$((pass + 1)); }
ko() { fail=$((fail + 1)); echo "FAIL $*"; }
TMP=$(mktemp -d)
cd "$ROOT" || exit 2
STRICT="-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
-Wno-unused-function -Wno-unused-variable -Wno-infinite-recursion"

# 1. C produit en mode strict
for f in tests/compiler/X*.tom examples/*/main.tom tests/accept/*.tom; do
    "$TOMC" build "$f" -o "$TMP/x" --emit-c "$TMP/x.c" 2>/dev/null || { ko "build $f"; continue; }
    for cc in gcc clang; do
        command -v "$cc" >/dev/null 2>&1 || continue
        if "$cc" $STRICT -O2 -c "$TMP/x.c" -o "$TMP/x.o" 2>"$TMP/err"; then ok; else
            ko "C strict ($cc) $f"; head -5 "$TMP/err"; fi
    done
done

# 2. Reproductibilité
for f in examples/*/main.tom; do
    "$TOMC" build "$f" -o "$TMP/a1" --emit-c "$TMP/c1.c" 2>/dev/null
    "$TOMC" build "$f" -o "$TMP/a2" --emit-c "$TMP/autre_nom.c" 2>/dev/null
    "$TOMC" build "$f" -o "$TMP/a3" 2>/dev/null
    if cmp -s "$TMP/c1.c" "$TMP/autre_nom.c"; then ok; else ko "C non déterministe $f"; fi
    if cmp -s "$TMP/a1" "$TMP/a2" && cmp -s "$TMP/a1" "$TMP/a3"; then ok; else ko "binaire non reproductible $f"; fi
done

# 3. Sans shell : chemins exotiques, TOM_CC avec options, arguments
mkdir -p "$TMP/dossier avec espace"
cat > "$TMP/dossier avec espace/l'argument.tom" <<'TOM'
def main() -> Int:
    match arg(0):
        Some(texte):
            let _r = stdout_write(texte)
            return 0
        None:
            return 1
TOM
src="$TMP/dossier avec espace/l'argument.tom"
exe="$TMP/dossier avec espace/sortie d'essai"
if TOM_CC="$CC -O0" "$TOMC" build "$src" -o "$exe" 2>/dev/null && [ -x "$exe" ]; then ok; else ko "chemins avec espace et apostrophe / TOM_CC avec options"; fi
out=$("$exe" 'a b' 2>/dev/null)
if [ "$out" = "a b" ]; then ok; else ko "exécutable produit : argument"; fi
out=$("$TOMC" run "$src" -- "x'y; echo pirate" 2>/dev/null)
if [ "$out" = "x'y; echo pirate" ]; then ok; else ko "tomc run : argument transmis tel quel (obtenu : $out)"; fi
if TOM_CC="compilateur-inexistant" "$TOMC" build "$src" -o "$TMP/z" 2>/dev/null; then
    ko "compilateur C absent non signalé"; else
    [ $? -eq 3 ] && ok || ko "compilateur C absent : code de sortie attendu 3"; fi

rm -rf "$TMP"
echo "outillage : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
