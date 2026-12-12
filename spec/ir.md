# TOM-IR — format de la représentation intermédiaire (0.6)

Source de vérité du format TOM-IR (DR-09 option B, OD-077). L'IR est
produite **en fin de passe 5**, après le vérificateur de contrats, pour
le programme entier : tous les modules chargés, spécialisations
génériques monomorphisées (mêmes règles et même plafond que le backend
C11). Elle est consommée par le backend LLVM (OD-078). Le backend C11
continue de consommer l'AST typée en 0.6 (divergence assumée, OD-077
point 3) ; la parité entre backends est comportementale et vérifiée
par le test différentiel C11 contre LLVM.

`tomc ir <source.tom>` écrit l'IR sur la sortie standard
(`spec/cli.toml`). Le format est **stable** : même programme, même IR,
octet pour octet.

Depuis la 1.5 (OD-099), l'IR écrite par `tomc ir` et consommée par
le backend LLVM est l'IR **optimisée** : entre l'émission et la
consommation, la couche TOM Optimizer (`spec/optimizer.md` — pliage
de constantes, élimination de code mort) transforme l'IR sans en
changer le format ni la sémantique. `--no-opt` (`spec/cli.toml`)
produit l'IR non optimisée, strictement identique à celle de la
1.4.0. Le présent document reste la source de vérité du format ;
`spec/optimizer.md` est celle des transformations.

## 1. Structure d'un module IR

```text
; TOM-IR 0.6
; source : <nom du fichier d'entrée>

<déclarations extern>
<déclarations export>
<déclarations de types>
entry @<fonction main>

<définitions de fonctions>
```

- Les noms de fonctions et de types sont les noms **manglés** du
  backend C11 (mêmes conventions : préfixe de module, suffixes de
  spécialisation), préfixés de `@`. Les fonctions TOM portent en outre
  le préfixe `tom_f_` pour ne jamais entrer en collision avec les
  symboles du runtime (`tom_b_*`, `tom_rt_*`).
- Ordre déterministe : déclarations `extern` dans l'ordre des modules
  puis des déclarations ; types triés par nom manglé ; fonctions dans
  l'ordre d'émission de la monomorphisation (fonction d'entrée
  d'abord, puis découverte en largeur), comme le backend C11.
- Aucune adresse, aucun horodatage, aucun chemin absolu : l'en-tête ne
  porte que le nom de base du fichier d'entrée.

## 2. Types

Les types s'écrivent avec la syntaxe TOM : `Int`, `UInt`, `Float`,
`Bool`, `String`, `Unit`, `IoError`, `ParseError`, `Option[T]`,
`Result[T, E]`, `Array[T]`, `fn(P, ...) -> R`, et les types
utilisateur par leur nom qualifié spécialisé (`geo.Point`,
`Pile[Int]`). Les déclarations donnent la disposition des types
utilisateur spécialisés :

```text
type @user__geo__point = struct { x: Int, y: Int }
type @user__couleur = enum { Rouge, Vert(Int), Bleu(Int, Int) }
```

Un `enum` est représenté par un discriminant (`Int`, indice du
variant dans l'ordre de déclaration, à partir de 0) et les charges de
tous les variants. `Option[T]` et `Result[T, E]` n'ont pas de
déclaration : leur disposition est fixée par OD-078 point 3, calquée
sur le runtime — le discriminant y vaut 1 pour `Some` / `Ok` et 0
pour `None` / `Err` (les champs booléens `some` / `ok` du runtime),
et `get.tag` rend cette valeur.

## 3. Fonctions et blocs de base

```text
def @tom_f_main() -> Int:
entry:
    %s1 = alloc : Int
    %t1 = const 0 : Int
    store %s1, %t1
    br -> bb1
bb1:
    %t2 = load %s1 : Int
    ret %t2
```

- Une fonction a un bloc `entry` puis des blocs `bb1`, `bb2`, … dans
  l'ordre de création. Chaque bloc se termine par exactement une
  instruction de contrôle : `br`, `cbr`, `ret` ou `unreachable`.
- **Variables locales par emplacements** : chaque liaison source
  (paramètre, `let`, `let mut`, variable de boucle, liaison de motif)
  reçoit un emplacement `%sN = alloc : T` dans le bloc `entry` ;
  les paramètres sont rangés dans leurs emplacements en tête du bloc
  `entry`. Toutes les lectures et écritures passent par `load` et
  `store`. Il n'y a **aucun nœud phi**.
- **Expressions en SSA** : chaque sous-expression produit une valeur
  temporaire `%tN`, numérotée par fonction dans l'ordre d'émission.
- Les instructions qui correspondent à une construction source pouvant
  échouer à l'exécution portent sa position : suffixe `@ligne:colonne`.

## 4. Instructions

Valeurs et mémoire :

| Instruction | Sens |
|---|---|
| `%s = alloc : T` | emplacement local (bloc `entry` seulement) |
| `store %s, %t` | écriture dans un emplacement |
| `%t = load %s : T` | lecture d'un emplacement |
| `%t = const <littéral> : T` | constante (`Int`, `UInt`, `Float`, `Bool`, chaîne UTF-8 échappée, `unit`) |
| `retain %t : T` | comptage de références : +1 (types à compteur seulement) |
| `release %t : T` | comptage de références : −1 (types à compteur seulement) |

`retain` et `release` apparaissent **exactement** aux endroits où le
backend C11 retient et libère (même discipline de propriété,
`docs/COMPILER.md`) : liaisons nommées libérées en fin de portée,
temporaires jamais libérés. Les deux backends partagent donc le même
comportement de propriété.

Arithmétique (vérifiée : échec TOM-RUN-001 / TOM-RUN-002 avec la
position portée par l'instruction) :

| Forme | Types |
|---|---|
| `%t = iadd \| isub \| imul \| idiv \| imod %a, %b : Int @l:c` ; `%t = ineg %a : Int @l:c` | `Int` |
| `%t = uadd \| usub \| umul \| udiv \| umod %a, %b : UInt @l:c` | `UInt` |
| `%t = fadd \| fsub \| fmul \| fdiv %a, %b : Float` ; `%t = fneg %a : Float` | `Float` (IEEE-754, aucun échec) |
| `%t = cmp lt \| le \| gt \| ge %a, %b : T -> Bool` | `T` = `Int`, `UInt`, `Float` |
| `%t = eq %a, %b : T -> Bool` | égalité (structurelle, OD-073) pour tout `T` comparable |
| `%t = not %a : Bool` | négation logique (`and` / `or` sont abaissés en blocs, court-circuit) |

Arithmétique native prouvée (1.2, OD-096, `spec/pgo.md`) : quand la
passe 5 a prouvé l'absence de débordement de l'opération source (et,
pour `/` et `%`, l'impossibilité du diviseur nul et du cas
`INT64_MIN / -1`), l'émetteur produit la forme **native** de même
arité, suffixée `n`, à la même position. Une forme native ne peut
pas échouer : elle n'a pas d'appel à l'aide vérifiée. `--no-pgo`
interdit toute forme native.

| Forme | Types |
|---|---|
| `%t = iaddn \| isubn \| imuln \| idivn \| imodn %a, %b : Int @l:c` ; `%t = inegn %a : Int @l:c` | `Int` |
| `%t = uaddn \| usubn \| umuln \| udivn \| umodn %a, %b : UInt @l:c` | `UInt` |

Appels :

| Instruction | Sens |
|---|---|
| `%t = call @nom(%a, ...) : T @l:c` | appel direct d'une fonction monomorphisée ou `extern`. Pour un appel `extern` (1.3 niveau B, spec/ffi.md §6) : l'argument d'un paramètre `out` est l'**emplacement** `%s` de la variable (le backend en prend l'adresse ; pour un `extern struct`, une boîte fraîche y a été rangée juste avant par `make.struct @Type() : Type`, précédée de la libération de l'ancienne valeur) ; l'argument d'un paramètre `mut` sur `Array[T]` est précédé d'un `detach` de l'emplacement qui le porte (variable ou emplacement temporaire de l'argument exprimé) ; après un appel `extern`, chaque temporaire d'argument à compteur prêté (emprunt ou `mut`) est relâché par un `release` émis par l'appelant — l'appelé C ne relâche aucun paramètre TOM (validation zlib 1.3, 2026-12-11) ; exceptions : `owned` (référence transférée à C) et `out` (argument non évalué) |
| `%t = call @builtin.nom(%a, ...) : T @l:c` | fonction du prélude ; chaque backend la mappe sur le runtime (ex. `array_push`, `to_string`, `map_option` — OD-076) |
| `%t = closure @nom, [%c, ...] : fn(P) -> R` | valeur fonction : fonction nommée + valeurs capturées (liste vide pour une fonction sans capture) |
| `%t = call.closure %f(%a, ...) : T @l:c` | appel d'une valeur fonction |

Construction et projection :

| Instruction | Sens |
|---|---|
| `%t = make.struct @Type(%v, ...) : Type` | construction d'un `struct`, champs dans l'ordre |
| `%t = make.variant <Type>, <Nom>(%v, ...) : Type` | construction d'un variant d'`enum`, d'`Option` (`Some` / `None`) ou de `Result` (`Ok` / `Err`) |
| `%t = make.array [%v, ...] : Array[T]` | littéral de tableau |
| `%t = get.tag %v : Int` | discriminant d'un `enum` / `Option` / `Result` |
| `%t = get.field %v, <i> : T` | champ `i` d'un `struct` (ou charge `i` du variant courant — l'émetteur ne l'émet qu'après un `get.tag` qui l'établit) |
| `%t = get.index %a, %i : T @l:c` | lecture `a[i]`, bornes vérifiées (TOM-RUN-008) |
| `set.field %s, <i>, %v` | affectation d'un champ du `struct` contenu dans l'emplacement `%s` |
| `set.index %s, %i, %v @l:c` | affectation `a[i] = v` sur le tableau de l'emplacement `%s` : détachement (copie à l'écriture) puis écriture, bornes vérifiées |
| `detach %s : Array[T]` | détachement du tableau contenu dans l'emplacement `%s` : si son compteur dépasse 1, l'emplacement reçoit une copie privée (éléments retenus) ; sinon sans effet. Émis par le chemin d'écriture avant chaque projection intermédiaire d'index (cascade de copie à l'écriture, miroir du backend C11) |

Contrats et contrôle :

| Instruction | Sens |
|---|---|
| `check.contract <requires\|ensures>, @fonction, "<texte de la clause>", %cond @l:c` | si `%cond` est faux : échec TOM-RUN-011 avec le message standard (fonction et texte de la clause) |
| `br -> <bloc>` | saut inconditionnel |
| `cbr %cond -> <bloc>, <bloc>` | saut conditionnel (vrai, faux) |
| `ret %t` / `ret unit` | retour de fonction |
| `unreachable @l:c` | fin de fonction atteinte sans `return` (TOM-RUN-005) |

## 5. Abaissement des constructions source

- `if` / `elif` / `else` en expression ou instruction : `cbr` et blocs
  de jonction ; la valeur d'une expression `if` transite par un
  emplacement temporaire créé par l'émetteur.
- `while` : blocs condition / corps / sortie ; `break` et `continue`
  sont des `br` vers les blocs de la boucle englobante.
- Affectations par chemin (`a.b[i] = v` et formes composées) :
  descente par emplacements temporaires (un par étape non finale, du
  type de la sous-valeur descendue) ; chaque étape projette la
  sous-valeur (`get.field` / `get.index`) dans l'emplacement suivant —
  jamais le contenant entier ; à chaque étape d'indexation
  intermédiaire, `detach` du tableau contenant dans son emplacement
  précède la projection (cascade de copie à l'écriture) ; l'écriture
  finale est `set.field` / `set.index`, puis la remontée réécrit
  chaque niveau dans son contenant.
- `for x in tableau` : longueur et tableau figés à l'entrée (OD-044)
  dans des emplacements temporaires ; indice par emplacement.
- `match` : `get.tag` puis chaîne de `cbr` sur les discriminants ;
  les motifs littéraux et imbriqués sont abaissés en tests successifs
  (`eq`, `get.field`) ; les liaisons de motif sont des emplacements.
- `?` : test du discriminant ; sur `None` / `Err`, construction de la
  valeur de propagation, contrôles `ensures` de sortie, puis `ret`.
- Clauses de contrats : `requires` en tête du bloc `entry` (après le
  rangement des paramètres) ; `ensures` avant chaque `ret`, avec
  `result` lié dans un emplacement temporaire quand la clause le
  mentionne — exactement les sorties que le backend C11 instrumente.
- Blocs `unsafe:` (OD-079) : transparents, aucune trace dans l'IR ;
  les appels `extern` sont des `call` ordinaires vers les
  déclarations `extern` de l'en-tête.
- Modes de propriété FFI (1.3 niveau B, OD-097) : l'en-tête
  `extern def @nom(...)` porte le mode de chaque paramètre en
  préfixe de son type (`extern def @f(mut Array[Int], out Int) ->
  Int`) ; sans mode, rien n'est écrit (emprunt lecture). Chaque
  backend recalcule le prototype dérivé (constance, pointeur
  supplémentaire des `out`) depuis cette signature, comme au
  niveau A.
- Exports FFI (1.3 niveau C, OD-097, spec/ffi.md §7.2) : après les
  déclarations `extern`, une ligne par `export def` du module
  principal, dans l'ordre des déclarations :
  `export def @<nom exact> = @<nom interne manglé>(<types, modes
  en préfixe comme pour les extern>) -> <R>`. Le backend
  consommateur émet l'enveloppe C du symbole exact (conversions
  des paramètres et du retour, répercussions `mut` / `out`) qui
  appelle la fonction interne. Un paramètre `fn(...) -> ...` d'un
  `extern` ou d'un `export` reste un type fonction ordinaire dans
  les signatures ; aux sites d'appel `extern`, l'argument est la
  fermeture produite par l'instruction `closure` (def nommée ou
  lambda sans capture), dont le backend extrait le trampoline C
  sans environnement.

## 6. Conformité du format

La conformité se vérifie par snapshots (`tomc ir` sur un corpus de
programmes, sortie comparée octet pour octet) et par stabilité
(double émission identique). Le backend LLVM fait foi pour la
consommabilité : tout programme du corpus de parité doit pouvoir
être abaissé en LLVM IR depuis cette forme.
