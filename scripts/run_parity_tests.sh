#!/bin/sh
# Parité différentielle C11 / LLVM (jalon 0.6, partie C, OD-078).
#
# Pour chaque programme du corpus, on compile avec les deux backends
# (build --backend c11 et build --backend llvm), on exécute les deux
# binaires dans les mêmes conditions (mêmes arguments, même stdin,
# TOM_SEED=1) et on compare stdout, stderr et code de sortie octet
# pour octet. Tout écart est un FAIL.
#
# Corpus :
#   - examples/*/main.tom : tous les exemples qui compilent, avec
#     leurs args.txt / stdin.txt éventuels (allumettes est donc joué
#     avec ses entrées simulées ; le joueur automatique interactif
#     reste couvert par la suite compilateur, backend C11) ;
#   - tests/parity/*.tom et tests/parity/*/main.tom : corpus dédié
#     (arithmétique et débordements, chaînes, tableaux, Option/Result,
#     enum/struct, génériques, fermetures, opérations fonctionnelles,
#     contrats, erreurs d'exécution, stdlib, arguments, stdin,
#     flottants), avec fichiers <nom>.args / <nom>.stdin éventuels.
#
# Usage : sh scripts/run_parity_tests.sh [chemin-de-tomc]
set -u
TOMC=${1:-build/tomc}
case "$TOMC" in
    /*) ;;
    *) TOMC="$(pwd)/$TOMC" ;;
esac
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

pass=0
fail=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM

# run_case <source> <étiquette>
run_case() {
    src=$1
    label=$2
    dir=$(dirname "$src")
    base=$(basename "$src" .tom)
    set --
    if [ -f "$dir/$base.args" ]; then
        while IFS= read -r line; do set -- "$@" "$line"; done < "$dir/$base.args"
    elif [ -f "$dir/args.txt" ]; then
        while IFS= read -r line; do set -- "$@" "$line"; done < "$dir/args.txt"
    fi
    input=/dev/null
    if [ -f "$dir/$base.stdin" ]; then input="$dir/$base.stdin"
    elif [ -f "$dir/stdin.txt" ]; then input="$dir/stdin.txt"
    fi
    if ! "$TOMC" build "$src" -o "$TMP/exe_c11" > /dev/null 2> "$TMP/build_c11.log"; then
        fail=$((fail + 1)); echo "FAIL parité $label (build C11)"
        sed 's/^/    /' "$TMP/build_c11.log" | head -5
        return
    fi
    if ! "$TOMC" build --backend llvm "$src" -o "$TMP/exe_llvm" > /dev/null 2> "$TMP/build_llvm.log"; then
        fail=$((fail + 1)); echo "FAIL parité $label (build LLVM)"
        sed 's/^/    /' "$TMP/build_llvm.log" | head -5
        return
    fi
    TOM_SEED=1 "$TMP/exe_c11" "$@" < "$input" > "$TMP/out_c11" 2> "$TMP/err_c11"
    code_c11=$?
    TOM_SEED=1 "$TMP/exe_llvm" "$@" < "$input" > "$TMP/out_llvm" 2> "$TMP/err_llvm"
    code_llvm=$?
    if [ "$code_c11" -eq "$code_llvm" ] \
        && cmp -s "$TMP/out_c11" "$TMP/out_llvm" \
        && cmp -s "$TMP/err_c11" "$TMP/err_llvm"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        echo "FAIL parité $label (codes $code_c11/$code_llvm)"
        diff "$TMP/out_c11" "$TMP/out_llvm" | head -6 | sed 's/^/    stdout: /'
        diff "$TMP/err_c11" "$TMP/err_llvm" | head -6 | sed 's/^/    stderr: /'
    fi
}

for ex in examples/*/main.tom; do
    run_case "$ex" "exemple $ex"
done
for p in tests/parity/*.tom tests/parity/*/main.tom; do
    [ -f "$p" ] || continue
    run_case "$p" "corpus $p"
done

echo "parité C11/LLVM : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
