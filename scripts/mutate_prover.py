#!/usr/bin/env python3
# Protocole de mutation du prouveur PGO (TOM 1.2, OD-096, spec/pgo.md §6).
#
# Pour chaque mutation ciblée du code du prouveur (compiler/verifier/
# verifier.c : condition de preuve piv_prove_binary, arithmétique
# d'intervalles ci_*, marquage pgo_mark) :
#   1. l'arbre du dépôt est copié dans un répertoire temporaire
#      (le dépôt lui-même n'est JAMAIS modifié) ;
#   2. la mutation est appliquée par remplacement textuel ancré —
#      chaque ancre doit être présente exactement une fois, sinon le
#      script échoue bruyamment (ancre introuvable = le code a bougé,
#      il faut revoir la mutation, pas la laisser passer en silence) ;
#   3. tomc est reconstruit dans la copie (make, compilateur par
#      défaut) ;
#   4. le corpus différentiel PGO (scripts/run_pgo_tests.sh) et les
#      tests de contrats (scripts/run_contract_tests.sh) sont lancés
#      contre le tomc muté.
# Une mutation est « détectée » si au moins l'une des deux suites
# échoue. Le script sort avec le code 0 si et seulement si TOUTES les
# mutations sont détectées.
#
# Usage : python3 scripts/mutate_prover.py [--only M1,M3] [--verbose]
#
# Mutations :
#   M1 : dans piv_prove_binary, un diviseur pouvant contenir 0 est
#        traité comme prouvé (le test « piv_contains_val(b, 0) » est
#        neutralisé). Détecteur attendu : T7/T8 (diviseur borné
#        contenant 0, division/modulo par zéro effective).
#   M2 : inversion lo/hi dans ci_add (addition d'intervalles) : la
#        borne basse est calculée avec les bornes hautes et vice
#        versa. Détecteur attendu : T9 (addition partiellement bornée
#        qui déborde effectivement) et/ou les tests de contrats.
#   M3 : omission de l'exclusion du couple (INT64_MIN, -1) pour la
#        division signée dans piv_prove_binary. Détecteur attendu :
#        T10 (INT64_MIN % -1 atteignable, émis natif si la mutation
#        passe : reste indéfini en C/LLVM au lieu du 0 vérifié).
#   M4 : pgo_mark forcé — toutes les opérations candidates sont
#        marquées prouvées. Détecteurs attendus : tout le corpus
#        B/T (formes vérifiées attendues devenues natives, pièges
#        dont l'erreur disparaît ou devient un crash).

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TARGET = os.path.join("compiler", "verifier", "verifier.c")

MUTATIONS = [
    {
        "id": "M1",
        "desc": "diviseur pouvant contenir 0 traité comme prouvé (piv_prove_binary)",
        "subs": [
            (
                "        if (piv_contains_val(b, 0)) return false;",
                "        if (false && piv_contains_val(b, 0)) return false; /* MUTATION M1 */",
            ),
        ],
    },
    {
        "id": "M2",
        "desc": "inversion lo/hi dans l'addition d'intervalles (ci_add)",
        "subs": [
            (
                "    if (a->has_lo && b->has_lo) {\n"
                "        tom_i128 v;\n"
                "        if (!__builtin_add_overflow(a->lo, b->lo, &v)) {",
                "    if (a->has_lo && b->has_lo) {\n"
                "        tom_i128 v;\n"
                "        if (!__builtin_add_overflow(a->hi, b->hi, &v)) { /* MUTATION M2 */",
            ),
            (
                "    if (a->has_hi && b->has_hi) {\n"
                "        tom_i128 v;\n"
                "        if (!__builtin_add_overflow(a->hi, b->hi, &v)) {",
                "    if (a->has_hi && b->has_hi) {\n"
                "        tom_i128 v;\n"
                "        if (!__builtin_add_overflow(a->lo, b->lo, &v)) { /* MUTATION M2 */",
            ),
        ],
    },
    {
        "id": "M3",
        "desc": "exclusion du couple INT64_MIN/-1 omise (piv_prove_binary)",
        "subs": [
            (
                "        if (t == TOM_TY_INT && piv_contains_val(a, (tom_i128)INT64_MIN) &&",
                "        if (false && t == TOM_TY_INT && piv_contains_val(a, (tom_i128)INT64_MIN) && /* MUTATION M3 */",
            ),
        ],
    },
    {
        "id": "M4",
        "desc": "pgo_mark forcé à true (toutes les opérations candidates prouvées)",
        "subs": [
            (
                "    if (proven) {",
                "    if (proven || true) { /* MUTATION M4 */",
            ),
        ],
    },
]

IGNORE = shutil.ignore_patterns("build", "build-san", ".git", "__pycache__")


def run(cmd, cwd, env_extra=None):
    env = dict(os.environ)
    if env_extra:
        env.update(env_extra)
    return subprocess.run(cmd, cwd=cwd, env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True)


def fail_lines(output, prefix):
    return [ln for ln in output.splitlines() if ln.startswith("FAIL")][:6]


def main():
    ap = argparse.ArgumentParser(description="Mutations du prouveur PGO")
    ap.add_argument("--only", default="", help="liste d'identifiants, ex. M1,M3")
    ap.add_argument("--verbose", action="store_true",
                    help="affiche la sortie complète des suites en échec")
    args = ap.parse_args()
    only = {x.strip() for x in args.only.split(",") if x.strip()}
    selected = [m for m in MUTATIONS if not only or m["id"] in only]
    if not selected:
        print("aucune mutation sélectionnée", file=sys.stderr)
        return 2

    llvm_bin = os.path.expanduser("~/workspace/.llvm18/usr/bin")
    env_extra = {}
    if os.path.isdir(llvm_bin):
        env_extra["PATH"] = llvm_bin + ":" + os.environ.get("PATH", "")

    detected = 0
    for mut in selected:
        print(f"== {mut['id']} : {mut['desc']}")
        tmp = tempfile.mkdtemp(prefix=f"tom-mutation-{mut['id']}-")
        try:
            work = os.path.join(tmp, "tree")
            shutil.copytree(ROOT, work, ignore=IGNORE)
            path = os.path.join(work, TARGET)
            with open(path, encoding="utf-8") as f:
                src = f.read()
            for anchor, repl in mut["subs"]:
                n = src.count(anchor)
                if n != 1:
                    print(f"ERREUR {mut['id']} : ancre présente {n} fois "
                          f"(1 attendue) : {anchor.splitlines()[0]!r} — "
                          "mutation NON appliquée, protocole en échec")
                    return 2
                src = src.replace(anchor, repl)
            with open(path, "w", encoding="utf-8") as f:
                f.write(src)
            build = run(["make", "-s"], cwd=work)
            tomc = os.path.join(work, "build", "tomc")
            if build.returncode != 0 or not os.path.exists(tomc):
                print(f"ERREUR {mut['id']} : reconstruction du tomc muté en échec")
                print("\n".join(build.stdout.splitlines()[-15:]))
                return 2
            pgo = run(["sh", "scripts/run_pgo_tests.sh", tomc], cwd=work,
                      env_extra=env_extra)
            contracts = run(["sh", "scripts/run_contract_tests.sh", tomc],
                            cwd=work)
            hits = []
            if pgo.returncode != 0:
                hits.append("corpus PGO : " + "; ".join(fail_lines(pgo.stdout, "FAIL")))
            if contracts.returncode != 0:
                hits.append("contrats : " + "; ".join(fail_lines(contracts.stdout, "FAIL")))
            if hits:
                detected += 1
                print(f"   DÉTECTÉE — " + " | ".join(hits))
                if args.verbose:
                    print(pgo.stdout)
                    print(contracts.stdout)
            else:
                print("   NON DÉTECTÉE — corpus PGO et contrats restent verts "
                      "avec le prouveur muté : renforcer le corpus")
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f"mutations du prouveur : {detected}/{len(selected)} détectées")
    return 0 if detected == len(selected) else 1


if __name__ == "__main__":
    sys.exit(main())
