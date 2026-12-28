#!/bin/bash
# Profil gprof du moteur : build -pg puis recherche profonde.
set -e
TOMC=/mnt/c/Users/drazi/tomc-perf/build/tomc
cd /mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark
TOM_CC="gcc -O3 -pg" "$TOMC" build main.tom -o /root/moteurs/bin/asd_prof
echo "BUILD OK"
cd /root/moteurs/bin
printf "setoption name OwnBook value false\nposition startpos\ngo depth 12\nquit\n" | ./asd_prof > /dev/null 2>&1
gprof ./asd_prof gmon.out --flat-profile 2>/dev/null | head -30
