title: TOM 0.1 — Bibliothèque standard
subtitle: Le prélude disponible en 0.1, son comportement exact, et le catalogue des modules prévus.
short: Bibliothèque standard
status: **Statut.** Seul le prélude 0.1 (section 2) est ratifié (OD-058, étendu par OD-066 et OD-067) et implémenté. Le catalogue de la section 4 reste une proposition de conception : ces fonctions n'existent pas encore et ne doivent pas être codées avant la ratification des décisions dont elles dépendent (génériques, alias, Option/Result manipulables).

# 1. Principes

- La bibliothèque est versionnée avec le langage.
- Chaque fonction publique a une signature exacte, un exemple, un cas d'erreur et un test exécuté.
- Les erreurs prévisibles sont des types (`Result`), pas des chaînes libres.
- Pas de surcharge en 0.1 : un nom désigne une seule fonction.
- Le backend C11 et le futur backend LLVM doivent avoir le même comportement observable.

# 2. Le prélude 0.1 (OD-058, OD-066)

Ces seize fonctions sont disponibles dans tout programme, sans `import` (il n'y a pas encore de modules). Un nom de l'utilisateur qui en reprend un le masque, avec l'avertissement TOM-NAME-003.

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

## 2.4 Ce que le prélude ne contient pas

- Pas de `to_string` pour `UInt`, `Float` ou `Bool` : il faudrait la surcharge ou des noms distincts, non ratifiés.
- Pas de lecture de fichiers ni de conversion vers `Float` (`read_file`, `parse_float`).
- Pas de concaténation de chaînes : `+` est réservé aux nombres (OD-050). On écrit plusieurs appels à `stdout_write`.

# 3. Mémoire (OD-010)

Il n'y a pas de ramasse-miettes en 0.1. Les chaînes produites par `to_string` et `stdin_read_line` sont allouées et rendues au système à la fin du processus. Un programme qui appelle `to_string` dans une très longue boucle consomme donc de la mémoire proportionnellement. C'est une limite annoncée, pas une garantie du langage.

# 4. Catalogue proposé (non normatif)

Organisation des modules prévue par les documents de conception :

| Module | Responsabilité | Dépend de |
|---|---|---|
| `core` | types fondamentaux, conversions, assertions | surcharge ou noms (OD-058) |
| `collections` | `Array`, `Map`, `Set`, `Queue`, `Stack` | génériques (OD-007), alias (OD-005) |
| `text` | chaînes, Unicode, analyse et formatage | `parse_int` déjà disponible ; surcharge (OD-058) |
| `io` | fichiers, flux, chemins, erreurs | `stdin_read_line` déjà disponible ; effets (OD-006) |
| `math` | fonctions numériques et constantes | — |
| `time` | durées, instants, horloges | effets (OD-006) |
| `process` | arguments, environnement, code de sortie | `arg_count`/`arg` déjà disponibles ; modules (OD-014) |
| `sync` | mutex, atomiques, canaux | concurrence (OD-013) |
| `net` | sockets, HTTP | phase ultérieure |
| `crypto` | hachage via implémentation auditée | phase ultérieure |

Signatures prévues, recensées dans `spec/stdlib-api.toml` (notation documentaire, non compilable en 0.1) :

```tom-fragment
array_new[T]() -> Array[T]
array_len[T](items: Array[T]) -> UInt
array_get[T](items: Array[T], index: UInt) -> Option[T]
map_new[K, V]() -> Map[K, V]
parse_int(value: String) -> Result[Int, ParseError]
read_file(path: String) -> Result[Array[UInt], IoError]
monotonic_now() -> Instant
```

## 4.1 Besoins de SYBIL

Le moteur d'échecs SYBIL sert de programme de référence. Il exige des opérations bit à bit sur 64 bits (OD-004 : opérateurs ou fonctions `bit_and`, `popcount`, `trailing_zeros`…), des tableaux, des tables de hachage, la mesure du temps et des entrées-sorties ligne à ligne pour le protocole UCI. Seule la lecture ligne à ligne existe désormais (`stdin_read_line`) ; les autres capacités manquent encore et elles fixent l'ordre des prochaines décisions. Aucune performance ni force de jeu ne sera annoncée sans mesure reproductible.

# 5. Ajouter une fonction à la bibliothèque

1. Ouvrir une décision dans `spec/OPEN_DECISIONS.md` : signature, comportement aux limites, erreurs.
2. Après ratification : l'ajouter à `spec/stdlib-api.toml` puis à `compiler/common/prelude.c`.
3. L'implémenter dans `runtime/tom_runtime.h`, en C11 standard.
4. Ajouter un test RUN et un test REJECT dans `tests/compiler/`, et l'opération à l'interpréteur de `scripts/fuzz_compiler.py`.
