#!/bin/sh
# Corpus du compilateur complet. Usage : run_compiler_tests.sh <tomc> [--update]
#   RUN    : « tomc run » ; stdout, stderr et code de sortie comparés à <cas>.expected ;
#            entrée standard <cas>.stdin et arguments <cas>.args (un par ligne) facultatifs ;
#            TOM_SEED=1 pour un hasard reproductible (OD-067)
#   REJECT : « tomc check » ; diagnostics et code de sortie (1) comparés à <cas>.expected
# Vérifie aussi les tests du kit : A001-A003 (code 0), R001 (TOM-MUT-001), R002 (TOM-TYPE-002).
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
UPDATE=${2:-}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)
cd "$ROOT/tests/compiler" || exit 2
for src in [XK]*.tom; do
    id=${src%.tom}
    mode=$(awk -v f="$src" '$1=="file" && $3=="\""f"\"" {getline; print $3}' manifest.toml | tr -d '"')
    if [ "$mode" = "RUN" ]; then
        set --
        if [ -f "$id.args" ]; then
            while IFS= read -r line; do set -- "$@" "$line"; done < "$id.args"
        fi
        input=/dev/null
        [ -f "$id.stdin" ] && input="$id.stdin"
        TOM_SEED=1 "$TOMC" run "$src" -- "$@" < "$input" > "$TMP/out" 2> "$TMP/err"; code=$?
    else
        "$TOMC" check "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
    fi
    { echo "--- stdout"; cat "$TMP/out"; echo "--- stderr"; cat "$TMP/err"; echo "--- exit $code"; } > "$TMP/got"
    if [ "$UPDATE" = "--update" ]; then cp "$TMP/got" "$id.expected"; fi
    if [ "$mode" = "REJECT" ] && [ "$code" -ne 1 ]; then
        fail=$((fail + 1)); echo "FAIL $id : code $code, 1 attendu"; continue
    fi
    if cmp -s "$TMP/got" "$id.expected"; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL $id"; diff "$id.expected" "$TMP/got" | head -20; fi
done
cd "$ROOT" || exit 2
for src in tests/accept/*.tom; do
    if "$TOMC" run "$src" > /dev/null 2>&1; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL kit $src (code de sortie non nul)"; fi
done
check_reject() {
    out=$("$TOMC" check "$1" 2>&1); code=$?
    if [ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "$2"; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL kit $1 : $2 attendu"; fi
}
check_reject tests/reject/R001_immutable.tom TOM-MUT-001
check_reject tests/reject/R002_condition.tom TOM-TYPE-002
for ex in examples/*/main.tom; do
    dir=$(dirname "$ex")
    set --
    if [ -f "$dir/args.txt" ]; then
        while IFS= read -r line; do set -- "$@" "$line"; done < "$dir/args.txt"
    fi
    input=/dev/null
    [ -f "$dir/stdin.txt" ] && input="$dir/stdin.txt"
    if TOM_SEED=1 "$TOMC" run "$ex" -- "$@" < "$input" > /dev/null 2>&1; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL exemple $ex"; fi
done
joueur_out=$(python3 scripts/joueur_allumettes.py "$TOMC" --parties 20 2>&1)
joueur_code=$?
if [ "$joueur_code" -eq 0 ]; then pass=$((pass + 1))
else fail=$((fail + 1)); echo "FAIL joueur automatique (allumettes) : $joueur_out"; fi
rm -rf "$TMP"
echo "compilateur : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
