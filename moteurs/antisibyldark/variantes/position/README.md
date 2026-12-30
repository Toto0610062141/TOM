# AntiSybil-Position 1.0

Variante de **AntiSybilDark** (branche `zerokit-port`, phase 5).

Positionnel : bonus à la structure de pions (pions centraux, pénalité des pions isolés) et au contrôle du centre ; initiative modérée pour l'amélioration progressive des pièces.

- **Nom UCI** : `AntiSybil-Position 1.0`
- **Poids de style** : Simplif=0, Securite=0, Initiative=20, Structure=90, Tactique=0
- **Réglages de recherche** : défauts du moteur original
- **Exécutable** : `antisibyl-position.exe` (natif statique, autonome ; `reseau_tom.bin` à côté)

## Build

```bash
cd variantes/position
TOM_CC='gcc -O3 -static' tomc build main.tom -o antisibyl-position.exe --link bitops.c
```

## Test rapide

```bash
printf 'uci\nquit\n' | ./antisibyl-position.exe        # id name AntiSybil-Position 1.0
printf 'position startpos\neval\ngo movetime 500\nquit\n' | ./antisibyl-position.exe
```
