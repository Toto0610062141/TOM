# Format SNN3 — contrat d'adaptation pour AntiSybilDark

Objectif : quand le fichier d'entraînement SNN3 sera fourni, le rendre
utilisable par le moteur **sans toucher au moteur** : `snn3.py` le convertit
en `reseau_tom.bin` (format interne, inchangé).

## Formats acceptés par `snn3.py`

1. **Texte** — en-tête `SYBIL-NNUE-TXT 3` (ou `SNN3-TXT 3`), puis sections
   `H n`, `QA n`, `QB n`, `W1 <compte>`, `B1 <compte>`, `W2 <compte>`,
   `B2 <compte>`, chacune suivie de ses entiers (même layout que le
   `SYBIL-NNUE-TXT 2` de référence Sybil).
2. **Binaire** — magic `SNN3` (4 octets), puis `int32 H, NF, OB` little-endian,
   puis les sections `H, QA, QB, W1, B1, W2, B2` en int32 LE bruts.

## Format de sortie (reseau_tom.bin, inchangé)

`w1[3072*256]`, `b1[256]`, `w2[8*512]`, `b2[8]` en int16 little-endian,
soit 1 581 584 octets. Plages de quantification SWAR du chargeur TOM :
w1/b1 ∈ [-16384, 16383], w2 ∈ [-1024, 3071] (12 bits + 1024), b2 int16.

## Contraintes

- Le moteur attend **H = 256** et **NF = 3072** (768 × 4 seaux de roi).
  Si le SNN3 fourni a un autre H, `snn3.py` refuse avec un message clair :
  il faudra alors un reshape/réentraînement (prévoir ce cas).

## Test de bout en bout (à rejouer dès réception du vrai SNN3)

```bash
python snn3.py mon_reseau.snn3 reseau_tom.bin
# puis lancer le moteur depuis son dossier et vérifier :
printf 'position startpos\neval\nquit\n' | ./antisibyldark.exe
```
