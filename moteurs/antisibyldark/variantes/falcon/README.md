# AntiSybil-Falcon 1.0

Variante de **AntiSybilDark** (branche `zerokit-port`, phase 5).

Offensif : bonus à l'initiative (pièces développées, contrôle du centre) et aux pièces adverses pendantes ; pruning SEE assoupli (SEESeuil 10) pour garder les sacrifices et les attaques contre le roi.

- **Nom UCI** : `AntiSybil-Falcon 1.0`
- **Poids de style** : Simplif=0, Securite=10, Initiative=90, Structure=0, Tactique=20
- **Réglages de recherche** : champ 7 = 10
- **Exécutable** : `antisibyl-falcon.exe` (natif statique, autonome ; `reseau_tom.bin` à côté)

## Build

```bash
cd variantes/falcon
TOM_CC='gcc -O3 -static' tomc build main.tom -o antisibyl-falcon.exe --link bitops.c
```

## Test rapide

```bash
printf 'uci\nquit\n' | ./antisibyl-falcon.exe        # id name AntiSybil-Falcon 1.0
printf 'position startpos\neval\ngo movetime 500\nquit\n' | ./antisibyl-falcon.exe
```
