# Plan de portage macOS Apple Silicon (M1) — tomc natif arm64

_Supplément au `plan-macos-tomc.md` (qui reste valable pour le dialecte
Mach-O, les symboles `_`, les sections, le driver et le runtime — tout ce qui
n'est pas spécifique x86-64). Ici : la stratégie pour un Mac **M1 (arm64)**._

## 0. Décision structurante

Sur M1, produire du x86-64 (via Rosetta 2) n'a **aucun intérêt perf** : Rosetta
traduit à la volée, et le backend c11 (clang natif arm64) le battrait toujours.
Le x86-64 natif ne resterait qu'un outil de *validation de correction* — et on
l'a déjà validé sous Windows.

**Le vrai chantier est donc un backend natif arm64** : un nouveau
`nativegen_arm64.c` qui consomme le même IR que `llvmgen.c` et
`nativegen.c` (interface `tom_nativegen`, `backend_native/nativegen.h`).

## 1. Ce qui est réutilisable tel quel (vérifié dans le code)

- **Le pipeline entier jusqu'à l'IR** : frontend, typage, monomorphisation,
  contrats, `tom_ir_build`. Zéro changement.
- **La couche types/layout de nativegen.c** (l. 87-1187, ~1 100 lignes) :
  parsing des types IR, mangling, tailles/alignements, offsets de champs,
  Option/Result en valeur. La disposition mémoire suit l'ABI C — **identique
  sur arm64 macOS** (structs C alignés pareil pour ce que TOM utilise).
  → à extraire dans un `nativegen_common.c` partagé ou à dupliquer au
  démarrage puis diverger proprement.
- **Le runtime C** (`runtime.c`) : compilé par la cible, rien à changer.
- **Le driver** (`driver/tomc.c`) : `cc` = clang sur Mac, il assemble et lie
  l'arm64 Mach-O tel quel. Ajouter seulement le choix du codegen selon
  l'archi (`__aarch64__`), et vérifier `-lm`.
- **Mach-O** : préfixe `_` des symboles, `.section __TEXT,__rodata`,
  pas de `.note.GNU-stack` — voir plan-macos-tomc.md §2.1-2.2 (s'applique
  à l'arm64 à l'identique).
- **La méthodologie** gagnante du portage Win64 : oracle `clang -S` (compiler
  du C équivalent et recopier le patron exact), un commit par brique,
  corpus natif + repros comme garde-fous.

## 2. Ce qui change — l'ABI et le jeu d'instructions (Aarch64 / AAPCS64)

| Sujet | x86-64 (actuel) | arm64 (cible) |
|---|---|---|
| Arguments entiers | rdi, rsi, rdx, rcx, r8, r9 | **x0–x7** |
| Arguments flottants | xmm0–7 | **v0–v7** |
| Retour struct (sret) | pointeur caché %rdi (SV) / %rcx (Win) | **pointeur caché x8** |
| Registres callee-saved | rbx, rbp, r12–r15 | **x19–x28, x29 (fp), x30 (lr), d8–d15** |
| Prologue/épilogue | push rbp / leave | **stp x29, x30, [sp, -N]! … ldp** |
| Indice de pile | rbp ou rsp relatif | sp/fp relatif, **red zone 128 o** utilisable |
| Adressage PC-relatif | `leaq …(%rip)` | **adrp + add** (4 Ko de granularité) |
| Grandes constantes | mov imm64 | **movz/movk ×2-4** |
| Division/modulo | idiv (rdx:rax) | **sdiv/udiv + msub** |
| Taille d'instruction | variable | **fixe 32 bits** |
| Shadow space | 32 o (Win) | **aucun** |
| Structs ≤ 16 o en registres | classification System V | classification AAPCS64 (dont HFA : agrégats de flottants passés en v0–v7) |
| Sondage de pile grand cadre | `subq` + sonde page (Windows) | **à vérifier empiriquement sur Mac** (page de garde ; voir quel patron clang émet) |
| Bool/octets/16 bits | movs/movz subregs (al/ax) | registres 32/64 bits, `ldrb/ldrh/strb/strh` |

La **classification des agrégats** (fonctions `classify_into`/`cls_merge`,
nativegen.c l. 894-960) est System V : à réécrire en AAPCS64 (règle plus
simple : ≤ 16 o en 1-2 registres selon la taille, HFA en registres v).
C'est le seul point d'ABI piégeux — le bug heap `4cff565` venait exactement
d'une classification maltraitée, donc la leçon est acquise : valider par
oracle `clang -S` sur chaque forme de struct.

## 3. Gains attendus et références

- Référence de correction **et** de perf sur M1 : `--backend c11` et
  `--backend llvm` produisent de l'arm64 natif via clang/LLVM — à faire
  marcher en premier (étape 2 du plan), ils servent d'oracle permanent.
- Le backend natif arm64 vise ensuite la parité/perf vs c11 comme sous
  Windows (règle E, forwarding, sondage — les optimizations déjà acquises
  se transposent, les gains se mesurent à nouveau sur le Mac).

## 4. Jalons proposés

1. **J1 — tomc sur M1 (jour 1)** : installer zig (déjà utilisé par
   `build/rebuild.sh`) ou clang, `sh build/rebuild.sh` sur le Mac, `tomc test`.
   Le backend c11 doit produire des binaires arm64 natifs immédiatement ;
   LLVM aussi si LLVM 18 est dispo sur Mac. → banc de référence hyperfine
   c11/llvm (benchs + repro-nnue côté moteur).
2. **J2 — x86-64 Mach-O sous Rosetta (optionnel, 1-2 h)** : brancher
   `TOM_NATMAC` sur le codegen x86-64 existant (préfixe `_` + sections +
   sondage, plan-macos-tomc.md). Utilité : valider la couche Mach-O
   (sections, driver, runtime, liaison) indépendamment du codegen arm64,
   dans Rosetta. On peut sauter ce jalon, mais il dérisque J3 à moindre coût.
3. **J3 — arm64 : socle** : `nativegen_arm64.c` minimal — scalaires Int,
   appels au runtime, prologue/épilogue, main. Corpus minimal vert.
   Développement possible **depuis Windows** : zig sait cross-assembler
   (`zig cc -target aarch64-macos -c programme.s`) — on valide la syntaxe
   des directives Mach-O arm64 sans Mac ; la validation sémantique attend
   le Mac.
4. **J4 — arm64 : types agrégés** : structs/Option/Result/tableaux,
   classification AAPCS64 (oracle `clang -S` sur chaque forme), FFI.
   Corpus natif complet (151 attendus) + repros (`repro_r205.tom` pour la
   pile, `repro-nnue.tom` pour le tas).
5. **J5 — arm64 : flottants, fermetures, égalité profonde, aides par type.**
6. **J6 — perf** : transposer règle E + forwarding, mesurer vs c11 sur M1,
   puis le moteur Candide en arm64 (là où Rosetta ne pardonne pas).

## 5. Honnêteté sur l'ampleur

`nativegen.c` fait 8 098 lignes dont ~6 500 d'émission x86-64. J3-J5 = une
réécriture complète de la couche d'émission, guidée par l'IR et l'oracle
clang — c'est le même ordre de grandeur que le travail déjà fait pour le
portage Win64, étalé sur plusieurs sessions. J1-J2 sont, eux, quasi
immédiats. Ce qui manquera toujours depuis Windows : l'exécution — chaque
jalon se clôt sur le Mac par un `tomc test` + corpus.
