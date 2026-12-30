# AntiSybil-Capital 1.0

Variante de **AntiSybilDark** (branche `zerokit-port`, phase 5).

Spécialiste des échanges : quand l'évaluation est favorable, bonus à la simplification (moins de pièces, matériel échangé) et futilité renforcée. Convertit l'avantage matériel en finales gagnantes.

- **Nom UCI** : `AntiSybil-Capital 1.0`
- **Poids de style** : Simplif=90, Securite=10, Initiative=0, Structure=0, Tactique=0
- **Réglages de recherche** : champ 3 = 170
- **Exécutable** : `antisibyl-capital.exe` (natif statique, autonome ; `reseau_tom.bin` à côté)

## Build

```bash
cd variantes/capital
TOM_CC='gcc -O3 -static' tomc build main.tom -o antisibyl-capital.exe --link bitops.c
```

## Test rapide

```bash
printf 'uci\nquit\n' | ./antisibyl-capital.exe        # id name AntiSybil-Capital 1.0
printf 'position startpos\neval\ngo movetime 500\nquit\n' | ./antisibyl-capital.exe
```
