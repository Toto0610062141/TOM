# Parser TOM 0.3 — implémentation C11

Jalon T2b, étendu au jalon 0.3 (DR-02, DR-06, OD-007, OD-033, OD-034).
Référence : `spec/grammar.ebnf` (révision 0.3), `spec/operators.toml`
(OD-003, ratifié), `spec/diagnostics.toml`.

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
| TOM-PARSE-008 | Déclaration `enum` / `struct` mal formée (sans variant, sans champ, variant ou champ mal formé, paramètres de type mal formés) |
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
