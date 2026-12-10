#!/bin/sh
# Manifeste de build (« tomc build --manifest », DR-10). Usage : check_manifest.sh <tomc>
#   ATTENTION : l'option --manifest n'existe pas encore dans tomc.c ; ce script
#   suppose l'interface « tomc build <source.tom> -o <exe> --manifest <fichier.json> »
#   et ne pourra tourner qu'après le câblage par le coordinateur
#   (cmd_build dans compiler/driver/tomc.c + Makefile + spec/cli.toml).
#   Vérifie : (a) build avec manifeste, JSON valide, les trois SHA-256
#   correspondent à sha256sum du source, du C produit (--emit-c) et du binaire ;
#   (b) déterminisme : deux builds -> manifestes identiques octet pour octet ;
#   (c) aucun manifeste quand le build échoue ; (d) vecteurs SHA-256 connus ;
#   (e) la commande normalisée du manifeste (premier mot de TOM_CC, puis ses
#   options, puis les options fixes, sans aucun chemin temporaire).
set -u
TOMC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
pass=0; fail=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM

ok() { pass=$((pass + 1)); echo "PASS $1"; }
ko() { fail=$((fail + 1)); echo "FAIL $1"; }

# Champ JSON du manifeste (python3, déjà requis par le kit).
field() { python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))[sys.argv[2]])' "$1" "$2" 2>/dev/null; }

# --- (d) Vecteurs SHA-256 connus, testés seuls (module compiler/common/sha256.c).
cat > "$TMP/test_sha256.c" <<'EOF'
#include <stdio.h>
#include <string.h>
#include "compiler/common/sha256.h"
static int check(const char *label, const char *input, size_t len, const char *expected) {
    char got[65];
    tom_sha256((const unsigned char *)input, len, got);
    if (strcmp(got, expected) != 0) {
        printf("FAIL %s : obtenu %s, attendu %s\n", label, got, expected);
        return 1;
    }
    printf("PASS %s\n", label);
    return 0;
}
int main(void) {
    int fail = 0;
    static char million[1000000];
    memset(million, 'a', sizeof million);
    fail += check("vide", "", 0,
                  "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    fail += check("abc", "abc", 3,
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    fail += check("56 octets", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56,
                  "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    fail += check("un million de 'a'", million, sizeof million,
                  "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    return fail != 0;
}
EOF
if cc -std=c11 -Wall -Wextra -Wpedantic -Werror -I"$ROOT" -o "$TMP/test_sha256" \
        "$TMP/test_sha256.c" "$ROOT/compiler/common/sha256.c" 2> "$TMP/cc.err" \
   && "$TMP/test_sha256" > "$TMP/vectors.out" 2>&1; then
    ok "vecteurs SHA-256 (4/4)"
else
    ko "vecteurs SHA-256"; cat "$TMP/cc.err" "$TMP/vectors.out" 2>/dev/null | head -20
fi

# --- (a) Build avec manifeste, JSON valide, empreintes correctes.
mkdir -p "$TMP/b1"
cp "$ROOT/examples/hello/main.tom" "$TMP/b1/main.tom"
cd "$TMP/b1" || exit 2
if TOM_CC=cc "$TOMC" build main.tom -o prog --emit-c prog.c --manifest manifest.json \
        > "$TMP/b1.log" 2>&1; then
    ok "build avec --manifest (code 0)"
else
    ko "build avec --manifest (code 0)"; cat "$TMP/b1.log" | head -20
fi
if python3 -m json.tool manifest.json > /dev/null 2>&1; then ok "manifeste JSON valide"
else ko "manifeste JSON valide"; fi
check_hash() { # $1 : champ, $2 : fichier
    if [ ! -f "$2" ]; then ko "SHA-256 $1 (fichier $2 absent)"; return; fi
    got=$(field manifest.json "$1" 2>/dev/null)
    want=$(sha256sum "$2" | cut -d' ' -f1)
    if [ -n "$got" ] && [ "$got" = "$want" ]; then ok "SHA-256 $1"; else ko "SHA-256 $1 (manifeste $got, sha256sum $want)"; fi
}
check_hash source_sha256 main.tom
check_hash c_sha256 prog.c
check_hash binary_sha256 prog
[ "$(field manifest.json tomc)" = "1.0.0" ] && ok "champ tomc = 1.0.0" || ko "champ tomc = 1.0.0"
[ "$(field manifest.json target)" = "native" ] && ok "champ target = native" || ko "champ target = native"
[ "$(field manifest.json source)" = "main.tom" ] && ok "champ source = main.tom" || ko "champ source = main.tom"
[ "$(field manifest.json command)" = "cc -std=c11 -O2 -w -o prog programme.c -lm" ] \
    && ok "commande normalisée (TOM_CC=cc)" \
    || ko "commande normalisée (TOM_CC=cc) : $(field manifest.json command)"
if [ ! -f manifest.json ]; then
    ko "aucun chemin temporaire dans le manifeste (manifeste absent)"
elif grep -q '/tmp\|tomc-XXXXXX' manifest.json; then
    ko "aucun chemin temporaire dans le manifeste"
else
    ok "aucun chemin temporaire dans le manifeste"
fi

# --- (e) Options de TOM_CC reprises dans la commande normalisée.
mkdir -p "$TMP/b3"
cp "$ROOT/examples/hello/main.tom" "$TMP/b3/main.tom"
cd "$TMP/b3" || exit 2
if TOM_CC="cc -pipe" "$TOMC" build main.tom -o prog --emit-c prog.c --manifest manifest.json \
        > "$TMP/b3.log" 2>&1; then
    [ "$(field manifest.json command)" = "cc -pipe -std=c11 -O2 -w -o prog programme.c -lm" ] \
        && ok "commande normalisée (TOM_CC='cc -pipe')" \
        || ko "commande normalisée (TOM_CC='cc -pipe') : $(field manifest.json command)"
else
    ko "build avec TOM_CC='cc -pipe'"; cat "$TMP/b3.log" | head -20
fi

# --- (b) Déterminisme : second build identique, manifeste identique octet pour octet.
mkdir -p "$TMP/b2"
cp "$ROOT/examples/hello/main.tom" "$TMP/b2/main.tom"
cd "$TMP/b2" || exit 2
if TOM_CC=cc "$TOMC" build main.tom -o prog --emit-c prog.c --manifest manifest.json \
        > "$TMP/b2.log" 2>&1; then
    if cmp -s manifest.json "$TMP/b1/manifest.json"; then
        ok "déterminisme (manifestes identiques octet pour octet)"
    else
        ko "déterminisme (manifestes différents)"; diff "$TMP/b1/manifest.json" manifest.json | head -10
    fi
else
    ko "second build pour le déterminisme"; cat "$TMP/b2.log" | head -20
fi

# --- (c) Aucun manifeste quand le build échoue.
mkdir -p "$TMP/bad"
printf 'def main() -> Int:\n    return nom_inconnu\n' > "$TMP/bad/mauvais.tom"
cd "$TMP/bad" || exit 2
if TOM_CC=cc "$TOMC" build mauvais.tom -o prog --manifest manifest.json \
        > "$TMP/bad.log" 2>&1; then
    ko "build en échec (code non nul attendu)"
else
    ok "build en échec (code non nul)"
fi
if [ -e manifest.json ]; then ko "aucun manifeste après un build en échec"
else ok "aucun manifeste après un build en échec"; fi

cd "$ROOT" || exit 2
echo "manifeste : $pass PASS, $fail FAIL"
[ "$fail" -eq 0 ]
