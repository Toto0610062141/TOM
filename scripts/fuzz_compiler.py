#!/usr/bin/env python3
"""Test différentiel du compilateur TOM : tomc contre un interpréteur de référence.

Usage : python3 scripts/fuzz_compiler.py <tomc> [programmes] [graine]

Le générateur produit des programmes TOM 0.1 bien typés sous forme d'arbre ;
le même arbre est (1) imprimé en TOM puis compilé et exécuté par tomc, et
(2) exécuté par l'interpréteur ci-dessous, écrit indépendamment à partir des
règles ratifiées :
  OD-053 arithmétique entière vérifiée (TOM-RUN-001) ;
  OD-002 division tronquée vers zéro, reste du signe du dividende,
         division par zéro TOM-RUN-002, INT_MIN / -1 TOM-RUN-001 ;
  OD-048 évaluation de gauche à droite, and/or en court-circuit ;
  OD-040 code de sortie = valeur de main (0..255, sinon TOM-RUN-004) ;
  OD-049 Float IEEE-754.
  DR-04 (0.2) break/continue dans while : Break/Continue ; l'incrément du
  compteur synthétique est la première instruction du corps, donc un
  continue ne peut pas l'éviter.
  DR-03 (0.2) conversions numériques : int_to_float, float_to_int
  (troncature ; NaN, infini ou hors plage TOM-RUN-009), int_to_uint et
  uint_to_int (hors plage TOM-RUN-009). Les conversions vers ou depuis
  String (float_to_string, concat, parse_float…) ne sont pas modélisées :
  l'interpréteur ne connaît pas les chaînes ; elles sont couvertes par
  les tests RUN X029 à X032.
  DR-05 (0.2) opérations bit à bit sur UInt : bit_and, bit_or, bit_xor,
  bit_not, shl, shr (décalage supérieur ou égal à 64 : TOM-RUN-010).
Comparaison : sortie standard, code de sortie, et code TOM-RUN en cas d'erreur.
Un contre-exemple est écrit dans build/fuzz-compiler-<n>.tom.
"""
import math
import os
import random
import re
import subprocess
import sys
import tempfile

INT_MIN, INT_MAX = -(1 << 63), (1 << 63) - 1
UINT_MAX = (1 << 64) - 1


class RunError(Exception):
    def __init__(self, code):
        super().__init__(code)
        self.code = code


class Return(Exception):
    def __init__(self, value):
        super().__init__()
        self.value = value


class Break(Exception):
    pass


class Continue(Exception):
    pass

# ------------------------------------------------------------- sémantique


def check(ty, v):
    if ty == "Int" and not INT_MIN <= v <= INT_MAX:
        raise RunError("TOM-RUN-001")
    if ty == "UInt" and not 0 <= v <= UINT_MAX:
        raise RunError("TOM-RUN-001")
    return v


def tdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


def tmod(a, b):
    r = abs(a) % abs(b)
    return r if a >= 0 else -r


def fdiv(a, b):
    if b == 0.0:
        if a == 0.0 or math.isnan(a):
            return math.nan
        sign = math.copysign(1.0, a) * math.copysign(1.0, b)
        return math.inf * sign
    return a / b


def arith(op, ty, a, b):
    if ty == "Float":
        return {"+": lambda: a + b, "-": lambda: a - b, "*": lambda: a * b, "/": lambda: fdiv(a, b)}[op]()
    if op in ("/", "%"):
        if b == 0:
            raise RunError("TOM-RUN-002")
        if op == "/":
            return check(ty, tdiv(a, b))
        return tmod(a, b)
    return check(ty, {"+": a + b, "-": a - b, "*": a * b}[op])


class Interp:
    def __init__(self, prog):
        self.funcs = {f["name"]: f for f in prog}
        self.out = []

    def call(self, name, args):
        f = self.funcs[name]
        env = dict(zip([p for p, _ in f["params"]], args))
        try:
            self.block(f["body"], env)
        except Return as r:
            return r.value
        raise AssertionError("fonction sans return")

    def expr(self, e, env):
        k = e[0]
        if k == "lit":
            return e[2]
        if k == "var":
            return env[e[2]]
        if k == "neg":
            v = self.expr(e[1], env)
            return -v if e[2] == "Float" else check("Int", -v)
        if k == "not":
            return not self.expr(e[1], env)
        if k == "and":
            return self.expr(e[1], env) and self.expr(e[2], env)
        if k == "or":
            return self.expr(e[1], env) or self.expr(e[2], env)
        if k == "bin":
            a = self.expr(e[2], env)
            b = self.expr(e[3], env)
            return arith(e[1], e[4], a, b)
        if k == "cmp":
            a = self.expr(e[2], env)
            b = self.expr(e[3], env)
            return {"==": a == b, "!=": a != b, "<": a < b, "<=": a <= b, ">": a > b, ">=": a >= b}[e[1]]
        if k == "bit":  # DR-05 : bit_and/or/xor/not, shl, shr sur UInt
            fn = e[1]
            if fn == "bit_not":
                return (~self.expr(e[2], env)) & UINT_MAX
            a = self.expr(e[2], env)
            b = self.expr(e[3], env)
            if fn == "bit_and":
                return a & b
            if fn == "bit_or":
                return a | b
            if fn == "bit_xor":
                return a ^ b
            if b >= 64:
                raise RunError("TOM-RUN-010")
            if fn == "shl":
                return (a << b) & UINT_MAX
            return a >> b  # shr
        if k == "call":
            args = [self.expr(a, env) for a in e[2]]
            return self.call(e[1], args)
        if k == "abs":
            return check("Int", abs(self.expr(e[1], env)))
        if k == "conv":
            fn, a = e[1], self.expr(e[2], env)
            if fn == "int_to_float":
                return float(a)
            if fn == "float_to_int":
                if math.isnan(a) or math.isinf(a) or a >= 9223372036854775808.0 or \
                        a < -9223372036854775808.0:
                    raise RunError("TOM-RUN-009")
                return math.trunc(a)
            if fn == "int_to_uint":
                if a < 0:
                    raise RunError("TOM-RUN-009")
                return a
            if fn == "uint_to_int":
                if a > INT_MAX:
                    raise RunError("TOM-RUN-009")
                return a
            raise AssertionError(fn)
        raise AssertionError(k)

    def block(self, stmts, env):
        for s in stmts:
            self.stmt(s, env)

    def stmt(self, s, env):
        k = s[0]
        if k == "let":
            env[s[1]] = self.expr(s[4], env)
        elif k == "assign":
            v = self.expr(s[3], env)
            env[s[1]] = v if s[2] == "=" else arith(s[2][0], s[4], env[s[1]], v)
        elif k == "print_int":
            self.out.append(str(self.expr(s[1], env)))
        elif k == "print_bool":
            self.out.append("V" if self.expr(s[1], env) else "F")
        elif k == "mark":
            self.out.append(s[1])
        elif k == "if":
            for cond, body in s[1]:
                if self.expr(cond, env):
                    self.block(body, env)
                    return
            if s[2] is not None:
                self.block(s[2], env)
        elif k == "while":
            env[s[1]] = 0
            while env[s[1]] < s[2]:
                env[s[1]] = env[s[1]] + 1
                try:
                    self.block(s[3], env)
                except Break:
                    break
                except Continue:
                    continue
        elif k == "break":
            raise Break()
        elif k == "continue":
            raise Continue()
        elif k == "return":
            raise Return(self.expr(s[1], env))
        else:
            raise AssertionError(k)

# ------------------------------------------------------------- génération


class Gen:
    def __init__(self, rng):
        self.rng = rng
        self.n = 0
        self.funcs = []  # (nom, [types des paramètres], type de retour)

    def fresh(self, p):
        self.n += 1
        return f"{p}{self.n}"

    def lit(self, ty):
        r = self.rng
        if ty == "Int":
            return ("lit", ty, r.choice([0, 1, 2, 3, 7, -1, -5, 10, 100, 12345, -98765, 3037000499,
                                         INT_MAX, INT_MIN, r.randint(-1000, 1000)]))
        if ty == "UInt":
            return ("lit", ty, r.choice([0, 1, 2, 3, 5, 10, 255, 4294967296, INT_MAX,
                                         INT_MAX + 1, UINT_MAX, r.randint(0, 1000)]))
        if ty == "Float":
            return ("lit", ty, r.choice([0.0, 0.5, 1.0, 2.0, 3.25, 1000.0, 0.1,
                                         1.0e300, -1.0e300, 9223372036854775808.0]))
        return ("lit", ty, r.random() < 0.5)

    def anchored(self, e):
        """Vrai si l'expression n'est pas faite que de littéraux entiers (OD-043)."""
        k = e[0]
        if k == "lit":
            return False
        if k == "neg":
            return self.anchored(e[1])
        if k == "bin":
            return self.anchored(e[2]) or self.anchored(e[3])
        return True

    def expr(self, ty, scope, depth):
        r = self.rng
        vars_ = [n for n, (t, _) in scope.items() if t == ty]
        if depth <= 0 or r.random() < 0.2:
            if vars_ and r.random() < 0.6:
                return ("var", ty, r.choice(vars_))
            return self.lit(ty)
        if ty in ("Int", "UInt", "Float"):
            k = r.random()
            cands = [f for f in self.funcs if f[2] == ty]
            if k < 0.12 and cands:
                f = r.choice(cands)
                return ("call", f[0], [self.expr(t, scope, depth - 2) for t in f[1]], ty)
            if ty == "Int" and k < 0.2:
                return ("neg", self.expr(ty, scope, depth - 1), ty)
            if ty == "Float" and k < 0.2:
                return ("neg", self.expr(ty, scope, depth - 1), ty)
            if ty == "Int" and k < 0.25:
                return ("abs", self.expr(ty, scope, depth - 1))
            if k < 0.32:
                # Conversions numériques (DR-03).
                if ty == "Int":
                    src = r.choice(["Float", "UInt"])
                    return ("conv", "float_to_int" if src == "Float" else "uint_to_int",
                            self.expr(src, scope, depth - 1))
                if ty == "UInt":
                    return ("conv", "int_to_uint", self.expr("Int", scope, depth - 1))
                return ("conv", "int_to_float", self.expr("Int", scope, depth - 1))
            if ty == "UInt" and k < 0.40:  # opérations bit à bit (DR-05)
                fn = r.choice(["bit_and", "bit_or", "bit_xor", "shl", "shr"])
                if fn in ("shl", "shr"):
                    shift = ("lit", "UInt", r.choice([0, 1, 63, 64, 65, r.randint(0, 70)]))
                    return ("bit", fn, self.expr("UInt", scope, depth - 1), shift)
                return ("bit", fn, self.expr("UInt", scope, depth - 1),
                        self.expr("UInt", scope, depth - 1))
            if ty == "UInt" and k < 0.45:
                return ("bit", "bit_not", self.expr("UInt", scope, depth - 1), None)
            ops = ["+", "-", "*", "/"] + (["%"] if ty != "Float" else [])
            return ("bin", r.choice(ops), self.expr(ty, scope, depth - 1), self.expr(ty, scope, depth - 1), ty)
        # Bool
        k = r.random()
        if k < 0.15:
            return ("not", self.expr("Bool", scope, depth - 1))
        if k < 0.35:
            return (r.choice(["and", "or"]), self.expr("Bool", scope, depth - 1), self.expr("Bool", scope, depth - 1))
        cands = [f for f in self.funcs if f[2] == "Bool"]
        if k < 0.42 and cands:
            f = r.choice(cands)
            return ("call", f[0], [self.expr(t, scope, depth - 2) for t in f[1]], "Bool")
        t = r.choice(["Int", "UInt", "Float", "Bool", "Int"])
        ops = ["==", "!="] + (["<", "<=", ">", ">="] if t != "Bool" else [])
        a, b = self.expr(t, scope, depth - 1), self.expr(t, scope, depth - 1)
        if t == "UInt" and not (self.anchored(a) or self.anchored(b)):
            a = ("var", t, r.choice([n for n, (tt, _) in scope.items() if tt == t])) if any(
                tt == t for tt, _ in scope.values()) else None
            if a is None:  # pas de variable UInt : comparer deux Int
                t = "Int"
                a, b = self.expr(t, scope, depth - 1), self.expr(t, scope, depth - 1)
        return ("cmp", r.choice(ops), a, b)

    def block(self, scope, depth, ret, budget, loop=False):
        r = self.rng
        out = []
        scope = dict(scope)
        for _ in range(r.randrange(1, 5)):
            k = r.random()
            if k < 0.3:
                ty = r.choice(["Int", "UInt", "Float", "Bool", "Int"])
                name = self.fresh("v")
                mut = r.random() < 0.5
                out.append(("let", name, mut, ty, self.expr(ty, scope, 3)))
                scope[name] = (ty, mut)
            elif k < 0.45:
                muts = [(n, t) for n, (t, m) in scope.items() if m]
                if muts:
                    n, t = r.choice(muts)
                    ops = ["="] + (["+=", "-=", "*=", "/="] if t != "Bool" else [])
                    out.append(("assign", n, r.choice(ops), self.expr(t, scope, 3), t))
            elif k < 0.6:
                out.append(("print_int", self.expr("Int", scope, 3)))
            elif k < 0.7:
                out.append(("print_bool", self.expr("Bool", scope, 3)))
            elif k < 0.75:
                out.append(("mark", r.choice(["a", "b", "c"])))
            elif k < 0.87 and depth < 3:
                branches = [(self.expr("Bool", scope, 2), self.block(scope, depth + 1, ret, budget, loop))
                            for _ in range(r.randrange(1, 3))]
                els = self.block(scope, depth + 1, ret, budget, loop) if r.random() < 0.5 else None
                out.append(("if", branches, els))
            elif k < 0.95 and depth < 2:
                c = self.fresh("c")
                out.append(("while", c, r.randrange(0, 4),
                            self.block(scope, depth + 1, ret, budget, True)))
            elif loop and k < 0.98:
                # break/continue uniquement dans un while (DR-04) ; l'incrément
                # du compteur est la première instruction du corps, donc un
                # continue ne peut pas l'éviter et la boucle termine toujours.
                out.append((r.choice(["break", "continue"]),))
            elif ret and r.random() < 0.3:
                out.append(("return", self.expr(ret, scope, 3)))
        return out

    def program(self):
        r = self.rng
        prog = []
        for i in range(r.randrange(1, 4)):
            name = f"f{i}"
            params = [(self.fresh("p"), r.choice(["Int", "UInt", "Bool", "Float"])) for _ in range(r.randrange(0, 3))]
            ret = r.choice(["Int", "UInt", "Bool", "Float"])
            scope = {p: (t, False) for p, t in params}
            body = self.block(scope, 0, ret, 0)
            body.append(("return", self.expr(ret, scope, 3)))
            prog.append({"name": name, "params": params, "ret": ret, "body": body})
            self.funcs.append((name, [t for _, t in params], ret))
        body = self.block({}, 0, None, 0)
        body.append(("mark", "\n"))
        body.append(("return", ("lit", "Int", r.randrange(0, 256))))
        prog.append({"name": "main", "params": [], "ret": "Int", "body": body})
        return prog

# ------------------------------------------------------------- impression TOM


def show_float(v):
    """Littéral Float TOM : une fraction est obligatoire (OD-021), donc
    « 1e+300 » doit s'écrire « 1.0e+300 »."""
    s = repr(float(v))
    if "e" in s or "E" in s:
        mant, _, exp = s.partition("e") if "e" in s else s.partition("E")
        if "." not in mant:
            mant += ".0"
        return mant + "e" + exp
    if "." not in s:
        s += ".0"
    return s


def show(e):
    k = e[0]
    if k == "lit":
        v = e[2]
        if e[1] == "Bool":
            return "true" if v else "false"
        if e[1] == "Float":
            return show_float(v)
        return str(v)
    if k == "var":
        return e[2]
    if k == "neg":
        return f"(-{show(e[1])})"
    if k == "not":
        return f"(not {show(e[1])})"
    if k in ("and", "or"):
        return f"({show(e[1])} {k} {show(e[2])})"
    if k in ("bin", "cmp"):
        return f"({show(e[2])} {e[1]} {show(e[3])})"
    if k == "bit":
        if e[1] == "bit_not":
            return f"bit_not({show(e[2])})"
        return f"{e[1]}({show(e[2])}, {show(e[3])})"
    if k == "call":
        return f"{e[1]}({', '.join(show(a) for a in e[2])})"
    if k == "abs":
        return f"abs({show(e[1])})"
    if k == "conv":
        return f"{e[1]}({show(e[2])})"
    raise AssertionError(k)


def show_block(stmts, ind, lines):
    pad = " " * ind
    for s in stmts:
        k = s[0]
        if k == "let":
            lines.append(f"{pad}let {'mut ' if s[2] else ''}{s[1]}: {s[3]} = {show(s[4])}")
        elif k == "assign":
            lines.append(f"{pad}{s[1]} {s[2]} {show(s[3])}")
        elif k == "print_int":
            lines.append(f"{pad}stdout_write(to_string({show(s[1])}))")
        elif k == "print_bool":
            lines.append(f"{pad}if {show(s[1])}:")
            lines.append(f'{pad}    stdout_write("V")')
            lines.append(f"{pad}else:")
            lines.append(f'{pad}    stdout_write("F")')
        elif k == "mark":
            lit = s[1].replace("\n", "\\n")
            lines.append(f'{pad}stdout_write("{lit}")')
        elif k == "if":
            for i, (cond, body) in enumerate(s[1]):
                lines.append(f"{pad}{'if' if i == 0 else 'elif'} {show(cond)}:")
                show_block(body or [("mark", "")], ind + 4, lines)
            if s[2] is not None:
                lines.append(f"{pad}else:")
                show_block(s[2] or [("mark", "")], ind + 4, lines)
        elif k == "while":
            lines.append(f"{pad}let mut {s[1]} = 0")
            lines.append(f"{pad}while {s[1]} < {s[2]}:")
            lines.append(f"{pad}    {s[1]} += 1")
            show_block(s[3], ind + 4, lines)
        elif k == "break":
            lines.append(f"{pad}break")
        elif k == "continue":
            lines.append(f"{pad}continue")
        elif k == "return":
            lines.append(f"{pad}return {show(s[1])}")


def to_tom(prog):
    lines = []
    for f in prog:
        params = ", ".join(f"{p}: {t}" for p, t in f["params"])
        lines.append(f"def {f['name']}({params}) -> {f['ret']}:")
        show_block(f["body"], 4, lines)
        lines.append("")
    return "\n".join(lines)


def reference(prog):
    it = Interp(prog)
    try:
        v = it.call("main", [])
        if not 0 <= v <= 255:
            return "".join(it.out), 101, "TOM-RUN-004"
        return "".join(it.out), v, None
    except RunError as e:
        return "".join(it.out), 101, e.code
    except RecursionError:
        return None


def main():
    tomc = os.path.abspath(sys.argv[1])
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 200
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 20261209
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    rng = random.Random(seed)
    fails = 0
    stats = {"ok": 0, "erreur d'exécution": 0}
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "prog")
        src = os.path.join(tmp, "prog.tom")
        for i in range(n):
            prog = Gen(rng).program()
            want = reference(prog)
            if want is None:
                continue
            text = to_tom(prog)
            with open(src, "w", encoding="utf-8") as f:
                f.write(text)
            b = subprocess.run([tomc, "build", src, "-o", exe], capture_output=True, timeout=60)
            if b.returncode != 0:
                got = ("<compilation>", b.returncode, b.stderr.decode("utf-8", "replace")[:500])
            else:
                r = subprocess.run([exe], capture_output=True, timeout=60)
                m = re.search(rb"\[(TOM-RUN-\d+)\]", r.stderr)
                got = (r.stdout.decode("utf-8", "replace"), r.returncode, m.group(1).decode() if m else None)
            if got != want:
                fails += 1
                out = os.path.join(root, "build", f"fuzz-compiler-{fails}.tom")
                os.makedirs(os.path.dirname(out), exist_ok=True)
                with open(out, "w", encoding="utf-8") as f:
                    f.write(text)
                print(f"ÉCHEC programme {i} -> {out}\n  attendu : {want!r}\n  obtenu  : {got!r}")
                if fails >= 5:
                    break
            else:
                stats["ok" if want[2] is None else "erreur d'exécution"] += 1
    print(f"différentiel : graine {seed}, {n} programmes, {fails} échec(s) ; "
          f"terminés normalement : {stats['ok']}, arrêtés par une erreur d'exécution : {stats['erreur d\'exécution']}")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
