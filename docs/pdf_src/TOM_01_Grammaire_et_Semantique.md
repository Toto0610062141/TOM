title: TOM 0.6 — Grammaire et sémantique
subtitle: Référence du langage tel qu'il est ratifié et compilé : lexique, indentation, grammaire, priorités, règles d'exécution.
short: Grammaire et sémantique
status: **Statut.** Ce document décrit le sous-ensemble 0.5 de TOM, ratifié le 9 décembre 2026 et entièrement implémenté par tomc 0.5. Les modules, les traits, les lambdas et l'égalité structurelle ont été ajoutés au jalon 0.5 (OD-070 à OD-073). Ce qui n'y figure pas n'existe pas encore dans le langage : les constructions évoquées dans les éditions antérieures (classes, exceptions, pipeline…) restent des propositions non ratifiées. Le registre des décisions (spec/OPEN_DECISIONS.md) fait foi.

# 1. Principes et lecture

TOM est un langage compilé, à typage statique, dont les blocs sont délimités par l'indentation. Le sous-ensemble 0.3 est volontairement petit : il couvre les fonctions, les variables, l'arithmétique vérifiée, les conditions, les boucles `while` et `for` sur tableau, `Option` et `Result` avec `match` et `?`, les types `enum` et `struct`, les tableaux `Array[T]`, les fonctions et types génériques, ainsi qu'une bibliothèque minimale (affichage, lecture au clavier, arguments, hasard, conversions, opérations bit à bit). Chaque règle de ce document est implémentée et couverte par au moins un test exécuté.

Conventions : « doit » exprime une règle obligatoire ; la mention OD-nnn renvoie à la décision correspondante du registre ; un code TOM-XXX-nnn désigne le diagnostic émis lorsque la règle est violée.

Préséance des sources (OD-061) : une décision ratifiée l'emporte sur les fichiers de `spec/`, qui l'emportent sur les documents TOM_01 à TOM_06, puis sur les éditions antérieures, archivées comme historiques.

# 2. Lexique

## 2.1 Fichier source

- Encodage UTF-8 strict ; une séquence invalide est refusée (TOM-LEX-003). Un BOM initial est ignoré.
- Fins de ligne LF ou CRLF ; un CR isolé est refusé (TOM-LEX-007).
- Les caractères de contrôle Unicode (catégorie Cc, hors tabulation, LF et CR) sont interdits partout, y compris dans les chaînes et les commentaires (TOM-LEX-007).
- Une fin de ligne est ajoutée implicitement à la fin du fichier si elle manque.
- Les espaces en fin de ligne sont ignorés.

## 2.2 Indentation (OD-018)

L'indentation est significative. Un niveau vaut exactement quatre espaces. Le lexer maintient une pile de largeurs et émet les marqueurs INDENT et DEDENT.

- Seuls les espaces sont admis dans l'indentation ; une tabulation y est refusée (TOM-LEX-002).
- La largeur doit être un multiple de 4 (TOM-LEX-002).
- L'indentation n'augmente que d'un niveau à la fois (TOM-LEX-002).
- Les lignes vides, d'espaces ou de commentaire seul n'affectent pas la pile.
- Entre parenthèses ou crochets, les fins de ligne et l'indentation sont ignorées : c'est le seul mécanisme de continuation (OD-023). Il n'existe pas de continuation par `\`.

```tom
def somme(a: Int,
          b: Int) -> Int:
    return a + b

def main() -> Int:
    # commentaire à n'importe quelle colonne
    return somme(1,
        2) - 3
```

Conséquence à connaître : une parenthèse jamais fermée transforme toute la suite du fichier en une seule ligne logique, ce qui ne produit qu'une seule erreur.

## 2.3 Commentaires (OD-019)

Un commentaire commence par `#` et s'étend jusqu'à la fin de la ligne. `##` et `###` sont des commentaires ordinaires en 0.3. `/* … */` n'est pas un commentaire : ces caractères sont lus comme des opérateurs.

## 2.4 Identifiants et mots-clés (OD-017, OD-024)

Un identifiant commence par une lettre ASCII ou `_`, puis contient lettres, chiffres et `_`. La casse est significative : `Def` est un identifiant, `def` un mot-clé. Les identifiants non ASCII ne sont pas admis en 0.3 ; le texte non ASCII reste libre dans les chaînes et les commentaires.

{{KEYWORDS}}

Un mot réservé utilisé comme nom est refusé par TOM-PARSE-004 ; `fn` et `function` reçoivent une aide qui renvoie vers `def`.

## 2.5 Littéraux

| Forme | Exemples | Règle |
|---|---|---|
| Entier décimal | `0`, `42`, `1_000` | `_` admis uniquement entre deux chiffres ; pas de suffixe (OD-020) |
| Entier hexadécimal / binaire (0.2) | `0xFF`, `0b101` | préfixes `0x` et `0b` (casse mixte) ; `0o` refusé ; `_` admis entre deux chiffres (DR-05) |
| Flottant | `0.5`, `3.0`, `1_000.25`, `1.0e-9` | chiffres des deux côtés du point ; exposant `[eE][+-]?chiffres` admis en 0.2 seulement après une partie fractionnaire (`1e3` refusé, écrire `1.0e3`) ; `2.` se lit `2` puis `.` |
| Chaîne | `"Bonjour"`, `"a\tb"` | une seule ligne ; échappements `\\` `\"` `\n` `\r` `\t` seulement (TOM-LEX-005) ; pas d'interpolation : `#{x}` est du texte (OD-022) |
| Booléen | `true`, `false` | en minuscules |

Le signe moins n'appartient pas au littéral : c'est un opérateur. Pour permettre `-9223372036854775808`, un moins appliqué directement à un littéral entier est traité comme un littéral négatif (OD-020). Un littéral numérique collé à une lettre (`12abc`, `0o17`, `1e3`) est refusé par TOM-LEX-006.

# 3. Grammaire

La grammaire suivante est celle de `spec/grammar.ebnf`, reproduite automatiquement. Les marqueurs NEWLINE, INDENT, DEDENT et EOF proviennent du lexer.

{{GRAMMAR}}

Points structurants :

- Le niveau fichier ne contient que des déclarations de fonction et de type (`enum`, `struct`) (OD-026). Une instruction hors fonction est refusée (TOM-PARSE-001).
- Une instruction par ligne, sans `;` (OD-025).
- Un bloc n'est jamais vide ; il commence à la ligne suivant le `:` (OD-028, TOM-PARSE-005).
- Les fonctions imbriquées sont refusées (OD-027, TOM-PARSE-004).
- Une affectation peut viser un nom de variable, un accès membre (`p.x`) ou une indexation (`a[i]`), éventuellement chaînés (`a[i].x`) ; jamais un appel ni `?` (OD-029, TOM-PARSE-002). L'affectation composée (`+=`, `-=`, `*=`, `/=`, `%=`) est admise sur ces trois formes.
- Les littéraux de tableau `[1, 2]` sont admis (OD-034, DR-06) : éléments de même type ; `[]` vide exige un type attendu, sinon TOM-TYPE-009.
- `match` (OD-064, DR-02) : `match expression:` puis, indentées, des branches `motif:` suivies de leur bloc ; motifs `Some(x)`, `None`, `Ok(x)`, `Err(e)`, `_`, variants utilisateur, motifs struct positionnels, motifs imbriqués et motifs littéraux ; `case` reste réservé.

```tom-rejet TOM-PARSE-005
def main() -> Int:
    if true: return 0
    return 1
```

# 4. Expressions et priorités

La table des priorités (OD-003) est ratifiée telle que dans `spec/operators.toml` ; le niveau le plus élevé lie le plus fort.

{{PRECEDENCE}}

- Les comparaisons ne s'enchaînent pas : `a < b < c` est refusé (TOM-PARSE-003) ; écrire `a < b and b < c`.
- `not` lie plus fort que `==` : `not a == b` se lit `(not a) == b` (OD-032).
- `&&`, `||`, `!`, `~`, `&`, `|`, `^` n'existent pas (TOM-LEX-001) ; les mots `and`, `or` et `not` les remplacent.

```tom
def main() -> Int:
    let a = 1 + 2 * 3 - 4 / 2 % 3
    let b = not false and 1 < 2 or false
    assert(a == 5 and b, "priorités")
    return 0
```

# 5. Déclarations et portées

## 5.1 Fonctions

```tom-fragment
pub def nom(p1: Type1, p2: Type2) -> TypeRetour:
    corps
```

- Les types des paramètres sont obligatoires. Un type de retour omis vaut `Unit` (OD-039).
- Les paramètres sont immuables.
- `pub` est accepté mais sans effet en 0.3 : il n'y a qu'un fichier et pas de modules.
- Toutes les fonctions du fichier sont visibles partout, avant comme après leur déclaration : la récursion mutuelle est permise (OD-045).
- Une fonction générique déclare ses paramètres de type entre crochets après son nom (`def identite[T](x: T) -> T:`) et s'appelle avec des arguments de type explicites (`identite[Int](42)`) ; un appel sans crochets est refusé (TOM-TYPE-014, OD-007).

## 5.2 Types utilisateur : `enum` et `struct` (DR-02, 0.3)

```tom
enum Coup:
    Prendre(Int)
    Abandonner

struct Point:
    x: Int
    y: Int

def main() -> Int:
    let c = Prendre(3)
    let p = Point(1, 2)
    match c:
        Prendre(n):
            assert(n + p.x == 4, "Prendre(3) et Point(1, 2)")
        Abandonner:
            return 1
    return 0
```

- `enum Nom:` déclare des variants, avec 0 à n charges positionnelles ; un variant sans charge s'utilise nu comme valeur (`Abandonner`), un variant avec charges se construit par appel (`Prendre(3)`).
- `struct Nom:` déclare des champs `nom: Type` ; le constructeur est positionnel, dans l'ordre des champs (`Point(1, 2)`) ; l'accès membre s'écrit `p.x`, l'affectation `p.x = 5` et `p.x += 1`.
- Les types génériques s'écrivent de la même façon (`struct Pile[T]:`, `enum Boite[T]:`) ; leurs constructeurs exigent les crochets explicites, même quand le type attendu est connu (`Pile[Int]([1])`, jamais `Pile([1])` — amendement du 9 décembre 2026, TOM-TYPE-014, OD-007). Seuls font exception le variant nu d'un `enum` générique et les motifs de `match`, qui n'ont pas de syntaxe de crochets : leur type est déduit du contexte.
- Les noms de types sont uniques dans le fichier, les noms de variants uniques dans tout le fichier (TOM-NAME-005).

## 5.3 Tableaux et `for` (DR-06, 0.3)

```tom
def main() -> Int:
    let a = [1, 2, 3]
    let mut total = 0
    for n in a:
        total += n
    assert(total == 6 and a[0] == 1, "somme et indexation")
    return 0
```

- `Array[T]` est un tableau à sémantique de valeur : `let b = a` partage le stockage, mais `b[0] = 9` ne modifie jamais `a` (copie à l'écriture).
- Indexation `a[i]`, `i: Int` ; hors bornes : erreur d'exécution TOM-RUN-008, code 101. Affectation indexée `a[i] = v` et composée `a[i] += v` admises.
- `for x in tableau` : `x` est une liaison immuable, élément par élément, dans l'ordre ; le tableau et sa longueur sont figés à l'entrée de la boucle. `for` sur un autre type est refusé (TOM-TYPE-001).

## 5.4 Variables

`let x = valeur` crée une liaison immuable ; `let mut x = valeur` une liaison réassignable (OD-036). Une annotation de type est facultative : `let x: UInt = 3`.

```tom-rejet TOM-MUT-001
def main() -> Int:
    let value = 10
    value = 11
    return 0
```

## 5.5 Portées (OD-044, OD-045)

- Chaque bloc (`if`, `elif`, `else`, `while`, branche de `match`) ouvre une portée ; le nom lié par un motif n'existe que dans sa branche. Les paramètres et le corps d'une fonction forment une seule portée.
- Une variable est visible à partir de l'instruction qui suit sa déclaration. Dans `let x = x + 1`, le `x` de droite désigne donc une liaison englobante.
- Déclarer deux fois un nom dans la même portée est une erreur (TOM-NAME-002), y compris un `let` qui reprend un paramètre.
- Masquer un nom d'une portée englobante, y compris une fonction ou une fonction de la bibliothèque, produit un avertissement (TOM-NAME-003).

```tom
def main() -> Int:
    let x = 10
    if true:
        let x = x + 5
        assert(x == 15, "x interne")
    assert(x == 10, "x externe inchangé")
    return 0
```

# 6. Instructions

- `return` est explicite (OD-038). Une fonction non `Unit` doit rendre une valeur sur tous les chemins (TOM-TYPE-004). Une boucle `while true` sans fin normale satisfait cette règle ; depuis 0.2, une boucle `while true` contenant un `break` qui la vise peut se terminer et ne la satisfait plus.
- Les conditions de `if`, `elif` et `while` sont de type `Bool` ; aucune conversion implicite (TOM-TYPE-002).
- `for x in tableau` parcourt un `Array[T]` (section 5.3) ; `break` et `continue` ciblent la boucle `while` ou `for` qui les contient lexicalement (DR-04, 0.2 ; hors boucle : TOM-PARSE-007).
- `match` examine une valeur de n'importe quel type (section 6.1).
- Une expression seule est une instruction (appel le plus souvent).

```tom
def premier_multiple(n: Int) -> Int:
    let mut k = 1
    while true:
        if k % n == 0 and k > 100:
            return k
        k += 1

def main() -> Int:
    assert(premier_multiple(7) == 105, "105")
    return 0
```

## 6.1 match (OD-064, OD-065, DR-02)

`match` est une instruction. Elle doit couvrir tous les cas (TOM-TYPE-011) : `Some` et `None` pour un `Option`, `Ok` et `Err` pour un `Result`, tous les variants (ou `_`) pour un `enum`, un motif struct ou `_` pour un `struct`. Un motif invalide est refusé (TOM-TYPE-012) ; un bras redondant (motif déjà couvert, ou bras après `_`) produit l'avertissement TOM-LINT-005, non bloquant. Règle conservative : un bras à sous-motif littéral ne couvre pas le variant, `_` reste exigé ; un motif littéral ne couvre jamais à lui seul son type. Dans un motif, `_` à la place du nom ignore la valeur : `Err(_)`.

```tom
def lire_entier() -> Option[Int]:
    match stdin_read_line():
        Ok(ligne):
            match parse_int(ligne):
                Ok(n):
                    return Some(n)
                Err(_):
                    return None
        Err(_):
            return None

def main() -> Int:
    stdout_write("Un nombre ? ")
    match lire_entier():
        Some(n):
            stdout_write(to_string(n * 2))
        None:
            stdout_write("ce n'est pas un entier")
    stdout_write("\n")
    return 0
```

```tom-rejet TOM-TYPE-011
def f(o: Option[Int]) -> Int:
    match o:
        Some(x):
            return x
    return 0

def main() -> Int:
    return f(None)
```

# 7. Règles d'exécution

## 7.1 Ordre d'évaluation (OD-048)

Les arguments et les opérandes sont évalués de gauche à droite. `and` et `or` n'évaluent leur opérande droit que si nécessaire.

## 7.2 Arithmétique entière (OD-001, OD-053, OD-002)

- Tout dépassement de `Int` ou `UInt` arrête le programme (TOM-RUN-001). Il n'existe pas d'option globale qui changerait ce comportement ; une syntaxe de « wrapping » explicite par opération reste à définir.
- `/` et `%` tronquent vers zéro ; le reste a le signe du dividende : `-7 / 2 == -3`, `-7 % 2 == -1`, `7 % -2 == 1`.
- Une division ou un reste entier par zéro arrête le programme (TOM-RUN-002). `INT_MIN / -1` est un dépassement.
- `UInt` n'a pas de moins unaire ; `0 - 1` en `UInt` est un dépassement.

## 7.3 Flottants

`Float` suit IEEE-754 binary64 : `1.0 / 0.0` vaut l'infini, `0.0 / 0.0` vaut NaN, `NaN != NaN`, `-0.0 == 0.0`. `%` n'est pas défini sur `Float`.

## 7.4 Point d'entrée (OD-040)

Un programme contient `def main() -> Int`, sans paramètre (TOM-NAME-004 s'il manque, TOM-TYPE-008 si la signature diffère). La valeur rendue devient le code de sortie du processus ; elle doit être comprise entre 0 et 255 (sinon TOM-RUN-004).

## 7.5 Erreurs d'exécution

Une erreur d'exécution vide la sortie standard, écrit sur la sortie d'erreur un message de la forme `fichier.tom:ligne:colonne: erreur d'exécution[TOM-RUN-00n]: …`, puis termine le processus avec le code **101**.

```tom
def fact(n: Int) -> Int:
    if n <= 1:
        return 1
    return n * fact(n - 1)

def main() -> Int:
    # fact(20) tient dans Int ; fact(21) provoquerait TOM-RUN-001.
    assert(fact(20) == 2432902008176640000, "20!")
    return 0
```

# 8. Ce qui n'est pas dans TOM 0.3

Les constructions suivantes apparaissent dans les éditions antérieures mais ne sont pas ratifiées. Le compilateur les refuse explicitement plutôt que de les interpréter.

| Construction | État | Diagnostic |
|---|---|---|
| `case`, classes, traits, `import`, `const`… | mots réservés | TOM-PARSE-004 |
| Lambdas, pipeline `\|>`, intervalles `..` | non ratifiés | TOM-LEX-001 ou TOM-PARSE-001 |
| Fonctions comme valeurs, `+` unaire, `-` sur `UInt`, `==` sur `Option`, `Result`, `enum`, `struct`, `Array` | refusés au typage | TOM-TYPE-006 ou TOM-TYPE-001 |
| `match` comme expression | non ratifié | TOM-TYPE-006 ou TOM-PARSE-001 |
| Opérateurs bit à bit et décalages (`&`, `\|`, `<<`…) | OD-004 ouvert (fonctions `bit_*` en 0.2) | TOM-LEX-001 |
| Exceptions `try/catch` | OD-052 ouvert | TOM-PARSE-004 |
| Contrats `requires/ensures` | OD-012, OD-056 ratifiés, spécifiés et implémentés au jalon 0.4 (`spec/contracts.toml`) | TOM-TYPE-016/017/018, TOM-RUN-011, TOM-VERIFY-002 |

# 9. Décisions encore ouvertes

{{OPEN}}

# 10. Jalon 0.6 — FFI et modules non sûrs (OD-079)

Un module peut appeler des fonctions C, à trois conditions, toutes
vérifiées statiquement : le fichier commence par la ligne
`unsafe module` (TOM-PARSE-011 ailleurs) ; les fonctions externes
sont déclarées par `extern def`, sans corps, avec des types à
représentation C directe seulement (`Int`, `UInt`, `Float`, `Bool`,
`Unit` — TOM-TYPE-023 sinon) ; et chaque appel se fait dans un bloc
`unsafe:` (TOM-TYPE-021 sinon). Déclaration ou bloc dans un module
non déclaré : TOM-TYPE-022. Les symboles sont fournis à l'édition de
liens par `tomc build --link <fichier>`.

```tom
unsafe module

extern def c_compteur() -> Int

def main() -> Int:
    let mut n = 0
    unsafe:
        n = c_compteur()
    if n < 0:
        return 1
    return 0
```
