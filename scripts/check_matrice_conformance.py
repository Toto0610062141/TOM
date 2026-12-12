#!/usr/bin/env python3
# Contrôle de cohérence de la matrice de conformité contrats/zêta
# (docs/conformance/matrice-contrats-zeta.md) contre le disque.
#
# Vérifie mécaniquement :
#   1. chaque ligne de règle de la matrice (identifiant CT-* ou ZT-*)
#      a un statut COUVERT, PARTIEL ou TROU ;
#   2. une règle COUVERT ou PARTIEL référence au moins un cas, et
#      chaque chemin référencé (premier mot de chaque référence entre
#      backticks de la colonne « Cas ») existe sur le disque ;
#   3. une règle TROU ne référence aucun cas (colonne « — ») : un trou
#      se nomme, il ne se masque pas derrière un cas qui n'existe pas ;
#   4. aucun instantané du corpus contrats ne contient le statut
#      UNKNOWN ni le diagnostic TOM-VERIFY-001 (spec/contracts.toml
#      §5 : non produits en 0.4, règle CT-5-03 / CT-8-06) ;
#   5. exhaustivité inverse : tout cas des corpus contrats
#      (tests/contracts/C*.tom), zêta dédié (tests/zeta/*.tom) et
#      zêta des corpus compilateur/lint/parser (fichiers *zeta*.tom)
#      est référencé par au moins une règle de la matrice.
#
# Usage : check_matrice_conformance.py [racine-du-dépôt]
# Code de sortie : 0 si tout est cohérent, 1 sinon (chaque écart est
# nommé sur stderr).
import glob
import os
import re
import sys

ROOT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.getcwd()
MATRICE = os.path.join(ROOT, "docs", "conformance", "matrice-contrats-zeta.md")
STATUTS = ("COUVERT", "PARTIEL", "TROU")
ROW = re.compile(r"^\|\s*((?:CT|ZT)-[A-Z0-9.\-]+)\s*\|")
REF = re.compile(r"`([^`]+)`")

erreurs = []


def main():
    if not os.path.isfile(MATRICE):
        print(f"FAIL matrice introuvable : {MATRICE}", file=sys.stderr)
        return 1
    with open(MATRICE, encoding="utf-8") as f:
        lignes = f.read().splitlines()

    regles = []
    references = set()
    for ligne in lignes:
        m = ROW.match(ligne)
        if not m:
            continue
        rid = m.group(1)
        cols = [c.strip() for c in ligne.strip().strip("|").split("|")]
        if len(cols) != 5:
            erreurs.append(f"{rid} : ligne de matrice à {len(cols)} colonnes, 5 attendues")
            continue
        _id, _enonce, cas, _type, statut = cols
        if statut not in STATUTS:
            erreurs.append(f"{rid} : statut inconnu « {statut} »")
            continue
        refs = []
        for brut in REF.findall(cas):
            chemin = brut.split()[0]
            refs.append(chemin)
            references.add(chemin)
        if statut == "TROU":
            if cas != "—":
                erreurs.append(f"{rid} : règle TROU avec une colonne Cas non vide (« {cas} »)")
        else:
            if not refs:
                erreurs.append(f"{rid} : règle {statut} sans aucun cas référencé")
            for chemin in refs:
                if not os.path.exists(os.path.join(ROOT, chemin)):
                    erreurs.append(f"{rid} : cas référencé absent du disque : {chemin}")
        regles.append((rid, statut))

    if not regles:
        erreurs.append("aucune règle lue dans la matrice")

    # 4. UNKNOWN et TOM-VERIFY-001 ne doivent apparaître dans aucun
    # instantané du corpus contrats.
    for patron in ("tests/contracts/*.expected", "tests/contracts/*.expected-human",
                   "tests/contracts/*.expected-stderr"):
        for chemin in glob.glob(os.path.join(ROOT, patron)):
            with open(chemin, encoding="utf-8") as f:
                contenu = f.read()
            if "UNKNOWN" in contenu:
                erreurs.append(f"statut UNKNOWN présent dans {os.path.relpath(chemin, ROOT)}")
            if "TOM-VERIFY-001" in contenu:
                erreurs.append(f"TOM-VERIFY-001 présent dans {os.path.relpath(chemin, ROOT)}")

    # 5. Exhaustivité inverse : aucun cas des corpus visés ne doit
    # échapper à la matrice.
    for patron in ("tests/contracts/C*.tom", "tests/zeta/*.tom",
                   "tests/compiler/*zeta*.tom", "tests/lint/*zeta*.tom",
                   "tests/parser/*zeta*.tom"):
        for chemin in glob.glob(os.path.join(ROOT, patron)):
            rel = os.path.relpath(chemin, ROOT)
            if rel not in references:
                erreurs.append(f"cas non référencé par la matrice : {rel}")

    nb = {s: sum(1 for _r, st in regles if st == s) for s in STATUTS}
    print(f"matrice : {len(regles)} règles "
          f"({nb['COUVERT']} COUVERT, {nb['PARTIEL']} PARTIEL, {nb['TROU']} TROU), "
          f"{len(references)} références de cas vérifiées")
    if erreurs:
        for e in erreurs:
            print(f"FAIL {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
