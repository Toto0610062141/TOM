#!/usr/bin/env python3
"""Test différentiel du compilateur TOM : tomc contre un interpréteur de référence.

Usage : python3 scripts/fuzz_compiler.py <tomc> [programmes] [graine]

Le générateur produit des programmes TOM 0.3 bien typés sous forme d'arbre ;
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
  DR-06 (0.3) tableaux Array[T] : littéral, indexation (hors bornes
  TOM-RUN-008), array_new / array_len / array_push, for sur tableau,
  sémantique de valeur par copie à l'écriture (partage compté, détachement
  quand le compteur est > 1 ; le compteur de l'oracle ne fait que croître
  sauf au détachement — sur-comptage conservateur, valeurs identiques).
  DR-02 (0.3) enum Choix (Rien, Un(Int), Deux(Int, Int)), struct Point
  (x, y : Int), match étendu (motifs variant/struct/littéral, liaisons).
  OD-007 (0.3) génériques monomorphisées : identite[T], premier[T],
  compte[T] (récursive) ; l'oracle les interprète directement (Python est
  dynamiquement typé), le C produit les spécialise.
  DR-08 (0.4) contrats : clauses requires (vérifiées à l'entrée, avant le
  corps) et ensures (vérifiées à chaque sortie, avec result lié à la
  valeur rendue, y compris sur un retour anticipé) ; violation
  TOM-RUN-011, code 101 ; une erreur levée pendant l'évaluation d'une
  clause garde son propre code. Le générateur produit des clauses du
  fragment prouvable (comparaisons linéaires sur Int, constantes) et des
  clauses hors fragment (Float, appels, multiplication).
  OD-071 (0.5) fonctions comme valeurs et lambdas : fermetures à captures
  lexicales figées par valeur (instantané des liaisons à la création),
  références de fonctions nommées, appels de valeurs fonctions, tableaux
  de fonctions ; l'oracle représente une fermeture par un objet Clo
  (paramètres, corps, captures figées) ou par le nom d'une fonction.
  OD-073 (0.5) égalité structurelle : == et != profonds sur enum, struct,
  Array, Option (comparaison récursive ; Float reste IEEE-754, donc
  NaN != NaN et -0.0 == 0.0, comme en Python).
  DR-13 (0.6) opérations fonctionnelles du prélude (OD-076) : les onze
  opérations map/flat_map/filter/unwrap_or sur Option, Result et Array,
  comme builtins de l'oracle (nœuds « fop » ; Ok/Err : nœuds « ok » /
  « err ») — la fonction n'est pas appelée sur None ni sur le côté
  inchangé d'un Result, et les tableaux sont appliqués dans l'ordre,
  sans modifier l'entrée.
  Les modules et les traits ne sont pas générés (limite documentée au
  plan du jalon 0.5 §5) : ils sont couverts par les corpus X105-X110,
  M001-M006 et le projet de « tomc test ».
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


class Arr:
    """Tableau TOM : cellule partagée, compteur de références simulé.

    La sémantique de valeur est réalisée par copie à l'écriture : un
    partage (let, argument, retour, élément) incrémente le compteur ;
    une écriture détache d'abord si le compteur est > 1. L'oracle ne
    décrémente jamais le compteur à la réaffectation ou en sortie de
    portée : il ne fait que croître (sauf au détachement), ce qui ne
    change jamais les valeurs observables (détachement conservateur).
    """

    __slots__ = ("items", "refs")

    def __init__(self, items):
        self.items = list(items)
        self.refs = 1


def share(v):
    if isinstance(v, Arr):
        v.refs += 1
    return v


def detach(a):
    if a.refs > 1:
        a.refs -= 1
        n = Arr(list(a.items))
        for e in n.items:
            share(e)
        return n
    return a


class Clo:
    """Valeur fonction (0.5, OD-071) : soit une lambda (paramètres, corps
    d'expression, captures figées par valeur à la création), soit une
    référence à une fonction nommée du programme."""

    __slots__ = ("params", "body", "caps", "name")

    def __init__(self, params, body, caps, name=None):
        self.params = params
        self.body = body
        self.caps = caps
        self.name = name


def deep_eq(a, b):
    """Égalité structurelle (0.5, OD-073) : récursive sur les tableaux
    (Arr), les tuples (enum, struct, Option, Result) ; les scalaires se
    comparent par == (Float : IEEE-754, comme le C produit)."""
    if isinstance(a, Arr) or isinstance(b, Arr):
        return (isinstance(a, Arr) and isinstance(b, Arr) and len(a.items) == len(b.items)
                and all(deep_eq(x, y) for x, y in zip(a.items, b.items)))
    if isinstance(a, tuple) or isinstance(b, tuple):
        return (isinstance(a, tuple) and isinstance(b, tuple) and len(a) == len(b)
                and all(deep_eq(x, y) for x, y in zip(a, b)))
    if isinstance(a, Clo) or isinstance(b, Clo):
        return a is b  # jamais généré : les fonctions ne sont pas comparables
    return a == b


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
        # 0.4 (DR-08) : les requires sont vérifiées à l'entrée, avant le
        # corps, dans l'ordre du source ; une erreur levée pendant
        # l'évaluation d'une clause garde son propre code.
        for c in f.get("requires", []):
            if not self.expr(c, env):
                raise RunError("TOM-RUN-011")
        try:
            self.block(f["body"], env)
        except Return as r:
            # Les ensures sont vérifiés à chaque sortie, avec result lié
            # à la valeur rendue (y compris sur un retour anticipé).
            env["result"] = r.value
            for c in f.get("ensures", []):
                if not self.expr(c, env):
                    raise RunError("TOM-RUN-011")
            return r.value
        raise AssertionError("fonction sans return")

    def call_value(self, fn, args):
        """Appel d'une valeur fonction (0.5) : fermeture (environnement =
        captures figées + paramètres) ou fonction nommée."""
        if fn.name is not None:
            return self.call(fn.name, args)
        env = dict(fn.caps)
        env.update(zip(fn.params, args))
        return self.expr(fn.body, env)

    def expr(self, e, env):
        k = e[0]
        if k == "lit":
            return e[2]
        if k == "var":
            # Lecture d'une variable nommée : la valeur lue est une copie
            # (nouvelle part de référence) ; le temporaire qui la porte
            # n'est jamais libéré (sur-comptage conservateur, cf. Arr).
            return share(env[e[2]])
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
            if e[1] == "==":
                return deep_eq(a, b)
            if e[1] == "!=":
                return not deep_eq(a, b)
            return {"<": a < b, "<=": a <= b, ">": a > b, ">=": a >= b}[e[1]]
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
        if k == "lam":  # 0.5 : captures figées (instantané des liaisons)
            caps = {n: share(env[n]) for n in e[3]}
            return Clo([p for p, _ in e[1]], e[2], caps)
        if k == "fref":  # 0.5 : fonction nommée comme valeur
            return Clo(None, None, None, name=e[1])
        if k == "vcall":  # 0.5 : appel d'une valeur fonction
            fn = self.expr(e[1], env)
            args = [self.expr(a, env) for a in e[2]]
            return self.call_value(fn, args)
        if k == "some":
            return ("Some", share(self.expr(e[1], env)))
        if k == "none":
            return ("None",)
        if k == "ok":
            return ("Ok", share(self.expr(e[1], env)))
        if k == "err":
            return ("Err", share(self.expr(e[1], env)))
        if k == "fop":  # 0.6 (DR-13, OD-076) : opérations du prélude
            op = e[1]
            v = self.expr(e[3], env)
            s = self.expr(e[4], env)  # valeur fonction (Clo) ou défaut
            if op == "unwrap_or_option":
                return share(v[1]) if v[0] == "Some" else s
            if op == "unwrap_or_result":
                return share(v[1]) if v[0] == "Ok" else s
            if op == "map_option":
                return ("Some", share(self.call_value(s, [v[1]]))) if v[0] == "Some" else ("None",)
            if op == "flat_map_option":
                return self.call_value(s, [v[1]]) if v[0] == "Some" else ("None",)
            if op == "filter_option":
                return v if v[0] == "Some" and self.call_value(s, [v[1]]) else ("None",)
            if op == "map_result":
                return ("Ok", share(self.call_value(s, [v[1]]))) if v[0] == "Ok" else v
            if op == "flat_map_result":
                return self.call_value(s, [v[1]]) if v[0] == "Ok" else v
            if op == "map_error_result":
                return ("Err", share(self.call_value(s, [v[1]]))) if v[0] == "Err" else v
            if op == "map_array":
                items = [self.call_value(s, [x]) for x in v.items]
                for it in items:
                    share(it)
                return Arr(items)
            if op == "flat_map_array":
                items = []
                for x in v.items:
                    items.extend(self.call_value(s, [x]).items)
                for it in items:
                    share(it)
                return Arr(items)
            if op == "filter_array":
                return Arr([share(x) for x in v.items if self.call_value(s, [x])])
            raise AssertionError(op)
        if k == "arr":  # littéral de tableau Array[Int]
            items = [self.expr(x, env) for x in e[1]]
            for v in items:
                share(v)
            return Arr(items)
        if k == "arr2":  # littéral Array[Array[Int]]
            rows = [self.expr(r, env) for r in e[1]]
            for v in rows:
                share(v)
            return Arr(rows)
        if k == "idx":
            a = self.expr(e[1], env)
            i = self.expr(e[2], env)
            if i < 0 or i >= len(a.items):
                raise RunError("TOM-RUN-008")
            return share(a.items[i])
        if k == "alen":
            return len(self.expr(e[2], env).items)
        if k == "push":
            a = self.expr(e[2], env)
            x = self.expr(e[3], env)
            items = list(a.items)
            for v in items:
                share(v)
            share(x)
            return Arr(items + [x])
        if k == "anew":
            return Arr([])
        if k == "enum":
            return (e[1],) + tuple(self.expr(x, env) for x in e[2])
        if k == "point":
            return (self.expr(e[1], env), self.expr(e[2], env))
        if k == "field":
            v = self.expr(e[1], env)
            return share(v[0] if e[2] == "x" else v[1])
        if k == "gcall":
            args = [self.expr(a, env) for a in e[3]]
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

    def run_scoped(self, stmts, env, child):
        """Exécute un bloc dans child (copie de env + liaisons) puis
        recopie dans env les mutations des variables qui y existaient
        déjà (les liaisons et les let du bloc ne fuient pas). La recopie
        a lieu même si le bloc sort par break/continue (les affectations
        déjà exécutées persistent, comme en TOM)."""
        keys = list(env.keys())
        try:
            self.block(stmts, child)
        finally:
            for k in keys:
                if k in child:
                    env[k] = child[k]

    def match_pat(self, pat, value, env):
        k = pat[0]
        if k == "pwild":
            return True
        if k == "pbind":
            if pat[1] != "_":
                env[pat[1]] = share(value)
            return True
        if k == "plit":
            return value == pat[1]
        if k == "pvar":
            if not isinstance(value, tuple) or value[0] != pat[1]:
                return False
            if len(pat[2]) != len(value) - 1:
                return False
            for sub, v in zip(pat[2], value[1:]):
                if not self.match_pat(sub, v, env):
                    return False
            return True
        if k == "pstruct":
            if not isinstance(value, tuple) or len(value) != len(pat[1]):
                return False
            for sub, v in zip(pat[1], value):
                if not self.match_pat(sub, v, env):
                    return False
            return True
        raise AssertionError(k)

    def resolve(self, target, env):
        """Cible d'affectation : renvoie (get, set). L'évaluation de la
        base et des indices détache les tableaux traversés (copie à
        l'écriture), comme le code produit."""
        k = target[0]
        if k == "tvar":
            name = target[1]
            return (lambda: env[name], lambda v: env.__setitem__(name, v))
        if k == "tidx":
            get0, set0 = self.resolve(target[1], env)
            arr = detach(get0())
            set0(arr)
            i = self.expr(target[2], env)
            if i < 0 or i >= len(arr.items):
                raise RunError("TOM-RUN-008")
            return (lambda: arr.items[i], lambda v: arr.items.__setitem__(i, v))
        if k == "tfield":
            get0, set0 = self.resolve(target[1], env)
            cur = get0()
            j = 0 if target[2] == "x" else 1
            if j == 0:
                return (lambda: cur[0], lambda v: set0((v, cur[1])))
            return (lambda: cur[1], lambda v: set0((cur[0], v)))
        raise AssertionError(k)

    def assign_target(self, target, op, value_expr, env):
        get, set = self.resolve(target, env)
        if op == "=":
            set(self.expr(value_expr, env))
        else:
            old = get()
            set(arith(op[0], "Int", old, self.expr(value_expr, env)))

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
        elif k == "assign_idx":
            self.assign_target(s[1], s[2], s[3], env)
        elif k == "match":
            scrut = self.expr(s[1], env)
            for pat, body in s[2]:
                child = dict(env)
                if self.match_pat(pat, scrut, child):
                    self.run_scoped(body, env, child)
                    return
            raise AssertionError("match non exhaustif (générateur)")
        elif k == "for":
            a = self.expr(s[2], env)
            for i in range(len(a.items)):
                child = dict(env)
                child[s[1]] = share(a.items[i])
                try:
                    self.run_scoped(s[3], env, child)
                except Break:
                    break
                except Continue:
                    continue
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

    def safe_clause(self, params, ret, is_ensures):
        """Clause Bool vraie par construction (exerce le chemin « contrat
        tenu ») : littéral true, ou borne toujours vraie sur un paramètre
        (ou sur result pour un ensures)."""
        r = self.rng
        if r.random() < 0.5:
            return ("lit", "Bool", True)
        cands = [(n, t) for n, t in params]
        if is_ensures:
            cands.append(("result", ret))
        if not cands:
            return ("lit", "Bool", True)
        n, t = r.choice(cands)
        if t == "Int":
            return ("cmp", ">=", ("var", "Int", n), ("lit", "Int", INT_MIN))
        if t == "UInt":
            return ("cmp", ">=", ("var", "UInt", n), ("lit", "UInt", 0))
        if t == "Bool":
            return ("cmp", "==", ("var", "Bool", n), ("var", "Bool", n))
        return ("lit", "Bool", True)  # Float : x == x serait faux si NaN

    def clause(self, params, ret, is_ensures):
        """Une clause de contrat : 85 % sûre (vraie par construction),
        15 % aléatoire (peut être fausse → TOM-RUN-011 des deux côtés).
        Les clauses aléatoires mêlent le fragment prouvable (comparaisons
        linéaires sur Int, constantes) et le hors-fragment (Float, appels,
        multiplication) : le différentiel ne compare que l'exécution, le
        prouveur n'y change rien."""
        scope = {p: (t, False) for p, t in params}
        if is_ensures:
            scope["result"] = (ret, False)
        if self.rng.random() < 0.85:
            return self.safe_clause(params, ret, is_ensures)
        return self.expr("Bool", scope, 2)

    def contracts(self, params, ret):
        """Clauses requires / ensures d'une fonction (listes éventuellement
        vides)."""
        r = self.rng
        req, ens = [], []
        if r.random() < 0.5:
            req = [self.clause(params, ret, False) for _ in range(r.randrange(1, 3))]
        if r.random() < 0.5:
            ens = [self.clause(params, ret, True) for _ in range(r.randrange(1, 3))]
        return req, ens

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
            req, ens = self.contracts(params, ret)
            prog.append({"name": name, "params": params, "ret": ret, "body": body,
                         "requires": req, "ensures": ens})
            self.funcs.append((name, [t for _, t in params], ret))
        body = self.block({}, 0, None, 0)
        # gen05 d'abord : ses constructions ne peuvent pas échouer, elle
        # est donc toujours atteinte (gen03 contient des lectures
        # d'indices parfois hors bornes, qui arrêtent le programme).
        body.extend(self.gen05())
        body.extend(self.gen06())
        body.extend(self.gen03())
        body.append(("mark", "\n"))
        body.append(("return", ("lit", "Int", r.randrange(0, 256))))
        req, ens = self.contracts([], "Int")
        prog.append({"name": "main", "params": [], "ret": "Int", "body": body,
                     "requires": req, "ensures": ens})
        # Fonctions fixes 0.5 : ordre supérieur et référence nommée
        # (imprimées par to_tom depuis ces dictionnaires).
        prog += [
            {"name": "applique", "params": [("f", "fn(Int) -> Int"), ("x", "Int")], "ret": "Int",
             "body": [("return", ("vcall", ("var", "fn(Int) -> Int", "f"),
                                  [("var", "Int", "x")]))]},
            {"name": "double", "params": [("n", "Int")], "ret": "Int",
             "body": [("return", ("bin", "*", ("var", "Int", "n"), ("lit", "Int", 2), "Int"))]},
        ]
        # Fonctions génériques (dictionnaires pour l'oracle ; le texte TOM
        # vient du préambule de to_tom, qui doit rester identique).
        prog += [
            {"name": "identite", "params": [("x", "T")], "ret": "T",
             "body": [("return", ("var", "T", "x"))]},
            {"name": "premier", "params": [("a", "Array[T]")], "ret": "T",
             "body": [("return", ("idx", ("var", "Array[T]", "a"), ("lit", "Int", 0)))]},
            {"name": "compte", "params": [("a", "Array[T]"), ("n", "Int")], "ret": "Int",
             "body": [("if", [(("cmp", "<=", ("var", "Int", "n"), ("lit", "Int", 0)),
                               [("return", ("lit", "Int", 0))])], None),
                      ("return", ("bin", "+", ("lit", "Int", 1),
                                  ("gcall", "compte", ["T"],
                                   [("var", "Array[T]", "a"),
                                    ("bin", "-", ("var", "Int", "n"), ("lit", "Int", 1), "Int")]), "Int"))]},
        ]
        return prog

    def gen03(self):
        """Section 0.3 : tableaux, enum/struct, match, for, génériques.

        Un bloc aléatoire de ces constructions, avec des variables aux
        types suivis localement (noms frais, jamais réutilisés)."""
        r = self.rng
        out = []

        def ints(n):
            return [r.randrange(-3, 6) for _ in range(n)]

        # --- tableau d'entiers : partage puis écriture (CoW observable) ---
        a = self.fresh("t")
        out.append(("let", a, True, "Array[Int]",
                    ("arr", [("lit", "Int", v) for v in ints(r.randrange(1, 4))])))
        b = self.fresh("t")
        out.append(("let", b, False, "Array[Int]", ("var", "Array[Int]", a)))
        for _ in range(r.randrange(1, 3)):
            out.append(("assign_idx", ("tidx", ("tvar", a), ("lit", "Int", r.choice([0, 1, 2, -1, 3]))),
                        r.choice(["=", "+="]), ("lit", "Int", r.randrange(1, 5))))
        out.append(("print_int", ("idx", ("var", "Array[Int]", a), ("lit", "Int", 0))))
        out.append(("print_int", ("idx", ("var", "Array[Int]", b), ("lit", "Int", 0))))
        # Lecture d'indice aléatoire, parfois hors bornes (TOM-RUN-008 en
        # lecture aussi : le contrôle par mutation l'exige).
        out.append(("print_int", ("idx", ("var", "Array[Int]", a),
                                  ("lit", "Int", r.choice([0, 1, 2, 3, -1])))))
        out.append(("print_int", ("alen", "Int", ("var", "Array[Int]", a))))
        # push : nouveau tableau, ancien inchangé
        out.append(("assign", a, "=", ("push", "Int", ("var", "Array[Int]", a),
                                       ("lit", "Int", r.randrange(1, 5))), "Array[Int]"))
        out.append(("print_int", ("alen", "Int", ("var", "Array[Int]", a))))
        # array_new + push
        c = self.fresh("t")
        out.append(("let", c, True, "Array[Int]", ("anew", "Int")))
        out.append(("assign", c, "=", ("push", "Int", ("var", "Array[Int]", c),
                                       ("lit", "Int", r.randrange(1, 5))), "Array[Int]"))
        out.append(("print_int", ("alen", "Int", ("var", "Array[Int]", c))))
        # for : somme (tableau figé à l'entrée ; break/continue possibles)
        total = self.fresh("t")
        out.append(("let", total, True, "Int", ("lit", "Int", 0)))
        x = self.fresh("x")
        fbody = [("assign", total, "+=", ("var", "Int", x), "Int")]
        if r.random() < 0.5:
            fbody.append(("if", [(("cmp", "==", ("var", "Int", x), ("lit", "Int", 2)),
                                   [(r.choice(["break", "continue"]),)])], None))
        out.append(("for", x, ("var", "Array[Int]", a), fbody))
        out.append(("print_int", ("var", "Int", total)))
        # --- enum Choix + match ---
        ch = self.fresh("c")
        kind = r.choice(["Rien", "Un", "Deux"])
        if kind == "Rien":
            val = ("enum", "Rien", [])
        elif kind == "Un":
            val = ("enum", "Un", [("lit", "Int", r.randrange(1, 6))])
        else:
            val = ("enum", "Deux", [("lit", "Int", r.randrange(1, 6)),
                                    ("lit", "Int", r.randrange(1, 6))])
        out.append(("let", ch, False, "Choix", val))
        n1, n2 = self.fresh("n"), self.fresh("n")
        arms = [
            (("pvar", "Rien", []), [("print_int", ("lit", "Int", 0))]),
            (("pvar", "Un", [("pbind", n1)]), [("print_int", ("var", "Int", n1))]),
            (("pvar", "Deux", [("pbind", n1), ("pbind", n2)]),
             [("print_int", ("bin", "+", ("var", "Int", n1), ("var", "Int", n2), "Int"))]),
        ]
        out.append(("match", ("var", "Choix", ch), arms))
        # --- struct Point ---
        p = self.fresh("p")
        out.append(("let", p, True, "Point",
                    ("point", ("lit", "Int", r.randrange(1, 5)), ("lit", "Int", r.randrange(1, 5)))))
        out.append(("assign_idx", ("tfield", ("tvar", p), "x"),
                    r.choice(["=", "+="]), ("lit", "Int", r.randrange(1, 4))))
        out.append(("print_int", ("bin", "+", ("field", ("var", "Point", p), "x"),
                                  ("field", ("var", "Point", p), "y"), "Int")))
        # --- tableaux imbriqués + Array[Point] ---
        m = self.fresh("t")
        out.append(("let", m, True, "Array[Array[Int]]",
                    ("arr", [("arr", [("lit", "Int", v) for v in ints(2)]),
                             ("arr", [("lit", "Int", v) for v in ints(2)])])))
        m2 = self.fresh("t")
        out.append(("let", m2, False, "Array[Array[Int]]", ("var", "Array[Array[Int]]", m)))
        out.append(("assign_idx", ("tidx", ("tidx", ("tvar", m), ("lit", "Int", 0)), ("lit", "Int", 1)),
                    "=", ("lit", "Int", r.randrange(1, 5))))
        out.append(("print_int", ("idx", ("idx", ("var", "Array[Array[Int]]", m),
                                          ("lit", "Int", 0)), ("lit", "Int", 1))))
        out.append(("print_int", ("idx", ("idx", ("var", "Array[Array[Int]]", m2),
                                          ("lit", "Int", 0)), ("lit", "Int", 1))))
        out.append(("print_int", ("idx", ("idx", ("var", "Array[Array[Int]]", m),
                                          ("lit", "Int", r.choice([0, 1]))),
                                  ("lit", "Int", r.choice([0, 1, 2, -1])))))
        pts = self.fresh("t")
        out.append(("let", pts, True, "Array[Point]",
                    ("arr", [("point", ("lit", "Int", 1), ("lit", "Int", 2)),
                             ("point", ("lit", "Int", 3), ("lit", "Int", 4))])))
        out.append(("assign_idx", ("tfield", ("tidx", ("tvar", pts), ("lit", "Int", 0)), "x"),
                    "=", ("lit", "Int", r.randrange(1, 9))))
        out.append(("print_int", ("field", ("idx", ("var", "Array[Point]", pts),
                                            ("lit", "Int", 0)), "x")))
        # --- génériques ---
        out.append(("print_int", ("gcall", "identite", ["Int"], [("lit", "Int", r.randrange(1, 100))])))
        out.append(("print_int", ("gcall", "premier", ["Int"], [("var", "Array[Int]", a)])))
        out.append(("print_int", ("gcall", "compte", ["Int"],
                                  [("var", "Array[Int]", a), ("lit", "Int", r.randrange(0, 3))])))
        cs = self.fresh("t")
        out.append(("let", cs, False, "Array[Choix]",
                    ("arr", [("enum", "Un", [("lit", "Int", 7)]), ("enum", "Rien", [])])))
        out.append(("match", ("gcall", "premier", ["Choix"], [("var", "Array[Choix]", cs)]), arms))
        return out

    def gen05(self):
        """Section 0.5 : lambdas et fermetures (OD-071), égalité
        structurelle (OD-073). Modules et traits hors générateur."""
        r = self.rng
        out = []

        def li(v):
            return ("lit", "Int", v)

        # --- lambda à capture figée, appelée directement et via applique ---
        base = self.fresh("b")
        bv = r.randrange(-5, 10)
        out.append(("let", base, False, "Int", li(bv)))
        aj = self.fresh("g")
        out.append(("let", aj, False, "fn(Int) -> Int",
                    ("lam", [("x", "Int")],
                     ("bin", "+", ("var", "Int", "x"), ("var", "Int", base), "Int"), [base])))
        k1 = r.randrange(-5, 10)
        out.append(("print_int", ("vcall", ("var", "fn(Int) -> Int", aj), [li(k1)])))
        out.append(("print_int", ("call", "applique",
                                  [("var", "fn(Int) -> Int", aj), li(k1 + 1)], "Int")))
        # Figement : muter la source après coup ne change pas la capture.
        mb = self.fresh("b")
        out.append(("let", mb, True, "Int", li(bv)))
        aj2 = self.fresh("g")
        out.append(("let", aj2, False, "fn(Int) -> Int",
                    ("lam", [("x", "Int")],
                     ("bin", "+", ("var", "Int", "x"), ("var", "Int", mb), "Int"), [mb])))
        out.append(("assign", mb, "=", li(bv + 100), "Int"))
        out.append(("print_int", ("vcall", ("var", "fn(Int) -> Int", aj2), [li(0)])))
        # --- référence de fonction nommée comme valeur ---
        out.append(("print_int", ("call", "applique", [("fref", "double"), li(21)], "Int")))
        # --- lambda sans annotation (type attendu par le let) ---
        inc = self.fresh("g")
        out.append(("let", inc, False, "fn(Int) -> Int",
                    ("lam", [("x", None)],
                     ("bin", "+", ("var", "Int", "x"), li(1), "Int"), [])))
        out.append(("print_int", ("vcall", ("var", "fn(Int) -> Int", inc), [li(41)])))
        # --- lambda imbriquée : capture d'une valeur fonction et d'un Int ---
        ap = self.fresh("g")
        out.append(("let", ap, False, "fn(Int) -> Int",
                    ("lam", [("y", "Int")],
                     ("bin", "+",
                      ("vcall", ("var", "fn(Int) -> Int", aj), [("var", "Int", "y")]),
                      ("var", "Int", base), "Int"), [aj, base])))
        out.append(("print_int", ("vcall", ("var", "fn(Int) -> Int", ap), [li(3)])))
        # --- tableau de fonctions ---
        fs = self.fresh("t")
        out.append(("let", fs, False, "Array[fn(Int) -> Int]",
                    ("arr", [("fref", "double"), ("var", "fn(Int) -> Int", aj)])))
        out.append(("print_int", ("vcall", ("idx", ("var", "Array[fn(Int) -> Int]", fs), li(0)),
                                  [li(5)])))
        out.append(("print_int", ("vcall", ("idx", ("var", "Array[fn(Int) -> Int]", fs), li(1)),
                                  [li(5)])))
        # --- égalité structurelle : tableaux, struct, enum, Option ---
        def arr_lit(vals):
            return ("arr", [li(v) for v in vals])

        v1 = [r.randrange(0, 4) for _ in range(r.randrange(1, 4))]
        v2 = list(v1) if r.random() < 0.5 else [r.randrange(0, 4) for _ in range(r.randrange(1, 4))]
        out.append(("print_bool", ("cmp", r.choice(["==", "!="]), arr_lit(v1), arr_lit(v2))))
        p1 = (r.randrange(0, 4), r.randrange(0, 4))
        p2 = p1 if r.random() < 0.5 else (r.randrange(0, 4), r.randrange(0, 4))
        out.append(("print_bool", ("cmp", "==", ("point", li(p1[0]), li(p1[1])),
                                   ("point", li(p2[0]), li(p2[1])))))
        e1 = ("enum", "Un", [li(r.randrange(0, 4))])
        e2 = ("enum", "Un", [li(r.randrange(0, 4))]) if r.random() < 0.6 else ("enum", "Rien", [])
        out.append(("print_bool", ("cmp", r.choice(["==", "!="]), e1, e2)))
        o1 = ("some", li(r.randrange(0, 4)))
        o2 = ("some", li(r.randrange(0, 4))) if r.random() < 0.6 else ("none",)
        out.append(("print_bool", ("cmp", "==", o1, o2)))
        out.append(("print_bool", ("cmp", "==",
                                   ("arr", [("some", li(1)), ("none",)]),
                                   ("arr", [("some", li(1)), ("none",)]))))
        out.append(("print_bool", ("cmp", "==",
                                   ("arr", [("point", li(1), li(2))]),
                                   ("arr", [("point", li(1), li(2))]))))
        return out

    def gen06(self):
        """Section 0.6 : opérations fonctionnelles (DR-13, OD-076) sur
        Option[Int], Result[Int, Int] et Array[Int], avec des lambdas
        sûres (aucune division) : le bloc ne peut pas échouer. Les
        résultats sont observés par unwrap_or, par la longueur, par
        indexation et par égalité structurelle contre un littéral
        attendu calculé ici."""
        r = self.rng
        out = []

        def li(v):
            return ("lit", "Int", v)

        def lam(body):
            return ("lam", [("x", "Int")], body, [])

        def vx():
            return ("var", "Int", "x")

        # --- Option : Some ou None, tiré au sort ---
        ov = r.choice([("some", li(r.randrange(-3, 6))), ("none",)])
        o = self.fresh("o")
        out.append(("let", o, False, "Option[Int]", ov))
        vo = ("var", "Option[Int]", o)
        mo = ("fop", "map_option", "[Int, Int]", vo,
              lam(("bin", "+", vx(), li(r.randrange(0, 4)), "Int")))
        out.append(("print_int", ("fop", "unwrap_or_option", "[Int]", mo, li(-99))))
        fo = ("fop", "flat_map_option", "[Int, Int]", vo,
              lam(("some", ("bin", "*", vx(), li(2), "Int")) if r.random() < 0.7 else ("none",)))
        out.append(("print_int", ("fop", "unwrap_or_option", "[Int]", fo, li(-98))))
        po = ("fop", "filter_option", "[Int]", vo, lam(("cmp", ">", vx(), li(0))))
        out.append(("print_int", ("fop", "unwrap_or_option", "[Int]", po, li(-97))))
        # --- Result : Ok ou Err, tiré au sort ; la valeur générée est
        # connue, donc l'attendu de map_error se construit exactement ---
        rk = r.choice(["ok", "err"])
        rval = r.randrange(-3, 6)
        rr = self.fresh("r")
        out.append(("let", rr, False, "Result[Int, Int]", (rk, li(rval))))
        vr = ("var", "Result[Int, Int]", rr)
        mr = ("fop", "map_result", "[Int, Int, Int]", vr,
              lam(("bin", "+", vx(), li(1), "Int")))
        out.append(("print_int", ("fop", "unwrap_or_result", "[Int, Int]", mr, li(-96))))
        fr = ("fop", "flat_map_result", "[Int, Int, Int]", vr,
              lam(("ok", ("bin", "*", vx(), li(2), "Int")) if r.random() < 0.7
                  else ("err", ("bin", "+", vx(), li(5), "Int"))))
        out.append(("print_int", ("fop", "unwrap_or_result", "[Int, Int]", fr, li(-95))))
        me = ("fop", "map_error_result", "[Int, Int, Int]", vr,
              lam(("bin", "+", vx(), li(10), "Int")))
        attendu = ("err", li(rval + 10)) if rk == "err" else ("ok", li(rval))
        out.append(("print_bool", ("cmp", "==", me, attendu)))
        # --- Array : map, flat_map, filter, composition, vide ---
        vals = [r.randrange(-3, 6) for _ in range(r.randrange(1, 4))]
        a = self.fresh("t")
        out.append(("let", a, False, "Array[Int]", ("arr", [li(v) for v in vals])))
        va = ("var", "Array[Int]", a)
        ma = ("fop", "map_array", "[Int, Int]", va,
              lam(("bin", "+", ("bin", "*", vx(), li(3), "Int"), li(1), "Int")))
        out.append(("print_int", ("alen", "Int", ma)))
        out.append(("print_int", ("idx", ma, li(0))))
        fa = ("fop", "flat_map_array", "[Int, Int]", va,
              lam(("arr", [vx(), ("bin", "+", vx(), li(1), "Int")])))
        out.append(("print_int", ("alen", "Int", fa)))
        out.append(("print_int", ("idx", fa, li(1))))
        ga = ("fop", "filter_array", "[Int]", va, lam(("cmp", ">", vx(), li(0))))
        out.append(("print_int", ("alen", "Int", ga)))
        comp = ("fop", "map_array", "[Int, Int]",
                ("fop", "filter_array", "[Int]", va,
                 lam(("cmp", "==", ("bin", "%", vx(), li(2), "Int"), li(0)))),
                lam(("bin", "*", vx(), li(2), "Int")))
        exp = ("arr", [li(v * 2) for v in vals if v % 2 == 0])
        out.append(("print_bool", ("cmp", "==", comp, exp)))
        ev = self.fresh("t")
        out.append(("let", ev, False, "Array[Int]", ("arr", [])))
        out.append(("print_int", ("alen", "Int",
                                  ("fop", "map_array", "[Int, Int]", ("var", "Array[Int]", ev),
                                   lam(("bin", "+", vx(), li(1), "Int"))))))
        return out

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
    if k == "arr":
        return "[" + ", ".join(show(x) for x in e[1]) + "]"
    if k == "idx":
        return f"{show(e[1])}[{show(e[2])}]"
    if k == "alen":
        return f"array_len[{e[1]}]({show(e[2])})"
    if k == "push":
        return f"array_push[{e[1]}]({show(e[2])}, {show(e[3])})"
    if k == "anew":
        return f"array_new[{e[1]}]()"
    if k == "enum":
        if e[2]:
            return f"{e[1]}({', '.join(show(x) for x in e[2])})"
        return e[1]
    if k == "point":
        return f"Point({show(e[1])}, {show(e[2])})"
    if k == "field":
        return f"{show(e[1])}.{e[2]}"
    if k == "gcall":
        return f"{e[1]}[{', '.join(e[2])}]({', '.join(show(a) for a in e[3])})"
    if k == "lam":  # 0.5 : « x => e » si un paramètre sans annotation
        ps = e[1]
        if len(ps) == 1 and ps[0][1] is None:
            head = ps[0][0]
        else:
            head = "(" + ", ".join(p if t is None else f"{p}: {t}" for p, t in ps) + ")"
        return f"{head} => {show(e[2])}"
    if k == "fref":
        return e[1]
    if k == "vcall":
        return f"{show(e[1])}({', '.join(show(a) for a in e[2])})"
    if k == "some":
        return f"Some({show(e[1])})"
    if k == "none":
        return "None"
    if k == "ok":
        return f"Ok({show(e[1])})"
    if k == "err":
        return f"Err({show(e[1])})"
    if k == "fop":  # 0.6 : « nom[args de type](valeur, fonction ou défaut) »
        return f"{e[1]}{e[2]}({show(e[3])}, {show(e[4])})"
    if k == "abs":
        return f"abs({show(e[1])})"
    if k == "conv":
        return f"{e[1]}({show(e[2])})"
    raise AssertionError(k)


def show_target(t):
    k = t[0]
    if k == "tvar":
        return t[1]
    if k == "tidx":
        return f"{show_target(t[1])}[{show(t[2])}]"
    if k == "tfield":
        return f"{show_target(t[1])}.{t[2]}"
    raise AssertionError(k)


def show_pattern(pat):
    k = pat[0]
    if k == "pwild":
        return "_"
    if k == "pbind":
        return pat[1]
    if k == "plit":
        v = pat[1]
        if isinstance(v, bool):
            return "true" if v else "false"
        return str(v)
    if k == "pvar":
        if pat[2]:
            return f"{pat[1]}({', '.join(show_pattern(x) for x in pat[2])})"
        return pat[1]
    if k == "pstruct":
        return f"Point({', '.join(show_pattern(x) for x in pat[1])})"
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
        elif k == "assign_idx":
            lines.append(f"{pad}{show_target(s[1])} {s[2]} {show(s[3])}")
        elif k == "match":
            lines.append(f"{pad}match {show(s[1])}:")
            for pat, body in s[2]:
                lines.append(f"{pad}    {show_pattern(pat)}:")
                show_block(body or [("mark", "")], ind + 8, lines)
        elif k == "for":
            lines.append(f"{pad}for {s[1]} in {show(s[2])}:")
            show_block(s[3] or [("mark", "")], ind + 4, lines)


PREAMBLE_03 = """enum Choix:
    Rien
    Un(Int)
    Deux(Int, Int)

struct Point:
    x: Int
    y: Int

def identite[T](x: T) -> T:
    return x

def premier[T](a: Array[T]) -> T:
    return a[0]

def compte[T](a: Array[T], n: Int) -> Int:
    if n <= 0:
        return 0
    return 1 + compte[T](a, n - 1)

"""


def to_tom(prog):
    lines = [PREAMBLE_03.rstrip("\n")]
    for f in prog:
        if f["name"] in ("identite", "premier", "compte"):
            continue
        params = ", ".join(f"{p}: {t}" for p, t in f["params"])
        lines.append(f"def {f['name']}({params}) -> {f['ret']}:")
        for c in f.get("requires", []):
            lines.append(f"    requires {show(c)}")
        for c in f.get("ensures", []):
            lines.append(f"    ensures {show(c)}")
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
        # TOM_FUZZ_BACKEND (optionnel, TOM 2.0 étape 2) : backend à
        # soumettre au même oracle Python — p. ex. « native » pour le
        # fuzzing différentiel du backend natif. Absent : le backend
        # par défaut (C11), comportement historique inchangé.
        build_cmd = [tomc, "build", src, "-o", exe]
        backend = os.environ.get("TOM_FUZZ_BACKEND")
        if backend:
            build_cmd += ["--backend", backend]
        for i in range(n):
            prog = Gen(rng).program()
            want = reference(prog)
            if want is None:
                continue
            text = to_tom(prog)
            with open(src, "w", encoding="utf-8") as f:
                f.write(text)
            b = subprocess.run(build_cmd, capture_output=True, timeout=60)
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
