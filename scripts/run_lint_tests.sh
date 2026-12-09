#!/bin/sh
# Corpus de tomlint. Usage : run_lint_tests.sh <tomc> [--update]
# Chaque tests/lint/<cas>.tom est passé à « tomc lint » (sortie humaine) ;
# stdout, stderr et code de sortie sont comparés à <cas>.expected.
# Un cas JSON vérifie en plus les labels secondaires (AUD-TOOL-003).
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
UPDATE=${2:-}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)
cd "$ROOT/tests/lint" || exit 2
for src in *.tom; do
    id=${src%.tom}
    "$TOMC" lint "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
    { echo "--- stdout"; cat "$TMP/out"; echo "--- stderr"; cat "$TMP/err"; echo "--- exit $code"; } > "$TMP/got"
    if [ "$UPDATE" = "--update" ]; then cp "$TMP/got" "$id.expected"; fi
    if cmp -s "$TMP/got" "$id.expected"; then pass=$((pass + 1)); else
        fail=$((fail + 1)); echo "FAIL $id"; diff "$id.expected" "$TMP/got" | head -20; fi
done
# Labels secondaires en JSON : le label de TOM-LINT-003 pointe sur le if/else qui rend.
"$TOMC" lint --format json LINT003_dead.tom > "$TMP/json" 2>/dev/null
if grep -q '"code":"TOM-LINT-003","message":"instruction inaccessible","primary":{"file":"LINT003_dead.tom","line":7,"column":5,[^}]*},"labels":\[{"file":"LINT003_dead.tom","line":3,"column":5,' "$TMP/json"; then
    pass=$((pass + 1)); else fail=$((fail + 1)); echo "FAIL json-labels"; cat "$TMP/json"; fi
rm -rf "$TMP"
echo "lint : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
