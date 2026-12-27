#!/bin/sh
# Lance le corpus lexer et le corpus du kit. Usage : run_lexer_tests.sh <tomlex>
# Chaque cas : sortie « --format test » comparée à <cas>.expected,
# code de sortie 0 pour ACCEPT et 1 pour REJECT (tests/lexer/manifest.toml).
set -u
TOMLEX=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
cd "$ROOT/tests/lexer" || exit 2
for src in L*.tom; do
    id=${src%.tom}
    mode=$(awk -v f="$src" '$1=="file" && $3=="\""f"\"" {getline; print $3}' manifest.toml | tr -d '"')
    want=0; [ "$mode" = "REJECT" ] && want=1
    out=$("$TOMLEX" --format test "$src"); code=$?
    if [ "$out" = "$(cat "$id.expected")" ] && [ "$code" -eq "$want" ]; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1)); echo "FAIL $id (mode=$mode, code=$code, attendu=$want)"
        printf '%s\n' "$out" | diff "$id.expected" - | head -20
    fi
done
# Corpus du kit : tous les programmes doivent être lexicalement valides
# (les REJECT du kit échouent au typage, pas au lexer).
cd "$ROOT" || exit 2
for src in tests/accept/*.tom tests/reject/*.tom examples/*/*.tom; do
    if "$TOMLEX" --format test "$src" > /dev/null; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL corpus $src (diagnostic lexical inattendu)"; fi
done
# JSON : un flottant qui déborde vers l'infini (1.0e999) doit rester du
# JSON valide (la valeur est émise comme la chaîne "inf", pas le
# littéral inf qui n'existe pas en JSON — fuzz_lexer P2).
inf_dir=$(mktemp -d "${TMPDIR:-/tmp}/tomc-lexer-XXXXXX") || exit 2
inf_tom="$inf_dir/inf.toml"
printf '1.0e999\n' > "$inf_tom"
if "$TOMLEX" --format json "$inf_tom" | python3 -c 'import json,sys; d=json.load(sys.stdin); assert [t.get("value") for t in d["tokens"] if t["kind"]=="FLOAT"]==["inf"]' 2>/dev/null; then pass=$((pass + 1))
else fail=$((fail + 1)); echo "FAIL json infini"; fi
rm -f "$inf_tom"
rmdir "$inf_dir"
echo "lexer : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
