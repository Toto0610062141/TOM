#!/usr/bin/env python3
# ==============================================================================
# Entraînement d'un réseau NNUE PROPRE à AntiSybilDark (Texel supervisé).
#
# Architecture et format IDENTIQUES à reseau_tom.bin (pour être remplaçable) :
#   w1: 3072 x 256 int16 (features HalfKP 4 seaux de roi), b1: 256 int16,
#   w2: 8 seaux x 512 int16 (256 stm + 256 adverse), b2: 8 int16.
# Inférence (miroir de oracle_nnue.py / reseau.tom) :
#   h = clip(b1 + somme w1[feat], 0, 255) par perspective (seaux de roi)
#   som = somme h_stm^2 * w2[ob,:256] + h_opp^2 * w2[ob,256:]
#   eval_cp = som * 360 / 4161600 + b2[ob] * 360 / 4096  (division tronquée)
# Perte Texel : MSE(sigmoid(eval_cp / K) - resultat), K = 400.
#
# Données : échantillon PGN de 5000 parties réelles (livre 1200-1700).
# Sortie : reseau_antisybildark.bin + rapport (MSE train/validation).
# ==============================================================================
import sys, os, math, time, struct, random
import numpy as np
import chess, chess.pgn

HERE = os.path.dirname(os.path.abspath(__file__))
PGN = r"C:\Users\drazi\livre-1200-1700\livre-1200-1700-echantillon.pgn"
OUT = os.path.join(HERE, "reseau_antisybildark.bin")

HIDDEN = 256
K_TEXEL = 400.0
SCALE_NUM = 360.0
SCALE_DEN = 4161600.0   # 255^2 * 64
B2_NUM, B2_DEN = 360.0, 4096.0
# plages de quantification du format (chargeur TOM SWAR)
W1_MIN, W1_MAX = -16384, 16383
W2_MIN, W2_MAX = -1024, 3071

# ---------------------------------------------------------------- features
def context(ksq):
    f = ksq % 8
    mir = 0
    if f > 3:
        f = 7 - f
        mir = 1
    r = ksq // 8
    s = 3
    if r == 0:
        s = f // 2
    elif r == 1:
        s = 2
    return s * 2 + mir

def feat_index(view, ctx, color, fam, sq):
    c = sq
    if view == 1:
        c = (7 - sq // 8) * 8 + sq % 8
    if ctx % 2 == 1:
        c = (c // 8) * 8 + 7 - c % 8
    camp = 0 if color == view else 1
    return (ctx // 2) * 768 + camp * 384 + (fam - 1) * 64 + c

def position_features(board):
    """Renvoie (F0, F1, ob) : features des deux perspectives + seau de sortie."""
    pieces = [(sq, p) for sq, p in board.piece_map().items()]
    nb = len(pieces)
    wk = board.king(chess.WHITE)
    bk = board.king(chess.BLACK)
    c0 = context(wk)
    c1 = context((7 - bk // 8) * 8 + bk % 8)
    F = []
    for view, ctx in ((0, c0), (1, c1)):
        feats = [feat_index(view, ctx, p.color, p.piece_type, sq) for sq, p in pieces]
        feats += [3072] * (32 - len(feats))   # 3072 = ligne zéro (hors W1)
        F.append(feats)
    ob = min((nb - 2) // 4, 7)
    return F[0], F[1], ob

def load_positions(max_pos=150000, every=2, min_ply=8):
    X0, X1, OB, R = [], [], [], []
    rng = random.Random(7)
    t0 = time.time()
    n_games = 0
    with open(PGN, encoding="utf-8", errors="replace") as f:
        while len(X0) < max_pos:
            g = chess.pgn.read_game(f)
            if g is None:
                break
            n_games += 1
            res = g.headers.get("Result", "*")
            if res not in ("1-0", "0-1", "1/2-1/2"):
                continue
            r_white = 1.0 if res == "1-0" else (0.0 if res == "0-1" else 0.5)
            board = g.board()
            for ply, mv in enumerate(g.mainline_moves()):
                board.push(mv)
                if ply + 1 < min_ply or (ply + 1) % every != 0:
                    continue
                f0, f1, ob = position_features(board)
                # résultat du point de vue du camp au trait
                r = r_white if board.turn == chess.WHITE else 1.0 - r_white
                X0.append(f0); X1.append(f1); OB.append(ob); R.append(r)
                if len(X0) >= max_pos:
                    break
    print(f"{n_games} parties, {len(X0)} positions en {time.time()-t0:.0f}s")
    return (np.array(X0, dtype=np.int32), np.array(X1, dtype=np.int32),
            np.array(OB, dtype=np.int32), np.array(R, dtype=np.float32))

# ---------------------------------------------------------------- modèle
class Net:
    def __init__(self, seed=1):
        rng = np.random.default_rng(seed)
        # init modérée : h = clip(b1+acc,0,255) ne doit pas saturer (h^2 amplifie)
        self.w1 = rng.normal(0, 5.0, (3072, HIDDEN)).astype(np.float32)
        self.b1 = rng.normal(0, 5.0, HIDDEN).astype(np.float32)
        self.w2 = rng.normal(0, 1.0, (8, 512)).astype(np.float32)
        self.b2 = rng.normal(0, 20.0, 8).astype(np.float32)

    def forward(self, F0, F1, OB):
        # F*: (N,32) avec 3072 = ligne zéro -> on ajoute une ligne nulle à w1
        w1e = np.vstack([self.w1, np.zeros((1, HIDDEN), np.float32)])
        h0 = np.clip(self.b1 + w1e[F0].sum(axis=1), 0, 255)
        h1 = np.clip(self.b1 + w1e[F1].sum(axis=1), 0, 255)
        w2 = self.w2[OB]                      # (N,512)
        som = (h0 * h0 * w2[:, :HIDDEN]).sum(1) + (h1 * h1 * w2[:, HIDDEN:]).sum(1)
        cp = som * SCALE_NUM / SCALE_DEN + self.b2[OB] * B2_NUM / B2_DEN
        return h0, h1, som, cp

def train(X0, X1, OB, R, epochs=4, batch=4096, lr=1e-3, grad_clip=5.0):
    net = Net()
    N = len(R)
    # Adam
    params = [net.w1, net.b1, net.w2, net.b2]
    m = [np.zeros_like(p) for p in params]
    v = [np.zeros_like(p) for p in params]
    step = 0
    rng = np.random.default_rng(3)
    for ep in range(epochs):
        t0 = time.time()
        idx = rng.permutation(N)
        tot_loss = 0.0
        for s in range(0, N, batch):
            b = idx[s:s+batch]
            F0, F1, ob, r = X0[b], X1[b], OB[b], R[b]
            h0, h1, som, cp = net.forward(F0, F1, ob)
            p = 1.0 / (1.0 + np.exp(-cp / K_TEXEL))
            loss = float(((p - r) ** 2).mean())
            tot_loss += loss * len(b)
            # rétropropagation
            dp = 2 * (p - r) / len(b) * p * (1 - p) / K_TEXEL   # dL/dcp
            dsom = dp * (SCALE_NUM / SCALE_DEN)
            db2 = dp * (B2_NUM / B2_DEN)
            w2b = net.w2[ob]                                     # (n,512)
            dh0 = 2 * h0 * w2b[:, :HIDDEN] * dsom[:, None]
            dh1 = 2 * h1 * w2b[:, HIDDEN:] * dsom[:, None]
            # clip: dérivée nulle hors [0,255]
            dh0 = np.where((h0 > 0) & (h0 < 255), dh0, 0.0).astype(np.float32)
            dh1 = np.where((h1 > 0) & (h1 < 255), dh1, 0.0).astype(np.float32)
            # w2 grads
            gw2 = np.zeros_like(net.w2)
            np.add.at(gw2, ob, np.hstack([h0 * h0, h1 * h1]) * dsom[:, None])
            gb2 = np.zeros_like(net.b2)
            np.add.at(gb2, ob, db2)
            # b1 / w1 grads via les features
            gb1 = dh0.sum(0) + dh1.sum(0)
            gw1 = np.zeros_like(net.w1)
            for k in range(32):
                c0 = F0[:, k]; m0 = c0 < 3072
                np.add.at(gw1, c0[m0], dh0[m0])
                c1 = F1[:, k]; m1 = c1 < 3072
                np.add.at(gw1, c1[m1], dh1[m1])
            grads = [gw1, gb1, gw2, gb2]
            # clipping global de la norme du gradient (stabilité avec h^2)
            gn = math.sqrt(sum(float((g * g).sum()) for g in grads))
            if gn > grad_clip:
                f = grad_clip / gn
                grads = [g * f for g in grads]
            step += 1
            for i, (prm, g) in enumerate(zip(params, grads)):
                m[i] = 0.9 * m[i] + 0.1 * g
                v[i] = 0.999 * v[i] + 0.001 * g * g
                mh = m[i] / (1 - 0.9 ** step)
                vh = v[i] / (1 - 0.999 ** step)
                prm -= lr * mh / (np.sqrt(vh) + 1e-8)
            # projection sur les plages de quantification
            net.w1[:] = np.clip(net.w1, W1_MIN, W1_MAX)
            net.b1[:] = np.clip(net.b1, W1_MIN, W1_MAX)
            net.w2[:] = np.clip(net.w2, W2_MIN, W2_MAX)
            net.b2[:] = np.clip(net.b2, -32768, 32767)
        print(f"epoch {ep+1}/{epochs} : MSE {tot_loss/N:.4f} en {time.time()-t0:.0f}s")
    return net

def evaluate(net, X0, X1, OB, R):
    p_all, r_all = [], []
    for s in range(0, len(R), 8192):
        b = slice(s, s + 8192)
        _, _, _, cp = net.forward(X0[b], X1[b], OB[b])
        p_all.append(1.0 / (1.0 + np.exp(-cp / K_TEXEL)))
        r_all.append(R[b])
    p = np.concatenate(p_all); r = np.concatenate(r_all)
    return float(((p - r) ** 2).mean())

def save(net, path):
    w1 = np.clip(np.rint(net.w1), W1_MIN, W1_MAX).astype("<i2")
    b1 = np.clip(np.rint(net.b1), W1_MIN, W1_MAX).astype("<i2")
    w2 = np.clip(np.rint(net.w2), W2_MIN, W2_MAX).astype("<i2")
    b2 = np.clip(np.rint(net.b2), -32768, 32767).astype("<i2")
    with open(path, "wb") as f:
        f.write(w1.tobytes())
        f.write(b1.tobytes())
        f.write(w2.tobytes())
        f.write(b2.tobytes())
    print("écrit", path, os.path.getsize(path), "octets")

def main():
    max_pos = int(sys.argv[1]) if len(sys.argv) > 1 else 120000
    epochs = int(sys.argv[2]) if len(sys.argv) > 2 else 4
    X0, X1, OB, R = load_positions(max_pos=max_pos)
    ntr = int(0.9 * len(R))
    net = train(X0[:ntr], X1[:ntr], OB[:ntr], R[:ntr], epochs=epochs)
    mse_tr = evaluate(net, X0[:ntr], X1[:ntr], OB[:ntr], R[:ntr])
    mse_va = evaluate(net, X0[ntr:], X1[ntr:], OB[ntr:], R[ntr:])
    print(f"MSE train {mse_tr:.4f} | validation {mse_va:.4f}")
    save(net, OUT)
    with open(os.path.join(HERE, "train_nnue_rapport.md"), "w", encoding="utf-8") as f:
        f.write(f"# Entraînement NNUE AntiSybilDark\n\npositions={len(R)} epochs={epochs}\n"
                f"MSE train={mse_tr:.4f} validation={mse_va:.4f}\nsortie={OUT}\n")

if __name__ == "__main__":
    main()
