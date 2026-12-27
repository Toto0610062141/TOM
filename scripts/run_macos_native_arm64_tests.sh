#!/bin/sh
# Non-régression J3 : socle du backend natif macOS ARM64.
# Compare native (PGO/optimizer par défaut et --no-pgo --no-opt) aux oracles
# C11/LLVM : code de sortie, stdout et stderr. Les codes attendus sont des
# oracles manuels documentés dans tests/native_arm64/*.tom.
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
if [ "$(uname -s)" != "Darwin" ] || [ "$(uname -m)" != "arm64" ]; then
    echo "natif macOS arm64 : SKIP (macOS ARM64 requis)"
    exit 0
fi
prefix=""
for p in /opt/homebrew/opt/llvm@18 /usr/local/opt/llvm@18; do
    if [ -x "$p/bin/clang-18" ] && [ -x "$p/bin/llvm-link" ]; then
        prefix=$p
        break
    fi
done
if [ -z "$prefix" ]; then
    echo "natif macOS arm64 : SKIP (LLVM 18 Homebrew requis pour l'oracle)"
    exit 0
fi
pass=0; fail=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM
cd "$ROOT" || exit 2

# build_run <cas> <backend> <suffixe> [options tomc...]
# Pose BUILD_RC et RUN_RC ; un code non nul du programme n'est pas un échec
# de build et reste donc mesurable dans RUN_RC.
build_run() {
    cas=$1; backend=$2; suf=$3
    shift 3
    src="tests/native_arm64/$cas.tom"
    exe="$TMP/$cas.$suf"
    log="$TMP/$cas.$suf.build.log"
    BUILD_RC=0
    RUN_RC=BUILD_FAIL
    if [ "$backend" = native ]; then
        TOM_NATIVEGEN_DEBUG=1 "$TOMC" build "$src" --backend "$backend" "$@" \
            --emit-asm "$TMP/$cas.$suf.s" -o "$exe" >"$log" 2>&1
    else
        "$TOMC" build "$src" --backend "$backend" "$@" \
            -o "$exe" >"$log" 2>&1
    fi
    BUILD_RC=$?
    if [ "$BUILD_RC" -ne 0 ]; then return 0; fi
    if [ "$backend" = native ]; then
        if ! file "$exe" | grep -q 'Mach-O 64-bit executable arm64'; then
            echo "architecture non arm64 : $cas/$suf" >> "$log"
            BUILD_RC=99
            return 0
        fi
        if grep -q 'ld: warning' "$log"; then
            echo "avertissement du lieur Darwin" >> "$log"
            BUILD_RC=98
            return 0
        fi
    fi
    "$exe" > "$TMP/$cas.$suf.out" 2> "$TMP/$cas.$suf.err"
    RUN_RC=$?
    return 0
}

check_case() {
    cas=$1; expected=$2; diagnostic=$3
    ok=1
    build_run "$cas" c11 c11
    b_c11=$BUILD_RC; r_c11=$RUN_RC
    build_run "$cas" llvm llvm
    b_llvm=$BUILD_RC; r_llvm=$RUN_RC
    build_run "$cas" native nat
    b_nat=$BUILD_RC; r_nat=$RUN_RC
    build_run "$cas" native natv --no-pgo --no-opt
    b_natv=$BUILD_RC; r_natv=$RUN_RC

    for couple in "c11:$b_c11:$r_c11" "llvm:$b_llvm:$r_llvm" \
                  "nat:$b_nat:$r_nat" "natv:$b_natv:$r_natv"; do
        suf=${couple%%:*}; reste=${couple#*:}
        b=${reste%%:*}; r=${reste#*:}
        if [ "$b" -ne 0 ]; then
            echo "FAIL $cas/$suf : build rc=$b"
            head -n 5 "$TMP/$cas.$suf.build.log"
            ok=0
        elif [ "$r" != "$expected" ]; then
            echo "FAIL $cas/$suf : code $r, attendu $expected"
            ok=0
        fi
    done
    if [ "$b_c11" -eq 0 ]; then
        for suf in llvm nat natv; do
            eval "b=\$b_$suf"
            if [ "$b" -ne 0 ]; then continue; fi
            if ! cmp -s "$TMP/$cas.c11.out" "$TMP/$cas.$suf.out"; then
                echo "FAIL $cas/$suf : stdout différent de C11"
                ok=0
            fi
            if ! cmp -s "$TMP/$cas.c11.err" "$TMP/$cas.$suf.err"; then
                echo "FAIL $cas/$suf : stderr différent de C11"
                diff "$TMP/$cas.c11.err" "$TMP/$cas.$suf.err" | head -n 5
                ok=0
            fi
        done
    fi
    if [ -n "$diagnostic" ]; then
        for suf in c11 llvm nat natv; do
            if [ -f "$TMP/$cas.$suf.err" ] && ! grep -q "$diagnostic" "$TMP/$cas.$suf.err"; then
                echo "FAIL $cas/$suf : $diagnostic absent de stderr"
                ok=0
            fi
        done
    fi
    if [ "$ok" -eq 1 ]; then
        pass=$((pass + 1)); echo "PASS $cas"
    else
        fail=$((fail + 1))
    fi
}

check_case retour 42 ""
check_case appels 36 ""
check_case controle 6 ""
check_case operations 10 ""
check_case division_signee 8 ""
check_case recursif 55 ""
check_case debordement 101 TOM-RUN-001
check_case min_div 101 TOM-RUN-001
check_case min_mod 0 ""
check_case sortie_hors_domaine 101 TOM-RUN-004

# Hors socle : refus explicite, jamais de repli silencieux.
if "$TOMC" check tests/native_arm64/hors_socle.tom >"$TMP/hors_socle.check.log" 2>&1 && \
   TOM_NATIVEGEN_DEBUG=1 "$TOMC" build tests/native_arm64/hors_socle.tom \
       --backend native -o "$TMP/hors_socle" >"$TMP/hors_socle.build.log" 2>&1; then
    echo "FAIL hors_socle : build natif accepté"
    fail=$((fail + 1))
else
    rc=$?
    if [ "$rc" -eq 3 ] && grep -q TOM-BUILD-006 "$TMP/hors_socle.build.log"; then
        pass=$((pass + 1)); echo "PASS hors_socle"
    else
        echo "FAIL hors_socle : rc=$rc ou TOM-BUILD-006 absent"
        head -n 6 "$TMP/hors_socle.check.log" "$TMP/hors_socle.build.log"
        fail=$((fail + 1))
    fi
fi

# Déterminisme et patrons Mach-O/AArch64 épinglés sur un cas à branchements.
det_ok=1
for suffix in a b; do
    if ! "$TOMC" build tests/native_arm64/operations.tom --backend native \
            --emit-asm "$TMP/det.$suffix.s" -o "$TMP/det.$suffix" \
            >"$TMP/det.$suffix.log" 2>&1; then
        echo "FAIL determinisme : build $suffix"
        det_ok=0
    fi
done
if ! cmp -s "$TMP/det.a.s" "$TMP/det.b.s"; then
    echo "FAIL determinisme : assembleurs différents"
    det_ok=0
fi
if ! cmp -s "$TMP/det.a" "$TMP/det.b"; then
    echo "FAIL determinisme : binaires différents"
    det_ok=0
fi
if ! grep -Fq 'stp x29, x30, [sp, #-16]!' "$TMP/det.a.s" || \
   ! grep -Fq 'cbz x0, Ltom_j3_skip_' "$TMP/det.a.s" || \
   ! grep -Fq 'adrp x2, _tom_j3_source_path@PAGE' "$TMP/det.a.s"; then
    echo "FAIL determinisme : patron AArch64/Mach-O attendu absent"
    det_ok=0
fi
if [ "$det_ok" -eq 1 ]; then
    pass=$((pass + 1)); echo "PASS determinisme_et_patrons"
else
    fail=$((fail + 1))
fi

# Gardes malformed-IR impossibles à produire depuis une source TOM valide.
if cc -std=c11 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion \
        -Wno-sign-conversion -Wstrict-prototypes -Wmissing-prototypes -I"$ROOT" \
        tests/native_arm64/gardes.c compiler/backend_native/nativegen_arm64.c \
        -o "$TMP/gardes" >"$TMP/gardes.log" 2>&1 && \
   "$TMP/gardes" >>"$TMP/gardes.log" 2>&1; then
    pass=$((pass + 1)); echo "PASS gardes_ir"
else
    echo "FAIL gardes_ir"
    head -n 12 "$TMP/gardes.log"
    fail=$((fail + 1))
fi

echo "natif macOS arm64 : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
