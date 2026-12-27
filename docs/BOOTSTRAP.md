# Reconstruire tomc depuis zéro (bootstrap)

Guide de contribution : comment obtenir un compilateur TOM complet à
partir des seules sources du kit, et comment prouver que le
compilateur s'auto-héberge. Statut de test : **Linux x86-64 et macOS
ARM64** (C11 et LLVM ; générateur natif x86-64 historique et socle J3
Int du backend natif sur macOS arm64) ; la chaîne n'a jamais été
exécutée sous Windows.

## Prérequis

- Un compilateur C11 (`gcc` ou `clang`) et `make`.
- `python3` (scripts de test, fuzzing, génération des PDF).
- Pour le backend LLVM seulement : `clang-18`, `llvm-link-18`
  (outillage LLVM 18). Sous macOS ARM64, `brew install llvm@18`
  suffit : `tomc` retrouve automatiquement le préfixe Homebrew
  `llvm@18` (y compris son `llvm-link` non suffixé), même s'il n'est
  pas dans le `PATH`.
- Pour `make pdf` seulement : le module Python `reportlab`
  (`pip install reportlab`).

Aucun binaire précompilé n'est requis : le kit ne contient que des
sources.

## Étape 1 — le bootstrap C (stage0)

```sh
make            # construit build/tomc, build/tomlex, build/tomparse
build/tomc --help
```

`build/tomc` est le compilateur de référence, écrit en C11
(`compiler/`). C'est lui qui amorce la chaîne : c'est le seul
artefact dont on suppose l'existence au départ, et il se reconstruit
entièrement depuis les sources C.

## Étape 2 — la chaîne d'amorçage

```sh
sh scripts/bootstrap_selfhost.sh build/tomc
```

Le script enchaîne, dans `build/selfhost/` :

1. **stage0 → stage1** : le tomc C compile les sources du compilateur
   écrit en TOM (`selfhost/*.tom`, racine `selfhost/main.tom`) et
   produit le binaire `stage1`.
2. **stage1 → stage2.c** : stage1 compile ces mêmes sources et
   produit `stage2.c`, compilé en binaire `stage2`.
3. **stage2 → stage3.c** : stage2 compile ces mêmes sources et
   produit `stage3.c`.

Trois preuves sont vérifiées par le script (échec = sortie non
zéro) :

- **point fixe** : `stage2.c` et `stage3.c` sont identiques octet
  pour octet (SHA-256 affichés) — le compilateur, compilé par
  lui-même, régénère exactement le même code C ;
- **identité des sorties** : stage1 et stage2 produisent le même
  `stage2.c` à partir des sources de tomc-sh ;
- **corpus** : les 32 cas de `tests/selfhost/` sont compilés et
  exécutés par stage2, avec parité complète (stdout, stderr, code de
  sortie) face au bootstrap C.

Le périmètre du compilateur auto-hébergé est le sous-ensemble
**TOM-SH 1.0** (`spec/selfhost.md`, décision OD-080) : tout ce qui
est hors sous-ensemble (génériques utilisateur, traits, lambdas,
FFI, imports `std.*`…) est refusé par le diagnostic TOM-BUILD-005.

## Étape 3 — la suite complète

```sh
make test                 # suite complète, chaîne d'amorçage incluse
make CC=clang test        # même suite sous clang
make sanitize             # suite complète sous ASan/UBSan
make fuzz                 # fuzzing lexer, parser et différentiel
make pdf                  # régénère les 7 PDF de docs/pdf/
```

À la clôture 1.0 (2026-12-10) : **919 PASS, 0 FAIL** sous gcc et
sous clang (détail dans `docs/milestones/1.0.md`), sanitize vert,
fuzz vert (3 000 entrées lexer, 1 500 + 300 parser, 500 programmes
en différentiel, graine 20261209, 0 échec).

## En cas d'échec de la chaîne

- `build/selfhost/stage1.log`, `stage2.log`, `stage3.log` gardent la
  sortie de chaque étape.
- Une divergence stage2.c/stage3.c est un **défaut bloquant** : elle
  signifie que le compilateur ne se compile pas lui-même à
  l'identique. La corriger à la racine (dans `selfhost/` ou dans le
  bootstrap C), jamais la masquer.
- Attention aux chemins : le C généré embarque le chemin de la source
  racine tel qu'il est passé en argument (`tom_rt_init`). Le script
  invoque toutes les étapes avec le même chemin relatif
  (`selfhost/main.tom`) ; comparer deux C produits avec des formes
  de chemin différentes donne une fausse divergence sur cette seule
  ligne.
