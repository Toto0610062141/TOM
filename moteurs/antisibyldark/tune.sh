#!/bin/bash
# Tunage glouton : chaque candidat joue 20 parties contre Sybil.
# On lance deux matchs en parallèle (2 cœurs chacun restent libres).
cd /mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark
M="python3 matchs.py --games 20 --base 250 --inc 30 --threads 1"

run_match() {
    nom="$1"; shift
    echo "=== $nom ==="
    $M "$@" 2>&1 | grep -E "BILAN|score|Elo"
}

case "$1" in
    pair1)
        run_match "LMRBase896" --opt-a LMRBase=896 > /tmp/tune1.log 2>&1 &
        run_match "Aspi20" --opt-a Aspi=20 > /tmp/tune2.log 2>&1 &
        wait
        cat /tmp/tune1.log /tmp/tune2.log
        ;;
    pair2)
        run_match "FutMargin200" --opt-a FutMargin=200 > /tmp/tune3.log 2>&1 &
        run_match "LMPBase8" --opt-a LMPBase=8 > /tmp/tune4.log 2>&1 &
        wait
        cat /tmp/tune3.log /tmp/tune4.log
        ;;
    pair3)
        run_match "RFPMargin120" --opt-a RFPMargin=120 > /tmp/tune5.log 2>&1 &
        run_match "NMPBase4" --opt-a NMPBase=4 > /tmp/tune6.log 2>&1 &
        wait
        cat /tmp/tune5.log /tmp/tune6.log
        ;;
    base)
        run_match "base" > /tmp/tune0.log 2>&1
        cat /tmp/tune0.log
        ;;
esac
