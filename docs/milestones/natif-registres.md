# Backend natif : allocation de registres et runtime allégé

Travail du 29 décembre 2026, à partir de TOM-master (tomc 2.0.0). Aucune
règle du langage ne change et le numéro de version n'a pas été touché :
il revient au responsable du projet.

## Ce qui change

- `compiler/backend_native/regopt.c` (nouveau) : relit l'assembleur de
  chaque fonction, élève les cases de pile en registres virtuels, propage
  copies et constantes, intègre les petites fonctions, annule les paires
  retain/release inutiles, puis colorie les registres. Une fonction
  contenant une forme inconnue est recopiée telle quelle.
- `nativegen.c` : `shr`, `bit_and`, `array_len`, `abs`… émis en ligne ;
  pré-passes rendues linéaires (table de hachage).
- `ir/optimizer.c` : élimination de code mort linéaire, même résultat.
- `runtime/tom_runtime.h` : débordements lus sur le drapeau matériel avec
  gcc et clang (la multiplication `Int` faisait des divisions), branches
  rares hors ligne, bornes en une comparaison. Sans ces compilateurs, le
  code C11 pur d'origine reste utilisé.
- `selfhost/runtime_text.tom` : régénéré par `gen_runtime_text.py`.

## Défauts corrigés

1. Natif : un produit `UInt` débordant pouvait rendre un résultat faux
   sans erreur (2^64 - 1 fois 2). Test N002.
2. Natif et LLVM : une ressource de contexte partagée par deux zêtas
   était libérée deux fois (corruption mémoire). Test N004.
3. Natif : `T()` sur un `extern struct` était refusé (TOM-BUILD-006).

## Mesures

Temps processeur en secondes, essais entrelacés, moyenne du quart le plus
rapide de 12 essais ; Xeon 2,1 GHz partagé, bruit d'environ 5 %.
« clang » : options livrées avec chaque moteur ; pour ROOKTOM, celles de
`cc-rapide.sh`. Mêmes nœuds et mêmes coups partout.

| Moteur | natif avant | natif après | gcc avant | gcc après | clang avant | clang après |
|---|---|---|---|---|---|---|
| moteur-complet, prof. 17 | 1,510 | 0,355 | 0,537 | 0,291 | 0,342 | 0,254 |
| SYBIL-TOM, prof. 16 | 1,605 | 0,381 | 0,541 | 0,346 | 0,385 | 0,330 |
| ROOKTOM 1.2, prof. 6 | 1,195 | 0,610 | 0,693 | 0,549 | 0,603 | 0,547 |
| Ch'ti Husarz, prof. 12 | refusé | 0,495 | 0,697 | 0,654 | 0,471 | 0,414 |

Compilation native de moteur-complet : 29,4 s avant, 2,6 s après.

## Vérifications

- `make test` vert ; corpus natif contre C11 : 461 programmes identiques,
  1 refus déjà connu (F13, frontière OD-078).
- Fuzzing différentiel du natif : 1 560 programmes, 0 échec.
- Point fixe : tomc-sh compilé en natif régénère le même C que la
  référence, et l'étape suivante est identique.
- valgrind sur les 461 binaires natifs de la version finale :
  aucune erreur mémoire.
- tomc sous ASan/UBSan sur 489 programmes : aucune erreur, sortie
  déterministe.

## Limites

- L'allocateur ne sert que sous Linux x86-64. Sous Windows, le générateur
  direct est conservé ; il compile pour cette cible mais n'y a pas été
  exécuté. Le correctif `UInt` s'y applique.
- Les flottants restent en pile ; pas d'instructions vectorielles.
- `TOM_NATIF_DIRECT=1` désactive l'allocateur (comparaison) ;
  `TOM_REGOPT_DEBUG=1` signale les fonctions refusées.
