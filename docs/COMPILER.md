# tomc 0.2 — compilateur TOM complet (sous-ensemble 0.2)

Jalons T3 à T6, puis 0.2 (DR-12, DR-04, DR-03, DR-01, DR-05, DR-10). `tomc` compile un fichier `.tom` en exécutable natif via C11.

## Utilisation

```
make                                   # construit build/tomc (et tomlex, tomparse)
build/tomc run examples/fizzbuzz/main.tom
build/tomc build programme.tom -o programme [--emit-c programme.c]
build/tomc check programme.tom [--format json]
build/tomc explain TOM-RUN-001
build/tomc run examples/allumettes/main.tom -- 30 humain   # arguments du programme après --
build/tomc fmt [--check] programme.tom                      # formatage canonique sur place
build/tomc build programme.tom --manifest build.json        # manifeste de build (SHA-256)
TOM_SEED=42 build/tomc run …                             # hasard reproductible (OD-067)
```

| Code de sortie de tomc (OD-014) | Sens |
|---|---|
| 0 | succès (les avertissements n'empêchent pas la compilation) |
| 1 | erreurs de compilation |
| 2 | usage incorrect ou fichier illisible |
| 3 | échec du compilateur C (`TOM-BUILD-001`) |
| autre | `tomc run` rend le code du programme ; 101 = erreur d'exécution ; 128+N = programme tué par le signal N |

Compilateur C : variable `TOM_CC` (par défaut `cc`), appelé avec `-std=c11 -O2 -lm`. Plateforme 0.2 : POSIX (Linux, macOS).

## Les six passes

| Passe | Fichier | Rôle |
|---|---|---|
| 1 Lexer | `compiler/lexer/` | UTF-8, indentation, tokens (`docs/LEXER.md`) |
| 2 Parser | `compiler/parser/` | AST avec positions (`docs/PARSER.md`) |
| 3 Resolver | `compiler/resolver/` | portées, masquage, références anticipées (OD-044, OD-045), prélude (OD-058), `main` |
| 4 Type checker | `compiler/typecheck/` | types, littéraux, mutabilité, chemins de retour, constructions refusées en 0.1 |
| 5 Contract verifier | `compiler/verifier/` | passe identité en 0.1 : aucune syntaxe de contrat ratifiée, aucune preuve revendiquée |
| 6 Backend C11 | `compiler/backend_c11/` + `runtime/tom_runtime.h` | lowering en temporaires (ordre gauche-droite garanti), arithmétique vérifiée |

Chaque passe ne s'exécute que si les précédentes n'ont produit aucune erreur. Les passes 3 et 4 produisent des tables indexées par identifiant de nœud ; l'AST n'est jamais modifié (D04 §2).

## Le langage compilé (0.2)

```
# Commentaire
def carre(x: Int) -> Int:
    return x * x

def main() -> Int:
    let mut total = 0
    let mut i = 1
    while i <= 10:
        total += carre(i)
        i += 1
    if total == 385:
        stdout_write("ok\n")
    return 0
```

- **Types** : `Int` (i64), `UInt` (u64), `Float` (binary64), `Bool`, `String` (UTF-8), `Unit`.
- **Instructions** : `let`, `let mut`, `=` `+=` `-=` `*=` `/=`, `if/elif/else`, `while`, `break`, `continue`, `match`, `return`, appel.
- **Pureté (DR-01, 0.2)** : `pure def` ; une fonction pure ne peut appeler qu'une fonction pure (TOM-TYPE-013, vérification nominale transitive par site d'appel). Impurs dans le prélude : `stdout_write`, `stdin_read_line`, `random_int` ; tous les autres sont purs, y compris `arg`, `arg_count` et `assert`.
- **Opérateurs** : voir `spec/operators.toml` et `spec/types.toml` [operators_0_1].
- **Option et Result** (OD-065) : `Option[T]`, `Result[T, E]`, constructeurs `Some`, `None`, `Ok`, `Err`, instruction `match` exhaustive (OD-064), opérateur `?`.
- **Bibliothèque, sans import** : `to_string`, `assert`, `stdout_write`, `abs`, `sqrt`, `sin`, `cos`, `log`, `pow`, `stdin_read_line`, `parse_int`, `arg_count`, `arg`, `random_int`, `min`, `max`, `int_to_float`, `float_to_int`, `int_to_uint`, `uint_to_int`, `float_to_string`, `uint_to_string`, `bool_to_string`, `concat`, `byte_len`, `parse_float` (DR-03), `bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl`, `shr` (DR-05).
- **Littéraux (DR-12, DR-05, 0.2)** : exposant flottant après partie fractionnaire (`1.0e-9`, `1e3` refusé) ; entiers `0x` et `0b` (`0o` refusé).
- **Refusés au typage en 0.2** (`TOM-TYPE-006`) : `for`, `.`, `[]`, types génériques autres qu'Option et Result, fonctions comme valeurs, `+` unaire, `-` sur UInt, `==` sur Option et Result.

## Erreurs d'exécution (code de sortie 101)

| Code | Cas |
|---|---|
| TOM-RUN-001 | dépassement Int ou UInt (y compris `INT_MIN / -1`, `-INT_MIN`, `abs(INT_MIN)`, `0 - 1` sur UInt) |
| TOM-RUN-002 | division ou reste entier par zéro |
| TOM-RUN-003 | `assert` faux |
| TOM-RUN-004 | `main` rend une valeur hors de 0..255 |
| TOM-RUN-005 | erreur interne (fin de fonction atteinte sans `return` ; accès mémoire invalide) |
| TOM-RUN-006 | `random_int(a, b)` avec a > b |
| TOM-RUN-007 | pile d'appels épuisée par une récursion trop profonde (POSIX) |
| TOM-RUN-009 | conversion hors plage ou non convertible (`float_to_int` sur NaN, infini ou hors Int ; `int_to_uint` négatif ; `uint_to_int` > INT64_MAX) |
| TOM-RUN-010 | décalage bit à bit supérieur ou égal à 64 (`shl`, `shr`) |

Format : `fichier.tom:ligne:colonne: erreur d'exécution[TOM-RUN-001]: …`, après vidage de la sortie standard.

TOM-RUN-007 est détecté par un gestionnaire de signal sur une pile alternative. Son message ne porte pas de position (`fichier.tom: erreur d'exécution[TOM-RUN-007]: …`). La sortie standard non encore vidée peut être perdue.

## Lint (`tomc lint`)

Avertissements consultatifs : ils n'influencent ni `check`, ni `build`, ni `run`. Code de sortie 0 avec ou sans avertissement, 1 si le programme ne compile pas.

| Code | Règle |
|---|---|
| TOM-LINT-001 | variable locale ou nom lié par un motif jamais lu (les noms commençant par `_` sont exemptés) |
| TOM-LINT-002 | `let mut` jamais réaffectée |
| TOM-LINT-003 | instruction inaccessible (après `return`, après un `if/else` ou un `match` qui rendent sur toutes les branches, après `while true` sans `break` qui la vise) |
| TOM-LINT-004 | `not a == b`, qui se lit `(not a) == b` (OD-032) |

Un diagnostic peut porter un label secondaire : ligne `note :` en sortie humaine, champ `labels` en JSON. C'est le cas pour la redéclaration, le masquage et le code inaccessible.

## Appel du compilateur C

`tomc build` et `tomc run` lancent les processus sans shell (`fork` et `execvp`).

- `TOM_CC` est découpé sur les blancs, ce qui permet `TOM_CC="gcc -O0"`.
- Le C est toujours compilé sous le nom fixe `programme.c`, dans un répertoire temporaire ; `--emit-c` en reçoit une copie.
- Résultat : un même source compilé avec le même compilateur C donne un binaire identique, ce que vérifie `scripts/check_tooling.sh`.

## Vérifications effectuées

| Vérification | Résultat |
|---|---|
| gcc 13 et clang 18, `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror`, de -O0 à -O3 | aucun avertissement |
| `make test` (gcc, clang, ASan/UBSan) | 334 PASS : lexer 49, parser 59, compilateur 77, lint 11, fmt 23, outillage 100, manifeste 15 |
| Tests du kit | A001, A002, A003 : exécutés, code 0 ; R001 : TOM-MUT-001 ; R002 : TOM-TYPE-002 |
| Test différentiel contre un interpréteur Python indépendant (`scripts/fuzz_compiler.py`) | 500 programmes générés sous ASan/UBSan : 0 écart (sorties, codes de sortie, codes d'erreur) ; 200 programmes, graine 20261209 : 0 écart |
| Même test, programmes produits compilés sous ASan/UBSan | 1 500 programmes : aucun comportement indéfini dans le C produit ni dans le runtime |
| Jeu des allumettes (`examples/allumettes`) joué par un joueur automatique qui dialogue avec le programme | 600 parties (dont 300 sous ASan/UBSan) : 0 échec |
| Contrôle du test différentiel : deux bugs injectés (reste arrondi vers le bas ; opérandes évalués de droite à gauche) | les deux détectés |
| C produit compilé en `-std=c11 -pedantic -Wall -Wextra -Werror` (gcc et clang) | sans erreur |

## Limites annoncées de la 0.2

- Pas de ramasse-miettes : la mémoire des chaînes produites par `to_string` est rendue à la fin du programme (OD-010). Un détecteur de fuites la signale ; c'est attendu.
- Chaque `stdout_write` dont le Result est ignoré produit l'avertissement `TOM-TYPE-007`, comme ratifié ; un `match` sur ce Result le fait disparaître.
- Une récursion trop profonde produit TOM-RUN-007 (code 101) sur les systèmes POSIX ; ailleurs, le comportement dépend de la plateforme.
- Un seul fichier source ; `pub` est accepté sans effet (pas de modules).
- Pas de backend LLVM (`TOM-BUILD-002`).
