#!/usr/bin/env python3
# Compare l'inférence TOM à l'oracle Python sur un éventail de positions.
import subprocess, sys
sys.path.insert(0, ".")
from oracle_nnue import load, eval_fen

TOMC = "/mnt/c/Users/drazi/tomc-perf/build/tomc"
DIR = "/mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark"

FENS = [
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1",
    "8/8/8/8/8/4k3/4p3/4K3 w - - 0 1",
    "rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 2",
    "8/8/8/8/8/k1K5/8/1Q6 w - - 0 1",
    "r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 1 2",
    "2kr3r/ppp2ppp/2n1b3/1B1p4/3P4/2N5/PPP2PPP/R1B2RK1 b - - 0 10",
    "8/2p5/8/1P5r/1R3p1k/8/4P1P1/K7 b - - 0 1",
]

w1, b1, w2, b2 = load("reseau_tom.bin")
bad = 0
for fen in FENS:
    ref = eval_fen(fen, w1, b1, w2, b2)
    out = subprocess.run([TOMC, "run", "test_eval.tom", "--", fen, str(ref)],
                         cwd=DIR, capture_output=True, text=True).stdout.strip()
    status = "OK" if " OK" in out else "ECHEC"
    print(f"{status}  ref={ref:>7}  {out.split('eval=')[1].split()[0] if 'eval=' in out else '?':>7}  {fen}")
    if status == "ECHEC":
        bad += 1
print("TOUT EVAL OK" if bad == 0 else f"{bad} ECHECS")
