title: TOM 0.6 — Bibliothèque standard
subtitle: Le prélude disponible en 0.5, les modules de la bibliothèque standard écrite en TOM, et le catalogue des modules prévus.
short: Bibliothèque standard
status: **Statut.** Le prélude (section 2) est ratifié (OD-058, étendu par OD-066 et OD-067, puis DR-03, DR-05 et DR-06) et implémenté ; le jalon 0.5 y ajoute huit primitives (fichiers, octets, horloge monotone) et les modules écrits en TOM `std.text`, `std.collections`, `std.io`, `std.time` (`spec/stdlib-api.toml`). Le catalogue de la section 4 reste une proposition de conception : ces fonctions n'existent pas encore et ne doivent pas être codées avant la ratification des décisions dont elles dépendent (alias, Option/Result manipulables).

# 1. Principes

- La bibliothèque est versionnée avec le langage.
- Chaque fonction publique a une signature exacte, un exemple, un cas d'erreur et un test exécuté.
- Les erreurs prévisibles sont des types (`Result`), pas des chaînes libres.
- Pas de surcharge en 0.3 : un nom désigne une seule fonction.
- Le backend C11 et le futur backend LLVM doivent avoir le même comportement observable.

# 2. Le prélude 0.3 (OD-058, OD-066, DR-03, DR-05, DR-06)

Ces fonctions sont disponibles dans tout programme, sans `import` (il n'y a pas encore de modules). Un nom de l'utilisateur qui en reprend un le masque, avec l'avertissement TOM-NAME-003.

| Fonction | Rôle | Comportement aux limites |
|---|---|---|
| `to_string(Int) -> String` | écriture décimale d'un entier | `to_string(-9223372036854775808)` vaut `"-9223372036854775808"` |
| `assert(Bool, String) -> Unit` | vérifie une condition | si faux : erreur d'exécution TOM-RUN-003, le message est affiché, code 101 |
| `stdout_write(String) -> Result[Unit, IoError]` | écrit sur la sortie standard, sans fin de ligne ajoutée | sortie vidée à la fin du programme et avant toute erreur d'exécution |
| `abs(Int) -> Int` | valeur absolue | `abs(INT_MIN)` : TOM-RUN-001 |
| `sqrt(Float) -> Float` | racine carrée | IEEE : `sqrt(-1.0)` vaut NaN |
| `sin(Float) -> Float` | sinus (radians) | IEEE |
| `cos(Float) -> Float` | cosinus (radians) | IEEE |
| `log(Float) -> Float` | logarithme népérien | IEEE : `log(0.0)` vaut −∞ |
| `pow(Float, Float) -> Float` | puissance | IEEE |
| `stdin_read_line() -> Result[String, IoError]` | lit une ligne de l'entrée standard, sans sa fin (LF ou CRLF) | vide d'abord la sortie standard ; fin de fichier sans caractère lu, erreur de lecture ou ligne non UTF-8 : `Err` |
| `parse_int(String) -> Result[Int, ParseError]` | convertit un texte en entier | accepte `[+-]chiffres`, avec espaces ou tabulations autour ; hors plage de Int ou autre texte : `Err` |
| `arg_count() -> Int` | nombre d'arguments du programme | le nom de l'exécutable n'est pas compté |
| `arg(Int) -> Option[String]` | argument n°i, à partir de 0 | `None` si i < 0 ou i ≥ arg_count() |
| `random_int(Int, Int) -> Int` | entier uniforme dans [a, b], bornes incluses | a > b : TOM-RUN-006 ; tirage sans biais |
| `min(Int, Int) -> Int` | plus petite valeur | — |
| `max(Int, Int) -> Int` | plus grande valeur | — |
| `int_to_float(Int) -> Float` (0.2, DR-03) | conversion exacte | — |
| `float_to_int(Float) -> Int` (0.2, DR-03) | troncature | NaN, infini ou valeur hors de `Int` : TOM-RUN-009 |
| `int_to_uint(Int) -> UInt` (0.2, DR-03) | conversion | `Int` négatif : TOM-RUN-009 |
| `uint_to_int(UInt) -> Int` (0.2, DR-03) | conversion | `UInt` > INT64_MAX : TOM-RUN-009 |
| `float_to_string(Float) -> String` (0.2, DR-03) | écriture décimale | la plus courte représentation qui relit la même valeur |
| `uint_to_string(UInt) -> String` (0.2, DR-03) | écriture décimale | — |
| `bool_to_string(Bool) -> String` (0.2, DR-03) | `"true"` ou `"false"` | — |
| `concat(String, String) -> String` (0.2, DR-03) | concaténation | — |
| `byte_len(String) -> Int` (0.2, DR-03) | longueur en octets | — |
| `parse_float(String) -> Result[Float, ParseError]` (0.2, DR-03) | convertit un texte en flottant | texte non convertible ou hors plage : `Err` |
| `bit_and(UInt, UInt) -> UInt` (0.2, DR-05) | `et` bit à bit | — |
| `bit_or(UInt, UInt) -> UInt` (0.2, DR-05) | `ou` bit à bit | — |
| `bit_xor(UInt, UInt) -> UInt` (0.2, DR-05) | `ou exclusif` bit à bit | — |
| `bit_not(UInt) -> UInt` (0.2, DR-05) | complément bit à bit | `bit_not(0)` = `UInt` max |
| `shl(UInt, UInt) -> UInt` (0.2, DR-05) | décalage à gauche | décalage ≥ 64 : TOM-RUN-010 |
| `shr(UInt, UInt) -> UInt` (0.2, DR-05) | décalage à droite | décalage ≥ 64 : TOM-RUN-010 |
| `array_new[T]() -> Array[T]` (0.3, DR-06) | tableau vide | — |
| `array_len[T](Array[T]) -> Int` (0.3, DR-06) | nombre d'éléments | rend `Int` (et non `UInt`, contrairement à l'ancien texte documentaire) |
| `array_push[T](Array[T], T) -> Array[T]` (0.3, DR-06) | tableau allongé d'un élément | ne modifie pas le tableau d'origine (sémantique de valeur) |

```tom
def main() -> Int:
    stdout_write("20 = ")
    stdout_write(to_string(4 * 5))
    stdout_write("\n")
    assert(abs(-5) == 5, "abs")
    assert(sqrt(16.0) == 4.0 and pow(2.0, 10.0) == 1024.0, "racine et puissance")
    assert(sin(0.0) == 0.0 and cos(0.0) == 1.0 and log(1.0) == 0.0, "trigonométrie")
    return 0
```

## 2.1 Les Result du prélude

`stdout_write`, `stdin_read_line` et `parse_int` rendent un `Result`, examiné avec `match` ou propagé avec `?`. Ignorer un `Result` est permis, mais produit l'avertissement **TOM-TYPE-007**, une fois par appel : le risque d'une erreur non traitée reste visible. `IoError` et `ParseError` sont opaques : on sait qu'une erreur a eu lieu, sans pouvoir encore l'inspecter.

```tom
def main() -> Int:
    match stdout_write("Bonjour\n"):
        Ok(_):
            return 0
        Err(_):
            return 1
```

## 2.2 Hasard (OD-067)

La graine de `random_int` est tirée de l'horloge au démarrage du programme. Pour rejouer exactement une exécution, par exemple pour un test, on fixe la variable d'environnement `TOM_SEED` à un entier : `TOM_SEED=42 build/tomc run jeu.tom`. Le générateur est splitmix64 ; le tirage par rejet garantit que chaque valeur de l'intervalle a la même probabilité.

## 2.3 Arguments du programme

```text
build/tomc run jeu.tom -- 30 humain      # arg(0) = "30", arg(1) = "humain"
./jeu 30 humain                          # exécutable produit par tomc build
```

## 2.5 Opérations fonctionnelles (0.6, DR-13, OD-076)

Onze fonctions génériques du prélude, nommées par opération et par
type (pas de surcharge en TOM) ; arguments de type explicites à
l'appel. La fonction reçue n'est jamais appelée sur `None` ou `Err`.

| Fonction | Sens |
|---|---|
| `map_option[T, U](Option[T], fn(T) -> U) -> Option[U]` | transforme la valeur si présente |
| `flat_map_option[T, U](Option[T], fn(T) -> Option[U]) -> Option[U]` | enchaîne un calcul optionnel |
| `filter_option[T](Option[T], fn(T) -> Bool) -> Option[T]` | conserve si le prédicat tient |
| `unwrap_or_option[T](Option[T], T) -> T` | valeur ou défaut (pure) |
| `map_result[T, U, E](Result[T, E], fn(T) -> U) -> Result[U, E]` | transforme le succès |
| `flat_map_result[T, U, E](Result[T, E], fn(T) -> Result[U, E]) -> Result[U, E]` | enchaîne |
| `map_error_result[T, E, F](Result[T, E], fn(E) -> F) -> Result[T, F]` | transforme l'erreur |
| `unwrap_or_result[T, E](Result[T, E], T) -> T` | valeur ou défaut (pure) |
| `map_array[T, U](Array[T], fn(T) -> U) -> Array[U]` | transforme chaque élément |
| `flat_map_array[T, U](Array[T], fn(T) -> Array[U]) -> Array[U]` | transforme et concatène |
| `filter_array[T](Array[T], fn(T) -> Bool) -> Array[T]` | conserve les éléments retenus |

Les trois lois des monades (identité gauche, identité droite,
associativité de `flat_map`) sont vérifiées par des tests de
propriétés. Toutes sont impures sauf les deux `unwrap_or`.

```tom
def main() -> Int:
    let a = [1, 2, 3, 4]
    let b = map_array[Int, Int](a, x => x * 10)
    let c = filter_array[Int](b, x => x > 20)
    let o = Some(2)
    let p = map_option[Int, Int](o, x => x + 1)
    if array_len[Int](c) == 2 and unwrap_or_option[Int](p, 0) == 3:
        return 0
    return 1
```

## 2.4 Ce que le prélude ne contient pas

- Pas de lecture de fichiers (`read_file`), ni de `Map`, `Set`, `Queue` ou `Stack` : ils attendent les modules (0.5) ou une décision sur les alias.
- Pas de `to_string` générique : il faudrait la surcharge, non ratifiée (OD-058) ; les noms distincts `uint_to_string`, `float_to_string` et `bool_to_string` existent depuis 0.2.
- Pas d'opérateurs bit à bit (`&`, `|`, `<<`…) : seuls les fonctions `bit_*` existent (DR-05, 0.2) ; les opérateurs restent une décision ouverte (OD-004).
- Pas de `array_get` : l'indexation `a[i]` le remplace depuis 0.3 (DR-06).

# 3. Mémoire (OD-010, DR-06)

Il n'y a pas de ramasse-miettes en 0.3. Les chaînes et les tableaux sont gérés par comptage de références : `let b = a` partage le stockage (compteur +1), une écriture dans un tableau partagé détache d'abord une copie (copie à l'écriture), une réaffectation ou une sortie de portée décrémente le compteur. Les littéraux de chaîne sont immortels. Limite 0.3 : les temporaires (résultats intermédiaires d'expressions, valeurs rendues puis ignorées) ne sont jamais libérés ; la mémoire est rendue au système à la fin du processus. Un programme qui appelle `to_string` dans une très longue boucle consomme donc de la mémoire proportionnellement. C'est une limite annoncée, pas une garantie du langage.

# 4. Catalogue proposé (non normatif)

Organisation des modules prévue par les documents de conception :

| Module | Responsabilité | Dépend de |
|---|---|---|
| `core` | types fondamentaux, conversions, assertions | surcharge ou noms (OD-058) |
| `collections` | `Array`, `Map`, `Set`, `Queue`, `Stack` | `Array` existe depuis 0.3 (DR-06) ; `Map`, `Set`, `Queue`, `Stack` attendent les alias (OD-005) |
| `text` | chaînes, Unicode, analyse et formatage | `parse_int` déjà disponible ; surcharge (OD-058) |
| `io` | fichiers, flux, chemins, erreurs | `stdin_read_line` déjà disponible ; effets (OD-006) |
| `math` | fonctions numériques et constantes | — |
| `time` | durées, instants, horloges | effets (OD-006) |
| `process` | arguments, environnement, code de sortie | `arg_count`/`arg` déjà disponibles ; modules (OD-014) |
| `sync` | mutex, atomiques, canaux | concurrence (OD-013) |
| `net` | sockets, HTTP | phase ultérieure |
| `crypto` | hachage via implémentation auditée | phase ultérieure |

Signatures prévues, recensées dans `spec/stdlib-api.toml` (notation documentaire, non compilable en 0.3 pour les fonctions qui n'existent pas encore) :

```tom-fragment
array_new[T]() -> Array[T]
array_len[T](items: Array[T]) -> Int
map_new[K, V]() -> Map[K, V]
parse_int(value: String) -> Result[Int, ParseError]
read_file(path: String) -> Result[Array[UInt], IoError]
monotonic_now() -> Instant
```

`array_new` et `array_len` existent depuis 0.3 (`array_len` rend `Int`, voir section 2) ; `array_get` n'existe plus, remplacé par l'indexation `a[i]`.

## 4.1 Besoins de SYBIL

Le moteur d'échecs SYBIL sert de programme de référence. Il exige des opérations bit à bit sur 64 bits (OD-004 : opérateurs ou fonctions `bit_and`, `popcount`, `trailing_zeros`…), des tableaux, des tables de hachage, la mesure du temps et des entrées-sorties ligne à ligne pour le protocole UCI. La lecture ligne à ligne (`stdin_read_line`), les fonctions `bit_*` et les tableaux existent désormais ; les tables de hachage et la mesure du temps manquent encore et elles fixent l'ordre des prochaines décisions. Aucune performance ni force de jeu ne sera annoncée sans mesure reproductible.

# 5. Ajouter une fonction à la bibliothèque

1. Ouvrir une décision dans `spec/OPEN_DECISIONS.md` : signature, comportement aux limites, erreurs.
2. Après ratification : l'ajouter à `spec/stdlib-api.toml` puis à `compiler/common/prelude.c`.
3. L'implémenter dans `runtime/tom_runtime.h`, en C11 standard.
4. Ajouter un test RUN et un test REJECT dans `tests/compiler/`, et l'opération à l'interpréteur de `scripts/fuzz_compiler.py`.
