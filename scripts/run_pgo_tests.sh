#!/bin/sh
# Corpus différentiel PGO (TOM 1.2, OD-096, spec/pgo.md §6).
#
# Pour chaque programme de tests/pgo/, on compile et on exécute dans
# les QUATRE configurations — backend C11 × PGO, C11 × --no-pgo,
# LLVM × PGO, LLVM × --no-pgo — et on exige :
#   - stdout identique dans les 4 configurations, et égale au fichier
#     <cas>.expected (sortie épinglée, pas seulement auto-cohérente) ;
#   - code de sortie identique dans les 4 configurations (0 pour les
#     cas normaux, 101 pour les pièges à erreur d'exécution) ;
#   - stderr identique dans les 4 configurations ; pour les pièges,
#     elle doit contenir le code d'erreur du fichier <cas>.expect_err
#     (TOM-RUN-001 / TOM-RUN-002) ;
#   - IR : « tomc ir --no-opt » (PGO, émission brute de la passe 5)
#     doit contenir chaque motif de <cas>.expect_ir (formes natives
#     iaddn/imuln/… attendues : sans elles, le test ne prouve rien)
#     et chaque motif de <cas>.expect_checked (formes vérifiées
#     attendues pour les opérations que la preuve ne doit PAS
#     alléger) ; « tomc ir --no-pgo » ne doit contenir AUCUNE forme
#     native. Depuis la 1.5 (OD-099, spec/optimizer.md), l'IR par
#     défaut est optimisée : une forme native sur constantes peut y
#     être pliée en constante — c'est l'émission (ici, --no-opt)
#     qui fait foi pour la preuve, le comportement différentiel
#     ci-dessous couvre l'IR optimisée comme les autres.
#
# Convention de nommage du corpus (tests/pgo/) :
#   A*.tom : la preuve RÉUSSIT sur les opérations ciblées (.expect_ir) ;
#   B*.tom : la preuve ÉCHOUE, émission vérifiée, comportement normal
#            (.expect_checked) ;
#   T*.tom : PIÈGES — la preuve ne doit surtout pas réussir sur
#            l'opération ciblée (.expect_checked) et le comportement
#            d'erreur doit être identique partout (.expect_err, sauf
#            T10 dont le comportement normal est le code 0).
# Fichiers compagnons : <cas>.expected (stdout épinglée, toujours),
# <cas>.expect_err (code TOM-RUN-xxx attendu sur stderr, pièges),
# <cas>.expect_ir / <cas>.expect_checked (motifs ERE ancrés par la
# position @ligne:colonne portée par l'IR, un par ligne).
#
# Usage : sh scripts/run_pgo_tests.sh [chemin-de-tomc] [cas...]
#   Sans liste de cas : tout le corpus. Avec une liste (noms de cas
#   sans .tom) : sous-ensemble seulement (conformance, débogage).
# Le script est aussi le détecteur du protocole de mutation
# (scripts/mutate_prover.py) : il reçoit alors le tomc muté en $1.
set -u
TOMC=${1:-build/tomc}
case "$TOMC" in
    /*) ;;
    *) TOMC="$(pwd)/$TOMC" ;;
esac
if [ $# -ge 1 ]; then shift; fi
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"
# Le backend LLVM exige clang-18/llvm-link-18 : à défaut du PATH
# courant, on ajoute le préfixe local connu de la VM.
if ! command -v clang-18 >/dev/null 2>&1 && [ -d "$HOME/workspace/.llvm18/usr/bin" ]; then
    PATH="$HOME/workspace/.llvm18/usr/bin:$PATH"
    export PATH
fi
pass=0; fail=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM

NATIVE_RE='= (iaddn|isubn|imuln|idivn|imodn|inegn|uaddn|usubn|umuln|udivn|umodn) '

# run_one <cas> <backend> <pgo|--no-pgo> <suffixe>
# Remplit $TMP/out.<suffixe>, $TMP/err.<suffixe> et $CODE.
run_one() {
    cas=$1; backend=$2; pgoflag=$3; suf=$4
    src="tests/pgo/$cas.tom"
    if [ "$pgoflag" = "--no-pgo" ]; then
        "$TOMC" build "$src" --backend "$backend" --no-pgo -o "$TMP/exe.$suf" \
            > /dev/null 2> "$TMP/build.$suf.log"
    else
        "$TOMC" build "$src" --backend "$backend" -o "$TMP/exe.$suf" \
            > /dev/null 2> "$TMP/build.$suf.log"
    fi
    if [ $? -ne 0 ]; then CODE=BUILD_FAIL; return 1; fi
    TOM_SEED=1 "$TMP/exe.$suf" > "$TMP/out.$suf" 2> "$TMP/err.$suf"
    CODE=$?
    return 0
}

check_case() {
    cas=$1
    src="tests/pgo/$cas.tom"
    ok=1
    # --- IR : formes natives / vérifiées (émission --no-opt, cf.
    # en-tête), et --no-pgo intégralement vérifié
    if ! "$TOMC" ir "$src" --no-opt > "$TMP/ir.pgo" 2> "$TMP/ir.log"; then
        echo "FAIL $cas : tomc ir en échec"; sed 's/^/    /' "$TMP/ir.log" | head -3; ok=0
    elif ! "$TOMC" ir "$src" --no-pgo > "$TMP/ir.nopgo" 2>> "$TMP/ir.log"; then
        echo "FAIL $cas : tomc ir --no-pgo en échec"; ok=0
    else
        if [ -f "tests/pgo/$cas.expect_ir" ]; then
            while IFS= read -r pat; do
                [ -n "$pat" ] || continue
                if ! grep -Eq "$pat" "$TMP/ir.pgo"; then
                    echo "FAIL $cas : forme native attendue absente de l'IR PGO : « $pat »"; ok=0
                fi
            done < "tests/pgo/$cas.expect_ir"
        fi
        if [ -f "tests/pgo/$cas.expect_checked" ]; then
            while IFS= read -r pat; do
                [ -n "$pat" ] || continue
                if ! grep -Eq "$pat" "$TMP/ir.pgo"; then
                    echo "FAIL $cas : forme vérifiée attendue absente de l'IR PGO : « $pat »"; ok=0
                fi
            done < "tests/pgo/$cas.expect_checked"
        fi
        if grep -Eq "$NATIVE_RE" "$TMP/ir.nopgo"; then
            echo "FAIL $cas : forme native présente dans l'IR --no-pgo"; ok=0
        fi
    fi
    # --- Exécution dans les 4 configurations
    run_one "$cas" c11 pgo c11p;      c_c11p=$CODE
    run_one "$cas" c11 --no-pgo c11n; c_c11n=$CODE
    run_one "$cas" llvm pgo llvmp;    c_llvmp=$CODE
    run_one "$cas" llvm --no-pgo llvmn; c_llvmn=$CODE
    if [ "$c_c11p" = "BUILD_FAIL" ] || [ "$c_c11n" = "BUILD_FAIL" ] \
       || [ "$c_llvmp" = "BUILD_FAIL" ] || [ "$c_llvmn" = "BUILD_FAIL" ]; then
        echo "FAIL $cas : compilation en échec dans au moins une configuration"
        for suf in c11p c11n llvmp llvmn; do
            if [ -s "$TMP/build.$suf.log" ]; then
                echo "    build $suf :"; sed 's/^/    /' "$TMP/build.$suf.log" | head -3
            fi
        done
        ok=0
    else
        if ! cmp -s "$TMP/out.c11p" "tests/pgo/$cas.expected"; then
            echo "FAIL $cas : stdout C11/PGO différent de .expected"; diff "tests/pgo/$cas.expected" "$TMP/out.c11p" | head -5; ok=0
        fi
        for suf in c11n llvmp llvmn; do
            if ! cmp -s "$TMP/out.c11p" "$TMP/out.$suf"; then
                echo "FAIL $cas : stdout $suf différent de C11/PGO"; ok=0
            fi
            if ! cmp -s "$TMP/err.c11p" "$TMP/err.$suf"; then
                echo "FAIL $cas : stderr $suf différent de C11/PGO"; diff "$TMP/err.c11p" "$TMP/err.$suf" | head -4; ok=0
            fi
        done
        if [ "$c_c11p" != "$c_c11n" ] || [ "$c_c11p" != "$c_llvmp" ] || [ "$c_c11p" != "$c_llvmn" ]; then
            echo "FAIL $cas : codes de sortie divergents ($c_c11p/$c_c11n/$c_llvmp/$c_llvmn)"; ok=0
        fi
        if [ -f "tests/pgo/$cas.expect_err" ]; then
            want=$(cat "tests/pgo/$cas.expect_err")
            if [ "$c_c11p" != "101" ]; then
                echo "FAIL $cas : code $c_c11p, 101 attendu pour le piège $want"; ok=0
            fi
            for suf in c11p c11n llvmp llvmn; do
                if ! grep -q "$want" "$TMP/err.$suf"; then
                    echo "FAIL $cas : $want absent de stderr ($suf)"; ok=0
                fi
            done
        else
            if [ "$c_c11p" != "0" ]; then
                echo "FAIL $cas : code $c_c11p, 0 attendu"; ok=0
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
    for f in tests/pgo/*.tom; do
        cases="$cases $(basename "$f" .tom)"
    done
fi
for cas in $cases; do
    check_case "$cas"
done

echo "pgo : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
