#!/bin/bash
# Construit le moteur AntiSybilDark.
# Fonctionne sous WSL (sortie ~/moteurs/bin) et sous Git Bash natif
# (sortie dans le dossier du moteur, à côté de reseau_tom.bin).
# ATTENTION : sous Windows avec gcc 16.2 (MinGW), NE PAS utiliser
# -march=native : le code SWAR du réseau est mal compilé (segfault
# en recherche, reproduit 5/5). -O3 seul est sûr et équivalent.

set -e

if [ -d /mnt/c ] && [ -n "$WSL_DISTRO_NAME" ] || grep -qi microsoft /proc/version 2>/dev/null; then
    # ---- WSL
    TOMC=/mnt/c/Users/drazi/tomc-perf/build/tomc
    cd /mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark
    OUT=/root/moteurs/bin/antisibyldark
    TOM_CC='gcc -O3 -march=native'
else
    # ---- Git Bash natif (tomc installé sur Windows)
    TOMC=tomc
    cd "$(dirname "$0")"
    OUT=./antisibyldark.exe
    TOM_CC='gcc -O3 -static'
fi

"$TOMC" check main.tom
TOM_CC="$TOM_CC" "$TOMC" build main.tom -o "$OUT" --link bitops.c
echo "BUILD OK : $OUT"
