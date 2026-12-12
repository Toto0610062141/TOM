#!/usr/bin/env python3
"""Fuzzing de std.json (TOM 1.4, OD-098) à graine fixe (reproductible).

Usage : python3 scripts/fuzz_json.py <tomc> [entrées] [graine]

Un programme témoin TOM est compilé une fois (backends c11 et llvm) :
il lit le fichier passé en argument par read_file_text ; si le
contenu n'est pas de l'UTF-8 valide, la lecture rend Err et le témoin
exerce quand même json.parse sur une chaîne vide. Sinon il exerce
parse, stringify, pretty et un second parse du texte regénéré.
Propriété vérifiée sur chaque entrée : le témoin termine avec le
code 0 — tout crash, tout code 101 (erreur d'exécution TOM) et toute
trace de sanitizer est un échec, sauvegardé dans un fichier
fuzz-json-echec-<n>.bin à côté du témoin.

Entrées : mutations (substitutions, insertions, suppressions
d'octets ASCII et de fragments JSON) de documents valides et
invalides, plus des assemblages aléatoires de fragments. Au moins
2 000 entrées par défaut. Résumé final : « fuzz json : N entrées,
0 crash ».
"""
import os
import random
import subprocess
import sys
import tempfile

TEMOIN = '''import std.json

def ligne(s: String):
    let _r = stdout_write(concat(s, "\\n"))

def exerce(t: String):
    match json.parse(t):
        Ok(v):
            let s = json.stringify(v)
            let _p = json.pretty(v)
            match json.parse(s):
                Ok(_):
                    ligne("ok")
                Err(e):
                    ligne(concat("reparse ", e.message))
        Err(e):
            ligne(concat(concat("err ", to_string(e.offset)), concat(" ", e.message)))

def main() -> Int:
    match arg(0):
        Some(chemin):
            match read_file_text(chemin):
                Ok(t):
                    exerce(t)
                Err(_):
                    exerce("")
        None:
            exerce("")
    return 0
'''

VALIDES = [
    b"null", b"true", b"false", b"0", b"-0", b"42", b"-17", b"2.5",
    b"-0.0", b"1e3", b"1E-9", b"9223372036854775807",
    b"-9223372036854775808", b"9223372036854775808", b"1e308",
    b"1e-999", b'"texte"', b'""', b'"a\\u0041b"', b'"\\ud83d\\ude00"',
    b'"caf\xc3\xa9 \xf0\x9f\x98\x80"', b'"\\"\\\\\\/\\b\\f\\n\\r\\t"',
    b"[]", b"[1, 2.5, null, true, \"x\"]", b"{}", b'{"k": 1, "k": 2}',
    b'{"a": [1, {"b": []}, {}], "c": "x"}', b"[[[[]]], {}, [{}]]",
    b"  [ 1 ,\t2 ]\r\n", b'{"cle": "v\\u00e9"}',
]
INVALIDES = [
    b"", b"   ", b"+1", b"01", b"1.", b"1e", b"1e+", b"-", b".5",
    b"tru", b"nulL", b"[1,]", b'{"a":1,}', b'{"a" 1}', b"{a:1}",
    b'"abc', b'"a\\x"', b'"\\u12"', b'"\\ud800"', b'"\\udc00"',
    b'"a\tb"', b"1e999", b"1 2", b"[1 2]", b"[", b"{", b'"a\\',
    b"\x0b1", b"\x0c1",
]
FRAGMENTS = [
    b'"', b"\\", b"\\u", b"\\u0", b"\\ud800", b"\\udc00", b"\\n",
    b"[", b"]", b"{", b"}", b",", b":", b"0", b"9", b"-", b"+",
    b".", b"e", b"E", b"true", b"null", b"false", b" ", b"\t",
    b"\n", b"\r", b"\x00", b"\x1f", b"\x7f", b"\xff", b"\xc3",
    b"\xc3\xa9", b"\xf0\x9f\x98\x80", b"\xed\xa0\x80", b"a", b"\"\"",
    b"123456789012345678901234567890", b"e999", b"\\u0041",
]


def mute(rng, data):
    data = bytearray(data)
    for _ in range(rng.randrange(1, 6)):
        op = rng.randrange(3)
        if op == 0 and data:
            pos = rng.randrange(len(data))
            data[pos:pos] = rng.choice(FRAGMENTS)
        elif op == 1:
            pos = rng.randrange(len(data) + 1)
            data[pos:pos] = rng.choice(FRAGMENTS)
        elif op == 2 and data:
            pos = rng.randrange(len(data))
            del data[pos:pos + rng.randrange(1, 4)]
    return bytes(data)


def gen(rng, corpus):
    kind = rng.randrange(3)
    if kind == 0:
        return mute(rng, rng.choice(corpus))
    if kind == 1:
        return b"".join(rng.choice(FRAGMENTS) for _ in range(rng.randrange(0, 30)))
    return bytes(rng.randrange(256) for _ in range(rng.randrange(0, 60)))


def main():
    if len(sys.argv) < 2:
        print("usage : fuzz_json.py <tomc> [entrées] [graine]")
        return 2
    tomc = os.path.abspath(sys.argv[1])
    total = int(sys.argv[2]) if len(sys.argv) > 2 else 2500
    graine = int(sys.argv[3]) if len(sys.argv) > 3 else 20261212
    rng = random.Random(graine)
    corpus = VALIDES + INVALIDES
    tmp = tempfile.mkdtemp(prefix="fuzz-json-")
    src = os.path.join(tmp, "temoin.tom")
    with open(src, "w", encoding="utf-8") as f:
        f.write(TEMOIN)
    temoins = []
    for backend in ("c11", "llvm"):
        prog = os.path.join(tmp, "temoin-" + backend)
        r = subprocess.run([tomc, "build", src, "--backend", backend, "-o", prog],
                           capture_output=True, timeout=120)
        if r.returncode != 0:
            print("échec de compilation du témoin [%s] : %s"
                  % (backend, r.stderr.decode("utf-8", "replace")[:400]))
            return 1
        temoins.append(prog)
    entree = os.path.join(tmp, "entree.bin")
    echecs = 0
    for i in range(total):
        data = gen(rng, corpus)
        with open(entree, "wb") as f:
            f.write(data)
        for prog in temoins:
            r = subprocess.run([prog, entree], capture_output=True, timeout=10)
            if (r.returncode != 0 or b"TOM-RUN" in r.stderr
                    or b"runtime error" in r.stderr or b"Sanitizer" in r.stderr):
                echecs += 1
                copie = os.path.join(tmp, "fuzz-json-echec-%d.bin" % i)
                with open(copie, "wb") as f:
                    f.write(data)
                print("ÉCHEC entrée %d (%s) : code %s, stderr %r ; copie %s"
                      % (i, prog, r.returncode, r.stderr[-300:], copie))
                break
    print("fuzz json : %d entrées, %d crash" % (total, echecs))
    return 0 if echecs == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
