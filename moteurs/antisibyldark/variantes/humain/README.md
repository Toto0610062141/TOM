# AntiSybil-Humain 1.0

Variante de **AntiSybilDark** qui joue ses ouvertures **comme un humain de
niveau 1200-1700 Elo** : livre Polyglot `livre_1200_1700.bin` (67 638 entrées,
38 676 positions, profondeur 32 demi-coups) construit depuis 150 000 parties
réelles Lichess 2026-11 de joueurs 1200-1700 Elo (Blitz/Rapid/Classical).

- **Tirage pondéré** par les fréquences réelles (pas de tirage uniforme) :
  depuis startpos, ~54 % 1.e4, ~30 % 1.d4, etc. (mesuré : 49 %/33 % sur 150 tirages).
- **Nom UCI** : `AntiSybil-Humain 1.0`
- **Exécutable** : `antisibyl-humain.exe` (natif statique autonome ;
  `reseau_tom.bin` et `livre_1200_1700.bin` dans le même dossier)
- Livre désactivable avec l'option UCI habituelle `OwnBook value false`.

## Build

```bash
cd variantes/humain
TOM_CC='gcc -O3 -static' tomc build main.tom -o antisibyl-humain.exe --link bitops.c
```

## Source du livre

`Livre-ouvertures-1200-1700.zip` (fourni) — `livre-1200-1700.bin` copié tel quel.
