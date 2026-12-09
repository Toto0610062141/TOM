#!/usr/bin/env python3
"""Fuzzing du parser TOM à graine fixe (reproductible).

Usage : python3 scripts/fuzz_parser.py <tomparse> [itérations] [graine]

Volet A — robustesse (entrées aléatoires et mutations du corpus) :
  A1 code de sortie 0 ou 1, aucun rapport de sanitizer ;
  A2 sortie JSON valide ;
  A3 code 0 <=> aucun diagnostic d'erreur ; code 1 => au moins un diagnostic ;
  A4 tout code émis existe dans spec/diagnostics.toml ;
  A5 si le lexer a échoué, aucun diagnostic TOM-PARSE (politique OD-063) ;
  A6 déterminisme : deux exécutions donnent la même sortie.

Volet B — programmes valides générés depuis la grammaire :
  B1 tout programme généré est accepté (code 0) ;
  B2 oracle de priorité : chaque expression écrite entièrement parenthésée
     et avec le minimum de parenthèses (calculé indépendamment depuis
     spec/operators.toml) donne le même AST, positions et compteurs de
     parenthèses ignorés.
"""
import json
import os
import random
import re
import subprocess
import sys
import tempfile
import tomllib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

with open(os.path.join(ROOT, "spec", "operators.toml"), "rb") as f:
    OPS = tomllib.load(f)
with open(os.path.join(ROOT, "spec", "diagnostics.toml"), "rb") as f:
    CODES = {d["code"] for d in tomllib.load(f)["diagnostic"]}

LEVEL = {}
ASSOC = {}
for lvl in OPS["precedence"]:
    for op in lvl["operators"]:
        LEVEL[op] = lvl["level"]
        ASSOC[op] = lvl["associativity"]
BINOPS = [o for o in LEVEL if LEVEL[o] <= 50]
UNOPS = {"not": "not ", "unary-": "-", "unary+": "+"}
UNARY_LEVEL = LEVEL["not"]
POSTFIX_LEVEL = LEVEL["()"]

# ---------------------------------------------------------------- volet B

def gen_callable(rng, depth):
    """Base d'appel 0.3 : identifiant simple ou chaîne de membres sur un
    identifiant. Un appel sur une indexation (a[i](x)) est valide en TOM
    seulement si le contenu des crochets ne s'analyse pas comme un type :
    « a[i] » suivi de « ( » avec i identifiant serait réinterprété en
    appel générique (TOM-PARSE-001 si le callee n'est pas un identifiant
    simple, ou AST différent si c'en est un : a[T](x)). L'impression
    minimale et l'impression complète divergeraient alors : ces formes
    ne sont plus générées ici."""
    if depth <= 0 or rng.random() < 0.5:
        return ("atom", rng.choice(["a", "b", "x1", "_y", "f", "g"]))
    return ("member", gen_callable(rng, depth - 1), rng.choice(["f", "len", "value"]))


def gen_expr(rng, depth):
    """Arbre : ('atom', s) | ('bin', op, l, r) | ('un', op, e) | ('call', e, [args])
    | ('gcall', nom, [types], [args]) | ('member', e, name) | ('index', e, i)
    | ('try', e)."""
    if depth <= 0 or rng.random() < 0.25:
        return ("atom", rng.choice(["a", "b", "x1", "_y", "0", "42", "1_000", "0.5", '"s"', "true", "false"]))
    k = rng.random()
    if k < 0.55:
        op = rng.choice(BINOPS)
        l, r = gen_expr(rng, depth - 1), gen_expr(rng, depth - 1)
        if rng.random() < 0.3:  # favorise les chaînes de même niveau (associativité)
            same = [o for o in BINOPS if LEVEL[o] == LEVEL[op]]
            l = ("bin", rng.choice(same), l, gen_expr(rng, depth - 2))
        # Les comparaisons sont non associatives : un enfant comparaison est
        # toujours parenthésé à l'impression minimale, l'arbre reste valide.
        return ("bin", op, l, r)
    if k < 0.7:
        return ("un", rng.choice(list(UNOPS)), gen_expr(rng, depth - 1))
    base = gen_expr(rng, depth - 1)
    j = rng.randrange(5)
    if j == 0:
        # Appel simple : callee = identifiant ou chaîne de membres (0.3).
        return ("call", gen_callable(rng, depth - 1),
                [gen_expr(rng, depth - 2) for _ in range(rng.randrange(3))])
    if j == 1:
        return ("member", base, rng.choice(["f", "len", "value"]))
    if j == 2:
        return ("index", base, gen_expr(rng, depth - 2))
    if j == 3:
        return ("try", base)
    # Appel générique 0.3 (OD-007) : f[T](x), Pile[Int](x) — crochets
    # directement après un identifiant simple, identiques dans les deux
    # impressions.
    name = rng.choice(["f", "g", "identite", "Pile", "Choix", "array_new"])
    tys = [rng.choice(["Int", "Bool", "T", "Array[Int]", "Option[Int]"])
           for _ in range(rng.randrange(1, 3))]
    return ("gcall", name, tys, [gen_expr(rng, depth - 2) for _ in range(rng.randrange(3))])


def level_of(e):
    t = e[0]
    if t == "bin":
        return LEVEL[e[1]]
    if t == "un":
        return UNARY_LEVEL
    if t in ("call", "gcall", "member", "index", "try"):
        return POSTFIX_LEVEL
    return 100


def show(e, minimal):
    """Imprime e ; minimal=False parenthèse chaque sous-expression composée."""
    t = e[0]

    def sub(child, need):
        s = show(child, minimal)
        if (not minimal and child[0] != "atom") or (minimal and need):
            return "(" + s + ")"
        return s

    if t == "atom":
        return e[1]
    if t == "bin":
        op, l, r = e[1], e[2], e[3]
        L = LEVEL[op]
        if ASSOC[op] == "left":
            nl, nr = level_of(l) < L, level_of(r) <= L
        else:  # non associatif
            nl, nr = level_of(l) <= L, level_of(r) <= L
        return f"{sub(l, nl)} {op} {sub(r, nr)}"
    if t == "un":
        return UNOPS[e[1]] + sub(e[2], level_of(e[2]) < UNARY_LEVEL)
    if t == "gcall":
        return e[1] + "[" + ", ".join(e[2]) + "](" + ", ".join(show(a, minimal) for a in e[3]) + ")"
    base = sub(e[1], level_of(e[1]) < POSTFIX_LEVEL)
    if t == "call":
        return base + "(" + ", ".join(show(a, minimal) for a in e[2]) + ")"
    if t == "member":
        return base + "." + e[2]
    if t == "index":
        return base + "[" + show(e[2], minimal) + "]"
    return base + "?"


def gen_program(rng, minimal, exprs):
    """Programme valide ; exprs : expressions pré-générées, consommées dans l'ordre."""
    it = iter(exprs)
    lines = []

    def block(ind, depth):
        for _ in range(rng.randrange(2, 8)):
            k = rng.random()
            pad = " " * ind
            if depth < 3 and k < 0.2:
                kw = rng.choice(["if", "while", "for"])
                head = f"for v in {show(next(it), minimal)}" if kw == "for" else f"{kw} {show(next(it), minimal)}"
                lines.append(f"{pad}{head}:")
                block(ind + 4, depth + 1)
                if kw == "if" and rng.random() < 0.5:
                    lines.append(f"{pad}elif {show(next(it), minimal)}:")
                    block(ind + 4, depth + 1)
                if kw == "if" and rng.random() < 0.5:
                    lines.append(f"{pad}else:")
                    block(ind + 4, depth + 1)
            elif k < 0.45:
                mut = "mut " if rng.random() < 0.5 else ""
                ty = rng.choice(["", ": Int", ": Option[Int]", ": Result[Int, IoError]"])
                lines.append(f"{pad}let {mut}v{ty} = {show(next(it), minimal)}")
            elif k < 0.65:
                op = rng.choice(["=", "+=", "-=", "*=", "/="])
                lines.append(f"{pad}v {op} {show(next(it), minimal)}")
            elif k < 0.8:
                lines.append(f"{pad}{show(next(it), minimal)}")
            else:
                lines.append(f"{pad}return {show(next(it), minimal)}")

    for i in range(rng.randrange(2, 5)):
        pub = "pub " if rng.random() < 0.3 else ""
        lines.append(f"{pub}def f{i}(p: Int, q: Array[Int]) -> Int:")
        block(4, 0)
        lines.append("")
    return "\n".join(lines) + "\n"


STRIP = re.compile(r" parens=\d+| @\d+:\d+")


def run(tool, path, fmt):
    return subprocess.run([tool, "--format", fmt, path], capture_output=True, timeout=20)


def volet_b(tool, rng, tmp, n):
    fails = 0
    for i in range(n):
        exprs = [gen_expr(rng, rng.randrange(2, 7)) for _ in range(2000)]
        seed = rng.randrange(1 << 30)
        progs = [gen_program(random.Random(seed), m, exprs) for m in (False, True)]
        outs = []
        for k, prog in enumerate(progs):
            path = os.path.join(tmp, f"b{k}.tom")
            with open(path, "w", encoding="utf-8") as f:
                f.write(prog)
            r = run(tool, path, "test")
            if r.returncode != 0:
                fails += 1
                save("B1", prog, r.stdout.decode("utf-8", "replace"))
                break
            outs.append(STRIP.sub("", r.stdout.decode("utf-8")))
        else:
            if outs[0] != outs[1]:
                fails += 1
                save("B2", progs[1], "parenthèses minimales :\n" + progs[1] + "\nparenthèses complètes :\n" + progs[0])
        if fails >= 5:
            break
    return fails

# ---------------------------------------------------------------- volet A

SOUP = [b"def ", b"pub ", b"let ", b"mut ", b"return", b"if ", b"elif ", b"else", b"while ", b"for ", b" in ",
        b":", b"\n", b"    ", b"(", b")", b"[", b"]", b",", b".", b"?", b"x", b"f", b"1", b"2.5", b'"s"',
        b" + ", b" - ", b" * ", b" / ", b" % ", b" == ", b" < ", b" and ", b" or ", b"not ", b"-", b" = ",
        b" += ", b"->", b"Int", b"match", b"fn ", b"true", b"#c", b"~", b"  "]


def gen_a(rng, corpus):
    if rng.random() < 0.4:
        return b"".join(rng.choice(SOUP) for _ in range(rng.randrange(0, 120)))
    data = bytearray(rng.choice(corpus))
    for _ in range(rng.randrange(1, 8)):
        pos = rng.randrange(len(data) + 1)
        op = rng.randrange(3)
        if op == 0:
            data[pos:pos] = rng.choice(SOUP)
        elif op == 1 and data:
            del data[pos:pos + rng.randrange(1, 6)]
        elif data:
            data[min(pos, len(data) - 1)] = rng.choice(b"():\n ,=x1")
    return bytes(data)


def check_a(tool, data, path):
    with open(path, "wb") as f:
        f.write(data)
    r = run(tool, path, "json")
    if r.returncode not in (0, 1):
        return f"A1 code {r.returncode} : {r.stderr[-400:]!r}"
    if b"runtime error" in r.stderr or b"Sanitizer" in r.stderr:
        return f"A1 sanitizer : {r.stderr[-400:]!r}"
    try:
        doc = json.loads(r.stdout)
    except ValueError as e:
        return f"A2 JSON invalide : {e}"
    diags = doc["diagnostics"]
    errors = [d for d in diags if d["severity"] == "error"]
    if (r.returncode == 0) != (not errors) or doc["ok"] != (r.returncode == 0):
        return f"A3 code {r.returncode} incohérent ({len(errors)} erreurs)"
    for d in diags:
        if d["code"] not in CODES:
            return f"A4 code inconnu {d['code']}"
    if not doc["parsed"] and any(d["code"].startswith("TOM-PARSE") for d in diags):
        return "A5 diagnostic de parser malgré une erreur lexicale"
    if not doc["parsed"] and not any(d["code"].startswith("TOM-LEX") for d in diags):
        return "A5 parser non lancé sans erreur lexicale"
    r2 = run(tool, path, "test")
    r3 = run(tool, path, "test")
    if r2.stdout != r3.stdout:
        return "A6 sortie non déterministe"
    return None


FAILS = []


def save(tag, data, info=""):
    out = os.path.join(ROOT, "build-san", f"fuzz-parser-{tag}-{len(FAILS) + 1}.tom")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode("utf-8"))
    FAILS.append(out)
    print(f"ÉCHEC {tag} -> {out}\n{info[:600]}")


def main():
    tool = os.path.abspath(sys.argv[1])
    iterations = int(sys.argv[2]) if len(sys.argv) > 2 else 1500
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 20261209
    rng = random.Random(seed)
    corpus = []
    for d in ("tests/parser", "tests/accept", "tests/reject", "tests/blocked"):
        for name in sorted(os.listdir(os.path.join(ROOT, d))):
            if name.endswith(".tom") and not name.startswith("P116"):
                with open(os.path.join(ROOT, d, name), "rb") as f:
                    corpus.append(f.read() or b"\n")
    fa = 0
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "a.tom")
        for _ in range(iterations):
            data = gen_a(rng, corpus)
            err = check_a(tool, data, path)
            if err:
                fa += 1
                save("A", data, err)
                if fa >= 5:
                    break
        fb = volet_b(tool, rng, tmp, max(1, iterations // 5))
    print(f"fuzz parser : graine {seed}, volet A {iterations} entrées ({fa} échec(s)), "
          f"volet B {max(1, iterations // 5)} paires de programmes ({fb} échec(s))")
    sys.exit(1 if fa or fb else 0)


if __name__ == "__main__":
    main()
