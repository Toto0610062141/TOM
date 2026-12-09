title: TOM 0.1 — Types, contrats et vérification
subtitle: Système de types du sous-ensemble 0.1, règles de mutabilité, contrôles statiques et dynamiques, et ce que le compilateur garantit — ou non.
short: Types, contrats et vérification
status: **Statut.** Les sections 1 à 5 décrivent des règles ratifiées et implémentées. La section 6 (contrats) décrit une proposition : aucune syntaxe de contrat n'existe en 0.1 et le vérificateur ne revendique aucune preuve.

# 1. Objectifs

Le système de types détecte tôt les erreurs de catégorie, de mutabilité et d'interface. Il réduit des classes entières de défauts, sans prouver que le programme fait ce qu'on attend de lui. Compiler ne signifie pas « sans bug ».

# 2. Types du sous-ensemble 0.1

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
| `IoError`, `ParseError` | erreurs opaques du prélude | produites par `stdin_read_line`, `stdout_write`, `parse_int` |

`T` et `E` sont des types de base, `IoError`, `ParseError`, ou d'autres `Option` et `Result` imbriqués. `Array`, `Map`, `Instant` et `Duration` sont des noms connus mais refusés dans les annotations en 0.1 (TOM-TYPE-006). Un nom de type inconnu est une erreur de résolution (TOM-NAME-001).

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
| `== !=` | `Int`, `UInt`, `Float`, `Bool`, `String` (pas Option ni Result) | `Bool` |
| `< <= > >=` | `Int`, `UInt`, `Float` | `Bool` |
| `and or not` | `Bool` | `Bool` |
| `-` unaire | `Int`, `Float` (refusé sur `UInt`) | même type |
| `+` unaire | refusé en 0.1 (TOM-TYPE-006) | — |

Les chaînes se comparent octet par octet. Les opérations refusées produisent TOM-TYPE-006 ; un mélange de types produit TOM-TYPE-001.

## 3.4 Fonctions et appels

- Le nombre d'arguments doit correspondre (TOM-TYPE-005), et chaque argument doit avoir le type du paramètre.
- Seules les fonctions nommées peuvent être appelées ; une fonction ne peut pas servir de valeur en 0.1 (TOM-TYPE-006).
- `return` sans valeur n'est admis que dans une fonction `Unit`.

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
- `match` doit être exhaustif (TOM-TYPE-011) ; un motif invalide ou une branche inaccessible est refusé (TOM-TYPE-012). Un `match` dont toutes les branches rendent une valeur compte comme un `return` pour l'analyse des chemins.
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

- `let` crée une liaison immuable ; seule une liaison `let mut` accepte `=`, `+=`, `-=`, `*=`, `/=` (TOM-MUT-001).
- Les paramètres sont immuables ; une fonction ne peut pas être réaffectée.
- L'immuabilité porte sur la liaison. Le sous-ensemble 0.1 n'a pas de valeur composée modifiable ; la question de l'alias (OD-005) se posera avec les tableaux.

# 5. Contrôles faits à l'exécution

Certaines propriétés ne sont pas décidables à la compilation. TOM 0.1 les vérifie à l'exécution et arrête le programme avec un code précis, au lieu de produire un résultat faux :

| Contrôle | Code |
|---|---|
| dépassement de `Int` ou `UInt`, `INT_MIN / -1`, `-INT_MIN`, `abs(INT_MIN)` | TOM-RUN-001 |
| division ou reste entier par zéro | TOM-RUN-002 |
| `assert` faux | TOM-RUN-003 |
| valeur de `main` hors de 0..255 | TOM-RUN-004 |

Ces contrôles relèvent du statut RUNTIME_CHECKED : ils ne sont pas présentés comme des preuves.

# 6. Contrats (proposition, non disponible en 0.1)

Les documents de conception proposent des préconditions et postconditions. Les mots `requires`, `ensures`, `require` et `ensure` sont tous réservés tant que le choix n'est pas fait (OD-056).

```tom-fragment
def divide(a: Int, b: Int) -> Int:
    requires b != 0
    ensures result * b + a % b == a
    return a / b
```

La cinquième passe du compilateur, le vérificateur de contrats, existe déjà dans la chaîne. En 0.1 elle ne produit aucune obligation. Quand les contrats seront ratifiés, chaque obligation recevra un des statuts suivants :

| Statut | Signification |
|---|---|
| PROVED | démontré sous les hypothèses listées |
| RUNTIME_CHECKED | vérifié à l'exécution |
| UNKNOWN | le vérificateur ne peut conclure — **jamais présenté comme PROVED** |
| FAILED | contre-exemple ou violation trouvé |

# 7. Limites explicites

Un programme TOM 0.1 qui compile est bien typé, n'utilise que des variables déclarées et initialisées, ne mute que des liaisons `let mut`, et rend une valeur sur chaque chemin. Il peut néanmoins :

- s'arrêter sur une erreur d'exécution (section 5) ;
- ne pas terminer (boucle infinie) ;
- épuiser la pile par une récursion trop profonde (TOM-RUN-007, code 101) ;
- calculer autre chose que ce que son auteur voulait.

Tests, revue et, plus tard, contrats et preuves ciblées restent nécessaires.
