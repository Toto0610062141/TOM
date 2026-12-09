# Mission de l'agent — achever le langage TOM et son compilateur

Ce document est le point d'entrée de l'agent qui reprend le projet. Lis-le en entier avant de toucher au code, puis lis les fichiers cités en section 3.

## 0. Message à coller tel quel pour lancer l'agent

> Tu reprends le projet TOM : un langage de programmation et son compilateur tomc, écrit en C11. Le dépôt est fourni. Ta mission : mener TOM de la version 0.1 (actuelle) à la version 1.0, en suivant `AGENT_MISSION.md` à la lettre.
>
> Commence par :
> - lire `AGENT_MISSION.md`, `spec/STATUS.md`, `spec/OPEN_DECISIONS.md` et `docs/audit/AUDIT_SUMMARY.md` ;
> - construire le projet et lancer `make test`, qui doit afficher 253 PASS.
>
> Travaille ensuite jalon par jalon : spécification d'abord, puis tests, puis code, puis documentation. Le jalon suivant ne commence pas tant que la suite complète n'est pas verte sous gcc, clang et ASan/UBSan.
>
> Tu ne tranches jamais seul une décision de langage. Utilise celles déjà ratifiées en section 4 ; pour toute autre, présente deux ou trois options, avec ta recommandation, et attends ma réponse.
>
> Réponds en français.

## 1. Objectif final (définition de « terminé »)

TOM 1.0 est atteint quand toutes les conditions suivantes sont remplies :

1. Les jalons 0.2 à 0.6 de la section 5 sont livrés, chacun avec ses critères de sortie remplis.
2. Le compilateur est **auto-hébergé** :
   - tomc est réécrit en TOM ;
   - l'étape 0 (tomc C11) compile l'étape 1 (tomc en TOM) ;
   - l'étape 1 se compile elle-même et produit l'étape 2 ;
   - **les binaires de l'étape 1 et de l'étape 2 sont identiques octet pour octet**.
3. La bibliothèque standard est écrite en TOM, à l'exception d'une couche runtime minimale en C, documentée.
4. Deux backends existent : C11 (conservé) et LLVM. La suite de conformité passe avec les deux.
5. Les outils `tomc check`, `build`, `run`, `test`, `fmt`, `lint` et `explain` sont implémentés, documentés et testés.
6. La spécification de `spec/` est complète pour la 1.0 : aucune règle utilisée par le compilateur ne manque à la spécification.
7. Les 7 PDF de référence (`docs/pdf/`) sont régénérés et décrivent exactement le langage 1.0.

## 2. État de départ (9 décembre 2026)

- **Compilateur** : tomc 0.1.0, bootstrap en C11, environ 4 500 lignes. Il est organisé en six passes :
  1. lexer ;
  2. parser ;
  3. resolver ;
  4. type checker ;
  5. verifier (passe identité) ;
  6. backend C11, avec runtime embarqué.
- **Sous-ensemble 0.1** :
  - types `Int`, `UInt`, `Float`, `Bool`, `String`, `Unit`, `Option[T]`, `Result[T, E]` ;
  - déclarations `def`, `let` et `let mut` ;
  - instructions `if/elif/else`, `while`, `match` exhaustif, `?` ;
  - prélude de 16 fonctions.
- **Tests** : 253 au total, dont :
  - lexer 47, parser 55, compilateur 59, lint 10 ;
  - outillage 82, qui couvre le C produit en mode strict, la reproductibilité et l'exécution sans shell.
- **Fuzzing** :
  - lexer ;
  - parser, avec un oracle de précédence ;
  - différentiel du compilateur contre un interpréteur Python indépendant (`scripts/fuzz_compiler.py`).
- **Audit du 9 décembre 2026** : `docs/audit/`. Il contient 55 constats et 12 décisions proposées (DR-01 à DR-12), qui ne sont **pas ratifiées**, sauf mention contraire en section 4.

## 3. Fichiers à connaître

| Fichier | Rôle |
|---|---|
| `spec/grammar.ebnf`, `keywords.txt`, `operators.toml`, `types.toml`, `stdlib-api.toml`, `diagnostics.toml`, `cli.toml` | **Source de vérité.** Toute règle y figure avant d'exister dans le code. |
| `spec/OPEN_DECISIONS.md` | Registre des décisions OD-001 à OD-067 (ratifiées ou ouvertes). |
| `spec/STATUS.md` | Ce qui est ratifié, implémenté, ou reste à ratifier. |
| `docs/audit/DECISIONS_REQUIRED.md` | Les 12 décisions de la suite, avec options et recommandations. |
| `docs/audit/IMPLEMENTATION_ROADMAP.md`, `TEST_PLAN.md` | Ordre de travail et tests à écrire après chaque décision. |
| `docs/audit/reference/` | Référentiel Ruby/Haskell : une liste de cas à considérer, jamais un modèle à copier. |
| `docs/COMPILER.md`, `LEXER.md`, `PARSER.md`, `ARCHITECTURE.md` | Fonctionnement interne. |
| `docs/pdf_src/*.md` puis `make pdf` | Sources des 7 PDF. Les blocs ```tom sont compilés et vérifiés. |
| `compiler/*/` | Une passe par répertoire, plus `common/`, `diag/`, `lint/`, `driver/`. |
| `runtime/tom_runtime.h` | Runtime embarqué en tête de chaque programme produit. |
| `tests/*/manifest.toml` | Chaque cas indique la règle qu'il vérifie. |
| `scripts/` | Harnais de tests, fuzzers, test différentiel, génération des PDF. |

## 4. Gouvernance

Ces règles sont non négociables.

1. **Ne jamais inventer de syntaxe ni de sémantique.** Une décision qui change ce qu'un programme signifie ou ce qu'il est autorisé à écrire passe par l'humain. Pour chacune :
   - deux ou trois options, avec avantages, coût, conséquences, et une recommandation ;
   - enregistrement dans `spec/OPEN_DECISIONS.md` sous la forme `OD-0NN`, avec l'état « ratifié le … ».
2. **Une décision non ratifiée = aucun code.** Le travail continue sur ce qui ne dépend pas d'elle.
3. **La spécification d'abord.** L'ordre est le suivant :
   1. modifier `spec/` ;
   2. écrire les tests de conformité qui en découlent ;
   3. écrire le code ;
   4. mettre à jour la documentation et les PDF ;
   5. mettre à jour `spec/STATUS.md`.
4. **Un test par règle**, positif et négatif quand c'est pertinent. Chaque bug corrigé ajoute un test de non-régression.
5. **Diagnostics stables** :
   - code `TOM-<PHASE>-<NNN>`, enregistré dans `spec/diagnostics.toml` ;
   - jamais de réutilisation d'un code existant ;
   - message en français ; sortie humaine et JSON produites à partir du même objet.
6. **Preuves.**
   - Le statut UNKNOWN n'est **jamais** présenté comme PROVED.
   - Qu'un programme compile ne veut pas dire qu'il est sans bug.
   - Aucune annonce de performance sans mesure reproductible.
7. **Six passes.** Pas de septième passe : une nouvelle responsabilité est rattachée à une passe existante, et la table de correspondance de `docs/audit/COMPILER_PIPELINE.md` est mise à jour.
8. **Honnêteté du statut.** Une fonctionnalité n'est « implémentée » que si elle est **spécifiée, implémentée, testée et documentée**. Une mention dans un document ne suffit pas.
9. **Si le dépôt diverge d'un document**, ne rien corriger automatiquement : signaler la divergence et demander.

### Décisions ratifiées pour la suite

L'humain coche ou complète ce bloc avant de lancer l'agent. Une case non cochée signifie « à demander ».

- [ ] DR-01 — option A : `pure def`, pureté sur option, vérifiée.
- [ ] DR-02 — option A : `enum` et `struct` en 0.3 ; traits en 0.5.
- [ ] DR-03 — option A : conversions et fonctions de chaînes explicites, vérifiées.
- [ ] DR-04 — option A : `break` et `continue`.
- [ ] DR-05 — option B : fonctions bit à bit sur UInt ; littéraux `0x` et `0b`.
- [ ] DR-06 — option A : `Array[T]` par valeur ; bornes vérifiées (TOM-RUN-008) ; comptage de références.
- [ ] DR-07 — option A : un fichier = un module ; `import` ; `pub`.
- [ ] DR-08 — option A : `requires` et `ensures`, vérifiés à l'exécution d'abord ; quatre statuts ; Unsafe après la FFI.
- [ ] DR-09 — option B : IR produite en fin de passe 5.
- [ ] DR-10 — option A : tomfmt sans configuration ; `--manifest`.
- [ ] DR-11 — option A : `Result` et erreurs fatales ; pas d'exceptions.
- [ ] DR-12 — les quatre petites décisions, telles que proposées.

Raccourci : si l'humain écrit « **toutes les recommandations de DECISIONS_REQUIRED.md sont ratifiées** », l'agent les enregistre toutes dans `OPEN_DECISIONS.md` (date, mention « ratifié par l'humain ») avant de commencer. Même dans ce cas, les décisions **nouvelles** qui apparaîtront en route restent à demander.

## 5. Jalons

Chaque jalon se termine par les mêmes vérifications :

- `make test`, `make sanitize` et `make fuzz` sont verts ;
- `make test` est aussi vert avec `CC=clang` ;
- les PDF sont régénérés (`make pdf`) ;
- `spec/STATUS.md` et `docs/COMPILER.md` sont à jour ;
- un rapport de jalon est écrit dans `docs/milestones/0.X.md` : ce qui a été fait, les mesures, et les limites restantes.

### 0.2 — Langage utilisable

Ordre recommandé :

1. **DR-12.** Exposant des flottants dans le lexer ; colonne de statut dans `keywords.txt` ; identifiants de tests.
2. **DR-04.** `break` et `continue` :
   - parser ;
   - nouveau code TOM-PARSE-007 pour `break` hors boucle ;
   - `stmt_returns` (typecheck) et `stmt_exits` (lint) : un `while true` contenant un `break` n'est plus divergent ;
   - lowering C.
3. **DR-03.** Conversions et fonctions de chaînes :
   - prélude (`common/prelude.c`), runtime, `stdlib-api.toml` ;
   - affichage déterministe des Float : la plus courte représentation qui relit la même valeur.
4. **DR-01.** `pure def` : nouveau code TOM-TYPE-013 ; classification des builtins.
5. **DR-05.** Fonctions bit à bit, littéraux `0x` et `0b`, décalage supérieur ou égal à 64 → erreur d'exécution.
6. **DR-10.** Outillage :
   1. conserver les commentaires dans le lexer (liste séparée de spans, sans effet sur le flux de tokens) ;
   2. `tomc fmt` et `fmt --check` ;
   3. propriétés à tester : idempotence, AST identique avant et après formatage, commentaires conservés ;
   4. `--manifest`.

Pour **chaque** fonctionnalité qui touche l'exécution, mettre aussi à jour l'interpréteur Python de `scripts/fuzz_compiler.py` (classe `Interp`) et son générateur (`Gen`). Sinon, le test différentiel ne couvre plus le langage.

**Critère de sortie** : le jeu des allumettes (`examples/allumettes`) est réécrit pour utiliser `break` et les conversions, et il passe le joueur automatique.

### 0.3 — Données

- **DR-02, partie 1** :
  - déclarations `enum` et `struct` ;
  - constructeurs ;
  - `match` étendu : variants utilisateur, motifs imbriqués, littéraux ;
  - avertissement pour les bras redondants ;
  - layout C des types.
- **DR-06** :
  - `Array[T]` ; indexation `[]` ; `for x in tableau` ;
  - copie à l'affectation, avec comptage de références et copie à l'écriture ;
  - les chaînes passent aussi au comptage de références, ce qui ferme AUD-SEM-003.
- **Génériques utilisateur** (OD-007, partie fonctions et types) par monomorphisation. Il faut demander la syntaxe à l'humain.
- **DR-11** : formaliser le modèle d'erreur dans la spécification.
- **Critère de sortie** : un programme de démonstration non trivial (par exemple un petit interpréteur d'expressions, ou le noyau SYBIL de `examples/sybil-kernel`) compile et passe des tests RUN. Le différentiel couvre les tableaux et les types algébriques.

### 0.4 — Contrats

- **DR-08** :
  - `requires` et `ensures` (`result` est disponible dans `ensures`) ;
  - vérification à l'exécution, avec TOM-RUN-003 ou un code dédié ;
  - la passe 5 produit les obligations et un rapport `tomc check --contracts`, qui donne le statut de chaque obligation.
- **Preuves** :
  - ajouter ensuite un prouveur **sûr et limité**, par exemple :
    - évaluation constante ;
    - intervalles sur Int ;
    - conditions déjà établies par un `if` englobant ;
  - toute obligation non prouvée reste RUNTIME_CHECKED ou UNKNOWN ;
  - **chaque règle du prouveur est vérifiée par des tests de mutation**.
- **Critère de sortie** :
  - le rapport de contrats ne contient aucun faux PROVED sur un corpus de pièges ;
  - le corpus comprend des contrats faux que le prouveur ne doit pas valider.

### 0.5 — Modules, bibliothèque standard, traits

- **DR-07** :
  - modules et `import` ; visibilité `pub` ;
  - noms qualifiés ; détection des cycles ;
  - fichier projet (`tom.toml`, AUD-ID-001).
- **Bibliothèque standard en TOM** : chaînes, collections, entrées-sorties, temps (`Instant`, `Duration`).
- **`tomc test`** : identifiants des tests selon DR-12.
- **DR-02, partie 2** : traits.
  - Une seule implémentation par couple (trait, type) ; règle d'orphelin à demander.
  - Les traits apportent l'interpolation et l'affichage générique.
- **Critère de sortie** : un programme multi-modules qui utilise la bibliothèque standard ; `tomc test` exécute sa propre suite.

### 0.6 — IR, LLVM, plateformes

- **DR-09** :
  - IR à blocs de base produite en fin de passe 5 ;
  - le backend C11 consomme l'IR ;
  - le vérificateur raisonne sur l'IR.
- **ABI et layout** (OD-009, OD-011) ; FFI C ; blocs `unsafe:` dans des modules déclarés non sûrs (DR-08, partie B).
- **Backend LLVM** : `--backend llvm`. La suite complète doit passer avec les deux backends ; le test différentiel compare C11 et LLVM.
- **Windows** : isoler le système dans `driver/os_posix.c` et `driver/os_win32.c` (AUD-BACK-002), et prévoir une garde de pile Windows.
- **Critère de sortie** : CI sous Linux et Windows ; mêmes résultats avec les deux backends.

### 1.0 — Auto-hébergement

- Réécrire tomc en TOM, module par module : d'abord le lexer, testé contre le lexer C sur tout le corpus et sur les fuzzers, puis le parser, et ainsi de suite.
- Organiser l'amorçage en trois étapes (stage0 → stage1 → stage2) et comparer les binaires des étapes 1 et 2.
- Garder le tomc C11 comme compilateur d'amorçage, documenté.
- Figer la spécification de la 1.0 et l'enregistrer comme édition.
- **Critère de sortie** : la section 1 est entièrement satisfaite.

Hors périmètre de la 1.0, sauf décision contraire de l'humain : concurrence (OD-013), héritage (OD-008), exceptions.

## 6. Méthode de travail pour une fonctionnalité

1. **Décision.** Vérifier qu'elle est ratifiée. Sinon, la proposer et attendre.
2. **Spécification.** Mettre à jour `grammar.ebnf`, `types.toml`, `stdlib-api.toml`, `diagnostics.toml`, `OPEN_DECISIONS.md` (ratification datée) et `STATUS.md`.
3. **Tests, avant le code.**
   - Ajouter les cas dans `tests/lexer`, `tests/parser`, `tests/compiler` (RUN `X…`, REJECT `K…`) et `tests/lint`.
   - Couvrir les six cas de bord de la matrice de `TEST_PLAN.md` §3 : nominal, limite, invalide, imbriqué, commentaires et espaces, combinaison.
   - Renseigner `manifest.toml` pour chaque cas.
4. **Code.** Passe par passe. Les tables auxiliaires sont indexées par identifiant de nœud, et l'AST n'est jamais modifié après le parsing.
5. **Snapshots.** Générer avec `--update`, puis **relire chaque fichier `.expected` contre la spécification** avant de le figer.
6. **Différentiel.** Mettre à jour l'interpréteur Python et le générateur, puis contrôler l'oracle par mutation : injecter un bug dans une copie du compilateur et vérifier qu'il est détecté.
7. **Documentation.** `docs/COMPILER.md`, les sources des PDF, puis `make pdf`. Les exemples ```tom des PDF sont compilés : ils doivent être valides.
8. **Vérification complète.** gcc, clang, sanitizers, fuzzing.

## 7. Commandes

```text
make CC=gcc               # build/tomc, tomlex, tomparse
make CC=gcc test          # 253 tests (lexer, parser, compilateur, lint, outillage)
make CC=clang test
make sanitize             # tout sous ASan/UBSan (ASAN_OPTIONS=detect_leaks=0, voir 8)
make fuzz                 # lexer, parser, différentiel
make pdf                  # régénère docs/pdf/ (reportlab, polices DejaVu)
sh scripts/run_compiler_tests.sh build/tomc --update   # régénérer les snapshots, puis RELIRE
build/tomc run f.tom -- arg1 arg2
build/tomc check f.tom --format json
build/tomc lint f.tom
build/tomc explain TOM-RUN-007
```

Le compilateur lui-même doit compiler sans avertissement avec `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror`, de -O0 à -O3, avec gcc et avec clang.

## 8. Pièges connus

- **ASan et fuites.** Il n'y a pas de GC avant la 0.3 : le détecteur de fuites change le code de sortie. Lancer avec `ASAN_OPTIONS=detect_leaks=0`. À la 0.3, réactiver la détection et faire en sorte qu'elle passe.
- **Indices dans le resolver.** La pile de portées stocke des **indices** de symboles, pas des pointeurs : les tables sont réallouées. Même règle pour toute nouvelle table.
- **`arg(i)` part de 0**, et 0 désigne le premier argument du programme. `arg_count()` compte les arguments placés après `--`.
- **Code de sortie 101** pour toute erreur d'exécution ; le code 3 signale un échec du compilateur C. Ne pas en introduire d'autres sans décision.
- **TOM-RUN-007.**
  - Il est produit dans un gestionnaire de signal : seules `write` et `_exit` y sont permises.
  - La base de la pile est `argv`, pas une variable locale, qui ne convient pas sous ASan.
  - Un futur LLVM ou une version Windows aura besoin de son propre mécanisme.
- **Codes réservés.** TOM-RUN-006 est déjà pris par `random_int`. L'accès hors bornes prévu pour les tableaux sera TOM-RUN-008.
- **PDF.**
  - Une ligne de code de plus de 90 caractères fait échouer la génération.
  - Les gros blocs sont coupés automatiquement.
  - Un bloc ```tom-rejet CODE doit effectivement être refusé avec CODE.
- **Messages.** Ils sont en français, avec l'accord grammatical correct et le format `attendu : X, trouvé : Y`. Tous les snapshots en dépendent.
- **Plusieurs erreurs.** Une passe ne s'exécute que si les précédentes n'ont produit aucune erreur. Les tests REJECT doivent donc isoler l'erreur visée : déclarer les noms avant de tester un type, par exemple.
- **Contenu du runtime.** `runtime/tom_runtime.h` est embarqué au build par `tools/embed.c`. Le modifier impose de recompiler tomc.
- **Avertissement attendu.** `stdout_write` renvoie un `Result`. L'ignorer produit TOM-TYPE-007 : c'est voulu, ce n'est pas un bug.

## 9. Rapports attendus de l'agent

- **À chaque décision demandée** : contexte, options (deux ou trois), recommandation, conséquences, tests prévus.
- **À chaque jalon** : `docs/milestones/0.X.md` avec ce qui a été fait (spécifié, implémenté, testé, documenté), les mesures (tests, fuzzing, temps de compilation, taille des binaires) et les limites restantes.
- **Ne jamais annoncer** « terminé », « prouvé » ou « plus rapide » sans le test ou la mesure qui le montre.
