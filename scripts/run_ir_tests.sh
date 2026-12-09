#!/bin/sh
# Corpus de conformité du format TOM-IR (0.6, OD-077, spec/ir.md). Usage : run_ir_tests.sh <tomc> [--update]
#   IR        : « tomc ir <fichier> » ; code 0 ; stdout comparée octet pour octet à <cas>.expected
#   Stabilité : « tomc ir » émis deux fois sur chaque programme d'exemple (examples/*/main.tom) ;
#               les deux sorties doivent être identiques octet pour octet, code 0
#   Rejet     : « tomc ir » sur le noyau SYBIL (examples/sybil-kernel, placeholder sans main,
#               déjà rejeté par « tomc check » avec TOM-NAME-004) et sur un cas sans main du
#               corpus compilateur : code 1 et stdout vide ; sans argument : code 2 (usage)
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
UPDATE=${2:-}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)
cd "$ROOT/tests/ir" || exit 2
for src in I*.tom; do
    id=${src%.tom}
    "$TOMC" ir "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
    if [ "$code" -ne 0 ]; then fail=$((fail + 1)); echo "FAIL $id : code $code, 0 attendu"; continue; fi
    if [ "$UPDATE" = "--update" ]; then cp "$TMP/out" "$id.expected"; fi
    if cmp -s "$TMP/out" "$id.expected"; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL $id"; diff "$id.expected" "$TMP/out" | head -20; fi
done
# Stabilité et succès sur les exemples (programmes complets).
for d in "$ROOT"/examples/*/; do
    [ -f "$d/main.tom" ] || continue
    name=$(basename "$d")
    "$TOMC" ir "$d" > "$TMP/ex1" 2> "$TMP/err"; code=$?
    if [ "$code" -ne 0 ]; then fail=$((fail + 1)); echo "FAIL exemple $name : code $code, 0 attendu"; continue; fi
    "$TOMC" ir "$d" > "$TMP/ex2" 2> /dev/null
    if cmp -s "$TMP/ex1" "$TMP/ex2"; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL exemple $name : émissions différentes"; fi
done
# Rejets cohérents avec « tomc check ».
"$TOMC" ir "$ROOT/examples/sybil-kernel/bitboard.tom" > "$TMP/out" 2> /dev/null; code=$?
if [ "$code" -eq 1 ] && [ ! -s "$TMP/out" ]; then pass=$((pass + 1))
else fail=$((fail + 1)); echo "FAIL rejet sybil-kernel : code $code, 1 attendu et stdout vide"; fi
"$TOMC" ir "$ROOT/tests/compiler/K005_no_main.tom" > "$TMP/out" 2> /dev/null; code=$?
if [ "$code" -eq 1 ] && [ ! -s "$TMP/out" ]; then pass=$((pass + 1))
else fail=$((fail + 1)); echo "FAIL rejet K005 : code $code, 1 attendu et stdout vide"; fi
"$TOMC" ir > "$TMP/out" 2> /dev/null; code=$?
if [ "$code" -eq 2 ]; then pass=$((pass + 1))
else fail=$((fail + 1)); echo "FAIL usage : code $code, 2 attendu"; fi
rm -rf "$TMP"
echo "ir : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
