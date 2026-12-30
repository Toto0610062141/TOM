#!/usr/bin/env python3
# Smoke test UCI des 6 moteurs (original + 5 variantes), en natif Windows.
import subprocess, pathlib

BASE = pathlib.Path(r"C:\Users\drazi\tomc-perf\moteurs\antisibyldark")
ENGINES = [
    ("AntiSybilDark", BASE / "antisibyldark.exe", str(BASE)),
    ("AntiSybil-Capital", BASE / "variantes/capital/antisibyl-capital.exe", str(BASE / "variantes/capital")),
    ("AntiSybil-Bulwark", BASE / "variantes/bulwark/antisibyl-bulwark.exe", str(BASE / "variantes/bulwark")),
    ("AntiSybil-Falcon", BASE / "variantes/falcon/antisibyl-falcon.exe", str(BASE / "variantes/falcon")),
    ("AntiSybil-Position", BASE / "variantes/position/antisibyl-position.exe", str(BASE / "variantes/position")),
    ("AntiSybil-Predator", BASE / "variantes/predator/antisibyl-predator.exe", str(BASE / "variantes/predator")),
]

FENS = [
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
]

def run(chemin, cwd, cmds):
    p = subprocess.run([str(chemin)], cwd=cwd, input=cmds, capture_output=True, text=True, timeout=60)
    return p.stdout

print(f"{'moteur':<22} {'id name':<26} " + " ".join(f"eval{i}" for i in range(len(FENS))) + "  bestmove")
for nom, exe, cwd in ENGINES:
    uci = run(exe, cwd, "uci\nquit\n")
    idname = [l for l in uci.splitlines() if l.startswith("id name")]
    idname = idname[0][8:] if idname else "?"
    uciok = "uciok" in uci
    evals = []
    for fen in FENS:
        out = run(exe, cwd, f"position fen {fen}\neval\nquit\n")
        ev = [l for l in out.splitlines() if l.startswith("eval ")]
        evals.append(ev[0][5:] if ev else "?")
    out = run(exe, cwd, "position startpos\ngo movetime 500\nquit\n")
    bm = [l for l in out.splitlines() if l.startswith("bestmove")]
    bm = bm[0].split()[1] if bm else "?"
    print(f"{nom:<22} {idname:<26} " + " ".join(f"{e:>5}" for e in evals) + f"  {bm}  uciok={uciok}")
