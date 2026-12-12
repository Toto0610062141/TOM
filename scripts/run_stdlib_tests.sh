#!/bin/sh
# Corpus de la bibliothèque standard : 1.4 (OD-098) std.json,
# std.path, std.fs ; 1.5 (OD-100) std.math, std.time, std.encoding et
# std.collections (mis au niveau). Usage : run_stdlib_tests.sh <tomc>
#
# Chaque cas est un fichier tests/stdlib/<module>/<cas>.tom accompagné
# de <cas>.out (stdout attendu) et, facultativement, <cas>.code (code
# de sortie attendu, 0 par défaut). Chaque cas est compilé avec les
# DEUX backends (c11 et llvm) et exécuté dans un répertoire temporaire
# vierge (les cas std.fs y travaillent en chemins relatifs) ; stdout et
# code de sortie doivent égaler l'attendu pour les deux backends —
# c'est le contrôle de parité des modules. Le fichier manifest.toml de
# chaque répertoire de module indique la règle vérifiée par chaque cas.
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
for module in json path fs math time encoding collections flow; do
    dir="$ROOT/tests/stdlib/$module"
    [ -d "$dir" ] || continue
    for src in "$dir"/*.tom; do
        [ -f "$src" ] || continue
        cas=$(basename "$src" .tom)
        att_out="$dir/$cas.out"
        code_att=0
        [ -f "$dir/$cas.code" ] && code_att=$(cat "$dir/$cas.code")
        for backend in c11 llvm; do
            prog="$TMP/$module-$cas-$backend"
            work="$TMP/work-$module-$cas-$backend"
            mkdir -p "$work"
            if ! "$TOMC" build "$src" --backend "$backend" -o "$prog" > "$TMP/build.log" 2>&1; then
                fail=$((fail + 1)); echo "FAIL $module/$cas [$backend] : compilation"; head -5 "$TMP/build.log"; continue
            fi
            (cd "$work" && "$prog" > "$TMP/out" 2> "$TMP/err"); code=$?
            if [ "$code" -ne "$code_att" ]; then
                fail=$((fail + 1)); echo "FAIL $module/$cas [$backend] : code $code, $code_att attendu"; head -5 "$TMP/err"; continue
            fi
            if cmp -s "$TMP/out" "$att_out"; then
                pass=$((pass + 1))
            else
                fail=$((fail + 1)); echo "FAIL $module/$cas [$backend] : stdout"; diff "$att_out" "$TMP/out" | head -10
            fi
        done
    done
done
echo "stdlib : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
