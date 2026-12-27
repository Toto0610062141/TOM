# tomc 1.1 — compilateur TOM complet (langage 1.1, ZÊTA)

Jalons T3 à T6, puis 0.2 (DR-12, DR-04, DR-03, DR-01, DR-05, DR-10), puis 0.3 (DR-02 partie 1, DR-06, génériques OD-007, DR-11), puis 0.4 (DR-08, contrats), puis 0.5 (DR-07 modules, bibliothèque standard en TOM, DR-02 partie 2 traits, DR-13 partiel lambdas, égalité structurelle), puis 0.6 (DR-13 opérations fonctionnelles, DR-09 IR, backend LLVM, FFI/Unsafe), puis 1.0 (auto-hébergement : `tomc` réécrit en TOM, voir « Auto-hébergement 1.0 » et `docs/BOOTSTRAP.md`), puis ZÊTA (calculs composables, voir « ZÊTA 1.1 » ci-dessous et `docs/ZETA.md`). `tomc` compile un programme multi-modules `.tom` en exécutable natif via C11 (défaut) ou via LLVM (`--backend llvm`).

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
| 5 Contract verifier | `compiler/verifier/` | obligations (une par clause) et prouveur sûr R1/R2/R3 depuis la 0.4, R4 et multiplication par constante (R2) depuis la 1.2 : statuts PROVED / RUNTIME_CHECKED / FAILED (UNKNOWN jamais produit), niveaux P0–P5, rapport `tomc check --contracts` (humain et JSON) ; FAILED = avertissement TOM-VERIFY-002 non bloquant ; PROVED ne supprime pas le contrôle de contrat à l'exécution. La passe produit aussi l'analyse PGO (1.2, `spec/pgo.md`) : par opération entière du corps, preuve ou non de l'absence de débordement, consommée par les backends (OD-096) |
| 5 (suite) Production de l'IR | `compiler/ir/` | depuis la 0.6 (DR-09, OD-077) : émission de la TOM-IR du programme entier en fin de passe 5 (format : `spec/ir.md`) ; pas de septième passe |
| 6 Backend C11 | `compiler/backend_c11/` + `runtime/tom_runtime.h` | lowering en temporaires (ordre gauche-droite garanti), arithmétique vérifiée |
| 6 Backend LLVM | `compiler/backend_llvm/` | depuis la 0.6 (OD-078) : traduit la TOM-IR en LLVM IR, lié au runtime C compilé en bitcode |

Chaque passe ne s'exécute que si les précédentes n'ont produit aucune erreur. Les passes 3 et 4 produisent des tables indexées par identifiant de nœud ; l'AST n'est jamais modifié (D04 §2).

## Le langage compilé (0.3)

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
- **Contrats** (DR-08, 0.4) : clauses `requires` / `ensures` en tête du corps de fonction, `result` lié à la valeur rendue dans `ensures` ; vérifiés à l'exécution (TOM-RUN-011, code 101) et analysés par le prouveur R1/R2/R3 (`tomc check --contracts`, voir « Contrats 0.4 » ci-dessous).
- **Bibliothèque, sans import** : `to_string`, `assert`, `stdout_write`, `abs`, `sqrt`, `sin`, `cos`, `log`, `pow`, `stdin_read_line`, `parse_int`, `arg_count`, `arg`, `random_int`, `min`, `max`, `int_to_float`, `float_to_int`, `int_to_uint`, `uint_to_int`, `float_to_string`, `uint_to_string`, `bool_to_string`, `concat`, `byte_len`, `parse_float` (DR-03), `bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl`, `shr` (DR-05).
- **Littéraux (DR-12, DR-05, 0.2)** : exposant flottant après partie fractionnaire (`1.0e-9`, `1e3` refusé) ; entiers `0x` et `0b` (`0o` refusé).
- **Refusés au typage en 0.2** (`TOM-TYPE-006`) : `for`, `.`, `[]`, types génériques autres qu'Option et Result, fonctions comme valeurs, `+` unaire, `-` sur UInt, `==` sur Option et Result. En 0.3, `for` (sur `Array`), `.`, `[]`, les types génériques utilisateur et `Array[T]` sont acceptés (voir la section « Conception 0.3 » ci-dessus) ; restent refusés : fonctions comme valeurs, `+` unaire, `-` sur UInt, `==` sur Option, Result, enum, struct et `Array`. En 0.3, TOM-TYPE-006 garde deux cas : l'indexation d'un non-`Array` et l'arité d'une annotation générique (voir « Divergences spec / code » ci-dessous).

## Conception 0.3 — implémentation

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
| `Byte` (1.3, FFI-C-08) | `uint8_t` en C11, `i8` en LLVM ; éléments de `Array[Byte]` d'un octet, aucun retain/release ; comparaisons non signées (promotion `uint8_t` en C11, prédicats `u*` en LLVM) ; aucune arithmétique (TOM-TYPE-001) |
| `String` | pointeur vers un en-tête `{ compteur, longueur en octets }` suivi des données UTF-8 (sans terminateur imposé) ; les littéraux sont immortels (compteur spécial, jamais libérés) |
| `Array[T]` | pointeur vers un en-tête `{ compteur, longueur, capacité, taille d'élément, retain_elem, release_elem }` suivi des éléments (capacité >= longueur) ; les éléments sont stockés par valeur C du type `T` |
| `enum` | `struct { int tag ; union { ... } }` ; `tag` = indice du variant dans l'ordre de déclaration (à partir de 0) ; chaque variant avec charges a un membre d'union qui est un struct anonyme de ses charges, dans l'ordre ; un variant sans charge n'a pas de membre |
| `struct` | `struct` C dont les champs sont dans l'ordre de déclaration, avec le layout C du type de chaque champ |
| `Option[T]` / `Result[T, E]` | inchangés en 0.3 (leur charge peut désormais être un `Array`, un `enum` ou un `struct` utilisateur) |

Les valeurs `enum` et `struct` sont passées par valeur en C (copie du
struct). Les valeurs `Array[T]` et `String` sont des pointeurs vers des
en-têtes à compteur : la sémantique de valeur TOM est réalisée par le
comptage de références et la copie à l'écriture (ci-dessous), pas par
la copie C.

### Comptage de références et copie à l'écriture

Implémentation (`runtime/tom_runtime.h`, `compiler/backend_c11/codegen.c`) :

- `tom_str` est un pointeur vers un en-tête `{ compteur, longueur }` suivi des données UTF-8. Les littéraux sont immortels (`TOM_REF_IMMORTAL = (size_t)-1`, jamais libérés) ; `tom_str_alloc` / `tom_str_retain` / `tom_str_release` gèrent le compteur.
- `tom_arr` est un pointeur vers un en-tête `{ compteur, longueur, capacité, taille d'élément, retain_elem, release_elem }` suivi des éléments. `tom_arr_new` / `tom_arr_len` / `tom_arr_push` (nouveau tableau, ancien inchangé) / `tom_arr_at` (hors bornes → TOM-RUN-008, avec position) / `tom_arr_retain` / `tom_arr_release` (libère les éléments via le callback puis l'en-tête) / `tom_arr_detach(slot)` (copie à l'écriture).
- Règles de retain/release émises par le codegen : retain profond au chargement d'une variable nommée, à l'extraction (membre, indice, `?`, liaison de motif) et au stockage dans un conteneur (constructeur, littéral de tableau, push, detach) ; release des variables nommées à la réaffectation, à la sortie de portée et au retour. Des helpers `tom_retain_<mangle>` / `tom_release_<mangle>` sont générés pour chaque type composite contenant un compteur, avec prototypes émis d'abord ; les callbacks d'éléments `tom_arr_retain_<mangle>` / `tom_arr_release_<mangle>` sont passés à `tom_arr_new` (ou NULL si l'élément n'a pas de compteur).
- Écriture `a[i] = v` (ou `a[i] += v`, ou `p.f[i] = v`) : base et indices évalués une seule fois, de gauche à droite, dans des temporaires ; détachement de l'extérieur vers l'intérieur, puis vérification des bornes (`tom_arr_at`, pointeur d'élément capturé dans un temporaire), puis seulement évaluation de la valeur et stockage — donc TOM-RUN-008 prime sur TOM-RUN-001 quand les deux sont en jeu. Conséquence garantie : `let a = b` puis `a[0] = 1` ne modifie jamais `b` (vérifié par X051, X057 et le différentiel).
- `array_push(a, x)` rend un nouveau tableau (l'ancien n'est pas modifié) ; l'implémentation copie le tampon et retient les éléments copiés et le nouvel élément.
- Les chaînes sont immuables : pas d'opération d'écriture, donc pas de copie à l'écriture pour elles ; le compteur ne sert qu'au partage et à la libération.
- **Limites exactes (0.3)** : les temporaires ne sont jamais libérés (résultats intermédiaires d'expressions, valeurs rendues puis ignorées) — la mémoire est rendue à la fin du processus, comme en 0.1 ; `ASAN_OPTIONS=detect_leaks=0` est conservé. Le `return` anticipé de `?` ne libère pas les variables nommées (fuite d'une part par retour anticipé) ; `break` / `continue` sautent les releases de fin d'itération (fuite). Le compteur ne fait que croître pour les temporaires.

### Monomorphisation

Implémentation (`compiler/backend_c11/codegen.c`) — **par re-dérivation (substitution à la volée)**, sans table `node_type` par spécialisation :

- `Gen` garde `spec_args` / `nspec_args` de la spécialisation courante ; `type_of()` = `subst_type(node_type[id], spec_args)`, miroir de la substitution du typecheck, avec internement des types produits.
- Une passe de collecte précède l'émission : parcours des fonctions ordinaires puis file de travail des spécialisations (`enqueue_spec`, déduplication par (fonction, arguments), cap 1024 avec message et `exit(70)` si dépassé — garde contre la récursion générique sans fin). La collecte interne tous les types concrets (via `walk_expr` / `walk_stmt` / `walk_pattern` / `walk_body`, `eval_type` pour les arguments de type des sites d'appel) avant l'émission des typedefs.
- Nom C : `tom_f_<nom>__<mangle(arg0)>__<mangle(arg1)>…` pour les fonctions (`identite__int`), `user__pile__int` pour les types ; les appels génériques `f[Int](x)` appellent la spécialisation. Les fonctions du prélude génériques (`array_new`, `array_len`, `array_push`) restent des fonctions C du runtime, paramétrées par la taille d'élément et les callbacks, et ne sont pas monomorphisées.
- Les typedefs sont émis en ordre topologique (`emit_type_rec` : marque émis avant de récursier pour couper les cycles ; dépendances champs/charges d'abord ; saute les types abstraits contenant `TYPE_PARAM`, les types `predefined` du runtime, et `Array` qui n'a pas de typedef — c'est `tom_arr`). Enum : `typedef struct { int tag; union { struct { <type> _0; … } v<i>; … } }` (pas d'union si aucun variant n'a de charge — une union vide est interdite en C11 strict) ; struct : champs dans l'ordre ; `Option` / `Result` inchangés.
- **Limite** : la récursion par valeur via `Option` / `Result` (par ex. `enum E: A(Option[E])`) est acceptée par le typecheck mais de taille infinie — le C produit est incompilable. Hors périmètre du codegen 0.3.

### Match étendu

Implémentation (`compiler/backend_c11/codegen.c`, `pat_cond`) :

- Le backend abaisse un `match` en **chaîne `if` / `else if`** (pas de `switch`) : chaque bras est une condition C (`&&` de tests : `tag`, `.some` / `.ok`, `tom_str_eq`, littéraux Int/UInt/Float/Bool) construite récursivement sur les motifs imbriqués, avec enregistrement des liaisons (valeur = sous-expression C pure). Le premier bras qui correspond est exécuté ; les bras redondants sont déjà avertis TOM-LINT-005 par le lint, le codegen ne les élimine pas.
- Les liaisons sont des variables locales ordinaires de la portée du bras (OD-044), déclarées avec retain, libérées en fin de bras. La couverture (exhaustivité TOM-TYPE-011, motif invalide TOM-TYPE-012) reste calculée par le typecheck comme spécifié ci-dessus.
- Boucle `for x in tableau` : tableau et longueur figés à l'entrée (capture dans un temporaire + `tom_arr_release` en fin de boucle), `x` immuable, `break` / `continue` supportés.

### Nouvelles erreurs de compilation (0.3)

Voir `spec/diagnostics.toml` : TOM-TYPE-014 (appel générique sans
arguments de type ou mauvais nombre), TOM-NAME-005 (type, variant ou
champ redéfini), TOM-PARSE-008 (déclaration `enum` / `struct` mal
formée), TOM-LINT-005 (bras redondant). TOM-RUN-008 (hors bornes) était
déjà `registered`. TOM-TYPE-015 est alloué (« paramètre de type non
capitalisé », émis par le resolver) ; TOM-TYPE-016 n'est pas alloué :
la non-exhaustivité étendue reste TOM-TYPE-011, le motif invalide
TOM-TYPE-012, le type inconnu TOM-NAME-001.

### Divergences spec / code — tranchées par amendement à la clôture 0.3

Deux divergences spec/code consignées par les agents d'implémentation,
code gardé tel quel pour sa cohérence interne, **spec amendée par le
coordinateur à la clôture du jalon** (`spec/types.toml`, `spec/diagnostics.toml`,
`docs/milestones/0.3-plan-tests.md`, `spec/STATUS.md`) :

- Indexation d'un non-`Array` → **TOM-TYPE-006** (la spec disait TOM-TYPE-001
  par erreur), par cohérence avec l'accès membre sur non-struct
  (TOM-TYPE-006). Test K051.
- Arité en annotation générique (ex. `Pile[Int, String]`) → **TOM-TYPE-006**
  (et non TOM-TYPE-014, réservé aux appels de fonctions génériques et aux
  constructeurs génériques). Test K066.

### Correctif de bug bloquant (resolver, 0.3)

`r.tparams` était remis à NULL avant le parcours du corps des fonctions,
donc un appel générique récursif (`compte[T](...)`) ou une annotation
`x: T` dans un corps générique était rejeté en TOM-NAME-001.
`r.tparams = NULL` est désormais déplacé après le parcours des corps
(`compiler/resolver/resolver.c`).

### Démonstration 0.3

`examples/interpreteur/main.tom` : petit interpréteur d'expressions
(`enum Op`, `enum Expr` avec `Bin(Op, Array[Expr])`, `struct Binding`,
fonction générique `tete[T]`, `eval` avec match imbriqué). Tests RUN
X072–X076 (simple, environnement, division par zéro → TOM-RUN-002,
profondeur 50, deux spécialisations génériques).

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
| TOM-RUN-011 | clause de contrat `requires` / `ensures` fausse à l'exécution — IMPLÉMENTÉ en 0.4 (`spec/contracts.toml` §4, §7 ; contrôles émis par le codegen : `requires` à l'entrée, `ensures` à chaque sortie, code 101, stdout vidée) |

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
| `make test` (gcc, clang, ASan/UBSan) | 691 PASS : lexer 51, parser 87, compilateur 207, contrats 35, lint 13, fmt 43, outillage 240, manifeste 15 (gcc 13 et clang 18.1.3 ; l'outillage compte les contrôles stricts C des deux compilateurs quand ils sont présents) |
| Tests du kit | A001, A002, A003 : exécutés, code 0 ; R001 : TOM-MUT-001 ; R002 : TOM-TYPE-002 |
| Test différentiel contre un interpréteur Python indépendant (`scripts/fuzz_compiler.py`) | 500 programmes générés sous ASan/UBSan, graine 20261209 : 0 écart (sorties, codes de sortie, codes d'erreur) ; 21 terminés normalement, 479 arrêtés par une erreur d'exécution (comparaison des diagnostics) |
| Même test, programmes produits compilés sous ASan/UBSan | 500 programmes : aucun comportement indéfini dans le C produit ni dans le runtime |
| Fuzzing lexer / parser (`make fuzz`, graine 20261209) | lexer 3 000 entrées 0 échec ; parser volet A 1 500 entrées 0 échec, volet B 300 paires 0 échec |
| Jeu des allumettes (`examples/allumettes`) joué par un joueur automatique qui dialogue avec le programme | 600 parties (dont 300 sous ASan/UBSan) : 0 échec |
| Contrôle du test différentiel : deux bugs injectés (reste arrondi vers le bas ; opérandes évalués de droite à gauche) | les deux détectés |
| Contrôle du test différentiel, re-joué au jalon 0.4 : trois bugs injectés (contrôle de `requires` supprimé ; borne d'indexation non vérifiée ; copie à l'écriture remplacée par un partage) | les trois détectés (200 programmes, graine 20261209) |
| Protocole de mutation du prouveur (jalon 0.4) : 15 mutations d'une règle (R1, R2, R3, composition) | 13 détectées par le corpus de pièges ; R3(c) non détectée mais justifiée (masquage sain par construction, clés = identifiants de symboles) ; R3(e) sans cible (aucun fait extrait des motifs de `match`) |
| C produit compilé en `-std=c11 -pedantic -Wall -Wextra -Werror` (gcc et clang) | sans erreur |

## Contrats 0.4 — implémentés (DR-08)

Spécification : `spec/contracts.toml` (source de vérité) ; plan de
tests : `docs/milestones/0.4-plan-tests.md` ; corpus :
`tests/contracts/` (C001–C033, RUN-101–RUN-130, RUN-135, RUN-136,
RUN-137) avec `scripts/run_contract_tests.sh`.

- **Syntaxe** : clauses `requires` / `ensures` en tête du corps de
  fonction, une ou plusieurs de chaque sorte, ordre libre = ordre
  d'évaluation ; clause mal placée : TOM-PARSE-009. `requires` et
  `ensures` sont des mots-clés actifs ; `require` / `ensure`
  (singuliers) restent réservés (TOM-PARSE-004).
- **Typage** : clause de type non Bool : TOM-TYPE-016 ; `result`
  seulement dans `ensures` (TOM-TYPE-017), lié à la valeur rendue,
  masqué par un paramètre nommé `result` ; `?` interdit dans une
  clause (TOM-TYPE-018) ; clauses soumises à TOM-TYPE-013 dans une
  `pure def` ; génériques vérifiées une fois, `T` abstrait
  (`ensures result == x` → TOM-TYPE-001).
- **Exécution** : `requires` vérifié à l'entrée avant le corps,
  `ensures` à chaque sortie (`return`, fin implicite `Unit`, retour
  anticipé par `?` avec `result` = valeur propagée) ; chaque clause
  évaluée exactement une fois par appel ; chaque activation
  récursive vérifie ses contrats ; violation : TOM-RUN-011, code
  101, message `contrat « requires » violé dans « <fonction> » :
  <texte de la clause>`, position = mot-clé de la clause, stdout
  vidée ; une erreur levée pendant l'évaluation d'une clause garde
  son propre code (ex. TOM-RUN-008, TOM-RUN-002).
- **Prouveur** : R1 (constantes Int/UInt/Bool ; débordement ou
  division par zéro en constante : ni PROVED ni FAILED), R2
  (intervalles sur Int, expressions linéaires seulement ; faits
  contradictoires = sortie inatteignable = PROVED par vacuité),
  R3 (conditions d'un `if` englobant, par sortie, sans
  réaffectation ni masquage entre condition et sortie ; ni `while`
  ni `match`) ; composition `and` / `or` / `not`. Depuis la 1.2 :
  R2 admet la multiplication par une constante dans les formes
  linéaires (§6.3) et R4 (§6.8) décide des comparaisons Int par
  intervalles compositionnels. Le resserrement des faits divise
  désormais par le coefficient avec arrondi sûr : avant la 1.2, un
  coefficient de module > 1 (possible dès `x + x`) pouvait produire
  une borne non sûre — faux PROVED constructible, corrigé et couvert
  par la suite. Règle invariante :
  UNKNOWN n'est jamais PROVED. Protocole de mutation (plan §8,
  re-joué en clôture) : 13/15 détectées ; R3(c) non détectée mais
  justifiée (clés = identifiants de symboles) ; R3(e) sans cible.
  Nouveau piège C033 (RUN-137) ajouté en clôture : il détecte la
  mutation R2(b) (UInt traité comme Int) par fausse vacuité.
- **Divergence spec / code, résolue en clôture 0.4** : `ensures result == Some(1)`
  donne TOM-TYPE-006 (comme dans le corps, K019/K021), et non
  TOM-TYPE-001 comme l'affirmait la première rédaction de
  `spec/contracts.toml` §3 ; la spec a été amendée en clôture (voir
  `spec/STATUS.md`, section 0.4). Les exemples littéraux du plan pour
  C006, C022 et RUN-082 sont mal typés — les tests utilisent les
  formes bien typées équivalentes (voir `docs/milestones/0.4-plan-tests.md`,
  amendement de clôture).

## Modules, traits et fermetures 0.5 — implémentés (DR-07, DR-02 partie 2, DR-13 partiel)

Spécification : `spec/types.toml` ([modules], [function_types],
[lambdas], [traits], [equality_0_5]), `spec/stdlib-api.toml`,
`spec/cli.toml`, décisions OD-068 à OD-075 ; plan de tests :
`docs/milestones/0.5-plan-tests.md` ; rapport :
`docs/milestones/0.5.md`.

- **Pilote** (`compiler/driver/program.c`) : chargeur récursif
  d'imports — `std.*` depuis les sources embarquées, fichiers relatifs
  au fichier important puis à la racine du projet (OD-075) ;
  déduplication par chemin canonique ; ordre des unités = post-ordre
  DFS (entrée en dernier) ; cycle TOM-NAME-008, module introuvable
  TOM-NAME-007 émis par le pilote à la position de l'import.
  `tom.toml` : champs `name`/`version`/`entry`, mal formé ou champ
  inconnu = TOM-BUILD-003.
- **Resolver / typecheck multi-unités** : `TomProgram` / `TomModule` ;
  déclarations de toutes les unités, puis corps ; identité d'un type
  utilisateur = (module, nom) ; noms étrangers toujours qualifiés ;
  visibilité `pub` (TOM-NAME-006), alias (TOM-NAME-009). Les anciennes
  entrées une unité construisent un programme à une unité.
- **Traits** : signatures sans corps, `Self` contextuel, `impl[T] Nom
  for Type:` ; une implémentation par couple (TOM-NAME-010), règle
  d'orphelin (TOM-NAME-011) ; appel comme fonction ordinaire, résolu
  par le type du premier argument ; bornes `[T: Trait]` vérifiées à la
  spécialisation (TOM-TYPE-019). Affichage générique : trait
  `Affichable` de `std.text` et `vers_chaine[T: Affichable]` — pas
  d'interpolation (OD-022).
- **Lambdas et types fonction** : `fn(P) -> R` ; inférence des
  paramètres depuis le type attendu (TOM-TYPE-020 sinon) ; captures
  lexicales par valeur, figées et immuables ; aucune capture mutable
  en 0.5 ; appeler une valeur fonction dans une `pure def` :
  TOM-TYPE-013. Backend : fermetures `{ call, env }`, environnements
  alloués (jamais libérés), wrappers pour fonctions nommées et
  builtins pris comme valeurs.
- **Égalité structurelle** (OD-073) : `==`/`!=` récursifs sur enum,
  struct, `Array`, `Option`, `Result` si tous les composants sont
  comparables ; helpers C `tom_eq__<mangle>` ; le prouveur ne prouve
  aucune égalité composite (garde explicite dans le vérificateur).
- **`tomc test`** : fonctions `pub def test_<nom>() -> Bool` ou
  `-> Unit` de `tests/*.tom` sous la racine du projet ; un harnais
  synthétique et un processus par fonction ; lignes
  `PASS`/`FAIL <module>::<fonction>` et résumé
  `tests : N PASS, M FAIL` ; codes 0/1/2.
- **Bibliothèque standard en TOM** (`stdlib/`, embarquée dans tomc) :
  `std.text`, `std.collections`, `std.io`, `std.time` ; huit
  primitives ajoutées au prélude et au runtime (fichiers, octets,
  horloge monotone). `Instant`/`Duration` sont des struct de
  `std.time`, plus des noms du prélude.

## Bibliothèque standard 1.4 — implémentée (OD-098)

Spécification : `spec/stdlib-api.toml` ([prelude_1_4] et
[stdlib_1_4]), décision OD-098 ; rapport :
`docs/milestones/1.4.md`.

- **Primitives du prélude** (`compiler/common/prelude.c`, runtime) :
  six primitives impures ajoutées en 1.4 — `path_exists`,
  `path_is_dir`, `list_dir`, `create_dir`, `remove_file`,
  `remove_dir` — appels POSIX élémentaires (stat, opendir/readdir,
  mkdir, unlink, rmdir) ; `list_dir` trie les noms par ordre
  d'octets dans le runtime, pour un résultat identique sur les deux
  backends. Elles entrent dans le sous-ensemble TOM-SH
  (identifiants 43 à 48 de tomc-sh, §2.5 de `spec/selfhost.md`).
- **Modules en TOM** (`stdlib/`, embarqués dans tomc comme les
  modules 0.5, par le pilote) : `std.json` (`enum JsonValue` en
  liste ordonnée de paires `JsonEntry`, `JsonError` positionnée,
  `parse`/`stringify`/`pretty` et accesseurs `get`/`has`/`as_*`,
  fonctions pures), `std.path` (`join`, `normalize`, `filename`,
  `dirname`, `extension`, `stem` — lexical POSIX, fonctions pures),
  `std.fs` (dix enveloppes des primitives de contenu 0.5 et des
  primitives 1.4 ; noms distincts des primitives, OD-098 point 9 :
  `read_dir`, `make_dir`, `delete_file`, `delete_dir`). Les trois
  modules restent hors TOM-SH (refus de tout `import std.*` par
  TOM-BUILD-005).
- **Tests** : harnais `scripts/run_stdlib_tests.sh` branché dans
  `make test` — corpus `tests/stdlib/` (json 11 cas, path 5 cas,
  fs 4 cas), chaque cas compilé et exécuté par les deux backends
  dans un répertoire vierge (40 PASS) ; fuzz JSON à graine fixe
  `scripts/fuzz_json.py`.

## Opérations fonctionnelles, IR, LLVM et FFI 0.6 — implémentés (DR-13, DR-09, DR-08 partie B)

Décisions : OD-076 (arbitrage et forme des opérations), OD-077 (IR),
OD-078 (LLVM), OD-079 (FFI/Unsafe) ; spécifications :
`spec/stdlib-api.toml` ([functional_ops_0_6]), `spec/ir.md`,
`spec/cli.toml`, `spec/grammar.ebnf` ; rapport :
`docs/milestones/0.6.md`.

- **Opérations fonctionnelles** (DR-13) : 11 fonctions génériques du
  prélude (`map_option`, `flat_map_option`, `filter_option`,
  `unwrap_or_option`, `map_result`, `flat_map_result`,
  `map_error_result`, `unwrap_or_result`, `map_array`,
  `flat_map_array`, `filter_array`), arguments de type explicites ;
  substitution générique du typage portée à 3 paramètres de type.
  Backend C11 : helpers `tom_op_<nom>__<mangles>` émis par
  spécialisation, sur le patron des helpers d'égalité ; la fonction
  reçue n'est jamais appelée sur `None`/`Err` (ni sur `Ok` pour
  `map_error_result`). Impures, sauf les deux `unwrap_or` (pures).
  Les trois lois des monades sont testées par propriétés (X117–X119).
- **TOM-IR** (`compiler/ir/`, `tomc ir`) : blocs de base, variables
  locales par emplacements (`alloc`/`load`/`store`, aucun phi),
  expressions en SSA, positions sur les instructions faillibles.
  L'émetteur est un port du backend C11 : même monomorphisation
  (plafond 1024), même discipline retain/release, mêmes points
  d'instrumentation des contrats (`check.contract`). Format stable :
  double émission identique octet pour octet (tests/ir, I001–I016).
- **Backend LLVM** (`compiler/backend_llvm/`, `--backend llvm`) :
  traduit l'IR textuelle canonique en LLVM IR. Le runtime C est
  compilé en bitcode par `clang-18 -O0 -emit-llvm -c -Dstatic=
  -Dinline= -w` (les fonctions `static` de l'en-tête deviennent des
  symboles externes ; sans cela le bitcode est vide et `llvm-link`
  ne lie pas), puis `llvm-link-18` et `clang-18 -O2`. Les deux
  backends partagent donc la même sémantique d'exécution (messages,
  positions, garde de pile). ABI : OD-078 point 3 (dispositions
  `Option`/`Result` identiques aux typedef du runtime). Aides
  régénérées en LLVM IR par type : égalité profonde, retain/release,
  opérations fonctionnelles. Échec d'outillage : TOM-BUILD-004,
  code 3. Parité différentielle C11/LLVM : `scripts/run_parity_tests.sh`
  (25 programmes, stdout/stderr/code comparés octet pour octet) ;
  les 119 programmes RUN du corpus compilateur produisent aussi des
  résultats identiques sur les deux backends.
- **macOS ARM64** (OD-102) : `--backend llvm` produit des Mach-O ARM64
  avec LLVM 18. Le pilote cherche `clang-18`/`llvm-link-18` dans `PATH`
  puis, sous macOS seulement, dans les préfixes Homebrew `llvm@18`
  (`llvm-link` non suffixé accepté dans ce préfixe versionné). L'IR
  n'impose pas la cible x86-64 : Clang choisit la cible native. Les
  signatures AAPCS64 du runtime portent `sret` pour les résultats de
  24 octets et `Option[String]` est rendu par `[2 x i64]`. Les
  exécutables sont liés sous un nom fixe puis copiés pour rester
  reproductibles ; une bibliothèque `--shared` conserve son chemin
  final comme `install name`. Validation : test dédié
  `scripts/run_macos_llvm_tests.sh`, stdlib et parité sur les deux
  backends, FFI/zlib, PGO et `make test` complets.
- **FFI et Unsafe** (OD-079) : ligne `unsafe module` en première
  ligne (TOM-PARSE-011 ailleurs), `extern def` sans corps (symbole C
  = nom TOM exact, types scalaires seulement — TOM-TYPE-023), blocs
  `unsafe:` seuls lieux d'appel des extern (TOM-TYPE-021), le tout
  réservé aux modules déclarés non sûrs (TOM-TYPE-022) ; un extern
  n'est appelable que dans le module qui le déclare. La pureté n'est
  pas blanchie par un bloc unsafe (TOM-TYPE-013). `--link <fichier>`
  (répétable) fournit les symboles aux deux backends. Socle
  seulement : ni chaînes ni composites ni callbacks en frontière C.

## Auto-hébergement 1.0 — implémenté (OD-080, OD-081)

- **tomc-sh** (`selfhost/`, 8 449 lignes de TOM hors texte du runtime
  généré) : le compilateur réécrit en TOM — six passes (lexer 604,
  parser 1 321, resolver 1 073, typecheck 1 815, verifier 509,
  codegen 2 221 lignes ; contrat d'AST partagé `ast.tom`, pilote
  `main.tom`). Il couvre le sous-ensemble **TOM-SH 1.0**
  (`spec/selfhost.md`) : modules relatifs et imports qualifiés,
  struct/enum non génériques, match complet, `?`, contrats vérifiés
  à l'exécution, prélude 0.1+0.3+0.5. Hors sous-ensemble (génériques
  utilisateur, traits/impl, lambdas, FFI/unsafe, imports `std.*`) :
  refus explicite **TOM-BUILD-005**. Un seul backend : C11.
  Diagnostics émis sur stdout (pas de primitive stderr en TOM) ;
  codes de sortie 0/1/2 ; mode `--contracts` = passes 1 à 5.
- **Chaîne d'amorçage** (`scripts/bootstrap_selfhost.sh`, exécutée
  par `make test`) : le tomc C (stage0) compile tomc-sh → stage1 ;
  stage1 compile tomc-sh → stage2.c ; stage2 compile tomc-sh →
  stage3.c. **Point fixe prouvé : stage2.c ≡ stage3.c octet pour
  octet** (SHA-256
  `aa5559854160a84b3d49f161c824ec4d3ad13d5b01c67194eea18e7d72f10e73`
  pour les deux fichiers lors de la clôture 1.0) ; identité des
  sorties de stage1 et stage2 sur les sources de tomc-sh ; corpus
  `tests/selfhost/` (32 cas) exécuté par stage2 en parité complète
  avec le bootstrap (stdout, stderr, code de sortie).
- **Divergence OD-077 maintenue** (OD-081) : le backend C11 du
  bootstrap consomme l'AST, seul le backend LLVM consomme l'IR ;
  justification dans `spec/OPEN_DECISIONS.md` (parité comportementale
  déjà prouvée par le différentiel ; la réécriture n'apporterait
  aucun gain vérifiable au jalon d'amorçage). tomc-sh n'a pas de
  backend LLVM et pas de prouveur de contrats (statut toujours
  `RUNTIME_CHECKED`, jamais PROVED).
- **Discipline mémoire du codegen de tomc-sh** : libérations miroirs
  des retenues (fonctions `tom_release_<type>` émises), temporaires
  propriétaires et magasins transférants, cas accumulateur
  `array_push` émis en `tom_arr_push_owned`, lectures de membres et
  d'index par lvalue C (`place_of`) sans copie de la structure
  racine. Mesuré à la clôture (VM Linux, ~1,5 CPU) : stage2 compile
  tomc-sh en ≈ 10 s, pic ≈ 365 Mo ; sans le chemin lvalue, la même
  compilation dépassait 677 Mo sur un programme de 500 instructions
  là où stage1 en prend 17.
- **Défauts du bootstrap corrigés au passage** (chacun avec test de
  non-régression) : `x %= 7` produisait du C invalide (X121) ;
  `tom_arr_push_owned` — croissance en place d'un accumulateur
  (X122, sémantique de copie à l'écriture vérifiée par X123) ;
  `ast.sub_str` devenu linéaire ; lectures de membres sans copie
  épinglante dans le codegen C11 (X124) ; libération des temporaires
  d'opérandes aux points de consommation sûrs.

## ZÊTA 1.1 — implémenté (cahier des charges ZÊTA, décisions D-01 à D-12 = OD-082 à OD-093)

Spécification : `spec/zeta.md` ; guide : `docs/ZETA.md` ; rapport :
`docs/milestones/zeta.md`.

- **Langage** : déclarations `zeta` (un paramètre d'entrée, clauses
  `context` et `effects` en tête de corps, contrats réutilisés),
  références `zeta <nom>`, compositions `>>` et `>>?` (jetons
  uniques, précédence 25, règle de type du `flat_map` DR-13),
  déclarations `chain` au niveau fichier, forme d'exécution
  `run(chaîne, entrée, nom = valeur...)` à injections nommées.
- **Typage** : sorte dédiée `Zeta[In, Out]` (entrée, sortie,
  signature de contexte internée triée par nom, masque d'effets) —
  aucune HKT, aucune représentation d'exécution (D-07). Contextes
  fusionnés à la composition (conflit = TOM-TYPE-026) ; effets
  utilisés calculés statiquement et inclus dans les effets déclarés
  (TOM-TYPE-024) ; usages d'une valeur Zeta restreints
  (TOM-TYPE-028). Diagnostics : TOM-PARSE-012, TOM-NAME-012,
  TOM-TYPE-024 à 029, TOM-LINT-006/007.
- **Backends** : abaissement statique sur les deux backends — une
  zêta devient une fonction (paramètre, puis ressources triées) ;
  chaque `run` devient des appels directs (helper statique en C11,
  expansion en ligne dans l'IR). Aucun nœud Zeta dans l'IR, aucun
  dispatch dynamique ; parité C11/LLVM vérifiée (P18).
- **Outils** : `--zeta-trace` (build/run, C11) — lignes
  `zeta-trace: début|fin <nom>` sur stderr, durée monotone du
  runtime, aucune valeur tracée ; `--zeta-graph dot|json`
  (check/build) — JSON versionné déterministe, limité à l'unité
  d'entrée. `tomc fmt` et le vérificateur de contrats connaissent
  les déclarations Zêta ; `std.text` gagne `to_lower_ascii`.
- **Facultativité** : un programme classique n'émet aucun symbole
  `tom_zeta` (`scripts/run_zeta_tests.sh`). tomc-sh rejette les
  programmes Zêta proprement (TOM-PARSE-001) : ZÊTA est hors
  TOM-SH en v1 (D-12).

## Correctif 1.1.1 — chemin d'écriture IR (OD-094)

Le portage SYBIL a révélé trois défauts du chemin d'écriture de
l'émetteur IR (passe 5), tous absents du backend C11 (qui descend
la lvalue directement) mais rédhibitoires pour le backend LLVM,
seul consommateur de l'IR :

- l'étape MEMBER non finale rangeait le **contenant entier** dans
  l'emplacement temporaire typé comme la sous-valeur : IR mal
  typée (`store` d'un struct dans un emplacement
  `Array[Array[Int]]`), rejetée par clang (TOM-BUILD-004). Corrigé :
  projection `get.field` avant le rangement, comme `get.index`
  pour les étapes INDEX.
- aucun détachement ne précédait les projections d'index
  intermédiaires : le compteur de l'élément descendu ne reflétait
  pas le partage du contenant, et l'écriture imbriquée modifiait
  en place un tableau partagé. Corrigé : instruction IR `detach`
  (spec/ir.md) émise à chaque étape INDEX non finale — la cascade
  de détachements du C11 (`tom_arr_detach` à chaque niveau de la
  lvalue).
- l'ancienne valeur de la cible était libérée **avant** le chemin
  d'écriture, donc avant les détachements qui la retiennent : un
  `detach` recopait et retenait une valeur déjà libérée
  (corruption de tas, cas `ctx.tt[b][i] = v` d'un struct copié).
  Corrigé : libération déplacée après l'écriture dans `ir_assign`,
  l'ordre même du C11 (détacher, évaluer, libérer, ranger).

Le backend LLVM a en outre appris à lire les noms de modules à
tirets dans les types textuels de l'IR (ils viennent des noms de
fichiers, ex. `repro-llvm-ctx.C`) et échoue proprement
(TOM-BUILD-004) sur un type illisible au lieu de segfault.

Preuves : parité P19 (repro SYBIL), P20 (copie à l'écriture
imbriquée), P21 (idiome d'écriture TT) ; snapshot IR I018 ;
SYBIL TOM validé de bout en bout sous backend LLVM
(`docs/milestones/1.1.1.md`).

## Performance 1.2 — implémenté (OD-096)

- **Proof-Guided Optimization** (`spec/pgo.md`) : la passe 5
  analyse le corps de chaque fonction, zêta et lambda par
  intervalles (amorçage par les faits des `requires`, point fixe de
  boucle avec élargissement, marquage au seul passage final) et
  marque les opérations entières dont l'absence de débordement —
  et, pour `/` et `%`, de division par zéro — est démontrée. Les
  backends émettent alors l'opération native (opérateur C
  parenthésé ; formes IR `iaddn`…`inegn`, `spec/ir.md` §4 ;
  abaissement LLVM `add`/`sdiv`/`srem`…). Évolution d'OD-069
  strictement bornée : les contrôles de **contrats** restent
  toujours exécutés ; seuls les contrôles arithmétiques internes
  redondants avec une preuve sont allégés. `--no-pgo` (build, run,
  ir) désactive tout. Le couple `neg_literal` (OD-020) est traité
  comme le singleton exact de sa valeur — en particulier
  `-9223372036854775808` vaut `[INT64_MIN, INT64_MIN]` ; composer
  l'intervalle plein du littéral brut par la négation perdait
  `INT64_MIN` et a produit un faux prouvé, détecté par le fuzzing
  différentiel et corrigé (cas permanents T11/T12/A6 du corpus
  `tests/pgo/`, 22 cas × 4 configurations ; protocole de mutation
  du prouveur `scripts/mutate_prover.py`, 4/4 détectées).
- **Audit du runtime et du chemin IR/LLVM** (`benches/`) : défaut
  de correction corrigé dans `tom_arr_detach` (la copie COW
  déclarait la capacité de la source pour une allocation
  dimensionnée à la longueur : dépassement de tas reproductible
  depuis un programme TOM ordinaire, corruption malloc fatale en
  1.1.2) ; fuite du chemin IR/LLVM résorbée à sa cause racine
  (`ir_call` ne libérait pas les temporaires d'arguments des
  builtins du runtime, dont la convention diffère des fonctions
  TOM) ; côté llvmgen, alloca de temporaires hoistés dans le bloc
  d'entrée (épuisement de pile LLVM au-delà de ~600 000 poussées),
  patron accumulateur restauré après le correctif `ir_call`, et
  sélection dynamique sur le tag pour `get.charge` sur `Result`
  (repli statique fautif pour les charges de même type) ; pilote :
  bitcode runtime LLVM compilé en `-O2` (les aides ne sont plus
  `optnone`, l'inlining redevient possible). Gains mesurés et
  limites : `docs/milestones/1.2.md` et `benches/RESULTATS.md`.
  Fuites résiduelles documentées (littéraux de tableaux côté IR,
  résidu de `std.text.slice`, temporaires de corps de boucle
  communs aux deux backends) : hors périmètre, consignées au
  rapport de jalon.

## FFI 1.3 niveau A — implémenté (OD-097)

- **Types** : `CString` est un type de base du prélude (nom
  `CString`, mangling `cstr`), réservé aux signatures extern et aux
  deux builtins de conversion. Les `extern type` et `extern struct`
  réutilisent le genre USER de la table internée, distingués par les
  drapeaux `is_opaque` / `is_extern_struct` de `TomTypeInfo` (le
  resolver les enregistre dans l'espace de noms de types partagé,
  phase A comme les struct). Le parser produit un nœud
  `TOM_N_EXTERN_TYPE` et réutilise `TOM_N_TYPE_DECL` (drapeau de nœud
  `is_extern_struct`) ; formes fautives : TOM-PARSE-013.
- **Représentation IR des FFI (choix figé)** : l'IR reste exprimé en
  **types TOM** — aucune forme d'instruction nouvelle. Les
  déclarations de types gagnent deux formes : `type @<mangle> =
  opaque` et `type @<mangle> = extern struct { champ: Type, … }`
  (même syntaxe de champs qu'un struct). Les en-têtes `extern def
  @nom(params) -> R` portent la signature TOM complète. La valeur
  d'un opaque et celle d'un `extern struct` sont des pointeurs ;
  `make.struct`, `get.field`, `set.field`, `retain`/`release` et
  `eq` gardent leurs formes et sont interprétés selon la
  déclaration du type. **Chaque backend dérive le prototype C** de
  la signature TOM (FFI-D) : le backend C11 à l'émission de l'appel,
  le backend LLVM depuis le registre des extern de l'en-tête IR
  (`declare_header_externs` conserve params et retour TOM) — c'est
  là que vivent l'expansion `Array`/`String` en deux arguments
  (`tom_ffi_arr_data`/`tom_arr_len`, `tom_ffi_str_data`/
  `tom_b_byte_len`) et le marshalling `Option[opaque]`
  (sélection pointeur/NULL en paramètre, reconstruction
  `{ i8, ptr }` en retour).
- **Backend C11** : opaque = le nom TOM lui-même
  (`typedef struct tom_opaque_Nom *Nom`) ; `extern struct` = pointeur
  sur la struct C miroir `tom_mirror_<mangle>` (champ imbriqué par
  valeur dans le miroir) ; retain/release = compteur de l'en-tête de
  boîte (`tom_ffi_retain`/`tom_ffi_free`).
- **Backend LLVM** : opaque et `extern struct` valent `ptr` ; le
  type nommé `%ty.<mangle>` d'un `extern struct` est le **miroir**
  (disposition des champs, champ imbriqué = type miroir nommé par
  valeur) et ne sert qu'aux GEP et au calcul de taille (patron GEP
  sur pointeur nul → `tom_ffi_alloc`). Retain/release d'une boîte =
  `tom_ffi_retain`/`tom_ffi_free` sur le pointeur valeur.
- **Lecture d'un champ imbriqué** (`p.inner`) : les deux backends
  matérialisent une **boîte copie** du champ (instantané) ; l'accès
  chaîné `p.inner.x` passe par le chemin d'lvalue direct et écrit
  dans la boîte parente. Conséquence assumée : écrire dans une copie
  extraite (`let i = p.inner; i.x = …`) ne se répercute pas dans le
  parent — cohérent avec la lecture, à documenter côté utilisateur.
- **Runtime** : aides boîte publiques figées (spec/ffi.md FFI-E-09) :
  `void *tom_ffi_alloc(int64_t size)`, `void tom_ffi_free(void
  *ptr)`, `void *tom_ffi_retain(void *ptr)` ; en-tête `tom_ffi_hdr`
  (compteur `size_t` uni à `max_align_t`) immédiatement avant les
  données. Aides de marshalling : `tom_ffi_arr_data`,
  `tom_ffi_str_data`, `tom_b_cstr_to_string`, `tom_b_str_as_cstr`,
  `tom_ffi_abi_version()` (rend 1, FFI-B-04).
- **PGO** : aucune interaction — les appels extern sont impurs et
  opaques pour l'analyse d'intervalles ; un programme FFI niveau A
  produit le même exécutable avec et sans `--no-pgo` (vérifié sur
  le corpus FFI).

## FFI 1.3 niveau B — implémenté (OD-097, modes de propriété)

- **AST et parser** : le mode est un champ `ffi_mode` (`TomFfiMode`)
  du nœud `TOM_N_PARAM`, renseigné par le seul parseur des
  déclarations `extern def` (préfixe contextuel : `mut` mot-clé,
  `owned`/`out` identifiants reconnus comme modes uniquement devant
  un autre identifiant — `def f(owned: Int)` garde un paramètre
  nommé `owned`). Partout ailleurs (paramètre de `def`, de trait,
  de zêta ou de lambda, champ, type de retour), un préfixe de mode
  est refusé par **TOM-PARSE-013**. Le dump d'AST et `tomc fmt`
  réémettent le préfixe.
- **Typage** : la matrice mode × type de spec/ffi.md §6.5 est
  vérifiée dans la passe des signatures `extern` (**TOM-TYPE-031**,
  seulement pour les types par ailleurs admis — sinon
  TOM-TYPE-023 porte le refus) ; la forme des arguments `out` est
  vérifiée au site d'appel dans `named_call` : le nom d'une
  variable locale `let mut` (symbole `TOM_SYM_LOCAL` mutable),
  sinon **TOM-TYPE-032**. Aucun contrôle d'usage après transfert
  `owned` (obligation documentée, spec/ffi.md §8.3).
- **IR** : l'en-tête `extern def @nom(...)` porte le mode en
  préfixe de chaque type de paramètre (`mut Array[Int]`,
  `out Int`). Les appels `extern` ont un chemin dédié
  (`ir_extern_call`) : `detach` de l'emplacement avant un prêt
  `mut` de tableau, argument `out` = jeton d'emplacement `%sN`,
  boîte fraîche `make.struct @Type()` rangée dans l'emplacement
  pour un `out` d'`extern struct` (spec/ir.md §4 et §5).
- **Backend C11** : prototypes dérivés ajustés par mode — emprunt
  lecture `const` (y compris `const Nom *` pour les `extern
  struct`, résolution de la note de FFI-F-02), `mut` non const,
  `out` = adresse de la variable (`&v_…`), sauf `Option[opaque]`
  qui transite par un temporaire pointeur nu répercuté après
  l'appel. `mut` sur `Array[T]` : `tom_arr_detach` sur la variable
  (argument identifiant) ou sur le temporaire (argument exprimé)
  avant l'appel. `owned` sur `extern struct` : aucun code
  supplémentaire — la discipline existante ne relâche jamais les
  arguments d'un appel `extern`, la référence du temporaire est
  transférée à C.
- **Backend LLVM** : le registre des extern de l'en-tête IR
  conserve les modes (`g_ext_modes`) ; le prototype dérivé d'un
  `out` est un `ptr` unique, l'argument est l'alloca de
  l'emplacement (pour `Option[opaque]` : alloca pointeur
  temporaire + reconstruction de la valeur `Option` après
  l'appel, miroir du C11). La constance n'a pas d'expression sur
  les pointeurs opaques LLVM.
- **Runtime** : `tom_ffi_alloc`, `tom_ffi_free` et
  `tom_ffi_retain` sont désormais des symboles **publics** (non
  `static`) de `runtime/tom_runtime.h` : une unité de traduction C
  séparée peut les déclarer et les appeler (preuve : le test
  `owned_struct`, dont le `helper.c` libère la boîte reçue par
  `tom_ffi_free` déclarée chez lui). Le runtime reste inclus une
  seule fois par programme produit — aucune définition dupliquée.

## FFI 1.3 niveau C — implémenté (OD-097, callbacks et exports)

- **Typage** : un paramètre `extern def` de type `fn(P…) -> R` est
  un callback si P et R sont des types FFI du §7.1 (scalaires,
  `Unit`, opaques) ; tout autre type dans la signature du callback
  est refusé par **TOM-TYPE-030** (un type par ailleurs non
  échangeable dans la signature `extern` reste TOM-TYPE-023). Au
  site d'appel (bloc `unsafe:`), l'argument d'un paramètre callback
  doit être le nom d'une `def` de niveau fichier de signature
  exactement égale (types FFI) ou une lambda **sans capture** ;
  lambda avec captures, signature incompatible ou autre forme :
  **TOM-TYPE-033**. Un `export def` n'est admis que dans le module
  principal ; sa signature suit les règles FFI des `extern def`
  (modes compris) : toute non-conformité est **TOM-TYPE-034**,
  sauf un mode incompatible avec un type par ailleurs admis, qui
  reste **TOM-TYPE-031** (la matrice des modes est partagée avec
  les `extern`). `export def main` est refusé par TOM-TYPE-034
  (FFI-G-12). Un `export def` est aussi une `def` ordinaire :
  **appelable depuis TOM** en plus d'être exporté (décision
  consignée, la spec ne le précisait pas). Point de langage à
  connaître : les paramètres TOM sont immuables — un paramètre
  `out` scalaire d'un export ne peut pas être réaffecté par le
  corps (sa valeur finale est sa valeur d'entrée) ; le cas utile
  de `out` est l'`extern struct`, dont le corps écrit les champs
  à travers un alias local (`let mut q = p`), la boîte étant
  partagée.
- **Callbacks, backend C11** : les fonctions TOM générées ne sont
  pas directement des pointeurs C du type du callback (une `def`
  est `static` et rend `tom_unit` pour `Unit` ; une lambda générée
  prend un paramètre d'environnement `void *` en tête). Pour
  chaque cible utilisée comme callback, le backend émet un
  **trampoline** `tom_cb_…` : fonction C ordinaire, sans
  environnement, de signature exactement celle du callback, qui
  appelle la `def` interne, ou la lambda interne avec un
  environnement `NULL` (sans capture, vérifié par TOM-TYPE-033).
  Le pointeur transmis à C est celui du trampoline, stable pendant
  toute l'exécution (FFI-G-03). Symétriquement, un callback **reçu**
  par un `export def` devient une fermeture TOM dont la fonction
  est un **adaptateur d'entrée** `tom_cbin_<mangle du type>` et
  l'environnement le pointeur C lui-même.
- **Callbacks, backend LLVM** : l'IR ne change pas (l'argument
  reste la fermeture produite par l'instruction `closure`). Le
  backend suit, par fonction, le registre de chaque fermeture et
  sa cible ; au site d'appel `extern`, l'argument transmis est le
  pointeur du trampoline `@tom_cb_<cible>`, qui appelle
  l'adaptateur de fermeture `@tom_clo_<cible>` avec un
  environnement nul. Les adaptateurs d'entrée des exports sont
  `@tom_cbin_<k>` (un par type fonction distinct, dans l'ordre de
  première rencontre).
- **Exports** : l'IR porte une ligne d'en-tête par export du
  module principal, `export def @<nom exact> = @<nom interne
  manglé>(<types, modes>) -> <R>` (spec/ir.md) ; chaque backend
  émet une **fonction enveloppe** de nom C exactement le nom TOM
  qui convertit les arguments (Array/String : copie dans une
  allocation TOM fraîche par `tom_ffi_arr_from` /
  `tom_ffi_str_from`, la fonction TOM consomme la référence ;
  `extern struct` emprunté : `tom_ffi_retain`, équilibrant la
  libération du paramètre par l'appelé ; `owned` : transfert sans
  retenue ; `Option[opaque]` : pointeur ou NULL ; callback :
  fermeture sur l'adaptateur d'entrée), appelle la fonction
  interne, répercute les modes `mut` (recopie des octets vers le
  tampon C, puis libération de la retenue) et `out` (valeur finale
  du paramètre écrite à l'adresse ; pour un `extern struct`,
  boîte fraîche allouée si l'adresse contient NULL), et convertit
  le retour. En C11, les enveloppes sont émises avec le programme
  (elles existent aussi dans un exécutable ordinaire) ; en mode
  `--shared`, aucun `main` C n'est émis.
- **Pilote** : `--header <chemin>` écrit l'en-tête des exports
  dès que le programme compile : garde d'inclusion dérivée du nom
  de fichier, `#define TOM_FFI_ABI_VERSION 1` précédé d'une garde
  qui rejette (`#error`) une version majeure différente déjà
  définie, typedefs des opaques et des structures miroirs
  référencés par les signatures, prototypes dérivés complets
  (expansions Array/String et modes compris, paramètres nommés
  `p0`, `p0_len`, …), déclarations de `tom_ffi_alloc`,
  `tom_ffi_free`, `tom_ffi_retain` et `tom_ffi_abi_version`. Il ne
  requiert que `<stdbool.h>`, `<stddef.h>`, `<stdint.h>`.
  `--shared` lève l'exigence d'un `main` (un `main` présent reste
  une fonction interne, jamais exporté) ; backend C11 : le code
  produit est compilé par `cc -shared -fPIC` ; backend LLVM : le
  bitcode du runtime et du programme est produit avec `-fPIC`,
  lié par `llvm-link-18`, puis assemblé par `clang-18 -shared`.
  Aucun script de version ni `-fvisibility=hidden` : les symboles
  TOM internes restent visibles dans la bibliothèque (la spec ne
  l'interdit pas) ; seuls les exports et les aides publiques du
  runtime sont le contrat. `tom_ffi_abi_version` est un symbole
  public non statique du runtime pour être résoluble dans la
  bibliothèque partagée. `--header` et `--shared` sont refusés
  (code d'usage 2) hors `build` ; `--shared` est incompatible
  avec `--manifest`.

## Écosystème 1.5, volet Optimizer — implémenté (OD-099)

- **Couche TOM Optimizer** (`spec/optimizer.md`) : transformations
  sur la TOM-IR en fin de passe 5 (`compiler/ir/optimizer.c`),
  appliquées une seule fois après l'émission, avant la
  sérialisation (`tomc ir`) et le backend LLVM. Le PGO de la 1.2
  est la première analyse de cette couche (situé, non modifié).
  Le backend C11 consomme toujours l'AST typée (OD-077) : la
  parité est comportementale.
- **Pliage de constantes gardé** (OPT-F) : deux opérandes `const`
  ⇒ constante résultat (`cmp`/`eq`/`not` compris, `cbr` constant
  ⇒ `br`). L'arithmétique entière vérifiée n'est pliée que si
  l'opération ne peut pas échouer, jugée en arithmétique élargie
  exacte (`__int128`) : débordement, diviseur nul, `INT64_MIN/-1`
  et négation de `INT64_MIN` laissent l'instruction intacte et
  l'erreur TOM-RUN-001/002 est levée à l'exécution. Formes
  natives et flottants : pliage libre (Float réémis en `%a`,
  aller-retour exact).
- **Code mort** (OPT-D) : blocs inaccessibles depuis `entry`
  supprimés ; instructions à résultat inutilisé supprimées pour
  la seule liste blanche sans effet de bord et non fautive
  (`const`, `load`, natif, flottant, `cmp`/`eq`/`not`,
  `get.tag`/`get.field`). Arithmétique vérifiée, `get.index`,
  appels, `retain`/`release`, `make.*`, `store` et
  `check.contract` ne sont jamais éliminés.
- **`--no-opt`** (build, run, ir) désactive la couche : IR
  strictement identique à la 1.4.0. Validation : corpus
  différentiel `tests/optimizer/` (13 cas × 3 configurations,
  + configuration croisée `--no-opt --no-pgo` pour les cas PGO),
  branché dans `make test` et la section 8 de la conformité.
  tomc-sh n'implémente pas l'Optimizer (parité comportementale).

## Écosystème 1.5, volet Stdlib — implémenté (OD-100)

Spécification : `spec/stdlib-api.toml` ([prelude_1_5] et
[stdlib_1_5]), décision OD-100 ; rapport :
`docs/milestones/1.5.md`.

- **Primitives [prelude_1_5]** : onze fonctions libm pures (`exp`,
  `tan`, `asin`, `acos`, `atan`, `atan2`, `hypot`, `floor`, `ceil`,
  `trunc`, `round` — primitives car non dérivables proprement en
  TOM : domaine IEEE complet, pas de double arrondi) et
  `realtime_ns` (impure, CLOCK_REALTIME). Câblage complet :
  prélude, runtime, backends C11 et LLVM, et TOM-SH
  (identifiants 49–60, `spec/selfhost.md` §2.5) — point fixe
  d'auto-hébergement maintenu.
- **Modules en TOM** : `std.math` (nouveau : constantes en
  fonctions, `log10`/`log2` dérivés, `clamp`, `gcd`/`lcm`,
  classification des flottants), `std.encoding` (nouveau :
  hexadécimal et base64 RFC 4648 sur `Array[UInt]`, erreurs en
  valeur `None`), `std.time` étendu (horloge murale `WallTime`,
  temps civil UTC `to_civil`/`from_civil`, `format_iso`,
  `format_duration` — UTC seulement). `std.collections` audité
  sain et couvert par un corpus dédié. `std.regex`, `std.process`
  et `std.env` reportés par OD-100 (points 8 à 10, raisons
  consignées).
- **Tests** : corpus `tests/stdlib/` étendu à 7 modules (74 PASS,
  deux backends) ; section 9 de la conformité.

## Écosystème 1.5, volet Conformance — implémenté

- **Matrice de couverture** `docs/conformance/matrice-contrats-zeta.md` :
  174 règles normatives des deux piliers (contrats :
  `spec/contracts.toml` ; zêtas : `spec/zeta.md` et D-01 à D-12),
  chacune avec son statut (145 COUVERT, 22 PARTIEL, 7 TROU nommés)
  et ses cas. Corpus étendus : contrats C043–C054, compilateur
  K156–K165 et X139–X141, harnais zêta étendu.
- **Contrôle mécanique** `scripts/check_matrice_conformance.py`
  (section 10 de la conformité) : cohérence matrice ↔ disque dans
  les deux sens. Trois écarts spec/compilateur consignés, non
  corrigés en silence : EC-1 (R4 et division/modulo), EC-2
  (marquage de débordement §6.3), EC-3 (code TOM-TYPE-028) — voir
  `docs/milestones/1.5.md`.

## Correctif 1.5.1 — conformité du prouveur (OD-101)

- **EC-2 (R2, §6.3)** : garde de marquage dans `prove_expr`
  (`compiler/verifier/verifier.c`) — si un côté d'une comparaison
  contient une sous-expression dont une borne d'intervalle sort de
  la plage `Int` (ou dont une variable porte le marqueur de
  débordement), R2 s'abstient entièrement (ni décision directe ni
  décision par intervalles de la différence) et la main passe à
  R4, inchangé. Arbitrage OD-101 : le marquage est absolu,
  l'annulation symbolique est refusée.
- **EC-1 (R4, §6.8)** : le contexte de preuve (`PCtx`) porte
  l'intervalle compositionnel de l'expression de retour ; `result`
  est résolu par cet intervalle dans `comp_interval`, ce qui rend
  la division et le modulo prouvables via `result` comme la spec
  le décide. Sorties par `?` et implicites : aucun intervalle
  (§6.5), inchangé.
- **EC-3 (typecheck, zeta.md §3)** : branches TOM-TYPE-028 pour
  une valeur Zeta en argument d'appel (fonction ordinaire ou
  builtin), en champ de struct et en affectation, au même patron
  que les branches historiques (retour, `let mut`, tableau).
- Matrice après correctif : 148 COUVERT, 20 PARTIEL, 6 TROU ;
  cas ajoutés : contrats C055–C059, compilateur K166–K169 ;
  seul cas existant modifié : C031 (crédit R2 → R4, statut
  PROVED inchangé). Voir `docs/milestones/1.5.1.md`.

## Correctif 1.5.2 — backend C11 : types génériques abstraits

- **Discipline d'émission** (`compiler/backend_c11/codegen.c`) :
  un type contenant un paramètre de type est une spécialisation
  abstraite et n'est jamais émis ; trois sites la violaient et
  produisaient un C invalide (TOM-BUILD-001) pour des programmes
  légaux qu' LLVM compilait : les callbacks d'éléments de tableau
  `tom_arr_retain/release_<élément>` d'`emit_helpers` (prototypes
  et définitions) et les typedefs des branches OPTION/RESULT/FUNC
  d'`emit_type_rec`. Gardes `type_has_param` ajoutés aux trois
  sites, comme les appliquaient déjà les typedefs de types
  utilisateur, les helpers composites, les aides d'égalité et
  `collect_op_specs`. Déclencheur type : une struct générique à
  champ `Array` (`Groupe[K, T]` de TOM Flow) manipulée depuis un
  corps générique.
- **Défaut voisin** : l'expression d'accès à l'élément de l'aide
  d'égalité d'un tableau, formée dans un tampon de 64 octets,
  était tronquée pour les noms C de types longs (les noms C sont
  de longueur non bornée) ; construction dynamique (`Str`).
- Cas ajoutés : modules M012/M013 (reprises des sondes TOM Flow
  s-d9c et s-d9d-v2), compilateur X142–X147, parité P24. Voir
  `docs/milestones/1.5.2.md`.

## Bibliothèque standard 1.6 — TOM Flow, `std.flow` livré

Spécification : `spec/stdlib-api.toml` ([stdlib_flow]), cahier des
charges TOM Flow 0.1/0.2 et arbitrages D1–D10 de Thomas ; rapport :
`docs/milestones/1.6.0.md`. Aucun changement du compilateur ni
d'aucune règle du langage : seule la bibliothèque livrée
s'enrichit d'un module écrit en TOM (`stdlib/flow.tom`, embarqué
dans tomc comme les modules 0.5/1.4/1.5, importable par
`import std.flow`, noms publics qualifiés par `flow.`).

- **Core (étape 0.3)** : sélections et transformations — `where`
  (délègue à `filter_array` du prélude), `map` (délègue à
  `map_array`), `first`, `last`, `each` ; tri par clé — trait
  `Ordre` défini par le module (implémentations `Int`, `Float`,
  `String` fournies par le module, DR-13) et `sort_by` (tri
  croissant, stable) ; rendu texte `render` (D10, texte seulement) ;
  statistiques `sum_int`, `sum_float`, `mean` ; passerelles de
  données — erreur unifiée `DataError` (D8 : variants `Fichier` et
  `Json` portant l'erreur d'origine elle-même et le chemin) et
  `read_json`/`write_json` sur `std.fs` et `std.json`. Règles :
  immutabilité stricte (D4, aucune variante mutante), un seul nom
  par opération (D5), erreurs en valeurs (`Option`/`Result`).
  Contrats de `where`/`map`/`sort_by` en RUNTIME_CHECKED.
- **Regroupement (étape 0.4)** : struct générique `Groupe[K, T]`
  (D9, champs `cle` et `elements`), trait `Egalite` (implémentations
  `Int` et `String` fournies par le module), `group_by` (groupes
  dans l'ordre de première apparition de leur clé, éléments dans
  l'ordre d'origine, partition de l'entrée) et `count_by`.
  `count_by` rend des `Groupe[K, Int]` : lecture retenue — chaque
  groupe regroupe les **positions** (indices dans l'entrée) des
  éléments de sa clé ; l'effectif d'une clé est
  `array_len(elements)`, égal par construction à la taille du
  groupe `group_by` correspondant. Cette lecture, forcée par la
  signature figée, reste à faire ratifier par Thomas.
- **Tests** : corpus `tests/stdlib/flow` (12 cas F01–F12, 24/24
  sur les deux backends, branché dans `make test` par le harnais
  stdlib). Le cas F13 (type clé utilisateur à égalité définie,
  égalité lâche sur un seul champ) est conservé **hors corpus**
  dans `tests/stdlib/flow/hors-corpus-od078/` : il passe sur le
  backend C11 mais le backend LLVM le refuse (TOM-BUILD-004,
  frontière préexistante OD-078 sur les structs génériques à
  argument de type struct, inchangée en 1.5.2) ; il rejoindra le
  corpus à la levée d'OD-078, qui relève d'un chantier compilateur.
- Reportés (décisions D5/D6/D7) : `drop`, `min_opt`/`max_opt`,
  `grab` (nom réservé). Comme les autres modules `std.*`,
  `std.flow` reste hors TOM-SH.

## Backend natif 2.0 — implémenté (chantier TOM 2.0)

- **Troisième backend** (`compiler/backend_native/nativegen.c`) :
  `--backend native` émet de l'assembleur x86-64 (syntaxe GAS)
  depuis le **même module TOM-IR** que le backend LLVM
  (`tom_ir_build`, après PGO et TOM Optimizer — pas de septième
  passe), puis assemble et lie par les outils système (`cc`
  pilote as/ld) avec le runtime C compilé en objet (même parade
  que LLVM : `-Dstatic= -Dinline=`). Le générateur x86-64 historique
  vise Linux x86-64 ; Windows reste servi par le chemin C11 + mingw. Le langage ne
  change pas (TOM 1.6) : seule la chaîne de production gagne une
  voie indépendante de tout compilateur C tiers pour l'émission.
- **Socle macOS arm64 (J3)** : `nativegen_arm64.c` consomme la même IR et
  émet du Mach-O AArch64 pour les fonctions Int, jusqu'à huit paramètres,
  les emplacements Int/Bool, les appels directs, l'arithmétique vérifiée ou
  prouvée PGO, les comparaisons et les branchements. Les agrégats, chaînes,
  flottants, FFI, fermetures et comptages de références sont refusés par
  TOM-BUILD-006 en attendant J4-J5 ; le générateur x86-64 est inchangé.
- **Surface CLI** : `--backend native` (build et run),
  `--emit-asm <fichier.s>` (build seulement), manifeste de build
  supporté (`c_sha256` = empreinte de l'assembleur produit,
  commande normalisée) ; `--zeta-trace` et `--shared` refusés
  explicitement avec ce backend ; tout refus de forme ou échec
  d'outillage est **TOM-BUILD-006** (spec/diagnostics.toml), code
  de sortie 3 — jamais de silence.
- **Couverture x86-64** : langage complet — scalaires, tableaux et
  chaînes, structs, enums, Option/Result en valeur, génériques
  (dont imbriqués : le natif couvre X146, que LLVM refuse encore,
  frontière OD-078), fermetures et callbacks, bibliothèque
  standard, FFI System V complète (classification par
  huit-octets, sret, marshalling, exports). Reconnaissance du
  patron d'accumulation `array_push` (émission
  `tom_arr_push_owned`, avec l'extension « champ de struct » que
  C11 pratique aussi) et comptabilité des références des
  constructeurs `make.struct`/`make.variant`/`make.array`
  (pré-passe : copies, retain du résultat, release des opérandes
  consommées — l'ordre du backend C11).
- **Correctif LLVM associé** : la même comptabilité des
  constructeurs est portée au backend LLVM, qui omettait aussi
  la libération des opérandes (fuite mesurée à ~1 538 Mio sur la
  sonde d'auto-compilation ; ~11 Mio après correction, comme le
  natif corrigé). Le backend C11, qui appliquait déjà la
  discipline, n'est pas modifié.
- **Portes (intégration au kit, 2026-12-21)** : `make test`
  complet vert ; corpus figé de 186 programmes — natif 186/186
  identiques, C11 186/186, LLVM 185/186 (refus connu X146) ;
  fuzzing différentiel étendu au natif (`TOM_FUZZ_BACKEND`) :
  300 programmes, 0 échec ; **point fixe natif** : tomc compilé
  par le backend natif se recompile lui-même, stageN2.c ≡
  stageN3.c ≡ stage2.c (même sha256 que la voie C11) ; point
  fixe C11 maintenu ; déterminisme de l'assembleur et des
  binaires vérifié. Rapport de jalon : `docs/milestones/2.0.0.md`.
- **Allocation assumée naïve** : une case de pile de 8 octets
  par valeur IR, aucun registre conservé entre instructions —
  l'objectif de 2.0 est l'indépendance de la chaîne, pas la
  vitesse du code produit (aucun gain annoncé sans banc dédié).
  Émission ELF directe : hors périmètre (étape 4 du plan, non
  lancée).

## Limites annoncées (0.3 et 0.4)

- **1.0 / tomc-sh** : périmètre TOM-SH seulement (voir ci-dessus) —
  le langage complet (génériques, traits, lambdas, FFI, stdlib
  `std.*`, backend LLVM, prouveur) reste l'affaire du bootstrap C,
  qui demeure le compilateur de référence. L'identité des
  **binaires** stage1/stage2 n'est pas retenue comme critère (deux
  émetteurs C distincts : bootstrap AST et tomc-sh) ; le critère
  prouvé est l'identité des **sorties** et le point fixe
  stage2.c ≡ stage3.c — les binaires stage2 et stage3 sont donc
  identiques dès que le C l'est (OD-080). Le lexer de tomc-sh
  n'émet pas TOM-LEX-003 (entrée déjà validée UTF-8, admis par
  `spec/selfhost.md`) ; le parser rattache PARSE-004/006 à
  PARSE-001 ; positions des nœuds composés = premier jeton.
- Message TOM-PARSE-004 pour `require` / `ensure` (singulier) : « non
  supporté en 0.3 » — libellé conservé tel quel en 0.4 (trop de
  snapshots en dépendent) ; c'est une limite connue, consignée dans
  `docs/milestones/0.4.md`.
- Prouveur : la mutation R3(c) (masquage par `let` ignoré) n'est pas
  détectée par le corpus de pièges, mais le masquage est sain par
  construction (clés de variables = identifiants de symboles) ;
  R3(e) n'a pas de cible (aucun fait extrait des motifs de `match`).
- Non testé sous Windows ; `tomc` reste POSIX.
- Backend LLVM macOS validé sur Apple Silicon (macOS 27.2, LLVM 18.1.8)
  uniquement ; Mac Intel non validé. Le backend `--backend native` reste
  limité à Linux x86-64.
- **ZÊTA v1** : un paramètre d'entrée par zêta ; pas de zêtas
  génériques ; effets `State`/`Database`/`Network` déclaratifs
  seulement ; trace sur le backend C11 seulement ; graphe limité à
  l'unité d'entrée ; tomc-sh ne couvre pas ZÊTA.

- Pas de ramasse-miettes : la mémoire des chaînes produites par `to_string` est rendue à la fin du programme (OD-010). Un détecteur de fuites la signale ; c'est attendu.
- Limites exactes du comptage de références (0.3, voir « Comptage de références et copie à l'écriture ») : les temporaires ne sont jamais libérés ; le `return` anticipé de `?` ne libère pas les variables nommées ; `break` / `continue` sautent les releases de fin d'itération ; `ASAN_OPTIONS=detect_leaks=0` est conservé. Cap de 1024 spécialisations génériques par programme.
- Récursion par valeur via `Option` / `Result` (ex. `enum E: A(Option[E])`) acceptée au typage mais C produit incompilable (taille infinie) — hors périmètre du codegen 0.3.
- Chaque `stdout_write` dont le Result est ignoré produit l'avertissement `TOM-TYPE-007`, comme ratifié ; un `match` sur ce Result le fait disparaître.
- Une récursion trop profonde produit TOM-RUN-007 (code 101) sur les systèmes POSIX ; ailleurs, le comportement dépend de la plateforme.
- Un seul fichier source ; `pub` est accepté sans effet (pas de modules). *(historique 0.1 — les modules existent depuis la 0.5)*
- Pas de backend LLVM (`TOM-BUILD-002`). *(historique 0.1 — le backend LLVM existe depuis la 0.6, OD-078)*
