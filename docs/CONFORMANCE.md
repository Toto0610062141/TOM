# Corpus initial de conformité

Révision 2026-12-09. Toutes les phases sont **exécutées** par `make test` (253 tests (lexer 47, parser 55, compilateur 59, lint 10, outillage 82)).

| ID | Mode | Objet | Attendu | Origine | Statut |
|---|---|---|---|---|---|
| A001 | ACCEPT | Programme minimal | Compilation réussie | kit | **PASS** |
| A002 | RUN | Fonction et arithmétique | Code de sortie 0 | kit, TOM_05 T001 | **PASS** |
| A003 | RUN | Branche Bool | Code de sortie 0 | TOM_05 T003 | **PASS** |
| R001 | REJECT | Réaffectation immuable | TOM-MUT-001 | kit | **PASS** |
| R002 | REJECT | Condition non Bool | TOM-TYPE-002 (alias TOM-TYPE-BOOL) | kit | **PASS** |
| B001 | RUN | Boucle sur liste | Code de sortie 0 | TOM_05 T002 | SUPPRIMÉ en 0.4 (double emploi avec X058 ; littéral de tableau et `for` sur `Array` acceptés depuis la 0.3) |
| allumettes | RUN | Exemple interactif (arguments, entrée scriptée, TOM_SEED) | Code de sortie 0 | exercice | **PASS** |

Règles : un test positif et un test négatif par règle ratifiée ; un test de non-régression par bug ; chaque `.expected.toml` indique la règle source ; un cas bloqué reste BLOCKED, jamais PASS. 
## Corpus lexer (exécuté)

`tests/lexer/` : 35 cas (L001–L023 ACCEPT, L101–L112 REJECT), règle source dans `manifest.toml`. Chaque cas compare la sortie `tomlex --format test` à `.expected` et vérifie le code de sortie. Les programmes du kit (A001–A003, R001–R002, exemples) doivent être lexicalement valides.

Dernier résultat : 43 PASS, 0 FAIL (gcc et build ASan/UBSan). Fuzzing : 23 000 entrées, 0 échec.

## Corpus parser (exécuté)

`tests/parser/` : 64 cas (P001–P022 ACCEPT avec AST attendu, P101–P125 et P126–P142 REJECT/ACCEPT 0.3), règle source dans `manifest.toml`. Le corpus du kit doit être analysable ; B001 (boucle `for` sur un littéral de tableau) était analysable depuis la 0.3 et a été supprimé en 0.4 (double emploi avec X058).

Dernier résultat : 76 PASS, 0 FAIL (gcc, clang et build ASan/UBSan). Fuzzing : 5 000 entrées et 1 000 paires de programmes générés, 0 échec.

## Corpus du compilateur complet (exécuté)

`tests/compiler/` : 49 cas (X001–X026 RUN : sortie standard, sortie d'erreur et code de sortie comparés ; K001–K023 REJECT : diagnostics de `tomc check`), règle source dans `manifest.toml`. S'y ajoutent les tests du kit et les exemples. Un cas RUN peut fournir son entrée standard (`.stdin`) et ses arguments (`.args`) ; il est exécuté avec `TOM_SEED=1`. Dernier résultat : 57 PASS, 0 FAIL.

## Test différentiel

`scripts/fuzz_compiler.py` génère des programmes bien typés, les exécute avec un interpréteur Python écrit indépendamment à partir des règles ratifiées, et compare avec l'exécutable produit par `tomc`. Dernier résultat : 2 360 programmes, 0 écart ; contrôle par injection de deux bugs : détectés.
