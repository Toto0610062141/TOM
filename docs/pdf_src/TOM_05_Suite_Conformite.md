title: TOM 0.6 — Suite de conformité
subtitle: Organisation du corpus, modes de test, résultats exécutés, fuzzing et test différentiel.
short: Suite de conformité
status: **Statut.** Tous les cas décrits ici existent sur disque et sont exécutés par make test. Dernier résultat, le 9 décembre 2026 : 765 PASS, 0 FAIL, avec gcc, avec clang et sous ASan/UBSan. Les nombres cités sont des mesures, pas des objectifs.

# 1. Principes

- Chaque règle ratifiée a au moins un test positif et, si c'est pertinent, un test négatif.
- Chaque bug corrigé ajoute un test de non-régression.
- Un cas qui dépend d'une décision ouverte reste BLOCKED, jamais PASS.
- Le nombre de tests n'est pas un indicateur suffisant : on vise la couverture des règles et des frontières.
- Chaque cas indique sa règle source dans un `manifest.toml`.

# 2. Modes

| Mode | Attendu | Où |
|---|---|---|
| ACCEPT | analyse sans erreur ; sortie (tokens ou AST) identique au fichier attendu | `tests/lexer`, `tests/parser`, `tests/accept` |
| REJECT | diagnostic attendu, code de sortie 1, sans plantage | tous les corpus |
| RUN | sortie standard, sortie d'erreur et code de sortie identiques à l'attendu ; entrée (`.stdin`) et arguments (`.args`) facultatifs, `TOM_SEED=1` | `tests/compiler` (X…), `tests/accept` |
| BLOCKED | dépend d'une décision ouverte | — (plus aucun cas : `tests/blocked/` supprimé en 0.4 avec B001) |
| PROPERTY | propriété vérifiée sur des entrées générées, graine enregistrée | `scripts/fuzz_*.py` |
| DIFF | comparaison avec une implémentation de référence | `scripts/fuzz_compiler.py` |

# 3. Corpus

| Corpus | Contenu | Résultat |
|---|---|---|
| `tests/lexer` | 51 cas : indentation, fins de ligne, UTF-8, littéraux, mots-clés (dont `enum`, `struct`, `for` actifs depuis 0.3), erreurs TOM-LEX | 51 PASS |
| `tests/parser` | 87 cas : chaque production (dont `match` étendu, `enum`/`struct`, littéral de tableau, appel générique, clauses de contrats), priorités, reprise après erreur, erreurs TOM-PARSE | 87 PASS |
| `tests/compiler` | 207 cas : RUN (arithmétique, ordre d'évaluation, erreurs d'exécution dont l'épuisement de pile, chaînes, flottants, Option/Result, `?`, lecture au clavier, arguments, hasard, tableaux, `for`, enum/struct, génériques, interpréteur d'expressions, contrats et TOM-RUN-011) et REJECT (noms, types, mutabilité, `match`, clauses de contrats) | 207 PASS |
| `tests/contracts` | 33 cas : rapport `tomc check --contracts` (JSON et, pour 2 cas, sortie humaine), statuts PROVED / RUNTIME_CHECKED / FAILED, corpus de pièges du prouveur (19 pièges, aucun faux PROVED) | 35 PASS |
| `tests/lint` | 13 cas : chaque règle TOM-LINT (dont le bras de `match` redondant, TOM-LINT-005) en positif et en négatif, programme qui ne compile pas ; plus un contrôle des labels en JSON | 13 PASS |
| `tests/fmt` | 43 cas : idempotence, AST identique avant/après, commentaires conservés, clauses de contrats non réordonnées | 43 PASS |
| `scripts/check_tooling.sh` | C produit compilé en mode strict par gcc et clang ; binaires reproductibles ; exécution sans shell (chemins avec espace et apostrophe, `TOM_CC` avec options, arguments transmis tels quels) | 240 PASS |
| `scripts/check_manifest.sh` | manifestes de build déterministes (SHA-256) | 15 PASS |
| Kit | A001–A003 (RUN, code 0), R001 (TOM-MUT-001), R002 (TOM-TYPE-002) | 5 PASS |
| Exemples | hello, fizzbuzz, primes, collatz, allumettes (analysés et exécutés ; allumettes avec arguments et entrée scriptée) ; interpreteur (petit interpréteur d'expressions, 0.3) ; sybil-kernel (analysé seulement) | PASS |
| `tests/blocked` | B001 (boucle `for` sur un littéral de tableau) : BLOCKED en 0.2, ACCEPTÉ en 0.3 (littéral de tableau et `for` sur `Array` ratifiés) — vérifié par `run_parser_tests.sh`, et exécuté avec le code 0 ; SUPPRIMÉ en 0.4 (double emploi avec X058), `tests/blocked/` n'existe plus | — |

Les tests du kit et les exemples sont vérifiés par chacun des trois harnais (lexer, parser, compilateur). Total : lexer 51, parser 87, compilateur 207, contrats 35, lint 13, fmt 43, outillage 240, manifeste 15, soit 691.

## 3.1 Format d'un cas

Un cas associe un source à un fichier attendu. Pour le compilateur, par exemple `X007_div_zero.expected` (division entière par zéro) :

```text
--- stdout
--- stderr
X007_div_zero.tom:2:12: erreur d'exécution[TOM-RUN-002]: division entière par zéro
--- exit 101
```

Les fichiers attendus ont été produits par l'outil puis relus un à un contre la spécification avant d'être figés. Les harnais ont eux-mêmes été vérifiés par mutation : une sortie altérée et un code de sortie altéré sont bien détectés.

# 4. Fuzzing et test différentiel

| Outil | Méthode | Dernier résultat |
|---|---|---|
| `fuzz_lexer.py` | octets aléatoires et mutations ; 6 propriétés (EOF, équilibre INDENT/DEDENT, positions, cohérence du code de sortie…) | 3 000 entrées, 0 échec (graine 20261209) |
| `fuzz_parser.py` volet A | entrées aléatoires ; codes connus du registre, déterminisme, politique d'arrêt | 1 500 entrées, 0 échec |
| `fuzz_parser.py` volet B | programmes valides générés depuis la grammaire, écrits avec toutes les parenthèses puis avec le minimum calculé depuis `operators.toml` : même AST attendu | 300 paires, 0 échec |
| `fuzz_compiler.py` | programmes bien typés exécutés par tomc et par un interpréteur Python indépendant (couvre tableaux, `for`, enum/struct et `match` étendu, génériques depuis 0.3) | 500 programmes, 0 écart |
| joueur automatique (jeu des allumettes) | dialogue avec le programme compilé : lit chaque question, répond (coups valides et invalides), vérifie le tas et le vainqueur | 600 parties (dont 300 sous ASan/UBSan), 0 échec |

L'efficacité de ces oracles a été contrôlée en injectant des bugs dans une copie du compilateur. `+` rendu associatif à droite, `not` rendu moins prioritaire que `==`, un reste arrondi vers le bas et des opérandes évalués de droite à gauche : les quatre ont été détectés (contrôle validé en 0.2 ; non rejoué pour les nouvelles constructions 0.3 — à refaire au jalon 0.4, voir `docs/milestones/0.4-plan-tests.md` §8).

Tous les tirages utilisent une graine enregistrée ; un contre-exemple est écrit sur disque pour être rejoué.

Après l'audit du 9 décembre 2026, les campagnes ont été relancées sous ASan/UBSan : 3 000 entrées pour le lexer, 1 800 pour le parser, 500 programmes en différentiel, sans échec. `tomc lint` a été passé sur les 148 sources du dépôt et sur 400 programmes générés, sans erreur de sanitizer et avec un JSON toujours valide.

# 5. Ajouter un test

1. Choisir le corpus : `tests/lexer`, `tests/parser` ou `tests/compiler`.
2. Écrire le source et l'ajouter au `manifest.toml` avec son mode et sa règle source.
3. Produire la sortie avec l'outil (`scripts/run_compiler_tests.sh build/tomc --update` pour le compilateur), puis **la relire** avant de la figer.
4. Lancer `make test`.

# 6. Intégration continue (recommandée)

- `make test` avec gcc et clang à chaque modification.
- `make sanitize` et `make fuzz` au moins chaque jour, avec rotation des graines.
- Tout échec de fuzzing devient un cas permanent du corpus.
- Les mesures de performance seront suivies séparément, sur plusieurs exécutions, sans seuil universel.

# 7. Révision 1.5 — TOM Conformance (2026-12-12, OD-099, OD-100)

Ce document décrit l'état historique de la suite (0.4) ; l'état
courant de la conformité est tenu par `make conformance`
(`scripts/run_conformance.sh`, 10 sections : graphe zêta, ASan
LLVM, canari `array_push`, exemples du livre, PGO, FFI, stdlib 1.4,
Optimizer, stdlib 1.5, contrats et zêta) — **13 PASS, 0 FAIL** à la
livraison de la 1.5, et par la suite complète `make test`
(**1 308 contrôles, 0 FAIL** sous gcc ; voir
`docs/milestones/1.5.md`).

Nouveauté de méthode en 1.5 : la couverture des deux piliers du
langage est mesurée règle par règle. La matrice
`docs/conformance/matrice-contrats-zeta.md` inventorie **174
règles** normatives (92 de `spec/contracts.toml`, 82 de
`spec/zeta.md` et des décisions D-01 à D-12) et donne pour chacune
son statut — à la livraison : 145 COUVERT, 22 PARTIEL, 7 TROU, les
trous nommés avec leur raison — et les cas qui la couvrent. Un
contrôle mécanique (`scripts/check_matrice_conformance.py`,
section 10 de la conformité) échoue si un cas référencé disparaît
ou si une règle perd sa couverture déclarée. Le corpus différentiel
de l'Optimizer (`tests/optimizer/`) et le corpus stdlib étendu
(74 PASS sur les deux backends, modules 0.5, 1.4 et 1.5) complètent
le dispositif ; `std.text` et `std.io` restent sans corpus dédié,
nommés comme tels dans l'en-tête du script de conformité.
