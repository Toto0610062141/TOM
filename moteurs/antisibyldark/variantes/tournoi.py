#!/usr/bin/env python3
# ==============================================================================
# Tournoi round-robin AntiSybilDark phase 5 (natif Windows).
# 6 moteurs (original + 5 variantes), G parties par appariement (couleurs
# alternées), cadence identique 300+50 ms, ouvertures identiques (startpos
# et une ouverture fixe par numéro de partie pour variété reproductible).
# Sortie : table W/D/L, score, Elo (logistique vs parité), nps moyen,
# profondeur moyenne, perfs Blancs/Noirs + rapport TOURNOI.md.
# ==============================================================================
import subprocess, pathlib, math, sys, time, itertools
import chess

BASE = pathlib.Path(r"C:\Users\drazi\tomc-perf\moteurs\antisibyldark")
ENGINES = [
    ("AntiSybilDark",       BASE / "antisibyldark.exe",                              str(BASE)),
    ("AntiSybil-Capital",   BASE / "variantes/capital/antisibyl-capital.exe",        str(BASE / "variantes/capital")),
    ("AntiSybil-Bulwark",   BASE / "variantes/bulwark/antisibyl-bulwark.exe",        str(BASE / "variantes/bulwark")),
    ("AntiSybil-Falcon",    BASE / "variantes/falcon/antisibyl-falcon.exe",          str(BASE / "variantes/falcon")),
    ("AntiSybil-Position",  BASE / "variantes/position/antisibyl-position.exe",      str(BASE / "variantes/position")),
    ("AntiSybil-Predator",  BASE / "variantes/predator/antisibyl-predator.exe",      str(BASE / "variantes/predator")),
]

BASE_MS, INC_MS = 300, 50
GAMES_PER_PAIR = 2          # 2 parties par appariement (couleurs alternées)
MAX_PLIES = 160
# ouvertures de départ (coups UCI) pour varier, reproductibles par graine
OPENINGS = [
    [],                                   # startpos
    ["e2e4", "e7e5"],
    ["d2d4", "d7d5"],
    ["c2c4", "g8f6"],
    ["g1f3", "d7d5", "c2c4", "e7e6"],
    ["e2e4", "c7c5"],
]

class Moteur:
    def __init__(self, chemin, cwd, nom):
        self.nom = nom
        self.p = subprocess.Popen([str(chemin)], cwd=cwd, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, text=True, bufsize=1)
        self.p.stdin.write("uci\nsetoption name OwnBook value false\nsetoption name Hash value 16\nisready\n")
        self.p.stdin.flush()
        while True:
            l = self.p.stdout.readline()
            if l.strip() == "readyok":
                break

    def send(self, s):
        self.p.stdin.write(s + "\n")
        self.p.stdin.flush()

    def bestmove(self, board, wtime, btime):
        mv = ""
        if board.fen() != chess.STARTING_FEN:
            mv = " moves " + " ".join(m.uci() for m in board.move_stack)
        t0 = time.time()
        self.send(f"position {'fen ' + board.fen() if board.fen() != chess.STARTING_FEN else 'startpos'}{mv}")
        self.send(f"go wtime {wtime} btime {btime} winc {INC_MS} binc {INC_MS}")
        nps, depth = 0, 0
        while True:
            l = self.p.stdout.readline()
            if not l:
                return None, 0, 0, time.time() - t0
            l = l.strip()
            if l.startswith("info ") and " nps " in l:
                for tok in l.split():
                    pass
                try:
                    nps = int(l.split(" nps ")[1].split()[0])
                    depth = int(l.split(" depth ")[1].split()[0])
                except Exception:
                    pass
            if l.startswith("bestmove"):
                return l.split()[1], nps, depth, time.time() - t0

    def quit(self):
        try:
            self.send("quit")
            self.p.wait(timeout=5)
        except Exception:
            self.p.kill()

def jouer_partie(blanc, noir, ouverture, num):
    board = chess.Board()
    for u in ouverture:
        board.push(chess.Move.from_uci(u))
    w = Moteur(blanc[1], blanc[2], blanc[0])
    b = Moteur(noir[1], noir[2], noir[0])
    wt = bt = BASE_MS
    result = None      # 1 = blanc gagne, 0.5 = nulle, 0 = noir gagne
    stats = {"nps": [], "depth": []}
    for ply in range(MAX_PLIES):
        if board.is_game_over():
            result = 1.0 if board.outcome().winner == chess.WHITE else (0.0 if board.outcome().winner == chess.BLACK else 0.5)
            break
        eng, time_ms = (w, wt) if board.turn == chess.WHITE else (b, bt)
        bm, nps, depth, dur = eng.bestmove(board, wt, bt)
        if bm is None or dur > 10 * (BASE_MS / 1000) + 5:
            result = 0.0 if board.turn == chess.WHITE else 1.0  # forfait temps
            break
        try:
            m = chess.Move.from_uci(bm)
            if m not in board.legal_moves:
                result = 0.0 if board.turn == chess.WHITE else 1.0
                break
            board.push(m)
        except Exception:
            result = 0.0 if board.turn == chess.WHITE else 1.0
            break
        if board.turn == chess.WHITE:
            bt = max(0, bt + INC_MS - int(dur * 1000))
        else:
            wt = max(0, wt + INC_MS - int(dur * 1000))
        stats["nps"].append(nps)
        stats["depth"].append(depth)
    if result is None:
        result = 0.5
    w.quit(); b.quit()
    return result, stats

def main():
    games = int(sys.argv[1]) if len(sys.argv) > 1 else GAMES_PER_PAIR
    res = {n: {"V": 0, "N": 0, "D": 0, "Vb": 0, "Db": 0, "nps": [], "depth": []} for _, _, n in [(0,0,e[0]) for e in ENGINES]}
    for _, exe, cwd in ENGINES:
        pass
    noms = [e[0] for e in ENGINES]
    table = {n: dict(V=0, N=0, D=0, Vb=0, Db=0, nps=[], depth=[]) for n in noms}
    paire_num = 0
    for i, j in itertools.combinations(range(len(ENGINES)), 2):
        for g in range(games):
            paire_num += 1
            blanc, noir = (ENGINES[i], ENGINES[j]) if g % 2 == 0 else (ENGINES[j], ENGINES[i])
            ouv = OPENINGS[paire_num % len(OPENINGS)]
            r, stats = jouer_partie(blanc, noir, ouv, paire_num)
            wb, wn = blanc[0], noir[0]
            if r == 1.0:
                table[wb]["V"] += 1; table[wb]["Vb"] += 1; table[wn]["D"] += 1; table[wn]["Db"] += 1
            elif r == 0.0:
                table[wn]["V"] += 1; table[wn]["Db"] += 1; table[wb]["D"] += 1; table[wb]["Vb"] += 1
            else:
                table[wb]["N"] += 1; table[wn]["N"] += 1
            table[wb]["nps"] += stats["nps"]; table[wb]["depth"] += stats["depth"]
            table[wn]["nps"] += stats["nps"]; table[wn]["depth"] += stats["depth"]
            print(f"[{paire_num}] {wb} vs {wn} : {r}")
    # rapport
    lignes = []
    lignes.append("# TOURNOI AntiSybilDark phase 5\n")
    lignes.append(f"Cadence : {BASE_MS}+{INC_MS} ms, {games} parties par appariement, couleurs alternées, ouvertures fixes reproductibles.\n")
    lignes.append("| Moteur | V | N | D | Score | Elo vs parité | V Blancs | D Noirs | nps moy | prof moy |\n")
    lignes.append("|---|---|---|---|---|---|---|---|---|---|\n")
    for n in noms:
        t = table[n]
        tot = t["V"] + t["N"] + t["D"]
        score = (t["V"] + 0.5 * t["N"]) / tot if tot else 0
        elo = 400 * math.log10(score / (1 - score)) if 0 < score < 1 else (9999 if score == 1 else -9999)
        nps = sum(t["nps"]) // len(t["nps"]) if t["nps"] else 0
        dep = sum(t["depth"]) / len(t["depth"]) if t["depth"] else 0
        lignes.append(f"| {n} | {t['V']} | {t['N']} | {t['D']} | {score:.3f} | {elo:+.0f} | {t['Vb']} | {t['Db']} | {nps} | {dep:.1f} |\n")
    lignes.append("\nElo vs parité = 400xlog10(score/(1-score)) (0 = score 0.5). nps et profondeur relevés sur les lignes info UCI.\n")
    rapport = "".join(lignes)
    print(rapport)
    (BASE / "variantes" / "TOURNOI.md").write_text(rapport, encoding="utf-8")
    print("rapport écrit : variantes/TOURNOI.md")

if __name__ == "__main__":
    main()
