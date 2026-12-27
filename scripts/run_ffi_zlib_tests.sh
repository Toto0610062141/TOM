#!/bin/sh
# Tests bout en bout de la FFI 1.3 contre une bibliothèque C réelle :
# zlib (validation par l'usage, chantier 1.3).
#
# Pour chaque programme de tests/ffi_zlib/<nom>/ (main.tom +
# expected, AUCUN helper.c : les déclarations extern TOM suffisent) :
# compilation avec « tomc build --link <libz.so> » sur les DEUX
# backends (c11 et llvm), exécution dans un répertoire temporaire
# (le programme écrit son fichier .gz par les fonctions gz* de la
# vraie libz), et comparaison de la sortie standard à « expected »
# (code de sortie 0 exigé). Un PASS par programme et par backend.
#
# Si libz est absente de la machine, le harnais saute proprement
# (SKIP, code 0) : la validation zlib suppose une libz de
# développement installée, elle ne fait pas partie du kit.
#
# Usage : sh scripts/run_ffi_zlib_tests.sh [chemin-de-tomc]
set -u
TOMC=${1:-build/tomc}
case "$TOMC" in
    /*) ;;
    *) TOMC="$(pwd)/$TOMC" ;;
esac
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

LIBZ=""
ZLIB_H="/usr/include/zlib.h"
if [ "$(uname -s)" = "Darwin" ]; then
    SDK=$(xcrun --show-sdk-path 2>/dev/null || true)
    if [ -n "$SDK" ]; then
        LIBZ="$SDK/usr/lib/libz.tbd"
        ZLIB_H="$SDK/usr/include/zlib.h"
    fi
else
    for c in /lib/x86_64-linux-gnu/libz.so /usr/lib/x86_64-linux-gnu/libz.so \
             /usr/lib/libz.so /usr/local/lib/libz.so; do
        if [ -e "$c" ]; then LIBZ=$c; break; fi
    done
fi
if [ -z "$LIBZ" ] || [ ! -e "$LIBZ" ] || [ ! -f "$ZLIB_H" ]; then
    echo "ffi zlib : SKIP (libz ou zlib.h absente)"
    exit 0
fi

pass=0
fail=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM

for d in tests/ffi_zlib/*/; do
    name=$(basename "$d")
    for backend in c11 llvm; do
        if ! "$TOMC" build --backend "$backend" --link "$LIBZ" "$d/main.tom" \
                -o "$TMP/exe-$backend" > /dev/null 2> "$TMP/build.log"; then
            fail=$((fail + 1)); echo "FAIL ffi_zlib $name ($backend, build)"
            sed 's/^/    /' "$TMP/build.log" | head -5
            continue
        fi
        ( cd "$TMP" && "./exe-$backend" > "$TMP/out" 2> "$TMP/err" ); code=$?
        if [ "$code" -eq 0 ] && cmp -s "$TMP/out" "$d/expected"; then
            pass=$((pass + 1))
        else
            fail=$((fail + 1)); echo "FAIL ffi_zlib $name ($backend, code $code)"
            diff "$d/expected" "$TMP/out" | head -5 | sed 's/^/    /'
            sed 's/^/    /' "$TMP/err" | head -3
        fi
    done
done

echo "ffi zlib : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
