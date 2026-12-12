title: TOM 0.6 — Bibliothèque standard
subtitle: Le prélude disponible en 0.5, les modules de la bibliothèque standard écrite en TOM, et le catalogue des modules prévus.
short: Bibliothèque standard
status: **Statut.** Le prélude (section 2) est ratifié (OD-058, étendu par OD-066 et OD-067, puis DR-03, DR-05 et DR-06) et implémenté ; le jalon 0.5 y ajoute huit primitives (fichiers, octets, horloge monotone) et les modules écrits en TOM `std.text`, `std.collections`, `std.io`, `std.time` (`spec/stdlib-api.toml`). La version 1.4 (OD-098) y ajoute six primitives de système de fichiers (section 2.6) et trois modules écrits en TOM : `std.json`, `std.path`, `std.fs` (section 3). La version 1.5 (OD-100) y ajoute douze primitives (section 2.7 : onze fonctions libm et l'horloge temps réel), deux modules écrits en TOM — `std.math`, `std.encoding` — et l'extension civile de `std.time` (section 3.4) ; `std.regex`, `std.process` et `std.env` sont reportés par décision motivée (OD-100 points 8 à 10). La version 1.6 y ajoute un module écrit en TOM, `std.flow` — TOM Flow, la bibliothèque de confort et de composition (section 3.5) — sans aucune primitive ni règle du langage nouvelle. Le catalogue de la section 5 reste une proposition de conception pour ce qui n'a pas été réalisé depuis : ces fonctions n'existent pas encore et ne doivent pas être codées avant la ratification des décisions dont elles dépendent (alias, Option/Result manipulables).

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

## 2.6 Primitives de système de fichiers (1.4, OD-098)

Six primitives impures, disponibles sans `import` comme tout le
prélude ; elles étendent la couche de 0.5 (contenu des fichiers) au
système de fichiers lui-même. Aucune ne crashe sur un chemin absent :
les interrogations rendent `false`, les opérations un `Err(IoError)`.

| Fonction | Rôle | Comportement aux limites |
|---|---|---|
| `path_exists(String) -> Bool` | un élément existe-t-il à ce chemin ? | `false` si absent, et `false` sur toute erreur d'interrogation (indistinguables) |
| `path_is_dir(String) -> Bool` | le chemin désigne-t-il un répertoire ? | `false` si absent, fichier ordinaire ou erreur |
| `list_dir(String) -> Result[Array[String], IoError]` | noms des entrées d'un répertoire | noms seuls, sans préfixe ; `.` et `..` exclus ; tri par ordre d'octets croissant (déterministe) ; absent, non-répertoire ou illisible : `Err` |
| `create_dir(String) -> Result[Unit, IoError]` | crée un répertoire | **un seul niveau** ; cible existante, parent absent ou accès refusé : `Err` |
| `remove_file(String) -> Result[Unit, IoError]` | supprime un fichier | absent, répertoire ou accès refusé : `Err` |
| `remove_dir(String) -> Result[Unit, IoError]` | supprime un répertoire vide | absent, non-répertoire, non vide ou accès refusé : `Err` |

```tom
def main() -> Int:
    assert(path_exists("build") or not path_exists("build"), "booléen")
    assert(not path_is_dir("inexistant-1-4"), "absent : pas un répertoire")
    match list_dir("inexistant-1-4"):
        Ok(_):
            return 1
        Err(_):
            return 0
```


## 2.7 Primitives mathématiques et horloge temps réel (1.5, OD-100)

Douze primitives [prelude_1_5], disponibles sans `import`. Onze sont
pures et reprennent la sémantique IEEE-754 / libm des fonctions de
0.1 (`sqrt`, `sin`, `cos`, `log`, `pow`) : `exp(Float) -> Float`,
`tan(Float) -> Float`, `asin(Float) -> Float`, `acos(Float) ->
Float`, `atan(Float) -> Float`, `atan2(Float, Float) -> Float`,
`hypot(Float, Float) -> Float`, `floor(Float) -> Float`,
`ceil(Float) -> Float`, `trunc(Float) -> Float`, `round(Float) ->
Float`. Elles sont des primitives et non des dérivations en TOM :
`floor` et consorts doivent rendre un `Float` pour toute entrée
(infinis et NaN compris), ce que `float_to_int` — qui lève
TOM-RUN-009 hors plage — ne permet pas ; `exp` par `pow(e, x)`
subirait un double arrondi. La douzième, impure, est
`realtime_ns() -> Int` : nanosecondes de l'horloge temps réel
(CLOCK_REALTIME) depuis l'époque Unix, au précédent de
`monotonic_ns` (0.5).

```tom
def main() -> Int:
    assert(floor(2.7) == 2.0 and ceil(2.1) == 3.0, "arrondis")
    assert(round(2.5) == 3.0 and round(-2.5) == -3.0, "demis : en s'éloignant de zéro")
    assert(trunc(-2.7) == -2.0, "troncature")
    return 0
```


# 3. Les modules 1.4 : std.json, std.path, std.fs (OD-098)

Trois modules écrits en TOM, embarqués dans tomc et importables par
`import std.json`, `import std.path`, `import std.fs`. Signatures et
sémantiques normatives : `spec/stdlib-api.toml`, sections
[prelude_1_4] et [stdlib_1_4].

## 3.1 std.json — analyse et génération JSON

```text
enum JsonValue (Null, Boolean(Bool), Integer(Int), Floating(Float),
                Text(String), List(Array[JsonValue]),
                Object(Array[JsonEntry]))
struct JsonEntry (key: String, value: JsonValue)
struct JsonError (offset: Int, message: String)
parse(String) -> Result[JsonValue, JsonError]
stringify(JsonValue) -> String
pretty(JsonValue) -> String
get(JsonValue, String) -> Option[JsonValue]
has(JsonValue, String) -> Bool
as_int / as_float / as_string / as_bool(JsonValue) -> Option[...]
```

Un objet JSON est un `Array[JsonEntry]` **dans l'ordre du texte
source** ; les clés dupliquées sont conservées, `get` et `has`
portent sur la première occurrence, et la recherche est linéaire.
Deux variants pour les nombres : un littéral entier qui tient dans
`Int` devient `Integer` (exact) ; un littéral avec fraction ou
exposant devient `Floating` ; un littéral entier hors plage de
`Int` devient `Floating` par conversion (approximation documentée,
jamais d'échec) ; une magnitude qui dépasse `Float` est une erreur
de parse. `parse` suit la grammaire stricte RFC 8259, borne la
profondeur d'imbrication à 128 niveaux, et rend tout échec en valeur
: `Err(JsonError)` où `offset` est l'indice d'octet du point de
détection et `message` un texte français stable par catégorie —
aucune entrée ne provoque de crash. `stringify` émet la forme
compacte ; un `Floating` non fini (NaN, ±infini, constructible à la
main, jamais produit par `parse`) est émis `null`. Aller-retour
garanti et testé : pour toute valeur `v` produite par `parse`,
`parse(stringify(v)) == v` — y compris pour les `Floating` entiers,
réémis avec « .0 » pour être relus comme `Floating`. `pretty`
indente de deux espaces par niveau, sans retour à la ligne final ;
les conteneurs vides sont émis `{}` et `[]`. Toutes les fonctions
de `std.json` sont pures.

```tom
import std.json

def main() -> Int:
    match json.parse("{\"a\": 1, \"b\": [true, 2.5]}"):
        Ok(v):
            let _r = stdout_write(concat(json.stringify(v), "\n"))
            return 0
        Err(e):
            let _r = stdout_write(concat("erreur ", e.message))
            return 1
```

## 3.2 std.path — chemins POSIX, purement lexical

```text
join(String, String) -> String
normalize(String) -> String
filename(String) -> String
dirname(String) -> String
extension(String) -> String
stem(String) -> String
```

Aucune fonction n'accède au système de fichiers : ce sont des
fonctions pures sur les chaînes, séparateur « / », le caractère
« \ » étant un caractère ordinaire. La sémantique **Windows n'est
pas promise** (écart assumé à la feuille de route : la plateforme
de référence de TOM est Linux). `normalize` élimine les composants
vides et « . », résout « .. » contre le composant précédent (conservé
en tête d'un chemin relatif, éliminé à la racine d'un chemin
absolu) ; un chemin relatif qui se réduit à rien donne « . ».
`extension` et `stem` portent sur `filename` : un point en première
position (fichier caché) ou en dernière position ne forme pas
d'extension. Exemples figés par la spécification :
`normalize("a/b/../c")` = `"a/c"`, `dirname("/c.txt")` = `"/"`,
`extension("archive.tar.gz")` = `"gz"`, `stem(".bashrc")` =
`".bashrc"`.

```tom
import std.path

def main() -> Int:
    assert(path.normalize("a//b/./c") == "a/b/c", "normalize")
    assert(path.join("a/b", "c.txt") == "a/b/c.txt", "join")
    assert(path.extension("a/b.txt") == "txt", "extension")
    assert(path.stem("a/b.txt") == "b", "stem")
    return 0
```

## 3.3 std.fs — le système de fichiers en TOM

```text
exists(String) -> Bool
is_dir(String) -> Bool
read_text(String) -> Result[String, IoError]
write_text(String, String) -> Result[Unit, IoError]
read_bytes(String) -> Result[Array[UInt], IoError]
write_bytes(String, Array[UInt]) -> Result[Unit, IoError]
read_dir(String) -> Result[Array[String], IoError]
make_dir(String) -> Result[Unit, IoError]
delete_file(String) -> Result[Unit, IoError]
delete_dir(String) -> Result[Unit, IoError]
```

Enveloppes TOM des primitives du prélude : contenu (0.5) pour
`read_text`/`write_text`/`read_bytes`/`write_bytes` — mêmes
sémantiques que `std.io`, qui reste inchangé et équivalent — et
primitives 1.4 pour les six autres. Toutes sont impures. Les noms
des enveloppes ne reprennent jamais le nom de la primitive
enveloppée (OD-098 point 9) : une fonction de module masque la
fonction du prélude de même nom dans tout le module (TOM-NAME-003)
et s'appellerait elle-même ; d'où `read_dir` pour `list_dir`,
`make_dir` pour `create_dir`, `delete_file` pour `remove_file`,
`delete_dir` pour `remove_dir` — précédent `std.io` (`read_text`
pour `read_file_text`). Limites : `make_dir` crée un seul niveau ;
`delete_dir` ne supprime qu'un répertoire vide ; `read_dir` rend
les noms triés par ordre d'octets, pas dans l'ordre du système de
fichiers.

```tom
import std.fs

def main() -> Int:
    match fs.make_dir("exemple-1-4"):
        Ok(_):
            let ok = fs.is_dir("exemple-1-4")
            match fs.delete_dir("exemple-1-4"):
                Ok(_):
                    if ok:
                        return 0
                    return 1
                Err(_):
                    return 1
        Err(_):
            return 1
```

## 3.4 Les modules 1.5 : std.math, std.encoding, std.time étendu (OD-100)

Trois modules écrits en TOM, au même régime que ceux de la 1.4
(catalogue `spec/stdlib-api.toml` [stdlib_1_5], corpus
`tests/stdlib` sur les deux backends).

- `std.math` (nouveau, pur) : `pi()`, `e()`, `tau()` — des
  fonctions, TOM n'ayant pas de constantes de module —, `log10`,
  `log2` (dérivés de `log`, perte bornée à quelques ulp documentée),
  `abs_float`, `min_float`, `max_float` (NaN propagé), `clamp`,
  `to_radians`, `to_degrees`, `is_nan`, `is_inf`, `is_finite`,
  `gcd`, `lcm` (signes ignorés, `gcd(0, 0) = 0`, débordements en
  TOM-RUN-001, jamais silencieux). Les fonctions libm de la
  section 2.7 sont celles du prélude, utilisées sous leur nom, non
  ré-enveloppées (masquage TOM-NAME-003, précédent OD-098 point 9).
- `std.encoding` (nouveau, pur) : `hex_encode`, `hex_decode`,
  `base64_encode`, `base64_decode` (RFC 4648, alphabet standard,
  avec padding) sur `Array[UInt]`, plus les enveloppes `*_string`.
  Tout décodage invalide rend `None` — erreurs en valeur, aucun
  crash. Aller-retour vérifié par le corpus, octets non-ASCII
  compris.
- `std.time` (étendu, API 0.5 inchangée) : l'horloge murale
  s'ajoute à l'horloge monotone — `WallTime` (distinct d'`Instant`),
  `wall_now()`, conversion civile `to_civil` / `from_civil`
  (algorithme de Hinnant en TOM pur), `format_iso` (« 2026-12-12T03:08:34Z »)
  et `format_duration`. **UTC seulement** : les fuseaux horaires
  sont hors périmètre, et le domaine représentable est borné par
  les nanosecondes de `Int` (environ les années 1677 à 2262).

`std.collections` (0.5) est audité et consigné sain ; il reçoit un
corpus `tests/stdlib/collections` qui le couvre au même niveau que
les modules 1.4. `std.regex`, `std.process` et `std.env` sont
**reportés** par OD-100 (points 8 à 10) : moteur d'expressions
régulières à concevoir, surface impure de processus non spécifiée,
modèle d'environnement à trancher — un report justifié plutôt qu'un
module bâclé.

## 3.5 Le module 1.6 : std.flow — TOM Flow (cahier 0.2, D1–D10)

Un module écrit en TOM, au même régime que ceux des 1.4 et 1.5
(catalogue `spec/stdlib-api.toml` [stdlib_flow], corpus
`tests/stdlib/flow` F01–F12 sur les deux backends) : la
bibliothèque de confort et de composition, issue du cahier des
charges TOM Flow 0.1/0.2 et des arbitrages D1–D10. Règles du
module : immutabilité stricte (aucune variante mutante), un seul
nom par opération, erreurs en valeurs (`Option`/`Result`).

- **Core** : `where` (filtrage, délègue à `filter_array` du
  prélude), `map` (transformation, délègue à `map_array`),
  `first`, `last` (tableau vide : `None`), `each` (parcours
  terminal pour agir).
- **Tri** : le trait `Ordre` (`compare` rend négatif, zéro ou
  positif ; implémentations `Int`, `Float`, `String` fournies par
  le module) et `sort_by` (tri croissant par clé extraite, stable,
  entrée inchangée).
- **Regroupement** : la struct générique `Groupe[K, T]` (champs
  `cle` et `elements`), le trait `Egalite` (implémentations `Int`
  et `String` fournies par le module) et `group_by` — groupes dans
  l'ordre de première apparition de leur clé, éléments dans
  l'ordre d'origine. `count_by` rend des `Groupe[K, Int]` : chaque
  groupe y regroupe les **positions** (indices dans l'entrée) des
  éléments de sa clé, et l'effectif d'une clé est la longueur de
  son tableau `elements`, égale à la taille du groupe `group_by`
  correspondant.
- **Données** : `render` (rendu texte : éléments convertis par
  `std.text.Affichable`, joints par un séparateur, texte
  seulement), `sum_int`, `sum_float`, `mean` (tableau vide :
  `None`), et les passerelles `read_json` / `write_json` sous
  l'erreur unifiée `DataError` — variants `Fichier(IoError, String)`
  et `Json(JsonError, String)`, qui portent l'erreur d'origine
  elle-même et le chemin en cause.

Reportés par décision : `drop`, `min_opt`/`max_opt` et le nom
`grab` (réservé). Limite connue, qui relève du compilateur et non
de la bibliothèque : une clé ou un élément de regroupement de type
struct défini par l'utilisateur n'est générable que sur le
backend C11 (le backend LLVM refuse les structs génériques à
argument de type struct, TOM-BUILD-004, frontière OD-078).

# 4. Mémoire (OD-010, DR-06)

Il n'y a pas de ramasse-miettes en 0.3. Les chaînes et les tableaux sont gérés par comptage de références : `let b = a` partage le stockage (compteur +1), une écriture dans un tableau partagé détache d'abord une copie (copie à l'écriture), une réaffectation ou une sortie de portée décrémente le compteur. Les littéraux de chaîne sont immortels. Limite 0.3 : les temporaires (résultats intermédiaires d'expressions, valeurs rendues puis ignorées) ne sont jamais libérés ; la mémoire est rendue au système à la fin du processus. Un programme qui appelle `to_string` dans une très longue boucle consomme donc de la mémoire proportionnellement. C'est une limite annoncée, pas une garantie du langage.

# 5. Catalogue proposé (non normatif)

Organisation des modules prévue par les documents de conception :

| Module | Responsabilité | Dépend de |
|---|---|---|
| `core` | types fondamentaux, conversions, assertions | surcharge ou noms (OD-058) |
| `collections` | `Array`, `Map`, `Set`, `Queue`, `Stack` | `Array` existe depuis 0.3 (DR-06) ; `Map`, `Set`, `Queue`, `Stack` attendent les alias (OD-005) |
| `text` | chaînes, Unicode, analyse et formatage | `parse_int` déjà disponible ; surcharge (OD-058) ; **réalisé en partie en 1.4** : l'analyse et le formatage JSON vivent dans `std.json` (section 3.1) |
| `io` | fichiers, flux, chemins, erreurs | **réalisé** : contenu des fichiers en 0.5 (`std.io`, primitives `read_file` et consorts), système de fichiers en 1.4 (`std.fs`, section 3.3) et chemins lexicaux en 1.4 (`std.path`, section 3.2) ; les flux restent proposés |
| `math` | fonctions numériques et constantes | **réalisé en 1.5** : primitives libm [prelude_1_5] (section 2.7) et module `std.math` (section 3.4) |
| `time` | durées, instants, horloges | **réalisé** : horloge monotone en 0.5 (`std.time`), horloge murale et temps civil UTC en 1.5 (section 3.4) ; fuseaux horaires non traités |
| `process` | arguments, environnement, code de sortie | `arg_count`/`arg` déjà disponibles ; module **reporté en 1.5** (OD-100 point 9 : surface impure non spécifiée) |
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

`array_new` et `array_len` existent depuis 0.3 (`array_len` rend `Int`, voir section 2) ; `array_get` n'existe plus, remplacé par l'indexation `a[i]`. `read_file` existe depuis 0.5 comme primitive du prélude (contenu en octets) ; `monotonic_now` n'existe pas sous ce nom : l'horloge monotone est la primitive `monotonic_ns` (0.5), exposée par `std.time`. `map_new` reste proposé (OD-005).

## 5.1 Besoins de SYBIL

Le moteur d'échecs SYBIL sert de programme de référence. Il exige des opérations bit à bit sur 64 bits (OD-004 : opérateurs ou fonctions `bit_and`, `popcount`, `trailing_zeros`…), des tableaux, des tables de hachage, la mesure du temps et des entrées-sorties ligne à ligne pour le protocole UCI. La lecture ligne à ligne (`stdin_read_line`), les fonctions `bit_*` et les tableaux existent désormais ; les tables de hachage et la mesure du temps manquent encore et elles fixent l'ordre des prochaines décisions. Aucune performance ni force de jeu ne sera annoncée sans mesure reproductible.

# 6. Ajouter une fonction à la bibliothèque

1. Ouvrir une décision dans `spec/OPEN_DECISIONS.md` : signature, comportement aux limites, erreurs.
2. Après ratification : l'ajouter à `spec/stdlib-api.toml` puis à `compiler/common/prelude.c`.
3. L'implémenter dans `runtime/tom_runtime.h`, en C11 standard.
4. Ajouter un test RUN et un test REJECT dans `tests/compiler/`, et l'opération à l'interpréteur de `scripts/fuzz_compiler.py`.
