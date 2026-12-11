title: TOM 0.6 — Types, contrats et vérification
subtitle: Système de types du sous-ensemble 0.3, règles de mutabilité, contrôles statiques et dynamiques, et ce que le compilateur garantit — ou non.
short: Types, contrats et vérification
status: **Statut.** Les sections 1 à 5 décrivent des règles ratifiées et implémentées en 0.3. La section 6 (contrats) décrit des règles ratifiées (DR-08), spécifiées et implémentées au jalon 0.4 (`spec/contracts.toml`). Le jalon 0.5 ajoute les types fonction, les traits et l'égalité structurelle (OD-071 à OD-073) ; le prouveur ne prouve aucune égalité composite.

# 1. Objectifs

Le système de types détecte tôt les erreurs de catégorie, de mutabilité et d'interface. Il réduit des classes entières de défauts, sans prouver que le programme fait ce qu'on attend de lui. Compiler ne signifie pas « sans bug ».

# 2. Types du sous-ensemble 0.3

| Type | Représentation | Valeurs |
|---|---|---|
| `Int` | entier signé 64 bits, complément à deux | −9 223 372 036 854 775 808 à 9 223 372 036 854 775 807 |
| `UInt` | entier non signé 64 bits | 0 à 18 446 744 073 709 551 615 |
| `Float` | IEEE-754 binary64 | y compris ±∞, NaN, −0 |
| `Bool` | booléen | `true`, `false` |
| `String` | séquence UTF-8 immuable | littéraux et résultats de `to_string` |
| `Unit` | absence de valeur utile | type de retour par défaut |
| `Option[T]` | valeur présente ou absente | `Some(x)`, `None` |
| `Result[T, E]` | succès ou échec | `Ok(x)`, `Err(e)` |
| `Array[T]` | tableau à sémantique de valeur | littéral `[1, 2, 3]`, `array_new[T]()` |
| `enum` / `struct` | types utilisateur | variants et champs déclarés par l'utilisateur |
| `IoError`, `ParseError` | erreurs opaques du prélude | produites par `stdin_read_line`, `stdout_write`, `parse_int` |

`T` et `E` sont des types de base, `IoError`, `ParseError`, des types utilisateur, `Array[T]`, ou d'autres `Option` et `Result` imbriqués. `Map`, `Instant` et `Duration` sont des noms connus mais refusés dans les annotations en 0.3 (TOM-TYPE-006). Un nom de type inconnu est une erreur de résolution (TOM-NAME-001).

Les types génériques utilisateur s'écrivent avec des crochets après le nom (`struct Pile[T]:`, `def identite[T](x: T) -> T:`) et s'appellent avec des arguments de type explicites (`identite[Int](42)`, `Pile[Int]([1])`) ; les crochets sont exigés partout, même pour les constructeurs quand le type attendu est connu (amendement du 9 décembre 2026, TOM-TYPE-014, OD-007). Les paramètres de type sont des identifiants capitalisés ; aucune borne en 0.3 (les traits arrivent en 0.5).

# 3. Règles de typage

## 3.1 Aucune conversion implicite

`Int`, `UInt` et `Float` ne se convertissent jamais implicitement entre eux, et aucun nombre n'est un booléen.

```tom-rejet TOM-TYPE-001
def main() -> Int:
    let u: UInt = 1
    let i = 2
    let s = u + i
    return 0
```

## 3.2 Littéraux entiers (OD-043)

Un littéral entier, ou une expression formée uniquement de littéraux entiers et d'opérateurs arithmétiques, prend le type attendu par le contexte : annotation, paramètre, valeur de retour, cible d'une affectation ou autre opérande. Sans contexte, il est `Int`. Un littéral hors de la plage du type est refusé (TOM-TYPE-003), comme un littéral flottant qui dépasse `Float`.

```tom
def etapes(depart: UInt) -> UInt:
    let mut n = depart
    let mut k: UInt = 0
    while n != 1:
        if n % 2 == 0:
            n = n / 2
        else:
            n = 3 * n + 1
        k += 1
    return k

def main() -> Int:
    let u: UInt = 3
    assert((5 + 7) > u, "les littéraux prennent le type UInt")
    assert(etapes(27) == 111, "Syracuse")
    return 0
```

## 3.3 Opérateurs selon les types (OD-049, OD-050)

| Opérateurs | Types admis (les deux opérandes du même type) | Résultat |
|---|---|---|
| `+ - * /` | `Int`, `UInt`, `Float` | même type |
| `%` | `Int`, `UInt` | même type |
| `== !=` | `Int`, `UInt`, `Float`, `Bool`, `String` (pas `Option`, `Result`, `enum`, `struct` ni `Array`) | `Bool` |
| `< <= > >=` | `Int`, `UInt`, `Float` | `Bool` |
| `and or not` | `Bool` | `Bool` |
| `-` unaire | `Int`, `Float` (refusé sur `UInt`) | même type |
| `+` unaire | refusé (TOM-TYPE-006) | — |

Les chaînes se comparent octet par octet. Les opérations refusées produisent TOM-TYPE-006 ; un mélange de types produit TOM-TYPE-001. L'égalité structurelle sur `enum`, `struct`, `Array`, `Option` et `Result` est reportée (question ouverte, voir `spec/OPEN_DECISIONS.md`).

## 3.4 Fonctions et appels

- Le nombre d'arguments doit correspondre (TOM-TYPE-005), et chaque argument doit avoir le type du paramètre.
- Seules les fonctions nommées peuvent être appelées ; une fonction ne peut pas servir de valeur en 0.3 (TOM-TYPE-006).
- `return` sans valeur n'est admis que dans une fonction `Unit`.
- Un appel à une fonction générique exige les crochets avec le bon nombre d'arguments de type (`identite[Int](42)`) ; sans crochets, ou avec un mauvais nombre : TOM-TYPE-014. Les arguments de type ne sont jamais inférés à l'appel.

## 3.5 Chemins de retour (OD-038)

Une fonction dont le type de retour n'est pas `Unit` doit se terminer par `return` sur chaque chemin (TOM-TYPE-004). L'analyse considère qu'un bloc rend une valeur s'il contient : un `return` ; un `if` avec `else` dont toutes les branches rendent une valeur ; une boucle `while true` sans `break` qui la vise, qui ne se termine jamais normalement (depuis 0.2, `break` et `continue` existent : une boucle `while true` avec `break` peut se terminer, elle ne rend donc plus une valeur à elle seule).

```tom-rejet TOM-TYPE-004
def signe(x: Int) -> Int:
    if x > 0:
        return 1
    elif x < 0:
        return -1

def main() -> Int:
    return signe(3) - 1
```

## 3.6 Option, Result, match et ? (OD-064, OD-065)

- `Some(x)` déduit son type de `x` ou du contexte. `None`, `Ok(x)` et `Err(e)` exigent un type attendu (annotation, paramètre, valeur de retour) ; sinon TOM-TYPE-009.
- `match` doit être exhaustif (TOM-TYPE-011) ; un motif invalide est refusé (TOM-TYPE-012) et un bras redondant produit l'avertissement TOM-LINT-005, non bloquant. `match` s'étend aux variants utilisateur, aux motifs struct positionnels, aux motifs imbriqués et aux motifs littéraux ; un bras à sous-motif littéral ne couvre pas le variant (règle conservative, `_` reste exigé) ; un motif littéral ne couvre jamais à lui seul son type. Un `match` dont toutes les branches rendent une valeur compte comme un `return` pour l'analyse des chemins.
- `e?` rend la valeur contenue dans `e` ; si `e` vaut `None` ou `Err(…)`, la fonction s'arrête et rend ce `None` ou cette erreur. C'est permis sur un `Option` dans une fonction qui rend un `Option`, et sur un `Result[T, E]` dans une fonction qui rend un `Result[U, E]` avec le même `E` (TOM-TYPE-010).

```tom
def diviser(a: Int, b: Int) -> Result[Int, String]:
    if b == 0:
        return Err("division par zéro")
    return Ok(a / b)

def calcul(a: Int, b: Int, c: Int) -> Result[Int, String]:
    let x = diviser(a, b)?
    let y = diviser(x, c)?
    return Ok(y)

def main() -> Int:
    match calcul(100, 5, 2):
        Ok(v):
            assert(v == 10, "100 / 5 / 2")
        Err(_):
            return 1
    return 0
```

```tom-rejet TOM-TYPE-010
def premier(o: Option[Int]) -> Int:
    return o?

def main() -> Int:
    return premier(Some(1))
```

# 4. Mutabilité

- `let` crée une liaison immuable ; seule une liaison `let mut` accepte `=`, `+=`, `-=`, `*=`, `/=`, `%=` (TOM-MUT-001).
- Les paramètres sont immuables ; une fonction ne peut pas être réaffectée.
- L'immuabilité porte sur la liaison. Pour les valeurs composées, l'affectation membre (`p.x = 5`) et l'affectation indexée (`a[0] = 1`) exigent une liaison `let mut` ; elles ne modifient jamais une autre liaison qui partage le stockage : `Array[T]` est à sémantique de valeur (copie à l'écriture), et un `struct` est copié par valeur.
- `for x in tableau` : `x` est une liaison immuable, limitée au corps de la boucle.

# 5. Contrôles faits à l'exécution

Certaines propriétés ne sont pas décidables à la compilation. TOM 0.3 les vérifie à l'exécution et arrête le programme avec un code précis, au lieu de produire un résultat faux :

| Contrôle | Code |
|---|---|
| dépassement de `Int` ou `UInt`, `INT_MIN / -1`, `-INT_MIN`, `abs(INT_MIN)` | TOM-RUN-001 |
| division ou reste entier par zéro | TOM-RUN-002 |
| `assert` faux | TOM-RUN-003 |
| valeur de `main` hors de 0..255 | TOM-RUN-004 |
| erreur interne du runtime (état jugé inatteignable) | TOM-RUN-005 |
| `random_int` avec borne inférieure supérieure à la borne supérieure | TOM-RUN-006 |
| pile d'appels épuisée (récursion trop profonde) | TOM-RUN-007 |
| accès à un tableau hors bornes | TOM-RUN-008 |
| conversion hors plage ou non convertible (`float_to_int` sur NaN, infini ou hors `Int`, `int_to_uint` négatif, `uint_to_int` > INT64_MAX) | TOM-RUN-009 |
| décalage bit à bit supérieur ou égal à 64 (`shl`, `shr`) | TOM-RUN-010 |
| clause de contrat `requires` / `ensures` fausse | TOM-RUN-011 (implémenté au jalon 0.4) |

Ces contrôles relèvent du statut RUNTIME_CHECKED : ils ne sont pas présentés comme des preuves. Le modèle d'erreur complet (deux familles, pas d'exceptions) est formalisé dans `spec/error-model.md`.

# 6. Contrats (DR-08, ratifiés ; spécifiés et implémentés au jalon 0.4)

Les mots `requires` et `ensures` sont les mots-clés retenus (pluriel, OD-056) ; `require` et `ensure` (singulier) restent réservés. `result` est disponible dans `ensures` et désigne la valeur rendue. La spécification complète est `spec/contracts.toml` ; ce qui suit en est le résumé.

```tom
def diviser(a: Int, b: Int) -> Int:
    requires b != 0
    ensures result * b + a % b == a
    return a / b

def main() -> Int:
    return diviser(7, 2)
```

- Les clauses se placent en tête du corps de la fonction, une par ligne, avant toute autre instruction ; zéro, une ou plusieurs de chaque sorte, dans n'importe quel ordre (clause mal placée : TOM-PARSE-009).
- Une clause est une expression ordinaire qui doit être de type `Bool` (TOM-TYPE-016) ; `?` y est interdit (TOM-TYPE-018) ; `result` n'y est disponible que dans `ensures` (TOM-TYPE-017 dans `requires`).
- `requires` est vérifié à l'entrée de la fonction, `ensures` à chaque sortie (y compris le retour anticipé par `?`), avec `result` lié à la valeur rendue ; chaque clause est évaluée exactement une fois par appel.
- Une clause fausse est une erreur d'exécution fatale TOM-RUN-011 (code dédié, TOM-RUN-003 n'est pas réutilisé), code de sortie 101.
- La cinquième passe du compilateur, le vérificateur de contrats, produit une obligation par clause et lui donne un des statuts suivants :

| Statut | Signification |
|---|---|
| PROVED | démontré par le prouveur sûr et limité (R1 évaluation constante, R2 intervalles sur `Int` — multiplication par une constante admise depuis la 1.2 —, R3 conditions d'un `if` englobant, R4 intervalles compositionnels depuis la 1.2) |
| RUNTIME_CHECKED | vérifié à l'exécution (statut par défaut en 0.4) |
| UNKNOWN | le vérificateur ne peut conclure — **jamais présenté comme PROVED** ; non produit en 0.4 |
| FAILED | le prouveur a établi que la clause est fausse sur une sortie atteignable (avertissement TOM-VERIFY-002) |

- Le rapport `tomc check --contracts` donne le statut de chaque obligation, avec son niveau P0 à P5 (présentation seulement).
- Depuis la 1.2 (OD-096, `spec/pgo.md`), les preuves alimentent aussi le Proof-Guided Optimization : une opération entière du corps *prouvée* sans débordement est émise en natif, sans aide vérifiée — les contrôles de contrats, eux, restent toujours exécutés, et `--no-pgo` désactive l'allègement.
- Le prouveur ne prouve jamais rien qui touche aux flottants/NaN, aux chaînes, aux tableaux, aux appels de fonctions, aux effets de bord, à l'aliasing, aux conditions de `while` ou aux motifs de `match`.

# 7. Limites explicites

Un programme TOM 0.3 qui compile est bien typé, n'utilise que des variables déclarées et initialisées, ne mute que des liaisons `let mut`, et rend une valeur sur chaque chemin. Il peut néanmoins :

- s'arrêter sur une erreur d'exécution (section 5) ;
- ne pas terminer (boucle infinie) ;
- épuiser la pile par une récursion trop profonde (TOM-RUN-007, code 101) ;
- calculer autre chose que ce que son auteur voulait.

Les temporaires (résultats intermédiaires d'expressions) ne sont jamais libérés en 0.3 ; la mémoire est rendue à la fin du processus. La récursion par valeur via `Option` / `Result` est acceptée au typage mais produit un C incompilable (taille infinie).

Tests, revue et, plus tard, contrats et preuves ciblées restent nécessaires.
