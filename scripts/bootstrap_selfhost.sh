#!/bin/sh
# Chaîne d'amorçage de tomc-sh (jalon 1.0, spec/selfhost.md §4 et §5).
#
# Usage : sh scripts/bootstrap_selfhost.sh [tomc] [répertoire de travail]
#   tomc : le bootstrap C11 (défaut : build/tomc).
#   répertoire de travail : défaut build/selfhost.
#
# Étapes :
#   stage0 = tomc (bootstrap C11)
#   stage0 compile selfhost/*.tom -> stage1.c -> stage1
#   stage1 compile selfhost/*.tom -> stage2.c -> stage2
#   stage2 compile selfhost/*.tom -> stage3.c
# Preuves :
#   1. point fixe : stage2.c et stage3.c identiques octet pour octet ;
#   2. identité des sorties stage1/stage2 sur les sources de tomc-sh
#      (stage1 régénère stage2.c à l'identique) ;
#   3. corpus tests/selfhost/ exécuté par stage2, en parité avec le
#      bootstrap (scripts/run_selfhost_tests.sh).
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
TOMC="${1:-$ROOT/build/tomc}"
case "$TOMC" in
    /*) ;;
    *) TOMC="$(cd "$(dirname "$TOMC")" && pwd)/$(basename "$TOMC")" ;;
esac
W="${2:-$ROOT/build/selfhost}"
mkdir -p "$W"
W=$(cd "$W" && pwd)
CCSH="${CC:-cc} -O1 -std=c11"
FAIL=0

etape() { echo "bootstrap : $1"; }
defaut() { echo "FAIL bootstrap : $1"; FAIL=1; }

etape "stage0 (bootstrap C11) compile tomc-sh -> stage1"
if ! "$TOMC" build "$ROOT/selfhost/main.tom" --emit-c "$W/stage1.c" -o "$W/stage1" > "$W/stage1.log" 2>&1; then
    defaut "stage1 : échec du bootstrap (voir $W/stage1.log)"
    tail -5 "$W/stage1.log"
    echo "auto-hébergement : 0 PASS, 1 FAIL"
    exit 1
fi

etape "stage1 compile tomc-sh -> stage2.c"
if ! (cd "$ROOT" && "$W/stage1" selfhost/main.tom "$W/stage2.c") > "$W/stage2.log" 2>&1; then
    defaut "stage2.c : échec de stage1 (voir $W/stage2.log)"
    tail -5 "$W/stage2.log"
    echo "auto-hébergement : 0 PASS, 1 FAIL"
    exit 1
fi
if ! $CCSH "$W/stage2.c" -o "$W/stage2" -lm > "$W/stage2_cc.log" 2>&1; then
    defaut "stage2 : le C de stage1 ne compile pas (voir $W/stage2_cc.log)"
    tail -5 "$W/stage2_cc.log"
    echo "auto-hébergement : 0 PASS, 1 FAIL"
    exit 1
fi

etape "stage2 compile tomc-sh -> stage3.c"
if ! (cd "$ROOT" && "$W/stage2" selfhost/main.tom "$W/stage3.c") > "$W/stage3.log" 2>&1; then
    defaut "stage3.c : échec de stage2 (voir $W/stage3.log)"
    tail -5 "$W/stage3.log"
    echo "auto-hébergement : 0 PASS, 1 FAIL"
    exit 1
fi

if cmp -s "$W/stage2.c" "$W/stage3.c"; then
    echo "PASS point fixe stage2.c == stage3.c"
else
    defaut "point fixe : stage2.c et stage3.c diffèrent"
fi
sha256sum "$W/stage2.c" "$W/stage3.c" | sed 's/^/bootstrap : sha256 /'

etape "identité stage1/stage2 sur les sources de tomc-sh"
if (cd "$ROOT" && "$W/stage1" selfhost/main.tom "$W/stage2b.c") > "$W/stage2b.log" 2>&1 && cmp -s "$W/stage2.c" "$W/stage2b.c"; then
    echo "PASS identité stage1/stage2 (sources de tomc-sh)"
else
    defaut "identité stage1/stage2 sur les sources de tomc-sh"
fi

etape "corpus d'auto-hébergement par stage2"
if ! sh "$ROOT/scripts/run_selfhost_tests.sh" "$W/stage2" "$TOMC"; then
    FAIL=1
fi

if [ $FAIL -eq 0 ]; then
    echo "auto-hébergement : PASS"
else
    echo "auto-hébergement : FAIL"
fi
[ $FAIL -eq 0 ]
