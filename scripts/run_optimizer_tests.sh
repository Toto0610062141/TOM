#!/bin/sh
# Corpus différentiel TOM Optimizer (TOM 1.5, OD-099, spec/optimizer.md §6).
#
# Pour chaque programme de tests/optimizer/, on compile et on exécute
# dans les configurations :
#   - C11 (l'Optimizer n'y agit pas : le backend C11 consomme l'AST) ;
#   - LLVM optimisé (défaut) ;
#   - LLVM --no-opt (IR strictement identique à la 1.4.0) ;
#   - LLVM --no-opt --no-pgo, pour les cas marqués d'un fichier
#     <cas>.cross (interactions avec le PGO).
# On exige :
#   - stdout identique dans toutes les configurations, et égale au
#     fichier <cas>.expected (sortie épinglée) ;
#   - code de sortie identique partout (0, ou 101 pour les pièges) ;
#   - stderr identique partout ; pour les pièges, elle doit contenir
#     le code de <cas>.expect_err (TOM-RUN-001 / TOM-RUN-002) ;
#   - IR optimisée : chaque motif de <cas>.expect_opt présent, chaque
#     motif de <cas>.expect_absent absent, chaque motif de
#     <cas>.expect_kept présent dans l'IR optimisée ET dans l'IR
#     --no-opt (un piège non plié doit rester vérifié des deux côtés).
#
# Convention de nommage du corpus (tests/optimizer/) :
#   F*.tom : pliages (entiers sûrs, UInt, flottants, branchements,
#            logique/égalité) ;
#   T*.tom : PIÈGES non pliés — l'opération constante fautive reste
#            vérifiée (.expect_kept) et lève la même erreur partout ;
#   D*.tom : code mort — éliminable (liste blanche) ou non
#            (débordement inutilisé : piège) ;
#   P*.tom : interactions avec le PGO (formes natives pliées).
#
# Usage : sh scripts/run_optimizer_tests.sh [chemin-de-tomc] [cas...]
set -u
TOMC=${1:-build/tomc}
case "$TOMC" in
    /*) ;;
    *) TOMC="$(pwd)/$TOMC" ;;
esac
if [ $# -ge 1 ]; then shift; fi
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"
if ! command -v clang-18 >/dev/null 2>&1 && [ -d "$HOME/workspace/.llvm18/usr/bin" ]; then
    PATH="$HOME/workspace/.llvm18/usr/bin:$PATH"
    export PATH
fi
pass=0; fail=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM

# run_one <cas> <backend> <suffixe> [options tomc...]
run_one() {
    cas=$1; backend=$2; suf=$3; shift 3
    src="tests/optimizer/$cas.tom"
    "$TOMC" build "$src" --backend "$backend" "$@" -o "$TMP/exe.$suf" \
        > /dev/null 2> "$TMP/build.$suf.log"
    if [ $? -ne 0 ]; then CODE=BUILD_FAIL; return 1; fi
    TOM_SEED=1 "$TMP/exe.$suf" > "$TMP/out.$suf" 2> "$TMP/err.$suf"
    CODE=$?
    return 0
}

check_case() {
    cas=$1
    src="tests/optimizer/$cas.tom"
    ok=1
    # --- IR : motifs épinglés
    if ! "$TOMC" ir "$src" > "$TMP/ir.opt" 2> "$TMP/ir.log"; then
        echo "FAIL $cas : tomc ir en échec"; sed 's/^/    /' "$TMP/ir.log" | head -3; ok=0
    elif ! "$TOMC" ir "$src" --no-opt > "$TMP/ir.noopt" 2>> "$TMP/ir.log"; then
        echo "FAIL $cas : tomc ir --no-opt en échec"; ok=0
    else
        if [ -f "tests/optimizer/$cas.expect_opt" ]; then
            while IFS= read -r pat; do
                [ -n "$pat" ] || continue
                if ! grep -Eq "$pat" "$TMP/ir.opt"; then
                    echo "FAIL $cas : motif optimisé attendu absent : « $pat »"; ok=0
                fi
            done < "tests/optimizer/$cas.expect_opt"
        fi
        if [ -f "tests/optimizer/$cas.expect_absent" ]; then
            while IFS= read -r pat; do
                [ -n "$pat" ] || continue
                if grep -Eq "$pat" "$TMP/ir.opt"; then
                    echo "FAIL $cas : motif qui devait être éliminé présent : « $pat »"; ok=0
                fi
            done < "tests/optimizer/$cas.expect_absent"
        fi
        if [ -f "tests/optimizer/$cas.expect_kept" ]; then
            while IFS= read -r pat; do
                [ -n "$pat" ] || continue
                if ! grep -Eq "$pat" "$TMP/ir.opt"; then
                    echo "FAIL $cas : forme vérifiée attendue absente de l'IR optimisée : « $pat »"; ok=0
                fi
                if ! grep -Eq "$pat" "$TMP/ir.noopt"; then
                    echo "FAIL $cas : forme vérifiée attendue absente de l'IR --no-opt : « $pat »"; ok=0
                fi
            done < "tests/optimizer/$cas.expect_kept"
        fi
    fi
    # --- Exécution dans les configurations
    run_one "$cas" c11 c11;            c_c11=$CODE
    run_one "$cas" llvm llvmo;         c_llvmo=$CODE
    run_one "$cas" llvm llvmn --no-opt; c_llvmn=$CODE
    sufs="c11 llvmo llvmn"
    c_cross=""
    if [ -f "tests/optimizer/$cas.cross" ]; then
        run_one "$cas" llvm cross --no-opt --no-pgo; c_cross=$CODE
        sufs="$sufs cross"
    fi
    if [ "$c_c11" = "BUILD_FAIL" ] || [ "$c_llvmo" = "BUILD_FAIL" ] \
       || [ "$c_llvmn" = "BUILD_FAIL" ] || [ "$c_cross" = "BUILD_FAIL" ]; then
        echo "FAIL $cas : compilation en échec dans au moins une configuration"
        for suf in $sufs; do
            if [ -s "$TMP/build.$suf.log" ]; then
                echo "    build $suf :"; sed 's/^/    /' "$TMP/build.$suf.log" | head -3
            fi
        done
        ok=0
    else
        if ! cmp -s "$TMP/out.c11" "tests/optimizer/$cas.expected"; then
            echo "FAIL $cas : stdout C11 différent de .expected"; diff "tests/optimizer/$cas.expected" "$TMP/out.c11" | head -5; ok=0
        fi
        for suf in llvmo llvmn cross; do
            [ "$suf" = "cross" ] && [ -z "$c_cross" ] && continue
            if ! cmp -s "$TMP/out.c11" "$TMP/out.$suf"; then
                echo "FAIL $cas : stdout $suf différent de C11"; ok=0
            fi
            if ! cmp -s "$TMP/err.c11" "$TMP/err.$suf"; then
                echo "FAIL $cas : stderr $suf différent de C11"; diff "$TMP/err.c11" "$TMP/err.$suf" | head -4; ok=0
            fi
        done
        if [ "$c_c11" != "$c_llvmo" ] || [ "$c_c11" != "$c_llvmn" ] \
           || { [ -n "$c_cross" ] && [ "$c_c11" != "$c_cross" ]; }; then
            echo "FAIL $cas : codes de sortie divergents ($c_c11/$c_llvmo/$c_llvmn/$c_cross)"; ok=0
        fi
        if [ -f "tests/optimizer/$cas.expect_err" ]; then
            want=$(cat "tests/optimizer/$cas.expect_err")
            if [ "$c_c11" != "101" ]; then
                echo "FAIL $cas : code $c_c11, 101 attendu pour le piège $want"; ok=0
            fi
            for suf in $sufs; do
                if ! grep -q "$want" "$TMP/err.$suf"; then
                    echo "FAIL $cas : $want absent de stderr ($suf)"; ok=0
                fi
            done
        else
            if [ "$c_c11" != "0" ]; then
                echo "FAIL $cas : code $c_c11, 0 attendu"; ok=0
            fi
        fi
    fi
    if [ "$ok" -eq 1 ]; then
        pass=$((pass + 1)); echo "PASS $cas"
    else
        fail=$((fail + 1))
    fi
}

if [ $# -gt 0 ]; then
    cases="$*"
else
    cases=""
    for f in tests/optimizer/*.tom; do
        cases="$cases $(basename "$f" .tom)"
    done
fi
for cas in $cases; do
    check_case "$cas"
done

echo "optimizer : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
