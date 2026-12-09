#!/bin/sh
# Corpus des contrats (rapport « tomc check --contracts »). Usage : run_contract_tests.sh <tomc> [--update]
#   CONTRACT       : « tomc check --contracts --format json <fichier> » ; stdout comparée à <cas>.expected, code 0 ;
#                    si <cas>.expected-human existe, « --format human » comparée à ce fichier ;
#                    si <cas>.expected-stderr existe, la stderr (ex. TOM-VERIFY-002) comparée à ce fichier
#   CONTRACT_FAIL  : « tomc check --contracts --format json » sur un fichier en erreur de compilation ;
#                    stdout, stderr et code (1) comparés à <cas>.expected
#   CONTRACT_NOFLAG: « tomc check » sans --contracts ; stdout, stderr et code (0) comparés à <cas>.expected
#   CONTRACT_USAGE : « tomc build --contracts <fichier> » ; stdout, stderr et code (2) comparés à <cas>.expected
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
UPDATE=${2:-}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)
cd "$ROOT/tests/contracts" || exit 2
for src in C*.tom; do
    id=${src%.tom}
    mode=$(awk -v f="$src" '$1=="file" && $3=="\""f"\"" {getline; print $3}' manifest.toml | tr -d '"')
    if [ -z "$mode" ]; then fail=$((fail + 1)); echo "FAIL $id : absent du manifest"; continue; fi
    case "$mode" in
    CONTRACT)
        "$TOMC" check --contracts --format json "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
        if [ "$code" -ne 0 ]; then fail=$((fail + 1)); echo "FAIL $id : code $code, 0 attendu"; continue; fi
        # La stderr n'est comparée que si <cas>.expected-stderr existe
        # (ex. l'avertissement TOM-VERIFY-002 d'une obligation FAILED) ;
        # les autres avertissements (ex. TOM-NAME-003) sont ignorés ici.
        if [ -f "$id.expected-stderr" ]; then
            if [ "$UPDATE" = "--update" ]; then cp "$TMP/err" "$id.expected-stderr"; fi
            if ! cmp -s "$TMP/err" "$id.expected-stderr"; then
                fail=$((fail + 1)); echo "FAIL $id (stderr)"; diff "$id.expected-stderr" "$TMP/err" | head -10; continue
            fi
        fi
        if [ "$UPDATE" = "--update" ]; then cp "$TMP/out" "$id.expected"; fi
        if cmp -s "$TMP/out" "$id.expected"; then pass=$((pass + 1))
        else fail=$((fail + 1)); echo "FAIL $id (JSON)"; diff "$id.expected" "$TMP/out" | head -10; continue; fi
        if [ -f "$id.expected-human" ]; then
            "$TOMC" check --contracts --format human "$src" > "$TMP/hum" 2> "$TMP/herr"; hcode=$?
            if [ "$hcode" -ne 0 ]; then fail=$((fail + 1)); echo "FAIL $id (humain) : code $hcode, 0 attendu"; continue; fi
            if [ "$UPDATE" = "--update" ]; then cp "$TMP/hum" "$id.expected-human"; fi
            if cmp -s "$TMP/hum" "$id.expected-human"; then pass=$((pass + 1))
            else fail=$((fail + 1)); echo "FAIL $id (humain)"; diff "$id.expected-human" "$TMP/hum" | head -10; fi
        fi
        ;;
    CONTRACT_FAIL|CONTRACT_NOFLAG|CONTRACT_USAGE)
        if [ "$mode" = "CONTRACT_FAIL" ]; then
            "$TOMC" check --contracts --format json "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
            want=1
        elif [ "$mode" = "CONTRACT_NOFLAG" ]; then
            "$TOMC" check "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
            want=0
        else
            "$TOMC" build --contracts "$src" > "$TMP/out" 2> "$TMP/err"; code=$?
            want=2
        fi
        { echo "--- stdout"; cat "$TMP/out"; echo "--- stderr"; cat "$TMP/err"; echo "--- exit $code"; } > "$TMP/got"
        if [ "$UPDATE" = "--update" ]; then cp "$TMP/got" "$id.expected"; fi
        if [ "$code" -ne "$want" ]; then fail=$((fail + 1)); echo "FAIL $id : code $code, $want attendu"; continue; fi
        if cmp -s "$TMP/got" "$id.expected"; then pass=$((pass + 1))
        else fail=$((fail + 1)); echo "FAIL $id"; diff "$id.expected" "$TMP/got" | head -20; fi
        ;;
    *)
        fail=$((fail + 1)); echo "FAIL $id : mode inconnu « $mode »"
        ;;
    esac
done
rm -rf "$TMP"
echo "contrats : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
