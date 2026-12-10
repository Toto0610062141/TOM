#!/bin/sh
# Tests bout en bout de la FFI C (0.6, OD-079).
#
# Pour chaque programme de tests/ffi/<nom>/ (main.tom + helper.c +
# expected) : compilation avec « tomc build --link helper.c » sur les
# DEUX backends (c11 et llvm), exécution, et comparaison de la sortie
# standard à « expected » (code de sortie 0 exigé). Un PASS par
# programme et par backend.
#
# Usage : sh scripts/run_ffi_tests.sh [chemin-de-tomc]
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

for d in tests/ffi/*/; do
    name=$(basename "$d")
    for backend in c11 llvm; do
        if ! "$TOMC" build --backend "$backend" --link "$d/helper.c" "$d/main.tom" \
                -o "$TMP/exe" > /dev/null 2> "$TMP/build.log"; then
            fail=$((fail + 1)); echo "FAIL ffi $name ($backend, build)"
            sed 's/^/    /' "$TMP/build.log" | head -5
            continue
        fi
        "$TMP/exe" > "$TMP/out" 2> "$TMP/err"; code=$?
        if [ "$code" -eq 0 ] && cmp -s "$TMP/out" "$d/expected"; then
            pass=$((pass + 1))
        else
            fail=$((fail + 1)); echo "FAIL ffi $name ($backend, code $code)"
            diff "$d/expected" "$TMP/out" | head -5 | sed 's/^/    /'
            sed 's/^/    /' "$TMP/err" | head -3
        fi
    done
done

echo "ffi : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
