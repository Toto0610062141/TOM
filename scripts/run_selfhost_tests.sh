#!/bin/sh
# Corpus d'auto-hébergement TOM (jalon 1.0, spec/selfhost.md §5).
#
# Usage : sh scripts/run_selfhost_tests.sh <tomc-sh> <tomc-bootstrap>
#
# Pour chaque programme de tests/selfhost/ :
#   - compilation par tomc-sh, compilation du C produit, exécution ;
#   - stdout et code de sortie comparés aux fichiers attendus
#     (<nom>.out, <nom>.code — défaut : vide et 0) ;
#   - parité avec le bootstrap : le même programme, compilé par le
#     bootstrap, doit donner stdout, stderr et code identiques.
# Les cas <nom>.errcode attendent un échec de tomc-sh contenant le code
# de diagnostic indiqué. Les répertoires tests/selfhost/<nom>/ sont des
# programmes multi-modules (entrée main.tom, attendus dans <nom>.out).
# Les exemples du kit relevant du sous-ensemble sont inclus.
#
# Entrées facultatives : <nom>.stdin (entrée standard), <nom>.args
# (arguments, une ligne). TOM_SEED=42 fige le hasard (OD-067).
set -u
SHC="$1"
BOOT="$2"
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
CCSH="${CC:-cc} -O1 -std=c11"
PASS=0
FAIL=0

ok() { PASS=$((PASS + 1)); echo "PASS $1"; }
ko() { FAIL=$((FAIL + 1)); echo "FAIL $1 : $2"; }

# run_case <nom> <répertoire-source> <fichier-attendu-prefixe>
run_case() {
    nom="$1"; src="$2"; att="$3"
    d="$W/$nom"
    mkdir -p "$d"
    cp -r "$src"/. "$d"/
    entree="main.tom"
    [ -f "$d/prog.tom" ] && entree="prog.tom"
    if [ -f "$att.errcode" ]; then
        code_att=$(cat "$att.errcode")
        (cd "$d" && "$SHC" "$entree" sortie.c > comp.out 2>&1)
        rc=$?
        if [ $rc -eq 0 ]; then
            ko "$nom" "tomc-sh a accepté un programme à refuser ($code_att)"
            return
        fi
        if grep -q "$code_att" "$d/comp.out"; then
            ok "$nom"
        else
            ko "$nom" "code $code_att absent de la sortie de tomc-sh"
        fi
        return
    fi
    exp_out="$att.out"
    exp_code=0
    [ -f "$att.code" ] && exp_code=$(cat "$att.code")
    stdin_f=/dev/null
    [ -f "$att.stdin" ] && stdin_f="$att.stdin"
    args=""
    [ -f "$att.args" ] && args=$(cat "$att.args")
    (cd "$d" && "$SHC" "$entree" prog.c > comp.out 2>&1)
    if [ $? -ne 0 ]; then
        ko "$nom" "tomc-sh a échoué : $(head -2 "$d/comp.out" | tr '\n' ' ')"
        return
    fi
    (cd "$d" && $CCSH prog.c -o prog -lm > cc.out 2>&1)
    if [ $? -ne 0 ]; then
        ko "$nom" "le C produit ne compile pas : $(head -2 "$d/cc.out" | tr '\n' ' ')"
        return
    fi
    (cd "$d" && TOM_SEED=42 ./prog $args < "$stdin_f" > run.out 2> run.err; echo $? > run.code)
    (cd "$d" && "$BOOT" build "$entree" -o prog_b > comp_b.out 2>&1)
    if [ $? -ne 0 ]; then
        ko "$nom" "le bootstrap a échoué : $(head -2 "$d/comp_b.out" | tr '\n' ' ')"
        return
    fi
    (cd "$d" && TOM_SEED=42 ./prog_b $args < "$stdin_f" > run_b.out 2> run_b.err; echo $? > run_b.code)
    if [ -f "$exp_out" ] && ! cmp -s "$d/run.out" "$exp_out"; then
        ko "$nom" "stdout différent de l'attendu"
        return
    fi
    if [ "$(cat "$d/run.code")" != "$exp_code" ]; then
        ko "$nom" "code de sortie $(cat "$d/run.code"), attendu $exp_code"
        return
    fi
    if ! cmp -s "$d/run.out" "$d/run_b.out"; then
        ko "$nom" "stdout différent du bootstrap"
        return
    fi
    if ! cmp -s "$d/run.err" "$d/run_b.err"; then
        ko "$nom" "stderr différent du bootstrap"
        return
    fi
    if [ "$(cat "$d/run.code")" != "$(cat "$d/run_b.code")" ]; then
        ko "$nom" "code de sortie différent du bootstrap"
        return
    fi
    ok "$nom"
}

# Programmes à un fichier : copiés sous le nom prog.tom.
for f in "$ROOT"/tests/selfhost/*.tom; do
    nom=$(basename "$f" .tom)
    dsrc="$W/src_$nom"
    mkdir -p "$dsrc"
    cp "$f" "$dsrc/prog.tom"
    run_case "$nom" "$dsrc" "$ROOT/tests/selfhost/$nom"
done

# Programmes multi-modules : répertoires contenant main.tom.
for d in "$ROOT"/tests/selfhost/*/; do
    [ -f "$d/main.tom" ] || continue
    nom=$(basename "$d")
    run_case "$nom" "$d" "$ROOT/tests/selfhost/$nom"
done

# Exemples du kit dans le sous-ensemble (spec/selfhost.md §5.3).
exemple() {
    nom="exemple_$1"
    dsrc="$W/src_$nom"
    mkdir -p "$dsrc"
    cp "$ROOT/examples/$1/main.tom" "$dsrc/prog.tom"
    # Attendus : aucun fichier — seule la parité bootstrap compte.
    att="$W/att_$nom"
    run_case "$nom" "$dsrc" "$att"
}
exemple hello
exemple fizzbuzz
exemple collatz
exemple primes

# Allumettes : entrées simulées (arguments + stdin + TOM_SEED).
dsrc="$W/src_exemple_allumettes"
mkdir -p "$dsrc"
cp "$ROOT/examples/allumettes/main.tom" "$dsrc/prog.tom"
cat > "$W/att_exemple_allumettes.args" <<'EOF'
50 ordinateur
EOF
i=0
: > "$W/att_exemple_allumettes.stdin"
while [ $i -lt 60 ]; do
    echo 1 >> "$W/att_exemple_allumettes.stdin"
    echo 2 >> "$W/att_exemple_allumettes.stdin"
    echo 3 >> "$W/att_exemple_allumettes.stdin"
    i=$((i + 1))
done
run_case "exemple_allumettes" "$dsrc" "$W/att_exemple_allumettes"

echo "auto-hébergement (corpus) : $PASS PASS, $FAIL FAIL"
[ $FAIL -eq 0 ]
