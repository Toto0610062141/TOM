# BRIEF — Session Mac (Apple Silicon M1) : tomc natif arm64 + port ZeroKit

Tu reprends le chantier TOM sur un Mac M1. Deux volets : (1) faire tourner
tomc sur M1 et lancer le backend natif **arm64** (J1-J6 ci-dessous), (2)
continuer le port de ZeroKit en TOM pur. Ce brief est autoportant.

## 0. Mise en place (jour 1)

1. `git clone https://github.com/Toto0610062141/TOM` puis
   `git checkout zerokit-port` : cette branche contient `zerokit/` avec
   tout le travail déjà fait (PoC + plans + tests). Le reste est le dépôt
   du compilateur tomc (TOM 1.6, tomc 2.0.0).
2. Compiler tomc : `sh build/rebuild.sh` (~2 min). Le script appelle
   `zig cc` ; sur Mac, `brew install zig` et vérifier le chemin du zig
   dans `build/bin/cc.sh` (il pointe vers un chemin Windows) — au besoin
   le remplacer par `clang` (présent via les Command Line Tools Xcode).
3. Sanité : `tomc test` doit être vert. Puis banc de référence M1 :
   backends `--backend c11` et `--backend llvm` produisent de l'arm64
   natif via clang/LLVM — ce sont tes oracles permanents de correction
   ET de perf (hyperfine ou `perf stat` n'existe pas sur Mac : utiliser
   `hyperfine` via brew).

## 1. État du travail ZeroKit (branche zerokit-port, dossier zerokit/)

Tout est testé c11 + natif x86-64 sous Windows ; ~5 200 lignes TOM,
75+ tests verts. Chaque module a son `test_*.tom` (harnas `assert`).

- `poc/spring_1d.tom` — physique ressort (3 tests).
- `poc/flex_layout.tom` — flexbox complet + grille auto + RTL (11/11) ;
  `liste_virtuelle.tom` + `maconnerie.tom` (13/13, tri fusion, culling
  O(log N), échelle 10k-20k).
- `poc/tampon_texte.tom` — piece-table UTF-16, undo/redo, codecs
  UTF-8↔UTF-16 purs (15 groupes). Perf : 0,6 ms/insert à 140 Ko.
- `poc/selection.tom` + `routeur.tom` + `pile_undo.tom` — couche Input
  Finder (⌘/⇧/marquee), accords clavier macOS exacts, pile undo coalescée
  (test_input.tom, 8 groupes).
- `poc/etat_editeur.tom` — port COMPLET de TextEditorState.swift (776 l.) :
  36 commandes, undo/redo coalescé (750 ms, pile 128), kill-ring Emacs,
  IME complète (pré-composition, annulation propre, clauses), déplacements
  verticaux monospace. test_editeur.tom : 13 groupes TOUT OK.
- `poc/collections.tom` = copie locale de la stdlib (le dossier PoC n'a pas
  les modules stdlib sur son chemin) — à ne pas modifier.
- `analyse-portabilite.md` : cartographie ZeroKit ↔ TOM.
- `plan-macos-tomc.md` : portage macOS (Mach-O, symboles `_`, sections,
  driver, runtime) — tout ce qui n'est pas spécifique arm64.
- `plan-arm64-tomc.md` : **le plan du chantier arm64** (à lire en premier).

Commande type (dans `zerokit/poc/`) :
`tomc check test_editeur.tom && tomc build test_editeur.tom -o /tmp/t && /tmp/t`

## 2. Chantier compilateur : backend natif arm64 (jalons)

Résumé du plan (détails et tableaux ABI dans `plan-arm64-tomc.md`) :
sur M1 produire du x86-64 via Rosetta n'a aucun intérêt ; le chantier
est un `nativegen_arm64.c` qui consomme le même IR que `llvmgen.c` /
`nativegen.c`.

- **J1** — tomc sur M1 : build + `tomc test` + bancs c11/llvm de référence
  (hyperfin). Quasi immédiat.
- **J2** (optionnel, 1-2 h) — x86-64 Mach-O sous Rosetta : brancher
  `TOM_NATMAC` sur le codegen existant pour valider la couche Mach-O
  (sections, driver, runtime, liaison) indépendamment de l'arm64.
- **J3** — arm64 socle : scalaires Int, appels runtime, prologue/épilogue
  `stp x29, x30`, main. Corpus minimal vert. (Le développement peut se
  faire depuis Windows : `zig cc -target aarch64-macos` cross-assemble ;
  la validation sémantique attend le Mac.)
- **J4** — types agrégés : structs/Option/Result/tableaux, classification
  **AAPCS64** (x0-x7, x8 sret, HFA en v0-v7). ATTENTION : la classification
  System V actuelle est le point piégeux (le bug heap 4cff565 venait de
  ça). Oracle : `clang -S` sur chaque forme de struct.
- **J5** — flottants, fermetures, égalité profonde, aides par type.
- **J6** — perf : transposer règle E (élision retain/release) et
  forwarding, mesurer vs c11 sur M1, puis le moteur Candide en arm64.

Ampleur honnête : `nativegen.c` = 8 098 lignes dont ~6 500 d'émission
x86-64. J3-J5 = réécriture complète de la couche d'émission, même ordre
de grandeur que le portage Win64 déjà fait, étalé sur plusieurs sessions.

## 3. Prochaines étapes ZeroKit (continuation du port)

1. `TextSelection.swift` (390 l.) — abstraction mesureur monospace
   (avance = 0,6 × taille par unité), même facture v1 que etat_editeur.
2. `ZeroKitOverlayManager.swift` (362 l.), OKLab + WCAG (~600 l.),
   shaders MSL → script de génération TOM (données).
3. Écarts v1 documentés en tête de chaque module (à relire avant d'étendre).

## 4. Règles de la maison

- Suis `AGENTS.md` du dépôt (TOM 1.6 : 4 espaces, pas d'accolades/`;`,
  `def main() -> Int`, génériques `f[Int](x)`, `Option`/`Result` par
  `match`/`?`, `array_push` rend un NOUVEAU tableau, etc.).
- Pièges TOM fréquents : `bit_and`/`shl` UInt-only (helpers int_to_uint) ;
  pas d'if-expression/ternaire (helpers `opt_si`/`si_f`) ; `Option == None`
  interdit (helpers `opt_vide_*` + match) ; `and` en fin de ligne interdit ;
  `concat` = exactement 2 args ; `string_from_bytes` rend un `Result` ;
  pas de `Array[Array]` (struct wrapper) ; littéraux flottants avec partie
  fractionnaire ; mutation de champs OK sur copie `let mut` ; bras de
  `match` sur littéraux Int.
- Oracles de test : les calculer À LA MAIN depuis le source Swift ; le
  piège récurrent : un état neuf place le caret en FIN de texte.
- Un commit par brique, message en français, gains chiffrés pour la perf ;
  mesurer en passes entrelacées (machine bruitée ±15 % côté Windows — sur
  Mac, utiliser hyperfine proprement).
- **Jamais de push sans l'accord explicite de Thomas.**

## 5. Coordination

- Une session Windows (tomc-perf) reste active : elle tient l'état
  complet du chantier (scratchpad) et peut continuer ZeroKit ou le
  cross-développement J3. Coordination CPU via messages inter-sessions
  si les deux tournent en parallèle.
- Le moteur d'échecs Candide-NNUE (autre chantier, dossier séparé) a
  bénéficié du backend natif x86-64 : natif +9/+11 % vs c11. Le backend
  arm64 vise la même parité sur M1.
