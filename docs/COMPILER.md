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
- **Refusés au typage en 0.2** (`TOM-TYPE-006`) : `for`, `.`, `[]`, types génériques autres qu'Option et Result, fonctions comme valeurs, `+` unaire, `-` sur UInt, `==` sur Option et Result. En 0.3, `for` (sur `Array`), `.`, `[]`, les types génériques utilisateur et `Array[T]` sont acceptés (voir la section « Conception 0.3 » ci-dessus) ; restent refusés : fonctions comme valeurs, `+` unaire, `-` sur UInt, `==` sur Option, Result, enum, struct et `Array`.

## Conception 0.3 — données (spécification, implémentation à venir)

Spécification : `spec/grammar.ebnf` (révision 0.3), `spec/types.toml`
(version 0.3.0), `spec/stdlib-api.toml` (prélude 0.3),
`spec/diagnostics.toml`, `spec/error-model.md`. Plan de tests :
`docs/milestones/0.3-plan-tests.md`.

Les exemples ci-dessous sont des exemples **0.3** : ils ne compilent
pas sous tomc 0.2 (mots-clés `enum` / `struct` réservés en 0.2,
`Array` refusé, appel générique non analysable).

```
enum Coup:
    Prendre(Int)
    Abandonner

struct Point:
    x: Int
    y: Int

def identite[T](x: T) -> T:
    return x

def main() -> Int:
    let a = [1, 2, 3]
    let mut b = a
    b[0] = 9
    return a[0]
```

### Représentation des types — extension de la table internée

`compiler/common/prelude.h` / `prelude.c` ne connaît aujourd'hui que
`Option` et `Result` (`TOM_TYK_OPTION`, `TOM_TYK_RESULT`, internés dans
une table unique, égalité par `==` sur l'identifiant). La 0.3 ajoute
trois kinds, sans changer le principe d'internement :

| Kind | Contenu | Exemple de nom / mangle |
|---|---|---|
| `TOM_TYK_ARRAY` | un argument : le type élément | `Array[Int]` / `arr__int` |
| `TOM_TYK_USER` | identifiant de la déclaration de type utilisateur + arguments de type (0..n, après substitution) | `Pile[Int]` / `user__pile__int` ; `Point` / `user__point` |
| `TOM_TYK_TYPE_PARAM` | identifiant du paramètre de type (portée de la déclaration générique) | `T` / `tp__T` |

Règles d'implémentation :

- Un type utilisateur est résolu par le resolver vers sa déclaration
  (visible dans tout le fichier, comme les fonctions, OD-045) ; un nom
  inconnu est TOM-NAME-001 ; un nom redéfini est TOM-NAME-005.
- Pendant la vérification du corps d'une fonction générique, le
  paramètre de type est un type abstrait (`TOM_TYK_TYPE_PARAM`) : aucune
  opération n'est admise sur une valeur de type `T`, hors affectation,
  passage en argument et retour. Toute autre opération est TOM-TYPE-001.
- `tom_type_arg(t, i)` s'étend : `Array` : 0 ; `USER` : i-ième argument
  de type ; `TYPE_PARAM` : sans argument.
- `tom_type_lookup` : `Array` passe de « déclaré mais refusé » (code 2)
  à constructeur de type d'arité 1 (code 3, comme `Option`) ; les noms
  de types utilisateur déclarés dans le fichier s'y ajoutent
  dynamiquement (la table des types du fichier, indexée par
  identifiant de nœud, comme les autres tables des passes 3 et 4).
- Les noms de variants sont uniques dans tout le fichier (TOM-NAME-005
  sinon) : le resolver associe chaque nom de variant à son enum et à
  son indice, et chaque nom de struct à sa déclaration et à ses champs.

### Layout C

| Type TOM | Représentation C |
|---|---|
| `Int` / `UInt` / `Float` / `Bool` / `Unit` | inchangés (`int64_t`, `uint64_t`, `double`, `bool`, `void` / struct vide) |
| `String` | pointeur vers un en-tête `{ compteur, longueur en octets }` suivi des données UTF-8 (sans terminateur imposé) ; les littéraux sont immortels (compteur spécial, jamais libérés) |
| `Array[T]` | pointeur vers un en-tête `{ compteur, longueur, capacité }` suivi des éléments (capacité >= longueur) ; les éléments sont stockés par valeur C du type `T` |
| `enum` | `struct { int tag ; union { ... } }` ; `tag` = indice du variant dans l'ordre de déclaration (à partir de 0) ; chaque variant avec charges a un membre d'union qui est un struct anonyme de ses charges, dans l'ordre ; un variant sans charge n'a pas de membre |
| `struct` | `struct` C dont les champs sont dans l'ordre de déclaration, avec le layout C du type de chaque champ |
| `Option[T]` / `Result[T, E]` | inchangés en 0.3 (leur charge peut désormais être un `Array`, un `enum` ou un `struct` utilisateur) |

Les valeurs `enum` et `struct` sont passées par valeur en C (copie du
struct). Les valeurs `Array[T]` et `String` sont des pointeurs vers des
en-têtes à compteur : la sémantique de valeur TOM est réalisée par le
comptage de références et la copie à l'écriture (ci-dessous), pas par
la copie C.

### Comptage de références et copie à l'écriture

- `let a = b` (tableau ou chaîne) partage le stockage : compteur +1,
  aucune copie des éléments. Une réaffectation de `a` (`a = ...`) ou
  la sortie de portée de `a` décrémente le compteur ; à zéro, le
  stockage est libéré. Même règle au retour de fonction (les valeurs
  rendues voient leur compteur incrémenté par l'appelant qui les
  reçoit).
- Écriture `a[i] = v` (ou `a[i] += v`, ou `p.f[i] = v`) : si le compteur
  vaut 1, écriture sur place ; si le compteur est > 1, détachement
  d'abord — allocation d'un nouvel en-tête, copie des éléments,
  compteur de l'ancien décrémenté, compteur du nouveau à 1 — puis
  écriture. Conséquence garantie : `let a = b` puis `a[0] = 1` ne
  modifie jamais `b`.
- `array_push(a, x)` rend un nouveau tableau (l'ancien n'est pas
  modifié) ; l'implémentation peut copier ou partager avec copie à
  l'écriture, la sémantique observable est la même.
- Les chaînes sont immuables : pas d'opération d'écriture, donc pas de
  copie à l'écriture pour elles ; le compteur ne sert qu'au partage et
  à la libération. Les littéraux de chaîne sont immortels (compteur
  spécial, jamais libérés, jamais décrémentés).
- **Limite 0.3 (à documenter si elle n'est pas complète)** : le
  compteur ne fait que croître pour les temporaires (résultats
  intermédiaires d'expressions, valeurs rendues puis ignorées) — pas de
  libération complète des temporaires, comme en 0.1 la mémoire est
  rendue à la fin du processus. La libération par décrément pour les
  variables nommées (réaffectation, sortie de portée, retour) est à
  implémenter par l'agent codegen. Conséquence pour les gates : le
  `make sanitize` du 0.3 devra décider si `ASAN_OPTIONS=detect_leaks=0`
  reste nécessaire (voir AGENT_MISSION.md §8) ; si la libération des
  variables nommées est complète, réactiver la détection et faire en
  sorte qu'elle passe sur le corpus des variables nommées.

### Monomorphisation

- Une spécialisation C est produite par combinaison d'arguments de
  type effectivement utilisée, pour les fonctions comme pour les types
  (`identite__int`, `pile__int`, …). Le nom C manglé se construit à
  partir des mangles existants (`tom_type_mangle`), séparés par `__`.
- File de travail : chaque site d'appel générique (y compris un appel
  récursif avec de nouveaux arguments de type) ajoute sa spécialisation
  ; une spécialisation déjà produite n'est pas reproduite. La
  terminaison est garantie par le nombre fini de combinaisons
  utilisées dans le programme.
- Le corps est vérifié une fois avec les paramètres de type abstraits,
  puis chaque spécialisation est vérifiée par substitution (les erreurs
  de substitution — par exemple une opération non admise sur `T` —
  sont impossibles si la vérification abstraite est correcte ; une
  erreur de substitution restante est une erreur interne TOM-RUN-005,
  pas un diagnostic utilisateur).
- Les fonctions du prélude génériques (`array_new`, `array_len`,
  `array_push`) sont monomorphisées de la même façon (ce sont des
  fonctions C génériques par type élément, avec le compteur de
  références du runtime).

### Match étendu

- Le typecheck calcule, pour chaque `match`, la couverture : pour un
  `enum`, l'ensemble des variants couverts ; pour un `struct`, la
  présence d'un motif struct ou de `_` ; pour `Option` / `Result`,
  les règles 0.1 (OD-065) ; un motif littéral ne couvre jamais à lui
  seul son type. Un variant n'est couvert entièrement que par un bras
  dont toutes les sous-motifs sont des liaisons ou `_` (règle
  conservative : un bras à sous-motif littéral ne couvre pas le
  variant, `_` reste exigé). Non exhaustif : TOM-TYPE-011.
- Un motif invalide (type incompatible, arité incorrecte, identifiant
  minuscule suivi de parenthèses) est TOM-TYPE-012.
- Un bras redondant (motif déjà couvert par un bras précédent, ou bras
  après `_`) est l'avertissement TOM-LINT-005 (lint, non bloquant) :
  en 0.3, TOM-TYPE-012 ne couvre plus le cas « branche inaccessible ».
  **Migration** : les tests K existants qui attendaient TOM-TYPE-012
  pour une branche inaccessible doivent être mis à jour vers
  TOM-LINT-005 (voir `docs/milestones/0.3-plan-tests.md` §8).
- Le backend abaisse un `match` sur enum en `switch` sur le `tag`,
  avec extraction des charges dans les bras ; un `match` sur struct
  en extraction des champs ; les motifs littéraux en comparaisons
  (`==` sur Int, UInt, Float, Bool, String) ; les motifs imbriqués
  par descente récursive avec liaisons en temporaires. Les motifs
  imbriqués ne créent pas de nouvelles tables : les liaisons de motif
  sont des variables locales ordinaires de la portée du bras (OD-044).

### Nouvelles erreurs de compilation (0.3)

Voir `spec/diagnostics.toml` : TOM-TYPE-014 (appel générique sans
arguments de type ou mauvais nombre), TOM-NAME-005 (type, variant ou
champ redéfini), TOM-PARSE-008 (déclaration `enum` / `struct` mal
formée), TOM-LINT-005 (bras redondant). TOM-RUN-008 (hors bornes) était
déjà `registered`. TOM-TYPE-015 et TOM-TYPE-016 ne sont pas alloués :
la non-exhaustivité étendue reste TOM-TYPE-011, le motif invalide
TOM-TYPE-012, le type inconnu TOM-NAME-001.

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
| TOM-RUN-008 | accès à un tableau hors bornes, `i < 0` ou `i >= longueur` (0.3, DR-06) |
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
