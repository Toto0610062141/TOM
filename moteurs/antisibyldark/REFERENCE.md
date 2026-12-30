# AntiSybilDark — référence consolidée (phase 5, point de départ)

Commit de référence : `3e8b2d4` (branche `zerokit-port`).

## Identification

- Nom UCI : `AntiSybilDark 1.0`
- Binaire natif autonome : `antisibyldark.exe` (gcc MinGW `-O3 -static`, aucun DLL requis)
- Compilateur : tomc 2.0.0 buildé depuis `origin/master` (468d101, 2026-12-30, inclut
  l'allocation de registres du backend natif) installé dans
  `%LOCALAPPDATA%\Programs\TOM\bin\tomc.exe` (ancien build conservé :
  `tomc.exe.bak-2.0.0`). Le backend natif ne convient pas encore au moteur
  (TOM-BUILD-006 sur la FFI) : build C11 + gcc `-O3 -static`.
- Build WSL : `/root/moteurs/bin/antisibyldark` (gcc `-O3 -march=native`)
- Réseau : `reseau_tom.bin` (obligatoire dans le CWD)

## Commandes de vérification

```bash
# build natif (Git Bash) + WSL
bash construis.sh
wsl.exe bash //mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark/construis.sh

# tests
TOM_CC='gcc -O3 -static' tomc run test_planche.tom --link bitops.c   # perft 6 positions
TOM_CC='gcc -O3 -static' tomc run test_vives.tom   --link bitops.c   # coups vifs / quiescence
TOM_CC='gcc -O3 -static' tomc run test_accel.tom   --link bitops.c   # tables PEXT / bits

# banc (WSL) : nœuds à profondeur 10 + profondeur atteinte en 500 ms, 7 positions
wsl.exe bash //mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark/banc.sh Nom [Opt=Valeur...]

# match (WSL ou natif)
python3 matchs.py --games N --base 300 --inc 50 --threads 2
```

## Résultats de référence (2026-12-29, branche zerokit-port @ 3e8b2d4)

| Test | Résultat |
|---|---|
| perft (6 positions, prof. 3-5) | TOUT PERFT OK (197281 / 97862 / 674624 / 422333 / 2103487 / 3894594) |
| test_vives / test_accel | OK |
| Eval vs binaire précédent (12 FEN) | 12/12 identiques |
| nps WSL startpos 5 s (avant PEXT/C) | ~20-27k ; après : ~27-48k (+73 %) |
| banc `NouveauxDefauts` | noeuds(d10)=1 176 310, profondeur(500ms)=247 |
| Match vs Sybil 300+50 ms, 40 parties | **16 V / 0 N / 24 D, score 0.400, Elo -70 ± 56** |
| Match vs Sybil 300+50 ms, 12 parties (avant optimisations) | 0 V / 0 N / 12 D, score 0.000 |

Réglages par défaut : LMRBase=2048, RFPMargin=300, Aspi=40, CorrPoids=0
(élus par 6 rounds de matchs A/B de 20 parties à 400+100 ms).

## Points faibles identifiés

1. Marge de manœuvre tactique encore négative vs Sybil (24 défaites sur 40).
2. Quiescence et SEE présents mais pas de ProbCut.
3. Table de transposition à entrée unique (remplacement par profondeur).
4. Pas de personnalisation de l'évaluation (un seul profil).
5. Pas de chaîne de tuning automatisée des poids.
