#!/bin/bash
# Construit le moteur vers ~/moteurs/bin et lance un petit test UCI.
set -e
TOMC=/mnt/c/Users/drazi/tomc-perf/build/tomc
cd /mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark
"$TOMC" check main.tom
TOM_CC='gcc -O3 -march=native' "$TOMC" build main.tom -o /root/moteurs/bin/antisibyldark
echo "BUILD OK"
