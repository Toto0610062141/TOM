#!/bin/sh
# Lance le corpus parser et vérifie le corpus du kit. Usage : run_parser_tests.sh <tomparse>
# Chaque cas : sortie « --format test » (AST + diagnostics) comparée à <cas>.expected,
# code de sortie 0 pour ACCEPT et 1 pour REJECT (tests/parser/manifest.toml).
set -u
TOMPARSE=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
cd "$ROOT/tests/parser" || exit 2
for src in P*.tom; do
    id=${src%.tom}
    mode=$(awk -v f="$src" '$1=="file" && $3=="\""f"\"" {getline; print $3}' manifest.toml | tr -d '"')
    if [ -z "$mode" ]; then fail=$((fail + 1)); echo "FAIL $id : absent du manifest"; continue; fi
    want=0; [ "$mode" = "REJECT" ] && want=1
    out=$("$TOMPARSE" --format test "$src"); code=$?
    if [ "$out" = "$(cat "$id.expected")" ] && [ "$code" -eq "$want" ]; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1)); echo "FAIL $id (mode=$mode, code=$code, attendu=$want)"
        printf '%s\n' "$out" | diff "$id.expected" - | head -20
    fi
done
# Corpus du kit : analysable syntaxiquement (R001/R002 sont rejetés au typage).
cd "$ROOT" || exit 2
for src in tests/accept/*.tom tests/reject/*.tom examples/*/*.tom; do
    if "$TOMPARSE" --format test "$src" > /dev/null; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL corpus $src (diagnostic syntaxique inattendu)"; fi
done
# B001 était BLOCKED en 0.2 : le littéral de tableau est analysé depuis
# la 0.3 (OD-034) et la boucle for aussi ; le programme est donc
# analysable syntaxiquement, mais reste rejeté au typage (Array et for
# non supportés par les passes 3-4 en 0.3) — il reste dans tests/blocked.
if "$TOMPARSE" --format test tests/blocked/B001_list_sum.tom > /dev/null; then
    pass=$((pass + 1))
else
    fail=$((fail + 1)); echo "FAIL corpus B001 : analyse syntaxique attendue en 0.3"
fi
echo "parser : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
