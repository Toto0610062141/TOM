# TOM — Auto-hébergement 1.0 : périmètre, chaîne d'amorçage, critères

Révision 2026-12-10 (jalon 1.0 ; OD-080, OD-081). Ce document est la
source de vérité du jalon 1.0 : il définit le sous-ensemble
d'auto-hébergement **TOM-SH 1.0**, l'architecture du compilateur écrit
en TOM (`selfhost/`), la chaîne d'amorçage et les critères de preuve.
Il complète `AGENT_MISSION.md` §1 et §5 (jalon 1.0) ; en cas d'écart
assumé avec la mission, il le dit explicitement (voir §6).

## 1. Principe

Le compilateur de référence reste le bootstrap C11 (`compiler/`),
qui couvre tout le langage 0.6. La 1.0 ajoute un second compilateur,
**tomc-sh**, écrit en TOM dans `selfhost/`, qui couvre les six passes
et le backend C11 sur le sous-ensemble TOM-SH 1.0 défini au §2, et qui
**se compile lui-même** : ses propres sources sont écrites dans
TOM-SH 1.0.

L'auto-hébergement est prouvé par la chaîne d'amorçage du §4 et le
critère d'identité du §5, jamais par une affirmation.

## 2. Sous-ensemble TOM-SH 1.0

Un programme est dans TOM-SH 1.0 s'il n'utilise que les constructions
suivantes. Toute construction hors sous-ensemble, rencontrée par
tomc-sh, est refusée par le diagnostic **TOM-BUILD-005** (position et
construction nommées), jamais par un comportement silencieux.

### 2.1 Modules et déclarations

- `import a.b.c` : modules relatifs uniquement (fichier `a/b/c.tom`
  relatif au fichier important, récursivement). Les imports `std.*`
  sont hors sous-ensemble (la bibliothèque standard reste compilée et
  embarquée par le bootstrap).
- Déclarations : `def` (avec `pub`, avec `pure`), `struct`, `enum`.
  Pas de génériques utilisateur (ni paramètres de type, ni appels à
  crochets sur des fonctions/types utilisateur), pas de traits ni
  d'`impl`, pas d'`extern`, pas de ligne `unsafe module`, pas de bloc
  `unsafe:`.
- Les noms qualifiés `alias.nom` et `alias.Type` sont admis pour les
  fonctions et les types des modules importés. La visibilité `pub`
  est vérifiée comme dans le bootstrap (TOM-NAME-002 le cas échéant).

### 2.2 Types

`Int`, `UInt`, `Float`, `Bool`, `String`, `Unit`, `Array[T]`,
`Option[T]`, `Result[T, E]`, types `struct`/`enum` déclarés dans le
programme (sans paramètres de type), `IoError`, `ParseError` (types
d'erreur opaques du prélude). Pas de types fonction (`fn(...) -> ...`),
donc pas de lambdas ni de fermetures, et pas d'opérations
fonctionnelles du prélude 0.6 (`map_*`, `flat_map_*`, …).

### 2.3 Expressions

- Littéraux : entiers (décimal, `0x`, `0b`, séparateurs `_`), flottants
  (fraction et exposant selon OD-021), chaînes (échappements de
  OD-022), `true`, `false`, littéraux de tableau.
- Identifiants, noms qualifiés, appels (fonctions utilisateur,
  constructeurs de `struct`/`enum`, `Some`/`None`/`Ok`/`Err`,
  fonctions du prélude du §2.5), accès membre, indexation,
  propagation `?`, unaires `-` et `not`, binaires `+ - * / %`,
  comparaisons `== != < <= > >=` (égalité structurelle OD-073),
  `and`/`or` à court-circuit, parenthèses.
- `+` n'est pas défini sur `String` (utiliser `concat`, comme dans le
  bootstrap).

### 2.4 Instructions

`let` / `let mut` (annotation facultative), affectation (cibles
identifiant, membre, indexée ; opérateurs `= += -= *= /= %=`),
`return`, `if`/`elif`/`else`, `while`, `for` sur `Array[T]`,
`break`, `continue`, `match` en instruction (motifs `_`, littéraux,
liaison, constructeurs de variants et de structs, motifs imbriqués),
expression-instruction, clauses `requires`/`ensures` en tête de corps
(vérifiées à l'exécution, §3.5).

### 2.5 Prélude

Toutes les fonctions des sections `[prelude_0_1]`, `[prelude_0_3]` et
`[prelude_0_5]` de `spec/stdlib-api.toml`, aux mêmes signatures et à
la même sémantique (y compris les codes d'erreur d'exécution et le
code de sortie 101), ainsi que les six primitives de la section
`[prelude_1_4]` (`path_exists`, `path_is_dir`, `list_dir`,
`create_dir`, `remove_file`, `remove_dir` ; OD-098 point 8 — les
modules `std.*` de 1.4 restent, eux, hors sous-ensemble), ainsi que
les douze primitives de la section `[prelude_1_5]` (`exp`, `tan`,
`asin`, `acos`, `atan`, `atan2`, `hypot`, `floor`, `ceil`, `trunc`,
`round`, `realtime_ns` ; identifiants 49 à 60 de tomc-sh, OD-100
point 3 — les modules `std.*` de 1.5 restent, eux, hors
sous-ensemble). Les
opérations `[functional_ops_0_6]` sont hors sous-ensemble (§2.2).

## 3. Architecture de tomc-sh (six passes, pas de septième)

| Passe | Module | Rôle |
|---|---|---|
| 1 | `selfhost/lexer.tom` | source → jetons (NEWLINE/INDENT/DEDENT, commentaires ignorés) |
| 2 | `selfhost/parser.tom` | jetons → AST (`ast.tom`) |
| 3 | `selfhost/resolver.tom` | chargement des modules importés, tables de symboles, résolution des noms, visibilité |
| 4 | `selfhost/typecheck.tom` | typage, annotation des nœuds (type interné, symbole), pureté (TOM-TYPE-013), mutabilité (TOM-MUT-001) |
| 5 | `selfhost/verifier.tom` | exhaustivité des `match`, analyse des retours, statuts de contrats (§3.5) |
| 6 | `selfhost/codegen.tom` | AST typée → C11, runtime embarqué (`runtime_text.tom`) |
| — | `selfhost/main.tom` | pilote : arguments, lecture du fichier racine, enchaînement des passes, écriture du C produit, diagnostics |
| — | `selfhost/ast.tom` | représentations partagées (jeton, nœud, type, tables) |

### 3.1 Représentations internes (choix d'implémentation, pas de langage)

- Un nœud d'AST est un `struct Node` à étiquette chaîne (`kind`),
  champs scalaires (`s`, `n`, `f`, positions) et `kids: Array[Node]` ;
  les annotations des passes 3–5 occupent `sym` (symbole résolu) et
  `ty` (type interné). La table des formes de nœuds fait partie de
  `ast.tom` et lie les modules entre eux.
- Un type est un `struct Ty` à étiquette chaîne, interné par la
  passe 4 dans un tableau ; l'égalité de types est l'égalité des
  identifiants internés.
- **État transmis** : TOM a une sémantique de valeur stricte (copie à
  l'écriture, paramètres immuables — TOM-MUT-001) ; aucun état mutable
  n'est partagé entre fonctions. Chaque passe reçoit son contexte en
  paramètre et le rend, augmenté, dans une structure résultat. C'est
  une contrainte du langage, appliquée uniformément.

### 3.2 Backend C11 de tomc-sh

- Le C produit commence par le texte exact de `runtime/tom_runtime.h`
  (embarqué par le module généré `runtime_text.tom`, produit par
  `scripts/gen_runtime_text.py` ; ne pas éditer à la main).
- Les types composés suivent les mêmes dispositions que le bootstrap
  (typedefs `tom_opt__…`, `tom_res__…`, structs et enums étiquetés),
  de sorte que les fonctions du runtime et du prélude (`tom_b_*`)
  sont appelées avec la même ABI.
- **Discipline mémoire** : retenue à chaque stockage (affectation,
  argument, retour, champ, élément), aucune libération. Les compteurs
  ne décroissent jamais, donc la copie à l'écriture du runtime se
  déclenche dès qu'une valeur est partagée : la sémantique de valeur
  est préservée, au prix d'une mémoire non récupérée dans les
  programmes produits par tomc-sh. C'est une limite documentée du
  backend auto-hébergé 1.0, pas une différence de sémantique
  observable (hors consommation mémoire).
- Déterminisme : aucune table de hachage ; les tables sont des
  tableaux parcourus dans l'ordre des déclarations. Même entrée ⇒
  même C produit, octet pour octet.

### 3.3 Diagnostics

tomc-sh produit les mêmes codes que le bootstrap pour les erreurs du
sous-ensemble (TOM-LEX-*, TOM-PARSE-001/002/007/008/009/010,
TOM-NAME-001/002, TOM-TYPE-001/006/007/009/012/013/016/017,
TOM-MUT-001), au format humain du bootstrap, sur la sortie standard
(le langage n'a pas de primitive d'écriture sur la sortie d'erreur ;
le code de sortie du pilote distingue succès et échec). La parité
exhaustive des messages n'est pas un critère de la 1.0 ; les codes et
les positions le sont, sur le corpus de tests du §5.3.

### 3.4 Passe 5 et contrats

Les clauses `requires`/`ensures` sont instrumentées dans le C produit
(contrôle à l'exécution, violation = TOM-RUN-011, code 101), comme
dans le bootstrap. Le prouveur du bootstrap n'est **pas** porté :
tomc-sh attribue à toute obligation le statut `RUNTIME_CHECKED`,
jamais `PROVED` — conformément à la règle « UNKNOWN n'est jamais
présenté comme PROVED ».

### 3.5 Divergence OD-077

Voir OD-081 : le backend C11 du bootstrap continue de consommer
l'AST typée en 1.0 ; celui de tomc-sh aussi. L'IR reste consommée
par le seul backend LLVM du bootstrap.

## 4. Chaîne d'amorçage

```
stage0 = tomc C11 (bootstrap, compiler/)
stage0 compile selfhost/*.tom  → stage1.c → cc → stage1 (tomc-sh compilé par le bootstrap)
stage1 compile selfhost/*.tom  → stage2.c → cc → stage2 (tomc-sh compilé par lui-même)
stage2 compile selfhost/*.tom  → stage3.c
```

`scripts/bootstrap_selfhost.sh` exécute la chaîne complète et les
comparaisons du §5, dans un répertoire de travail neuf.

## 5. Critères de preuve de l'auto-hébergement

1. **Point fixe** : `stage2.c` et `stage3.c` sont identiques octet
   pour octet (empreintes SHA-256 publiées dans le rapport de
   jalon). Le compilateur, compilé par lui-même, produit exactement
   le même C que le compilateur produit par le bootstrap compilant
   les mêmes sources par l'intermédiaire de stage1 — autrement dit
   stage1 et stage2, en tant que programmes, calculent la même
   fonction sur leurs propres sources.
2. **Identité des sorties stage1/stage2 sur le corpus** : pour chaque
   programme du corpus d'auto-hébergement (§5.3), le C produit par
   stage1 et celui produit par stage2 sont identiques octet pour
   octet ; les binaires correspondants, exécutés, donnent stdout,
   stderr et code de sortie identiques, et identiques à ceux du
   même programme compilé par le bootstrap (parité comportementale
   sur le sous-ensemble).
3. **Corpus** : `tests/selfhost/` — programmes TOM-SH 1.0 couvrant
   chaque construction du §2, programmes d'erreur (code de
   diagnostic et position attendus), et les exemples du kit qui
   relèvent du sous-ensemble. Le harnais est
   `scripts/run_selfhost_tests.sh`, intégré à `make test`.
4. **Suite complète** : la suite de conformité du bootstrap (873
   tests à l'ouverture du jalon) reste verte sous gcc et clang ;
   elle continue d'être exécutée par le bootstrap, qui reste le
   compilateur de référence du langage complet.

## 6. Écarts assumés par rapport à la lettre de la mission §1

- La mission §1.2 demande des **binaires** stage1 et stage2
  identiques octet pour octet. stage1.c (produit par le bootstrap C)
  et stage2.c (produit par tomc-sh) sont deux textes C différents —
  deux compilateurs distincts n'émettent pas le même C — donc les
  binaires stage1 et stage2 diffèrent. En revanche stage2 et stage3,
  produits par le même compilateur (tomc-sh) à partir des mêmes
  sources et compilés par le même `cc` avec les mêmes options, sont
  identiques si le C l'est ; la preuve retenue est le point fixe du
  §5.1, qui est la propriété d'auto-hébergement vérifiable, et
  l'identité des sorties du §5.2. Cet écart est enregistré en OD-080.
- **Divergence connue préexistante (signalée par le chantier
  resolver de la 1.4, hors périmètre 1.4)** : tomc-sh refuse un
  motif non qualifié portant sur un enum étranger (TOM-NAME-001)
  là où le bootstrap l'accepte. Le bootstrap résout le motif nu
  d'après le type scruté ; le resolver de tomc-sh ne fait pas cette
  résolution pour les enums importés. Divergence consignée, non
  corrigée en 1.4 : la parité des motifs étrangers reste un
  chantier ultérieur éventuel. (Les constructions qualifiées, elles,
  sont alignées depuis le correctif 1.4 de `resolve_member` :
  variant qualifié nu et visibilité `pub`, TOM-NAME-006.)
- **TOM Optimizer (1.5, OD-099)** : tomc-sh n'implémente pas la
  couche TOM Optimizer (pliage de constantes et élimination de code
  mort sur l'IR, `spec/optimizer.md`), au même titre qu'il
  n'implémente ni le PGO (OD-096 point 7) ni ZÊTA (OD-093) :
  l'Optimizer n'agit que sur l'IR produite par le bootstrap C, la
  parité d'auto-hébergement est comportementale (corpus exécuté),
  et le point fixe stage2.c ≡ stage3.c est insensible à
  l'Optimizer.
- La mission §1.2 dit « tomc est réécrit en TOM » sans restriction ;
  la 1.0 livre la réécriture sur le sous-ensemble TOM-SH 1.0 (§2).
  La parité fonctionnelle complète (génériques utilisateur, traits,
  lambdas, FFI, backend LLVM, prouveur de contrats, `fmt`/`lint`)
  reste l'affaire du bootstrap C ; l'étendre est un travail post-1.0,
  consigné comme limite dans le rapport de jalon.
