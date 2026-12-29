#!/bin/sh
# Backend natif contre backend C11 : même sortie, même erreur, même code.
#
# Usage : sh scripts/run_native_tests.sh <tomc>
# Chaque programme est compilé par C11, par le natif, et par le natif sans
# allocation de registres (TOM_NATIF_DIRECT=1). Hors Linux x86-64 : ignoré.
set -u
TOMC=${1:-build/tomc}
if [ "$(uname -s)-$(uname -m)" != "Linux-x86_64" ]; then
    echo "natif : ignoré (Linux x86-64 seulement)"
    exit 0
fi
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
pass=0
fail=0
for f in tests/natif/*.tom benches/*.tom; do
    ok=1
    for v in c11 natif direct; do
        case $v in
        c11) "$TOMC" build "$f" --backend c11 -o "$TMP/$v" ;;
        natif) "$TOMC" build "$f" --backend native -o "$TMP/$v" ;;
        direct) TOM_NATIF_DIRECT=1 "$TOMC" build "$f" --backend native -o "$TMP/$v" ;;
        esac > "$TMP/$v.log" 2>&1 || { ok=0; echo "FAIL $f : construction $v"; break; }
        "$TMP/$v" > "$TMP/$v.txt" 2> "$TMP/$v.err" < /dev/null
        echo "code $?" >> "$TMP/$v.txt"
        cmp -s "$TMP/c11.txt" "$TMP/$v.txt" && cmp -s "$TMP/c11.err" "$TMP/$v.err" ||
            { ok=0; echo "FAIL $f : $v diffère de c11"; break; }
    done
    if [ $ok = 1 ]; then pass=$((pass + 1)); else fail=$((fail + 1)); fi
done
echo "natif : $pass PASS, $fail FAIL"
[ $fail = 0 ]
