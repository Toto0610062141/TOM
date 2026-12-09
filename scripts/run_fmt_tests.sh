#!/bin/sh
# Corpus de tomfmt. Usage : run_fmt_tests.sh <tomc> <tomparse>
# Chaque tests/fmt/FMT00[1-4]*.tom est copié puis passé à « tomc fmt » ;
# le résultat est comparé à <cas>.expected, un second passage doit être
# stable (idempotence), « fmt --check » doit réussir sur le fichier
# formaté et échouer (code 1) sur l'original sauf si celui-ci est déjà
# canonique (FMT002), et l'AST (tomparse --format test, positions
# supprimées) doit être identique avant/après. FMT005_bad.tom n'est pas
# analysable : « tomc fmt » rend 1 et laisse le fichier inchangé.
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
TOMPARSE=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
ok() { pass=$((pass + 1)); }
ko() { fail=$((fail + 1)); echo "FAIL $*"; }
TMP=$(mktemp -d)
cd "$ROOT/tests/fmt" || exit 2
strip_ast() { sed 's/ @[0-9]*:[0-9]*//g' "$1"; }
for src in FMT*.tom; do
    case "$src" in FMT005*) continue ;; esac
    id=${src%.tom}
    cp "$src" "$TMP/work.tom"
    "$TOMPARSE" --format test "$src" > "$TMP/before.raw" 2>/dev/null
    strip_ast "$TMP/before.raw" > "$TMP/before.ast"
    "$TOMC" fmt "$TMP/work.tom" > "$TMP/out" 2> "$TMP/err"; code=$?
    if [ "$code" -ne 0 ]; then ko "$id fmt (code $code)"; cat "$TMP/err"; continue; fi
    if cmp -s "$TMP/work.tom" "$id.expected"; then ok; else
        ko "$id formatage"; diff "$id.expected" "$TMP/work.tom" | head -20; fi
    "$TOMC" fmt "$TMP/work.tom" > "$TMP/out" 2> "$TMP/err"; code=$?
    if [ "$code" -eq 0 ] && cmp -s "$TMP/work.tom" "$id.expected"; then ok; else
        ko "$id idempotence (code $code)"; fi
    "$TOMC" fmt --check "$TMP/work.tom" > "$TMP/out" 2> "$TMP/err"; code=$?
    if [ "$code" -eq 0 ]; then ok; else ko "$id --check après formatage (code $code)"; fi
    "$TOMC" fmt --check "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
    case "$id" in
        FMT002*) want=0 ;;
        *) want=1 ;;
    esac
    if [ "$code" -eq "$want" ]; then ok; else ko "$id --check sur original (code $code, attendu $want)"; fi
    "$TOMPARSE" --format test "$TMP/work.tom" > "$TMP/after.raw" 2>/dev/null
    strip_ast "$TMP/after.raw" > "$TMP/after.ast"
    if cmp -s "$TMP/before.ast" "$TMP/after.ast"; then ok; else
        ko "$id AST"; diff "$TMP/before.ast" "$TMP/after.ast" | head -20; fi
done
# --check : code 1, puis 0 après formatage (séquence explicite).
cp FMT004_check.tom "$TMP/check.tom"
"$TOMC" fmt --check "$TMP/check.tom" > "$TMP/out" 2> "$TMP/err"; c1=$?
"$TOMC" fmt "$TMP/check.tom" > "$TMP/out" 2> "$TMP/err"; c2=$?
"$TOMC" fmt --check "$TMP/check.tom" > "$TMP/out" 2> "$TMP/err"; c3=$?
if [ "$c1" -eq 1 ] && [ "$c2" -eq 0 ] && [ "$c3" -eq 0 ] && cmp -s "$TMP/check.tom" FMT004_check.expected; then ok; else
    ko "FMT004 --check 1 puis 0 (codes $c1 $c2 $c3)"; fi
# Fichier non analysable : code 1, fichier inchangé, diagnostics sur stderr.
cp FMT005_bad.tom "$TMP/bad.tom"
"$TOMC" fmt "$TMP/bad.tom" > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 1 ] && cmp -s FMT005_bad.tom "$TMP/bad.tom" && [ -s "$TMP/err" ]; then ok; else
    ko "FMT005_bad (code $code)"; cat "$TMP/err"; fi
# fmt sans fichier : usage, code 2.
"$TOMC" fmt > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 2 ]; then ok; else ko "fmt sans fichier (code $code)"; fi
rm -rf "$TMP"
echo "fmt : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
