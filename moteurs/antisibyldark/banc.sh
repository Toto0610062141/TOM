#!/bin/bash
# Banc de réglage : sur une suite de positions, mesure (1) les nœuds
# totaux pour atteindre la profondeur 10, (2) la profondeur atteinte en
# 500 ms. Arguments : nom puis des paires Nom=Valeur d'options UCI.
POSITIONS=(
    "r1bqkbnr/pppppppp/2n5/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 2"
    "r1bqkbnr/pp1pp1pp/2n5/2p5/3p4/2N5/PPPPPPPP/R1BQKBNR w KQkq - 0 4"
    "r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4"
    "r1bq1rk1/pp2ppbp/2np1np1/8/2BNP3/2N1B3/PPPQPPPP/R3K2R w KQ - 0 9"
    "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1"
    "8/2p5/3p4/KP5r/1R3p1k/8/6P1/8 w - - 0 1"
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"
)
nom="$1"
shift
OPTS=""
for paire in "$@"; do
    nomopt="${paire%%=*}"
    valopt="${paire##*=}"
    OPTS="$OPTS\nsetoption name $nomopt value $valopt"
done
cd /root/moteurs/bin
total_noeuds=0
total_prof=0
for fen in "${POSITIONS[@]}"; do
    n=$(printf "setoption name OwnBook value false${OPTS}\nposition fen %s\ngo depth 10\nquit\n" "$fen" | ./antisibyldark 2>&1 | grep "info depth 10" | head -1 | grep -o "nodes [0-9]*" | grep -o "[0-9]*")
    total_noeuds=$((total_noeuds + n))
    p=$(printf "setoption name OwnBook value false${OPTS}\nposition fen %s\ngo movetime 500\nquit\n" "$fen" | ./antisibyldark 2>&1 | grep "info depth" | tail -1 | grep -o "depth [0-9]*" | grep -o "[0-9]*")
    total_prof=$((total_prof + p))
done
echo "$nom : noeuds(d10)=$total_noeuds  profondeur(500ms)=$total_prof"
