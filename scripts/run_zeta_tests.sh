#!/bin/sh
# Tests dédiés ZÊTA (spec/zeta.md §8 à §10). Usage : run_zeta_tests.sh <tomc>
#   1. trace : « run --zeta-trace » émet une ligne « début » et une ligne
#      « fin … statut=ok » par étape exécutée, dans l'ordre ; sans
#      l'option, stderr ne contient aucune trace.
#   2. graphe : --zeta-graph json et dot comparés aux instantanés figés
#      de tests/zeta/ (formes déterministes, spec/zeta.md §10.2 :
#      étapes en objets {"zeta", "op"}, « op » distinguant « >> » de
#      « >>? » — graph.tom contient une chaîne fallible —, arêtes DOT
#      étiquetées, champ « module » sur zêtas et chaînes ;
#      graph_import.tom couvre une zêta importée d'un autre module).
#   3. facultativité : le C émis pour un programme classique ne contient
#      aucun symbole « tom_zeta » ; celui d'un programme Zêta en contient.
#   4. contrat sous trace : une « requires » violée dans une étape fait
#      échouer l'exécution (code 101, TOM-RUN-011) après la ligne
#      « début » de l'étape, sans ligne « fin ».
#   5. régression point 6 (audit TOM-LAB) : contexte à champ
#      Array[Float] partagé par deux étapes et réutilisé en boucle —
#      sortie vérifiée, puis build ASan du C émis (quand cc le permet)
#      qui doit rester silencieux (double libération historique).
#   6. trace et court-circuit (1.5 conformance, §10.1) : une étape
#      court-circuitée par « >>? » ne produit aucune ligne de trace.
#   7. drapeau refusé (§10.1) : « check --zeta-trace » est un usage
#      invalide (code 2), comme « build --contracts ».
#   8. déterminisme du graphe (§10.2) : deux émissions du même
#      programme donnent le même graphe, octet pour octet.
#   9. chaîne publique qualifiée (§4.3) : une « pub chain » d'un
#      module importé s'exécute sous la forme « alias.nom ».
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
# 2b. Graphe avec zêta importée (champ « module » = module propriétaire).
"$TOMC" check --zeta-graph json graph_import.tom > "$TMP/gi.json" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && cmp -s "$TMP/gi.json" graph_import.expected.json; then ok; else ko "graphe import json"; diff graph_import.expected.json "$TMP/gi.json" | head; fi
"$TOMC" check --zeta-graph dot graph_import.tom > "$TMP/gi.dot" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && cmp -s "$TMP/gi.dot" graph_import.expected.dot; then ok; else ko "graphe import dot"; diff graph_import.expected.dot "$TMP/gi.dot" | head; fi

# 3. Facultativité du runtime Zêta.
"$TOMC" build classique.tom -o "$TMP/classique" --emit-c "$TMP/classique.c" > /dev/null 2>&1
if ! grep -q 'tom_zeta' "$TMP/classique.c"; then ok; else ko "facultativité: symbole tom_zeta dans le C classique"; fi
"$TOMC" build trace.tom -o "$TMP/trace" --emit-c "$TMP/trace.c" > /dev/null 2>&1
if grep -q 'tom_zeta_run' "$TMP/trace.c"; then ok; else ko "facultativité: helper absent du C Zêta"; fi

# 4. Contrat violé sous trace.
"$TOMC" run --zeta-trace contrat.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 101 ]; then ok; else ko "contrat: code $code, 101 attendu"; fi
if grep -q '^zeta-trace: début double_positif$' "$TMP/err" && ! grep -q 'fin double_positif' "$TMP/err"; then ok; else ko "contrat: trace incomplète attendue"; cat "$TMP/err"; fi

# 5. Régression point 6 : contexte à champ tableau en boucle.
"$TOMC" run ctx-array.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && [ "$(cat "$TMP/out")" = "85" ]; then ok; else ko "ctx-array: exécution (code $code, sortie $(cat "$TMP/out"))"; fi
# 5b. Même cas sous ASan (C émis recompilé avec -fsanitize=address ;
# detect_leaks=0 comme le fuzz du projet : seuls use-after-free et
# doubles libérations comptent ici). Sauté si cc ne sait pas faire.
"$TOMC" build ctx-array.tom -o "$TMP/ctx-array" --emit-c "$TMP/ctx-array.c" > /dev/null 2>&1
if cc -std=c11 -O0 -g -fsanitize=address "$TMP/ctx-array.c" -o "$TMP/ctx-array-asan" -lm 2> /dev/null; then
    ASAN_OPTIONS=detect_leaks=0 "$TMP/ctx-array-asan" > "$TMP/out" 2> "$TMP/err"; code=$?
    if [ "$code" -eq 0 ] && [ "$(cat "$TMP/out")" = "85" ] && ! grep -q 'AddressSanitizer' "$TMP/err"; then ok; else ko "ctx-array: ASan (code $code)"; head -5 "$TMP/err"; fi
else
    echo "SKIP ctx-array ASan (cc sans -fsanitize=address)"
fi

# 6. Trace et court-circuit : l'étape « double » n'est pas exécutée.
"$TOMC" run --zeta-trace trace_court_circuit.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && [ "$(cat "$TMP/out")" = "none" ]; then ok; else ko "trace court-circuit: exécution (code $code)"; fi
if grep -q '^zeta-trace: début cherche$' "$TMP/err" && grep -q '^zeta-trace: fin cherche statut=ok' "$TMP/err" && ! grep -q 'double' "$TMP/err"; then ok; else ko "trace court-circuit: l'étape sautée ne doit produire aucune ligne"; cat "$TMP/err"; fi

# 7. « --zeta-trace » refusé avec « check » (code 2, usage).
"$TOMC" check --zeta-trace trace.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 2 ]; then ok; else ko "zeta-trace sur check: code $code, 2 attendu"; fi

# 8. Déterminisme du graphe : même programme, même graphe (json et dot).
"$TOMC" check --zeta-graph json graph.tom > "$TMP/g1.json" 2>/dev/null
"$TOMC" check --zeta-graph json graph.tom > "$TMP/g2.json" 2>/dev/null
"$TOMC" check --zeta-graph dot graph.tom > "$TMP/g1.dot" 2>/dev/null
"$TOMC" check --zeta-graph dot graph.tom > "$TMP/g2.dot" 2>/dev/null
if cmp -s "$TMP/g1.json" "$TMP/g2.json" && cmp -s "$TMP/g1.dot" "$TMP/g2.dot"; then ok; else ko "graphe: déterminisme octet pour octet"; fi

# 9. Chaîne publique d'un module importé, forme qualifiée.
"$TOMC" run chain_import.tom > "$TMP/out" 2> "$TMP/err"; code=$?
if [ "$code" -eq 0 ] && [ "$(cat "$TMP/out")" = "40" ]; then ok; else ko "chaîne qualifiée: exécution (code $code, sortie $(cat "$TMP/out"))"; cat "$TMP/err"; fi

echo "zeta : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
