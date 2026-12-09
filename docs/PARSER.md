# Parser TOM 0.3 — implémentation C11

Jalon T2b, étendu au jalon 0.3 (DR-02, DR-06, OD-007, OD-033, OD-034),
puis au jalon 0.5 (DR-07, DR-02 partie 2, DR-13 ; OD-070 à OD-072).
Référence : `spec/grammar.ebnf` (révision 0.5), `spec/operators.toml`
(OD-003, ratifié), `spec/diagnostics.toml`.

## Nouveautés 0.5

- **Imports** (DR-07, OD-070) : `TOM_N_IMPORT`, `name` = chemin pointé
  complet (`std.text`, tranche du source du premier au dernier
  segment). Les imports ne sont admis qu'en tête de programme, avant
  toute autre déclaration ; après une déclaration : TOM-PARSE-010
  (l'import fautif est sauté, le reste du programme est conservé).
  Dump : `(import std.text @1:1)`.
- **Traits** (OD-072) : `TOM_N_TRAIT` (`name`, `is_pub`, `list` =
  signatures `TOM_N_FUNC` avec `is_abstract`, sans corps ni `:` final ;
  `pure def` admis en signature). Un trait sans signature est
  TOM-PARSE-008, signalé sur le premier token suivant le bloc attendu
  (le lexer n'émet pas d'INDENT pour un bloc vide). Dump : les
  signatures ont la forme `(def …)` sans section `(body …)`.
- **Implémentations** (OD-072) : `TOM_N_IMPL` (`name` = trait,
  `mod`/`mod_len` = module du trait si qualifié, `a` = TYPE cible,
  `list` = définitions `TOM_N_FUNC`, `list3` = paramètres de type de
  l'impl). Dump : `(impl[T] texte.Affichable for Point @… …)`.
- **Bornes de trait** : `type_params` admet `[T: Trait]` et
  `[T: module.Trait]` ; le nom du trait est rangé dans
  `name2`/`name2_len` du `TOM_N_TYPE_PARAM`, le qualifiant dans
  `mod`/`mod_len`. Dump : `[T: texte.Affichable]`.
- **Types** : type qualifié `module.Type` (`mod`/`mod_len` du nœud
  `TOM_N_TYPE`) ; type fonction `fn(P, ...) -> R` (nœud `TYPE` de nom
  `fn`, `list` = paramètres, `a` = retour ; dump `fn(Int) -> Int`) ;
  `Self` est accepté comme nom de type (validation contextuelle au
  typage, TOM-TYPE-006 hors signature/implémentation).
- **Lambdas** (OD-071) : `TOM_N_LAMBDA` (`list` = `PARAM` — `a` NULL
  sans annotation —, `a` = expression corps). Formes `x => e`,
  `(x, y) => e`, `() => e`, paramètres annotés admis. La parenthèse
  ouvrante est tranchée par anticipation jusqu'à la parenthèse
  fermante assortie : si le jeton suivant est `FATARROW`, c'est une
  lambda et son contenu doit être une liste de paramètres
  (identifiants éventuellement annotés), sinon TOM-PARSE-001
  (cas P166 : `(x + 1) => x`). Le corps est une expression ordinaire :
  en argument d'appel, il s'arrête à la virgule (cas P169).
- **Appels génériques qualifiés** : le callee d'un appel générique
  peut être un identifiant simple ou un nom qualifié `alias.nom`
  (nœud `MEMBER` dont la base est un identifiant simple) ; les
  arguments de type sont dans `list3` du `CALL` (cas P167). Toute
  autre expression (parenthésée, indexée…) reste TOM-PARSE-001.
- **`fn` / `Self` en tête de fichier** : ne commencent pas une
  déclaration — TOM-PARSE-001 (le cas P108, qui attendait
  TOM-PARSE-004 pour `fn` mot réservé, a été mis à jour en 0.5).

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
- **AST** (`compiler/parser/parser.h`) : 36 types de nœuds. Chaque nœud porte un identifiant unique et la position de son premier à son dernier token. Les parenthèses sont conservées dans un compteur `parens`, ce qui distingue `(x)` de `x` (D04 §3 : syntaxe utilisateur conservée). Un troisième champ liste (`list3`) porte les paramètres de type (fonctions, déclarations de types) et les arguments de type des appels génériques.
- **Affichage** : S-expression stable, utilisée par les tests de non-régression (snapshots).
- **Reprise après erreur** : au plus une erreur par instruction ; l'analyse reprend à la ligne suivante, en sautant le bloc ouvert par la ligne fautive. Les fonctions valides qui suivent sont conservées dans l'AST.
- Les tokens `ERROR` du lexer ne produisent aucun diagnostic supplémentaire.

## Nouveautés 0.3

### Déclarations de types (DR-02)

`enum Nom:` / `struct Nom:` au niveau fichier, dans la liste du `PROGRAM`
aux côtés des fonctions. Nœud `TOM_N_TYPE_DECL` (`is_enum` distingue
enum et struct, `is_pub` pour `pub`, `list` = variants ou champs,
`list3` = paramètres de type) ; `TOM_N_VARIANT` (nom, `has_args`,
`list` = types de charge) ; `TOM_N_FIELD` (nom, `a` = type) ;
`TOM_N_TYPE_PARAM` (nom). Dump :

```
(enum Coup @1:1
  (variant Prendre(Int) @2:5)
  (variant Abandonner @3:5))
(struct Pile [T] @1:1
  (field vals : Array[T] @2:5))
```

Bloc vide, variant ou champ mal formé, paramètres de type mal formés :
TOM-PARSE-008 (une seule erreur par déclaration, reprise au DEDENT du
bloc, les déclarations suivantes sont conservées).

### Génériques (OD-007, OD-033)

`def f[T](x: T) -> T:` : paramètres de type dans `list3` de la fonction
(dump `(def identite[T] @1:1 ...)`). Appel générique `f[Int](x)` : les
arguments de type sont dans `list3` du nœud `TOM_N_CALL` (dump
`(call (ident f @..) [Int] (int 42 @..) @..)`).

**Désambiguïsation générique / indexation.** Quand le parser rencontre
`[` après une expression, il tente une anticipation pure (lookahead,
sans diagnostic ni consommation) : si le segment s'analyse comme
`[` type_expr { `,` type_expr } `]` immédiatement suivi de `(`,
c'est un appel générique ; sinon, c'est une indexation. Conséquences :
`f[Int]` sans `(` reste une indexation (le typage refusera) ;
`a[i]` reste une indexation ; `f[Int](x)` est un appel générique.
Un appel générique sur autre chose qu'un identifiant simple (membre,
index, expression parenthésée) est refusé : TOM-PARSE-001.

### Littéraux de tableau (OD-034, DR-06)

`[1, 2, 3]` et `[]` en position primaire : nœud `TOM_N_ARRAY_LIT`
(`list` = éléments, vide autorisé), dump `(array (int 1 @..) ... @..)`.
Un `[` après une expression reste une indexation.

### Motifs étendus (DR-02, OD-064)

L'arbre de motifs vit dans `arm->b` : `TOM_N_PAT_VARIANT` (nom,
`has_args`, `list` = sous-motifs), `TOM_N_PAT_BIND` (nom, `_` = joker),
`TOM_N_PAT_LIT` (littéral entier, flottant, chaîne ou booléen). Un
identifiant minuscule (ou commençant par `_`) nu lie une valeur ; un
identifiant capitalisé désigne un variant (nu, ou avec sous-motifs entre
parenthèses) ; un identifiant minuscule suivi de parenthèses est un
motif invalide : TOM-TYPE-012 (émis par le parser, la forme étant
purement syntaxique). Dump : les motifs simples 0.1 gardent la forme
historique (`(arm Some(x) @..)`, `(arm None @..)`, `(arm _ @..)`) ;
les motifs étendus ont leur propre forme :

```
(arm (pat-variant Point (pat-bind x @..) (pat-bind y @..) @..) @..)
(arm (pat-lit 0 @..) @..)
```

**Compatibilité 0.1 pour les passes aval** : `TOM_N_ARM` conserve
`name`, `has_args` et `a` = la liaison unique quand le motif n'en a
qu'une (par exemple `Some(x)`, `Err(_)`), `NULL` sinon (motifs à
plusieurs liaisons, imbriqués ou littéraux). Le resolver et le
typecheck 0.2 continuent donc de traiter les motifs 0.1 sans
modification ; les liaisons des motifs étendus seront déclarées par le
resolver 0.3, via `arm->b`.

### Cibles d'affectation (OD-029 étendu)

`TOM_N_ASSIGN` accepte comme cible un `IDENT`, un `MEMBER` ou un `INDEX`,
éventuellement chaînés (`a[i].x`, `p.x[0]`), jamais un appel ni `?`, jamais
une expression parenthésée. `%=` est admis comme opérateur
d'affectation (token `TOM_TK_PERCENT_ASSIGN`) ; tout autre postfixe
suivi d'un opérateur d'affectation est TOM-PARSE-002.

## Diagnostics émis

| Code | Cas |
|---|---|
| TOM-PARSE-001 | Syntaxe inattendue : token attendu, instruction au niveau fichier, indentation inattendue, `elif`/`else` orphelin, `mut` sans `let`, appel générique sur autre chose qu'un identifiant simple |
| TOM-PARSE-002 | Cible d'affectation invalide (admis en 0.3 : identifiant, accès membre, indexation, chaînés ; jamais un appel ni `?`) |
| TOM-PARSE-003 | Comparaison chaînée |
| TOM-PARSE-004 | Mot réservé, fonction imbriquée |
| TOM-PARSE-005 | Bloc indenté absent après `:` (bloc sur la même ligne ou bloc vide) |
| TOM-PARSE-006 | Imbrication au-delà de 1 000 niveaux (limite d'implémentation, nouveau code proposé) |
| TOM-PARSE-008 | Déclaration `enum` / `struct` mal formée (sans variant, sans champ, variant ou champ mal formé, paramètres de type mal formés) ; trait sans signature (0.5) |
| TOM-PARSE-010 | `import` après une autre déclaration (0.5, OD-070) |
| TOM-TYPE-012 | Motif minuscule suivi de parenthèses (`prendre(x):`) |

## Vérifications effectuées

| Vérification | Résultat |
|---|---|
| gcc 13 et clang 18, `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror` | aucun avertissement |
| Corpus parser : 64 cas (P001–P022 ACCEPT, P101–P125 et P126–P142, dont `enum`/`struct`, génériques, tableaux et motifs étendus) + corpus du kit | 76 PASS, 0 FAIL |
| Fuzzing lexer (graine 20261209, 3 000 entrées) | 0 échec |
| Fuzzing parser, volet A (graine 20261209, 1 500 entrées) | 0 échec |
| Fuzzing parser, volet B (300 paires, parenthèses minimales/complètes) | 5 échecs connus, tous dus à la réinterprétation 0.3 de `a[i](x)` (appel générique) et au refus TOM-PARSE-001 de `X[T](...)` sur callee non identifiant : l'oracle `scripts/fuzz_parser.py` (générateur 0.2) produit ces formes librement et doit être mis à jour pour la 0.3 (même remarque que `scripts/fuzz_compiler.py`, plan 0.3 §10) |

> **Note (0.3)** : le générateur du volet B ne connaît pas les appels
> génériques ; ses échecs ne signalent pas un bug du parser.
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
4. **`f[T](x)`** est analysé comme un appel générique (arguments de type
   dans `list3` du `CALL`) quand le segment entre crochets s'analyse
   comme une liste de `type_expr` et que `(` suit immédiatement `]` ;
   sinon c'est une indexation (voir « Nouveautés 0.3 »).
5. **`(x) = 1`** est refusé : une cible parenthésée n'est pas un « identifiant » au sens de la grammaire.
6. **Fonctions imbriquées** rejetées par le parser (TOM-PARSE-004) : cela tranche le sous-point resté ouvert d'OD-027.
7. **`elif`/`else` orphelins** : TOM-PARSE-001 et non TOM-PARSE-004 (ce n'est pas une construction future).
8. **Mot réservé comme nom de membre** (`x.self`) : TOM-PARSE-004.
9. **`1.abs()`** est accepté par le parser (membre sur un littéral entier, conforme à la grammaire).
10. **AST partiel** : `tomparse` l'affiche même en cas d'erreur, pour vérifier la reprise.
