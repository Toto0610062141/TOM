#!/bin/sh
# Tests bout en bout de la FFI 1.3 niveau C (OD-097, spec/ffi.md §7) :
# callbacks et exports.
#
# Callbacks : chaque programme de tests/ffi_export/callback_<nom>/
# (main.tom + helper.c + expected) est compilé en exécutable avec
# « tomc build --link helper.c » sur les DEUX backends (c11 et llvm),
# exécuté, et sa sortie comparée à « expected » (code 0 exigé).
#
# Exports : tests/ffi_export/export_simple/ (lib.tom + conso.c +
# expected) est compilé en bibliothèque partagée avec
# « tomc build --shared --header exports.h » sur les deux backends ;
# l'en-tête GÉNÉRÉ doit compiler seul en C11 strict, puis le programme
# C consommateur (qui l'inclut deux fois, pour la garde) est lié à la
# bibliothèque, exécuté, et sa sortie comparée à « expected » (le
# consommateur vérifie lui-même tom_ffi_abi_version() == 1).
#
# Usage : sh scripts/run_ffi_export_tests.sh [chemin-de-tomc]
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
CC=${CC:-cc}

for backend in c11 llvm; do
    for d in tests/ffi_export/callback_*/; do
        name=$(basename "$d")
        exe="$TMP/$name-$backend"
        if ! "$TOMC" build "$d/main.tom" --backend "$backend" --link "$d/helper.c" \
                -o "$exe" > "$TMP/build.log" 2>&1; then
            fail=$((fail + 1))
            echo "FAIL ffi_export/$name ($backend) : compilation"
            sed 's/^/    /' "$TMP/build.log" | head -5
            continue
        fi
        if ! "$exe" > "$TMP/out" 2> "$TMP/err"; then
            fail=$((fail + 1))
            echo "FAIL ffi_export/$name ($backend) : exécution"
            continue
        fi
        if cmp -s "$TMP/out" "$d/expected"; then
            pass=$((pass + 1))
        else
            fail=$((fail + 1))
            echo "FAIL ffi_export/$name ($backend) : sortie"
            echo "  attendu : $(cat "$d/expected")"
            echo "  obtenu  : $(cat "$TMP/out")"
        fi
    done

    # Exports : bibliothèque partagée + en-tête généré + consommateur.
    d=tests/ffi_export/export_simple
    inc="$TMP/inc-$backend"
    mkdir -p "$inc"
    if ! "$TOMC" build "$d/lib.tom" --backend "$backend" --shared \
            --header "$inc/exports.h" -o "$TMP/libexp-$backend.so" \
            > "$TMP/build.log" 2>&1; then
        fail=$((fail + 1))
        echo "FAIL ffi_export/export_simple ($backend) : compilation --shared"
        sed 's/^/    /' "$TMP/build.log" | head -5
        continue
    fi
    if ! $CC -std=c11 -Wall -Wextra -Wpedantic -Werror -fsyntax-only -x c \
            "$inc/exports.h" > "$TMP/hdr.log" 2>&1; then
        fail=$((fail + 1))
        echo "FAIL ffi_export/export_simple ($backend) : en-tête non compilable seul"
        sed 's/^/    /' "$TMP/hdr.log" | head -5
        continue
    fi
    if ! $CC -std=c11 -Wall -Wextra -Werror -I"$inc" "$d/conso.c" \
            "$TMP/libexp-$backend.so" -o "$TMP/conso-$backend" \
            > "$TMP/conso.log" 2>&1; then
        fail=$((fail + 1))
        echo "FAIL ffi_export/export_simple ($backend) : consommateur"
        sed 's/^/    /' "$TMP/conso.log" | head -5
        continue
    fi
    if ! "$TMP/conso-$backend" > "$TMP/out" 2> "$TMP/err"; then
        fail=$((fail + 1))
        echo "FAIL ffi_export/export_simple ($backend) : exécution du consommateur"
        continue
    fi
    if cmp -s "$TMP/out" "$d/expected"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        echo "FAIL ffi_export/export_simple ($backend) : sortie"
        echo "  attendu : $(cat "$d/expected")"
        echo "  obtenu  : $(cat "$TMP/out")"
    fi
done

echo "ffi exports (niveau C) : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
