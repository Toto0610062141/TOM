#!/usr/bin/env python3
# Croise le divide d'AntiSybilDark avec python-chess et descend vers la
# première divergence : imprime la position FEN fautive et le coup problème.
import subprocess, sys, chess

TOMC = "/mnt/c/Users/drazi/tomc-perf/build/tomc"
DIR = "/mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark"

def divide_tom(fen, depth):
    out = subprocess.run([TOMC, "run", "test_divide.tom", "--", fen, str(depth)],
                         cwd=DIR, capture_output=True, text=True).stdout
    res = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[0] != "total":
            res[parts[0]] = int(parts[1])
    return res

def divide_ref(board, depth):
    res = {}
    for m in board.legal_moves:
        board.push(m)
        res[m.uci()] = board.legal_moves.count() if depth == 1 else perft_ref(board, depth - 1)
        board.pop()
    return res

def perft_ref(board, depth):
    if depth == 0:
        return 1
    n = 0
    for m in board.legal_moves:
        board.push(m)
        n += perft_ref(board, depth - 1)
        board.pop()
    return n

def diff(fen, depth, path):
    board = chess.Board(fen)
    tom = divide_tom(fen, depth)
    ref = divide_ref(board, depth)
    for uci in ref:
        if uci not in tom:
            print(f"MANQUANT: {' '.join(path)} -> {uci}  FEN={fen}")
            return True
        if tom[uci] != ref[uci]:
            board.push(chess.Move.from_uci(uci))
            if depth - 1 <= 1:
                print(f"DIFF FEUILLE: {' '.join(path + [uci])} tom={tom[uci]} ref={ref[uci]} FEN={fen}")
                # montre les coups des deux côtés
                child = fen_after(fen, uci)
                return True
            return diff(board.fen(), depth - 1, path + [uci])
    for uci in tom:
        if uci not in ref:
            print(f"EN TROP: {' '.join(path)} -> {uci}  FEN={fen}")
            return True
    return False

def fen_after(fen, uci):
    b = chess.Board(fen)
    b.push(chess.Move.from_uci(uci))
    return b.fen()

if __name__ == "__main__":
    fen = sys.argv[1] if len(sys.argv) > 1 else chess.STARTING_FEN
    depth = int(sys.argv[2]) if len(sys.argv) > 2 else 4
    if not diff(fen, depth, []):
        print("ACCORD PARFAIT", fen, depth)
