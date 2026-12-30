#!/usr/bin/env python3
# ==============================================================================
# Chaîne de tuning Texel pour AntiSybilDark (phase 5, natif Windows).
#
#   python texel.py gen --games 10            -> positions.epd (auto-jeu)
#   python texel.py eval --engine <exe> --cwd <dir> [--opt N=V ...]
#                                             -> evals.json
#   python texel.py fit  [--evals evals.json] -> texel_report.md + poids
#
# Principe : l'évaluation du moteur est linéaire en les 5 poids de style
# (bonus = somme poids_i * f_i(features)), donc eval(w) = base + somme w_i *
# delta_i, avec delta_i obtenu par une requête "eval" par poids. On ajuste
# ensuite l'échelle k (sigmoïde(eval/k) vs résultat) puis les poids par
# descente de coordonnées, avec split 80/20 train/validation.
# ==============================================================================
import subprocess, pathlib, json, math, random, sys, time
import chess

BASE = pathlib.Path(r"C:\Users\drazi\tomc-perf\moteurs\antisibyldark")
HERE = BASE / "variantes"
STYLES = ["Simplif", "Securite", "Initiative", "Structure", "Tactique"]

# ---------------------------------------------------------------- génération
def auto_jeu(engine, cwd, graine, max_plies=120):
    random.seed(graine)
    p = subprocess.Popen([str(engine)], cwd=cwd, stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, text=True, bufsize=1)
    p.stdin.write("uci\nsetoption name OwnBook value false\nisready\n")
    p.stdin.flush()
    while p.stdout.readline().strip() != "readyok":
        pass
    board = chess.Board()
    fens = []
    while not board.is_game_over() and len(board.move_stack) < max_plies:
        p.stdin.write(f"position fen {board.fen()}\ngo movetime 120\n")
        p.stdin.flush()
        bm = None
        while True:
            l = p.stdout.readline()
            if not l:
                break
            if l.startswith("bestmove"):
                bm = l.split()[1]
                break
        if bm is None or chess.Move.from_uci(bm) not in board.legal_moves:
            break
        if len(board.move_stack) % 4 == 0:
            fens.append(board.fen())
        board.push(chess.Move.from_uci(bm))
    p.stdin.write("quit\n")
    p.stdin.flush()
    p.wait(timeout=5)
    if board.is_game_over():
        o = board.outcome()
        res = 1.0 if o.winner == chess.WHITE else (0.0 if o.winner == chess.BLACK else 0.5)
    else:
        res = 0.5
    return fens, res

def cmd_gen(nb_games):
    engine = BASE / "antisibyldark.exe"
    pos = []
    for g in range(nb_games):
        fens, res = auto_jeu(engine, str(BASE), graine=1000 + g)
        for f in fens:
            pos.append((f, res))
        print(f"partie {g+1}/{nb_games} : {len(fens)} positions, résultat {res}")
    out = HERE / "positions.epd"
    with open(out, "w", encoding="utf-8") as f:
        for fen, res in pos:
            f.write(f"{fen} ; result={res}\n")
    print(f"{len(pos)} positions -> {out}")

# ---------------------------------------------------------------- évaluation
def cmd_eval(engine, cwd, opts):
    path = pathlib.Path(engine)
    cwd = cwd or str(path.parent)
    positions = []
    for line in open(HERE / "positions.epd", encoding="utf-8"):
        line = line.strip()
        if not line:
            continue
        fen = line.split(" ; ")[0]
        res = float(line.split("result=")[1])
        positions.append((fen, res))
    p = subprocess.Popen([str(path)], cwd=cwd, stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, text=True, bufsize=1)
    init = "uci\nsetoption name OwnBook value false\n"
    for o in opts:
        init += f"setoption name {o}\n"
    init += "isready\n"
    p.stdin.write(init)
    p.stdin.flush()
    while p.stdout.readline().strip() != "readyok":
        pass

    def evals_with(extra_opts):
        # redémarre proprement : on envoie setoption puis eval position par position
        for o in extra_opts:
            p.stdin.write(f"setoption name {o}\n")
        p.stdin.flush()
        out = []
        for fen, _ in positions:
            p.stdin.write(f"position fen {fen}\neval\n")
            p.stdin.flush()
            while True:
                l = p.stdout.readline()
                if l.startswith("eval "):
                    out.append(int(l.split()[1]))
                    break
        return out

    base = evals_with([f"{s} value 0" for s in STYLES] + [f"{o}" for o in opts])
    deltas = {}
    for s in STYLES:
        vals = evals_with([f"{s} value 1"])
        deltas[s] = [v - b for v, b in zip(vals, base)]
        p.stdin.write("setoption name %s value 0\n" % s)
        p.stdin.flush()
    p.stdin.write("quit\n")
    p.stdin.flush()
    p.wait(timeout=5)
    data = {"positions": [f for f, _ in positions], "results": [r for _, r in positions],
            "base": base, "deltas": deltas}
    out = HERE / "evals.json"
    json.dump(data, open(out, "w"))
    print(f"{len(positions)} évaluations -> {out}")

# ---------------------------------------------------------------- fit
def sigmoid(x):
    return 1.0 / (1.0 + math.exp(-x))

def mse(k, evals, results):
    s = 0.0
    for e, r in zip(evals, results):
        d = sigmoid(e / k) - r
        s += d * d
    return s / len(evals)

def cmd_fit(path):
    data = json.load(open(path or HERE / "evals.json"))
    pos, res, base, deltas = data["positions"], data["results"], data["base"], data["deltas"]
    n = len(pos)
    idx = list(range(n))
    random.seed(42)
    random.shuffle(idx)
    ntr = int(0.8 * n)
    tr, va = idx[:ntr], idx[ntr:]

    def evals_w(w):
        # w : dict style -> poids
        return [base[i] + sum(w[s] * deltas[s][i] for s in STYLES) for i in range(n)]

    # 1) échelle k optimale à poids nuls
    best_k, best_m = None, 1e9
    k = 100.0
    while k <= 1200.0:
        m = mse(k, [base[i] for i in tr], [res[i] for i in tr])
        if m < best_m:
            best_m, best_k = m, k
        k += 25.0
    # 2) descente de coordonnées sur les poids (grille ±)
    w = {s: 0.0 for s in STYLES}
    grid = [0, 8, 16, 24, 32, 48, 64, 96]
    for it in range(3):
        for s in STYLES:
            best_v, best_m2 = w[s], 1e9
            for v in grid + [-x for x in grid if x]:
                w2 = dict(w); w2[s] = v
                m = mse(best_k, [evals_w(w2)[i] for i in tr], [res[i] for i in tr])
                if m < best_m2:
                    best_m2, best_v = m, v
            w[s] = best_v
    ev = evals_w(w)
    mtr = mse(best_k, [ev[i] for i in tr], [res[i] for i in tr])
    mva = mse(best_k, [ev[i] for i in va], [res[i] for i in va])
    # baseline : poids nuls
    btr = mse(best_k, [base[i] for i in tr], [res[i] for i in tr])
    bva = mse(best_k, [base[i] for i in va], [res[i] for i in va])
    rep = []
    rep.append("# Rapport Texel — AntiSybilDark phase 5\n")
    rep.append(f"Positions : {n} (train {len(tr)} / validation {len(va)}), résultats 1/0.5/0.\n")
    rep.append(f"Échelle optimale k = {best_k:.0f} cp (sigmoïde(eval/k) ~ résultat).\n")
    rep.append("| Poids | valeur ajustée |\n|---|---|\n")
    for s in STYLES:
        rep.append(f"| {s} | {w[s]:.0f} |\n")
    rep.append(f"\nMSE train : base {btr:.4f} -> ajusté {mtr:.4f} ; validation : base {bva:.4f} -> ajusté {mva:.4f}.\n")
    rep.append("\n(Interprétation : MSE proche de 0.25 = aucune information ; plus bas = meilleure corrélation eval/résultat.)\n")
    txt = "".join(rep)
    print(txt)
    (HERE / "texel_report.md").write_text(txt, encoding="utf-8")
    json.dump({"k": best_k, "weights": w}, open(HERE / "texel_weights.json", "w"))

if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "gen":
        cmd_gen(int(sys.argv[sys.argv.index("--games") + 1]) if "--games" in sys.argv else 10)
    elif cmd == "eval":
        e = sys.argv[sys.argv.index("--engine") + 1]
        c = sys.argv[sys.argv.index("--cwd") + 1] if "--cwd" in sys.argv else None
        opts = sys.argv[sys.argv.index("--opt") + 1:] if "--opt" in sys.argv else []
        cmd_eval(e, c, [o.replace("=", " value ") for o in opts])
    elif cmd == "fit":
        cmd_fit(HERE / "evals.json")
    else:
        print(__doc__)
