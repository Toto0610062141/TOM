# AntiSybil-Predator 1.0

Variante de **AntiSybilDark** (branche `zerokit-port`, phase 5).

Tactique : bonus maximal aux pièces adverses attaquées et non défendues (fourchettes, clouages, attaques doubles) ; pruning SEE au ras des captures (SEESeuil 8) pour ne rien rater.

- **Nom UCI** : `AntiSybil-Predator 1.0`
- **Poids de style** : Simplif=0, Securite=0, Initiative=10, Structure=0, Tactique=90
- **Réglages de recherche** : champ 7 = 8
- **Exécutable** : `antisibyl-predator.exe` (natif statique, autonome ; `reseau_tom.bin` à côté)

## Build

```bash
cd variantes/predator
TOM_CC='gcc -O3 -static' tomc build main.tom -o antisibyl-predator.exe --link bitops.c
```

## Test rapide

```bash
printf 'uci\nquit\n' | ./antisibyl-predator.exe        # id name AntiSybil-Predator 1.0
printf 'position startpos\neval\ngo movetime 500\nquit\n' | ./antisibyl-predator.exe
```
