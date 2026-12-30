#!/usr/bin/env python3
# Génère les 5 variantes d'AntiSybilDark : copie autonome du cœur du moteur
# + profil de personnalité propre + README. Chaque variante se construit
# ensuite indépendamment (tomc build main.tom -o antisibyl-<nom>.exe).
import pathlib, shutil, subprocess, sys

CORE = pathlib.Path("/mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark")
VAR = CORE / "variantes"

CORE_FILES = ["accel.tom", "bitops.c", "construis.sh", "exploration.tom",
              "livre.tom", "main.tom", "planche.tom", "profil_base.tom",
              "reseau.tom", "reseau_tom.bin", "style.tom", "tables.tom",
              "tom.toml", "uci.tom", "voir.tom"]

# (dossier, nom UCI, simplif, securite, initiative, structure, tactique,
#  tweaks de réglages [(champ, valeur)], description)
VARIANTES = [
    ("capital", "AntiSybil-Capital 1.0", 90, 10, 0, 0, 0, [(3, 170)],
     "Spécialiste des échanges : quand l'évaluation est favorable, bonus à la "
     "simplification (moins de pièces, matériel échangé) et futilité renforcée. "
     "Convertit l'avantage matériel en finales gagnantes."),
    ("bulwark", "AntiSybil-Bulwark 1.0", 10, 90, 0, 10, 0, [(6, 8)],
     "Ultra défensif : bonus à la sécurité du roi (bouclier de pions), pénalité "
     "si le roi est exposé, pruning des coups calmes tardifs plus poussé (LMPBase 8). "
     "Cherche la nullité dans les positions difficiles."),
    ("falcon", "AntiSybil-Falcon 1.0", 0, 10, 90, 0, 20, [(7, 10)],
     "Offensif : bonus à l'initiative (pièces développées, contrôle du centre) et "
     "aux pièces adverses pendantes ; pruning SEE assoupli (SEESeuil 10) pour garder "
     "les sacrifices et les attaques contre le roi."),
    ("position", "AntiSybil-Position 1.0", 0, 0, 20, 90, 0, [],
     "Positionnel : bonus à la structure de pions (pions centraux, pénalité des "
     "pions isolés) et au contrôle du centre ; initiative modérée pour l'amélioration "
     "progressive des pièces."),
    ("predator", "AntiSybil-Predator 1.0", 0, 0, 10, 0, 90, [(7, 8)],
     "Tactique : bonus maximal aux pièces adverses attaquées et non défendues "
     "(fourchettes, clouages, attaques doubles) ; pruning SEE au ras des captures "
     "(SEESeuil 8) pour ne rien rater."),
]

PROFIL_TPL = """# Profil de la variante {nom} — généré par creer_variantes.py
# Personnalité : {desc}

import profil as _p  # non : TOM n'a pas d'alias — on redéfinit ma_profil ici.
"""

def profil_tom(nom, simplif, securite, initiative, structure, tactique, tweaks, desc):
    # réglages de base + tweaks champ par champ
    base = [2048, 2176, 130, 300, 240, 4, 22, 3, 12, 0, 40, 0]
    for champ, valeur in tweaks:
        base[champ - 1] = valeur
    reg = "Reglages(" + ", ".join(str(v) for v in base) + ")"
    return f"""# ==============================================================================
# {nom} — profil.toml (variante de AntiSybilDark)
#
# {desc}
# Poids de style : simplif={simplif} securite={securite} initiative={initiative}
#                  structure={structure} tactique={tactique}
# ==============================================================================

pub struct Reglages:
    base_red: Int
    div_red: Int
    marge_fut: Int
    marge_rfp: Int
    marge_razo: Int
    seuil_lmp: Int
    seuil_see: Int
    base_nmp: Int
    marge_sing: Int
    corr_poids: Int
    aspi_depart: Int
    hist_prune: Int

pub struct Profil:
    nom: String
    reg: Reglages
    simplif: Int
    securite: Int
    initiative: Int
    structure: Int
    tactique: Int

pub def reglages_defauts() -> Reglages:
    return {reg}

pub def ma_profil() -> Profil:
    return Profil("{nom}", reglages_defauts(), {simplif}, {securite}, {initiative}, {structure}, {tactique})

pub def reg_modifier(r: Reglages, v: Int, champ: Int) -> Reglages:
    if champ == 1:
        return Reglages(v, r.div_red, r.marge_fut, r.marge_rfp, r.marge_razo, r.seuil_lmp, r.seuil_see, r.base_nmp, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 2:
        return Reglages(r.base_red, v, r.marge_fut, r.marge_rfp, r.marge_razo, r.seuil_lmp, r.seuil_see, r.base_nmp, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 3:
        return Reglages(r.base_red, r.div_red, v, r.marge_rfp, r.marge_razo, r.seuil_lmp, r.seuil_see, r.base_nmp, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 4:
        return Reglages(r.base_red, r.div_red, r.marge_fut, v, r.marge_razo, r.seuil_lmp, r.seuil_see, r.base_nmp, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 5:
        return Reglages(r.base_red, r.div_red, r.marge_fut, r.marge_rfp, v, r.seuil_lmp, r.seuil_see, r.base_nmp, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 6:
        return Reglages(r.base_red, r.div_red, r.marge_fut, r.marge_rfp, r.marge_razo, v, r.seuil_see, r.base_nmp, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 7:
        return Reglages(r.base_red, r.div_red, r.marge_fut, r.marge_rfp, r.marge_razo, r.seuil_lmp, v, r.base_nmp, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 8:
        return Reglages(r.base_red, r.div_red, r.marge_fut, r.marge_rfp, r.marge_razo, r.seuil_lmp, r.seuil_see, v, r.marge_sing, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 9:
        return Reglages(r.base_red, r.div_red, r.marge_fut, r.marge_rfp, r.marge_razo, r.seuil_lmp, r.seuil_see, r.base_nmp, v, r.corr_poids, r.aspi_depart, r.hist_prune)
    if champ == 10:
        return Reglages(r.base_red, r.div_red, r.marge_fut, r.marge_rfp, r.marge_razo, r.seuil_lmp, r.seuil_see, r.base_nmp, r.marge_sing, v, r.aspi_depart, r.hist_prune)
    return Reglages(r.base_red, r.div_red, r.marge_fut, r.marge_rfp, r.marge_razo, r.seuil_lmp, r.seuil_see, r.base_nmp, r.marge_sing, r.corr_poids, v)

pub def modifier_style(p: Profil, v: Int, champ: Int) -> Profil:
    if champ == 1:
        return Profil(p.nom, p.reg, v, p.securite, p.initiative, p.structure, p.tactique)
    if champ == 2:
        return Profil(p.nom, p.reg, p.simplif, v, p.initiative, p.structure, p.tactique)
    if champ == 3:
        return Profil(p.nom, p.reg, p.simplif, p.securite, v, p.structure, p.tactique)
    if champ == 4:
        return Profil(p.nom, p.reg, p.simplif, p.securite, p.initiative, v, p.tactique)
    return Profil(p.nom, p.reg, p.simplif, p.securite, p.initiative, p.structure, v)

pub def avec_reglages(p: Profil, r: Reglages) -> Profil:
    return Profil(p.nom, r, p.simplif, p.securite, p.initiative, p.structure, p.tactique)
"""

README_TPL = """# {nom}

Variante de **AntiSybilDark** (branche `zerokit-port`, phase 5).

{desc}

- **Nom UCI** : `{nom}`
- **Poids de style** : Simplif={simplif}, Securite={securite}, Initiative={initiative}, Structure={structure}, Tactique={tactique}
- **Réglages de recherche** : {tweaks_txt}
- **Exécutable** : `antisibyl-{dossier}.exe` (natif statique, autonome ; `reseau_tom.bin` à côté)

## Build

```bash
cd variantes/{dossier}
TOM_CC='gcc -O3 -static' tomc build main.tom -o antisibyl-{dossier}.exe --link bitops.c
```

## Test rapide

```bash
printf 'uci\\nquit\\n' | ./antisibyl-{dossier}.exe        # id name {nom}
printf 'position startpos\\neval\\ngo movetime 500\\nquit\\n' | ./antisibyl-{dossier}.exe
```
"""

def main():
    # le cœur expose profil_base.tom (profil par défaut renommé) pour que
    # les variantes puissent écraser profil.toml librement
    shutil.copy(CORE / "profil.tom", CORE / "profil_base.tom")
    for dossier, nom, si, se, ini, st, ta, tweaks, desc in VARIANTES:
        d = VAR / dossier
        if d.exists():
            shutil.rmtree(d)
        d.mkdir(parents=True)
        for f in CORE_FILES:
            src = CORE / f
            if src.exists():
                shutil.copy(src, d / f)
        shutil.copy(CORE / "profil_base.tom", d / "profil_base.tom")
        (d / "profil.tom").write_text(profil_tom(nom, si, se, ini, st, ta, tweaks, desc), encoding="utf-8")
        tweaks_txt = ", ".join(f"champ {c} = {v}" for c, v in tweaks) or "défauts du moteur original"
        (d / "README.md").write_text(README_TPL.format(nom=nom, dossier=dossier, desc=desc,
            simplif=si, securite=se, initiative=ini, structure=st, tactique=ta, tweaks_txt=tweaks_txt), encoding="utf-8")
        print("variante prête :", d)

if __name__ == "__main__":
    main()
