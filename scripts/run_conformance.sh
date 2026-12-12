#!/bin/sh
# TOM Conformance — amorce (chantier 1.1.2, exigence de Thomas).
#
# Point d'entrée unique de non-régression ENTRE les artefacts du
# projet : grammaire, spécification, livre et les deux backends.
# La cible « make conformance » exécute d'abord « make test » (suite
# complète : mots-clés contre la grammaire, lexer, parser,
# compilateur, modules, contrats, IR, parité C11/LLVM, zêtas —
# dont la régression ASan C11 du point 6 —, FFI, lint, fmt,
# outillage, manifeste, et point fixe d'auto-hébergement
# stage2.c ≡ stage3.c), puis ce script ajoute les contrôles qui
# traversent les frontières entre artefacts :
#
#   1. Graphe zêta : la sortie de « tomc check --zeta-graph » est
#      validée contre le schéma écrit de spec/zeta.md §10.2
#      (étapes en objets {zeta, op}, opérateur sortant, « op »: null
#      sur la dernière étape, champ « module » partout, arêtes DOT
#      étiquetées) — sur une chaîne simple, une chaîne fallible et
#      une zêta importée.
#   2. ASan backend LLVM : le cas de régression du point 6 de
#      l'audit TOM-LAB (contexte zêta à champ Array[Float],
#      tests/zeta/ctx-array.tom) est recompilé par la chaîne LLVM
#      avec AddressSanitizer et doit rester silencieux (le volet
#      C11 est couvert par la section 5b de run_zeta_tests.sh).
#      Saut propre si l'outillage LLVM est absent.
#   3. Canari de performance array_push (point 7 de l'audit) :
#      20 000 poussées compilées par les deux backends ; sorties
#      identiques exigées, et le binaire LLVM doit terminer en
#      moins de 5 s (avant le correctif : 6,2 s ; après : ~0,01 s —
#      la marge absorbe la charge d'une machine partagée, le canari
#      ne vise que la régression quadratique).
#   4. Livre « Apprendre TOM » : verify.py recompte et ré-exécute
#      tous les blocs des chapitres avec le tomc courant (189 blocs
#      à la 1.1.2). Saut propre si le livre n'est pas présent à côté
#      du dépôt (le kit reste utilisable seul).
#   5. PGO (1.2, OD-096, spec/pgo.md §6) : sous-ensemble rapide et
#      représentatif du corpus différentiel tests/pgo/ (deux cas de
#      preuve réussie — boucle array_len et division/modulo à
#      diviseur littéral — et deux pièges : débordement effectif
#      TOM-RUN-001 et diviseur borné contenant 0, TOM-RUN-002),
#      exécuté dans les 4 configurations C11/LLVM × PGO/--no-pgo
#      par scripts/run_pgo_tests.sh. Le corpus complet reste
#      invocable séparément (il dure ~1 min).
#   6. FFI (1.3, OD-097, spec/ffi.md) : les trois harnais FFI sont
#      relancés comme contrôles croisés — ffi (niveaux A et B,
#      prototypes dérivés et modes), ffi_export (niveau C,
#      callbacks et exports) et ffi_zlib (validation par l'usage
#      contre la vraie libz système, sans shim C). « make test »
#      les exécute déjà ; les relancer ici rattache explicitement
#      la conformité de la FFI à spec/ffi.md (FFI-J-02 : chaque
#      programme sur les deux backends, sorties identiques). Le
#      harnais zlib saute proprement si libz est absente ; son
#      SKIP est alors consigné comme tel, pas comme un PASS.
#   7. Stdlib 1.4 (OD-098, spec/stdlib-api.toml [stdlib_1_4] et
#      [prelude_1_4]) : le corpus tests/stdlib (std.json, std.path,
#      std.fs — chaque cas compilé et exécuté sur les deux
#      backends, dans un répertoire vierge) est relancé comme
#      contrôle croisé, ainsi que le fuzz JSON à graine fixe
#      (scripts/fuzz_json.py : parse/stringify/pretty aller-retour,
#      aucun crash admis). « make test » exécute déjà le corpus ;
#      le relancer ici rattache explicitement la conformité des
#      modules 1.4 au catalogue.
#   8. Optimizer (1.5, OD-099, spec/optimizer.md §6) : sous-ensemble
#      représentatif du corpus différentiel tests/optimizer/ (un
#      pliage entier sûr, un pliage flottant avec infini, un piège
#      de débordement constant non plié, le débordement inutilisé
#      qui doit toujours lever TOM-RUN-001, et l'interaction PGO
#      en configuration croisée --no-opt --no-pgo), exécuté par
#      scripts/run_optimizer_tests.sh. Le corpus complet est
#      exécuté par « make test ».
#   9. Stdlib 1.5 (OD-100, spec/stdlib-api.toml [stdlib_1_5] et
#      [prelude_1_5]) : le corpus tests/stdlib des modules touchés
#      par la 1.5 (std.math, std.time étendu, std.encoding et
#      std.collections mis au niveau — chaque cas compilé et
#      exécuté sur les deux backends, dans un répertoire vierge)
#      est relancé comme contrôle croisé. « make test » exécute
#      déjà le corpus complet (modules 1.4 compris, section 7) ;
#      le relancer ici rattache explicitement la conformité des
#      modules 1.5 au catalogue.
#   10. Conformance contrats et zêta (1.5) : les deux harnais des
#      piliers du langage (contrats — spec/contracts.toml — et
#      zêtas — spec/zeta.md) sont relancés en contrôle croisé, et
#      la matrice docs/conformance/matrice-contrats-zeta.md est
#      vérifiée mécaniquement contre le disque par
#      scripts/check_matrice_conformance.py : chaque règle
#      inventoriée (CT-*/ZT-*) déclarée COUVERT ou PARTIEL doit
#      référencer des cas existants, chaque cas des corpus visés
#      doit être référencé, et aucun instantané du corpus contrats
#      ne doit contenir le statut UNKNOWN ni TOM-VERIFY-001
#      (non produits, spec/contracts.toml §5). Les règles restées
#      PARTIEL ou TROU y sont nommées avec leur raison, dont deux
#      écarts spec/compilateur en attente d'arbitrage (EC-1 :
#      intervalles R4 de la division et du modulo ; EC-2 :
#      marquage « débordement possible » de R2 au voisinage de
#      INT64_MAX) — voir docs/milestones/1.5-conformance-travail.md.
#
# Ce qui n'est PAS encore couvert (à compléter, cf. feuille de
# route 1.5 « TOM Conformance complet ») : validation automatique
# de chaque entrée du catalogue stdlib contre son implémentation
# pour les modules 0.5 std.text et std.io (std.collections et
# std.time sont désormais couverts par le corpus stdlib, sections
# 7 et 9), corpus de propriété mémoire au-delà des cas de
# régression, contrôle d'alignement entre la génération PDF du
# livre et son manifeste, et — pour les contrats et les zêtas —
# les règles PARTIEL et TROU nommées dans la matrice
# docs/conformance/matrice-contrats-zeta.md (dont l'interaction
# FFI × ZÊTA, bloc « unsafe: » dans un corps de zêta).
#
# Usage : sh scripts/run_conformance.sh [chemin-de-tomc]
set -u
TOMC=${1:-build/tomc}
case "$TOMC" in
    /*) ;;
    *) TOMC="$(pwd)/$TOMC" ;;
esac
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"
pass=0; fail=0
ok() { pass=$((pass + 1)); echo "PASS $1"; }
ko() { fail=$((fail + 1)); echo "FAIL $1"; }
skip() { echo "SKIP $1"; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# --- 1. Graphe zêta contre le schéma §10.2 -------------------------
if "$TOMC" check tests/zeta/graph.tom --zeta-graph json > "$TMP/g.json" 2>/dev/null \
   && "$TOMC" check tests/zeta/graph_import.tom --zeta-graph json > "$TMP/gi.json" 2>/dev/null \
   && "$TOMC" check tests/zeta/graph.tom --zeta-graph dot > "$TMP/g.dot" 2>/dev/null; then
    if python3 - "$TMP/g.json" "$TMP/gi.json" "$TMP/g.dot" <<'PYEOF'
import json, sys
def load(p):
    with open(p, encoding="utf-8") as f: return json.load(f)
def check(doc, label):
    assert doc["version"] == 1, label
    for z in doc["zetas"]:
        assert z["name"] and z["module"], (label, z)
        assert "input" in z and "output" in z, (label, z)
    for c in doc["chains"]:
        assert c["name"] and c["module"], (label, c)
        steps = c["steps"]
        assert steps, (label, c)
        for s in steps:
            assert isinstance(s, dict) and s["zeta"], (label, s)
            assert s["op"] in (">>", ">>?", None), (label, s)
        assert steps[-1]["op"] is None, (label, steps)
        for s in steps[:-1]:
            assert s["op"] in (">>", ">>?"), (label, s)
    return doc
g = check(load(sys.argv[1]), "graph")
gi = check(load(sys.argv[2]), "graph_import")
ops = {s["op"] for c in g["chains"] for s in c["steps"]}
assert ">>" in ops and ">>?" in ops, ops
mods = {z["module"] for z in gi["zetas"]}
assert "graph_lib" in mods, mods
dot = open(sys.argv[3], encoding="utf-8").read()
assert 'label=">>"' in dot and 'label=">>?"' in dot, dot
PYEOF
    then ok "graphe zêta conforme au schéma spec/zeta.md §10.2"
    else ko "graphe zêta : schéma §10.2 non respecté"; fi
else
    ko "graphe zêta : émission impossible"
fi

# --- 2. ASan backend LLVM, cas ctx-array (point 6) ------------------
if command -v clang-18 >/dev/null 2>&1 && command -v llvm-link-18 >/dev/null 2>&1; then
    if "$TOMC" build tests/zeta/ctx-array.tom --backend llvm \
            --emit-llvm "$TMP/ctx.ll" -o "$TMP/ctx" >/dev/null 2>&1 \
       && printf '#include "tom_runtime.h"\n' > "$TMP/rt.c" \
       && clang-18 -O0 -emit-llvm -c -Dstatic= -Dinline= -w \
            -I"$ROOT/runtime" "$TMP/rt.c" -o "$TMP/runtime.bc" 2>/dev/null \
       && clang-18 -emit-llvm -c "$TMP/ctx.ll" -o "$TMP/ctx.bc" 2>/dev/null \
       && llvm-link-18 "$TMP/runtime.bc" "$TMP/ctx.bc" -o "$TMP/linked.bc" 2>/dev/null \
       && clang-18 -fsanitize=address -O1 "$TMP/linked.bc" -o "$TMP/ctx-asan" -lm 2>/dev/null; then
        out=$(ASAN_OPTIONS=detect_leaks=0 "$TMP/ctx-asan" 2>"$TMP/asan.err"); code=$?
        if [ "$code" -eq 0 ] && [ "$out" = "85" ] && ! grep -q 'AddressSanitizer' "$TMP/asan.err"; then
            ok "ctx-array sous ASan, backend LLVM : silencieux"
        else
            ko "ctx-array sous ASan, backend LLVM (code $code)"; head -5 "$TMP/asan.err"
        fi
    else
        ko "ctx-array : chaîne ASan/LLVM en échec"
    fi
else
    skip "ctx-array ASan/LLVM (outillage LLVM absent)"
fi

# --- 3. Canari array_push (point 7) ---------------------------------
cat > "$TMP/push.tom" <<'EOF'
def main() -> Int:
    let mut a = array_new[Float]()
    let mut i = 0
    while i < 20000:
        a = array_push[Float](a, 1.5)
        i = i + 1
    let _r = stdout_write(concat(to_string(array_len[Float](a)), "\n"))
    return 0
EOF
if "$TOMC" build "$TMP/push.tom" --backend c11 -o "$TMP/push-c11" >/dev/null 2>&1 \
   && "$TOMC" build "$TMP/push.tom" --backend llvm -o "$TMP/push-llvm" >/dev/null 2>&1; then
    out_c11=$("$TMP/push-c11" 2>/dev/null)
    timeout 5 "$TMP/push-llvm" > "$TMP/push.out" 2>/dev/null; code=$?
    out_llvm=$(cat "$TMP/push.out")
    if [ "$code" -eq 0 ] && [ "$out_c11" = "20000" ] && [ "$out_llvm" = "20000" ]; then
        ok "canari array_push : LLVM en temps amorti, sorties identiques"
    else
        ko "canari array_push (code LLVM $code, sorties « $out_c11 » / « $out_llvm »)"
    fi
else
    ko "canari array_push : compilation en échec"
fi

# --- 4. Exemples du livre -------------------------------------------
BOOK_VERIFY="$ROOT/../../tom-book/verify.py"
if [ -f "$BOOK_VERIFY" ]; then
    if python3 "$BOOK_VERIFY" > "$TMP/book.log" 2>&1; then
        ok "livre : $(tail -1 "$TMP/book.log")"
    else
        ko "livre : verify.py en échec"; tail -5 "$TMP/book.log"
    fi
else
    skip "livre (verify.py absent à côté du dépôt)"
fi

# --- 5. PGO : sous-ensemble du corpus différentiel ------------------
if sh scripts/run_pgo_tests.sh "$TOMC" \
        A1_boucle_array_len A4_div_mod_litteral \
        T1_debordement_parametre T7_diviseur_borne_zero \
        > "$TMP/pgo.log" 2>&1; then
    ok "PGO (spec/pgo.md §6) : $(tail -1 "$TMP/pgo.log") — 4 cas × 4 configurations"
else
    ko "PGO : corpus différentiel en échec"; grep '^FAIL' "$TMP/pgo.log" | head -5
fi

# --- 6. FFI : harnais ffi, ffi_export et ffi_zlib en contrôles croisés
if sh scripts/run_ffi_tests.sh "$TOMC" > "$TMP/ffi.log" 2>&1 \
   && sh scripts/run_ffi_export_tests.sh "$TOMC" > "$TMP/ffi_export.log" 2>&1; then
    ok "FFI (spec/ffi.md, FFI-J-02) : $(tail -1 "$TMP/ffi.log") ; $(tail -1 "$TMP/ffi_export.log")"
else
    ko "FFI : harnais ffi/ffi_export en échec"; grep '^FAIL' "$TMP/ffi.log" "$TMP/ffi_export.log" | head -5
fi
if sh scripts/run_ffi_zlib_tests.sh "$TOMC" > "$TMP/ffi_zlib.log" 2>&1; then
    if grep -q 'SKIP' "$TMP/ffi_zlib.log"; then
        skip "FFI zlib (libz absente sur cette machine)"
    else
        ok "FFI zlib (validation par l'usage, libz réelle) : $(tail -1 "$TMP/ffi_zlib.log")"
    fi
else
    ko "FFI zlib : harnais en échec"; grep '^FAIL' "$TMP/ffi_zlib.log" | head -5
fi

# --- 7. Stdlib 1.4 : corpus stdlib et fuzz JSON en contrôles croisés
if sh scripts/run_stdlib_tests.sh "$TOMC" > "$TMP/stdlib.log" 2>&1; then
    ok "Stdlib 1.4 (spec/stdlib-api.toml [stdlib_1_4]/[prelude_1_4]) : $(tail -1 "$TMP/stdlib.log")"
else
    ko "Stdlib 1.4 : corpus tests/stdlib en échec"; grep '^FAIL' "$TMP/stdlib.log" | head -5
fi
if python3 scripts/fuzz_json.py "$TOMC" > "$TMP/fuzz_json.log" 2>&1; then
    ok "Stdlib 1.4 fuzz JSON (graine fixe) : $(tail -1 "$TMP/fuzz_json.log")"
else
    ko "Stdlib 1.4 : fuzz JSON en échec"; tail -5 "$TMP/fuzz_json.log"
fi

# --- 8. Optimizer : sous-ensemble du corpus différentiel ------------
if sh scripts/run_optimizer_tests.sh "$TOMC" \
        F01_entiers_surs F03_flottants T01_debordement_constant \
        D02_mort_non_eliminable P01_pgo_natif_plie \
        > "$TMP/optimizer.log" 2>&1; then
    ok "Optimizer (spec/optimizer.md §6) : $(tail -1 "$TMP/optimizer.log") — 5 cas, configurations C11/LLVM × opt/--no-opt (+ croisé PGO)"
else
    ko "Optimizer : corpus différentiel en échec"; grep '^FAIL' "$TMP/optimizer.log" | head -5
fi

# --- 9. Stdlib 1.5 : corpus des modules touchés en contrôle croisé --
if sh scripts/run_stdlib_tests.sh "$TOMC" > "$TMP/stdlib15.log" 2>&1; then
    ok "Stdlib 1.5 (spec/stdlib-api.toml [stdlib_1_5]/[prelude_1_5]) : $(tail -1 "$TMP/stdlib15.log")"
else
    ko "Stdlib 1.5 : corpus tests/stdlib en échec"; grep '^FAIL' "$TMP/stdlib15.log" | head -5
fi

# --- 10. Conformance contrats et zêta : harnais croisés + matrice --
if sh scripts/run_contract_tests.sh "$TOMC" > "$TMP/contracts.log" 2>&1 \
   && sh scripts/run_zeta_tests.sh "$TOMC" > "$TMP/zeta.log" 2>&1; then
    ok "Contrats et zêtas, harnais croisés : $(tail -1 "$TMP/contracts.log") ; $(tail -1 "$TMP/zeta.log")"
else
    ko "Contrats et zêtas : harnais en échec"; grep '^FAIL' "$TMP/contracts.log" "$TMP/zeta.log" | head -5
fi
if python3 scripts/check_matrice_conformance.py "$ROOT" > "$TMP/matrice.log" 2>&1; then
    ok "Matrice contrats/zêta cohérente avec le disque : $(tail -1 "$TMP/matrice.log")"
else
    ko "Matrice contrats/zêta : cohérence en échec"; cat "$TMP/matrice.log" | head -10
fi

echo "conformance : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
