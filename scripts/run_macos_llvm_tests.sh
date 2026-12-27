#!/bin/sh
# Non-régression OD-102 : backend LLVM natif sur macOS ARM64.
# Le PATH volontaire exclut Homebrew afin de tester son détection de repli.
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
if [ "$(uname -s)" != "Darwin" ] || [ "$(uname -m)" != "arm64" ]; then
    echo "llvm macOS : SKIP (macOS ARM64 requis)"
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
    echo "llvm macOS : SKIP (LLVM 18 Homebrew absent)"
    exit 0
fi
pass=0; fail=0
ok() { pass=$((pass + 1)); }
ko() { fail=$((fail + 1)); echo "FAIL $*"; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM
cd "$ROOT" || exit 2

# Le préfixe est vérifié ci-dessus, mais volontairement absent du PATH :
# tomc doit retrouver lui-même les outils dans ce préfixe versionné.
if PATH=/usr/bin:/bin "$TOMC" build examples/hello/main.tom --backend llvm \
        --emit-llvm "$TMP/hello.ll" -o "$TMP/hello-a" >"$TMP/build-a.log" 2>&1; then
    ok "build LLVM avec détection Homebrew hors PATH"
else
    ko "build LLVM avec détection Homebrew hors PATH"
    head -n 8 "$TMP/build-a.log"
    echo "llvm macOS : $pass PASS, $fail FAIL"
    exit 1
fi
if grep -q 'x86_64-pc-linux-gnu' "$TMP/hello.ll"; then
    ko "cible Linux x86-64 imposée sous macOS"
else
    ok "cible native choisie par Clang"
fi
if grep -q 'overriding the module target triple' "$TMP/build-a.log"; then
    ko "avertissement de normalisation du triple Clang"
else
    ok "aucun avertissement de normalisation du triple"
fi
if file "$TMP/hello-a" | grep -q 'arm64'; then
    ok "exécutable Mach-O ARM64"
else
    ko "exécutable Mach-O ARM64"
fi
out=$("$TMP/hello-a" 2>"$TMP/run-a.err"); code=$?
if [ "$code" -eq 0 ] && [ "$out" = "Bonjour, TOM !" ]; then
    ok "exécution Hello LLVM"
else
    ko "exécution Hello LLVM (code $code, sortie : $out)"
fi

# Signatures ABI du runtime, oracle clang 18 sur macOS ARM64 (OD-102).
cat > "$TMP/abi.tom" <<'TOM'
def main() -> Int:
    match arg(0):
        Some(a):
            let _r = stdout_write(a)
        None:
            return 1
    match parse_int("42"):
        Ok(n):
            let _r = stdout_write(to_string(n))
            return 0
        Err(_):
            return 1
TOM
if PATH=/usr/bin:/bin "$TOMC" build "$TMP/abi.tom" --backend llvm \
        --emit-llvm "$TMP/abi.ll" -o "$TMP/abi" >"$TMP/build-abi.log" 2>&1; then
    ok "build sonde ABI LLVM"
else
    ko "build sonde ABI LLVM"
    head -n 8 "$TMP/build-abi.log"
fi
if grep -Fq 'declare [2 x i64] @tom_b_arg(i64)' "$TMP/abi.ll"; then
    ok "déclaration [2 x i64] de arg"
else
    ko "déclaration [2 x i64] de arg"
fi
if grep -Fq 'call [2 x i64] @tom_b_arg(i64' "$TMP/abi.ll"; then
    ok "appel [2 x i64] de arg"
else
    ko "appel [2 x i64] de arg"
fi
if grep -Fq 'declare void @tom_b_parse_int(ptr sret({ i8, i64, i32 }), ptr)' "$TMP/abi.ll"; then
    ok "déclaration sret de parse_int"
else
    ko "déclaration sret de parse_int"
fi
if grep -Fq 'call void @tom_b_parse_int(ptr sret({ i8, i64, i32 })' "$TMP/abi.ll"; then
    ok "appel sret de parse_int"
else
    ko "appel sret de parse_int"
fi
if [ -x "$TMP/abi" ]; then
    out=$("$TMP/abi" "x" 2>"$TMP/run-abi.err"); code=$?
    if [ "$code" -eq 0 ] && [ "$out" = "x42" ]; then
        ok "exécution sonde ABI LLVM"
    else
        ko "exécution sonde ABI LLVM (code $code, sortie : $out)"
    fi
fi
if PATH=/usr/bin:/bin "$TOMC" build examples/hello/main.tom --backend llvm \
        -o "$TMP/hello-b" >"$TMP/build-b.log" 2>&1; then
    ok "second build sous un autre nom"
else
    ko "second build sous un autre nom"
    head -n 8 "$TMP/build-b.log"
fi
if [ -f "$TMP/hello-a" ] && [ -f "$TMP/hello-b" ]; then
    if cmp -s "$TMP/hello-a" "$TMP/hello-b"; then
        ok "binaire LLVM reproductible"
    else
        ko "binaire LLVM non reproductible"
    fi
fi
echo "llvm macOS : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
