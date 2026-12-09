title: TOM 0.1 — Suite de conformité
subtitle: Organisation du corpus, modes de test, résultats exécutés, fuzzing et test différentiel.
short: Suite de conformité
status: **Statut.** Tous les cas décrits ici existent sur disque et sont exécutés par make test. Dernier résultat, le 9 décembre 2026 : 253 PASS, 0 FAIL, avec gcc, avec clang et sous ASan/UBSan. Les nombres cités sont des mesures, pas des objectifs.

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
| BLOCKED | dépend d'une décision ouverte | `tests/blocked` |
| PROPERTY | propriété vérifiée sur des entrées générées, graine enregistrée | `scripts/fuzz_*.py` |
| DIFF | comparaison avec une implémentation de référence | `scripts/fuzz_compiler.py` |

# 3. Corpus

| Corpus | Contenu | Résultat |
|---|---|---|
| `tests/lexer` | 35 cas : indentation, fins de ligne, UTF-8, littéraux, mots-clés, erreurs TOM-LEX | 35 PASS |
| `tests/parser` | 43 cas : chaque production (dont `match`), priorités, reprise après erreur, erreurs TOM-PARSE | 43 PASS |
| `tests/compiler` | 49 cas : 26 RUN (arithmétique, ordre d'évaluation, erreurs d'exécution dont l'épuisement de pile, chaînes, flottants, Option/Result, `?`, lecture au clavier, arguments, hasard) et 23 REJECT (noms, types, mutabilité, `match`) | 49 PASS |
| `tests/lint` | 9 cas : chaque règle TOM-LINT en positif et en négatif, programme qui ne compile pas ; plus un contrôle des labels en JSON | 10 PASS |
| `scripts/check_tooling.sh` | C produit compilé en mode strict par gcc et clang ; binaires reproductibles ; exécution sans shell (chemins avec espace et apostrophe, `TOM_CC` avec options, arguments transmis tels quels) | 82 PASS |
| Kit | A001–A003 (RUN, code 0), R001 (TOM-MUT-001), R002 (TOM-TYPE-002) | 5 PASS |
| Exemples | hello, fizzbuzz, primes, collatz, allumettes (analysés et exécutés ; allumettes avec arguments et entrée scriptée) ; sybil-kernel (analysé seulement) | PASS |
| `tests/blocked` | B001 : boucle `for` sur une liste | BLOCKED (OD-034, OD-046) |

Les tests du kit et les exemples sont vérifiés par chacun des trois harnais (lexer, parser, compilateur). Total : lexer 47, parser 55, compilateur 59, lint 10, outillage 82, soit 253.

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
| `fuzz_lexer.py` | octets aléatoires et mutations ; 6 propriétés (EOF, équilibre INDENT/DEDENT, positions, cohérence du code de sortie…) | 27 000 entrées, 0 échec |
| `fuzz_parser.py` volet A | entrées aléatoires ; codes connus du registre, déterminisme, politique d'arrêt | 5 000 entrées, 0 échec |
| `fuzz_parser.py` volet B | programmes valides générés depuis la grammaire, écrits avec toutes les parenthèses puis avec le minimum calculé depuis `operators.toml` : même AST attendu | 1 000 paires, 0 échec |
| `fuzz_compiler.py` | programmes bien typés exécutés par tomc et par un interpréteur Python indépendant | 2 360 programmes, 0 écart |
| joueur automatique (jeu des allumettes) | dialogue avec le programme compilé : lit chaque question, répond (coups valides et invalides), vérifie le tas et le vainqueur | 600 parties (dont 300 sous ASan/UBSan), 0 échec |

L'efficacité de ces oracles a été contrôlée en injectant des bugs dans une copie du compilateur. `+` rendu associatif à droite, `not` rendu moins prioritaire que `==`, un reste arrondi vers le bas et des opérandes évalués de droite à gauche : les quatre ont été détectés.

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
