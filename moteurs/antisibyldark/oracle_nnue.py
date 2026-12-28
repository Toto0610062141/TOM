#!/usr/bin/env python3
# Oracle indépendant du réseau reseau_tom.bin : mêmes conventions que le
# noyau Sybil (référence de sémantique), implémentation séparée en Python.
# Usage : oracle_nnue.py fen1 fen2 ...
import struct, sys

def load(path="reseau_tom.bin"):
    d = open(path, "rb").read()
    assert len(d) == (3072*256 + 256 + 4096 + 8) * 2, len(d)
    w1 = struct.unpack("<%dh" % (3072*256), d[:3072*256*2])
    b1 = struct.unpack("<256h", d[3072*256*2:3072*256*2+512])
    w2 = struct.unpack("<4096h", d[3072*256*2+512:3072*256*2+512+8192])
    b2 = struct.unpack("<8h", d[-16:])
    return w1, b1, w2, b2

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

def hidden(pieces, view, ctx, w1, b1):
    acc = list(b1)
    for sq, (color, fam) in pieces.items():
        i = feat_index(view, ctx, color, fam, sq)
        base = i * 256
        for j in range(256):
            acc[j] += w1[base + j]
    return [min(max(h, 0), 255) for h in acc]

def eval_fen(fen, w1, b1, w2, b2):
    parts = fen.split()
    placement, side = parts[0], parts[1]
    pieces = {}
    ranks = placement.split("/")
    for ri, rank in enumerate(ranks):
        r = 7 - ri
        f = 0
        for ch in rank:
            if ch.isdigit():
                f += int(ch)
            else:
                fam = "PNBRQK".index(ch.upper()) + 1
                color = 0 if ch.isupper() else 1
                pieces[r * 8 + f] = (color, fam)
                f += 1
    nb = len(pieces)
    wk = [sq for sq, (c, f) in pieces.items() if f == 6 and c == 0][0]
    bk = [sq for sq, (c, f) in pieces.items() if f == 6 and c == 1][0]
    c0, c1 = context(wk), context((7 - bk // 8) * 8 + bk % 8)
    h0 = hidden(pieces, 0, c0, w1, b1)
    h1 = hidden(pieces, 1, c1, w1, b1)
    ob = min((nb - 2) // 4, 7)
    som = 0
    # rangées 0..7 : camp au trait ; 8..15 : adverse
    if side == "w":
        stm, opp = h0, h1
    else:
        stm, opp = h1, h0
    for j in range(256):
        som += stm[j] * stm[j] * w2[ob * 512 + j]
        som += opp[j] * opp[j] * w2[ob * 512 + 256 + j]
    # division tronquee vers zero, comme en TOM
    def tdiv(a, b):
        q = abs(a) // abs(b)
        if (a < 0) != (b < 0):
            return -q
        return q
    return tdiv(som * 360, 4161600) + tdiv(b2[ob] * 360, 4096)

if __name__ == "__main__":
    w1, b1, w2, b2 = load()
    for fen in sys.argv[1:]:
        print(fen, "->", eval_fen(fen, w1, b1, w2, b2))
