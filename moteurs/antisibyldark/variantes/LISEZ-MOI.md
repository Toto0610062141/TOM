# Variantes AntiSybilDark — phase 5 (forks de personnalité)

Six moteurs natifs statiques, même cœur, profils distincts (voir `profil.toml`
de chaque dossier) :

| Exécutable | Nom UCI | Personnalité |
|---|---|---|
| `../antisibyldark.exe` | AntiSybilDark 1.0 | original (aucun biais de style) |
| `capital/antisibyl-capital.exe` | AntiSybil-Capital 1.0 | échanges/simplification (Simplif=90) |
| `bulwark/antisibyl-bulwark.exe` | AntiSybil-Bulwark 1.0 | défense/sécurité du roi (Securite=90) |
| `falcon/antisibyl-falcon.exe` | AntiSybil-Falcon 1.0 | initiative/attaque (Initiative=90) |
| `position/antisibyl-position.exe` | AntiSybil-Position 1.0 | structure/centre (Structure=90) |
| `predator/antisibyl-predator.exe` | AntiSybil-Predator 1.0 | tactique/pièces pendantes (Tactique=90) |

Chaque dossier est une **copie autonome** du cœur (`creer_variantes.py` les
régénère) : build indépendant, `reseau_tom.bin` local, README par variante.

## Rebuild

```bash
bash construire_tout.sh          # les 5 variantes (natif, -O3 -static)
# cœur : ../construis.sh
```

## Vérification (exécutée le 2026-12-29)

`python smoke.py` : les 6 moteurs répondent `uciok`, annoncent leur propre
`id name`, évaluent différemment les mêmes positions (ex. position 2 :
-65 / -65 / -63 / +48 / -20 / +252) et choisissent des coups différents.

## Tournoi round-robin (voir TOURNOI.md)

300+50 ms, 2 parties par appariement (30 parties), couleurs alternées,
ouvertures fixes : **AntiSybilDark 7V/0N/3D (0.700, +147 Elo), Position 0.700,
Falcon 0.600, Capital 0.400, Predator 0.400, Bulwark 0.200**.
Constat honnête : à cette cadence, le moteur original (sans biais de style)
joue le plus fort — les bonus de personnalité coûtent de la profondeur
(prof. moy. 13.9 pour l'original contre 5.4-9.2 pour les variantes).

## Chaîne Texel (texel.py)

`gen` (auto-jeu -> positions.epd), `eval` (evals moteur -> evals.json),
`fit` (échelle k + poids de style par descente de coordonnées, split 80/20).
Exécuté : 249 positions, k=1200 cp, MSE validation 0.0805 -> 0.0766 (gain
modeste, documenté dans texel_report.md).

## Recherche (objectif 3)

History pruning ajouté comme option `HistPrune` (0 = off) et testé :
HistPrune=8 -> 0.500 (+/-0 Elo), HistPrune=16 -> 0.425 (-53 +/-79) sur
20 parties à 400+100 ms : **non retenu**, défaut 0 conservé.
SEE, LMR, aspiration, historique papillon, correction history et TT entrée
unique étaient déjà présents avant cette phase (voir REFERENCE.md).
