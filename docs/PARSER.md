# Parser TOM 0.1 — implémentation C11

Jalon T2b. Référence : `spec/grammar.ebnf` (section Syntaxe), `spec/operators.toml` (OD-003, ratifié), `spec/diagnostics.toml`.

## Construire et tester

```
make test                                   # lexer + parser + corpus du kit
make sanitize                               # mêmes tests sous ASan/UBSan
make fuzz                                   # fuzzing lexer et parser sous sanitizers
build/tomparse --format human|json|test fichier.tom
```

`tomparse` est un outil de développement (lexer puis parser, affichage de l'AST) ; ce n'est pas une commande de `tomc` (OD-014).

## Conception

- **Descente récursive** : une fonction par production de `grammar.ebnf` et par niveau de `operators.toml` (`or` < `and` < comparaisons < `+ -` < `* / %` < unaires < suffixes).
- **AST** (`compiler/parser/parser.h`) : 23 types de nœuds. Chaque nœud porte un identifiant unique et la position de son premier à son dernier token. Les parenthèses sont conservées dans un compteur `parens`, ce qui distingue `(x)` de `x` (D04 §3 : syntaxe utilisateur conservée).
- **Affichage** : S-expression stable, utilisée par les tests de non-régression (snapshots).
- **Reprise après erreur** : au plus une erreur par instruction ; l'analyse reprend à la ligne suivante, en sautant le bloc ouvert par la ligne fautive. Les fonctions valides qui suivent sont conservées dans l'AST.
- Les tokens `ERROR` du lexer ne produisent aucun diagnostic supplémentaire.

## Diagnostics émis

| Code | Cas |
|---|---|
| TOM-PARSE-001 | Syntaxe inattendue : token attendu, instruction au niveau fichier, indentation inattendue, `elif`/`else` orphelin, `mut` sans `let`, `%=` |
| TOM-PARSE-002 | Cible d'affectation autre qu'un identifiant (`a.b`, `f()`, `a[i]`, `(x)`, `x == 1`) |
| TOM-PARSE-003 | Comparaison chaînée |
| TOM-PARSE-004 | Mot réservé, fonction imbriquée, littéral de liste |
| TOM-PARSE-005 | Bloc indenté absent après `:` (bloc sur la même ligne ou bloc vide) |
| TOM-PARSE-006 | Imbrication au-delà de 1 000 niveaux (limite d'implémentation, nouveau code proposé) |

## Vérifications effectuées

| Vérification | Résultat |
|---|---|
| gcc 13 et clang 18, `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror` | aucun avertissement |
| Corpus parser : 43 cas (20 ACCEPT avec AST relu, 23 REJECT, dont `match`) + corpus du kit | 55 PASS, 0 FAIL |
| Même corpus sous ASan/UBSan (gcc) | 49 PASS |
| Fuzzing, volet A (robustesse, propriétés A1–A6) | graines 20261209 (3 000 entrées) et 42 (1 000 entrées) : 0 échec |
| Fuzzing, volet B (800 paires de programmes valides générés depuis la grammaire) | tous acceptés ; même AST avec parenthèses complètes et minimales |
| Contrôle de l'oracle : deux bugs de priorité injectés dans une copie du parser (`+` associatif à droite ; `not` moins prioritaire que `==`) | les deux détectés |
| Fichier de 9,7 Mo | 1,9 million de nœuds en 0,77 s |
| 1 500 blocs imbriqués, 5 000 `-` unaires | TOM-PARSE-006, sans dépassement de pile |

L'oracle de priorité (`scripts/fuzz_parser.py`) recalcule les parenthèses nécessaires directement depuis `spec/operators.toml`, indépendamment du code C.

## Conséquences et choix à confirmer (OD-063)

1. **Politique de chaîne** : le parser n'est lancé que si le lexer n'a émis aucune erreur, pour éviter les erreurs en cascade.
2. **Limite d'imbrication** de 1 000 niveaux (TOM-PARSE-006, nouveau code au statut `proposed`).
3. **Parenthèse non fermée** : toute la suite du fichier devient une seule ligne logique (règle OD-023), d'où une seule erreur. C'est le comportement de Python ; une aide plus précise (« parenthèse ouverte ligne N ») pourra être ajoutée.
4. **`f[T](x)`** est analysé comme un index suivi d'un appel, conformément à la grammaire ; le rejet relèvera du typage (OD-033).
5. **`(x) = 1`** est refusé : une cible parenthésée n'est pas un « identifiant » au sens de la grammaire.
6. **Fonctions imbriquées** rejetées par le parser (TOM-PARSE-004) : cela tranche le sous-point resté ouvert d'OD-027.
7. **`elif`/`else` orphelins** : TOM-PARSE-001 et non TOM-PARSE-004 (ce n'est pas une construction future).
8. **Mot réservé comme nom de membre** (`x.self`) : TOM-PARSE-004.
9. **`1.abs()`** est accepté par le parser (membre sur un littéral entier, conforme à la grammaire).
10. **AST partiel** : `tomparse` l'affiche même en cas d'erreur, pour vérifier la reprise.
