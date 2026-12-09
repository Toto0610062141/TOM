#!/bin/sh
# Corpus multi-fichiers du jalon 0.5 (plan docs/milestones/0.5-plan-tests.md §4).
# Usage : run_module_tests.sh <tomc>
# Chaque cas est un répertoire tests/compiler/M<NNN>_<nom>/ contenant :
#   main.tom (+ les autres fichiers du programme), un fichier « mode »
#   (RUN ou REJECT), un fichier « expected » au même format que le corpus
#   principal (--- stdout / --- stderr / --- exit N), et facultativement
#   « args » (un argument par ligne) et « stdin ».
#   RUN    : « tomc run main.tom » depuis le répertoire du cas ;
#   REJECT : « tomc check main.tom », code 1 exigé.
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)
cd "$ROOT/tests/compiler" || exit 2
for dir in M[0-9]*; do
    [ -d "$dir" ] || continue
    mode=$(cat "$dir/mode")
    (
        cd "$dir" || exit 2
        set --
        if [ -f args ]; then
            while IFS= read -r line; do set -- "$@" "$line"; done < args
        fi
        input=/dev/null
        [ -f stdin ] && input=stdin
        if [ "$mode" = "RUN" ]; then
            TOM_SEED=1 "$TOMC" run main.tom -- "$@" < "$input" > "$TMP/out" 2> "$TMP/err"
        else
            "$TOMC" check main.tom < "$input" > "$TMP/out" 2> "$TMP/err"
        fi
        echo $? > "$TMP/code"
    )
    code=$(cat "$TMP/code")
    { echo "--- stdout"; cat "$TMP/out"; echo "--- stderr"; cat "$TMP/err"; echo "--- exit $code"; } > "$TMP/got"
    if [ "$mode" = "REJECT" ] && [ "$code" -ne 1 ]; then
        fail=$((fail + 1)); echo "FAIL $dir : code $code, 1 attendu"; continue
    fi
    if cmp -s "$TMP/got" "$dir/expected"; then pass=$((pass + 1))
    else fail=$((fail + 1)); echo "FAIL $dir"; diff "$dir/expected" "$TMP/got" | head -20; fi
done
rm -rf "$TMP"
echo "modules : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
