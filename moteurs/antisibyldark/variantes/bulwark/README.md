# AntiSybil-Bulwark 1.0

Variante de **AntiSybilDark** (branche `zerokit-port`, phase 5).

Ultra défensif : bonus à la sécurité du roi (bouclier de pions), pénalité si le roi est exposé, pruning des coups calmes tardifs plus poussé (LMPBase 8). Cherche la nullité dans les positions difficiles.

- **Nom UCI** : `AntiSybil-Bulwark 1.0`
- **Poids de style** : Simplif=10, Securite=90, Initiative=0, Structure=10, Tactique=0
- **Réglages de recherche** : champ 6 = 8
- **Exécutable** : `antisibyl-bulwark.exe` (natif statique, autonome ; `reseau_tom.bin` à côté)

## Build

```bash
cd variantes/bulwark
TOM_CC='gcc -O3 -static' tomc build main.tom -o antisibyl-bulwark.exe --link bitops.c
```

## Test rapide

```bash
printf 'uci\nquit\n' | ./antisibyl-bulwark.exe        # id name AntiSybil-Bulwark 1.0
printf 'position startpos\neval\ngo movetime 500\nquit\n' | ./antisibyl-bulwark.exe
```
