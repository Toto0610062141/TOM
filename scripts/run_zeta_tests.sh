#!/bin/sh
# Tests dédiés ZÊTA (spec/zeta.md §8 à §10). Usage : run_zeta_tests.sh <tomc>
#   1. trace : « run --zeta-trace » émet une ligne « début » et une ligne
#      « fin … statut=ok » par étape exécutée, dans l'ordre ; sans
#      l'option, stderr ne contient aucune trace.
#   2. graphe : --zeta-graph json et dot comparés aux instantanés figés
#      de tests/zeta/ (formes déterministes).
#   3. facultativité : le C émis pour un programme classique ne contient
#      aucun symbole « tom_zeta » ; celui d'un programme Zêta en contient.
#   4. contrat sous trace : une « requires » violée dans une étape fait
#      échouer l'exécution (code 101, TOM-RUN-011) après la ligne
#      « début » de l'étape, sans ligne « fin ».
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
ok() { pass=$((pass + 1)); }
ko() { fail=$((fail + 1)); echo "FAIL $*"; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM
cd "$ROOT/tests/zeta" || exit 2

# 1. Trace activée : sortie du programme et lignes de trace ordonnées.
"$TOMC" run --zeta-trace trace.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && [ "$(cat "$TMP/out")" = "21" ]; then ok; else ko "trace: exécution (code $code)"; fi
if grep -q '^zeta-trace: début double$' "$TMP/err" && grep -q '^zeta-trace: fin double statut=ok duree_ns=[0-9]*$' "$TMP/err" && grep -q '^zeta-trace: début plus_un$' "$TMP/err" && grep -q '^zeta-trace: fin plus_un statut=ok duree_ns=[0-9]*$' "$TMP/err"; then ok; else ko "trace: lignes début/fin"; cat "$TMP/err"; fi
d1=$(grep -n 'début double' "$TMP/err" | cut -d: -f1)
d2=$(grep -n 'début plus_un' "$TMP/err" | cut -d: -f1)
if [ -n "$d1" ] && [ -n "$d2" ] && [ "$d1" -lt "$d2" ]; then ok; else ko "trace: ordre des étapes"; fi
# 1b. Sans l'option : aucune trace.
"$TOMC" run trace.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && ! grep -q 'zeta-trace' "$TMP/err"; then ok; else ko "trace: silence sans option"; fi

# 2. Graphes figés.
"$TOMC" check --zeta-graph json graph.tom > "$TMP/g.json" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && cmp -s "$TMP/g.json" graph.expected.json; then ok; else ko "graphe json"; diff graph.expected.json "$TMP/g.json" | head; fi
"$TOMC" check --zeta-graph dot graph.tom > "$TMP/g.dot" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && cmp -s "$TMP/g.dot" graph.expected.dot; then ok; else ko "graphe dot"; diff graph.expected.dot "$TMP/g.dot" | head; fi

# 3. Facultativité du runtime Zêta.
"$TOMC" build classique.tom -o "$TMP/classique" --emit-c "$TMP/classique.c" > /dev/null 2>&1
if ! grep -q 'tom_zeta' "$TMP/classique.c"; then ok; else ko "facultativité: symbole tom_zeta dans le C classique"; fi
"$TOMC" build trace.tom -o "$TMP/trace" --emit-c "$TMP/trace.c" > /dev/null 2>&1
if grep -q 'tom_zeta_run' "$TMP/trace.c"; then ok; else ko "facultativité: helper absent du C Zêta"; fi

# 4. Contrat violé sous trace.
"$TOMC" run --zeta-trace contrat.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 101 ]; then ok; else ko "contrat: code $code, 101 attendu"; fi
if grep -q '^zeta-trace: début double_positif$' "$TMP/err" && ! grep -q 'fin double_positif' "$TMP/err"; then ok; else ko "contrat: trace incomplète attendue"; cat "$TMP/err"; fi

echo "zeta : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
