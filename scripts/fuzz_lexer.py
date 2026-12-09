#!/usr/bin/env python3
"""Fuzzing du lexer TOM à graine fixe (reproductible).

Usage : python3 scripts/fuzz_lexer.py <tomlex> [itérations] [graine]

Entrées : octets aléatoires, texte TOM aléatoire, mutations du corpus.
Propriétés vérifiées sur chaque entrée :
  P1 code de sortie 0 ou 1, aucun rapport de sanitizer sur stderr ;
  P2 la sortie JSON est valide ;
  P3 le dernier token est EOF et il est unique ;
  P4 INDENT et DEDENT s'équilibrent ;
  P5 les offsets sont croissants et restent dans le fichier ;
  P6 code 0 <=> aucun diagnostic d'erreur et aucun token ERROR.
Un contre-exemple est écrit dans build-san/fuzz-failure-<n>.tom.
"""
import json
import os
import random
import subprocess
import sys
import tempfile

ALPHABET = [b"def ", b"let ", b"mut ", b"return ", b"if ", b"elif ", b"else", b":", b"\n", b"    ",
            b"  ", b"\t", b"(", b")", b"[", b"]", b"x", b"_y", b"42", b"1_0", b"3.14", b"0x1", b"1e5",
            b'"', b'"s"', b"\\", b"\\n", b"#", b"## doc", b"==", b"!=", b"->", b"+=", b"%", b"?", b".",
            b"~", b"!", b"&&", b"\r\n", b"\r", b"\x00", b"\xc3\xa9", b"\xff", b"\xed\xa0\x80",
            b"\xef\xbb\xbf", b"fn ", b"match ", b",", b" ", b"18446744073709551616"]


def gen(rng, corpus):
    kind = rng.randrange(3)
    if kind == 0:
        return bytes(rng.randrange(256) for _ in range(rng.randrange(0, 200)))
    if kind == 1:
        return b"".join(rng.choice(ALPHABET) for _ in range(rng.randrange(0, 80)))
    data = bytearray(rng.choice(corpus))
    for _ in range(rng.randrange(1, 8)):
        op = rng.randrange(3)
        pos = rng.randrange(len(data) + 1)
        if op == 0:
            data[pos:pos] = rng.choice(ALPHABET)
        elif op == 1 and data:
            del data[pos:pos + rng.randrange(1, 4)]
        elif data:
            data[min(pos, len(data) - 1)] = rng.randrange(256)
    return bytes(data)


def check(tomlex, data, path):
    with open(path, "wb") as f:
        f.write(data)
    r = subprocess.run([tomlex, "--format", "json", path], capture_output=True, timeout=10)
    if r.returncode not in (0, 1):
        return f"P1 code de sortie {r.returncode} : {r.stderr[-400:]!r}"
    if b"runtime error" in r.stderr or b"Sanitizer" in r.stderr:
        return f"P1 sanitizer : {r.stderr[-400:]!r}"
    try:
        doc = json.loads(r.stdout)
    except ValueError as e:
        return f"P2 JSON invalide : {e}"
    toks, diags = doc["tokens"], doc["diagnostics"]
    if not toks or toks[-1]["kind"] != "EOF" or sum(t["kind"] == "EOF" for t in toks) != 1:
        return "P3 EOF absent, mal placé ou multiple"
    depth = 0
    for t in toks:
        depth += (t["kind"] == "INDENT") - (t["kind"] == "DEDENT")
        if depth < 0:
            return "P4 DEDENT sans INDENT"
    if depth:
        return f"P4 déséquilibre INDENT/DEDENT ({depth})"
    last = 0
    for t in toks:
        if not (last <= t["offset"] <= t["end"] <= len(data)):
            return f"P5 position incohérente {t}"
        last = t["offset"]
    for d in diags:
        p = d["primary"]
        if not (0 <= p["offset"] <= p["end"] <= len(data)):
            return f"P5 position de diagnostic incohérente {d}"
    has_err = any(d["severity"] == "error" for d in diags) or any(t["kind"] == "ERROR" for t in toks)
    if (r.returncode == 0) == has_err:
        return f"P6 code {r.returncode} incohérent avec les erreurs ({has_err})"
    return None


def main():
    tomlex = os.path.abspath(sys.argv[1])
    iterations = int(sys.argv[2]) if len(sys.argv) > 2 else 3000
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 20261209
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    corpus = []
    for d in ("tests/lexer", "tests/accept", "tests/reject", "tests/blocked"):
        for name in sorted(os.listdir(os.path.join(root, d))):
            if name.endswith(".tom"):
                with open(os.path.join(root, d, name), "rb") as f:
                    corpus.append(f.read() or b"\n")
    rng = random.Random(seed)
    failures = 0
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "fuzz.tom")
        for i in range(iterations):
            data = gen(rng, corpus)
            err = check(tomlex, data, path)
            if err:
                failures += 1
                out = os.path.join(root, "build-san", f"fuzz-failure-{failures}.tom")
                os.makedirs(os.path.dirname(out), exist_ok=True)
                with open(out, "wb") as f:
                    f.write(data)
                print(f"ÉCHEC itération {i} : {err} -> {out}")
                if failures >= 5:
                    break
    print(f"fuzz : graine {seed}, {iterations} entrées, {failures} échec(s)")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
