# TOM — Kit d'apprentissage complet (fichier unique)
_Langage TOM 1.6, compilateur tomc 2.0.0. Document assemblé pour être lu par une IA : il contient, dans l'ordre, le guide de lecture, la carte du langage, le cours complet « Apprendre TOM », les documents normatifs de la spécification, et des programmes d'exemple vérifiés par le compilateur réel (sortie attendue fournie quand elle existe)._

_Mise à jour du 23 décembre 2026 : ajout de std.parallel (marche 1, bibliothèque FFI) — voir la sixième partie, à la fin de ce document, et le chapitre 18 du cours dans le kit zippé._

_Mise à jour du 31 décembre 2026 : ajout de std.net (bibliothèque FFI : réseau TCP/HTTP, client, et acteurs) — voir la septième partie, à la fin de ce document, et le chapitre 19 du cours dans le kit zippé._


---

# PREMIÈRE PARTIE — GUIDE DE LECTURE
# Kit d'apprentissage du langage TOM — à lire en premier

Bonjour. Ce kit est destiné à une intelligence artificielle (ou à tout
lecteur technique) qui découvre **TOM**, un langage de programmation
conçu par Thomas, un développeur indépendant. Il contient tout ce qu'il
faut pour apprendre le langage à partir de sources faisant autorité :
la carte du langage, le cours complet, la spécification normative et
des exemples **tous vérifiés par le compilateur réel**.

## Ce qu'est TOM

- **Version couverte par ce kit : langage TOM 1.6, compilateur
  `tomc` 2.0.0** (décembre 2026). Ne suppose pas l'existence de
  constructions d'autres versions.
- TOM est un langage compilé, typé statiquement, à syntaxe par
  indentation (pas d'accolades, pas de points-virgules), pensé pour la
  **fiabilité** : ce qui peut être vérifié l'est, et ce qui échoue
  échoue bruyamment, jamais silencieusement.
- Le compilateur est **auto-hébergé** : tomc est en grande partie écrit
  en TOM lui-même. Il produit du code machine via trois backends
  interchangeables (C11, LLVM, natif x86-64) dont les sorties sont
  comparées entre elles par la suite de tests.
- Les **diagnostics du compilateur sont en français**, en phrases
  complètes, avec des codes stables (`TOM-TYPE-001`, `TOM-RUN-003`, …)
  expliquables par `tomc explain <code>`.

## Ordre de lecture conseillé

1. **`CARTE-DU-LANGAGE.md`** (dans ce kit) — l'essentiel du langage en
   quelques pages : syntaxe, types, contrats, erreurs, bibliothèque
   standard, et les pièges classiques pour qui vient de Rust, Python
   ou C. Commence par là.
2. **`COURS/`** — le livre « Apprendre TOM » (édition 2.0.0), en
   chapitres Markdown numérotés de `00` à `17`, plus trois annexes
   (corrigés d'exercices, diagnostics, aide-mémoire). Le même contenu
   est fourni en PDF : `COURS/Apprendre-TOM-2.0.0.pdf`. C'est le
   chemin d'apprentissage complet, avec exercices.
3. **`LANGAGE/`** — la spécification normative, à consulter comme
   référence : `grammar.ebnf` (grammaire complète), `types.toml`,
   `contracts.toml`, `operators.toml`, `diagnostics.toml`,
   `stdlib-api.toml` (l'API exacte de la bibliothèque standard),
   `error-model.md`, `zeta.md`, `ffi.md`, `cli.toml`, `keywords.txt`.
   **En cas de doute ou de contradiction apparente, ces fichiers font
   foi**, avant les exemples et avant ce document.
4. **`EXEMPLES/`** — des programmes TOM réels et vérifiés :
   - `EXEMPLES/kit/` : les exemples officiels (de `hello` aux
     pipelines de « zêtas »), chacun dans son dossier ;
   - `EXEMPLES/selfhost/` : le corpus d'auto-hébergement du
     compilateur. Pour la plupart des programmes `nom.tom`, le fichier
     `nom.out` donne la **sortie exacte attendue**, `nom.code` le code
     de sortie attendu quand il n'est pas 0, `nom.args` les arguments,
     `nom.stdin` l'entrée standard. Les fichiers `err_*.tom` sont des
     programmes que le compilateur doit **refuser** : `nom.errcode`
     donne le code de diagnostic attendu — ils enseignent ce qui est
     interdit, lis-les comme des contre-exemples.

## Les règles dures du langage (à intégrer avant d'écrire du TOM)

1. **Arithmétique vérifiée.** Les `Int` sont des entiers signés 64 bits
   dont chaque opération est contrôlée : un débordement n'est jamais
   silencieux, il arrête le programme (erreur d'exécution fatale,
   code de sortie 101). Idem pour la division par zéro, les indices
   hors tableau, etc. Il n'existe pas de mode « rapide et dangereux »
   par défaut.
2. **Contrats vérifiés.** Une fonction peut déclarer `requires`
   (préconditions) et `ensures` (postconditions, avec le mot `result`)
   en tête de son corps. Ils sont vérifiés à l'exécution ; une
   violation est une erreur fatale, pas un avertissement.
3. **Pas d'exceptions.** Les erreurs prévisibles sont des **valeurs** :
   `Result[T, E]` (`Ok` / `Err`) et `Option[T]` (`Some` / `None`), à
   traiter par `match` ou à propager par l'opérateur `?`. Les erreurs
   fatales (famille 1) ne peuvent pas être rattrapées.
4. **Immuabilité par défaut.** `let` crée une liaison immuable ;
   il faut `let mut` pour pouvoir réaffecter. Les `String` sont
   immuables, les `Array` ont une sémantique de valeur
   (`array_push` rend un **nouveau** tableau).
5. **Aucune valeur nulle.** L'absence se dit `Option`, jamais `null`
   (le mot n'existe pas).
6. **Pureté déclarée.** Une fonction peut être marquée `pure` ; les
   fonctions du prélude et de la bibliothèque standard indiquent
   lesquelles sont impures (entrées/sorties, hasard, horloge).

## Consigne importante pour un lecteur IA

- **Fais confiance aux exemples et à la spécification de ce kit,
  pas à tes analogies.** TOM ressemble par endroits à Rust, Python ou
  C, mais ses choix diffèrent souvent (par exemple : crochets
  obligatoires pour les arguments génériques — `f[Int](x)` —,
  indices de chaînes **en octets**, `for` uniquement sur les
  tableaux, affectation composée sur les champs et les index, etc.).
  Quand tu écris du TOM, recopie les formes que tu as vues ici.
- **N'invente aucune syntaxe.** Si une construction n'apparaît ni
  dans `CARTE-DU-LANGAGE.md`, ni dans le cours, ni dans les exemples,
  pars du principe qu'elle n'existe pas en TOM 1.6.
- Tous les programmes de `EXEMPLES/` ont été compilés et exécutés
  avec le compilateur officiel `tomc` 2.0.0 au moment de la
  constitution de ce kit ; leurs sorties `.out` sont celles du
  compilateur réel, pas des sorties « plausibles ».

## Contenu du kit

| Dossier / fichier | Contenu |
|---|---|
| `LISEZ-MOI-DABORD.md` | ce document |
| `CARTE-DU-LANGAGE.md` | l'essentiel du langage en quelques pages |
| `COURS/` | le livre « Apprendre TOM » 2.0.0 (21 fichiers Markdown + le PDF) |
| `LANGAGE/` | la spécification normative (11 fichiers) |
| `EXEMPLES/kit/` | 17 exemples officiels vérifiés |
| `EXEMPLES/selfhost/` | 36 programmes du corpus d'auto-hébergement, avec leurs sorties attendues |

Bon apprentissage.


---

# DEUXIÈME PARTIE — CARTE DU LANGAGE
# Carte du langage TOM (version 1.6, compilateur tomc 2.0.0)

L'essentiel pour écrire du TOM correct. La référence complète est dans
`LANGAGE/` (la grammaire `grammar.ebnf` et `stdlib-api.toml` font foi)
et le cours complet dans `COURS/`.

## 1. Forme d'un programme

```tom
# Un fichier = un module. Déclarations et import en tête, rien d'autre
# au niveau fichier. Commentaires par #. Indentation : 4 espaces,
# jamais de tabulation. Ni ; ni accolades.
import std.text

def main() -> Int:
    let _r = stdout_write("Bonjour, TOM !\n")
    return 0
```

- Le point d'entrée est `def main() -> Int` ; la valeur rendue est le
  code de sortie (0 = succès).
- Au niveau fichier : uniquement `def`, `enum`, `struct`, `trait`,
  `impl`, `extern def`, `zeta`, `chain` et les `import` en tête.
- `stdout_write` rend un `Result` : l'idiome `let _r = ...` l'utilise
  sans déclencher l'avertissement « Result ignoré » (TOM-TYPE-007).

## 2. Types

```text
Int          entiers signés 64 bits, arithmétique vérifiée
UInt         entiers non signés 64 bits, opérations sur les bits
Float        IEEE-754 double précision
Bool         true / false
String       UTF-8 immuable ; longueurs et indices EN OCTETS (byte_len)
Unit         absence de valeur utile ; retour par défaut
Option[T]    Some(v) | None
Result[T, E] Ok(v) | Err(e)
Array[T]     tableau à sémantique de valeur
fn(P1, P2) -> R   fonction (fermeture)
Zeta[In, Out]     zêta (voir §10)
```

Littéraux : `42`, `1_000_000`, `0xFF`, `0b1010`, `1.5`, `1.0e9`
(la partie fractionnaire est obligatoire pour un flottant), `true`,
`"texte\n"`, `[1, 2, 3]`.

## 3. Liaisons et contrôle

```tom
let x = e              # immuable, type inféré
let x: T = e           # immuable, type vérifié
let mut x = e          # mutable
x = e                  # réaffectation (x doit être mut)
x += e                 # aussi -=, *=, /=, %=
p.champ = e            # cible membre
a[i] = e               # cible indexée

if c:
    ...
elif c2:
    ...
else:
    ...

while c:
    ...

for x in tableau:      # Array seulement ; x est immuable
    ...
break
continue
return e               # return sans valeur dans une fonction -> Unit
```

`match` est une instruction à motifs, exhaustive (un `match` non
exhaustif est refusé, voir `EXEMPLES/selfhost/err_match.tom`) :

```tom
match valeur:
    Lit(n):
        ...
    Some(x):
        ...
    _:
        ...
```

Motifs : littéraux, nom (liaison), `_`, variantes `V(x, y)`,
structures positionnelles, motifs imbriqués.

## 4. Fonctions, génériques, lambdas, traits

```tom
def nom(x: Int) -> Int:
    return x + 1

pub def publique() -> Unit:      # visible hors du module
    ...

pure def sans_effet(x: Int) -> Int:
    return x * 2
```

- Génériques : définis entre crochets, et **l'appel exige les
  crochets** : `f[Int, String](args)`. Idem pour les constructeurs :
  `Pile[Int](...)`, et pour les fonctions du prélude :
  `array_len[Int](a)`, `array_push[T](a, x)`.
- Lambdas : `x => e`, `(x, y) => e`, `(x: Int) => e`. Les captures
  sont **figées** (valeurs copiées au moment de la création).
- Traits :

```tom
trait Nom:
    def methode(x: Self) -> T        # signatures sans corps

impl[T] Nom for Type:
    def methode(x: Type) -> T:
        ...

def f[T: Nom](x: T) -> ...           # borne de trait
```

Un seul `impl` par couple (trait, type), déclaré dans le module du
trait ou dans celui du type.

## 5. Contrats

Les clauses `requires` / `ensures` se placent **en tête du corps**,
avant toute autre instruction. Elles sont vérifiées à l'exécution ;
une violation arrête le programme (erreur fatale, code 101).

```tom
def racine_carree_entiere(n: Int) -> Int:
    requires n >= 0
    ensures result >= 0
    ensures result * result <= n
    ...
```

`result` désigne la valeur de retour et n'existe que dans `ensures`.

## 6. Erreurs : deux familles, jamais d'exceptions

1. **Erreurs prévisibles = valeurs.** `Result[T, E]` et `Option[T]`,
   traités par `match` ou propagés par `?` :

```tom
def divise(a: Int, b: Int) -> Result[Int, String]:
    if b == 0:
        return Err("division par zéro")
    return Ok(a / b)

def calcul(a: Int, b: Int) -> Result[Int, String]:
    let q = divise(a, b)?        # propage Err tel quel
    return Ok(q * 2)
```

   `?` ne fonctionne que si la fonction englobante rend un `Result`
   de même type d'erreur (ou un `Option`, pour un `Option`).

2. **Erreurs fatales = invariants violés.** Débordement d'`Int`,
   division par zéro sur les entiers, indice hors limites, contrat
   violé, `assert` faux : le programme s'arrête immédiatement avec un
   diagnostic `TOM-RUN-xxx` et le code de sortie 101. **Elles ne
   peuvent pas être rattrapées** — il n'y a ni `try` ni `catch`
   (mots réservés, refusés à l'analyse).

## 7. Chaînes et tableaux

- `String` immuable, UTF-8 ; `byte_len(s)` donne la longueur **en
  octets** ; `concat(a, b)` concatène ; conversions explicites :
  `to_string(Int)`, `parse_int(String) -> Result[Int, ParseError]`.
- `Array[T]` à sémantique de valeur : `array_push[T](a, x)` rend un
  **nouveau** tableau, il faut réaffecter :
  `a = array_push[Int](a, 40)`. Il n'existe pas de forme méthode
  (`a.push(...)` n'est pas du TOM).
- Fonctions d'ordre supérieur du prélude (crochets obligatoires) :
  `map_array`, `flat_map_array`, `filter_array`, `map_option`,
  `flat_map_option`, `filter_option`, `unwrap_or_option`,
  `map_result`, `flat_map_result`, `unwrap_or_result`.

## 8. Prélude (disponible sans import) — l'essentiel

```text
to_string, float_to_string, uint_to_string, bool_to_string
stdout_write(String) -> Result[Unit, IoError]        [impure]
stdin_read_line() -> Result[String, IoError]         [impure]
parse_int, parse_float -> Result[..., ParseError]
int_to_float, float_to_int (†), int_to_uint (†), uint_to_int (†)
    († : conversion impossible = erreur fatale TOM-RUN-009)
concat, byte_len, string_bytes, string_from_bytes, byte_at
assert(Bool, String)                                 (faux : TOM-RUN-003)
abs, min, max (Int) ; sqrt, sin, cos, log, pow, exp, tan,
    asin, acos, atan, atan2, hypot, floor, ceil, trunc, round (Float)
arg_count() -> Int ; arg(Int) -> Option[String]
random_int(borne_inf, borne_sup) -> Int              [impure, inclusif]
bit_and, bit_or, bit_xor, bit_not (UInt) ; shl, shr
array_new[T](), array_len[T](a), array_push[T](a, x)
read_file, write_file, read_file_text, write_file_text   [impures]
path_exists, path_is_dir, list_dir, create_dir,
remove_file, remove_dir                                  [impures]
monotonic_ns, realtime_ns                                [impures]
```

## 9. Bibliothèque standard (`import std.<nom>`)

```text
std.text         trait Affichable (affiche) ; vers_chaine ;
                 repeat, is_empty, slice, starts_with,
                 trim_ascii, to_upper_ascii, to_lower_ascii
std.collections  fold, find, count_if, reverse,
                 concat_arrays, slice_array
std.io           read_text, write_text, read_bytes, write_bytes
std.time         Instant, Duration ; now, elapsed_since, ... ;
                 WallTime, Civil ; format_iso, format_duration [UTC]
std.math         pi, e, tau, log10, log2, abs_float, clamp,
                 to_radians, gcd, lcm, is_nan, is_inf, ...
std.encoding     hex_encode/decode, base64_encode/decode [pures]
std.json         JsonValue, JsonEntry, JsonError ;
                 parse -> Result, stringify, pretty, get, as_int, ...
std.path         join, normalize, filename, dirname,
                 extension, stem [lexical POSIX, pures]
std.fs           exists, is_dir, read_text, write_text, read_dir,
                 make_dir, delete_file, delete_dir [impures]
```

Bibliothèques **ajoutées** par la FFI, livrées avec le kit — elles
ne font **pas** partie du langage TOM 1.6 d'origine, ne sont pas
embarquées dans `tomc` et ne s'importent pas par `import std.*` :
on copie leurs modules depuis `EXEMPLES/` du kit.

```text
std.parallel     parallélisme de données sur tableaux d'Int
                 [bibliothèque FFI, chapitre 18, sixième partie]
std.net          réseau TCP et HTTP (serveur séquentiel v0,
                 client, serveur v1) et acteurs (à messages et
                 de tâche) [bibliothèque FFI, chapitre 19,
                 septième partie ; sources : EXEMPLES/net/]
```

L'API exacte et complète est dans `LANGAGE/stdlib-api.toml`.

## 10. Zêtas (aperçu)

Un **zêta** est un pipeline vérifié, valeur de compilation :
étapes composées par `>>` (composition simple) et `>>?`
(court-circuit sur `Option`/`Result`), avec contexte injecté à
l'exécution.

```tom
zeta nom(x: In) -> Out:
    context res: TypeRes
    effects Pure
    requires ...
    ensures ...
    return ...

chain nom = zeta a >> zeta b >>? zeta c
# exécution : run(chaine, entrée, res = valeur, ...)
```

Détails : `LANGAGE/zeta.md`, chapitre 15 du cours, et les exemples
`EXEMPLES/kit/zeta-*/`.

## 11. FFI (aperçu)

L'interopérabilité C exige un module marqué `unsafe module` en
première ligne, des `extern def` sans corps, et les appels aux
fonctions externes se font uniquement dans des blocs `unsafe:`.
Liaison : `tomc build f.tom --link aide.c`. Détails : `LANGAGE/ffi.md`
et le chapitre 13 du cours. Ne pas improviser dans cette zone.

## 12. La commande `tomc`

```text
tomc check <f.tom> [--contracts] [--zeta-graph dot|json]
tomc build <f.tom> [-o exe] [--backend c11|llvm|native]
                   [--link f.c] [--header h.h] [--shared]
tomc run <f.tom> [-- args...]
tomc test [projet]     tomc fmt [--check] <fichiers...>
tomc lint <f.tom>      tomc ir <f.tom>
tomc explain <TOM-XXX-NNN>     tomc --version
```

Codes de sortie : 0 = ok ; 1 = programme refusé ; 2 = erreur
d'usage ; 101 = erreur fatale du programme exécuté.

## 13. Pièges classiques (venant de Rust, Python ou C)

- **Pas de `;`, pas d'accolades, pas de `:` oubliables** : les blocs
  sont à indentation (4 espaces). Un `def` sans `:` ou une mauvaise
  indentation est refusé dès l'analyse.
- **Pas de débordement « silencieux ».** En C, un débordement signé
  est un comportement indéfini ; en Rust optimisé, il enroule. En
  TOM, il **arrête le programme** (TOM-RUN). Pour les calculs sur les
  bits, utiliser `UInt` et `bit_and`/`shl`/… plutôt que `*` et `+`.
- **`array_push` ne modifie rien en place** : il rend un nouveau
  tableau. `array_push(a, x)` seul perd le résultat.
- **Les génériques s'appellent avec des crochets** : `f[Int](x)`,
  jamais `f::<Int>(x)` ni `f(x)` quand les paramètres de type doivent
  être explicites dans les formes du prélude.
- **`for` ne parcourt que des `Array`** et la variable de boucle est
  immuable. Pour un parcours par indice, utiliser `while` et un
  compteur `let mut`.
- **Les indices et longueurs de chaînes sont en octets**, pas en
  caractères : `byte_len("é")` vaut 2.
- **Un littéral flottant exige une partie fractionnaire** : `1.5`,
  `1.0e9` — jamais `1.`.
- **Pas de `null`, pas d'exceptions, pas de `try`** : `Option`,
  `Result` et `?` couvrent tous les cas d'échec prévisible.
- **`requires`/`ensures` uniquement en tête de corps**, et `result`
  uniquement dans `ensures`.
- **Un `Result` retourné par une instruction-expression** déclenche
  l'avertissement TOM-TYPE-007 : écrire `let _r = ...` ou traiter le
  résultat par `match`.
- **Les lambdas capturent des valeurs figées** : modifier ensuite la
  variable d'origine ne change pas la capture.
- **`match` doit être exhaustif** ; ajouter un motif `_` quand les
  variantes ne couvrent pas tout.
- **Les diagnostics sont en français et codés** : `TOM-PARSE-xxx`,
  `TOM-TYPE-xxx`, `TOM-RUN-xxx`. `tomc explain <code>` les détaille ;
  l'annexe B du cours les liste.


---

# TROISIÈME PARTIE — COURS COMPLET « APPRENDRE TOM »


---

<!-- Chapitre : 00-avant-propos.md -->
# Avant-propos

## À qui s'adresse ce livre ?

À vous, qui ouvrez ce livre sans rien connaître — ou presque — à la programmation, ou qui connaissez un autre langage et voulez comprendre ce que TOM fait différemment. Aucune connaissance préalable n'est exigée : chaque notion est définie avant d'être utilisée, chaque programme est expliqué ligne par ligne lorsqu'il introduit quelque chose de nouveau, et les exercices, progressifs, permettent de vérifier à chaque chapitre que le terrain est solide avant de bâtir dessus. À la fin du parcours, vous saurez écrire, structurer, tester et compiler des programmes TOM réels — et vous comprendrez *pourquoi* le langage est fait ainsi.

## Ce qu'est TOM

TOM est un langage de programmation compilé, créé par Thomas, dont le compilateur `tomc` a atteint la version 2.0.0 en décembre 2026 (le langage décrit dans ce livre est TOM 1.6 ; seul le compilateur porte le numéro 2.0.0). C'est un langage à typage statique : le type de chaque valeur est connu et vérifié avant l'exécution. C'est aussi un langage qui fait un pari, et tout ce livre est l'exploration de ce pari : **la plupart des erreurs d'un programme peuvent être rendues impossibles, ou visibles, avant même qu'il ne tourne**. Immuabilité par défaut, pas d'exceptions, arithmétique entière vérifiée, effets déclarés, contrats vérifiés : TOM préfère refuser un programme douteux à la compilation plutôt que de le laisser échouer en production.

Sa syntaxe doit beaucoup à Python — indentation significative, absence d'accolades et de points-virgules, lisibilité revendiquée. Sa discipline doit beaucoup à Haskell — pureté explicite, `Option` et `Result` plutôt que valeurs nulles et exceptions, fonctions d'ordre supérieur, lois algébriques énoncées et testées. Mais TOM n'est ni un Python typé ni un Haskell simplifié : c'est un langage impératif et compilé vers du code natif, qui assume ses choix et documente ses refus. Chaque chapitre de ce livre prend le temps de dire, lorsqu'une comparaison éclaire, ce que TOM reprend à l'un ou à l'autre, ce qu'il refuse, et pourquoi.

## Comment ce livre est construit

La pédagogie suit celle des cours de Jean-Baptiste Yunès (Master 1 d'informatique, Université de Paris), dont la démarche a inspiré cet ouvrage : définir proprement avant d'utiliser, isoler l'idée clé de chaque notion, procéder par exemples progressifs — un exemple minimal, puis un exemple développé —, signaler les pièges et les « bizarreries » là où l'intuition trompe, et ne jamais laisser un mot de vocabulaire sans définition. Chaque chapitre se termine par un résumé et des exercices ; les corrigés sont regroupés dans l'annexe A.

Une particularité de ce livre doit être signalée dès maintenant, car elle engage sa fiabilité : **tous les programmes TOM qui y figurent ont été réellement compilés et, lorsqu'ils produisent une sortie, réellement exécutés avec `tomc` 2.0.0**. Les sorties reproduites ne sont pas des sorties « attendues » recopiées à la main : ce sont les sorties obtenues. Les diagnostics d'erreur cités sont ceux que le compilateur émet effectivement. Les captures de terminal qui illustrent les chapitres sont, de même, le rendu d'exécutions réelles, et non des reconstitutions. Si un exemple de ce livre ne se comporte pas chez vous comme il est écrit ici, c'est donc soit que votre version de `tomc` diffère, soit que le livre a tort — et dans les deux cas, le compilateur fait foi.

## Comment lire ce livre

Dans l'ordre, au moins la première fois : les chapitres forment une progression où chaque notion s'appuie sur les précédentes. Le lecteur pressé qui connaît déjà un langage impératif peut parcourir rapidement les chapitres 3 à 5, mais pas les sauter : le vocabulaire y est fixé. Le chapitre 15, consacré aux *zêtas* — le système de calculs composables propre à TOM —, couronne l'ensemble et suppose tout le reste ; le chapitre 16 est un projet complet qui mobilise l'intégralité du livre, jusqu'à analyser une position d'échecs.

Conventions typographiques : le code TOM, Python ou Haskell est présenté en police à chasse fixe ; les sorties de programmes sont reproduites telles quelles ; les encadrés « Idée clé » isolent ce qu'il faut retenir même si l'on oublie le reste ; les encadrés « Piège » signalent les erreurs que tout débutant commet — et que l'auteur de ces lignes a commises en préparant les exemples. Les figures « Terminal » sont des captures d'exécutions réelles de `tomc`.

## Ce que ce livre n'est pas

Ce n'est pas la spécification du langage : en cas de doute ou de contradiction, la spécification normative du kit de développement TOM fait foi, et le comportement du compilateur tranche. Ce n'est pas non plus un plaidoyer : lorsque TOM refuse quelque chose que d'autres langages permettent — les exceptions, les conversions implicites, la mutation libre —, ce livre explique le refus et son prix, y compris lorsque le prix est réel. Un langage se juge à ses compromis autant qu'à ses promesses.

Bon parcours. Le premier chapitre commence par la question la plus simple et la plus profonde : qu'est-ce qu'un programme ?


---

<!-- Chapitre : 01-introduction.md -->
# Introduction : un premier programme, et ce qu'il révèle

## 1.1 Qu'est-ce qu'un programme ?

Un **programme** est un texte. Cette phrase, banale en apparence, est la première idée sérieuse de ce livre : avant d'être une suite d'actions exécutées par une machine, un programme est un document écrit dans une langue artificielle — un **langage de programmation** —, lu par deux lecteurs très différents : la machine, qui l'exécute, et l'être humain, qui le comprend, le corrige et le fait évoluer. Toute la conception de TOM découle de cette double lecture : la syntaxe sert la lisibilité humaine, la rigueur sert la machine, et le compilateur est l'arbitre qui vérifie que les deux lectures coïncident.

Le **compilateur** de TOM s'appelle `tomc`. Son travail : lire un fichier source (extension `.tom`), vérifier qu'il respecte les règles du langage — on dit qu'il est *bien formé* et *bien typé* —, puis produire un **exécutable**, c'est-à-dire un fichier que le système peut lancer directement. Si le programme enfreint une règle, `tomc` n'émet pas d'exécutable : il émet un **diagnostic**, un message précis qui indique le fichier, la ligne, la colonne et un code stable comme `TOM-TYPE-001`. Nous apprendrons à lire ces diagnostics dès ce chapitre : ils sont la moitié du dialogue avec le langage.

:::idee Le programme est un texte, le compilateur est son premier lecteur
Un programme TOM n'existe comme exécutable que si `tomc` a pu le lire *et* le vérifier entièrement. Une erreur de compilation n'est pas un échec : c'est le compilateur qui fait son travail de lecteur exigeant, avant que la machine — et vos utilisateurs — ne subissent l'erreur.
:::

## 1.2 Installer et vérifier l'outil

Le kit de développement TOM fournit `tomc` pour Linux. Une fois le kit installé, la première chose à faire est de vérifier que l'outil répond, et d'apprendre son numéro de version : toute la documentation du langage, y compris ce livre, est écrite pour une version précise — ici, TOM 1.6 et `tomc` 2.0.0.

@figure: version | La commande `tomc --version`, et `tomc explain` qui documente chaque code de diagnostic : ici `TOM-TYPE-001`, « types incompatibles ».

La [[fig:version]] montre deux commandes. La première, `tomc --version`, répond `tomc 2.0.0 (TOM 1.6, backends C11, LLVM et natif)` : nous verrons au chapitre 14 ce que sont ces trois *backends*. La seconde, `tomc explain TOM-TYPE-001`, montre que chaque diagnostic possède une fiche : sévérité, description, statut. Retenez ce réflexe : **devant un code inconnu, `tomc explain` avant toute recherche**.

## 1.3 Le premier programme

Voici le programme TOM le plus simple qui fasse quelque chose de visible. Écrivez-le dans un fichier nommé `bonjour.tom` :

```tomrun
# Bonjour TOM : affiche une ligne et rend le code de sortie 0.
def main() -> Int:
    let _r = stdout_write("Bonjour, TOM !\n")
    return 0
```

```sortie
Bonjour, TOM !
```

La [[fig:premier-programme]] montre l'exécution réelle de ce programme par la commande `tomc run bonjour.tom` : `tomc` compile le fichier, lance l'exécutable produit, et celui-ci affiche `Bonjour, TOM !`.

@figure: premier-programme | Première exécution : `tomc run` compile puis lance le programme, qui affiche son unique ligne.

Lisons ce programme ligne par ligne, car chaque ligne contient une notion que les chapitres suivants développeront.

- La première ligne commence par `#` : c'est un **commentaire**, un texte destiné au lecteur humain, ignoré par le compilateur.
- `def main() -> Int:` déclare une **fonction** nommée `main`. Toute fonction TOM se déclare par `def`, suivi de son nom, de ses paramètres entre parenthèses (ici, aucun), puis — après `->` — de son **type de retour** : `main` rend un `Int`, un nombre entier. Le `:` final ouvre un **bloc** : les lignes indentées qui suivent appartiennent à la fonction.
- L'indentation — quatre espaces — est **significative** : elle fait partie de la syntaxe, comme en Python. Il n'y a ni accolades ni points-virgules en TOM.
- `stdout_write("Bonjour, TOM !\n")` **appelle** la fonction `stdout_write`, fournie par le langage, qui écrit une **chaîne de caractères** (le texte entre guillemets) sur la *sortie standard* — le terminal, en pratique. Le `\n` est une notation spéciale dans la chaîne : elle désigne le caractère de fin de ligne.
- `stdout_write` ne rend pas « rien » : elle rend un résultat qui peut signaler un échec d'écriture. La ligne commence donc par `let _r =` : elle **lie** ce résultat à un nom, `_r`, pour signifier « je sais que cette valeur existe et je choisis de ne pas l'examiner ici ». Le chapitre 8 expliquera ce que ce résultat contient et pourquoi TOM tient à ce qu'on ne l'ignore pas en silence.
- `return 0` termine la fonction en rendant la valeur `0`. Pour `main`, cette valeur est le **code de sortie** du programme : par convention universelle, `0` signifie « tout s'est bien passé ». TOM exige que ce code soit entre 0 et 255.

:::idee Le point d'entrée
Tout programme TOM exécutable possède exactement une fonction `main`, de type `-> Int`. Sans elle, `tomc` refuse de produire un exécutable : c'est le diagnostic `TOM-NAME-004`, « point d'entrée main absent ». Les bibliothèques et les exemples de ce livre qui n'ont pas de `main` sont des *fragments* : ils seront toujours complétés, tôt ou tard, par un programme qui les utilise.
:::

## 1.4 Compiler, vérifier, exécuter : trois verbes à distinguer

`tomc` offre plusieurs sous-commandes, que ce livre emploiera constamment. Il faut les distinguer dès maintenant, car elles ne demandent pas la même chose au compilateur.

- `tomc check fichier.tom` : vérifie le programme (syntaxe, noms, types, contrats déclarés) sans produire d'exécutable. C'est la commande de travail quotidien : rapide, elle répond « rien à signaler » par son silence et son code de sortie 0, ou elle émet des diagnostics.
- `tomc build fichier.tom` : vérifie, puis produit un exécutable (option `-o` pour son nom).
- `tomc run fichier.tom` : vérifie, produit un exécutable temporaire et le lance. Les arguments qui suivent `--` sont transmis au programme.
- `tomc lint`, `tomc fmt`, `tomc ir`, `tomc test`, `tomc explain` : outillage — analyse de style, formatage canonique, inspection de la représentation intermédiaire, exécution des tests d'un projet, documentation des diagnostics. Chacun aura son moment dans ce livre.

Le **code de sortie** de `tomc` lui-même obéit à une discipline simple : 0 si tout va bien, 1 si le programme source est refusé (diagnostics à l'appui), 2 si la commande elle-même est mal formée, 101 lorsque c'est le *programme exécuté* qui rencontre une erreur fatale — nous y reviendrons dès le chapitre 3. Distinguer « le compilateur refuse » (code 1, rien n'a été exécuté) de « le programme échoue » (code 101, l'exécution a commencé puis s'est arrêtée sur une violation) est essentiel pour diagnostiquer un problème.

## 1.5 Un deuxième programme : calculer

Afficher un texte figé ne fait pas un langage. Voici un programme qui calcule : il évalue la somme des entiers de 1 à 100 — le problème que le jeune Gauss aurait résolu, dit la légende, en quelques secondes.

```tomrun
def somme_jusqua(n: Int) -> Int:
    let mut total = 0
    let mut i = 1
    while i <= n:
        total += i
        i += 1
    return total

def main() -> Int:
    let reponse = somme_jusqua(100)
    let _r = stdout_write(concat("La somme de 1 à 100 vaut ", to_string(reponse)))
    let _s = stdout_write("\n")
    return 0
```

```sortie
La somme de 1 à 100 vaut 5050
```

Ce programme introduit, sans encore les théoriser : une fonction définie par l'utilisateur (`somme_jusqua`), des **variables modifiables** (`let mut`), une **boucle** (`while`), l'affectation composée (`+=`), la conversion explicite d'un entier en chaîne (`to_string`) et la concaténation de chaînes (`concat`). Notez dès à présent deux traits de caractère de TOM : la conversion de `reponse` en texte n'est *jamais* implicite — il faut l'écrire —, et `concat` ne prend que deux chaînes à la fois. Le langage préfère des opérations explicites et composables à des commodités cachées.

:::parallele Le même programme en Python et en Haskell
En Python, le premier programme de ce chapitre tiendrait en une ligne — `print("Bonjour, TOM !")` — sans fonction `main` obligatoire ni code de retour déclaré : Python est un langage *interprété* et *dynamiquement typé*, conçu pour la concision immédiate. TOM reprend à Python sa syntaxe par indentation et son souci de lisibilité, mais refuse l'exécution sans vérification préalable : le prix de cette exigence est la cérémonie du `def main() -> Int:`, et son bénéfice est que des erreurs entières sont détectées avant le premier lancement. En Haskell, langage compilé et statiquement typé comme TOM, le programme principal s'écrit `main = putStrLn "Bonjour, TOM !"` : la parenté est réelle (typage fort, compilation), mais Haskell est un langage *purement fonctionnel* où même l'affichage est décrit comme une valeur dans un système d'effets — TOM, langage impératif, assume d'écrire sur le terminal par un appel de fonction ordinaire, en déclarant l'impureté autrement (chapitre 4).
:::

## 1.6 Ce que TOM promet, ce qu'il refuse

Il est temps de formuler le pari du langage, qui servira de fil conducteur. TOM promet :

- **Des types vérifiés avant l'exécution.** Une valeur de type `String` ne sera jamais traitée comme un `Int` : le compilateur l'interdit (chapitres 3 et 9).
- **Une immutabilité par défaut.** Ce qui est lié par `let` ne change pas ; la mutation doit être déclarée par `let mut` et reste visible (chapitre 3).
- **Aucune exception.** Les échecs prévisibles sont des *valeurs* (`Option`, `Result`) que le programme doit examiner ; les échecs imprévisibles arrêtent le programme proprement, avec un diagnostic et le code 101 (chapitre 8).
- **Une arithmétique honnête.** Les entiers ne débordent pas en silence : un dépassement est une erreur d'exécution détectée, jamais un résultat faux qui se propage (chapitre 3).
- **Des effets déclarés.** Les fonctions pures sont marquées et vérifiées ; les calculs composés du chapitre 15 déclarent leurs effets et leurs besoins de contexte.

En contrepartie, TOM refuse : les conversions implicites, les valeurs nulles, les exceptions, l'héritage de classes, les macros, la réflexion, les variables globales implicites. Chaque refus a un chapitre, et chaque chapitre dira ce que le refus coûte — car il coûte toujours quelque chose : des annotations, des crochets, des lignes supplémentaires. La question que ce livre vous apprendra à poser n'est pas « quel langage est le meilleur ? », mais « quelles erreurs ce langage rend-il impossibles, et à quel prix ? ».

## Résumé

- Un programme est un texte, lu par le compilateur avant d'être exécuté par la machine.
- `tomc` vérifie (`check`), compile (`build`) ou compile et lance (`run`) ; son silence vaut approbation, ses diagnostics portent des codes stables que `tomc explain` documente.
- Tout programme possède une fonction `main() -> Int` ; son retour est le code de sortie, 0 pour un succès.
- L'indentation (quatre espaces) est syntaxique ; `#` introduit un commentaire ; `\n` dans une chaîne est la fin de ligne.
- TOM : typage statique, immutabilité par défaut, pas d'exceptions, arithmétique vérifiée, effets déclarés. Sa syntaxe regarde vers Python, sa discipline vers Haskell.

## Exercices

### Exercice 1 — Se présenter

Écrivez un programme qui affiche votre prénom et votre ville sur deux lignes distinctes, en utilisant deux appels à `stdout_write`. Vérifiez-le avec `tomc check`, puis exécutez-le avec `tomc run`.

### Exercice 2 — Le code de sortie

Modifiez le programme `bonjour.tom` pour qu'il rende le code 7 au lieu de 0. Exécutez-le, puis affichez le code de sortie du shell (commande `echo $?` sous Linux). Que se passe-t-il si vous rendez 300 ? Émettez une hypothèse, puis vérifiez-la et lisez le diagnostic obtenu.

### Exercice 3 — Un calcul de plus

En partant du programme de la somme de 1 à 100, écrivez un programme qui affiche la somme des carrés de 1 à 10 (1 + 4 + 9 + … + 100). Le résultat attendu est 385.

### Exercice 4 — Lire un diagnostic

Écrivez volontairement un programme où `main` rend une chaîne (`return "fini"`). Lisez le diagnostic de `tomc` : quel est son code ? Que dit `tomc explain` de ce code ? Réparez ensuite le programme.


---

<!-- Chapitre : 02-paradigme.md -->
# Le paradigme : programmer sans se mentir

## 2.1 Paradigme : un mot à définir

Le cours de C++ de Jean-Baptiste Yunès consacre un chapitre entier au *paradigme objet* — et il commence, à juste titre, par la philosophie : qu'est-ce qu'un objet ? Nous suivrons sa discipline : avant de parler du paradigme de TOM, définissons le mot. Un **paradigme** de programmation est un ensemble cohérent de réponses à trois questions : *de quoi un programme est-il fait ?* (des objets ? des fonctions ? des transformations ?), *qu'est-ce qui peut changer pendant l'exécution ?* (tout ? rien ? seulement ce qui est déclaré ?), et *comment les erreurs sont-elles signalées ?* (par des valeurs spéciales ? des exceptions ? des codes ?). Un langage n'est jamais neutre sur ces questions : il rend certaines architectures naturelles et d'autres pénibles.

Le paradigme objet classique répond : le programme est fait d'**objets** qui encapsulent un état mutable et échangent des messages ; l'état change partout, tout le temps ; les erreurs sont des exceptions. Le paradigme fonctionnel pur répond : le programme est fait de **fonctions** au sens mathématique ; rien ne change jamais ; les erreurs sont des valeurs comme les autres. TOM fait un troisième choix, qu'il faut énoncer précisément, car tout le livre en découle.

:::idee Le paradigme de TOM, en une phrase
TOM est un langage **impératif discipliné** : les programmes décrivent des calculs pas à pas (boucles, affectations, appels), mais l'état mutable est l'exception déclarée plutôt que la règle, la pureté des fonctions est vérifiable par la machine, et les erreurs sont soit des valeurs explicites, soit des arrêts nets — jamais des surprises.
:::

## 2.2 Première discipline : l'immuabilité par défaut

En TOM, une liaison créée par `let` est **immuable** : la valeur associée au nom ne peut pas changer. Pour obtenir une variable modifiable, il faut l'écrire : `let mut`. Ce n'est pas un détail de syntaxe, c'est le cœur du paradigme. Dans la plupart des langages impératifs, *tout* peut changer et le lecteur doit découvrir, en lisant tout le code, ce qui change effectivement. En TOM, la règle est inversée : ce qui ne porte pas la mention `mut` ne changera pas, et le compilateur le garantit.

```tomrun
def main() -> Int:
    let prix = 42
    let mut compteur = 0
    compteur += 1
    compteur += 1
    let _r = stdout_write(concat("prix = ", concat(to_string(prix), concat(", compteur = ", to_string(compteur)))))
    let _s = stdout_write("\n")
    return 0
```

```sortie
prix = 42, compteur = 2
```

Et voici la même tentative, sans `mut` :

```tomerr
def main() -> Int:
    let compteur = 0
    compteur += 1
    return compteur
```

```diag
TOM-MUT-001
```

Le diagnostic est `TOM-MUT-001` : « réaffectation impossible : "compteur" est une liaison immuable », avec l'aide « déclarer avec "let mut" ». Notez la qualité de ce dialogue : le compilateur ne se contente pas de refuser, il propose la correction qui correspond à votre intention probable. Toute la question est là : vouliez-vous vraiment une variable ? Alors dites-le. L'immuabilité par défaut a trois bénéfices concrets, que nous retrouverons partout :

- **Lire devient facile.** Devant `let prix = 42`, le lecteur sait que `prix` vaudra 42 à la fin du programme comme au début. Les seuls noms à surveiller sont les `let mut` — ils se repèrent à l'œil.
- **Raisonner devient possible.** Une fonction qui reçoit une valeur immuable ne peut pas la modifier « dans le dos » de l'appelant. En TOM, c'est vrai même pour les tableaux et les structures : leur sémantique est *par valeur* (chapitre 6).
- **Le compilateur peut prouver des choses.** Les contrats du chapitre 7 et les effets du chapitre 15 reposent sur le fait que ce qui n'est pas déclaré mutable ne bouge pas.

:::piege « Immuable » ne veut pas dire « inutilisable »
Un débutant croit parfois qu'une valeur immuable est une valeur figée dont on ne peut rien tirer. C'est l'inverse : on peut la lire, la passer, la transformer — chaque transformation produit une *nouvelle* valeur, liée par un nouveau `let`. Ce qui est interdit, c'est de modifier la valeur *sous le même nom*. Et lorsqu'un nom doit vraiment évoluer au fil d'une boucle ou d'un calcul, `let mut` est là — à condition de l'assumer par écrit.
:::

## 2.3 Deuxième discipline : la pureté explicite

Une fonction est **pure** si, à arguments égaux, elle rend toujours le même résultat et ne produit aucun effet observable sur le monde : pas d'affichage, pas de lecture de fichier, pas de hasard, pas de modification d'état extérieur. Les mathématiques ne connaissent que des fonctions pures ; les programmes réels en ont besoin d'impures — afficher est impur ! TOM ne tranche pas entre les deux mondes : il demande que la pureté soit **déclarée** par le mot-clé `pure` et il la **vérifie** (diagnostic `TOM-TYPE-013` si une fonction déclarée pure appelle une fonction impure). Le chapitre 4 est consacré à cette mécanique ; retenez dès ici l'idée : *la pureté n'est pas une propriété que le lecteur devine, c'est un engagement que la machine contrôle*.

Pourquoi tant d'insistance ? Parce qu'une fonction pure est testable trivialement (on compare ses sorties à ses entrées), composable sans surprise, et utilisable dans les contrats et les zêtas avec des garanties renforcées. Le paradigme de TOM consiste à rendre la frontière pur/impur *visible dans le texte*.

## 2.4 Troisième discipline : deux familles d'erreurs, et pas d'exceptions

Le chapitre des *Exceptions* du cours de C++ de Yunès montre, par l'exemple, ce qui se passe lorsque le mécanisme d'exceptions n'existe pas : des codes de retour testés à la main, des `errno` oubliés, des nettoyages manuels qui se perdent dès que le programme grandit. TOM a lu cette leçon et en tire une conclusion différente de celle du C++ : plutôt qu'un mécanisme de saut caché (l'exception), il impose que **tout échec prévisible soit une valeur** — `Option` pour l'absence, `Result` pour l'échec motivé — et que **tout échec imprévisible arrête le programme** proprement, avec un diagnostic et le code de sortie 101. Il n'existe en TOM ni `throw`, ni `catch` : ces mots sont réservés, et leur usage est refusé à la compilation. Le chapitre 8 développe ce modèle ; l'essentiel à retenir dès maintenant est la règle de tri :

- si l'échec fait partie du contrat normal de la fonction (un texte qui ne se convertit pas en nombre, un fichier absent), c'est un `Result`, et l'appelant doit le traiter ;
- si l'échec révèle que le programme s'est menti à lui-même (diviser par zéro, sortir d'un tableau, violer un contrat), c'est une erreur fatale, et aucun code ne peut la « rattraper » pour continuer comme si de rien n'était.

:::parallele Où se situe TOM ? Python à gauche, Haskell à droite
Python est impératif et permissif : tout est mutable par défaut (les constantes sont une convention en majuscules), les erreurs sont des exceptions, les types sont dynamiques. Haskell est fonctionnel et strict dans sa discipline : rien n'est mutable, les effets sont typés, les erreurs pures sont des valeurs (`Maybe`, `Either`). TOM se place délibérément entre les deux : il garde de Python la boucle, l'affectation et la lisibilité impérative — un programme TOM se lit comme une recette —, et il emprunte à Haskell l'immuabilité par défaut, les types `Option`/`Result` et l'idée que les effets se déclarent. Ce qu'il refuse des deux côtés : à Python, la permissivité (rien n'y est garanti) ; à Haskell, la pureté totale (TOM laisse afficher et boucler sans en faire une théorie). C'est un compromis, et ce livre le traitera comme tel : avec ses bénéfices et son prix.
:::

## 2.5 Quatrième discipline : l'explicite contre l'implicite

Un dernier principe traverse tout le langage, moins spectaculaire mais tout aussi constant : **ce qui compte est écrit**. Les conversions de types sont explicites (`to_string`, `int_to_float`), jamais automatiques. Les arguments de type des génériques s'écrivent entre crochets à chaque appel (chapitre 9). Les effets d'un calcul composé se déclarent (chapitre 15). Même l'indentation est un choix de cette famille : la structure du programme est *visible* dans le texte, pas cachée derrière des accolades que l'œil survole. Le prix est une certaine verbosité ; le bénéfice est qu'un programme TOM lu à voix haute dit à peu près tout ce qu'il fait. Pour un langage qui veut être lu par des débutants et vérifié par une machine, c'est un échange raisonnable.

## 2.6 Le vocabulaire du livre

Fixons dès maintenant les mots que nous emploierons sans relâche, avec leur sens exact dans ce livre :

- **Valeur** : une donnée manipulée par le programme (un nombre, un texte, un tableau…).
- **Type** : la catégorie d'une valeur (`Int`, `String`, `Array[Int]`…), connue et vérifiée à la compilation.
- **Expression** : un fragment de programme qui *vaut* quelque chose (`2 + 3`, `somme(4)`).
- **Instruction** : un fragment qui *fait* quelque chose (`let`, `while`, `return`…).
- **Liaison** : l'association d'un nom à une valeur par `let`.
- **Effet** : tout ce qu'un calcul fait au monde au-delà de rendre sa valeur (afficher, lire, écrire…).
- **Diagnostic** : le message structuré par lequel `tomc` refuse ou signale quelque chose.
- **Contrat** : une condition `requires`/`ensures` attachée à une fonction et vérifiée (chapitre 7).

## Résumé

- Un paradigme est un ensemble de réponses : de quoi le programme est fait, ce qui peut changer, comment les erreurs sont signalées.
- TOM est impératif discipliné : immuabilité par défaut (`let mut` pour muter, `TOM-MUT-001` sinon), pureté déclarée et vérifiée, erreurs en valeurs ou arrêts nets — jamais d'exceptions.
- Ce qui compte est écrit : conversions, génériques, effets. La lisibilité Python et la discipline Haskell sont les deux références permanentes du langage.

## Exercices

### Exercice 1 — Repérer les mutations

Dans le programme de la somme des carrés de l'exercice 3 du chapitre 1, identifiez chaque liaison : lesquelles doivent être `mut`, et pourquoi les autres ne le doivent pas ? Réécrivez le programme en ne déclarant `mut` que le strict nécessaire.

### Exercice 2 — Provoquer le garde-fou

Écrivez un programme qui déclare `let x = 10` puis tente `x += 5`. Lisez le diagnostic complet, y compris la ligne d'aide. Que propose `tomc explain` pour ce code ?

### Exercice 3 — Trier des échecs

Pour chacun de ces événements, dites s'il doit être, selon le paradigme TOM, une valeur (`Result`/`Option`) ou une erreur fatale, et justifiez en une phrase : (a) l'utilisateur saisit « abc » là où un nombre est attendu ; (b) un programme demande l'élément d'indice 12 d'un tableau de 3 éléments ; (c) un fichier de configuration n'existe pas ; (d) un compteur dépasse la capacité du type `Int`.

### Exercice 4 — Le paradigme en une page

Sans regarder le chapitre, rédigez en dix lignes maximum le paradigme de TOM à destination d'un camarade qui programme en Python. Comparez ensuite avec la section 2.4 : quels refus avez-vous oubliés ?


---

<!-- Chapitre : 03-valeurs-types.md -->
# Valeurs, types et expressions

## 3.1 Le type : un contrat sur les valeurs

Une **valeur** est une donnée : `42`, `"bonjour"`, `true`, `[1, 2, 3]`. Un **type** est l'ensemble des valeurs qu'une expression peut produire, assorti des opérations permises sur ces valeurs. Dire « `n` est de type `Int` », c'est promettre deux choses : `n` vaudra toujours un entier (jamais un texte), et les opérations entières (`+`, `%`, comparaisons…) s'appliqueront à lui. TOM est un langage à **typage statique** : ces promesses sont vérifiées par le compilateur, avant toute exécution, pour *tous* les chemins du programme — pas seulement ceux que vos tests ont empruntés.

Quand la promesse est rompue dans le texte, `tomc` refuse le programme. Voici la faute la plus simple du monde :

```tomerr
def main() -> Int:
    let x: Int = "bonjour"
    return 0
```

```diag
TOM-TYPE-001
```

La [[fig:erreur-type]] montre la session réelle correspondante : le diagnostic complet est `types.tom:2:18: erreur[TOM-TYPE-001]: types incompatibles : attendu Int, obtenu String`, et le code de sortie de `tomc` est 1 — le compilateur a refusé, rien n'a été exécuté.

@figure: erreur-type | Un refus de compilation : le diagnostic localise la faute (ligne 2, colonne 18), la nomme (`TOM-TYPE-001`) et la décrit ; le code de sortie de `tomc` est 1.

:::idee Une erreur de type n'est pas une punition
Le typage statique déplace les erreurs dans le temps : au lieu de découvrir à l'exécution, sur une donnée malencontreuse, qu'un texte a été traité comme un nombre, vous l'apprenez à la compilation, sur le texte du programme, avec la position exacte. C'est le bénéfice central du typage statique — et la raison pour laquelle TOM demande des annotations : elles sont la matière première de cette vérification.
:::

## 3.2 Les types primitifs

TOM possède cinq types primitifs, qu'il faut connaître exactement :

- **`Int`** : les entiers signés sur 64 bits, de -9 223 372 036 854 775 808 à 9 223 372 036 854 775 807. Leur arithmétique est *vérifiée* (voir §3.5).
- **`UInt`** : les entiers non signés sur 64 bits, de 0 à 18 446 744 073 709 551 615, pour les grandeurs naturellement positives et les manipulations de bits (chapitre 5 et prélude `bit_and`, `shl`…).
- **`Float`** : les nombres à virgule flottante au format IEEE-754 double précision (64 bits) — le format de presque tous les langages. Ils approchent les réels ; ils ne les égalent pas (§3.6).
- **`Bool`** : les deux valeurs `true` et `false`, résultats des comparaisons et matière des conditions.
- **`String`** : les chaînes de caractères, encodées en UTF-8, **immuables**. Leur longueur en *octets* est donnée par `byte_len` — attention, octets et caractères ne coïncident que pour l'ASCII (§3.7).
- **`Unit`** : le type à une seule valeur, qui signifie « pas de valeur utile ». C'est le type de retour par défaut d'une fonction qui ne déclare pas de `-> Type` : une telle fonction rend `Unit`, comme `stdout_write` rend en réalité un `Result[Unit, IoError]` — le `Unit` y dit « le succès ne transporte rien ».

À ces primitifs s'ajoutent les types composés que nous rencontrerons : `Option[T]` et `Result[T, E]` (chapitre 8), `Array[T]` (chapitre 5), les types que vous déclarerez (chapitre 6) et les types fonction (chapitre 11). Le crochet est la notation uniforme des paramètres de type : `Array[Int]` se lit « tableau d'entiers ».

## 3.3 Les littéraux : écrire une valeur

Un **littéral** est une valeur écrite directement dans le texte du programme. TOM reconnaît :

- les entiers décimaux, avec des soulignements de lisibilité : `1_000_000` vaut un million ; les hexadécimaux `0xFF` (255) et les binaires `0b1010` (10) ;
- les flottants, qui exigent une partie fractionnaire : `1.5`, `0.25`, `1.0e9` — mais pas `1e9`, refusé par le diagnostic `TOM-LEX-006`, qui suggère d'écrire `1.0e9` ;
- les booléens `true` et `false` ;
- les chaînes entre guillemets doubles, sur une seule ligne, avec les échappements `\\`, `\"`, `\n`, `\r`, `\t` — et *sans interpolation* : un `"total : {x}"` ne remplacera jamais `x` par sa valeur, il faut convertir et concaténer explicitement.

```tomrun
def main() -> Int:
    let million = 1_000_000
    let hexa = 0xFF
    let binaire = 0b1010
    let pi_approx = 3.14159
    let _a = stdout_write(concat(to_string(million), concat(" ", concat(to_string(hexa), concat(" ", to_string(binaire))))))
    let _b = stdout_write(concat("\n", concat(float_to_string(pi_approx), "\n")))
    return 0
```

```sortie
1000000 255 10
3.14159
```

Remarquez `to_string` et `float_to_string` : convertir une valeur en texte est une *opération*, jamais un automatisme. C'est la première application du principe d'explicite (chapitre 2) — et la première habitude à prendre.

## 3.4 Liaisons, portées et annotations

`let nom = expression` évalue l'expression et lie son résultat à `nom`. Le type de la liaison est **inféré** : déduit de l'expression par le compilateur. On peut aussi l'**annoter** : `let nom: Type = expression` ; l'annotation est alors vérifiée contre l'expression — c'est elle qui a produit le diagnostic de la section 3.1. Les annotations sont obligatoires dans les signatures de fonctions (paramètres et retour) : TOM n'infère que les liaisons locales, car une signature est un contrat public qui doit se lire.

Une liaison vit dans sa **portée** : le bloc où elle est déclarée, à partir de sa déclaration. Redéclarer le même nom dans la même portée est une erreur (`TOM-NAME-002`) ; les fonctions, elles, sont visibles dans tout le fichier, ce qui autorise la récursion mutuelle (chapitre 4).

```tomerr
def main() -> Int:
    let x = 1
    let x = 2
    return x
```

```diag
TOM-NAME-002
```

## 3.5 L'arithmétique entière : exacte ou fatale

Les opérateurs arithmétiques sont `+`, `-`, `*`, `/`, `%` (reste), avec la priorité habituelle (`*` avant `+`, parenthèses pour décider) et une évaluation de gauche à droite. Sur `Int` et `UInt`, la division tronque vers zéro et le reste prend le signe du dividende : `-7 / 2` vaut `-3`, `-7 % 2` vaut `-1`. Deux disciplines distinguent TOM de la plupart des langages :

- **La division par zéro est une erreur d'exécution fatale**, `TOM-RUN-002`, code de sortie 101. Elle n'est pas détectée à la compilation même lorsque le zéro est écrit en toutes lettres : le compilateur vérifie les types, pas les valeurs — sauf dans le cadre limité des contrats (chapitre 7).
- **Le dépassement est une erreur d'exécution fatale**, `TOM-RUN-001`. En C, `INT_MAX + 1` produit silencieusement un nombre négatif ; en TOM, le programme s'arrête net, avec un diagnostic qui montre l'opération fautive. La [[fig:depassement]] est la capture réelle de ce comportement : on y lit `dépassement de Int dans 9223372036854775807 + 1`, puis le code de sortie 101.

```tomrunerr
def main() -> Int:
    let grand = 9223372036854775807
    let trop = grand + 1
    let _r = stdout_write(to_string(trop))
    return 0
```

```diag
TOM-RUN-001
```

@figure: depassement | Le dépassement entier, capturé en direct : TOM préfère arrêter le programme plutôt que rendre un résultat faux.

:::idee Ni conversion ni débordement silencieux
Les deux disciplines de cette section sont les deux faces d'une même médaille : en TOM, un nombre ne change jamais de nature ou de valeur « tout seul ». Mélanger `Int` et `UInt` dans une opération est refusé à la compilation (il faut convertir, et certaines conversions peuvent échouer — chapitre 8) ; dépasser la capacité d'un type arrête le programme. Le résultat faux silencieux, source classique de bogues catastrophiques, est rendu impossible par construction.
:::

## 3.6 Les flottants : l'approximation assumée

`Float` suit la norme IEEE-754, comme presque partout : `0.1 + 0.2` ne vaut pas exactement `0.3`, les valeurs spéciales `inf` et `nan` existent (résultats de `sqrt(-1.0)`, `1.0 / 0.0`…), et les comparaisons suivent les règles de la norme — en particulier `nan` n'est égal à rien, pas même à lui-même. TOM n'invente rien ici, et c'est un choix : les flottants sont l'outil des grandeurs continues, où l'approximation est la nature du problème. Les fonctions du prélude `sqrt`, `sin`, `cos`, `log`, `pow` opèrent sur `Float`. En revanche, convertir un `Float` en `Int` (`float_to_int`) est une opération *surveillée* : NaN, infini ou valeur hors capacité provoquent l'erreur fatale `TOM-RUN-009` — là où un langage permissif produirait un entier absurde en silence.

:::parallele Python et Haskell devant les nombres
Python possède des entiers de précision arbitraire : `10**100` y est exact, et le dépassement n'existe pas — au prix d'une représentation et de performances variables, et d'une divergence silencieuse d'avec le matériel. Haskell distingue finement `Int` (borné, rapide), `Integer` (arbitraire) et `Double`. TOM fait le choix du matériel et de la prévisibilité : des entiers de 64 bits partout, rapides et de taille fixe, mais un dépassement *détecté* plutôt que masqué. C'est, là encore, le même pari : ce que le langage ne peut pas garantir, il le signale — bruyamment.
:::

## 3.7 Les chaînes : des octets UTF-8 immuables

Une `String` TOM est une suite d'octets encodés en UTF-8, immuable : on ne modifie pas une chaîne, on en construit une nouvelle, typiquement par `concat` (deux chaînes à la fois) ou par les fonctions de `std.text` (chapitre 12 : `repeat`, `slice`, `trim_ascii`…). Conséquence à graver dès maintenant : `byte_len("été")` vaut **5**, non 3 — chaque `é` occupe deux octets en UTF-8. Les indices et longueurs de chaînes en TOM sont des indices d'*octets* ; couper une chaîne au milieu d'un caractère est traité de façon sûre par la bibliothèque (les octets orphelins sont omis), jamais par une corruption silencieuse.

```tomrun
def main() -> Int:
    let mot = "été"
    let _a = stdout_write(concat("octets : ", to_string(byte_len(mot))))
    let _b = stdout_write(concat("\nconcaténée : ", concat(mot, " indien")))
    let _c = stdout_write("\n")
    return 0
```

```sortie
octets : 5
concaténée : été indien
```

## 3.8 Expressions et opérateurs : la table des priorités

Une **expression** vaut une valeur ; une **instruction** agit. `2 + 3 * 4` est une expression (elle vaut 14 : `*` lie plus fort que `+`) ; `let x = …` est une instruction. La priorité des opérateurs de TOM, de la plus faible à la plus forte, est la suivante — elle servira de référence pour tout le livre :

- `or` (niveau 10), puis `and` (niveau 20) — avec *court-circuit* : le membre de droite n'est évalué que si nécessaire ;
- `>>` et `>>?`, la composition des zêtas (niveau 25, chapitre 15) ;
- les comparaisons `==`, `!=`, `<`, `<=`, `>`, `>=` (niveau 30) — **non associatives** : `a < b < c` est refusé (`TOM-PARSE-003`), il faut écrire `(a < b) and (b < c)` ;
- `+`, `-` (niveau 40) ; `*`, `/`, `%` (niveau 50) ;
- `not`, `-` unaire (niveau 60) — le `-` unaire est refusé sur `UInt` (`TOM-TYPE-006`) ;
- les postfixes `.`, `[]`, `()`, `?` (niveau 70).

Les comparaisons `==` et `!=` portent sur `Int`, `UInt`, `Float`, `Bool`, `String`, et — depuis la version 0.5 du langage — par égalité *structurelle* sur les types composés (chapitre 6). Les opérateurs logiques `and`, `or`, `not` portent sur `Bool` uniquement : il n'y a pas de « vérité » des nombres ou des chaînes comme en Python. `1 and true` est une erreur de type, et c'est très bien ainsi.

## Résumé

- Le typage statique vérifie, avant l'exécution, que chaque valeur est utilisée selon son type ; la violation typique est `TOM-TYPE-001`.
- Primitifs : `Int` et `UInt` (64 bits), `Float` (IEEE-754), `Bool`, `String` (UTF-8 immuable, longueurs en octets), `Unit`.
- Littéraux : `1_000`, `0xFF`, `0b1010`, flottants à partie fractionnaire obligatoire, chaînes sans interpolation.
- Arithmétique entière exacte ou fatale : division par zéro `TOM-RUN-002`, dépassement `TOM-RUN-001`, code de sortie 101.
- `let` infère le type ; les annotations sont vérifiées ; une portée n'admet qu'une déclaration par nom.
- Priorités : `or` < `and` < composition < comparaisons (non associatives) < `+ -` < `* / %` < unaires < postfixes.

## Exercices

### Exercice 1 — Prévoir les types

Pour chaque expression, donnez son type et sa valeur, puis vérifiez en l'affichant dans un programme : (a) `7 / 2` ; (b) `7 % 2` ; (c) `-7 / 2` ; (d) `7.0 / 2.0` ; (e) `0x10 + 0b10` ; (f) `byte_len("TOM")` ; (g) `byte_len("ζ")`.

### Exercice 2 — Le million et un

Écrivez un programme qui calcule `9223372036854775807 + 1` *sans* l'écrire en littéraux (par exemple en partant de `4611686018427387904 * 2`). Le dépassement est-il toujours détecté ? Pourquoi le compilateur ne peut-il pas le refuser dès la compilation ?

### Exercice 3 — Chaînes honnêtes

Écrivez un programme qui affiche, pour le mot « zêta », son nombre d'octets, puis le mot répété trois fois en utilisant `concat` (sans `std.text` pour l'instant). Combien d'appels à `concat` sont nécessaires ?

### Exercice 4 — Chasse aux erreurs

Le programme suivant contient trois erreurs de trois familles différentes. Trouvez-les à la lecture, puis confirmez avec `tomc` une par une : `def main() -> Int:` / `let f = 2e3` / `let x: String = 42` / `x = "ok"` / `return 0` (chaque ligne indentée comme il se doit sous le `def`).

### Exercice 5 — Priorités

Sans parenthèses ajoutées, que valent `2 + 3 * 4 % 5`, `not true == false`, `1 + 2 == 3 and 4 < 5` ? Vérifiez par programme, puis expliquez chaque résultat par la table des priorités.


---

<!-- Chapitre : 04-fonctions-purete.md -->
# Fonctions et pureté

## 4.1 Définir une fonction

Une **fonction** est un calcul nommé, paramétré et typé. Sa déclaration donne, dans l'ordre : le mot-clé `def`, le nom, les **paramètres** entre parenthèses — chacun avec son nom *et* son type —, le type de retour après `->`, et le **corps** : un bloc indenté d'instructions qui se termine par `return` (ou rend `Unit` si aucun type de retour n'est déclaré).

```tomrun
def carre(x: Int) -> Int:
    return x * x

def saluer(nom: String) -> String:
    return concat("Bonjour, ", concat(nom, " !"))

def main() -> Int:
    let _a = stdout_write(concat(to_string(carre(7)), "\n"))
    let _b = stdout_write(concat(saluer("Ada"), "\n"))
    return 0
```

```sortie
49
Bonjour, Ada !
```

Trois règles structurent toutes les fonctions TOM :

- **Les signatures sont explicites.** Les types des paramètres et du retour s'écrivent toujours ; le compilateur ne les infère pas. Une signature est un contrat de lecture autant que de vérification.
- **Pas de surcharge.** Deux fonctions du même fichier ne peuvent pas porter le même nom, même avec des paramètres différents : le nom désigne une seule fonction. (Le chapitre 10 montrera comment les traits offrent une forme contrôlée de spécialisation par type.)
- **Les fonctions sont visibles dans tout le fichier.** Une fonction peut en appeler une autre déclarée plus bas, et deux fonctions peuvent s'appeler mutuellement (§4.4). En revanche, il n'existe pas de fonction *imbriquée* : toute fonction se déclare au niveau du fichier.

L'**appel** s'écrit `nom(arguments)`, les arguments étant évalués de gauche à droite. Une fonction qui ne rend rien d'utile omet le `-> Type` : elle rend `Unit`, et son corps peut se terminer sans `return`, ou par un `return` nu.

## 4.2 La valeur de retour et les sorties anticipées

`return expression` évalue l'expression, termine l'appel en cours et rend la valeur à l'appelant. Il peut apparaître plusieurs fois : chaque chemin du corps doit, soit atteindre un `return` du bon type, soit — pour les fonctions `Unit` — atteindre la fin du bloc. Un usage idiomatique consiste à traiter les cas simples d'abord et à « sortir tôt » :

```tomrun
def mention(note: Int) -> String:
    if note < 0:
        return "note invalide"
    if note < 10:
        return "ajourné"
    if note < 12:
        return "passable"
    if note < 16:
        return "bien"
    return "excellent"

def main() -> Int:
    let _a = stdout_write(concat(mention(9), concat(" / ", mention(15))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
ajourné / bien
```

:::piege Oublier un chemin
Si une fonction déclarée `-> Int` peut atteindre la fin de son corps sans `return`, le compilateur la refuse : chaque chemin doit rendre une valeur du type annoncé. C'est une conséquence directe du typage des signatures : l'appelant compte sur un `Int`, il n'est pas question de lui rendre « rien » sur un chemin oublié. Relisez vos fins de fonction : le cas général doit y figurer, pas seulement les cas particuliers.
:::

## 4.3 Fonctions pures, fonctions impures

Revenons à la notion du chapitre 2. Une fonction est **pure** si son résultat ne dépend que de ses arguments et si elle n'a aucun effet sur le monde. `carre` et `mention` ci-dessus sont pures. `main` ne l'est pas : elle affiche. TOM permet de *déclarer* cette propriété par le mot-clé `pure`, placé avant `def` :

```tomrun
pure def triple(x: Int) -> Int:
    return 3 * x

pure def aire_carre(cote: Int) -> Int:
    return triple(cote) * cote / 3

def main() -> Int:
    let _r = stdout_write(concat(to_string(aire_carre(5)), "\n"))
    return 0
```

```sortie
25
```

La déclaration est **vérifiée** : une fonction `pure` ne peut appeler que des fonctions pures. Le prélude classe ses fonctions : `to_string`, `concat`, `parse_int`, les mathématiques sont pures ; `stdout_write`, `stdin_read_line`, `random_int`, les accès aux fichiers sont impures. Tenter d'afficher depuis une fonction pure est refusé à la compilation :

```tomerr
pure def bavarde(x: Int) -> Int:
    let _r = stdout_write("je calcule")
    return x * 2

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-013
```

Le diagnostic `TOM-TYPE-013` est la sentinelle de la pureté. Remarquez le mécanisme : la pureté se *propage* — si `aire_carre` appelle `triple`, la pureté de `triple` doit être établie pour que celle d'`aire_carre` le soit. En lisant une signature `pure def`, vous savez donc quelque chose de fort : *tout* le calcul en aval est sans effet. Inversement, une fonction sans `pure` peut tout faire — et c'est pourquoi les bibliothèques bien écrites déclarent `pure` partout où c'est vrai : c'est une documentation que la machine relit à chaque compilation.

Deux précisions importantes. D'abord, appeler une *valeur* fonction (chapitre 11) depuis une fonction pure est en général refusé : la pureté d'une fonction reçue en argument est inconnue. Ensuite, `main` elle-même peut être déclarée `pure def main` — à condition de ne rien afficher ni lire : un tel programme calcule et rend son code de sortie, rien de plus.

:::idee La pureté est un fait vérifié, pas une intention
Dans beaucoup de langages, « cette fonction est pure » est un commentaire que rien ne contrôle. En TOM, c'est une propriété du programme au même titre que les types : déclarée dans la signature, propagée par les appels, sanctionnée par `TOM-TYPE-013`. Nous verrons qu'elle sert de fondation aux contrats (chapitre 7), aux opérations fonctionnelles (chapitre 11) et aux effets des zêtas (chapitre 15).
:::

## 4.4 Récursion

Une fonction peut s'appeler elle-même : c'est la **récursion**. La définition récursive classique comporte un *cas de base* (qui termine) et un *cas inductif* (qui se ramène au cas de base) :

```tomrun
def factorielle(n: Int) -> Int:
    if n <= 1:
        return 1
    return n * factorielle(n - 1)

def main() -> Int:
    let _r = stdout_write(concat(to_string(factorielle(10)), "\n"))
    return 0
```

```sortie
3628800
```

Deux fonctions peuvent aussi s'appeler l'une l'autre — **récursion mutuelle** —, puisque les fonctions sont visibles dans tout le fichier :

```tomrun
def pair(n: Int) -> Bool:
    if n == 0:
        return true
    return impair(n - 1)

def impair(n: Int) -> Bool:
    if n == 0:
        return false
    return pair(n - 1)

def main() -> Int:
    let _r = stdout_write(concat(bool_to_string(pair(10)), concat(" ", bool_to_string(impair(7)))))
    let _s = stdout_write("\n")
    return 0
```

```sortie
true true
```

La récursion consomme de la **pile d'appels** : chaque appel en cours occupe un cadre en mémoire. Une récursion trop profonde — par exemple `pair(10_000_000)` — épuise la pile et provoque l'erreur fatale `TOM-RUN-007`. TOM ne transforme pas les appels récursifs terminaux en boucles : lorsqu'un calcul doit itérer très longtemps, écrivez une boucle (chapitre 5). La récursion est l'outil des problèmes *structurellement* récursifs — arbres, expressions, divisions du problème —, pas un substitut universel à l'itération.

:::parallele Définir et appeler : Python, Haskell, TOM
Python définit par `def nom(x):` sans types obligatoires (les annotations y sont consultatives) et laisse les fonctions se déclarer n'importe où, y compris dans d'autres fonctions ; la pureté n'y est qu'une convention. Haskell définit par équations — `carre x = x * x` — et *toutes* ses fonctions sont pures, les effets étant relégués dans des types spéciaux ; la récursion y est l'outil d'itération principal, les boucles n'existant pas. TOM prend le milieu qui le caractérise : syntaxe impérative explicite (paramètres typés, `return`), pureté optionnelle mais vérifiée, récursion disponible mais boucles assumées. Aucune de ces positions n'est « la bonne » dans l'absolu ; elles se jugent aux erreurs qu'elles préviennent.
:::

## 4.5 Un avant-goût des contrats

Il manque encore quelque chose à nos fonctions : exprimer *ce qu'elles supposent* et *ce qu'elles garantissent*. Que se passe-t-il si l'on appelle `factorielle(-3)` ? Le programme boucle… non : `n <= 1` termine immédiatement et rend 1 — un résultat faux en silence, le pire des mondes. TOM permet d'attacher à la fonction des **clauses de contrat**, en tête de son corps : `requires` pour la précondition (ce que l'appelant doit garantir), `ensures` pour la postcondition (ce que la fonction garantit, avec le mot `result` pour désigner sa valeur de retour) :

```tomrun
def factorielle(n: Int) -> Int:
    requires n >= 0
    ensures result >= 1
    if n <= 1:
        return 1
    return n * factorielle(n - 1)

def main() -> Int:
    let _r = stdout_write(concat(to_string(factorielle(5)), "\n"))
    return 0
```

```sortie
120
```

Avec ce contrat, `factorielle(-3)` n'est plus un mensonge silencieux : c'est une violation détectée, erreur fatale `TOM-RUN-011`. Le chapitre 7 est entièrement consacré aux contrats — leur vérification à l'exécution, le prouveur qui démontre certaines clauses à la compilation, et l'honnêteté requise sur ce qui est prouvé et ce qui ne l'est pas. Pour l'instant, retenez la place de la notion : le contrat fait partie de la *signature élargie* de la fonction ; il se lit comme elle et se vérifie comme les types.

## Résumé

- Une fonction se déclare `def nom(param: Type, …) -> Type:` ; signatures toujours explicites, pas de surcharge, visibilité dans tout le fichier, pas d'imbrication.
- `return` termine l'appel ; chaque chemin doit rendre le type annoncé.
- `pure def` déclare la pureté ; le compilateur la propage et la sanctionne (`TOM-TYPE-013`). Les fonctions du prélude sont classées pures ou impures.
- Récursion simple et mutuelle ; la profondeur est bornée par la pile (`TOM-RUN-007`) — les longues itérations relèvent des boucles.
- Les contrats (`requires`/`ensures`) prolongent la signature ; aperçu ici, traitement complet au chapitre 7.

## Exercices

### Exercice 1 — Fonctions élémentaires

Écrivez `pure def maximum(a: Int, b: Int) -> Int`, puis `pure def maximum3(a: Int, b: Int, c: Int) -> Int` en réutilisant `maximum`. Testez les deux sur des valeurs qui distinguent tous les cas (égalités comprises).

### Exercice 2 — Provoquer la sentinelle

Déclarez une fonction `pure` qui appelle `random_int`. Quel diagnostic obtenez-vous ? Retirez ensuite le mot `pure` de la *bonne* fonction pour faire taire le compilateur — il y a un choix à faire : laquelle des deux fonctions devait changer, et pourquoi ?

### Exercice 3 — Fibonacci deux fois

Écrivez `fib` récursive naïve (cas de base `n < 2`), puis une version itérative avec deux `let mut`. Comparez le temps d'exécution ressenti pour `fib(30)` dans les deux versions. Qu'en déduisez-vous sur la récursion naïve ?

### Exercice 4 — Un contrat qui parle

Ajoutez à `somme_jusqua` du chapitre 1 un contrat complet : précondition sur `n`, postcondition reliant `result` et `n` dans le cas `n == 0` et `n == 1`. Appelez-la avec `-1` depuis `main` et lisez le diagnostic obtenu.


---

<!-- Chapitre : 05-controle-motifs.md -->
# Contrôle de flux et filtrage par motifs

## 5.1 Le flot d'exécution

Par défaut, les instructions d'un bloc s'exécutent dans l'ordre du texte, de haut en bas. Le **contrôle de flux** est l'ensemble des constructions qui dévient de cet ordre : choisir (`if`, `match`), répéter (`while`, `for`), interrompre (`break`, `continue`, `return` déjà vu). Ce chapitre les présente toutes, avec le soin que mérite la partie la plus « impérative » du langage — celle où TOM ressemble le plus à Python, et où sa discipline reste néanmoins visible.

## 5.2 Choisir : `if`, `elif`, `else`

La condition d'un `if` est une expression de type `Bool` — rien d'autre : pas de conversion des nombres ou des chaînes en « vérité ». Les branches sont des blocs indentés ; `elif` enchaîne les alternatives ; `else` attrape le reste. Le `if` est une *instruction* : il ne vaut rien, il agit. (Pour « choisir une valeur », on écrira des fonctions avec des `return`, comme au chapitre 4, ou un `match` lorsque les cas sont des formes.)

```tomrun
def signe(n: Int) -> String:
    if n < 0:
        return "négatif"
    elif n == 0:
        return "nul"
    else:
        return "positif"

def main() -> Int:
    let _a = stdout_write(concat(signe(-3), concat(" ", concat(signe(0), concat(" ", signe(8))))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
négatif nul positif
```

## 5.3 Répéter sous condition : `while`

`while condition:` répète son bloc tant que la condition est vraie ; elle est évaluée avant chaque tour. Toute boucle `while` bien élevée repose sur un **variant** : une quantité qui progresse vers la sortie (ici `i` croît vers `n`). Sans variant, la boucle est infinie — TOM ne vous en empêche pas : une boucle infinie est un programme valide, simplement un programme qui ne termine pas.

```tomrun
def nombre_de_chiffres(n: Int) -> Int:
    let mut reste = n
    let mut compte = 0
    if reste == 0:
        return 1
    while reste != 0:
        reste = reste / 10
        compte += 1
    return compte

def main() -> Int:
    let _r = stdout_write(concat(to_string(nombre_de_chiffres(2026)), "\n"))
    return 0
```

```sortie
4
```

Remarquez le traitement explicite du cas `0` : `while` ne fait aucun tour quand la condition est fausse d'emblée, et un programme correct doit décider ce que vaut ce cas-là. C'est le genre de décision que les contrats du chapitre 7 aideront à formuler.

## 5.4 Les tableaux, première rencontre : `Array[T]`

Pour répéter sur une collection, il faut une collection. Le type `Array[T]` — tableau d'éléments de type `T`, dans l'ordre, de longueur variable — est le premier type composé du livre. On le construit par un **littéral** `[1, 2, 3]` (éléments de même type, sinon erreur de type), par `array_new[T]()` (tableau vide), et on le fait grandir par `array_push[T](a, x)`, qui rend un **nouveau** tableau — le tableau d'origine n'est pas modifié, fidélité à la sémantique de valeur du chapitre 2. L'accès se fait par `a[i]`, indice de type `Int`, à partir de 0 ; `array_len[T](a)` donne la longueur.

```tomrun
def main() -> Int:
    let mut notes = array_new[Int]()
    notes = array_push[Int](notes, 12)
    notes = array_push[Int](notes, 15)
    notes = array_push[Int](notes, 9)
    let _a = stdout_write(concat("longueur : ", to_string(array_len[Int](notes))))
    let _b = stdout_write(concat("\npremière : ", to_string(notes[0])))
    let _c = stdout_write("\n")
    return 0
```

```sortie
longueur : 3
première : 12
```

Sortir du tableau — indice négatif ou supérieur ou égal à la longueur — est une erreur fatale vérifiée à l'exécution, `TOM-RUN-008`, code 101. Ni lecture d'une mémoire étrangère comme en C, ni valeur spéciale silencieuse : un arrêt net et diagnostiqué.

```tomrunerr
def main() -> Int:
    let a = [10, 20, 30]
    let _r = stdout_write(to_string(a[3]))
    return 0
```

```diag
TOM-RUN-008
```

## 5.5 Répéter sur un tableau : `for`

`for x in tableau:` parcourt les éléments dans l'ordre ; la variable de boucle est une liaison *immuable*, locale au corps. Le tableau parcouru est figé à l'entrée de la boucle : modifier la variable qui le contient dans le corps ne change pas le parcours en cours. Le `for` n'accepte que les `Array` — tenter de parcourir un `Int` ou une `String` est une erreur de type (`TOM-TYPE-001`) : en particulier, on ne parcourt pas une chaîne caractère par caractère, car TOM raisonne en octets (chapitre 3) ; la bibliothèque `std.text` offre les parcours pertinents.

```tomrun
def somme(a: Array[Int]) -> Int:
    let mut total = 0
    for x in a:
        total += x
    return total

def main() -> Int:
    let _r = stdout_write(concat(to_string(somme([4, 8, 15, 16, 23, 42])), "\n"))
    return 0
```

```sortie
108
```

## 5.6 Interrompre : `break` et `continue`

`break` sort immédiatement de la boucle englobante ; `continue` passe au tour suivant. Hors d'une boucle, ce sont des erreurs de syntaxe. Leur bon usage est la *sortie de recherche* : on parcourt jusqu'à trouver, puis on s'arrête.

```tomrun
def premier_indice(a: Array[Int], cible: Int) -> Int:
    let mut i = 0
    let mut trouve = -1
    while i < array_len[Int](a):
        if a[i] == cible:
            trouve = i
            break
        i += 1
    return trouve

def main() -> Int:
    let _r = stdout_write(concat(to_string(premier_indice([5, 7, 9, 7], 9)), "\n"))
    return 0
```

```sortie
2
```

:::piege `break` n'est pas un `return`
Confondre les deux est un classique : `break` ne fait que quitter la boucle — le code *après* la boucle s'exécutera, avec les variables dans l'état où la sortie les a laissées (d'où la variable `trouve` initialisée à -1 ci-dessus, qui sert de signal « pas trouvé »). Si l'intention est de terminer la fonction, écrivez `return`. Et si le « pas trouvé » doit être distingué proprement d'un indice, le chapitre 8 présentera le type fait pour cela : `Option`.
:::

## 5.7 Choisir par la forme : `match`

Reste le choix le plus caractéristique de TOM : le **filtrage par motifs**. `match valeur:` examine une valeur et exécute le bloc du premier **motif** qui correspond. Un motif peut être un littéral (`0`, `"quit"`), le joker `_` (tout, sans rien lier), un nom minuscule (qui lie la valeur à ce nom dans le bloc), ou — dès le chapitre 6 — un constructeur de type de données. Le compilateur vérifie l'**exhaustivité** : s'il existe une valeur qu'aucun motif ne couvre, le programme est refusé (`TOM-TYPE-011`). Cette garantie est précieuse : elle interdit d'oublier un cas.

```tomrun
def nom_du_jour(n: Int) -> String:
    let mut nom = ""
    match n:
        1:
            nom = "lundi"
        2:
            nom = "mardi"
        3:
            nom = "mercredi"
        4:
            nom = "jeudi"
        5:
            nom = "vendredi"
        6:
            nom = "samedi"
        7:
            nom = "dimanche"
        _:
            nom = "jour inconnu"
    return nom

def main() -> Int:
    let _r = stdout_write(concat(nom_du_jour(3), concat(" / ", nom_du_jour(9))))
    let _s = stdout_write("\n")
    return 0
```

```sortie
mercredi / jour inconnu
```

Notez la mécanique : un motif littéral ne couvre que lui-même ; sans le bras `_`, le `match` ci-dessus serait rejeté comme non exhaustif — TOM sait que les entiers ne s'arrêtent pas à 7. Sur les types énumérés du chapitre 6, l'exhaustivité devient un outil de conception : ajouter un cas à un type rend *automatiquement* incomplets tous les `match` qui l'avaient oublié, et le compilateur les signale un par un. C'est l'une des formes les plus concrètes du pari de TOM : faire de l'oubli une erreur de compilation.

## 5.8 Exemple développé : FizzBuzz

Assemblons tout le chapitre dans le classique FizzBuzz — pour les entiers de 1 à 20, afficher « Fizz » si l'entier est multiple de 3, « Buzz » s'il est multiple de 5, « FizzBuzz » s'il est multiple des deux, l'entier lui-même sinon. La structure du chapitre 4 (une fonction pure qui décide, une fonction `main` qui affiche) donne :

```tomrun
def ligne(n: Int) -> String:
    if n % 15 == 0:
        return "FizzBuzz"
    elif n % 3 == 0:
        return "Fizz"
    elif n % 5 == 0:
        return "Buzz"
    else:
        return to_string(n)

def main() -> Int:
    let mut i = 1
    while i <= 20:
        let _r = stdout_write(ligne(i))
        let _s = stdout_write("\n")
        i += 1
    return 0
```

```sortie
1
2
Fizz
4
Buzz
Fizz
7
8
Fizz
Buzz
11
Fizz
13
14
FizzBuzz
16
17
Fizz
19
Buzz
```

L'ordre des tests est la seule subtilité : tester les multiples de 15 *avant* ceux de 3 et de 5, faute de quoi « FizzBuzz » ne serait jamais atteint. Un `match` sur le couple de restes serait possible, mais illisible ; le chapitre 11 montrera comment ce genre de programme se réécrit en style fonctionnel.

:::parallele Le contrôle de flux ailleurs
Python offre `if`/`while`/`for` presque à l'identique — TOM le lui emprunte, jusqu'au `for` qui parcourt une collection plutôt qu'un compteur. Deux différences de discipline : en Python, le `for` parcourt *tout* itérable (chaînes comprises) et les conditions acceptent toute valeur « truthy » ; en TOM, le `for` est réservé aux tableaux et les conditions sont des `Bool`, point. Haskell, lui, n'a ni boucle ni `if` instruction : il a des expressions `if … then … else` (qui valent), des gardes et la récursion. Le filtrage par motifs vient de cette famille : TOM le reçoit sous forme d'instruction, avec le même bénéfice — l'exhaustivité vérifiée — que les langages fonctionnels lui connaissent depuis longtemps.
:::

## Résumé

- `if`/`elif`/`else` sur des `Bool` uniquement ; `while` répète sous condition, guidé par un variant.
- `Array[T]` : littéraux, `array_new`, `array_push` (nouveau tableau), accès `a[i]` vérifié (`TOM-RUN-008`), `array_len`.
- `for x in tableau` parcourt dans l'ordre, variable immuable, tableau figé à l'entrée ; réservé aux tableaux.
- `break` quitte la boucle (pas la fonction), `continue` passe au tour suivant.
- `match` choisit par la forme ; motifs littéraux, liaison, `_` ; exhaustivité vérifiée (`TOM-TYPE-011`).

## Exercices

### Exercice 1 — Collatz

Écrivez un programme qui, pour 27, affiche le nombre d'étapes de la suite de Collatz (si n est pair, n/2 ; sinon 3n+1 ; on s'arrête à 1). Le résultat attendu est 111. Structurez : une fonction pure qui compte, un `main` qui affiche.

### Exercice 2 — Recherche et absence

Réécrivez `premier_indice` avec un `for` et un compteur manuel, puis modifiez le programme pour afficher « absent » lorsque la cible n'est pas dans le tableau (testez les deux cas). Quelle information le type `Int` de retour vous empêche-t-il de distinguer proprement ?

### Exercice 3 — Le match des saisons

Écrivez `saison(mois: Int) -> String` par un `match` à douze bras, puis une seconde version qui regroupe les mois par motifs multiples… — attention : TOM n'a pas de motif « ou ». Comment contourner proprement ? Comparez la lisibilité des deux versions.

### Exercice 4 — Boucle à variant

Écrivez `pgcd(a: Int, b: Int) -> Int` par l'algorithme d'Euclide avec `while` et `%`. Identifiez le variant de la boucle et la condition qui garantit la terminaison ; testez `pgcd(48, 36) = 12` et `pgcd(17, 5) = 1`.

### Exercice 5 — FizzBuzz à l'envers

Modifiez FizzBuzz pour parcourir de 20 à 1, puis pour ne compter (sans les afficher) que les multiples de 3 : affichez le compte final. Quel rôle joue `continue` dans votre version ?


---

<!-- Chapitre : 06-donnees.md -->
# Données : `enum` et `struct`

## 6.1 Modéliser : le programme parle du monde

Jusqu'ici, nos programmes manipulaient des nombres et des textes. Les programmes réels parlent de *choses* : un point du plan, un coup aux échecs, un utilisateur, une commande. Le chapitre des *Classes* du cours de Yunès pose la question fondatrice : comment passer du monde — des entités, leurs propriétés, leurs comportements — à leur représentation dans le programme ? La réponse de TOM n'est pas la classe à héritage des langages objets, mais un couple plus sobre et plus strict : le **`struct`**, qui regroupe des données, et l'**`enum`**, qui énumère des cas. Ce chapitre les présente, ainsi que la sémantique de valeur qui les rend prévisibles.

## 6.2 Le `struct` : regrouper des champs

Un `struct` déclare un type nouveau comme un produit de **champs** nommés et typés :

```tomrun
struct Point:
    x: Int
    y: Int

def somme(p: Point) -> Int:
    return p.x + p.y

def main() -> Int:
    let p = Point(3, 4)
    let _a = stdout_write(concat("somme = ", to_string(somme(p))))
    let _b = stdout_write(concat("\ndeplace = ", to_string(somme(Point(p.x + 1, p.y + 1)))))
    let _c = stdout_write("\n")
    return 0
```

```sortie
somme = 7
deplace = 9
```

Le **constructeur** porte le nom du type et reçoit les champs *dans l'ordre de déclaration* : `Point(3, 4)`. L'accès à un champ se fait par `p.x` ; l'affectation de champ `p.x = v` est permise si `p` est une liaison `mut` — la mutation reste, comme toujours, déclarée et locale. Un type utilisateur porte un nom capitalisé, unique dans le fichier ; tenter de redéfinir un nom déjà pris (par un primitif, un autre type, ou un variant) est refusé (`TOM-NAME-005`). Les champs sont uniques dans leur `struct`.

Un `struct` n'a ni méthodes ni héritage : les opérations sur un `Point` sont des *fonctions* qui le reçoivent en paramètre. Ce choix, qui surprend les habitués des classes, a une vertu : le graphe des opérations est plat et lisible, et le chapitre 10 montrera comment les *traits* restaurent, sans héritage, la possibilité d'écrire des opérations communes à plusieurs types.

## 6.3 L'`enum` : énumérer les cas

Un `enum` déclare un type comme une **alternative** entre des **variants** nommés. Un variant peut porter des données (ses *charges*), entre parenthèses :

```tomrun
enum Coup:
    Prendre(Int)
    Abandonner

def decrire(c: Coup) -> String:
    let mut texte = ""
    match c:
        Prendre(n):
            texte = concat("prendre ", to_string(n))
        Abandonner:
            texte = "abandonner"
    return texte

def main() -> Int:
    let _a = stdout_write(concat(decrire(Prendre(3)), concat(" / ", decrire(Abandonner))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
prendre 3 / abandonner
```

La construction d'un variant avec charges est un appel : `Prendre(3)` ; un variant sans charge s'utilise nu : `Abandonner`. Les noms de variants sont capitalisés et uniques *dans tout le fichier* — les constructeurs se résolvent par leur seul nom, sans préfixe. Dans un `match`, le motif `Prendre(n)` correspond au variant et lie sa charge à `n` ; les motifs peuvent s'imbriquer (un variant dans un variant) et se combiner aux motifs littéraux et au joker.

La garantie du chapitre 5 devient ici un outil de conception : le `match` sur un `enum` doit couvrir *tous* les variants, ou comporter un `_`. Oublier un cas est refusé :

```tomerr
enum Lumiere:
    Rouge
    Orange
    Vert

def action(l: Lumiere) -> String:
    let mut s = ""
    match l:
        Rouge:
            s = "stop"
        Vert:
            s = "allez-y"
    return s

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-011
```

Réfléchissez à ce que cela signifie à l'échelle d'un programme réel : le jour où l'on ajoute le variant `Clignotant` à `Lumiere`, le compilateur désigne *tous* les `match` devenus incomplets. La maintenance cesse d'être une chasse au trésor.

:::idee Produit et somme : les deux formes de toute donnée
Un `struct` est un **produit** : une valeur de `Point` contient un `x` *et* un `y`. Un `enum` est une **somme** : une valeur de `Coup` est `Prendre` *ou* `Abandonner`. Toute donnée composée de TOM — et, Haskell le montre depuis longtemps, de bien des langages — se ramène à ces deux formes combinées. Les langages objets atteignent des effets voisins par l'héritage (une classe mère, des sous-classes) ; la somme explicite a sur l'héritage un avantage décisif : la liste des cas est *close* et *connue du compilateur*, donc vérifiable exhaustivement.
:::

## 6.4 Sémantique de valeur : copier plutôt que partager

Que vaut `let q = p` lorsque `p` est un `Point` ? En TOM, `q` reçoit une **copie** de la valeur : modifier ensuite `q.x` ne touche pas `p`. C'est la **sémantique de valeur**, et elle vaut pour les `struct`, les `enum`, et — sous une forme optimisée — pour les `Array` et les `String`.

```tomrun
struct Point:
    x: Int
    y: Int

def main() -> Int:
    let p = Point(1, 2)
    let mut q = p
    q.x = 99
    let _a = stdout_write(concat("p.x = ", concat(to_string(p.x), concat(", q.x = ", to_string(q.x)))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
p.x = 1, q.x = 99
```

Pour les tableaux, la copie intégrale à chaque liaison serait coûteuse ; TOM emploie le **comptage de références** assorti de la **copie à l'écriture** : deux tableaux peuvent partager le même stockage tant qu'aucun n'écrit ; la première écriture sur un tableau partagé le *détache* (copie de l'en-tête et des éléments) avant de modifier. Le comportement observable est exactement celui d'une copie — l'optimisation est invisible, sauf en performance. La [[fig:tableau-memoire]] montre la disposition mémoire qui rend ce mécanisme possible : un en-tête (compteur de références, longueur, capacité) suivi des éléments.

@figure: tableau-memoire | Disposition mémoire d'un `Array[T]` : l'en-tête partagé porte le compteur qui décide, à la première écriture, du détachement (copie à l'écriture).

```tomrun
def main() -> Int:
    let a = [1, 2, 3]
    let mut b = a
    b[0] = 99
    let _r = stdout_write(concat(to_string(a[0]), concat(" ", to_string(b[0]))))
    let _s = stdout_write("\n")
    return 0
```

```sortie
1 99
```

:::piege Le partage invisible des langages à références
En Python, `b = a` sur une liste ne copie rien : `b[0] = 99` modifie aussi `a`, et ce partage implicite est une source inépuisable de bogues d'action à distance. En TOM, la question ne se pose pas : la valeur de `a` ne peut pas changer sous l'effet d'une écriture sur `b`. Si vous venez de Python, c'est probablement le changement d'habitude le plus rentable de ce livre.
:::

## 6.5 L'égalité structurelle

Comparer deux valeurs composées se fait par `==` et `!=`, définis **structurellement** : deux `struct` sont égaux si leurs champs sont égaux dans l'ordre ; deux `enum` s'ils portent le même variant avec des charges égales ; deux tableaux s'ils ont même longueur et des éléments égaux dans l'ordre. La règle est récursive : elle descend dans les composants, qui doivent eux-mêmes être comparables (les types fonction et `Unit` ne le sont pas ; comparer des `Unit` est refusé par `TOM-TYPE-006`). Les opérateurs d'ordre (`<`, `<=`…) restent, eux, réservés aux nombres : il n'y a pas d'ordre naturel des points ou des coups.

```tomrun
struct Point:
    x: Int
    y: Int

def main() -> Int:
    let memes = [1, 2, 3] == [1, 2, 3]
    let meme_point = Point(3, 4) == Point(3, 4)
    let _a = stdout_write(concat(bool_to_string(memes), concat(" ", bool_to_string(meme_point))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
true true
```

## 6.6 Types récursifs

Un type peut se mentionner lui-même, à condition de passer par une indirection — un `Array` ou un autre type composé —, faute de quoi sa taille serait infinie et le compilateur le refuse. L'exemple canonique est la liste chaînée par tableaux… ou, plus directement, l'arbre :

```tomrun
enum Arbre:
    Feuille(Int)
    Noeud(Array[Arbre])

def somme_arbre(a: Arbre) -> Int:
    let mut total = 0
    match a:
        Feuille(v):
            total = v
        Noeud(enfants):
            for e in enfants:
                total += somme_arbre(e)
    return total

def main() -> Int:
    let a = Noeud([Feuille(1), Noeud([Feuille(2), Feuille(3)]), Feuille(4)])
    let _r = stdout_write(concat(to_string(somme_arbre(a)), "\n"))
    return 0
```

```sortie
10
```

## 6.7 Exemple développé : les pièces d'un échiquier

Terminons par un modèle qui servira de fil discret jusqu'au projet final du chapitre 16 : les pièces d'échecs. Un `enum` pour la pièce (avec le camp comme charge ou comme type compagnon), un `struct` pour la case, et un `match` pour la valeur matérielle :

```tomrun
enum Piece:
    Pion
    Cavalier
    Fou
    Tour
    Dame
    Roi

pure def valeur(p: Piece) -> Int:
    let mut v = 0
    match p:
        Pion:
            v = 100
        Cavalier:
            v = 300
        Fou:
            v = 300
        Tour:
            v = 500
        Dame:
            v = 900
        Roi:
            v = 0
    return v

def main() -> Int:
    let armee = [Dame, Tour, Cavalier, Pion, Pion]
    let mut total = 0
    for p in armee:
        total += valeur(p)
    let _r = stdout_write(concat("matériel : ", concat(to_string(total), "\n")))
    return 0
```

```sortie
matériel : 1900
```

Notez que `valeur` est déclarée `pure` : elle ne fait que calculer. Et notez ce qui se passerait si une sixième pièce apparaissait dans l'`enum` : le `match` de `valeur` deviendrait non exhaustif, et le compilateur exigerait sa mise à jour. La donnée et ses traitements vieillissent ensemble, sous surveillance.

:::parallele Classes contre types algébriques
Le cours de Yunès montre comment le C++ modélise par classes : état encapsulé, méthodes, puis héritage pour la spécialisation. Haskell modélise par *types algébriques* : `data Piece = Pion | Cavalier | …`, produits par des enregistrements — exactement le couple `enum`/`struct` de TOM, qui en hérite presque tel quel. Python, sans classes obligatoires, utilise souvent des tuples, des dictionnaires ou des `dataclasses` sans garantie d'exhaustivité. La position de TOM est celle de Haskell, pour une raison que le chapitre 10 nuancera : la donnée est *close* (la liste des cas est finie et connue), tandis que le comportement ouvert — ajouter des opérations — sera l'affaire des traits, pas de l'héritage.
:::

## Résumé

- `struct` = produit de champs nommés ; constructeur positionnel ; accès `p.champ` ; pas de méthodes ni d'héritage.
- `enum` = somme de variants, avec charges ; construction par appel ou nom nu ; noms de variants uniques dans le fichier.
- `match` sur les types composés : motifs constructeurs, imbrication, exhaustivité vérifiée (`TOM-TYPE-011`).
- Sémantique de valeur partout : copies pour `struct`/`enum`, comptage de références et copie à l'écriture pour `Array`/`String`.
- Égalité structurelle `==`/`!=` récursive ; pas d'opérateurs d'ordre sur les composés.
- Types récursifs par indirection (`Array`).

## Exercices

### Exercice 1 — Un rectangle bien élevé

Déclarez `struct Rectangle: largeur: Int, hauteur: Int`, puis les fonctions pures `aire`, `perimetre` et `est_carre`. Que se passe-t-il si l'on construit `Rectangle(3)` ? Et `Rectangle(3, 4, 5)` ? Lisez les diagnostics.

### Exercice 2 — Les feux tricolores, suite

reprenez l'`enum Lumiere` de la section 6.3, complétez `action`, puis ajoutez le variant `Clignotant`. Laissez le compilateur vous guider : listez tous les endroits qu'il désigne, et traitez chacun.

### Exercice 3 — Formes et périmètres

Modélisez des formes géométriques par un `enum Forme` (`Cercle(Int)` pour le rayon, `Carre(Int)` pour le côté, `Rectangle(Int, Int)`), et écrivez par `match` une fonction `aire_approx` qui rend l'aire (pour le cercle, utilisez `3` comme approximation entière de π… puis une version `Float` avec `3.14159`).

### Exercice 4 — Copie ou partage ?

Prédisez, puis vérifiez par programme : (a) `let a = [1, 2]` ; `let b = a` ; peut-on écrire `b[0] = 9` ? pourquoi ? (b) Même question avec `let mut b = a` : que valent `a[0]` et `b[0]` après `b[0] = 9` ? (c) Même expérience avec un `struct` contenant un champ `Array[Int]`.

### Exercice 5 — Un arbre de plus

Étendez l'`Arbre` de la section 6.6 d'une fonction `profondeur` (une feuille est de profondeur 1) et d'une fonction `nombre_de_feuilles`. Testez sur l'arbre du chapitre et sur `Feuille(7)` seul.


---

<!-- Chapitre : 07-contrats.md -->
# Contrats : dire ce que la fonction promet

## 7.1 Pourquoi des contrats ?

Une signature dit *les types* : `racine_carree(x: Int) -> Int` promet qu'un entier entre et qu'un entier sort. Elle ne dit pas que l'entier d'entrée doit être positif, ni que celui de sortie est la racine du premier. Ces propriétés — les plus importantes pour qui appelle la fonction — vivaient jusqu'ici dans les commentaires, c'est-à-dire nulle part où une machine puisse les vérifier. Les **contrats** les font entrer dans le langage : une clause `requires` énonce la **précondition** (ce que l'appelant doit garantir), une clause `ensures` énonce la **postcondition** (ce que la fonction garantit si la précondition tenait). L'idée est ancienne — on la doit aux travaux sur la conception par contrat, popularisés par le langage Eiffel —, mais TOM lui donne une forme et une discipline qui lui sont propres, et ce chapitre les expose avec une honnêteté particulière : nous distinguerons soigneusement, à chaque instant, ce qui est *prouvé*, ce qui est *vérifié à l'exécution*, et ce qui ne l'est pas.

## 7.2 Syntaxe et placement

Les clauses se placent **en tête du corps** de la fonction, avant toute autre instruction, dans n'importe quel ordre entre elles. Une clause est une expression de type `Bool`. Dans une clause `ensures`, le mot `result` désigne la valeur que la fonction s'apprête à rendre ; il n'existe nulle part ailleurs.

```tomrun
def racine_carree(x: Int) -> Int:
    requires x >= 0
    ensures result >= 0
    ensures result * result <= x
    ensures (result + 1) * (result + 1) > x
    let mut r = 0
    while (r + 1) * (r + 1) <= x:
        r += 1
    return r

def main() -> Int:
    let _r = stdout_write(concat(to_string(racine_carree(17)), "\n"))
    return 0
```

```sortie
4
```

Ce contrat est remarquablement complet : les deux dernières clauses *caractérisent* la racine carrée entière (le plus grand entier dont le carré ne dépasse pas `x`). Remarquez ce qu'une clause peut voir : les paramètres de la fonction, `result` dans `ensures`, et les fonctions du fichier — mais jamais les `let` du corps : un contrat parle de l'interface, pas de la cuisine interne. Les clauses font aussi partie de la fonction au regard de la pureté : dans une `pure def`, une clause ne peut appeler que des fonctions pures.

Le placement est une règle de syntaxe, sanctionnée comme telle :

```tomerr
def f(x: Int) -> Int:
    let y = x + 1
    requires x >= 0
    return y

def main() -> Int:
    return 0
```

```diag
TOM-PARSE-009
```

De même, `result` dans un `requires` est refusé (`TOM-TYPE-017`) — la valeur de retour n'existe pas encore à l'entrée —, une clause non booléenne est refusée (`TOM-TYPE-016`), et l'opérateur `?` est interdit dans les clauses (`TOM-TYPE-018`) : un contrat ne doit pas lui-même échouer en se propageant.

## 7.3 La vérification à l'exécution : le socle

Le premier niveau de garantie est **dynamique** : à chaque appel, les clauses `requires` sont évaluées avant le corps, les clauses `ensures` à chaque sortie — y compris les `return` anticipés et les sorties par `?`. Une clause fausse provoque l'erreur fatale `TOM-RUN-011`, code de sortie 101, avec un diagnostic qui nomme la fonction, la clause et sa position. La [[fig:contrats]] est une capture réelle en deux actes : d'abord le rapport de `tomc check --contracts` (nous y reviendrons), puis l'exécution d'un appel fautif, `racine_carree(-4)`, et son diagnostic exact : `contrat « requires » violé dans « racine_carree » : x >= 0`.

@figure: contrats | Le rapport des obligations (`--contracts`), puis la violation d'un `requires` à l'exécution : `TOM-RUN-011`, code de sortie 101.

Il faut insister sur la signification de ce mécanisme : le contrat transforme un *résultat faux silencieux* en *arrêt bruyant et localisé*. Sans contrat, `racine_carree(-4)` aurait rendu `0` (la boucle ne tourne pas) et le faux résultat se serait propagé. Avec contrat, le programme s'arrête à la frontière exacte de la fonction fautive, en nommant la promesse rompue et le responsable : l'appelant, qui n'a pas respecté la précondition. Une violation de `ensures`, symétriquement, accuse la fonction elle-même. C'est cette attribution claire des responsabilités qui fait la valeur pratique des contrats, bien avant toute preuve formelle.

## 7.4 Le rapport des obligations et le prouveur

`tomc check --contracts` produit, pour chaque clause de chaque fonction, une ligne d'**obligation** avec un **statut** :

- **PROVED** : le compilateur a *démontré* la clause, pour tous les appels possibles ;
- **RUNTIME_CHECKED** : la clause n'est pas démontrée, mais elle est vérifiée à chaque exécution (c'est le statut par défaut, et le sort de l'immense majorité des clauses) ;
- **FAILED** : le compilateur a démontré que la clause est *fausse* — un avertissement sérieux dès la compilation ;
- **UNKNOWN** : le compilateur ne sait rien dire. Le prouveur actuel n'émet jamais ce statut (toute clause non démontrée reste `RUNTIME_CHECKED`), mais le schéma du rapport le prévoit.

La ligne donne aussi un niveau de présentation (P0 à P5, de FAILED à PROVED-ensures) et, pour les clauses prouvées, la règle qui a servi. Voici un rapport réel, produit sur quatre petites fonctions :

```tom
def identite_positive(x: Int) -> Int:
    requires x >= 0
    ensures result >= 0
    return x

def valeur_absolue(x: Int) -> Int:
    ensures result >= 0
    if x >= 0:
        return x
    return -x

def mystere(x: Int) -> Int:
    ensures result != 42
    return x * x

def main() -> Int:
    return 0
```

```cli tomc check --contracts {f}
identite_positive requires "x >= 0" main.tom:2:5 RUNTIME_CHECKED P2 []
identite_positive ensures "result >= 0" main.tom:3:5 PROVED P5 [R2] intervalles : comparaison toujours vraie
valeur_absolue ensures "result >= 0" main.tom:7:5 RUNTIME_CHECKED P3 []
mystere ensures "result != 42" main.tom:13:5 RUNTIME_CHECKED P3 []
```

Lisons ce rapport comme un document de travail, car il enseigne trois choses :

1. `identite_positive` voit sa postcondition **prouvée** par la règle **R2** (intervalles) : sachant `x >= 0` par le `requires`, et `result` étant `x` lui-même, `result >= 0` est « toujours vraie ». Le prouveur raisonne, mais sur un domaine étroit.
2. `valeur_absolue` garde sa postcondition en `RUNTIME_CHECKED` alors qu'elle semble « évidente » : le prouveur ne suit pas ce raisonnement par cas jusqu'au bout. La clause reste donc vérifiée à l'exécution — la garantie réelle est la même en cas de violation, seule la *connaissance à la compilation* diffère.
3. `mystere` promet `result != 42` pour `x * x` : c'est faux pour certaines entrées… lesquelles ? Aucun entier ne donne 42 au carré, donc la clause est vraie — mais le prouveur, qui ne raisonne pas sur les carrés, la laisse en `RUNTIME_CHECKED`. Si le programme appelait la fonction de façon à la violer, l'exécution s'arrêterait ; ici elle ne le peut pas, et seule l'exécution le confirmera, appel par appel.

## 7.5 Ce que le prouveur sait faire — et ce qu'il ne fera jamais

Le prouveur de TOM est volontairement **petit et sûr**. Il applique quatre règles :

- **R1 — évaluation constante** : clauses ne faisant intervenir que des littéraux ;
- **R2 — intervalles** : expressions *linéaires* sur `Int` (additions, soustractions, comparaisons), en propageant les bornes données par les `requires` et les affectations simples ; depuis la version 1.2, la multiplication par une *constante* est admise dans ces formes linéaires (`2 * x` est linéaire, `x * y` ne l'est pas) ;
- **R3 — conditions d'un `if` englobant** : sur une sortie donnée, la condition du `if` qui la domine peut être supposée ;
- **R4 — intervalles compositionnels** (depuis la 1.2) : l'intervalle d'une expression quelconque sur `Int` est calculé de proche en proche — celui d'un produit est l'enveloppe des quatre produits des bornes — et décide une comparaison quand l'enveloppe suffit. Ainsi `x * x >= 4` est **prouvée** dès que `requires x >= 2`. Mais l'enveloppe est une approximation : pour `x` entre −3 et 3, elle donne `x * x` entre −9 et 9, et `x * x >= 0` reste *non prouvée* — le prouveur préfère se taire plutôt que d'affiner au-delà de ce qu'il sait démontrer.

Et il **ne prouve jamais** : ce qui touche aux flottants et à NaN, aux chaînes, aux tableaux, aux appels de fonctions, aux effets de bord, aux types génériques abstraits. Une règle d'or, gravée dans la spécification : **UNKNOWN n'est jamais présenté comme PROVED** — le prouveur préfère se taire plutôt que d'affirmer sans preuve. Enfin, même lorsqu'une clause est PROVED, **le contrôle du contrat à l'exécution est conservé** : la preuve est un bonus de connaissance, pas une dispense de vérification.

Depuis la version 1.2, ces mêmes preuves servent aussi la *vitesse* : c'est le **Proof-Guided Optimization** (PGO). Quand l'analyse démontre formellement qu'une opération entière précise du corps — une addition bornée par la condition d'une boucle, un produit dont les deux intervalles tiennent dans `Int` — ne peut pas déborder, le compilateur émet l'opération machine native au lieu de l'aide vérifiée qui contrôle chaque débordement. La distinction est nette : les contrôles de *contrats* (`requires`/`ensures`) sont toujours exécutés ; seuls les contrôles *arithmétiques internes* rendus redondants par une preuve sont allégés, opération par opération. Sans preuve, rien ne change : l'opération reste vérifiée et lève la même erreur qu'avant. Et l'option `--no-pgo` désactive entièrement le mécanisme pour revenir à l'émission tout-vérifié. Le gain se concentre sur les boucles arithmétiques bornées ; une multiplication de deux éléments de tableau, dont le prouveur ignore les bornes, reste vérifiée — le PGO ne devine jamais.

:::idee Le contrat a deux vies
Une clause de contrat sert deux fois : à l'exécution, elle *surveille* chaque appel (et arrête le programme en nommant le coupable) ; à la compilation, elle *informe* — le rapport `--contracts` dit exactement ce qui est démontré, ce qui est seulement surveillé, et ce qui est réfuté. Un contrat n'est jamais une décoration : au pire, il est un garde-fou dynamique ; au mieux, une théorème machine-vérifié.
:::

:::piege Le contrat trop faible, ou trop fort
Deux fautes symétriques guettent. Le contrat *trop faible* (`ensures result >= 0` pour une fonction qui devrait garantir bien plus) donne un sentiment de sécurité sans contenu : il ne sera jamais violé, parce qu'il ne promet rien. Le contrat *trop fort* — promettre ce que la fonction ne tient que « presque toujours » — transforme le garde-fou en générateur d'arrêts. La bonne clause est celle qui énonce la propriété dont les *appelants* ont réellement besoin pour raisonner : ni plus, ni moins. Relisez la racine carrée de la section 7.2 : ses quatre clauses caractérisent complètement le résultat, et c'est exactement ce qu'il faut pour utiliser la fonction sans rouvrir son code.
:::

## 7.6 Contrats et `assert` : ne pas confondre

Le prélude offre aussi `assert(condition, message)`, qui arrête le programme (`TOM-RUN-003`) si la condition est fausse. La différence est de nature : `assert` est une vérification *ponctuelle*, écrite dans le corps, à l'endroit choisi par le programmeur ; le contrat est une obligation *attachée à la fonction*, vérifiée à son entrée et à chacune de ses sorties, y compris celles que le corps emprunte sans y penser (retours anticipés, propagation par `?`). Ils ne partagent pas le même code d'erreur, précisément pour que les journaux distinguent une hypothèse interne démentie (`assert`) d'une promesse d'interface rompue (contrat).

:::parallele Les contrats ailleurs
Python n'a pas de contrats natifs : on y écrit des `assert` et des tests, ou l'on importe des bibliothèques de conception par contrat — rien n'est vérifié par le langage, et les `assert` disparaissent avec l'option `-O`. Haskell exprime beaucoup de propriétés *dans les types* (un type « entier positif » maison, par exemple) et dispose d'outils de raffinement externes ; les préconditions y sont souvent de simples gardes. TOM choisit une voie médiane et explicite : des clauses dans le langage, vérifiées dynamiquement par défaut, démontrées quand un petit prouveur sûr y parvient, et un rapport qui dit lequel des deux. C'est moins puissant qu'un démonstrateur général — et infiniment plus honnête qu'un commentaire.
:::

## Résumé

- `requires` (précondition, à la charge de l'appelant) et `ensures` (postcondition, à la charge de la fonction, avec `result`) se placent en tête de corps, avant toute instruction (`TOM-PARSE-009` sinon).
- Toute clause est vérifiée à chaque exécution ; sa violation est l'erreur fatale `TOM-RUN-011` (code 101), qui nomme la fonction et la clause.
- `tomc check --contracts` attribue à chaque clause un statut : PROVED, RUNTIME_CHECKED (défaut), FAILED, UNKNOWN (jamais émis par le prouveur actuel).
- Le prouveur est limité et sûr : constantes (R1), intervalles linéaires sur `Int` (R2, multiplication par une constante admise depuis la 1.2), conditions d'un `if` englobant (R3), intervalles compositionnels (R4, depuis la 1.2). Il ne prouve jamais les flottants, chaînes, tableaux, appels.
- Même PROVED, le contrôle dynamique du contrat subsiste. Depuis la 1.2, les preuves alimentent aussi le PGO : une opération arithmétique interne *prouvée* sans débordement est émise en natif, sans aide vérifiée (désactivable par `--no-pgo`) ; sans preuve, tout reste vérifié. `assert` (TOM-RUN-003) est une vérification ponctuelle interne, distincte du contrat d'interface.

## Exercices

### Exercice 1 — Le contrat d'une division

Écrivez `quotient_sur(a: Int, b: Int) -> Int` avec les contrats qui s'imposent. Appelez-la correctement, puis avec `b = 0` : quel diagnostic, et quelle clause est citée ?

### Exercice 2 — Lire un rapport

Reproduisez les quatre fonctions de la section 7.4 et leur rapport `--contracts`. Ajoutez `def plus_un(x: Int) -> Int: requires x >= 0 ensures result > x: return x + 1` : prédisez le statut de chaque clause, puis vérifiez.

### Exercice 3 — Caractériser complètement

Pour `maximum(a: Int, b: Int) -> Int` de l'exercice 1 du chapitre 4, écrivez les `ensures` qui caractérisent complètement le résultat (deux clauses suffisent). Leur statut est-il PROVED ? Expliquez pourquoi, en nommant la règle qui bloque ou qui passe.

### Exercice 4 — Le contrat qui accuse le bon coupable

Une fonction `indice_valide(a: Array[Int], i: Int) -> Int` rend `a[i]` et déclare `requires i >= 0 and i < array_len[Int](a)`. Écrivez deux programmes fautifs : l'un viole le contrat par l'appel, l'autre respecte le `requires` mais l'implémentation est fausse (elle rend `a[0]` toujours) avec un `ensures` qui la dénonce. Lisez les deux diagnostics `TOM-RUN-011` et comparez ce qu'ils accusent.

### Exercice 5 — Trop fort, trop faible

Voici trois contrats pour une fonction `clamp(x: Int, lo: Int, hi: Int) -> Int` censée ramener `x` dans `[lo, hi]` : (a) `ensures result >= lo` ; (b) `ensures result >= lo and result <= hi` ; (c) (b) plus `ensures (x >= lo and x <= hi) implies…` — TOM n'a pas d'implication : comment exprimer (c) avec les connecteurs disponibles ? Lequel des trois contrats est le bon, et quel `requires` faut-il ajouter sur `lo` et `hi` ?


---

<!-- Chapitre : 08-erreurs.md -->
# Les erreurs sans exceptions : `Option`, `Result` et la propagation

## 8.1 Le problème : signaler ce qui peut manquer

Presque toutes les fonctions intéressantes peuvent *ne pas* rendre ce qu'on attend : une recherche qui ne trouve rien, un texte qui n'est pas un nombre, un fichier absent, un argument hors plage. Chaque langage doit choisir comment ces situations se signalent. Le chapitre *Exceptions* du cours de Yunès expose la réponse du C — codes de retour et variable globale `errno`, que le programmeur doit tester à la main, à chaque fois, sans que rien ne l'y oblige — puis celle du C++ : l'exception, un saut caché qui interrompt le cours normal et cherche un gestionnaire, parfois très loin du lieu de la faute. TOM refuse les deux héritages et en propose un troisième, déjà annoncé au chapitre 2 : **l'échec prévisible est une valeur ordinaire, dont le type oblige à la regarder**.

## 8.2 `Option[T]` : la valeur qui peut manquer

`Option[T]` est un type à deux cas — c'est, le chapitre 6 l'aura fait remarquer, un `enum` que le langage fournit tout fait :

- `Some(v)` : la valeur `v`, de type `T`, est présente ;
- `None` : il n'y a pas de valeur — et c'est un cas *normal*, prévu, documenté par le type lui-même.

Le prélude rend des `Option` là où l'absence est banale : `arg(i)`, l'argument numéro `i` du programme, rend `None` si `i` est hors plage. Pour utiliser une `Option`, on la *décompose* par `match` — et l'exhaustivité vérifiée interdit d'oublier le cas `None` :

```tomrun
def decrire_premier() -> String:
    let premier = arg(0)
    let mut texte = ""
    match premier:
        Some(a):
            texte = concat("premier argument : ", a)
        None:
            texte = "aucun argument"
    return texte

def main() -> Int:
    let _r = stdout_write(concat(decrire_premier(), "\n"))
    return 0
```

```sortie
aucun argument
```

(Exécuté sans argument, le programme affiche « aucun argument » ; relisez le code et prédisez ce qu'il afficherait lancé avec un argument — l'exercice 1 vous y invite.)

Il n'existe en TOM ni valeur nulle ni « référence qui peut-être » : là où un langage à `null` laisse chaque valeur être suspecte, TOM concentre le soupçon dans le type `Option`, où le compilateur peut le surveiller. Un point de grammaire important : `None`, comme `Ok` et `Err`, exige un **type attendu** pour être construit — le compilateur doit savoir `Option` de *quoi*. Une annotation, un type de retour ou le contexte d'un `match` le lui fournissent ; à défaut, c'est le diagnostic `TOM-TYPE-009` :

```tomerr
def main() -> Int:
    let x = None
    return 0
```

```diag
TOM-TYPE-009
```

## 8.3 `Result[T, E]` : réussir, ou échouer en disant pourquoi

Quand l'échec mérite une explication, `Result[T, E]` remplace `Option` : `Ok(v)` en cas de succès, `Err(e)` en cas d'échec, où `e`, de type `E`, décrit la cause. Le prélude fournit deux types d'erreur opaques, `IoError` (entrées-sorties) et `ParseError` (analyses de texte), et vos propres types — souvent un `enum` ou une `String` — sont tout aussi légitimes. La fonction `parse_int`, qui convertit un texte en entier, est l'archétype :

```tomrun
def decrire_nombre(s: String) -> String:
    let r = parse_int(s)
    let mut texte = ""
    match r:
        Ok(n):
            texte = concat("nombre : ", to_string(n))
        Err(e):
            texte = "pas un nombre"
    return texte

def main() -> Int:
    let _a = stdout_write(concat(decrire_nombre("42"), concat(" / ", decrire_nombre("quarante-deux"))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
nombre : 42 / pas un nombre
```

Notez le rôle du type de retour : qui lit la signature `parse_int(String) -> Result[Int, ParseError]` sait *tout* de la politique d'erreur de la fonction — elle peut échouer, elle le dit, et l'échec est une `ParseError`. Aucune documentation externe, aucune exception surprise. Notez aussi que `Err(e)` lie la cause à `e` même si cet exemple ne l'exploite pas : un vrai programme la journaliserait ou la traduirait.

:::idee Le type est la documentation des échecs
En TOM, la question « cette fonction peut-elle échouer, et comment ? » se répond en lisant son type de retour : un type simple promet la réussite (ou l'arrêt fatal, jamais l'échec discret) ; `Option` promet de signaler l'absence ; `Result` promet de signaler l'échec *et sa cause*. C'est la forme la plus aboutie du principe d'explicite du chapitre 2.
:::

## 8.4 Le `Result` ignoré : un avertissement qui veille

Que se passe-t-il si l'on appelle `parse_int` et que l'on jette son résultat ? Le programme compile, mais `tomc` émet l'**avertissement** `TOM-TYPE-007` : « valeur Result ignorée », avec l'aide « examiner le Result avec match ou le propager avec ? ». Un avertissement n'empêche pas la compilation — mais il signale un endroit où un échec peut passer en silence, c'est-à-dire exactement ce que le modèle d'erreur veut rendre visible. La plupart des fonctions du prélude qui rendent un `Result` étant des entrées-sorties (`stdout_write` !), vous avez déjà rencontré l'idiome qui apaise l'avertissement en connaissance de cause : `let _r = stdout_write(...)` — lier le résultat à un nom souligné, geste explicite qui dit « examiné, écarté en conscience ». Au chapitre 1, la capture de la [[fig:version]] ne le montrait pas, mais le tout premier `bonjour.tom` du kit, qui n'emploie pas cet idiome, déclenche précisément cet avertissement.

## 8.5 Propager : l'opérateur `?`

Traiter chaque `Result` par un `match` complet est sûr, mais verbeux lorsque les appels s'enchaînent. L'opérateur postfixe `?` factorise le cas commun : appliqué à une expression de type `Result[T, E]` (ou `Option[T]`), il en extrait la valeur si elle est présente — et, sinon, **termine immédiatement la fonction courante** en rendant `Err(e)` (ou `None`). La condition est typée : la fonction courante doit rendre un `Result` *de même type d'erreur* (ou un `Option`), faute de quoi `TOM-TYPE-010` refuse l'opération. La [[fig:propagation]] schématise ce comportement : un retour anticipé, pas un saut invisible — le `?` se lit à l'endroit exact où la propagation a lieu.

@figure: propagation | L'opérateur `?` : sur `Ok`, la valeur continue son chemin ; sur `Err`, la fonction rend l'erreur immédiatement.

```tomrun
def somme_deux_nombres(a: String, b: String) -> Result[Int, ParseError]:
    let x = parse_int(a)?
    let y = parse_int(b)?
    return Ok(x + y)

def main() -> Int:
    let r = somme_deux_nombres("20", "22")
    let mut texte = ""
    match r:
        Ok(n):
            texte = to_string(n)
        Err(e):
            texte = "échec d'analyse"
    let s = somme_deux_nombres("20", "vingt-deux")
    match s:
        Ok(n):
            texte = concat(texte, concat(" / ", to_string(n)))
        Err(e):
            texte = concat(texte, " / échec d'analyse")
    let _w = stdout_write(concat(texte, "\n"))
    return 0
```

```sortie
42 / échec d'analyse
```

Relisez ce programme : `somme_deux_nombres` contient deux `?`, et chacun vaut pour un `match` à deux branches. Si `a` n'est pas un nombre, la fonction rend `Err` sans jamais examiner `b`. La propagation est *locale, visible et typée* — tout ce que l'exception n'est pas. Son mésusage typique : l'employer dans une fonction qui ne rend ni `Option` ni `Result` compatible :

```tomerr
def f(x: Int) -> Int:
    let y = parse_int("12")?
    return y

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-010
```

## 8.6 Lire une ligne, convertir un nombre : l'exemple complet

Assemblons le chapitre dans le programme interactif minimal : lire une ligne sur l'entrée standard, la convertir en entier, afficher son double — ou un message si la conversion échoue. `stdin_read_line()` rend un `Result[String, IoError]` : la fin de fichier et les erreurs de lecture y sont des échecs prévisibles, comme il se doit.

```entree
21
```

```tomrun
def lire_et_doubler() -> String:
    let ligne = stdin_read_line()
    let mut texte = ""
    match ligne:
        Ok(s):
            let n = parse_int(s)
            match n:
                Ok(v):
                    texte = concat("double : ", to_string(2 * v))
                Err(e):
                    texte = "ce n'est pas un nombre"
        Err(e):
            texte = "lecture impossible"
    return texte

def main() -> Int:
    let _r = stdout_write(concat(lire_et_doubler(), "\n"))
    return 0
```

```sortie
double : 42
```

Les `match` imbriqués sont corrects mais lourds ; c'est exactement la douleur que le chapitre 11 soulagera avec `flat_map_result` et ses lois, puis le chapitre 15 avec la composition `>>?` des zêtas. Retenez la progression : le modèle d'erreur est d'abord *sûr et explicite*, puis on apprend à l'écrire avec grâce — sans jamais sacrifier la sûreté.

## 8.7 L'autre famille : les erreurs fatales

Tout ce qui n'est pas prévisible-et-traitable est **fatal** : le programme s'arrête, un diagnostic part sur la sortie d'erreur, le code de sortie est 101, et *rien ne peut rattraper* cet arrêt — il n'existe ni gestionnaire ni reprise. Le catalogue complet vit dans la spécification du modèle d'erreur ; les cas rencontrés dans ce livre :

- `TOM-RUN-001` dépassement entier ; `TOM-RUN-002` division par zéro ;
- `TOM-RUN-003` `assert` faux ; `TOM-RUN-004` code de retour de `main` hors de 0..255 ;
- `TOM-RUN-006` `random_int(a, b)` avec `a > b` ; `TOM-RUN-007` pile d'appels épuisée ;
- `TOM-RUN-008` indice de tableau hors bornes ; `TOM-RUN-009` conversion impossible (`float_to_int` sur NaN…) ;
- `TOM-RUN-010` décalage de bits ≥ 64 ; `TOM-RUN-011` violation de contrat.

La frontière entre les deux familles est un jugement de conception, et TOM donne la règle de tri : *si l'appelant peut raisonnablement réagir, c'est un `Result` ; si la situation signifie que le programme s'est contredit, c'est fatal.* Convertir un texte saisi par l'utilisateur : `Result`. Indexer un tableau avec un indice que le programme a lui-même calculé faux : fatal — le programme doit être corrigé, pas « géré ».

:::parallele Exceptions, `errno`, `Maybe` : le paysage complet
Le C signale par codes de retour et `errno` : souple, mais rien n'oblige à regarder — les oublis sont la norme historique. Le C++ et Python signalent par exceptions : le chemin d'erreur est invisible dans les types, le contrôle saute loin, et le lecteur ne sait pas, à la lecture d'un appel, ce qui peut en sortir. Haskell signale par valeurs (`Maybe`, `Either`) comme TOM — avec, en plus, toute une algèbre de composition que le chapitre 11 retrouvera. TOM est donc, sur ce point précis, un langage de la famille Haskell transplantée dans un corps impératif : des valeurs d'erreur, une propagation explicite par `?`, et des arrêts fatals pour ce qui n'aurait jamais dû arriver.
:::

## Résumé

- `Option[T]` (`Some`/`None`) pour l'absence normale ; `Result[T, E]` (`Ok`/`Err`) pour l'échec motivé. Pas de `null`, pas d'exceptions.
- `None`/`Ok`/`Err` exigent un type attendu (`TOM-TYPE-009`).
- Un `Result` ignoré déclenche l'avertissement `TOM-TYPE-007` ; l'idiome `let _r = …` l'écarte en conscience.
- `?` propage `None`/`Err` par un retour anticipé, sous condition de compatibilité des types (`TOM-TYPE-010`).
- Les erreurs fatales (famille `TOM-RUN-*`, code 101) sont irrattrapables par construction : prévisible → valeur ; contradiction interne → arrêt.

## Exercices

### Exercice 1 — L'argument invisible

Modifiez le programme de la section 8.2 pour qu'il soit lancé avec un argument (commande `tomc run prog.tom -- bonjour`) : prédisez l'affichage, puis vérifiez. Que vaut `arg(1)` dans ce cas ? `arg(-1)` ?

### Exercice 2 — Une division honnête

Écrivez `division(a: Int, b: Int) -> Result[Int, String]` qui rend `Err("division par zéro")` si `b == 0`. Affichez le résultat des appels `(100, 5)` et `(100, 0)` par des `match` complets, puis réécrivez l'affichage avec un seul `match`.

### Exercice 3 — Chaîner les `?`

Écrivez `moyenne_deux(a: String, b: String) -> Result[Int, ParseError]` qui convertit deux textes et rend leur moyenne entière, en utilisant deux `?`. Où le programme s'arrête-t-il si le premier texte est invalide ? Si le second l'est ? Vérifiez par des exécutions.

### Exercice 4 — Le mauvais réflexe

Un camarade écrit une fonction qui rend `Int` et « signale » l'échec d'une conversion en rendant `-1`. Expliquez en quelques lignes ce que ce choix perd par rapport à `Result[Int, ParseError]` (pensez : que vaut la conversion légitime de `"-1"` ? qui est obligé de tester ? que dit la signature ?).

### Exercice 5 — Trier le catalogue

Pour chaque situation, choisissez la famille et, si elle existe, le code : (a) `float_to_int(1.0e300)` ; (b) `parse_int("12a")` ; (c) `arg(99)` sans argument 99 ; (d) `a[10]` sur un tableau de 4 éléments ; (e) un `requires` faux ; (f) une récursion sans cas de base.


---

<!-- Chapitre : 09-generiques.md -->
# Génériques

## 9.1 Pourquoi des génériques ?

### 9.1.1 Le problème : le même algorithme, plusieurs types

Considérons une tâche banale : échanger deux valeurs. Pour des entiers,
on écrit :

```tom
def echange_int(a: Int, b: Int) -> Array[Int]:
    return [b, a]
```

Pour des chaînes, il faut écrire exactement la même fonction, mot pour
mot, en remplaçant `Int` par `String` :

```tom
def echange_chaine(a: String, b: String) -> Array[String]:
    return [b, a]
```

Et encore une fois pour les flottants, pour les booléens, pour chacun de
vos types… Cette duplication a trois défauts graves :

- **Le code se répète.** Chaque copie est un endroit de plus à corriger
  quand l'algorithme change.
- **Les copies divergent.** On corrige un bogue dans l'une, on oublie
  l'autre : le programme devient incohérent.
- **Certains algorithmes sont impossibles à écrire.** Une pile, une file,
  un tableau associatif doivent fonctionner pour un type d'élément que
  l'auteur de la bibliothèque ne connaît pas encore.

Le besoin est donc le suivant : écrire **une seule fois** un algorithme
ou un type de données, en laissant « en blanc » le nom du type sur lequel
il travaille, puis **instancier** ce texte pour chaque type concret
voulu. C'est exactement ce que fournissent les **génériques** de TOM,
introduits au jalon 0.3 du langage.

:::idee Définition — paramètre de type et générique
Une déclaration est **générique** lorsqu'elle déclare un ou plusieurs
**paramètres de type** : des noms, écrits entre crochets après le nom de
la déclaration, qui tiennent lieu de types encore inconnus. À l'intérieur
de la déclaration, le paramètre de type s'emploie comme un type. À
l'extérieur, on fournit des **arguments de type** concrets pour obtenir
une version ordinaire, appelée **spécialisation**, de la déclaration.
:::

### 9.1.2 Ce que TOM choisit, ce qu'il refuse

TOM fait trois choix forts, qu'il faut connaître dès le départ car tout
le chapitre en découle :

1. **Les arguments de type sont toujours explicites à l'appel.** On
   écrit `identite[Int](42)`, jamais `identite(42)` en espérant que le
   compilateur devine. TOM ne pratique **aucune inférence des arguments
   de type** : ce qui n'est pas écrit n'existe pas.
2. **Le corps générique est vérifié une fois**, avec le paramètre de
   type traité comme un type abstrait : presque aucune opération n'est
   permise sur une valeur de type `T`, car on ne sait rien d'elle.
3. **La génération de code se fait par monomorphisation** : le
   compilateur produit une copie du code par combinaison d'arguments de
   type effectivement utilisée. Il n'y a ni effacement de type, ni
   code partagé générique à l'exécution.

Nous détaillerons chacun de ces choix. Retenez dès maintenant la
conséquence pratique : un programme générique TOM est un peu plus
verbeux qu'en Haskell ou en C++, mais ce qu'il fait est entièrement
visible dans le texte source.

## 9.2 Première fonction générique

### 9.2.1 Syntaxe : les crochets après le nom

La fonction identité — qui rend son argument inchangé — est l'exemple
canonique. Elle ne dépend d'aucune propriété du type de son argument,
c'est donc la candidate parfaite :

```tom
def identite[T](x: T) -> T:
    return x
```

Lecture de la première ligne :

- `def identite` : on déclare une fonction nommée `identite` ;
- `[T]` : on déclare un **paramètre de type** nommé `T`. Les noms de
  paramètres de type sont des identifiants **capitalisés**, comme les
  noms de types (`Int`, `String`…). Un paramètre de type ne peut pas
  porter le nom d'un type existant, et deux paramètres d'une même
  déclaration ne peuvent pas porter le même nom ;
- `(x: T) -> T` : la signature ordinaire, où `T` tient lieu de type.

### 9.2.2 L'appel : les crochets sont obligatoires

Pour appeler une fonction générique, on écrit les arguments de type
entre crochets, juste après le nom de la fonction, avant les
parenthèses des arguments ordinaires :

```tomrun
def identite[T](x: T) -> T:
    return x

def main() -> Int:
    let a = identite[Int](42)
    let b = identite[String]("bonjour")
    let _r1 = stdout_write(concat(to_string(a), "\n"))
    let _r2 = stdout_write(concat(b, "\n"))
    let _r3 = stdout_write(concat(bool_to_string(identite[Bool](true) == true), "\n"))
    return 0
```
```sortie
42
bonjour
true
```

Chaque appel nomme sa spécialisation : `identite[Int]`,
`identite[String]`, `identite[Bool]` sont, du point de vue du code
produit, trois fonctions distinctes issues du même texte source.

:::piege Oublier les crochets : TOM-TYPE-014
L'erreur la plus fréquente du chapitre. Sans crochets, TOM refuse
l'appel — il ne devine pas `Int` à partir de `42` :

```tomerr
def identite[T](x: T) -> T:
    return x

def main() -> Int:
    let a = identite(42)
    return 0
```
```diag
TOM-TYPE-014
```

Le diagnostic complet dit : « appel générique : 1 argument de type
attendu, 0 fourni », avec l'aide « écrire les crochets avec un argument
de type par paramètre de type déclaré ». Le même code sanctionne un
nombre d'arguments de type incorrect, par exemple `identite[Int,
String](42)`.
:::

### 9.2.3 Plusieurs paramètres de type

Une déclaration peut déclarer plusieurs paramètres de type, séparés
par des virgules. Voici une fonction qui reçoit deux valeurs de types
indépendants et rend la seconde, emballée dans un type générique que
nous reverrons à la section 9.4 :

```tomrun
enum Boite[T]:
    Pleine(T)
    Vide

def emballe[T, U](a: T, b: U) -> Boite[U]:
    return Pleine[U](b)

def main() -> Int:
    let b = emballe[Int, String](3, "mot")
    match b:
        Pleine(s):
            let _r = stdout_write(concat(s, "\n"))
        Vide:
            let _r2 = stdout_write("vide\n")
    return 0
```
```sortie
mot
```

Notez `Pleine[U](b)` : le constructeur d'un variant d'`enum` générique
qui porte une charge exige lui aussi les crochets, avec l'argument de
type. Nous y reviendrons à la section 9.4.2.

## 9.3 Que peut-on faire d'une valeur de type `T` ?

### 9.3.1 Le type abstrait : presque rien

Pendant la vérification du corps d'une fonction générique, `T` est un
**type abstrait** : le compilateur ne sait rien de lui, sinon qu'il
désigne un type. Par conséquent, les seules opérations admises sur une
valeur de type `T` sont celles qui n'exigent rien de ce type :

- la **stocker** (liaison `let`, champ, élément de tableau) ;
- la **passer en argument** à une fonction qui attend un `T` ;
- la **rendre** comme résultat.

En particulier, aucune opération arithmétique, aucune comparaison,
aucun affichage n'est possible : TOM ne sait ni additionner, ni
comparer, ni convertir en chaîne un type inconnu.

:::piege Opérer sur un `T` : TOM-TYPE-001
La tentative suivante est naturelle — doubler une valeur « quelconque »
— et elle est refusée :

```tomerr
def double_generique[T](x: T) -> T:
    return x + x

def main() -> Int:
    return 0
```
```diag
TOM-TYPE-001
```

Le diagnostic dit : « `+` non défini pour le paramètre de type `T` ».
Il n'existe pas de `T` universel : `+` n'existe ni pour `String` (on
concatène avec `concat`), ni pour un `struct` de l'utilisateur. La
solution, quand une opération est réellement nécessaire, sera le
mécanisme des **traits** et des **bornes** du chapitre 10 : on y
déclarera explicitement « `T` sait faire ceci », et alors seulement
l'opération deviendra légale dans le corps générique.
:::

### 9.3.2 Vérification en deux temps

La vérification d'un programme générique se fait en deux temps :

1. **Vérification de la définition, une seule fois.** Le corps est
   typé avec `T` abstrait. C'est là que `x + x` est refusé : l'erreur
   est signalée dans la définition, même si la fonction n'est jamais
   appelée, et même si tous les appels envisagés porteraient sur `Int`.
2. **Vérification des spécialisations.** Chaque appel `f[Args](…)`
   substitue les types concrets aux paramètres, et le résultat est
   revérifié : les annotations, les arguments ordinaires et le type de
   retour doivent concorder après substitution.

Ce schéma a une conséquence agréable : une erreur dans un corps
générique est détectée **tôt et une fois**, à l'endroit où elle est
écrite, et non pas répliquée à chaque point d'appel comme dans les
templates C++.

:::idee Le contrat du générique TOM
« Écris ton algorithme en n'utilisant de `T` que ce qui vaut pour
**tous** les types : le déplacer, le copier, le transmettre. Si tu as
besoin de plus, dis-le — par une borne de trait (chapitre 10) — ou
spécialise ton algorithme par type concret. »
:::

### 9.3.3 Exemple développé : travailler sur `Array[T]`

Les tableaux fournissent un terrain d'exercice idéal : beaucoup
d'algorithmes sur les tableaux ne regardent jamais les éléments, ils
les déplacent. Longueur, premier élément, dernier élément, échange des
extrémités : tout cela s'écrit une fois pour toutes.

```tomrun
def premier[T](a: Array[T]) -> Option[T]:
    if array_len[T](a) == 0:
        return None
    return Some(a[0])

def dernier[T](a: Array[T]) -> Option[T]:
    let n = array_len[T](a)
    if n == 0:
        return None
    return Some(a[n - 1])

def affiche_option_int(o: Option[Int]):
    match o:
        Some(v):
            let _r1 = stdout_write(concat(to_string(v), "\n"))
        None:
            let _r2 = stdout_write("aucun\n")

def main() -> Int:
    let nombres = [10, 20, 30]
    affiche_option_int(premier[Int](nombres))
    affiche_option_int(dernier[Int](nombres))
    affiche_option_int(premier[Int](array_new[Int]()))
    let mots = ["un", "deux"]
    match premier[String](mots):
        Some(m):
            let _r3 = stdout_write(concat(m, "\n"))
        None:
            let _r4 = stdout_write("aucun\n")
    return 0
```
```sortie
10
30
aucun
un
```

Remarquez `array_len[T](a)` : `array_len` est elle-même une fonction
générique du prélude ; à l'intérieur d'un corps générique, on
l'instancie avec le paramètre de type courant. Remarquez aussi que
`premier` rend un `Option[T]` : rendre l'élément nu serait impossible
à honorer pour un tableau vide, et lever une erreur fatale serait un
mauvais service ; l'`Option` dit la vérité dans le type.

## 9.4 Types génériques : `struct` et `enum`

### 9.4.1 Un `struct` générique : la pile

Les crochets se placent après le nom dans les déclarations de types
comme dans celles de fonctions. Voici une pile immuable élémentaire :
une pile est soit vide, soit un sommet et une pile plus petite —
représentée ici par un tableau des éléments sous le sommet.

```tom
struct Pile[T]:
    sommet: T
    reste: Array[T]
```

On construit une valeur avec le constructeur positionnel habituel,
**précédé des crochets** :

```tomrun
struct Pile[T]:
    sommet: T
    reste: Array[T]

def empiler[T](p: Pile[T], x: T) -> Pile[T]:
    return Pile[T](x, array_push[T](p.reste, p.sommet))

def main() -> Int:
    let mut p = Pile[Int](1, array_new[Int]())
    p = empiler[Int](p, 2)
    p = empiler[Int](p, 3)
    let _r1 = stdout_write(concat("sommet=", concat(to_string(p.sommet), "\n")))
    let _r2 = stdout_write(concat("profondeur=", concat(to_string(array_len[Int](p.reste) + 1), "\n")))
    let q = Pile[String]("premier", array_new[String]())
    let _r3 = stdout_write(concat("sommet=", concat(q.sommet, "\n")))
    return 0
```
```sortie
sommet=3
profondeur=3
sommet=premier
```

La même déclaration `Pile[T]` a servi pour `Pile[Int]` et
`Pile[String]` : deux types distincts, incompatibles entre eux —
affecter une `Pile[String]` à une variable de type `Pile[Int]` est une
erreur de type ordinaire.

### 9.4.2 Constructeurs génériques : le piège TOM-TYPE-014

La règle d'appel est uniforme : **tout constructeur d'un type
générique exige ses crochets**, pour un `struct` comme pour un variant
d'`enum` avec charge. Et ce, *même quand le type attendu est écrit noir
sur blanc* dans le contexte. TOM a tranché cette question explicitement
(amendement du 9 décembre 2026) : la lisibilité prime sur l'économie de
frappe.

:::piege Le type attendu ne dispense pas des crochets
```tomerr
struct Pile[T]:
    sommet: T
    reste: Array[T]

def main() -> Int:
    let p: Pile[Int] = Pile(1, array_new[Int]())
    return 0
```
```diag
TOM-TYPE-014
```

Le compilateur sait pourtant que `Pile[Int]` est attendu ! Il refuse
quand même : la forme correcte est `Pile[Int](1, array_new[Int]())`.
La règle est mécanique et sans exception pour les appels et les
constructeurs — c'est ce qui la rend facile à retenir et à enseigner.
:::

Il y a exactement deux exceptions, et elles ont la même cause : il n'y
a **aucun emplacement où écrire les crochets**.

- **Un variant sans charge** d'un `enum` générique s'utilise nu, comme
  `None` : son type est déduit du type attendu ; sans type attendu,
  c'est l'erreur TOM-TYPE-009 (type indéterminé), comme pour `None`.
- **Les motifs de `match`** ne portent pas de crochets : le type du
  constructeur en motif est déduit du type de la valeur examinée.

```tomrun
enum Boite[T]:
    Pleine(T)
    Vide

def main() -> Int:
    let b: Boite[String] = Vide
    let c = Pleine[Int](7)
    match b:
        Pleine(s):
            let _r1 = stdout_write(concat(s, "\n"))
        Vide:
            let _r2 = stdout_write("boite vide\n")
    match c:
        Pleine(n):
            let _r3 = stdout_write(concat(to_string(n), "\n"))
        Vide:
            let _r4 = stdout_write("boite vide\n")
    return 0
```
```sortie
boite vide
7
```

`let b: Boite[String] = Vide` est accepté parce que l'annotation
fournit le type attendu ; `Pleine[Int](7)`, en revanche, porte ses
crochets comme tout constructeur avec charge.

### 9.4.3 Annotations : le bon nombre d'arguments, TOM-TYPE-006

Ne confondez pas les deux diagnostics voisins :

- **TOM-TYPE-014** concerne les **appels** et les **constructeurs** :
  crochets absents ou en mauvais nombre.
- **TOM-TYPE-006** concerne les **annotations de type** : écrire
  `Array[Int, String]` ou `Pile[Int, String]` pour un type déclaré
  `Pile[T]` est refusé par TOM-TYPE-006, car une annotation n'est ni un
  appel ni un constructeur.

```tomerr
def main() -> Int:
    let a: Array[Int, String] = [1, 2]
    return 0
```
```diag
TOM-TYPE-006
```

## 9.5 Récursion générique et spécialisations

### 9.5.1 Une fonction générique peut s'appeler elle-même

La récursion ne change pas de nature parce que la fonction est
générique : l'appel récursif porte les crochets, avec les mêmes
arguments de type ou d'autres.

```tomrun
def compte[T](a: Array[T], i: Int) -> Int:
    if i >= array_len[T](a):
        return 0
    return 1 + compte[T](a, i + 1)

def main() -> Int:
    let _r1 = stdout_write(concat(to_string(compte[Int]([5, 6, 7, 8], 0)), "\n"))
    let _r2 = stdout_write(concat(to_string(compte[String](["a"], 0)), "\n"))
    return 0
```
```sortie
4
1
```

Un appel récursif avec de **nouveaux** arguments de type est également
possible : la spécialisation correspondante est alors ajoutée à
l'ensemble des spécialisations à produire. C'est ce qui permet, par
exemple, d'écrire un aplatissement de tableaux de tableaux qui
s'appelle lui-même sur le type des éléments.

### 9.5.2 Monomorphisation : ce que produit le compilateur

:::idee Définition — monomorphisation
La **monomorphisation** est la stratégie de génération de code des
génériques de TOM : pour chaque combinaison d'arguments de type
effectivement utilisée dans le programme, le compilateur émet une
copie spécialisée de la déclaration générique, où les paramètres de
type sont remplacés par les types concrets. Le nom C de la
spécialisation est **manglé** à partir des noms des types : la
spécialisation de `identite` pour `Int` s'appelle `identite__int`.
:::

Conséquences concrètes :

- **À l'exécution, il ne reste aucune trace des génériques.** Chaque
  spécialisation est une fonction ordinaire, avec des types concrets
  partout : pas de surcoût d'indirection, pas de conversion dynamique.
- **Le code produit grandit** avec le nombre de spécialisations
  distinctes : un programme qui utilise `Pile` sur six types contient
  six copies des fonctions concernées. C'est le prix classique de la
  monomorphisation, le même qu'en C++ et en Rust.
- **L'ensemble des spécialisations est calculé par une file de
  travail** : chaque appel générique rencontré, y compris récursif avec
  de nouveaux arguments, ajoute sa spécialisation à produire.

On peut voir la monomorphisation à l'œuvre dans la représentation
intermédiaire (TOM-IR) du programme de la section 9.2.2 : la
spécialisation `identite__int` y apparaît comme une définition
ordinaire.

```tom
def identite[T](x: T) -> T:
    return x

def main() -> Int:
    return identite[Int](3)
```

```cli tomc ir {f}
```

:::parallele Templates C++ et monomorphisation
Le lecteur qui connaît les *templates* C++ reconnaîtra la stratégie :
là aussi, chaque instanciation produit du code spécialisé. Deux
différences majeures séparent TOM du C++ : le corps générique TOM est
vérifié **une fois, à sa définition**, avec un `T` abstrait (en C++, le
corps n'est vérifié qu'à l'instanciation, d'où des erreurs célèbres
longues de plusieurs pages) ; et TOM n'a pas de spécialisation
partielle ni de métaprogrammation : le texte générique est un texte
ordinaire, pas un langage dans le langage.
:::

## 9.6 Ce que TOM refuse, et pourquoi

Récapitulons les refus, car ils dessinent la philosophie du langage :

- **Pas d'inférence des arguments de type à l'appel.** `f(42)` ne
  deviendra jamais `f[Int](42)` par magie. Raison : le lecteur du code
  doit voir quelle spécialisation est utilisée, et le compilateur n'a
  pas à résoudre un problème de recherche dont le résultat pourrait
  surprendre. Le prix — quelques crochets — est assumé.
- **Pas d'opérations sur le type abstrait.** Sans borne, `T` est
  opaque. La solution n'est pas de contourner, mais de déclarer le
  besoin : c'est le rôle des bornes de traits, au chapitre 10.
- **Pas de variance déclarée.** `Pile[Int]` n'est ni un sous-type ni un
  sur-type d'un autre `Pile[U]` : les spécialisations sont des types
  distincts et sans relation. TOM n'a ni covariance ni contravariance
  des paramètres de type.
- **Pas de paramètres de type valeur.** On ne peut pas paramétrer une
  déclaration par un entier ou une chaîne, seulement par des types.

:::parallele Haskell : le polymorphisme paramétrique
En Haskell, `id :: a -> a` est l'analogue exact de notre `identite`,
et la discipline est la même : dans le corps de `id`, on ne sait rien
de `a`, donc on ne peut que rendre l'argument. Haskell appelle cela le
**polymorphisme paramétrique**, et il en tire un théorème célèbre :
la signature contraint tellement l'implémentation que certains
programmes sont « gratuits » (*theorems for free*). La différence est
à l'appel : Haskell **infère** les arguments de type (`id 42` suffit),
là où TOM exige de les écrire. TOM reprend la discipline du corps,
refuse l'inférence à l'appel.
:::

:::parallele Python : génériques et duck typing
Python a longtemps vécu sans aucun contrôle : une fonction « générique
» y est simplement une fonction qui appelle des méthodes sur ses
arguments en espérant qu'elles existent (*duck typing*) — l'erreur
n'apparaît qu'à l'exécution, parfois tard. Depuis Python 3.12, la
syntaxe `def premier[T](a: list[T]) -> T | None` permet d'annoter des
génériques, mais ces annotations sont vérifiées par des outils externes
(mypy) et effacées à l'exécution. TOM fait le choix inverse : les
génériques sont vérifiés par le compilateur lui-même, font partie du
langage, et la monomorphisation les transforme en code concret. En
contrepartie, TOM refuse ce que le duck typing autorise : utiliser sur
un `T` une opération que tous les types n'ont pas.
:::

## Résumé

- Un **générique** déclare des **paramètres de type** entre crochets
  après son nom : `def f[T](…)`, `struct Pile[T]`, `enum Boite[T]`.
  Les paramètres de type sont capitalisés et uniques dans la
  déclaration.
- À l'appel comme à la construction, les **arguments de type sont
  obligatoires et explicites** : `f[Int](x)`, `Pile[Int](…)`,
  `Pleine[U](b)` — sinon **TOM-TYPE-014**. TOM n'infère jamais les
  arguments de type. Exceptions sans emplacement pour les crochets :
  variant nu d'`enum` générique et motifs de `match`, déduits du type
  attendu ou examiné.
- Une annotation avec un mauvais nombre d'arguments de type relève de
  **TOM-TYPE-006**, pas de TOM-TYPE-014.
- Le corps générique est **vérifié une fois** avec `T` **abstrait** :
  seules la transmission, le stockage et le retour sont permis ; toute
  opération sur un `T` est refusée (**TOM-TYPE-001**). Les opérations
  redeviennent possibles sous **borne de trait** (chapitre 10).
- La génération de code procède par **monomorphisation** : une
  spécialisation par combinaison d'arguments utilisée, nom C manglé
  (`identite__int`), aucun surcoût à l'exécution, code produit plus
  gros.

## Exercices

### Exercice 1 — Une fonction générique simple
Écrivez une fonction générique `troisieme[T]` qui rend le troisième
élément d'un `Array[T]` sous forme d'`Option[T]` (`None` si le tableau
a moins de trois éléments). Testez-la sur un tableau d'entiers, un
tableau de chaînes et un tableau vide.

### Exercice 2 — Diagnostiquer
Pour chacun des extraits suivants, dites s'il compile ; sinon, donnez
le code du diagnostic et la correction : (a) un appel `premier([1, 2])`
où `premier` est la fonction de la section 9.3.3 ; (b) `let p =
Pile[Int, String](1, [])` ; (c) une fonction `def somme[T](a: Array[T])
-> T` dont le corps additionne les éléments ; (d) `let b: Boite[Int] =
Pleine(3)`.

### Exercice 3 — Un couple générique
Déclarez un `struct Couple[T, U]` à deux champs de types indépendants,
une fonction `premier_du_couple[T, U]` et une fonction
`echange_couple[T, U]` qui rend le couple des deux champs échangés
(donc un `Couple[U, T]`). Écrivez un programme qui les exerce sur un
`Couple[Int, String]`.

### Exercice 4 — Écrire pour tous les types
On voudrait une fonction générique `contient_doublon[T]`. Avant de
l'écrire, réfléchissez : quelles opérations faudrait-il sur `T` pour
détecter un doublon dans un tableau ? Pourquoi la fonction ne peut-elle
pas s'écrire au stade du chapitre 9 ? Écrivez alors, sans génériques,
les versions pour `Int` et pour `String`, et notez précisément ce qui
les distingue. (Le chapitre 10 donnera la solution générique.)

### Exercice 5 — Récursion générique
Écrivez une fonction générique récursive `renverse_rec[T]` qui rend un
nouveau tableau contenant les éléments de son argument en ordre
inverse, sans utiliser `std.collections`. Indication : traitez le
premier élément, puis l'appel récursif sur la fin du tableau — qu'il
faudra d'abord savoir extraire avec les seuls outils du chapitre.

### Exercice 6 — Spécialisations
Pour le programme de la section 9.4.1, listez toutes les
spécialisations que la monomorphisation doit produire (fonctions et
types). Ajoutez mentalement un appel `empiler[Bool]` : que change-t-il
à la liste ? Vérifiez votre réponse en inspectant la sortie de
`tomc ir` sur le programme modifié.


---

<!-- Chapitre : 10-traits.md -->
# Traits

## 10.1 Le problème : la même opération, plusieurs types

### 10.1.1 Là où le chapitre 9 s'arrêtait

Le chapitre 9 nous a appris à écrire des algorithmes qui ne font que
déplacer leurs données. Mais beaucoup d'algorithmes utiles ont besoin
d'**une** opération précise sur leurs éléments : les afficher, les
comparer, les résumer, les additionner. Au chapitre 9, nous avions
rencontré ce mur :

```tomerr
def double_generique[T](x: T) -> T:
    return x + x

def main() -> Int:
    return 0
```
```diag
TOM-TYPE-001
```

`+` n'existe pas pour un `T` inconnu, et le compilateur a raison de
refuser : `+` n'existe ni pour les chaînes ni pour la plupart des types
de l'utilisateur.

Il reste une autre situation, symétrique : nous voulons **un seul nom
d'opération** qui désigne un comportement **différent selon le type**.
« Résumer » un point, ce n'est pas résumer un entier ni résumer une
chaîne. Sans mécanisme dédié, on écope de noms démultipliés —
`resume_point`, `resume_entier`, `resume_chaine` — et, surtout, aucune
fonction générique ne peut appeler « le résumé » d'un `T` quelconque,
puisqu'il n'y a pas de nom commun à appeler.

### 10.1.2 La solution : déclarer l'opération, puis l'implémenter par type

Le mécanisme de TOM s'appelle un **trait**. Il comporte trois pièces :

1. Le **trait** déclare un ensemble de **signatures** : des noms de
   méthodes avec leurs types, mais **sans corps**. C'est un contrat :
   « tout type qui se réclame de ce trait sait faire ceci ».
2. Une **implémentation** (`impl`) fournit, pour un type précis, les
   corps de toutes les méthodes du trait.
3. Une **borne** `[T: Trait]` sur un paramètre de type générique
   déclare : « ce paramètre ne sera instancié que par des types qui
   implémentent le trait » — et, en échange, le corps générique a le
   droit d'appeler les méthodes du trait sur ses valeurs de type `T`.

:::idee Définition — trait
Un **trait** est une déclaration qui regroupe des signatures de
méthodes autour du type spécial **`Self`**, qui désigne le type qui
implémentera le trait. Un type **implémente** un trait lorsqu'une
déclaration `impl` fournit, dans un module autorisé, un corps pour
chacune des méthodes du trait. L'appel d'une méthode de trait se fait
comme un appel de fonction ordinaire ; il est **résolu statiquement**
d'après le type du **premier argument**.
:::

Ce chapitre construit le mécanisme pas à pas, puis l'étudie sur
l'exemple réel de la bibliothèque standard : le trait `Affichable` de
`std.text` et la fonction `vers_chaine`.

## 10.2 Déclarer un trait

### 10.2.1 Syntaxe

Un trait se déclare avec le mot-clé `trait`, suivi de son nom, puis
d'un bloc indenté de signatures. Chaque signature est un `def` sans
corps : nom, paramètres, type de retour, et rien d'autre.

```tom
trait Resumable:
    def resume(x: Self) -> String
```

Le type `Self` — avec une majuscule, comme un nom de type — désigne le
type receveur, celui pour lequel on écrira les implémentations. Dans
la signature ci-dessus, `resume` reçoit une valeur du type qui
implémentera `Resumable` et rend sa description textuelle.

Trois précisions de vocabulaire et de règles :

- Les méthodes d'un trait sont ses **signatures** ; les corps fournis
  par une implémentation sont ses **définitions**.
- Une signature peut être déclarée `pure def` : toute implémentation
  devra alors être elle-même `pure` (section 10.3.3).
- Un trait sans aucune signature est refusé dès l'analyse syntaxique
  (TOM-PARSE-008) : un contrat vide n'a pas de sens.
- `Self` n'a de signification que dans les signatures d'un trait et
  dans les implémentations ; l'employer ailleurs est refusé
  (TOM-TYPE-006).

Un trait peut déclarer plusieurs méthodes ; l'implémentation devra les
fournir **toutes** :

```tom
trait Mesurable:
    def taille(x: Self) -> Int
    def est_vide(x: Self) -> Bool
```

### 10.2.2 Ce qu'un trait n'est pas

Un trait TOM n'est ni une classe ni un type. On ne construit pas de
valeur « de type `Resumable` » ; on ne déclare pas une variable dont le
type serait un trait. Un trait est un **contrat nommé** entre des types
et des algorithmes génériques : il sert à écrire des bornes et à
résoudre des appels. Il n'y a en TOM ni héritage, ni objet à interface
dynamique : la résolution est entièrement statique, au moment de la
compilation.

## 10.3 Implémenter un trait

### 10.3.1 Syntaxe de `impl`

Pour donner à un type les méthodes d'un trait, on écrit un bloc `impl`
qui nomme le trait, le mot-clé `for`, puis le type receveur. Le bloc
contient les définitions complètes, où `Self` est remplacé par le type
concret.

```tomrun
trait Resumable:
    def resume(x: Self) -> String

struct Point:
    x: Int
    y: Int

impl Resumable for Point:
    def resume(p: Point) -> String:
        return concat("point ", concat(to_string(p.x), concat("/", to_string(p.y))))

def main() -> Int:
    let p = Point(3, 4)
    let _r = stdout_write(concat(resume(p), "\n"))
    return 0
```
```sortie
point 3/4
```

Notez l'appel : `resume(p)` — **comme une fonction ordinaire**, sans
syntaxe d'appel de méthode, sans point. Le compilateur regarde le type
du premier argument (`Point`), cherche l'implémentation de `Resumable`
pour `Point`, et appelle la définition correspondante. C'est la règle
de résolution des traits :

:::idee Résolution par le premier argument
Un appel à un nom de méthode de trait est résolu **statiquement** par
le type du **premier argument** de l'appel. Il faut donc qu'au moins la
première signature du trait reçoive un `Self` en premier paramètre —
c'est le cas de toutes les méthodes des traits de la bibliothèque
standard. Si aucune implémentation ne fournit la méthode pour ce type,
ou si deux traits différents la fournissent tous deux pour ce type
(ambiguïté), l'appel est refusé par **TOM-TYPE-019**. Un nom de
fonction ordinaire, hors trait, garde la priorité sur les méthodes de
trait de même nom.
:::

### 10.3.2 Exactement les méthodes du trait

L'implémentation doit définir **exactement** les méthodes de la
signature, après substitution de `Self` et des éventuels paramètres de
type de l'`impl` : ni méthode manquante, ni méthode en trop, ni type
différent. Toute discordance est TOM-TYPE-019.

:::piege Méthode manquante : TOM-TYPE-019
```tomerr
trait Mesurable:
    def taille(x: Self) -> Int
    def est_vide(x: Self) -> Bool

struct Sac:
    contenu: Int

impl Mesurable for Sac:
    def taille(s: Sac) -> Int:
        return s.contenu

def main() -> Int:
    return 0
```
```diag
TOM-TYPE-019
```

Le diagnostic dit précisément : « l'implémentation de `Mesurable` ne
définit pas la méthode `est_vide` ». Un trait est un contrat complet :
l'implémenter à moitié n'est pas implémenter.
:::

### 10.3.3 Pureté des signatures

Si une signature est déclarée `pure def`, l'implémentation doit être
pure elle aussi — sinon, un code générique qui s'appuierait sur la
pureté promise serait trahi par l'implémentation.

:::piege Implémentation impure d'une signature pure : TOM-TYPE-019
```tomerr
trait Bruiteur:
    pure def niveau(x: Self) -> Int

impl Bruiteur for Int:
    def niveau(x: Int) -> Int:
        let _r = stdout_write("boum\n")
        return x

def main() -> Int:
    return 0
```
```diag
TOM-TYPE-019
```

« La méthode `niveau` doit être `pure` : la signature du trait
`Bruiteur` l'exige. »
:::

### 10.3.4 Un seul `impl` par couple : TOM-NAME-010

Il ne peut exister, dans tout le programme, qu'**une seule**
implémentation d'un trait donné pour un type donné. Sans cette règle,
le compilateur ne saurait pas quelle définition choisir pour
`resume(p)`.

:::piege Deux implémentations du même couple : TOM-NAME-010
```tomerr
trait T1:
    def m(x: Self) -> Int

impl T1 for Int:
    def m(x: Int) -> Int:
        return x

impl T1 for Int:
    def m(x: Int) -> Int:
        return x + 1

def main() -> Int:
    return 0
```
```diag
TOM-NAME-010
```

« Deux implémentations de `T1` pour Int » ; l'aide rappelle : « une
seule implémentation par couple (trait, type) ». La règle vaut à
l'échelle du **programme entier**, tous modules confondus : deux
bibliothèques qui implémenteraient chacune le même trait pour le même
type ne peuvent pas être utilisées ensemble.
:::

### 10.3.5 La règle de l'orphelin : TOM-NAME-011

Qui a le droit d'écrire un `impl` ? TOM répond par la **règle de
l'orphelin** : une implémentation doit vivre **dans le module du trait
ou dans le module du type**. Un module tiers, qui ne possède ni l'un ni
l'autre, n'a pas le droit d'en écrire — une telle implémentation est
dite **orpheline** et refusée par TOM-NAME-011.

La raison est la cohérence du programme : si n'importe quel module
pouvait implémenter n'importe quel trait pour n'importe quel type,
deux modules pourraient fournir, chacun de son côté, des
implémentations différentes du même couple — et l'unicité de la
section précédente deviendrait impossible à garantir à l'échelle d'un
écosystème de bibliothèques.

Cas particuliers à connaître :

- Les types primitifs (`Int`, `String`, …), `Option`, `Result` et
  `Array` « appartiennent » au module racine de la bibliothèque
  standard. Leurs implémentations vivent donc dans la bibliothèque
  standard, **ou dans le module d'un trait de l'utilisateur** : vous
  pouvez implémenter *votre* trait pour `Int` dans votre module, car
  votre module est celui du trait.
- Symétriquement, vous pouvez implémenter un trait de la bibliothèque
  standard pour *votre* type dans votre module, car votre module est
  celui du type. C'est exactement ce que fera la section 10.5 avec
  `Affichable`.

:::piege Implémentation orpheline : TOM-NAME-011
Le montage suivant répartit le trait, le type et l'implémentation dans
trois modules distincts (la mécanique des modules est au chapitre 12 ;
retenez seulement qu'un fichier = un module) :

```tom fichier=formes.tom
pub trait Forme:
    def etiquette(x: Self) -> String
```

```tom fichier=choses.tom
pub struct Chose:
    n: Int
```

```tomerr
import formes
import choses

impl formes.Forme for choses.Chose:
    def etiquette(x: choses.Chose) -> String:
        return "chose"

def main() -> Int:
    return 0
```
```diag
TOM-NAME-011
```

Le module principal ne possède ni le trait `Forme` (il est à `formes`)
ni le type `Chose` (il est à `choses`) : « implémentation orpheline :
ni le trait ni le type n'appartiennent à ce module ». La correction
consiste à déplacer l'`impl` dans `formes.tom` ou dans `choses.tom`.
:::

## 10.4 Les bornes : `[T: Trait]`

### 10.4.1 Déclarer le besoin

Nous pouvons maintenant rouvrir le dossier du chapitre 9. Pour appeler
une méthode de trait sur une valeur de type `T` dans un corps
générique, il faut **déclarer** que `T` implémente ce trait : c'est la
**borne**, qui s'écrit entre les crochets du paramètre de type,
séparée du nom par deux-points.

```tomrun
trait Resumable:
    def resume(x: Self) -> String

struct Point:
    x: Int
    y: Int

impl Resumable for Point:
    def resume(p: Point) -> String:
        return concat("point ", concat(to_string(p.x), concat("/", to_string(p.y))))

def decrit[T: Resumable](v: T) -> String:
    return resume(v)

def decrit_deux[T: Resumable](a: T, b: T) -> String:
    return concat(decrit[T](a), concat(" ; ", decrit[T](b)))

def main() -> Int:
    let p = Point(3, 4)
    let q = Point(-1, 2)
    let _r = stdout_write(concat(decrit_deux[Point](p, q), "\n"))
    return 0
```
```sortie
point 3/4 ; point -1/2
```

À l'intérieur de `decrit`, l'appel `resume(v)` est légal : la borne
garantit que tout type concret substitué à `T` possédera une
implémentation de `Resumable`, donc une méthode `resume`. Hors borne,
le même appel sur un `T` nu serait refusé comme toute opération sur un
type abstrait.

### 10.4.2 La borne est vérifiée à la spécialisation

La contrepartie de la borne est un contrôle à chaque appel : le type
concret fourni doit effectivement implémenter le trait, faute de quoi
l'appel est refusé — toujours TOM-TYPE-019, mais cette fois au point
d'appel.

:::piege Borne non satisfaite : TOM-TYPE-019 à l'appel
```tomerr
trait Resumable:
    def resume(x: Self) -> String

struct Point:
    x: Int
    y: Int

def decrit[T: Resumable](v: T) -> String:
    return resume(v)

def main() -> Int:
    let p = Point(1, 2)
    let _r = stdout_write(decrit[Point](p))
    return 0
```
```diag
TOM-TYPE-019
```

Ici, personne n'a écrit d'`impl Resumable for Point` : « borne de
trait non satisfaite : aucune implémentation de `Resumable` pour
`Point` ». La borne n'est pas une intention, c'est une exigence
vérifiée.
:::

Remarquez la symétrie des deux usages de TOM-TYPE-019 dans ce
chapitre : le même code couvre les discordances d'implémentation et
les appels impossibles — dans tous les cas, il s'agit d'un contrat de
trait que le programme ne tient pas.

### 10.4.3 Appeler une méthode sans implémentation

Le cas le plus simple d'appel impossible : invoquer une méthode de
trait pour un type qui n'a aucune implémentation du trait en question.

```tomerr
trait Resumable:
    def resume(x: Self) -> String

def main() -> Int:
    let _r = stdout_write(resume(42))
    return 0
```
```diag
TOM-TYPE-019
```

« Aucune implémentation de trait ne fournit `resume` pour Int. »
(Avec la bibliothèque standard importée, la situation peut différer
selon le trait ; l'exemple ci-dessus est volontairement
auto-suffisant.)

### 10.4.4 `impl` générique

Un bloc `impl` peut lui-même déclarer des paramètres de type :
`impl[T] Nom for Type[T]:` fournit alors l'implémentation pour toute
une famille de types d'un coup. Les méthodes y sont vérifiées après
substitution de `Self` et des paramètres de l'`impl`. Nous n'en
aurons qu'un usage modéré dans ce livre, mais le mécanisme est celui
qui permettrait, par exemple, d'implémenter un trait pour tous les
`Array[T]` en une seule déclaration.

## 10.5 Exemple développé : `Affichable` et `vers_chaine`

### 10.5.1 Le trait de la bibliothèque standard

Le module `std.text` fournit le trait qui sert, dans tout l'écosystème
TOM, à répondre à la question « comment ce type s'écrit-il en
texte ? » :

```tom
pub trait Affichable:
    pure def affiche(x: Self) -> String
```

La bibliothèque fournit les implémentations pour `Int`, `UInt`,
`Float`, `Bool` et `String` : pour les nombres et les booléens,
`affiche` rend ce que rendent `to_string` et ses variantes du prélude ;
pour `String`, elle rend la chaîne elle-même. La signature est `pure` :
afficher une valeur ne doit rien faire d'autre que produire sa chaîne.

### 10.5.2 `vers_chaine` : la fonction générique sous borne

Par-dessus le trait, `std.text` définit la fonction générique que les
programmes appellent effectivement :

```text
pub pure def vers_chaine[T: Affichable](x: T) -> String:
    return affiche(x)
```

C'est la borne `[T: Affichable]` qui rend le corps possible : sans
elle, `affiche(x)` sur un `T` abstrait serait refusé. Et c'est la
résolution par le premier argument qui choisit, à chaque
spécialisation, la bonne définition d'`affiche`.

```tomrun
import std.text

def main() -> Int:
    let _r1 = stdout_write(concat(text.vers_chaine[Int](42), "\n"))
    let _r2 = stdout_write(concat(text.vers_chaine[Bool](true), "\n"))
    let _r3 = stdout_write(concat(text.vers_chaine[String]("déjà une chaîne"), "\n"))
    let _r4 = stdout_write(concat(text.vers_chaine[Float](2.5), "\n"))
    return 0
```
```sortie
42
true
déjà une chaîne
2.5
```

Notez l'accès qualifié : `import std.text` donne l'alias `text`, et
les noms importés s'écrivent `text.vers_chaine` (chapitre 12). Les
crochets, eux, restent à leur place habituelle : après le nom de la
fonction, donc après la qualification.

### 10.5.3 Rendre son propre type affichable

Le vrai bénéfice du trait apparaît avec vos propres types. Déclarons
un type `Point` dans notre module et implémentons `Affichable` pour
lui — licite au regard de la règle de l'orphelin, puisque notre module
est celui du type :

```tomrun
import std.text

struct Point:
    x: Int
    y: Int

impl text.Affichable for Point:
    pure def affiche(p: Point) -> String:
        return concat("(", concat(to_string(p.x), concat(", ", concat(to_string(p.y), ")"))))

def main() -> Int:
    let p = Point(3, 4)
    let _r1 = stdout_write(concat("point=", concat(text.vers_chaine[Point](p), "\n")))
    let _r2 = stdout_write(concat("entier=", concat(text.vers_chaine[Int](7), "\n")))
    return 0
```
```sortie
point=(3, 4)
entier=7
```

Trois détails méritent l'attention :

- Le nom du trait peut être **qualifié** dans l'en-tête de l'`impl` :
  `impl text.Affichable for Point`. C'est nécessaire dès que le trait
  vient d'un autre module.
- L'implémentation est `pure def affiche`, comme l'exige la signature
  du trait (section 10.3.3).
- Une fois l'`impl` écrit, `vers_chaine[Point]` fonctionne sans aucune
  modification de la bibliothèque : le contrat est ouvert aux types
  nouveaux, fermé aux modifications des types existants — c'est le
  fameux « problème de l'expression », résolu ici du côté des types.

Il n'y a pas d'interpolation de chaînes en TOM : `vers_chaine` et
`concat` sont les outils de mise en forme, et ce chapitre montre
qu'ils suffisent à construire un affichage uniforme pour tous les
types, connus ou à venir.

## 10.6 Conception : écrire de bons traits

Quelques règles de conduite, qui valent pour vos propres traits :

- **Un trait = une capacité cohérente.** `Resumable` promet une chose.
  Un trait qui promet cinq choses sans rapport oblige chaque
  implémentation à tout fournir, même ce qui n'a pas de sens pour elle.
- **Peu de méthodes.** Chaque méthode est une obligation pour tous les
  implémenteurs, présente et future. Commencez par une seule méthode ;
  n'en ajoutez que si tous les types visés peuvent l'honorer.
- **Des signatures pures quand c'est possible.** Une signature `pure`
  garantit aux algorithmes génériques que l'appel est sans effet : ils
  peuvent le multiplier, le réordonner, le mettre en cache.
- **Le premier paramètre est le receveur.** La résolution se fait sur
  le premier argument : une méthode dont le premier paramètre n'est pas
  un `Self` ne pourra pas être résolue comme les autres. Gardez la
  convention : `Self` d'abord.

:::parallele Haskell : les classes de types, la parenté réelle
Les traits de TOM sont les descendants directs des **classes de
types** de Haskell : `class Show a where show :: a -> String` est,
trait pour trait, notre `Affichable`, et `instance Show Point where …`
est notre `impl`. Haskell connaît la même règle de cohérence — une
seule instance par couple (classe, type) dans tout le programme — et
une règle de l'orphelin analogue, que les Haskellers contournent avec
des *newtypes* quand elle les gêne. Différences : Haskell infère les
contraintes et les propage automatiquement dans les signatures, là où
TOM exige la borne écrite et les crochets à l'appel ; et Haskell
autorise des classes à plusieurs paramètres et des méthodes sans
argument de type `a`, ce que la résolution TOM par le premier argument
interdit de fait.
:::

:::parallele Python et Java : interfaces et protocoles
En Python, les `Protocol` (PEP 544) décrivent la même idée mais en
**structurel** : un type « implémente » un protocole s'il possède les
bonnes méthodes, sans aucune déclaration — l'implémentation est
implicite, et l'erreur ne se voit qu'à l'exécution ou sous mypy. En
Java, les `interface` sont nominales comme les traits TOM, mais liées
aux classes par l'héritage et résolues dynamiquement. TOM se place
ailleurs : déclaration **nominale et explicite** (l'`impl` se voit
dans le code), résolution **statique** (aucune table virtuelle, aucune
surprise à l'exécution), et séparation nette entre le type et ses
capacités — un même type implémente autant de traits qu'on veut, sans
hiérarchie.
:::

## Résumé

- Un **trait** déclare des **signatures sans corps** autour du type
  `Self` ; c'est un contrat, pas un type ni une classe. Un trait vide
  est refusé (TOM-PARSE-008) ; `Self` hors trait/impl est refusé
  (TOM-TYPE-006).
- Un **`impl Trait for Type`** fournit les corps de **toutes** les
  méthodes, aux types exacts, avec la pureté exigée par les signatures
  — toute discordance : **TOM-TYPE-019**.
- **Un seul `impl` par couple (trait, type)** dans tout le programme :
  **TOM-NAME-010**. L'`impl` doit vivre dans le module du trait ou
  celui du type : **règle de l'orphelin, TOM-NAME-011**.
- L'appel d'une méthode ressemble à un appel de fonction ; il est
  **résolu statiquement par le type du premier argument**. Pas
  d'implémentation applicable ou ambiguïté : TOM-TYPE-019.
- Une **borne** `[T: Trait]` rend les méthodes du trait appelables sur
  les valeurs de type `T` dans un corps générique ; la borne est
  **vérifiée à chaque spécialisation** (TOM-TYPE-019 à l'appel si elle
  n'est pas satisfaite).
- La bibliothèque standard illustre le mécanisme : trait `Affichable`
  et fonction `vers_chaine[T: Affichable]` dans `std.text`.

## Exercices

### Exercice 1 — Premier trait
Déclarez un trait `Nom` avec une méthode `nom(x: Self) -> String`.
Implémentez-le pour un `struct Personne` (champ `prenom: String`) et
pour un `struct Equipe` (champ `titre: String`). Écrivez une fonction
générique `salue[T: Nom](v: T) -> String` qui rend `"bonjour, "` suivi
du nom, et un programme qui salue une personne et une équipe.

### Exercice 2 — Borne et spécialisation
Écrivez un trait `Double` de méthode `double(x: Self) -> Self`,
implémentez-le pour `Int`, puis écrivez une fonction générique
`quadruple[T: Double](x: T) -> T` qui applique `double` deux fois.
Que se passe-t-il si le programme appelle `quadruple[String]("ab")` ?
Donnez le diagnostic attendu et expliquez à quel moment de la
vérification il est produit.

### Exercice 3 — Diagnostiquer
Trois programmes échouent : (a) un `impl` qui oublie une des deux
méthodes d'un trait ; (b) deux modules qui implémentent chacun le même
trait pour `Int` ; (c) une fonction générique qui appelle une méthode
de trait sur un paramètre déclaré `[T]` sans borne. Pour chacun, donnez
le code du diagnostic et la correction minimale.

### Exercice 4 — Affichable partout
En reprenant la section 10.5, rendez affichables un `enum Forme`
(variants `Cercle(Int)` et `Carre(Int)`) et un `struct Adresse` (deux
champs de chaîne). Affichez ensuite, dans un même programme, un entier,
un booléen, une forme et une adresse, uniquement par `vers_chaine`.

### Exercice 5 — Concevoir un trait
Concevez un trait `Somme` qui
permette d'écrire une fonction générique `somme_tous[T: Somme]` rendant
la somme des éléments d'un `Array[T]`. Quelles méthodes le trait
doit-il déclarer (pensez au cas du tableau vide) ? Implémentez-le pour
`Int` et pour `Float`, et testez `somme_tous` sur les deux types.

### Exercice 6 — La règle de l'orphelin en pratique
Un module `jeu.tom` déclare un `struct Carte`. Un module `affichage.tom`
déclare un trait `Dessinable`. Dans quels modules peut-on légalement
écrire `impl Dessinable for Carte` ? Où ne peut-on pas, et quel
diagnostic obtient-on ? Et pour `impl Dessinable for Int` ? Rédigez la
réponse en citant les règles des sections 10.3.4 et 10.3.5.


---

<!-- Chapitre : 11-lambdas-fonctionnel.md -->
# Lambdas et style fonctionnel

## 11.1 Les fonctions comme valeurs

### 11.1.1 Un changement de statut

Jusqu'ici, les fonctions étaient des déclarations : on les nommait, on
les appelait, mais on ne les manipulait pas. Ce chapitre leur donne le
statut de **valeurs** : une fonction peut être

- **stockée** dans une variable ;
- **passée en argument** à une autre fonction ;
- **rendue** comme résultat.

Une fonction qui reçoit ou rend des fonctions est dite **d'ordre
supérieur**. C'est le socle du style fonctionnel : au lieu d'écrire une
boucle pour chaque traitement d'un tableau, on écrit le traitement une
fois — parcourir — et on paramètre ce qui change — quoi faire de chaque
élément.

En TOM, une valeur fonction peut provenir de deux sources :

1. une **fonction nommée**, référencée par son seul nom, sans appel :
   écrire `double` là où une fonction est attendue désigne la fonction
   `double` elle-même ;
2. une **lambda** : une fonction anonyme écrite sur place, dont le
   corps est une expression (section 11.3).

### 11.1.2 Le type des fonctions : `fn(P) -> R`

Le type d'une valeur fonction s'écrit avec le mot-clé `fn`, suivi des
types des paramètres entre parenthèses, d'une flèche et du type de
retour :

- `fn(Int) -> Int` : les fonctions qui prennent un `Int` et rendent un
  `Int` ;
- `fn(Int, Int) -> Int` : deux paramètres ;
- `fn() -> String` : aucun paramètre.

`fn` n'est un mot-clé qu'en **position de type** : dans une annotation,
un paramètre, un type de retour. L'arité et les types sont vérifiés
statiquement à chaque appel : appeler une valeur `fn(Int) -> Int` avec
une chaîne est une erreur de type ordinaire.

```tomrun
def double(x: Int) -> Int:
    return x * 2

def applique(f: fn(Int) -> Int, x: Int) -> Int:
    return f(x)

def main() -> Int:
    let _r1 = stdout_write(concat(to_string(applique(double, 21)), "\n"))
    let prefere: fn(Int) -> Int = double
    let _r2 = stdout_write(concat(to_string(prefere(5)), "\n"))
    return 0
```
```sortie
42
10
```

L'appel d'une valeur fonction se fait par la syntaxe d'appel ordinaire,
sur la valeur : `f(x)`, `prefere(5)`. Il n'y a pas de syntaxe spéciale.

:::idee Une fonction est une fermeture
En toute généralité, une valeur de type fonction est une
**fermeture** (*closure*) : un code, plus un environnement de valeurs
capturées (section 11.3.2). Une fonction nommée référencée comme valeur
est le cas dégénéré : son environnement est vide. Pour le programmeur,
les deux se manipulent de la même façon, avec le même type `fn(…) -> …`.
En revanche, les valeurs fonction ne sont **pas comparables** : `==`
sur un type fonction est refusé (TOM-TYPE-001) — il n'y a pas d'égalité
raisonnable entre deux codes.
:::

### 11.1.3 Une limite : référencer une fonction générique

Une fonction générique ne peut pas être référencée comme valeur « en
bloc » : `identite[Int]` écrit en position de valeur n'est pas admis —
le compilateur s'y perd d'ailleurs de façon caractéristique :

```tomerr
def identite[T](x: T) -> T:
    return x

def applique(f: fn(Int) -> Int, x: Int) -> Int:
    return f(x)

def main() -> Int:
    return applique(identite[Int], 3)
```
```diag
TOM-NAME-001
```

Le contournement officiel est l'**êta-expansion** : emballer l'appel
spécialisé dans une lambda, `x => identite[Int](x)`. La lambda, elle, a
un type fonction concret, et tout rentre dans l'ordre. Nous verrons
que ce motif revient souvent avec les opérations du prélude.

## 11.2 Écrire une fonction d'ordre supérieur

Avant d'utiliser celles du prélude, écrivons la nôtre. Voici
`applique_a_tous`, qui transforme un tableau élément par élément — à
la main, avec une boucle, pour bien voir ce que le prélude nous
épargnera :

```tomrun
def applique_a_tous(a: Array[Int], f: fn(Int) -> Int) -> Array[Int]:
    let mut r = array_new[Int]()
    for x in a:
        r = array_push[Int](r, f(x))
    return r

def main() -> Int:
    let nombres = [1, 2, 3]
    let carres = applique_a_tous(nombres, x => x * x)
    let _r1 = stdout_write(concat(to_string(carres[0]), "\n"))
    let _r2 = stdout_write(concat(to_string(carres[2]), "\n"))
    let _r3 = stdout_write(concat(to_string(array_len[Int](nombres)), "\n"))
    return 0
```
```sortie
1
9
3
```

Le tableau d'entrée n'est pas modifié : `array_push` rend un nouveau
tableau, conformément à la sémantique de valeur des `Array`. La
fonction appelée, `f`, est invoquée une fois par élément, dans l'ordre.

## 11.3 Les lambdas

### 11.3.1 Formes syntaxiques

Une **lambda** est une expression qui crée une fonction anonyme. Son
corps est **une expression unique** — pas un bloc d'instructions. Les
formes admises :

- `x => expr` : un paramètre, type inféré du contexte ;
- `(x, y) => expr` : plusieurs paramètres ;
- `() => expr` : aucun paramètre ;
- `(x: Int) => expr` : paramètres **annotés**, types explicites.

```tomrun
def main() -> Int:
    let nombres = [3, 1, 2]
    let sommes = map_array[Int, Int](nombres, x => x + 100)
    let _r1 = stdout_write(concat(to_string(sommes[1]), "\n"))
    let constante: fn() -> Int = () => 7
    let _r2 = stdout_write(concat(to_string(constante()), "\n"))
    let addition: fn(Int, Int) -> Int = (a, b) => a + b
    let _r3 = stdout_write(concat(to_string(addition(20, 22)), "\n"))
    return 0
```
```sortie
101
7
42
```

### 11.3.2 Les captures : des valeurs figées

Une lambda peut mentionner les noms définis **autour** d'elle, dans la
portée lexicale englobante : on dit qu'elle les **capture**. La
capture obéit à trois règles strictes :

1. **Par valeur** : c'est la *valeur* du nom au moment de la création
   de la lambda qui est capturée, pas la variable elle-même.
2. **Figée** : si la variable capturée est un `let mut` et qu'elle
   change ensuite, la lambda continue de voir l'ancienne valeur.
3. **Immuable dans la lambda** : un nom capturé ne peut pas être
   affecté depuis la lambda (TOM-MUT-001) ; et comme le corps est une
   expression, il n'y a de toute façon pas d'affectation possible.

:::piege La capture ne suit pas les mutations
Ce programme est le piège classique des fermetures. Que vaut `f()` ?

```tomrun
def main() -> Int:
    let mut compteur = 10
    let f = () => compteur
    compteur = 99
    let _r1 = stdout_write(concat(to_string(f()), "\n"))
    let g = () => compteur
    let _r2 = stdout_write(concat(to_string(g()), "\n"))
    return 0
```
```sortie
10
99
```

`f` répond **10** : elle a figé la valeur de `compteur` au moment de sa
création. `g`, créée après la mutation, fige **99**. Une lambda TOM
n'est pas une vue sur la variable ; c'est un paquet « code + valeurs
photographiées ». C'est un choix délibéré : une lambda peut être
stockée, rendue, appelée bien plus tard et ailleurs — si elle dépendait
de l'état ultérieur d'une variable locale, son comportement serait
impossible à prévoir à la lecture de sa définition.
:::

Précision : capturer un `Array` ou un `String` retient la valeur
(compteur de références incrémenté), conformément à leur sémantique de
valeur ; la lambda voit donc le tableau tel qu'il était à la création,
et les mutations ultérieures par copie à l'écriture ne la concernent
pas.

### 11.3.3 Inférence des paramètres, et TOM-TYPE-020

Dans `map_array[Int, Int](nombres, x => x + 100)`, le type de `x`
n'est écrit nulle part : il est **inféré du type fonction attendu** —
ici, le paramètre `fn(Int) -> Int` de `map_array`. Les contextes qui
fournissent un type attendu sont :

- un paramètre de type fonction de la fonction appelée ;
- l'annotation d'un `let` (`let f: fn(Int) -> Int = x => …`) ;
- le type de retour de la fonction englobante.

Sans aucun de ces contextes, la lambda est indéterminée et refusée :

:::piege Lambda sans type attendu : TOM-TYPE-020
```tomerr
def main() -> Int:
    let f = x => x + 1
    return f(1)
```
```diag
TOM-TYPE-020
```

« Type de la lambda non inférable : aucun type attendu. » Deux
corrections possibles : annoter le `let` (`let f: fn(Int) -> Int = x =>
x + 1`), ou annoter les paramètres de la lambda (`let f = (x: Int) =>
x + 1`), ce qui fixe son type sans contexte. Quand un type attendu
existe, le type de retour de la lambda — celui de son expression — est
confronté à ce type : une discordance est une erreur de type ordinaire.
:::

## 11.4 Les opérations fonctionnelles du prélude

### 11.4.1 Le vocabulaire : `map`, `flat_map`, `filter`, `unwrap_or`

Le prélude fournit, sans import, onze opérations génériques sur les
trois types qui « contiennent » des valeurs : `Option`, `Result` et
`Array`. Comme TOM n'a ni surcharge ni méthodes, chaque opération porte
un nom suffixé par son type : `map_option`, `map_result`, `map_array`…
L'appel exige **tous les crochets**, avec tous les arguments de type,
dans l'ordre de la signature (TOM-TYPE-014 sinon).

| Opération | Signature (abrégée) | Sens |
|---|---|---|
| `map_option[T, U]` | `Option[T], fn(T) -> U -> Option[U]` | transforme la valeur si elle est là |
| `flat_map_option[T, U]` | `Option[T], fn(T) -> Option[U] -> Option[U]` | enchaîne un calcul optionnel |
| `filter_option[T]` | `Option[T], fn(T) -> Bool -> Option[T]` | garde ou jette |
| `unwrap_or_option[T]` | `Option[T], T -> T` | valeur ou défaut |
| `map_result[T, U, E]` | `Result[T, E], fn(T) -> U -> Result[U, E]` | transforme le succès |
| `flat_map_result[T, U, E]` | `Result[T, E], fn(T) -> Result[U, E] -> Result[U, E]` | enchaîne un calcul faillible |
| `map_error_result[T, E, F]` | `Result[T, E], fn(E) -> F -> Result[T, F]` | transforme l'erreur |
| `unwrap_or_result[T, E]` | `Result[T, E], T -> T` | valeur ou défaut |
| `map_array[T, U]` | `Array[T], fn(T) -> U -> Array[U]` | transforme chaque élément |
| `flat_map_array[T, U]` | `Array[T], fn(T) -> Array[U] -> Array[U]` | transforme puis aplatit |
| `filter_array[T]` | `Array[T], fn(T) -> Bool -> Array[T]` | garde les éléments qui satisfont |

(Les flèches du tableau abrègent les types de retour : lisez
`Option[T], fn(T) -> U -> Option[U]` comme « prend un `Option[T]` et
une fonction `fn(T) -> U`, rend un `Option[U]` ».)

Le principe commun des variantes `map`/`flat_map` sur `Option` et
`Result` : **le cas vide court-circuite**. Sur `None` (resp. `Err(e)`),
la fonction n'est **pas appelée** et le résultat est `None` (resp.
`Err(e)` inchangé). C'est ce qui rend l'enchaînement sûr : on décrit le
chemin heureux, la propagation du cas vide est automatique — la même
propriété que l'opérateur `?`, sous forme de fonctions.

### 11.4.2 Exemple : un pipeline sur `Option` et `Result`

```tomrun
def main() -> Int:
    let o = filter_option[Int](Some(7), x => x > 10)
    let _r1 = stdout_write(concat(to_string(unwrap_or_option[Int](o, -1)), "\n"))
    let r = map_result[Int, String, String](Ok(5), x => to_string(x))
    match r:
        Ok(s):
            let _r2 = stdout_write(concat(s, "\n"))
        Err(e):
            let _r3 = stdout_write(e)
    let r2 = map_error_result[Int, String, String](Err("code"), e => concat(e, "!"))
    let _r4 = stdout_write(concat(to_string(unwrap_or_result[Int, String](r2, 0)), "\n"))
    let absent = map_option[Int, Int](None, x => x + 1)
    let _r5 = stdout_write(concat(to_string(unwrap_or_option[Int](absent, 0)), "\n"))
    return 0
```
```sortie
-1
5
0
0
```

Lisez chaque ligne en suivant le court-circuit : `filter_option` jette
le `7` (le prédicat est faux), d'où le défaut `-1` ;
`map_error_result` transforme l'erreur `"code"` en `"code!"`, mais le
`Result` reste un `Err`, d'où le défaut `0` d'`unwrap_or_result` ;
`map_option` sur `None` n'appelle jamais sa lambda.

### 11.4.3 Exemple : les tableaux

```tomrun
def main() -> Int:
    let nombres = [1, 2, 3, 4]
    let doubles = map_array[Int, Int](nombres, x => x * 2)
    let _r1 = stdout_write(concat(to_string(doubles[3]), "\n"))
    let pairs = filter_array[Int](nombres, x => x % 2 == 0)
    let _r2 = stdout_write(concat(to_string(array_len[Int](pairs)), "\n"))
    let plats = flat_map_array[Int, Int]([1, 2], x => [x, x * 10])
    let _r3 = stdout_write(concat(to_string(plats[1]), "\n"))
    let _r4 = stdout_write(concat(to_string(plats[3]), "\n"))
    let _r5 = stdout_write(concat(to_string(array_len[Int](nombres)), "\n"))
    return 0
```
```sortie
8
2
10
20
4
```

`flat_map_array` mérite une lecture attentive : la fonction rend un
**tableau** par élément, et les tableaux obtenus sont concaténés dans
l'ordre — `[1, 2]` devient `[1, 10, 2, 20]`. Le tableau d'entrée, comme
toujours, n'est pas modifié (dernière ligne : longueur toujours 4).

### 11.4.4 Pureté : les opérations qui appellent sont impures

Point de discipline, hérité du chapitre sur les contrats et la pureté :
les opérations qui **prennent une valeur fonction l'appellent**, et la
pureté de cette valeur est inconnue. Elles sont donc **impures** au
sens de DR-01 : `map_option`, `flat_map_array`, etc. ne peuvent pas
être appelées dans une `pure def`. Seules `unwrap_or_option` et
`unwrap_or_result`, qui ne prennent pas de fonction, sont pures.

Le même principe frappe directement les fonctions d'ordre supérieur
déclarées `pure` :

:::piege Appeler une valeur fonction dans une `pure def` : TOM-TYPE-013
```tomerr
pure def calcule(f: fn(Int) -> Int, x: Int) -> Int:
    return f(x)

def main() -> Int:
    return calcule(x => x + 1, 3)
```
```diag
TOM-TYPE-013
```

« La fonction pure `calcule` appelle une valeur fonction : la pureté
d'une valeur fonction reçue est inconnue. » Deux exceptions, logiques :
dans une `pure def`, on peut appeler une **lambda littérale** écrite
sur place (son corps est vérifié là, donc sa pureté est connue) et une
**fonction nommée pure** référencée comme valeur. Mais un paramètre de
type fonction, lui, reste opaque : la fonction qui le reçoit ne peut
pas se déclarer pure.
:::

## 11.5 Les lois des monades

### 11.5.1 Énoncé

`Option`, `Result` (à type d'erreur fixé) et `Array` partagent une
structure que les mathématiciens appellent une **monade** : un
constructeur « pur » qui emballe une valeur (`Some`, `Ok`, le tableau
singleton `[x]`) et une opération d'enchaînement, ici `flat_map`, qui
applique une fonction « emballante » à une valeur déjà emballée. TOM
n'impose pas le mot, mais il **teste les lois** : pour chaque type `M`,
son constructeur pur `pur` et son `flat_map`, on doit avoir, pour
toutes valeurs et fonctions convenables :

1. **Identité à gauche** : `flat_map(pur(x), f) == f(x)`.
   Emballer puis enchaîner revient à appliquer directement.
2. **Identité à droite** : `flat_map(m, pur) == m`.
   Enchaîner l'emballage ne change rien.
3. **Associativité** :
   `flat_map(flat_map(m, f), g) == flat_map(m, x => flat_map(f(x), g))`.
   Deux enchaînements peuvent se regrouper d'un côté ou de l'autre.

Ces lois ne sont pas une coquetterie : ce sont elles qui autorisent à
**réorganiser** un pipeline — fusionner deux étapes, en déplacer une —
sans changer le résultat. Un `flat_map` qui violerait l'associativité
rendra les refactorisations dangereuses. L'égalité employée est
l'**égalité structurelle** de TOM (`==` sur `Option`, `Result`,
`Array`), ce qui rend les lois testables par de simples programmes.

### 11.5.2 Démonstration exécutée sur `Option`

Voici les trois lois, vérifiées par l'exécution sur un exemple où le
court-circuit joue (la fonction `g` rend `None` au-delà de 10) :

```tomrun
def pur(x: Int) -> Option[Int]:
    return Some(x)

def f(x: Int) -> Option[Int]:
    return Some(x * 2)

def g(x: Int) -> Option[Int]:
    if x > 10:
        return None
    return Some(x + 3)

def verifie(nom: String, a: Option[Int], b: Option[Int]):
    if a == b:
        let _r1 = stdout_write(concat(nom, " : ok\n"))
    else:
        let _r2 = stdout_write(concat(nom, " : ECHEC\n"))

def main() -> Int:
    let m = Some(4)
    verifie("identite-gauche", flat_map_option[Int, Int](pur(4), f), f(4))
    verifie("identite-droite", flat_map_option[Int, Int](m, x => pur(x)), m)
    let gauche = flat_map_option[Int, Int](flat_map_option[Int, Int](m, f), g)
    let droite = flat_map_option[Int, Int](m, x => flat_map_option[Int, Int](f(x), g))
    verifie("associativite", gauche, droite)
    return 0
```
```sortie
identite-gauche : ok
identite-droite : ok
associativite : ok
```

Le calcul, à la main : `m = Some(4)` ; `f(4) = Some(8)` ; `g(8) =
Some(11)` — le côté gauche de l'associativité vaut `Some(11)`. Le côté
droit enchaîne `f` puis `g` dans la lambda : même `Some(11)`. Et si
l'on remplace `4` par `6`, `f(6) = Some(12)`, `g(12) = None` : les deux
côtés valent `None`, par des chemins différents mais au même moment
logique — c'est précisément ce que la loi garantit.

Le même programme, mutatis mutandis, vaut pour `Result` avec
`flat_map_result` et pour `Array` avec `flat_map_array` : exercez-le
en exercice.

## 11.6 Style fonctionnel contre boucles

Les deux styles coexistent en TOM, et il ne s'agit pas de déclarer un
vainqueur. Comparons sur un traitement complet : doubler les nombres
pairs d'un tableau et sommer le résultat.

Version impérative, explicite et pas à pas :

```tomrun
def main() -> Int:
    let nombres = [1, 2, 3, 4, 5, 6]
    let mut total = 0
    for x in nombres:
        if x % 2 == 0:
            total += x * 2
    let _r = stdout_write(concat(to_string(total), "\n"))
    return 0
```
```sortie
24
```

Version fonctionnelle, par composition d'opérations du prélude et de
`std.collections` (le `fold` du chapitre 12) :

```tomrun
import std.collections

def main() -> Int:
    let nombres = [1, 2, 3, 4, 5, 6]
    let pairs = filter_array[Int](nombres, x => x % 2 == 0)
    let doubles = map_array[Int, Int](pairs, x => x * 2)
    let total = collections.fold[Int, Int](doubles, 0, (acc, x) => acc + x)
    let _r = stdout_write(concat(to_string(total), "\n"))
    return 0
```
```sortie
24
```

Quelques repères pour choisir :

- La version fonctionnelle **nomme les étapes** (filtrer, transformer,
  réduire) et rend chacune testable séparément ; elle construit des
  tableaux intermédiaires.
- La version impérative **fusionne les étapes** en un seul parcours,
  sans allocation intermédiaire ; son état (`total`) évolue au fil de
  la boucle et demande plus d'attention à la lecture.
- Les lambdas étant des expressions, les traitements multi-instructions
  restent du domaine de la boucle ou d'une fonction nommée passée en
  valeur : n'écrivez pas une lambda contorsionnée pour éviter une
  boucle claire.
- Dans les deux styles, la sémantique de valeur des tableaux garantit
  que le tableau d'entrée n'est jamais modifié par surprise.

:::parallele Haskell : Maybe, Either et `>>=`
Haskell est la patrie de ce vocabulaire : `Option` y est `Maybe`,
`Result` y est `Either`, `flat_map` y est l'opérateur `>>=` (lu
*bind*), et les trois lois de la section 11.5 y sont **les lois des
monades**, exigées de toute instance de la classe `Monad`. Haskell va
plus loin : la notation `do` sucre les enchaînements, et les lois y
sont une affaire de convention entre programmeurs — le compilateur ne
les vérifie pas. TOM reprend les opérations et les lois (qu'il teste
dans sa propre suite), mais refuse la généralité : pas de classe
`Monad` abstraite, pas de `>>=` générique ; chaque type a ses
opérations nommées, `flat_map_option`, `flat_map_result`,
`flat_map_array`, parce que TOM n'a pas de types d'ordre supérieur.
:::

:::parallele Python : lambda, map/filter et compréhensions
Python offre `lambda x: x * 2`, `map`, `filter` et surtout les
compréhensions (`[x * 2 for x in nombres if x % 2 == 0]`), qui couvrent
élégamment le cas des tableaux. Trois différences avec TOM : les
lambdas Python capturent les variables **par référence** — le piège de
la section 11.3.2 y donne l'effet inverse, la lambda voit les mutations
ultérieures ; `map` y est paresseux (un itérateur), là où `map_array`
construit immédiatement un nouveau tableau ; et ni `map` ni les
compréhensions n'ont d'équivalent pour le court-circuit d'`Option` /
`Result` — on y retombe sur des `if` explicites ou des exceptions,
exactement ce que `flat_map_option` évite.
:::

## Résumé

- Une fonction est une **valeur** : stockable, transmissible,
  rendable. Son type s'écrit **`fn(P1, P2) -> R`** ; l'appel se fait
  par la syntaxe ordinaire. Les valeurs fonction sont des fermetures
  et ne sont pas comparables.
- Une fonction générique ne se référence pas comme valeur :
  `x => f[T](x)` (êta-expansion) est le contournement.
- Une **lambda** est une expression : `x => e`, `(x, y) => e`,
  `() => e`, paramètres annotables. Elle **capture par valeur, de
  façon figée et immuable** les noms de sa portée : les mutations
  ultérieures des variables capturées ne la concernent pas.
- Sans type fonction attendu, les paramètres d'une lambda doivent être
  annotés, sinon **TOM-TYPE-020**.
- Le prélude fournit `map`, `flat_map`, `filter`, `unwrap_or` pour
  `Option` et `Result`, et `map`, `flat_map`, `filter` pour `Array` —
  noms suffixés, crochets complets obligatoires. Le cas vide
  **court-circuite** : la fonction n'est pas appelée.
- Ces opérations (sauf les `unwrap_or`) sont **impures** car elles
  appellent une valeur fonction de pureté inconnue ; appeler une
  valeur fonction dans une `pure def` est refusé (**TOM-TYPE-013**),
  hors lambda littérale et fonction nommée pure.
- `flat_map` et le constructeur pur de chaque type obéissent aux
  **trois lois des monades** (identité à gauche, identité à droite,
  associativité), testables grâce à l'égalité structurelle.

## Exercices

### Exercice 1 — D'ordre supérieur à la main
Écrivez une fonction `compte_si(a: Array[Int], p: fn(Int) -> Bool) ->
Int` qui compte les éléments satisfaisant le prédicat `p`, sans
utiliser les opérations du prélude. Testez-la avec une fonction nommée,
puis avec une lambda.

### Exercice 2 — Captures
Prédisez, avant de l'exécuter, la sortie du programme suivant, puis
vérifiez : un `let mut seuil = 10`, une lambda `x => x > seuil`
passée à `filter_array`, puis `seuil = 100`, puis un second appel avec
une lambda fraîche. Expliquez chaque ligne de la sortie à l'aide des
trois règles de la section 11.3.2.

### Exercice 3 — Pipeline complet
En utilisant uniquement les opérations du prélude, écrivez un programme
qui, partant de `parse_int("21")`, double le nombre obtenu, le
convertit en chaîne, et affiche le résultat ; puis le même programme
avec `parse_int("abc")`. Vous utiliserez `flat_map_result` ou
`map_result` et traiterez le cas `Err` par un `match` final. Quels sont
les types `T`, `U`, `E` à chaque étape ?

### Exercice 4 — Les lois sur `Result`
Adaptez le programme de la section 11.5.2 à `Result[Int, String]` :
définissez `pur`, `f`, `g` (avec un `g` qui échoue pour certaines
valeurs) et vérifiez les trois lois avec `flat_map_result`. L'égalité
structurelle sur `Result` rend la comparaison directe ; expliquez
pourquoi c'est indispensable ici.

### Exercice 5 — Refactorisation
Réécrivez le programme impératif suivant en style fonctionnel
(`map_array`, `filter_array`, `fold`) : il parcourt `[5, 12, 7, 20,
3]`, garde les nombres supérieurs à 6, leur ajoute 1, et affiche la
somme des résultats. Puis réécrivez votre version fonctionnelle en
style impératif. Quelle version préfèrez-vous, et pour quelle raison
concrète ?

### Exercice 6 — Pureté
Un collègue déclare `pure def trie(a: Array[Int], cmp: fn(Int, Int) ->
Bool) -> Array[Int]`. Pourquoi le compilateur refusera-t-il les appels
à `cmp` dans le corps ? Proposez deux remaniement du code qui
conservent l'esprit (un tri paramétré par une comparaison) dans les
règles de TOM, en précisant ce que chacun perd ou gagne.


---

<!-- Chapitre : 12-modules-stdlib.md -->
# Modules et bibliothèque standard

## 12.1 Un fichier = un module

### 12.1.1 Pourquoi découper ?

Tous les programmes de ce livre tenaient dans un seul fichier. Les
vrais programmes n'ont pas cette chance : ils grandissent, se
répartissent entre plusieurs auteurs, et certaines parties — un type
géométrique, un format de fichier, un algorithme — méritent d'exister
comme des unités nommées, testées séparément, réutilisables.

TOM répond par la règle la plus simple qui soit :

:::idee Définition — module
En TOM, **un fichier = un module**. Le fichier `util.tom` *est* le
module `util` : il n'y a ni déclaration de module en tête, ni fichier
d'en-tête, ni liste de fichiers à maintenir. Le nom du module est le
nom du fichier sans son extension ; un chemin pointé `a.b.c` désigne
le fichier `a/b/c.tom`.
:::

### 12.1.2 `import` : charger un module

Pour utiliser les noms d'un autre module, on écrit un `import` **en
tête de fichier**, avant toute déclaration :

```text
import util
import std.text
```

- `import util` charge le fichier `util.tom`, cherché d'abord
  **relativement au fichier qui importe**, puis, à défaut, relativement
  à la **racine du projet**.
- `import std.text` charge le module `text` de la **bibliothèque
  standard**, embarquée dans le compilateur : il n'y a aucun fichier à
  fournir.
- L'**alias** du module est son **dernier segment** : `std.text`
  s'utilise sous l'alias `text`, `a.b.c` sous l'alias `c`. Il n'y a pas
  de syntaxe de renommage : l'alias est déterminé par le chemin.
- Les noms étrangers s'écrivent toujours **qualifiés** par l'alias :
  `util.somme(p)`, `text.repeat("ab", 3)`. Il n'existe pas d'import
  « sauvage » qui déverserait les noms d'un module dans le vôtre.
- Importer deux fois le même module est admis et sans effet.

:::piege Un `import` mal placé : TOM-PARSE-010
Les imports forment le préambule du fichier. Un `import` après une
déclaration est refusé dès l'analyse :

```tomerr
def f() -> Int:
    return 1

import std.text

def main() -> Int:
    return f()
```
```diag
TOM-PARSE-010
```
:::

Deux autres refus fréquents, à connaître :

```tomerr
import inexistant

def main() -> Int:
    return 0
```
```diag
TOM-NAME-007
```

Le module `inexistant` n'existe ni près du fichier ni à la racine du
projet : TOM-NAME-007, « module introuvable ». Et si deux imports
donnent le même alias, c'est TOM-NAME-009.

### 12.1.3 `pub` : ce qui se voit, ce qui ne se voit pas

Par défaut, un nom déclaré dans un module est **privé** : visible dans
son seul fichier. Le mot-clé `pub`, placé devant la déclaration, le
rend accessible aux modules qui importent :

```tom
pub struct Point:
    x: Int
    y: Int

pub def somme(p: Point) -> Int:
    return p.x + p.y

def code_interne() -> Int:
    return 7
```

- Un type `pub` expose son constructeur, ses champs et ses variants :
  la visibilité d'un type est tout ou rien.
- Une fonction ou un type non `pub` est **invisible** de l'extérieur,
  y compris pour les messages d'erreur : c'est un outil d'encapsulation
  au niveau du module, pas de la classe — TOM n'a pas de classes.
- `main` n'est jamais importé : la fonction `main` doit se trouver
  dans le fichier d'entrée du programme.

:::piege Accéder à un nom non public : TOM-NAME-006
```tom fichier=atelier.tom
pub def taille() -> Int:
    return 3

def secret() -> Int:
    return 42
```

```tomerr
import atelier

def main() -> Int:
    return atelier.secret()
```
```diag
TOM-NAME-006
```

« `atelier.secret` n'est pas public » ; l'aide suggère de déclarer le
nom avec `pub` dans son module. La correction est donc dans le module
détenteur du nom, pas chez l'appelant : c'est le détenteur qui décide
de son exposition.
:::

### 12.1.4 Identité des types et cycles

Un type utilisateur est identifié par le couple **(module, nom)** :
deux modules peuvent déclarer chacun leur `Point` sans collision ;
dans les messages, un type étranger s'écrit `module.Nom`, par exemple
`util.Point`.

En revanche, les **cycles d'imports sont interdits** : si `c` importe
`d` et `d` importe `c`, le chargement tourne en rond et TOM refuse.

:::piege Cycle d'imports : TOM-NAME-008
```tom fichier=c.tom
import d

pub def fc() -> Int:
    return 1
```

```tom fichier=d.tom
import c

pub def fd() -> Int:
    return 2
```

```tomerr
import c

def main() -> Int:
    return c.fc()
```
```diag
TOM-NAME-008
```

« Cycle d'imports : `c` est déjà en cours de chargement. » Le graphe
des modules d'un programme TOM est donc toujours un graphe orienté
**sans cycle** : il existe un ordre de chargement, des feuilles vers
l'entrée. Quand un cycle apparaît, la correction habituelle est
d'extraire la partie commune dans un troisième module, importé par les
deux autres.
:::

## 12.2 Le projet : `tom.toml` et `tomc test`

### 12.2.1 Décrire un projet

Un répertoire de projet peut contenir un fichier `tom.toml` qui le
décrit par trois champs, tous des chaînes :

```text
name = "mesures"
version = "0.1.0"
entry = "main.tom"
```

`name` nomme le projet, `version` est sa version, `entry` désigne le
fichier d'entrée — celui qui contient `main`. Le fichier est
**facultatif** pour compiler un programme isolé ; il devient le point
d'ancrage des outils de projet. Un `tom.toml` mal formé est refusé par
TOM-BUILD-003.

### 12.2.2 `tomc test` : tester le projet

La commande `tomc test`, lancée à la racine du projet, découvre les
fichiers de test dans le sous-répertoire `tests/` et exécute toutes
les fonctions dont le nom commence par `test_` :

- les fichiers de test sont des modules TOM ordinaires, placés dans
  `tests/*.tom` ;
- une fonction de test est déclarée `pub def test_…()` : sans
  paramètre, rendant `Unit` (le succès est l'absence d'erreur — les
  vérifications passent par `assert`) ou `Bool` (vrai = succès) ;
- chaque test est rapporté par une ligne `PASS <fichier>::<fonction>`
  ou `FAIL`, et la commande se termine par un bilan
  `tests : N PASS, M FAIL`.

Montons le projet complet : un module `util` sous test, un fichier
d'entrée, le `tom.toml`, et un fichier de tests.

```tom fichier=tom.toml
name = "mesures"
version = "0.1.0"
entry = "main.tom"
```

```tom fichier=util.tom
pub def double(n: Int) -> Int:
    return n * 2

pub def carre(n: Int) -> Int:
    return n * n
```

```tom fichier=tests/tests_util.tom
import util

pub def test_double():
    assert(util.double(21) == 42, "double de 21")
    assert(util.double(-3) == -6, "double de -3")

pub def test_carre():
    assert(util.carre(5) == 25, "carre de 5")
```

```tomrun
import util

def main() -> Int:
    let _r = stdout_write(concat(to_string(util.double(21)), "\n"))
    return 0
```
```sortie
42
```

```cli tomc test
```
```sortie
PASS tests_util::test_double
PASS tests_util::test_carre
tests : 2 PASS, 0 FAIL
```

@figure: tests-projet | Le projet « mesures » sous `tomc test` : le module util.tom, ses tests dans tests/tests_util.tom et le bilan 2 PASS, 0 FAIL.

La [[fig:tests-projet]] montre cette exécution : les tests vivent
**hors** du code livré, dans leur propre répertoire, et exercent les
modules par leurs seuls noms publics — un test ne peut pas tricher
avec l'interne d'un module, ce qui en fait une véritable vérification
de l'interface publiée. C'est aussi l'endroit naturel où ranger les
vérifications de lois du chapitre 11, ou les perft et exemples des
chapitres précédents devenus des régressions à surveiller.

## 12.3 Visite guidée de la bibliothèque standard

La bibliothèque standard compte sept modules, écrits en TOM et
embarqués dans le compilateur : `std.text`, `std.collections`,
`std.io` et `std.time` depuis le jalon 0.5, et — depuis la version
1.4 — `std.json`, `std.path` et `std.fs`. Voici la visite complète,
exemples exécutés à l'appui. Tout ce qui n'est ni dans ces modules ni
dans le prélude n'existe pas : pas de réseau, pas de collections
associatives.

### 12.3.1 `std.text` : les chaînes

Outre le trait `Affichable` et `vers_chaine` (chapitre 10), `std.text`
fournit les opérations de chaînes qui ne sont pas dans le prélude.
Rappel du modèle : une chaîne est une suite d'**octets UTF-8**, et ces
fonctions travaillent au niveau octet.

```tomrun
import std.text

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    ecrire(concat("repete=", concat(text.repeat("ab", 3), "\n")))
    ecrire(concat("maj=", concat(text.to_upper_ascii("bonjour"), "\n")))
    ecrire(concat("min=", concat(text.to_lower_ascii("ToM"), "\n")))
    ecrire(concat("tranche=", concat(text.slice("bonjour", 2, 3), "\n")))
    ecrire(concat("prefixe=", concat(bool_to_string(text.starts_with("bonjour", "bon")), "\n")))
    ecrire(concat("nettoye=[", concat(text.trim_ascii("  salut  "), "]\n")))
    ecrire(concat("vide=", concat(bool_to_string(text.is_empty("")), "\n")))
    return 0
```
```sortie
repete=ababab
maj=BONJOUR
min=tom
tranche=njo
prefixe=true
nettoye=[salut]
vide=true
```

Les signatures et les comportements à retenir :

- `repeat(s, n)` : `s` répété `n` fois ; `n <= 0` rend la chaîne vide.
- `is_empty(s)` : vrai si `byte_len(s) == 0`.
- `slice(s, debut, longueur)` : la sous-chaîne d'octets
  `[debut, debut + longueur)`, bornes **ramenées** dans la chaîne (un
  début négatif vaut 0). Si la coupe traverse un caractère UTF-8
  multi-octets, ses octets sont omis : jamais de chaîne invalide. Ici,
  `slice("bonjour", 2, 3)` extrait les octets 2, 3, 4 : `njo`.
- `starts_with(s, prefixe)` : comparaison octet par octet.
- `trim_ascii(s)` : retire en tête et en queue les espacements ASCII
  (espace, tabulation, LF, CR) — pas les espaces Unicode exotiques.
- `to_upper_ascii` / `to_lower_ascii` : `a-z` ↔ `A-Z` ; tout le reste,
  y compris les octets ≥ 0x80 des accentués, est inchangé : ce sont des
  fonctions **ASCII**, comme leur nom l'annonce.

### 12.3.2 `std.collections` : les tableaux

Le prélude donne `map_array`, `filter_array`, `flat_map_array` ;
`std.collections` complète avec les opérations de parcours et de
combinaison. La pièce centrale est `fold`, la **réduction** : on
combine les éléments un à un dans un accumulateur.

```tomrun
import std.collections

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let a = [3, 1, 4, 1, 5]
    let somme = collections.fold[Int, Int](a, 0, (acc, x) => acc + x)
    ecrire(concat("somme=", concat(to_string(somme), "\n")))
    match collections.find[Int](a, x => x > 3):
        Some(v):
            ecrire(concat("trouve=", concat(to_string(v), "\n")))
        None:
            ecrire("rien\n")
    ecrire(concat("uns=", concat(to_string(collections.count_if[Int](a, x => x == 1)), "\n")))
    let inv = collections.reverse[Int](a)
    ecrire(concat("inverse0=", concat(to_string(inv[0]), "\n")))
    let deux = collections.concat_arrays[Int]([1, 2], [3])
    ecrire(concat("concat-len=", concat(to_string(array_len[Int](deux)), "\n")))
    let tranche = collections.slice_array[Int](a, 1, 2)
    ecrire(concat("tranche=", concat(to_string(tranche[0]), concat("/", concat(to_string(tranche[1]), "\n")))))
    return 0
```
```sortie
somme=14
trouve=4
uns=2
inverse0=5
concat-len=3
tranche=1/4
```

Signatures (toutes génériques, crochets obligatoires) :

- `fold[T, U](a, init, f)` : `f(...f(f(init, a[0]), a[1])...)`, de
  gauche à droite. L'accumulateur peut être d'un autre type que les
  éléments — sommer des longueurs de chaînes dans un `Int`, par
  exemple. La capture d'une variable environnante dans la lambda d'un
  `fold` est le motif de l'exemple de la section 12.4.
- `find[T](a, pred)` : le **premier** élément satisfaisant le prédicat,
  ou `None` — d'où le `match`.
- `count_if[T](a, pred)` : le nombre d'éléments satisfaisant le
  prédicat.
- `reverse[T](a)` : un **nouveau** tableau inversé ; `a` est inchangé.
- `concat_arrays[T](a, b)` : un nouveau tableau, éléments de `a` puis
  de `b`.
- `slice_array[T](a, debut, longueur)` : sous-tableau, bornes ramenées
  comme `slice` de `std.text`.

### 12.3.3 `std.io` : les fichiers

`std.io` enveloppe les primitives de fichiers du prélude sous des noms
réguliers. Toutes rendent un `Result` : un fichier peut toujours être
absent, illisible, ou le disque plein — TOM n'a pas d'exceptions, donc
l'échec fait partie du type.

```tomrun
import std.io

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    match io.write_text("note.txt", "bonjour TOM"):
        Ok(_):
            ecrire("ecrit\n")
        Err(_):
            ecrire("erreur ecriture\n")
    match io.read_text("note.txt"):
        Ok(contenu):
            ecrire(concat("relu=", concat(contenu, "\n")))
        Err(_):
            ecrire("erreur lecture\n")
    match io.read_bytes("note.txt"):
        Ok(bs):
            ecrire(concat("octets=", concat(to_string(array_len[UInt](bs)), "\n")))
        Err(_):
            ecrire("erreur octets\n")
    return 0
```
```sortie
ecrit
relu=bonjour TOM
octets=11
```

- `read_text(chemin) -> Result[String, IoError]` : lit tout le fichier
  et valide l'UTF-8 (contenu non UTF-8 : `Err`).
- `write_text(chemin, contenu) -> Result[Unit, IoError]` : crée ou
  tronque le fichier, écrit la chaîne telle quelle.
- `read_bytes(chemin) -> Result[Array[UInt], IoError]` et
  `write_bytes(chemin, octets)` : les variantes brutes, sans validation
  UTF-8, pour les formats binaires.

### 12.3.4 `std.time` : instants et durées

`std.time` repose sur l'horloge **monotone** du système (la primitive
`monotonic_ns` du prélude) : elle ne donne pas l'heure civile, elle
mesure des écarts, et ne recule jamais. Ses deux types sont des
`struct` à un champ :

- `Instant` : un point de l'horloge, champ `ns: Int` (nanosecondes
  depuis une origine arbitraire) ;
- `Duration` : un écart, champ `ns: Int`.

```tomrun
import std.time

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let d = time.between(time.Instant(1_000_000), time.Instant(4_500_000))
    ecrire(concat("duree-ms=", concat(to_string(time.duration_ms(d)), "\n")))
    let somme = time.add(time.Duration(1_000), time.Duration(2_500))
    ecrire(concat("somme-ns=", concat(to_string(time.duration_ns(somme)), "\n")))
    let diff = time.sub(time.Duration(5_000), time.Duration(1_500))
    ecrire(concat("diff-ns=", concat(to_string(time.duration_ns(diff)), "\n")))
    let debut = time.now()
    let ecoule = time.elapsed_since(debut)
    ecrire(concat("ecoule>=0: ", concat(bool_to_string(time.duration_ns(ecoule) >= 0), "\n")))
    return 0
```
```sortie
duree-ms=3
somme-ns=3500
diff-ns=3500
ecoule>=0: true
```

- `now()` : l'instant présent de l'horloge monotone.
- `elapsed_since(i)` : la durée entre `i` et maintenant (négative si
  `i` est « dans le futur » de l'horloge).
- `between(a, b)` : `b - a` en nanosecondes — ici 3 500 000 ns, soit
  3 ms une fois tronqué par `duration_ms`.
- `duration_ms(d)` : les nanosecondes divisées par 1 000 000, tronquées
  vers zéro ; `duration_ns(d)` rend le champ brut.
- `add` / `sub` : somme et différence de durées, avec l'arithmétique
  vérifiée de TOM (un dépassement serait TOM-RUN-001).

Notez la discipline de l'exemple : la seule propriété affichée sur
`now()` est déterministe (`ecoule >= 0`). Un programme qui afficherait
une durée mesurée réelle produirait une sortie non reproductible — à
éviter dans les tests comme dans les livres.

**L'horloge murale (1.5).** Depuis la 1.5, `std.time` connaît aussi
l'heure civile, par un type *distinct* : `WallTime` (nanosecondes
depuis l'époque Unix, primitive `realtime_ns`), à ne pas confondre
avec `Instant` — le typeur refuse de les mélanger, et c'est
volontaire : une durée entre deux heures civiles n'a pas le sens
d'une durée monotone (l'horloge murale peut reculer, par exemple à
une correction NTP). `wall_now()` lit l'horloge murale ; la
conversion en date est assurée, en TOM pur, par `to_civil` et
`from_civil` (le type `Civil` porte année, mois, jour, heure,
minute, seconde, nanosecondes), et le formatage par `format_iso`
(ISO 8601) et `format_duration` :

```tomrun
import std.time

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let w = time.from_civil(time.Civil(2000, 2, 29, 12, 30, 45, 0))
    ecrire(concat(time.format_iso(w), "\n"))
    let veille = time.from_civil(time.Civil(1900, 2, 28, 0, 0, 0, 0))
    let lendemain = time.WallTime(time.wall_ns(veille) + 86400000000000)
    ecrire(concat(time.format_iso(lendemain), "\n"))
    ecrire(concat(time.format_duration(time.Duration(90061000000000)), "\n"))
    ecrire(concat(time.format_duration(time.Duration(1500000000)), "\n"))
    return 0
```
```sortie
2000-02-29T12:30:45Z
1900-03-01T00:00:00Z
1d 1h 1m 1s
1.500s
```

L'exemple est un piège à calendrier : 2000 *est* bissextile (le
29 février existe), 1900 ne l'est *pas* (année siècle non divisible
par 400) — le lendemain du 28 février 1900 est le 1er mars. Deux
limites à retenir : tout est en **UTC** (les fuseaux horaires sont
hors périmètre, assumé), et le domaine représentable est borné par
les nanosecondes d'un `Int` — environ les années 1677 à 2262.

### 12.3.5 `std.json` : analyser et produire du JSON

La version 1.4 ajoute le format d'échange le plus répandu. Le type
central est un `enum` ordinaire du langage — rien de magique :

```text
pub enum JsonValue:
    Null
    Boolean(Bool)
    Integer(Int)
    Floating(Float)
    Text(String)
    List(Array[JsonValue])
    Object(Array[JsonEntry])

pub struct JsonEntry:
    key: String
    value: JsonValue

pub struct JsonError:
    offset: Int
    message: String
```

Retenez les trois choix de représentation, arrêtés par la décision
OD-098 :

- **Un objet est une liste ordonnée de paires.** Pas une table
  associative : le type `Map` de TOM n'a volontairement aucune
  opération d'accès (chapitre 9), et une table ne préserverait ni
  l'ordre du texte source ni les clés dupliquées. Un objet JSON est
  donc un `Array[JsonEntry]`, dans l'ordre du texte ; `stringify`
  réémet les paires dans cet ordre, et l'aller-retour est fidèle.
  Le prix, assumé et documenté : `get` et `has` cherchent la
  **première** occurrence de la clé, par un parcours **linéaire**.
- **Deux variants pour les nombres.** Un littéral entier qui tient
  dans `Int` devient `Integer`, exact ; un littéral avec fraction ou
  exposant devient `Floating`. Confondre les deux perdrait
  silencieusement la précision des grands entiers au-delà de 2^53.
  Un littéral entier hors plage de `Int` devient `Floating` par
  conversion — approximation documentée, jamais un échec ; une
  magnitude qui dépasse `Float` est, elle, une erreur de parse.
- **Les erreurs sont des valeurs positionnées.** `parse` rend un
  `Result[JsonValue, JsonError]`, où `JsonError` est un `struct`
  portant `offset` (l'indice d'octet où l'erreur est détectée) et
  `message` (un texte français stable par catégorie). Aucune entrée
  malformée ne provoque de crash : grammaire stricte (RFC 8259),
  profondeur d'imbrication bornée à 128 niveaux, surrégats isolés
  refusés, tout contenu après la valeur de tête refusé.

```tomrun
import std.json

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let texte = "{\"nom\": \"tom\", \"version\": 2, \"ratio\": 2.5}"
    match json.parse(texte):
        Ok(v):
            ecrire(concat("compact=", concat(json.stringify(v), "\n")))
            match json.get(v, "nom"):
                Some(n):
                    match json.as_string(n):
                        Some(s):
                            ecrire(concat("nom=", concat(s, "\n")))
                        None:
                            ecrire("nom illisible\n")
                None:
                    ecrire("nom absent\n")
            ecrire(concat("a-version=",
                concat(bool_to_string(json.has(v, "version")), "\n")))
        Err(e):
            ecrire(concat("erreur a l'octet ",
                concat(to_string(e.offset), "\n")))
    match json.parse("{\"a\": }"):
        Ok(_):
            ecrire("accepte a tort\n")
        Err(e):
            ecrire(concat("rejet=", concat(e.message, "\n")))
    match json.parse("2.0"):
        Ok(v):
            ecrire(concat("flottant=", concat(json.stringify(v), "\n")))
        Err(_):
            ecrire("rejet de 2.0\n")
    return 0
```
```sortie
compact={"nom":"tom","version":2,"ratio":2.5}
nom=tom
a-version=true
rejet=valeur attendue
flottant=2.0
```

Deux lignes méritent un commentaire. `rejet=valeur attendue` : le
message est celui de la catégorie d'erreur, stable — un programme
peut le comparer, même si c'est l'`offset` qui sert d'habitude au
diagnostic fin. Et `flottant=2.0` : `float_to_string(2.0)` rend
`"2"`, qui serait relu comme un `Integer` ; `stringify` ajoute donc
`.0` aux `Floating` dont la représentation n'a ni point ni exposant.
C'est le correctif d'aller-retour de la 1.4 : pour toute valeur `v`
produite par `parse`, `parse(stringify(v)) == v`, sans exception
pour les flottants entiers.

Les autres fonctions du module :

- `pretty(v)` : la même valeur, indentée de deux espaces par niveau,
  une paire par ligne sous la forme `"cle" : valeur` ; les conteneurs
  vides sont émis `{}` et `[]`, sans retour à la ligne final.
- `as_int(v)` : `Integer` toujours ; `Floating` seulement s'il est
  exactement entier et dans la plage de `Int` ; sinon `None`.
- `as_float(v)` : `Integer` converti, `Floating` tel quel.
- `as_string(v)` / `as_bool(v)` : `Text` / `Boolean` seulement.
- `stringify` émet un `Floating` non fini (NaN, infinis —
  constructibles à la main, jamais produits par `parse`) sous la
  forme `null` : JSON n'a pas de littéral pour ces valeurs.

Toutes les fonctions de `std.json` sont **pures** : analyser un texte
ne touche pas le monde extérieur, et le typechecker le vérifie.

### 12.3.6 `std.path` : les chemins, sans toucher le disque

`std.path` manipule les chemins **lexicalement** : aucune de ses six
fonctions n'accède au système de fichiers — ce sont des fonctions
pures sur les chaînes, et l'on peut normaliser le chemin d'un fichier
qui n'existe pas. La sémantique est celle de POSIX : le séparateur
est `/`, et le caractère `\` est un caractère ordinaire, comme un
autre. La sémantique Windows n'est **pas promise** : la plateforme de
référence de TOM est Linux, et promettre ce qui n'a jamais été testé
serait malhonnête.

```tomrun
import std.path

def ecrire(s: String):
    let _r = stdout_write(s)

def ligne(etiquette: String, valeur: String):
    ecrire(concat(etiquette, concat(valeur, "\n")))

def main() -> Int:
    ligne("join=", path.join("a/b", "c.txt"))
    ligne("join-abs=", path.join("a/b", "/c.txt"))
    ligne("norm=", path.normalize("a//b/./c"))
    ligne("norm2=", path.normalize("a/b/../c"))
    ligne("norm3=", path.normalize("/../a"))
    ligne("norm4=", path.normalize("../a"))
    ligne("norm5=", path.normalize(""))
    ligne("fichier=", path.filename("a/b/c.txt"))
    ligne("dossier=", path.dirname("a/b/c.txt"))
    ligne("racine=", path.dirname("/c.txt"))
    ligne("ext=", path.extension("archive.tar.gz"))
    ligne("tige=", path.stem("archive.tar.gz"))
    ligne("cache=", path.extension(".bashrc"))
    return 0
```
```sortie
join=a/b/c.txt
join-abs=/c.txt
norm=a/b/c
norm2=a/c
norm3=/a
norm4=../a
norm5=.
fichier=c.txt
dossier=a/b
racine=/
ext=gz
tige=archive.tar
cache=
```

Lisez la table comme la spécification du module — ce sont les
exemples mêmes de `spec/stdlib-api.toml` :

- `join(a, b)` : si `b` est absolu, il gagne ; sinon les deux
  morceaux sont joints par un seul `/`.
- `normalize(p)` : les composants vides (slashs répétés) et `.`
  disparaissent ; `..` élimine le composant précédent — sauf en tête
  d'un chemin relatif, où il est conservé (on ne sait pas ce qu'il y
  a au-dessus), et à la racine d'un chemin absolu, où il s'élimine.
  Un chemin relatif qui se réduit à rien donne `.`.
- `filename(p)` / `dirname(p)` : le dernier composant, et tout ce
  qui le précède ; les slashs finaux sont ignorés.
- `extension(p)` : le texte après le dernier point du nom, sans le
  point ; vide si le point est absent, premier (fichier caché :
  `.bashrc` n'a pas d'extension) ou dernier.
- `stem(p)` : le nom privé de son extension — `archive.tar.gz`
  donne `archive.tar`, on ne retire que la dernière extension.

### 12.3.7 `std.fs` : le système de fichiers

Là où `std.path` calcule, `std.fs` **agit** : ses dix fonctions sont
impures, enveloppes TOM des primitives du prélude (le contenu des
fichiers depuis 0.5, l'existence et les répertoires depuis 1.4).

```tomrun
import std.fs

def ecrire(s: String):
    let _r = stdout_write(s)

def bilan(etiquette: String, r: Result[Unit, IoError]):
    match r:
        Ok(_):
            ecrire(concat(etiquette, "Ok\n"))
        Err(_):
            ecrire(concat(etiquette, "Err\n"))

def main() -> Int:
    bilan("cree=", fs.make_dir("dossier"))
    bilan("fichier=", fs.write_text("dossier/b.txt", "b"))
    bilan("fichier=", fs.write_text("dossier/a.txt", "a"))
    ecrire(concat("est-dossier=",
        concat(bool_to_string(fs.is_dir("dossier")), "\n")))
    match fs.read_dir("dossier"):
        Ok(noms):
            let mut i = 0
            while i < array_len[String](noms):
                ecrire(concat("entree=", concat(noms[i], "\n")))
                i = i + 1
        Err(_):
            ecrire("lecture impossible\n")
    bilan("supprime=", fs.delete_file("dossier/a.txt"))
    bilan("supprime=", fs.delete_file("dossier/b.txt"))
    bilan("supprime-dossier=", fs.delete_dir("dossier"))
    ecrire(concat("reste=",
        concat(bool_to_string(fs.exists("dossier")), "\n")))
    return 0
```
```sortie
cree=Ok
fichier=Ok
fichier=Ok
est-dossier=true
entree=a.txt
entree=b.txt
supprime=Ok
supprime=Ok
supprime-dossier=Ok
reste=false
```

Les dix fonctions : `exists`, `is_dir` (des `Bool`, jamais
d'erreur), `read_text`, `write_text`, `read_bytes`, `write_bytes`
(le contenu) et `read_dir`, `make_dir`, `delete_file`, `delete_dir`
(les répertoires). Trois remarques :

- **Le rapport avec `std.io`.** Les quatre fonctions de contenu ont
  exactement les mêmes sémantiques que celles de `std.io` — ce sont
  les mêmes primitives du prélude en dessous. `std.io` (0.5) reste
  inchangé pour les programmes existants ; `std.fs` est le module
  complet du système de fichiers, celui des nouveaux programmes.
- **`read_dir` est trié.** Les noms reviennent par ordre d'octets
  croissant — `a.txt` avant `b.txt` bien que créé après — pour que
  le résultat soit déterministe et identique sur les deux backends.
  Ce n'est pas l'ordre du système de fichiers, et il ne faut pas y
  lire un âge ou une importance.
- **Les limites sont dans les types.** `make_dir` crée **un seul
  niveau** : parent absent, `Err`. `delete_dir` ne supprime qu'un
  répertoire **vide**. Et `exists` rend `false` aussi bien pour un
  chemin absent que pour un accès refusé : les deux cas sont
  indistinguables, c'est documenté, pas caché.

:::piege La règle de nommage du point 9 : une leçon du langage
Pourquoi `read_dir`, `make_dir`, `delete_file`, `delete_dir` — et
pas les noms des primitives `list_dir`, `create_dir`, `remove_file`,
`remove_dir`, qui semblaient tout désignés ? Parce que la première
version du module les portait, et qu'elle bouclait à l'infini. En
TOM, une fonction de module **masque** la fonction du prélude de même
nom dans tout le module (c'est l'avertissement TOM-NAME-003) : le
corps de `list_dir`, censé appeler la primitive `list_dir`,
s'appelait donc **lui-même**. Et TOM n'offre aucune syntaxe pour
qualifier le prélude et échapper au masquage. Deux issues : une règle
spéciale du resolver pour ce seul cas — un changement de langage,
avec son risque de régression et son cas particulier à apprendre —
ou des noms d'enveloppes distincts, comme `std.io` l'avait déjà fait
en 0.5 (`read_text` enveloppe `read_file_text`). La 1.4 a choisi la
seconde, et l'a consignée comme le point 9 de la décision OD-098.
Leçon générale : quand un langage refuse un contournement, la
réponse est souvent dans ses conventions, pas dans une exception.
:::

### 12.3.8 `std.math` : les mathématiques usuelles (1.5)

Le prélude portait déjà `sqrt`, `sin`, `cos`, `log`, `pow` (et
`abs`, `min`, `max` sur les entiers). La 1.5 complète le socle par
onze primitives libm — `exp`, `tan`, `asin`, `acos`, `atan`,
`atan2`, `hypot`, `floor`, `ceil`, `trunc`, `round` — qui sont des
*primitives* et non des fonctions TOM pour une raison précise :
elles doivent respecter IEEE-754 sur tout leur domaine. `floor`
rend un `Float`, y compris pour les infinis et NaN, là où
`float_to_int` lève TOM-RUN-009 hors plage ; `exp` calculé par
`pow(e(), x)` subirait un double arrondi. Le module `std.math`,
lui, est écrit en TOM et regroupe ce qui se dérive proprement :

```tomrun
import std.math

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    ecrire(concat(float_to_string(floor(2.7)), "\n"))
    ecrire(concat(float_to_string(round(-2.5)), "\n"))
    ecrire(concat(float_to_string(math.log10(1000.0)), "\n"))
    ecrire(concat(to_string(math.gcd(48, 36)), "\n"))
    ecrire(concat(to_string(math.lcm(4, 6)), "\n"))
    ecrire(concat(bool_to_string(math.is_nan(0.0 / 0.0)), "\n"))
    ecrire(concat(float_to_string(math.clamp(-3.0, 0.0, 10.0)), "\n"))
    return 0
```
```sortie
2
-3
2.9999999999999996
12
12
true
0
```

Trois leçons dans cette sortie. `round` arrondit les demis *en
s'éloignant de zéro* (−2.5 → −3) : c'est le choix documenté de la
libm, pas celui de l'arrondi bancaire. `log10(1000.0)` vaut
2.9999999999999996 et non 3 : `log10` et `log2` sont *dérivés* de
`log` en TOM (un `log` correctement arrondi, puis une division) —
la perte est bornée à quelques ulp et **documentée au catalogue**,
plutôt que cachée. Enfin `pi()`, `e()`, `tau()` sont des
*fonctions* : TOM n'a pas de constantes de module, et la visite de
`std.math` le rappelle — avec `abs_float`, `min_float`/`max_float`
(NaN propagé), `to_radians`/`to_degrees`, `is_inf`, `is_finite`,
et côté entiers `gcd`/`lcm` (signes ignorés, `gcd(0, 0) = 0`,
débordement en TOM-RUN-001, jamais silencieux).

### 12.3.9 `std.encoding` : hexadécimal et base64 (1.5)

`std.encoding`, écrit en TOM pur, convertit des octets —
`Array[UInt]`, la représentation de `read_file` — en texte et retour :
`hex_encode`/`hex_decode`, `base64_encode`/`base64_decode`
(RFC 4648, alphabet standard, avec padding), plus les enveloppes
`*_string` pour les chaînes. Le décodage suit la discipline des
erreurs *en valeur* rencontrée chez `std.json` : toute entrée
invalide rend `None`, jamais un crash.

```tomrun
import std.encoding

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    ecrire(concat(encoding.hex_encode_string("é"), "\n"))
    ecrire(concat(encoding.base64_encode_string("é"), "\n"))
    ecrire(concat(encoding.base64_encode_string("TOM"), "\n"))
    match encoding.hex_decode_string("zz"):
        Some(_):
            ecrire("some\n")
        None:
            ecrire("none\n")
    match encoding.base64_decode_string("VE9N"):
        Some(s):
            ecrire(concat(s, "\n"))
        None:
            ecrire("none\n")
    return 0
```
```sortie
c3a9
w6k=
VE9N
none
TOM
```

Le « é » rappelle que ces fonctions travaillent sur les **octets
UTF-8** de la chaîne : deux octets (`c3 a9`), d'où `w6k=` en
base64. L'aller-retour `decode(encode(x)) == x` est une propriété
vérifiée par le corpus du module, y compris sur la chaîne vide et
sur les 256 valeurs d'octet.

*Et ce qui n'y est pas.* Trois modules envisagés en 1.5 ont été
**reportés** par décision motivée (OD-100) : `std.regex` (un moteur
d'expressions régulières se conçoit — syntaxe des motifs,
garanties de complexité —, il ne s'improvise pas en enveloppe),
`std.process` (surface impure non spécifiée : modèle d'exécution,
capture des flux), `std.env` (aucune primitive d'environnement, et
un modèle d'accès à trancher). Les nommer ici, avec leur raison,
fait partie de la visite : une bibliothèque standard honnête dit
aussi ce qu'elle ne contient pas encore, et pourquoi.

## 12.4 Écrire son propre module
Assemblons tout : un module `util` qui déclare un type, ses fonctions,
une implémentation d'`Affichable` (licite : ce module possède le type)
et une fonction privée ; et un programme principal qui consomme deux
modules locaux et la bibliothèque standard. C'est, en réduction,
l'exemple `examples/modules/` du kit de développement.

```tom fichier=util.tom
import std.text

pub struct Point:
    x: Int
    y: Int

pub def somme(p: Point) -> Int:
    return p.x + p.y

pub def deplace(p: Point, dx: Int, dy: Int) -> Point:
    return Point(p.x + dx, p.y + dy)

def code_interne() -> Int:
    return 7

impl text.Affichable for Point:
    pure def affiche(p: Point) -> String:
        return concat("(", concat(to_string(p.x), concat(", ", concat(to_string(p.y), ")"))))
```

Le programme principal qui consomme ce module :

```tomrun
import util
import std.text
import std.collections

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let facteur = 3
    let nombres = [1, 2, 3, 4]
    let total = collections.fold[Int, Int](nombres, 0, (acc, x) => acc + x * facteur)
    ecrire(concat("total=", concat(text.vers_chaine[Int](total), "\n")))
    let p = util.deplace(util.Point(3, 4), 1, -1)
    ecrire(concat("point=", concat(text.vers_chaine[util.Point](p), "\n")))
    ecrire(concat("somme=", concat(to_string(util.somme(p)), "\n")))
    return 0
```
```sortie
total=30
point=(4, 3)
somme=7
```

Relisez le programme en suivant les règles du chapitre :

- `util.Point(3, 4)` : le constructeur du type public de `util`,
  qualifié par l'alias. Dans `vers_chaine[util.Point]`, l'argument de
  type est lui-même un nom qualifié.
- La lambda du `fold`, `(acc, x) => acc + x * facteur`, **capture**
  `facteur` (chapitre 11) : le module consommateur compose librement
  bibliothèque standard et fermetures.
- `code_interne` est invisible depuis `main` : l'essayer serait
  TOM-NAME-006.
- L'`impl text.Affichable for Point` vit dans `util`, module du type :
  la règle de l'orphelin (chapitre 10) est respectée, et
  `vers_chaine[util.Point]` fonctionne sans que `std.text` ait jamais
  entendu parler de `Point`.

:::idee Découper en modules : la méthode
Un bon module TOM regroupe **un sujet** (un type et ses opérations, un
format, un algorithme), publie **le minimum** (tout ce qui peut rester
sans `pub` reste sans `pub`), et n'importe que ce qu'il utilise. Le
graphe des modules, sans cycle, se lit alors comme un plan : les
feuilles ne dépendent de rien, l'entrée dépend de tout.
:::

## 12.5 L'outillage du projet : `tomc fmt`

Dernier outil du chapitre, le formateur. `tomc fmt fichier.tom`
**réécrit le fichier en place** dans le style canonique du langage —
indentation de quatre espaces, espaces autour des opérateurs — et
n'affiche rien. Aucune option de style : le format est celui du
langage, décidé une fois.

Un extrait avant formatage :

```text
def main() -> Int:
    let x=1+2
    return x
```

Après `tomc fmt`, le même fichier devient :

```text
def main() -> Int:
    let x = 1 + 2
    return x
```

@figure: fmt | Un fichier TOM avant et après `tomc fmt` : le formateur réécrit le fichier en place, dans le style canonique du langage.

La [[fig:fmt]] montre l'opération réelle sur ce fichier. Retenez le
principe qui vaut pour tout l'outillage TOM — `check`, `build`,
`run`, `test`, `fmt`, `ir`, `explain` : chaque commande fait une
chose, avec des diagnostics stables et documentés.

:::parallele Python : packages, `__init__` et importations
Python organise le code en modules (un fichier `.py`) et en
*packages* (un répertoire, historiquement marqué par `__init__.py`) ;
`import a.b.c` ressemble beaucoup à TOM. Différences : en Python, tout
nom non préfixé par `_` est de fait accessible (le `_` est une
convention, pas un contrôle), là où `pub` de TOM est vérifié par le
compilateur ; les imports Python sont des exécutions — le module
importé *tourne* — là où l'import TOM est une simple mise à disposition
de déclarations ; et les cycles d'imports Python sont tolérés, avec
des effets parfois subtils, là où TOM les refuse net (TOM-NAME-008).
:::

:::parallele Haskell : modules et listes d'exportation
Haskell partage avec TOM l'idée « un fichier, un module », et sa
déclaration `module M (f, T(..)) where` joue le rôle de `pub` : seuls
les noms listés sont exportés. Haskell autorise en outre l'import
qualifié (`import qualified Data.Text as T`), l'import de noms choisis
et même l'import non qualifié — souplesse que TOM refuse au nom de la
lisibilité : chez TOM, un nom étranger porte **toujours** son alias,
et l'on sait d'un coup d'œil d'où vient chaque nom d'un programme.
:::

## Résumé

- **Un fichier = un module** ; `import a.b.c` charge `a/b/c.tom`
  (relatif au fichier, puis à la racine du projet) ; `import std.nom`
  charge la bibliothèque standard. L'**alias** est le dernier segment ;
  les noms étrangers sont toujours qualifiés. Imports en tête de
  fichier (TOM-PARSE-010), module introuvable (TOM-NAME-007), alias
  déjà pris (TOM-NAME-009).
- Seuls les noms **`pub`** sont visibles de l'extérieur
  (**TOM-NAME-006** sinon) ; un type `pub` expose constructeur, champs
  et variants. Un type est identifié par (module, nom). Les **cycles**
  d'imports sont refusés (**TOM-NAME-008**).
- Un projet se décrit par **`tom.toml`** (`name`, `version`, `entry`) ;
  **`tomc test`** exécute les `pub def test_…()` de `tests/*.tom` et
  rapporte PASS/FAIL par test.
- La bibliothèque standard : **`std.text`** (chaînes au niveau octet,
  trait `Affichable`), **`std.collections`** (`fold`, `find`,
  `count_if`, `reverse`, `concat_arrays`, `slice_array`), **`std.io`**
  (`read_text`, `write_text`, `read_bytes`, `write_bytes`, toutes en
  `Result`), **`std.time`** (`Instant`/`Duration` sur l'horloge
  monotone), et depuis la 1.4 **`std.json`** (`JsonValue` en liste
  ordonnée de paires, deux variants nombres, `JsonError` positionnée,
  `parse`/`stringify`/`pretty`/accesseurs, fonctions pures),
  **`std.path`** (chemins POSIX purement lexicaux : `join`,
  `normalize`, `filename`, `dirname`, `extension`, `stem`) et
  **`std.fs`** (le système de fichiers en dix fonctions impures ;
  enveloppes jamais nommées comme leurs primitives, OD-098 point 9) ;
  et depuis la 1.5 **`std.math`** (constantes en fonctions, `log10`/
  `log2` dérivés et documentés, `gcd`/`lcm`, classification des
  flottants — au-dessus des primitives libm du prélude étendu),
  **`std.encoding`** (hexadécimal et base64 RFC 4648 sur les octets,
  erreurs en valeur `None`) et **`std.time`** étendu (horloge murale
  `WallTime`, temps civil UTC, `format_iso`/`format_duration`).
  `std.regex`, `std.process` et `std.env` sont reportés par
  décision motivée (OD-100).
- `tomc fmt` réécrit un fichier en place dans le style canonique,
  sans option.

## Exercices

### Exercice 1 — Premier découpage
Reprenez un programme d'un chapitre précédent (par exemple la pile du
chapitre 9) et découpez-le en deux modules : `pile.tom` (le type et
ses opérations, avec le minimum de `pub`) et `main.tom` (l'entrée, qui
importe `pile`). Quels noms devez-vous publier, et lesquels peuvent
rester privés ?

### Exercice 2 — Diagnostiquer
Pour chaque situation, donnez le diagnostic et la correction : (a) un
programme appelle `atelier.secret()` où `secret` n'est pas `pub` ;
(b) `a.tom` importe `b.tom` qui importe `a.tom` ; (c) un `import`
placé après la première fonction du fichier ; (d) `import
std.texte` (avec un « e » final).

### Exercice 3 — Un projet testé
Créez un projet `chaines` avec un module `mots.tom` offrant une
fonction `compte_voyelles(s: String) -> Int` (voyelles ASCII) et un
fichier `tests/tests_mots.tom` de trois tests au moins, dont un sur la
chaîne vide. Faites passer `tomc test`, puis cassez volontairement la
fonction et observez le rapport FAIL.

### Exercice 4 — Visite de `std.collections`
Sans utiliser de boucle, écrivez un programme qui, sur le tableau
`[4, 8, 15, 16, 23, 42]`, calcule et affiche : le produit de tous les
éléments (par `fold`), le premier élément divisible par 7 (par
`find`), le nombre d'éléments pairs (par `count_if`), et le tableau
renversé suivi du tableau d'origine, pour prouver que `reverse` ne
modifie pas son argument.

### Exercice 5 — Journal en `std.io` et `std.time`
Écrivez un programme qui lit un fichier `journal.txt` (s'il existe),
y ajoute une ligne contenant la durée écoulée depuis un instant pris
au démarrage (en millisecondes, par `std.time`), et réécrit le
fichier. Traitez tous les `Result` par `match`. Quelle propriété de
l'horloge monotone rend la durée affichée toujours positive ou nulle ?

### Exercice 6 — Concevoir une bibliothèque
Esquissez (sur papier ou en TOM) une bibliothèque de trois modules
pour manipuler des fractions : `fraction.tom` (le type et
l'arithmétique), `fraction_io.tom` (lecture/écriture texte, en
s'appuyant sur `std.text` et `std.io`), et un programme d'exemple.
Dessinez le graphe d'imports, vérifiez qu'il est sans cycle, et
justifiez pour chaque module la liste de ses noms `pub`.

### Exercice 7 — Encodages et calendrier (1.5)
(a) Sans exécuter, prédisez la sortie de
`base64_encode_string("TO")` et de `hex_encode_string("TO")`,
puis vérifiez par un programme. (b) Un programme affiche
`format_iso(from_civil(Civil(2100, 2, 28, 23, 59, 59, 0)) + 1 s)`
(en ajoutant 1 000 000 000 ns) : quelle date affiche-t-il, et
pourquoi pas le 29 février ? (c) Pourquoi `log10(1000.0)` ne
vaut-il pas exactement 3 dans `std.math`, et où cette perte
est-elle documentée ?


---

<!-- Chapitre : 13-ffi-unsafe.md -->
# FFI et unsafe : sortir du monde sûr

## 13.1 Pourquoi sortir du monde sûr

Tout ce que nous avons écrit jusqu'ici vit dans le monde sûr de TOM :
chaque valeur a un type vérifié, chaque accès à un tableau est borné,
chaque erreur d'exécution est détectée et signalée par un diagnostic
`TOM-RUN-*` avec le code de sortie 101. Ce monde a un prix : il ne
contient que ce que le langage et sa bibliothèque standard savent
faire. Or un programme réel finit toujours par rencontrer l'extérieur :

- une bibliothèque C existante (mathématiques, compression, accès
  système) qu'il serait absurde de réécrire ;
- une fonction du système d'exploitation sans équivalent dans le
  prélude ni dans `std.*` ;
- un matériel ou un format dont le pilote est écrit en C.

La **FFI** (*foreign function interface*, interface de fonctions
étrangères) est le mécanisme par lequel un programme TOM appelle du
code C — et, depuis la 1.3, par lequel du code C appelle du code TOM.
Son histoire en deux temps dit son design. Le jalon 0.6 (décision
OD-079) a livré un **socle scalaire** volontairement étroit : seuls
les scalaires traversaient la frontière. Le chantier 1.3 (décision
OD-097, texte normatif `spec/ffi.md` du kit) l'a élargie en trois
niveaux, sans jamais déplacer la frontière hors du monde `unsafe` :

- **niveau A** : le type `Byte`, les types opaques, les structures
  `extern struct`, les tableaux et les chaînes en paramètres, le
  type `CString` ;
- **niveau B** : les **modes de propriété** des paramètres —
  emprunt (défaut), `mut`, `owned`, `out` — vérifiés statiquement
  par une matrice mode × type ;
- **niveau C** : les **callbacks** (des fonctions TOM appelables
  depuis C), les **exports** (`export def`), l'en-tête C généré
  (`--header`) et les bibliothèques partagées (`--shared`).

L'ensemble forme une **ABI versionnée** : la version majeure 1,
qu'expose le runtime par `tom_ffi_abi_version()` et que l'en-tête
généré fige par la macro `TOM_FFI_ABI_VERSION`. La plateforme de
référence de cette ABI est Linux x86-64 (System V) ; ailleurs, un
programme FFI peut compiler, mais aucun comportement n'est promis.
La validation de la 1.3 n'est pas restée théorique : un programme
TOM de la suite du kit pilote la vraie bibliothèque **zlib** du
système (`zlibVersion`, `crc32`, aller-retour gzip complet) par
des déclarations `extern` directes, sans aucune fonction C
d'appoint écrite pour l'occasion.

:::idee Le principe directeur
La FFI de TOM n'ouvre pas une brèche silencieuse dans le langage :
elle concentre tout ce qui est non sûr dans des endroits **déclarés,
localisés et visibles** — un module marqué `unsafe module`, des
déclarations `extern`, et des appels confinés dans des blocs
`unsafe:`. La 1.3 élargit ce qui peut traverser la frontière et
dans quel sens, mais pas *où* la frontière se déclare : tout le
reste du programme continue de bénéficier des vérifications
ordinaires, et chaque franchissement laisse une trace dans le
source.
:::

## 13.2 Déclarer un module non sûr : `unsafe module`

**Définition.** Un *module non sûr* est un fichier TOM dont la
première ligne significative est exactement :

```tom
unsafe module
```

Cette ligne est la condition préalable à toute déclaration FFI
dans le fichier : `extern def`, mais aussi, depuis la 1.3,
`extern type` et `extern struct` (§13.7 et §13.8). Elle se place
**en première ligne significative** — commentaires et lignes vides
peuvent la précéder —, avant les imports, et elle est unique. Le
compilateur la vérifie dès l'analyse syntaxique : mal placée, elle
produit le diagnostic `TOM-PARSE-011`.

:::piege `unsafe module` après un import
Le programme suivant place la déclaration après un `import` : c'est
trop tard, la passe d'analyse la refuse.

```tomerr
import std.text
unsafe module

def main() -> Int:
    return 0
```

```diag
TOM-PARSE-011
```

Le message réel précise la règle : la déclaration « n'est admise
qu'en première ligne significative du fichier, avant les imports, et
au plus une fois ». Retenez la conséquence pratique : la décision de rendre
un module non sûr se prend **avant** d'écrire la moindre ligne de
code, et elle saute aux yeux de quiconque ouvre le fichier.
:::

Symétriquement, déclarer un `extern` dans un module qui n'a pas été
déclaré non sûr est une erreur de typage, `TOM-TYPE-022` :

```tomerr
extern def c_double(x: Int) -> Int

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-022
```

L'aide associée au diagnostic propose les deux issues : ajouter la
ligne `unsafe module` en première ligne significative, ou retirer la
déclaration externe. Il n'existe pas de troisième voie : pas
d'`extern` discret, pas d'annotation par fonction. Le caractère non
sûr est une propriété du **module entier**, affichée en première
ligne significative.

:::remarque
Un module non sûr reste un module TOM ordinaire pour tout le reste :
il peut importer des modules, exporter des noms `pub`, contenir des
fonctions pures. La marque `unsafe module` ne change ni la syntaxe ni
la sémantique du langage dans le fichier ; elle autorise seulement
les constructions FFI, `extern def`, `extern type`,
`extern struct` et les blocs `unsafe:`, que nous décrivons
maintenant. (Les exports du §13.12 font exception à la règle
d'appartenance : un `export def` n'exige pas un module non sûr —
exporter n'expose le programme à aucun code C entrant.)
:::

## 13.3 Déclarer une fonction C : `extern def`

**Définition.** Une *déclaration externe* déclare la signature d'une
fonction C que le programme pourra appeler. Sa forme est celle d'un
`def` **sans corps et sans deux-points final** :

```tom
unsafe module

extern def c_double(x: Int) -> Int
extern def c_racine(x: Float) -> Float
extern def c_hasard(graine: UInt) -> UInt
extern def c_actif() -> Bool
extern def c_efface(x: Int) -> Unit
```

Trois règles gouvernent ces déclarations.

1. **Le symbole C est le nom TOM, exactement.** La fonction déclarée
   `c_double` sera recherchée à l'édition de liens sous le symbole
   `c_double`. Il n'existe ni attribut de renommage ni convention
   d'appel réglable : pour appeler une fonction C nommée `sqrt`, on
   déclare `extern def sqrt(x: Float) -> Float` — ou, plus prudemment,
   on écrit en C une petite fonction enveloppe portant le nom que
   l'on veut déclarer.
2. **Le socle est scalaire** : `Int`, `UInt`, `Float`, `Bool` et
   `Unit`, en paramètres comme en résultat. Ce sont les types TOM
   qui ont une représentation C directe et évidente (`int64_t`,
   `uint64_t`, `double`, un booléen, `void`). Les sections §13.6 à
   §13.12 élargissent cet ensemble — `Byte`, opaques, structures,
   tableaux, chaînes, callbacks — mais chaque élargissement vient
   avec sa convention de représentation et de propriété, jamais
   avec une conversion silencieuse.
3. **La déclaration n'a pas de corps.** Le corps est le code C,
   fourni séparément et lié à la compilation (§13.5).

:::piege Un type ordinaire dans une signature `extern`
Tous les types ne traversent pas la frontière, même en 1.3. Un
`struct` TOM ordinaire, par exemple, reste refusé :

```tomerr
unsafe module

struct Point:
    x: Int
    y: Int

extern def c_norme(p: Point) -> Float

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-023
```

Le diagnostic `TOM-TYPE-023` couvre tout type non admis dans une
signature `extern` ; son aide liste l'ensemble admis 1.3. Pourquoi
le `struct` TOM est-il refusé alors que §13.8 admet des structures ?
Parce qu'un `struct` TOM a la sémantique de valeur du langage et une
disposition propre au runtime : le faire traverser exigerait de
choisir à votre place qui possède la mémoire et qui la libère. La
1.3 propose à la place un type distinct, `extern struct`, dont la
disposition est celle du C et la propriété celle d'une boîte —
le choix est écrit dans le source, pas deviné par le compilateur.
:::

Ajouter un corps à un `extern def` est une erreur d'analyse : le
parseur attend une fin de ligne après la signature, et le
deux-points ouvrant un corps déclenche `TOM-PARSE-001`.

## 13.4 Appeler : les blocs `unsafe:`

Déclarer ne suffit pas : encore faut-il pouvoir appeler. Les appels
aux fonctions `extern` ne sont admis qu'à l'intérieur de **blocs
`unsafe:`**, et seulement dans le module qui déclare l'`extern`.
La 1.3 étend la règle à tout ce qui touche la frontière : l'accès
aux champs d'un `extern struct` (§13.8) et les fonctions FFI du
prélude (§13.9, conversions `CString`) obéissent au même régime.

**Définition.** Un *bloc `unsafe:`* est un bloc indenté introduit par
le mot-clé `unsafe:` suivi de deux-points, au même titre qu'un bloc
`if` ou `while`. À l'intérieur, et seulement là, les fonctions
`extern` du module sont appelables comme des fonctions ordinaires.

```tom
unsafe module

extern def c_double(x: Int) -> Int

def double_via_c(x: Int) -> Int:
    let mut r = 0
    unsafe:
        r = c_double(x)
    return r
```

Notez la forme de l'appel : une fonction `extern` rend sa valeur
comme une fonction TOM, mais le bloc `unsafe:` est une *instruction*,
pas une expression. L'idiome consiste donc à déclarer une variable
mutable avant le bloc, à y affecter le résultat de l'appel dans le
bloc, puis à poursuivre le calcul — sûr, lui — après le bloc. Toute
la partie non sûre de la fonction `double_via_c` tient en une ligne,
visuellement isolée.

:::piege Appeler un `extern` hors d'un bloc `unsafe:`
L'appel direct, dans le corps ordinaire d'une fonction, est refusé :

```tomerr
unsafe module

extern def c_double(x: Int) -> Int

def main() -> Int:
    let r = c_double(21)
    return r
```

```diag
TOM-TYPE-021
```

Le diagnostic est sans ambiguïté : « appel de la fonction
« extern » « c_double » hors d'un bloc « unsafe: » ». La règle vaut
partout dans le module, y compris dans `main`. Il n'existe pas
d'exception pour les appels « évidents » ou « triviaux » : la
frontière est syntaxique, donc vérifiable mécaniquement, donc
fiable.
:::

La seconde moitié de la règle est la localisation au module
déclarant : un `extern` n'est appelable que dans le module qui le
déclare (`TOM-TYPE-022` couvre aussi ce versant). Un autre module ne
peut ni appeler la fonction C, ni même la re-déclarer à votre place
sans devenir lui-même un module non sûr. En pratique, on écrit donc
**un** module non sûr par bibliothèque C utilisée, qui expose au
reste du programme des fonctions TOM ordinaires — sûres, typées,
éventuellement pures en apparence d'interface mais jamais déclarées
telles si elles ne le sont pas (§13.14) — et qui concentre tous les
blocs `unsafe:` du projet.

:::idee Ce que le bloc `unsafe:` ne fait pas
Un bloc `unsafe:` ne désactive **aucune** vérification TOM. À
l'intérieur du bloc, les types sont toujours contrôlés, les accès
aux tableaux toujours bornés, l'arithmétique toujours vérifiée. Le
bloc change une seule chose : il autorise l'appel des fonctions
`extern` du module. Le caractère « unsafe » ne vient pas du bloc
lui-même, mais de ce que le compilateur ne peut pas vérifier le code
C appelé : ses effets de bord, sa correction, sa terminaison sont
hors de portée de l'analyse. Le bloc est un panneau « ici, la parole
est au C », pas un mode sans échec.
:::

## 13.5 L'exemple complet : `c_double`

Reprenons l'exemple de référence de la suite de tests du compilateur
(`tests/ffi/scalaire/` du kit). Côté C, une fonction scalaire
élémentaire, qui double son argument :

```tom fichier=helper.c
#include <stdint.h>

/* Fonction C scalaire : double son argument. */
int64_t c_double(int64_t x) { return 2 * x; }
```

Le type C `int64_t` correspond au type TOM `Int` (entier signé
64 bits) : c'est la correspondance qu'exige la règle des scalaires.
Côté TOM, le programme déclare l'`extern`, l'appelle dans un bloc
`unsafe:`, et affiche le résultat :

```tom
unsafe module

extern def c_double(x: Int) -> Int

def main() -> Int:
    let mut r = 0
    unsafe:
        r = c_double(21)
    let _a = stdout_write(to_string(r))
    let _b = stdout_write("\n")
    return 0
```

Il reste à **lier** le code C au programme. C'est le rôle de
l'option `--link` de `tomc build` — acceptée aussi par `tomc run`
—, répétable, qui ajoute des fichiers sources C à l'édition de
liens :

```cli tomc build main.tom --link helper.c -o appelc
```

```sortie
```

La compilation réussit sans aucun message : la déclaration TOM et
la définition C se correspondent. L'exécution de ce programme —
construit exactement ainsi — est reproduite à la [[fig:ffi]] : le
binaire `appelc` affiche `42`, c'est-à-dire le double de 21 calculé
par le code C.

@figure: ffi | Appel d'une fonction C depuis TOM : construction avec `--link` et exécution du binaire produit.

Trois remarques sur cette chaîne de construction.

- Sans `--link helper.c`, la compilation échoue à l'édition de
  liens : le symbole `c_double` est introuvable et `tomc` rapporte
  `TOM-BUILD-001` (échec du compilateur C, code de sortie 3 de
  `tomc`). La déclaration `extern` est une *promesse* ; `--link`
  est ce qui la tient.
- L'option `--link` est répétable : `--link a.c --link b.c` lie
  plusieurs fichiers C. Elle sert les trois backends, C11, LLVM
  et natif.
- `tomc run` accepte `--link` comme `tomc build`, et l'option y
  est répétable aussi : on peut donc exécuter directement un
  programme FFI, par exemple `tomc run main.tom --link helper.c`.
  La construction préalable avec `tomc build` reste nécessaire
  pour obtenir un binaire autonome — exactement ce que montre la
  [[fig:ffi]].

## 13.6 Le type `Byte` : des octets, pas des nombres

Les tampons que le C manipule sont des suites d'octets, pas des
suites d'entiers 64 bits. La 1.3 introduit donc un scalaire dédié,
`Byte` : un entier **non signé de 8 bits** (0 à 255), qui correspond
au `uint8_t` du C (type LLVM `i8`). C'est une infrastructure FFI,
mais un type du langage à part entière : variables, champs de
`struct`, éléments de `Array[Byte]` — dont chaque élément occupe
alors exactement **un octet**, ce qui rend le tableau directement
prêtable au C (§13.9).

`Byte` n'a **aucun littéral propre** : un littéral entier ne devient
jamais un `Byte` par le contexte. Les valeurs naissent des deux
conversions du prélude — des fonctions ordinaires, pures, appelables
partout, qui ne sont *pas* des fonctions FFI :

```tom
def main() -> Int:
    let b = int_to_byte(65)
    let _a = stdout_write(to_string(byte_to_int(b)))
    let _b = stdout_write("\n")
    return 0
```

```sortie
65
```

`byte_to_int` est totale. `int_to_byte` est **vérifiée** : hors de
[0, 255], elle lève l'erreur d'exécution `TOM-RUN-012`, régime
ordinaire (code de sortie 101) :

```tomrunerr
def main() -> Int:
    let b = int_to_byte(300)
    return byte_to_int(b)
```

```diag
TOM-RUN-012
```

Enfin, `Byte` n'est pas un petit entier : il admet l'égalité et les
comparaisons d'ordre, le passage en argument et le retour, mais
**aucune arithmétique**. Additionner deux octets est refusé par le
régime ordinaire des opérations non définies, `TOM-TYPE-001` :

```tomerr
def main() -> Int:
    let b = int_to_byte(65)
    let c = b + b
    return byte_to_int(c)
```

```diag
TOM-TYPE-001
```

Le message réel le dit sans détour : « `+` non défini pour `Byte` ».
Pour calculer sur des octets, on convertit en `Int`, on calcule,
on reconvertit — chaque conversion est visible, et la reconversion
est vérifiée. Aucune conversion implicite n'existe entre `Byte` et
un autre type.

## 13.7 Les types opaques : des poignées que TOM ne regarde pas

La plupart des bibliothèques C travaillent par **poignées** : un
pointeur vers une structure que seul le C connaît (`sqlite3 *`,
`gzFile`, un descripteur de contexte…). La déclaration
`extern type Nom` introduit un tel type dans TOM :

```tom
unsafe module

extern type Handle
extern def make_handle(x: Int) -> Handle
extern def handle_value(h: Handle) -> Int
extern def free_handle(h: Handle)

def main() -> Int:
    let mut v = 0
    unsafe:
        let h = make_handle(41)
        v = handle_value(h)
        free_handle(h)
    return v
```

Côté C, le type est un pointeur vers une structure incomplète,
distincte par type opaque — deux poignées de types différents sont
incompatibles, y compris pour le compilateur C du code produit :

```c
struct tom_opaque_Handle *make_handle(int64_t x) { /* … */ }
```

Les règles sont strictes, et c'est leur intérêt :

- une valeur opaque **ne naît que d'un appel `extern`** — valeur de
  retour, ou paramètre `out` (§13.10). Aucun littéral, aucun
  constructeur TOM ;
- TOM ne connaît ni sa taille, ni sa disposition, ni son contenu,
  et **ne le déréférence jamais** ; la seule opération admise est
  l'égalité `==` / `!=`, définie comme la comparaison des pointeurs
  (toute autre opération : `TOM-TYPE-001`) ;
- TOM ne gère **aucune durée de vie** : ni création, ni destruction,
  ni comptage de références. Qui ouvre doit fermer, selon les
  règles de la bibliothèque C — la signature le documente, le
  compilateur ne le vérifie pas (§13.13).

**`Option[opaque]` et le pointeur nul.** Le patron C « NULL en cas
d'échec » a son équivalent exact : `Option[Nom]` est admis en
signature `extern` pour un type opaque `Nom`, avec la correspondance
`NULL` ↔ `None` et pointeur non nul ↔ `Some(valeur)`, dans les deux
sens, en paramètre comme en retour :

```tom
unsafe module

extern type Handle
extern def maybe(flag: Int) -> Option[Handle]
extern def is_null(h: Option[Handle]) -> Int

def main() -> Int:
    let mut r = 0
    unsafe:
        r = is_null(None)
    return r
```

Le programme peut donc traiter l'absence de poignée par le `match`
ordinaire, sans jamais manipuler un pointeur nul comme valeur.

## 13.8 Les `extern struct` : des boîtes à disposition C

Quand la structure échangée est *connue* des deux côtés — un point,
un en-tête de format, une configuration —, la déclarer champ par
champ est plus honnête qu'une poignée opaque. C'est `extern struct` :

```tom
unsafe module

extern struct PointC:
    x: Float
    y: Float

extern def check_point(p: PointC) -> Int

def main() -> Int:
    let p = PointC(1.5, 2.5)
    let mut r = 0
    unsafe:
        r = check_point(p)
    return r
```

Quatre propriétés définissent le type, et chacune se lit dans
l'exemple :

1. **Disposition C.** Les champs sont rangés selon les règles de la
   plateforme (ordre de déclaration, alignement naturel,
   remplissage) ; le C reçoit la même structure. Types de champs
   admis : `Int`, `UInt`, `Float`, `Bool`, `Byte`, un type opaque,
   un `extern struct` (imbrication par valeur). Tout autre champ
   est refusé par `TOM-TYPE-030` — par exemple un champ `String` :

```tomerr
unsafe module

extern struct Mauvais:
    nom: String

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-030
```

2. **Une boîte sur le tas.** La valeur TOM est une boîte allouée par
   le runtime (aides publiques `tom_ffi_alloc` / `tom_ffi_free`),
   à compteur de références. Affecter ou passer un `extern struct`
   **partage le stockage** : les deux noms désignent la même boîte,
   et une écriture par l'un est visible par l'autre. C'est un écart
   documenté avec la sémantique de valeur des `struct` TOM, confiné
   au monde `unsafe`.
3. **Construction positionnelle**, comme les `struct` TOM :
   `PointC(1.5, 2.5)` fournit tous les champs dans l'ordre ;
   `PointC()` alloue une boîte **zéro**. La construction est une
   expression ordinaire du module non sûr ; elle n'exige pas de
   bloc `unsafe:` — aucun accès C n'a encore lieu.
4. **Accès aux champs en `unsafe:` seulement.** Lire `p.x` ou
   écrire `p.x = …` hors d'un bloc `unsafe:` est `TOM-TYPE-021`,
   comme un appel `extern`. En signature, le type passe **par
   pointeur** : le C reçoit un `PointC *`. Le retour par valeur est
   interdit (§13.9) ; pour faire fabriquer une structure par le C,
   on utilise un paramètre `out` (§13.10), ou un paramètre `mut`
   que le C remplit — patron de l'exemple suivant, où l'accès aux
   champs après l'appel se fait, lui aussi, dans le bloc :

```tom
unsafe module

extern struct PointC:
    x: Float
    y: Float

extern def fill_point(mut p: PointC)

def main() -> Int:
    let p = PointC()
    unsafe:
        fill_point(p)
        stdout_write(float_to_string(p.x))
        stdout_write("\n")
    return 0
```

Les champs de bits et les structures `packed` sont **exclus** :
aucune syntaxe ne les exprime, et une structure C réelle qui en
dépend ne correspond pas à la déclaration TOM — la faire
correspondre est une obligation du programmeur (§13.13).

## 13.9 Tableaux, chaînes, `CString` : les prototypes dérivés

La signature C d'un `extern` n'est jamais écrite à la main : elle
se **déduit mécaniquement** de la signature TOM, par des règles qui
font partie de l'ABI. Pour les tableaux et les chaînes en
paramètres, la règle est *pointeur + longueur*, sans copie :

```tom
unsafe module

extern def sum_ints(xs: Array[Int]) -> Int
extern def c_byte_len(s: String) -> Int

def main() -> Int:
    let mut r = 0
    unsafe:
        r = sum_ints([10, 20, 12]) + c_byte_len("ABC")
    return r
```

Le C reçoit, à la place du paramètre TOM, **deux** paramètres :
pour `Array[T]` (avec `T` scalaire admis ou `Byte`), un
`const T *xs` sur les données contiguës du tableau puis un
`int64_t xs_len` ; pour `String`, un `const char *s` sur les octets
UTF-8 puis un `int64_t s_len` — la longueur **en octets**. Un
tableau vide donne une longueur 0 et un pointeur valide mais non
déréférençable. Pour une `String`, le runtime garantit un octet NUL
après le dernier octet, mais des NUL **internes** sont possibles :
le code C doit utiliser la longueur transmise, jamais la seule
terminaison — c'est une obligation du programmeur (§13.13).

**`CString`, la chaîne du C.** Quand la bibliothèque attend ou rend
une chaîne terminée par NUL à la mode C, le type `CString` la
désigne : un seul `const char *`, admis uniquement en signature
`extern` / `export` et dans les conversions du prélude FFI — qui
sont des *fonctions FFI*, appelables dans un bloc `unsafe:`
seulement (`TOM-TYPE-021` hors bloc) :

```tom
unsafe module

extern def version() -> CString
extern def c_strlen(s: CString) -> Int

def main() -> Int:
    let mut n = 0
    unsafe:
        let v = cstr_to_string(version())
        n = c_strlen(str_as_cstr(v))
    return n
```

- `cstr_to_string` **copie** les octets jusqu'au premier NUL dans
  une `String` TOM ordinaire, à durée de vie propre. Un `CString`
  rendu par un `extern` (ici `version`) est **emprunté** au C : TOM
  ne le libère jamais et ne le copie pas implicitement ; le
  convertir immédiatement est le patron recommandé dès que la
  valeur doit survivre à l'appel.
- `str_as_cstr` rend un pointeur **emprunté** sur les octets de la
  chaîne TOM, valide tant qu'elle vit et n'est pas modifiée. Des
  NUL internes y deviennent une terminaison anticipée : le C ne
  verra que le préfixe.

**Les retours interdits.** Trois formes de retour restent refusées,
par `TOM-TYPE-023` en signature `extern` : `String`, `Array[T]`, et
un `extern struct` **par valeur** :

```tomerr
unsafe module

extern def c_texte() -> String

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-023
```

Ce ne sont pas des oublis : rendre une chaîne ou un tableau
exigerait de trancher qui possède le tampon rendu et qui le libère,
et la 1.3 refuse de le trancher implicitement. Les voies licites
sont explicites : `CString` si la durée de vie le permet, un tampon
prêté en mode `mut` que le C remplit, ou un paramètre `out` pour
une structure (§13.10).

:::remarque Le cas du `int` C 32 bits
TOM n'a pas de type entier 32 bits, et la 1.3 n'en introduit pas.
Pour appeler une fonction C dont le prototype réel attend un `int`,
on déclare `Int` côté TOM : la valeur transite dans le registre
64 bits de l'ABI, dont l'appelé lit la partie basse. Garantir que
la valeur tient dans un `int` C est une obligation du programmeur.
Symétriquement, un retour C `int` lu comme `Int` est, sur la
plateforme de référence, **étendu à zéro** : un code d'erreur
négatif (−1, −5…) y apparaît comme un grand positif — le signe
d'un tel retour n'est pas observable côté TOM. Le programme de
validation zlib du kit ne teste donc que les chemins de succès de
ces retours ; détecter une erreur négative exige une fonction qui
rend un type 64 bits, ou un paramètre `out`.
:::

## 13.10 Les modes de propriété : emprunter, muter, transférer, recevoir

Savoir *ce qui* traverse ne suffit pas : il faut dire *à quelles
conditions*. Les **modes** sont des préfixes de paramètre, écrits
dans les déclarations `extern` et `export` seulement :

```tom
unsafe module

extern type Handle
extern def traite(mut buf: Array[Byte], owned h: Handle,
                  out n: Int) -> Int
```
Sans mode, le défaut est l'**emprunt en lecture**, pour la durée de
l'appel : le pointeur C est `const` pour `Array[T]`, `String` et
`extern struct` ; aucune copie ; C ne doit ni écrire par ce
pointeur, ni le conserver après le retour, ni le libérer.

- **`mut` — emprunt mutable.** Même durée, mais le pointeur n'est
  pas `const` : le C peut écrire dans les données prêtées. Admis
  sur `Array[T]`, `String` et `extern struct`. Sur un tableau, le
  code produit détache d'abord le tampon s'il est partagé (copie à
  l'écriture) : l'autre référence TOM ne voit pas la mutation.
  Écrire dans les octets d'une `String` prêtée en `mut` peut y
  introduire des octets non UTF-8 : leur validité après l'appel
  reste une obligation du programmeur.
- **`owned` — transfert de propriété au C.** Admis sur les types
  opaques et les `extern struct`. Sur un opaque, c'est une
  annotation sans effet de code : la durée de vie était déjà à la
  charge du programmeur, `owned` la documente — après l'appel, TOM
  ne doit plus utiliser la valeur. Sur un `extern struct`, le code
  produit ne relâche pas la boîte : le C en devient propriétaire et
  la libère par `tom_ffi_free`, ou la rend à TOM plus tard.
- **`out` — paramètre écrit par le C.** Le C reçoit un pointeur vers
  l'emplacement à écrire : `T *` pour un scalaire, un pointeur vers
  le pointeur pour un opaque (le patron `sqlite3_open`), `Nom **`
  pour un `extern struct`, dont une boîte fraîche zéro-initialisée
  est allouée avant l'appel. Admis sur les scalaires, les opaques,
  `Option[opaque]` et les `extern struct`.

La matrice complète est vérifiée statiquement ; un mode
incompatible avec le type est refusé par `TOM-TYPE-031` :

```text
type du paramètre        (défaut)   mut   owned   out
Int, UInt, Float,         oui       non   non     oui
  Bool, Byte
type opaque               oui       non   oui     oui
Option[opaque]            oui       non   non     oui
extern struct             oui       oui   oui     oui
Array[T]                  oui       oui   non     non
String                    oui       oui   non     non
CString                   oui       non   non     non
callback fn(...) -> ...   oui       non   non     non
```

En particulier, `owned` est **interdit sur `Array` et `String`** :
leur tampon vit dans une allocation TOM à en-tête (compteur,
longueur, capacité) que le C ne saurait pas libérer correctement.

```tomerr
unsafe module

extern def c_prend(owned a: Array[Int]) -> Int

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-031
```

À l'appel, l'argument d'un paramètre `out` doit être **le nom d'une
variable locale `let mut`** — ni un littéral, ni une expression, ni
une variable immuable (`TOM-TYPE-032`) :

```tomerr
unsafe module

extern def remplit(out n: Int) -> Int

def main() -> Int:
    let n = 0
    let mut r = 0
    unsafe:
        r = remplit(n)
    return r
```

```diag
TOM-TYPE-032
```

Le patron complet d'ouverture par `out`, sur une poignée opaque :

```tom
unsafe module

extern type Handle
extern def null_handle() -> Handle
extern def open_handle(out h: Handle) -> Int
extern def handle_value(h: Handle) -> Int
extern def close_handle(h: Handle)

def main() -> Int:
    let mut v = 0
    unsafe:
        let mut h = null_handle()
        let r = open_handle(h)
        v = handle_value(h)
        close_handle(h)
    return v
```

:::idee Ce que les modes ne prouvent pas
Les modes sont **déclaratifs** : ils disent ce que TOM attend et
font dériver le prototype en conséquence ; ils ne peuvent pas
empêcher le C de mentir. Un pointeur prêté reste valide pour la
durée de l'appel — le runtime ne déplace jamais les allocations,
l'adresse est stable —, mais le conserver après le retour, écrire
par un pointeur d'emprunt lecture, ou libérer deux fois une boîte
reçue en `owned` sont des comportements indéfinis du programme
entier, sans diagnostic exigible. La matrice, elle, est vérifiée :
elle élimine les erreurs de *déclaration*, qui sont celles qu'un
compilateur peut éliminer.
:::

## 13.11 Les callbacks : quand le C rappelle TOM

Jusqu'ici, la frontière ne se traversait que de TOM vers C. Le
niveau C ajoute le sens inverse, borné : un paramètre `extern` de
type fonction est un **pointeur de fonction C** :

```tom
unsafe module

extern def somme_callbacks(n: Int, f: fn(Int) -> Int) -> Int

def double(x: Int) -> Int:
    return x * 2

def main() -> Int:
    let mut r = 0
    unsafe:
        r = somme_callbacks(5, double)
    return r
```

À l'appel, l'argument doit être le **nom d'une `def` de niveau
fichier** de signature correspondante, ou une **lambda sans
capture** :

```tom
unsafe module

extern def somme_callbacks(n: Int, f: fn(Int) -> Int) -> Int

def main() -> Int:
    let mut r = 0
    unsafe:
        r = somme_callbacks(4, (x: Int) => x + 10)
    return r
```

Une lambda **avec captures** est refusée, par `TOM-TYPE-033` : un
pointeur de fonction C ne peut pas porter l'environnement d'une
fermeture TOM.

```tomerr
unsafe module

extern def somme_callbacks(n: Int, f: fn(Int) -> Int) -> Int

def main() -> Int:
    let k = 10
    let mut r = 0
    unsafe:
        r = somme_callbacks(4, (x: Int) => x + k)
    return r
```

```diag
TOM-TYPE-033
```

Les types qui traversent un callback sont les scalaires, `Byte` et
les types opaques — rien d'autre (`TOM-TYPE-030`) : pas de tableau,
pas de chaîne, pas de structure. Le patron d'usage réaliste combine
callback et poignée opaque : le C enregistre la fonction et un
contexte opaque, puis invoque le callback plus tard en repassant le
contexte, que le callback repasse à son tour à un `extern` pour en
lire le contenu — c'est ainsi qu'un « état » traverse un pointeur
de fonction qui n'en porte pas.

Trois limites, à connaître avant de s'en servir :

- **Durée d'invocation.** Le callback peut être invoqué pendant
  l'appel qui l'enregistre, ou plus tard, **tant que le programme
  TOM vit** ; jamais après la fin de `main`. Le code C qui
  conserverait le pointeur au-delà viole une obligation, pas une
  vérification.
- **Fils d'exécution.** Le runtime TOM n'est pas sûr face à des
  rappels depuis des fils créés par le C sans synchronisation
  externe (les compteurs de références ne sont pas atomiques) :
  invoquer un callback TOM depuis un fil étranger est une
  obligation du programmeur, jamais une garantie.
- **Erreurs.** Une erreur d'exécution levée dans un callback appelé
  depuis C **arrête le processus** avec le régime ordinaire
  (message, code 101) : les erreurs TOM ne traversent pas la
  frontière, aucun `Result` n'est fabriqué pour le C.

## 13.12 Les exports : livrer du TOM au C

Le sens inverse complet est l'**export** : une fonction TOM que le
programme expose au C, sous un symbole de nom exact :

```tom
export def carre(x: Int) -> Int:
    return x * x

def main() -> Int:
    return carre(7)
```

La signature d'un `export def` suit **les mêmes règles FFI** que
celle d'un `extern` : mêmes types admis, mêmes prototypes dérivés,
mêmes modes. La fonction reste appelable depuis TOM, comme une
`def` ordinaire. Deux différences avec `extern` : le corps est du
TOM, et la déclaration n'est admise que dans le **module principal**
du programme construit. Un export non conforme — ici un retour
`String`, interdit comme en `extern` — relève de `TOM-TYPE-034` :

```tomerr
export def texte() -> String:
    return "abc"

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-034
```

Et la forme elle-même est gardée : `export` non suivi de `def` est
une erreur d'analyse dédiée, `TOM-PARSE-013` — le même code couvre
les autres formes fautives des déclarations 1.3 (`extern type` sans
nom, `extern struct` sans champ, mode écrit hors d'un paramètre
FFI).

**L'en-tête généré.** `tomc build --header <chemin>` écrit, en plus
du produit ordinaire, un en-tête C autonome des exports : garde
d'inclusion, macro `TOM_FFI_ABI_VERSION 1` et garde contre le
mélange de versions majeures, typedefs des opaques et miroirs des
`extern struct`, prototypes dérivés de chaque export, et les aides
publiques (`tom_ffi_abi_version`, `tom_ffi_alloc`, `tom_ffi_free`,
`tom_ffi_retain`). Extrait réel d'un en-tête généré (les paramètres
y sont nommés `p0`, `p1`, … par le générateur) :

```c
#define TOM_FFI_ABI_VERSION 1
int64_t tom_ffi_abi_version(void);
int64_t carre(int64_t p0);
int64_t somme(const int64_t *p0, int64_t p0_len,
              tom_mirror_user__lib__pointc **p1);
```

On y lit la dérivation du §13.9 à l'œuvre : le tableau devient
pointeur constant + longueur, et le paramètre `out` sur
`extern struct` devient un pointeur vers le pointeur de la boîte.
Le code C hôte vérifie la version en début d'exécution, avant tout
autre appel : `tom_ffi_abi_version() != TOM_FFI_ABI_VERSION` doit
le faire refuser de continuer — c'est la « négociation » de l'ABI,
un patron d'exécution, pas un protocole.

**Les bibliothèques partagées.** `tomc build --shared` produit une
bibliothèque partagée (`.so` sur la plateforme de référence) au
lieu d'un exécutable : sans `main` — sa présence n'est pas exigée
dans ce mode —, runtime inclus, seuls les symboles des exports et
les aides `tom_ffi_*` visibles. Le patron recommandé combine les
deux options : livrer la bibliothèque *et* son en-tête.

```text
tomc build lib.tom --shared --header lib.h -o libtom.so
```

`--header` et `--shared` sont acceptés par `build` seulement ; avec
toute autre commande, c'est un refus d'usage (code de sortie 2).

## 13.13 Ce que la FFI ne fait toujours pas

La frontière 1.3 est plus large que le socle 0.6, mais elle reste
énumérable — et ses limites sont écrites, pas subies :

- **les retours** `String`, `Array[T]` et `extern struct` par
  valeur (§13.9) : la propriété d'un tampon rendu n'est jamais
  implicite ;
- **le passage d'`extern struct` par valeur** : en signature, le
  type passe toujours par pointeur ; l'imbrication par valeur
  n'existe qu'entre champs d'`extern struct` ;
- **les callbacks avec captures** (§13.11), et les rappels depuis
  des fils étrangers sans synchronisation ;
- **`owned` sur `Array` et `String`** (§13.10) ;
- **le type 32 bits** : pas de `Int32` ; la convention du §13.9
  couvre les paramètres C `int`, avec ses angles morts documentés
  (retours négatifs invisibles ; et une structure C à champs
  32 bits suivis de champs plus larges n'est pas reflétable champ
  pour champ — la validation zlib a contourné le point en appelant
  la variante `crc32_z`, à longueur `size_t`, plutôt que `crc32`) ;
- **hors périmètre dès la spécification** : variables globales C,
  unions, champs de bits et `packed`, fonctions C variadiques, FFI
  depuis un module sûr, et toute plateforme autre que Linux
  x86-64 comme plateforme *garantie* ;
- **hors TOM-SH** : l'auto-hébergement refuse toute la FFI, `Byte`
  compris (`TOM-BUILD-005`), comme il refuse les exports.

:::idee Une frontière énumérable est une frontière auditable
Ces limites ne sont pas des oublis : ce sont elles qui rendent la
revue de code possible. Quand un projet TOM utilise la FFI, on peut
énumérer *tout* ce qui traverse la frontière — valeurs, modes,
durées — en lisant les seules déclarations des modules
`unsafe module` et les exports du module principal. Ce que la
déclaration ne dit pas, le compilateur le refuse ; ce qu'elle ne
peut pas prouver, elle le dit aussi (§13.10) : c'est la différence
entre une frontière étroite et une frontière honnête.
:::

Deux horizons nommés par la spécification consomment exactement ce
socle, sans en faire partie : la liaison des tables de finales
**Syzygy via Fathom** pour le moteur SYBIL-TOM — le socle qui la
bloquait (opaques, tampons prêtés, callbacks) est levé, le binding
restant un travail côté SYBIL — et le **pont Rust de TOM UI**, dont
le moteur graphique sera appelé depuis TOM par cette FFI (poignées
opaques pour les handles, callbacks pour les événements).

## 13.14 La pureté n'est pas blanchie

Une fonction déclarée `pure def` ne peut appeler que des fonctions
pures (règle DR-01, diagnostic `TOM-TYPE-013`). Une fonction
`extern` n'est **pas** pure : le compilateur ne sait rien de son
corps C, il ne peut donc pas la certifier sans effet. Et le bloc
`unsafe:` ne change rien à cette classification.

:::piege `unsafe:` ne rend pas un appel pur
Le programme suivant tente de faire passer un appel C pour un
calcul pur, en le cachant dans un bloc `unsafe:` :

```tomerr
unsafe module

extern def c_double(x: Int) -> Int

pure def calcule(x: Int) -> Int:
    let mut r = 0
    unsafe:
        r = c_double(x)
    return r

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-013
```

Le diagnostic nomme la fonction pure et la fonction impure appelée.
C'est un point d'honnêteté central du design : `unsafe` marque ce
que le compilateur ne peut pas vérifier, il ne *blanchit* pas ce
qu'il ne peut pas vérifier en propriété démontrée. Si le code C est
effectivement sans effet de bord, c'est au programmeur de l'assumer
en n'appelant l'enveloppe que depuis des fonctions non déclarées
pures — la responsabilité est explicite et localisée, jamais
déguisée en garantie du langage.
:::

## 13.15 Parallèles

:::parallele Python : `ctypes`
En Python, le module `ctypes` charge une bibliothèque partagée et
déclare les signatures *à l'exécution*, en Python même :
```python
import ctypes
lib = ctypes.CDLL("libdouble.so")
lib.c_double.restype = ctypes.c_int64
lib.c_double.argtypes = [ctypes.c_int64]
print(lib.c_double(21))
```
L'esprit est proche (des scalaires, un symbole cherché par son
nom), mais tout est dynamique : une signature oubliée ou fausse
n'est détectée qu'à l'appel, parfois par un plantage du processus.
TOM déplace la déclaration dans le source vérifié : la signature
est contrôlée à la compilation, et l'appel hors bloc `unsafe:` est
une erreur de typage, pas une surprise d'exécution.
:::

:::parallele Haskell : `foreign import` et `foreign export`
En Haskell, la FFI est déclarative comme en TOM :
```haskell
foreign import ccall "c_double" cDouble :: CLong -> CLong
foreign export ccall carre :: CLong -> CLong
```
La signature est vérifiée par le compilateur, et le type de retour
vit souvent dans la monade `IO`, qui joue le rôle de marqueur
d'impureté — l'analogue de notre refus de blanchir la pureté.
Haskell admet en plus une forme `unsafe` de l'import (à ne pas
confondre avec nos blocs `unsafe:`) qui optimise l'appel en
promettant qu'il est bref et sans rappel vers Haskell : les deux
langages paient le même tribut au C — ce qui n'est pas vérifiable
doit être déclaré.
:::

## Résumé

- Sortir du monde sûr passe par trois déclarations explicites : la
  ligne `unsafe module` en première ligne significative du fichier
  (`TOM-PARSE-011` si elle est mal placée), des déclarations
  `extern` sans corps, et des appels confinés dans des blocs
  `unsafe:` (`TOM-TYPE-021` hors bloc, `TOM-TYPE-022` hors module
  déclaré non sûr). Les exports (§13.12) sont l'exception : ils
  n'exigent pas de module non sûr.
- Le socle reste scalaire (`Int`, `UInt`, `Float`, `Bool`, `Unit`,
  `TOM-TYPE-023` pour tout type non admis) ; le symbole C cherché à
  l'édition de liens est exactement le nom TOM, et la liaison se
  fait par `tomc build --link fichier.c` (répétable, les trois
  backends).
- `Byte` (1.3) est le scalaire des octets : aucun littéral, aucune
  arithmétique, conversions `int_to_byte` (vérifiée,
  `TOM-RUN-012`) et `byte_to_int` ; `Array[Byte]` prête ses octets
  directement au C.
- Les types opaques (`extern type`) portent les poignées C, sans
  durée de vie gérée ; `Option[opaque]` code `NULL` ↔ `None`. Les
  `extern struct` sont des boîtes à disposition C, construites
  positionnellement, champs accessibles en `unsafe:` seulement,
  passage par pointeur.
- Tableaux et chaînes traversent en paramètres par prototypes
  dérivés (pointeur + longueur, sans copie) ; `CString` et ses
  conversions couvrent les chaînes terminées par NUL. Retours
  `String`, `Array` et `extern struct` par valeur : interdits.
- Les modes `mut`, `owned`, `out` (et l'emprunt par défaut)
  déclarent la propriété de chaque paramètre ; la matrice
  mode × type est vérifiée (`TOM-TYPE-031`), l'argument `out` doit
  être un `let mut` (`TOM-TYPE-032`). Le reste — durées, écritures
  du C — est obligation documentée du programmeur.
- Les callbacks sont des `def` nommées ou des lambdas sans capture
  (`TOM-TYPE-033`) ; les exports (`export def`, module principal,
  `TOM-TYPE-034`) livrent du TOM au C, avec `--header` (en-tête et
  ABI v1) et `--shared` (bibliothèque partagée).
- Un bloc `unsafe:` ne désactive aucune vérification TOM et ne
  blanchit pas la pureté : un `extern` appelé depuis un `pure def`
  reste `TOM-TYPE-013`.

## Exercices

### Exercice 1 — Une seconde fonction C
Ajoutez à `helper.c` une fonction `int64_t c_carre(int64_t x)` et
déclarez-la dans le programme du §13.5. Affichez le carré de 7,
calculé par le C, en gardant un seul bloc `unsafe:` dans tout le
programme.

### Exercice 2 — Diagnostiquer trois fautes
Écrivez trois programmes minimaux qui déclenchent respectivement
`TOM-PARSE-011`, `TOM-TYPE-022` et `TOM-TYPE-021`, puis corrigez-les
sans changer leur intention. Pour chaque programme corrigé, dites
quelle ligne porte la correction.

### Exercice 3 — Un extern flottant
Déclarez `extern def c_racine(x: Float) -> Float`, écrivez
l'enveloppe C qui appelle `sqrt` de `<math.h>`, et affichez la
racine de 2. Pourquoi une enveloppe est-elle nécessaire si l'on ne
veut pas déclarer directement le nom `sqrt` ?

### Exercice 4 — Le module enveloppe
Structurez un mini-projet en deux fichiers : un module
`unsafe module` qui déclare deux `extern` et expose deux fonctions
TOM ordinaires `pub`, et un programme principal qui les utilise
sans contenir ni `extern` ni bloc `unsafe:`. Vérifiez que le
programme principal compile sans la ligne `unsafe module`.

### Exercice 5 — Frontière et retours
Un camarade propose de déclarer
`extern def c_texte() -> String` pour récupérer le nom d'une
bibliothèque C. Expliquez pourquoi le compilateur refuse
(`TOM-TYPE-023`), puis proposez deux voies licites pour récupérer
ce nom : l'une par `CString` et ses conversions, l'autre par un
tampon prêté en mode `mut`. Pour chacune, dites qui possède la
mémoire du texte, et combien de temps elle vit.

### Exercice 6 — Choisir les modes
Une bibliothèque C de compression expose, en C : une ouverture qui
fabrique une poignée et la rend par un pointeur de sortie ; une
fonction qui remplit un tampon fourni par l'appelant et écrit sa
longueur utile dans un entier de sortie ; une fermeture qui
détruit la poignée. Écrivez les trois déclarations `extern` TOM
correspondantes, en choisissant le mode de chaque paramètre, et
justifiez chaque choix par la matrice du §13.10. Quel paramètre ne
peut pas recevoir le mode `owned`, et pourquoi ?


---

<!-- Chapitre : 14-compilation.md -->
# Comment TOM compile

## 14.1 Vue d'ensemble : un compilateur en six passes

Un compilateur n'est pas un bloc monolithique qui transformerait du
texte en binaire d'un seul geste. `tomc` est organisé en **six
passes** successives : chacune consomme le résultat de la précédente,
produit une représentation un peu plus élaborée du programme, et peut
rejeter le programme par une famille de diagnostics qui lui est
propre. La [[fig:passes]] résume cette architecture.

@figure: passes | Les six passes de tomc, puis la bifurcation vers les backends.

**Définition.** Une *passe* est une étape complète de traitement qui
parcourt la représentation du programme produite par la passe
précédente et produit la représentation suivante. Règle d'or de
tomc : **une passe ne s'exécute que si les précédentes n'ont produit
aucune erreur**. Si le lexer échoue, le parser ne voit jamais le
fichier ; si le typage échoue, aucun code n'est produit. Les passes 3
et 4 ne modifient jamais l'arbre de syntaxe : elles construisent des
*tables* annexes, indexées par identifiant de nœud, où elles rangent
résolutions et types. L'AST reste la propriété du parser.

Le schéma de la [[fig:passes]] montre les six étapes — lexer, parser,
résolution, typage, vérification, génération — puis la bifurcation :
le backend C11 descend depuis l'AST, les backends LLVM et natif
depuis la TOM-IR, et tous aboutissent à un binaire natif de même
sémantique d'exécution. Le reste du chapitre suit ce schéma de gauche
à droite, puis redescend vers les deux sujets que le schéma ne montre
pas : l'optimisation (ou son absence) et l'auto-hébergement.

## 14.2 Passe 1 : le lexer — du texte aux jetons

**Rôle.** Le *lexer* (analyseur lexical) lit le fichier source comme
un flot de caractères UTF-8 et le découpe en **jetons** : mots-clés,
identifiants, littéraux, opérateurs, et les jetons structurants de
l'indentation significative de TOM (`NEWLINE`, `INDENT`, `DEDENT`).
C'est lui qui reconnaît les littéraux (`1_000`, `0xFF`, `1.0e-9`),
qui élimine les commentaires, et qui rattache à chaque jeton sa
position — fichier, ligne, colonne — que tous les diagnostics
ultérieurs réutiliseront.

**Entrée / sortie.** Entrée : le texte source. Sortie : le flot de
jetons, ou des erreurs de la famille `TOM-LEX-*`.

:::piege Une chaîne non terminée
La faute la plus élémentaire est détectée dès cette passe, avant
toute analyse de structure :

```tomerr
def main() -> Int:
    let s = "abc
    return 0
```

```diag
TOM-LEX-004
```

Le message réel — « chaîne non terminée » — et son aide (« fermer la
chaîne par `"` sur la même ligne ») montrent la grammaire du
diagnostic TOM : position précise, code stable, explication, aide.
:::

Le lexer de tomc est aussi l'outil autonome `tomlex` construit par
le kit ; la commande `tomc` complète l'enchaîne avec les passes
suivantes sans matérialiser le flot de jetons sur disque.

## 14.3 Passe 2 : le parser — des jetons à l'AST

**Rôle.** Le *parser* (analyseur syntaxique) consomme les jetons et
construit l'**arbre de syntaxe abstraite** (AST) du programme : un
arbre de nœuds — déclarations, instructions, expressions — chacun
porteur de la position de son premier jeton. C'est lui qui tranche
les questions de forme : précédences des opérateurs, structure des
blocs indentés, place des clauses (`requires`/`ensures` en tête de
corps, `context`/`effects` en tête de corps de zêta, ligne
`unsafe module` en première ligne significative).

**Entrée / sortie.** Entrée : les jetons. Sortie : l'AST, ou des
erreurs `TOM-PARSE-*` — nous en avons rencontré plusieurs :
`TOM-PARSE-009` (clause de contrat mal placée), `TOM-PARSE-011`
(ligne `unsafe module` mal placée, chapitre 13), `TOM-PARSE-012`
(clause de zêta mal placée, chapitre 15).

Un programme syntaxiquement correct n'est pas encore un programme
correct : à ce stade, `inconnu(1)` est un appel parfaitement formé.
C'est l'affaire de la passe suivante.

## 14.4 Passe 3 : la résolution des noms

**Rôle.** Le *resolver* parcourt l'AST et décide, pour chaque nom
rencontré, **à quelle déclaration il se réfère**. Il construit les
portées, gère le masquage (un `let` peut cacher un nom extérieur),
autorise les références anticipées (une fonction peut appeler une
fonction déclarée plus bas, une déclaration de type est visible dans
tout le fichier), charge les modules importés et leurs noms `pub`,
et rattache le prélude — les fonctions disponibles sans import.
C'est aussi lui qui vérifie l'existence et la forme du `main`.

**Entrée / sortie.** Entrée : l'AST. Sortie : l'AST inchangée, plus
une table associant à chaque nœud-nom la déclaration qu'il désigne ;
ou des erreurs `TOM-NAME-*`.

```tomerr
def main() -> Int:
    return inconnu(1)
```

```diag
TOM-NAME-001
```

Le diagnostic « nom inconnu « inconnu » » est émis par cette passe :
le parser avait accepté l'appel, le resolver constate qu'aucune
déclaration ne porte ce nom. D'autres codes de la famille couvrent
la visibilité (`TOM-NAME-006`, nom non `pub` d'un autre module), les
cycles d'imports (`TOM-NAME-008`), ou, pour les zêtas,
`TOM-NAME-012` (`zeta <nom>` ne désigne pas une zêta).

## 14.5 Passe 4 : le vérificateur de types

**Rôle.** Le *type checker* attribue un type à chaque expression et
vérifie toutes les règles qui en découlent : compatibilité des
opérandes et des affectations, arité des appels, arguments explicites
des appels génériques, exhaustivité des `match`, chemins de retour,
pureté des `pure def`, et la mutabilité — qui a sa propre famille de
diagnostics, `TOM-MUT-*`. Les types sont *internés* : deux types
égaux sont représentés par le même objet interne, et leur égalité se
teste par identité. Les passes 3 et 4 travaillent sur l'ensemble des
modules chargés : déclarations de toutes les unités d'abord, corps
ensuite.

**Entrée / sortie.** Entrée : l'AST et les tables du resolver.
Sortie : les tables de types, ou des erreurs `TOM-TYPE-*` et
`TOM-MUT-*` — la famille la plus fournie du compilateur.

```tomerr
def main() -> Int:
    let x: Int = "bonjour"
    return 0
```

```diag
TOM-TYPE-001
```

```tomerr
def main() -> Int:
    let x = 1
    x = 2
    return x
```

```diag
TOM-MUT-001
```

Le premier programme est rejeté pour incompatibilité de types
(« attendu Int, obtenu String », comme le montre la capture
d'erreur-type des chapitres précédents) ; le second, bien typé, est
rejeté parce que `x` est une liaison immuable : la mutabilité est
une propriété de la liaison, vérifiée dans la même passe.

C'est également la passe 4 qui vérifie les constructions des
chapitres 13 et 15 : types admis des signatures `extern`
(`TOM-TYPE-023`, matrice des modes `TOM-TYPE-031`), appels
confinés aux blocs `unsafe:` (`TOM-TYPE-021`), compositions de zêtas (`TOM-TYPE-025`), effets
déclarés (`TOM-TYPE-024`), injections de `run` (`TOM-TYPE-027`).

## 14.6 Passe 5 : contrats, puis production de l'IR

La passe 5 a deux volets, exécutés dans cet ordre.

**Le vérificateur de contrats.** Pour chaque clause
`requires`/`ensures` de chaque fonction et de chaque zêta, il crée
une *obligation* et tente de la prouver par le prouveur sûr (règles
R1 constantes, R2 intervalles linéaires sur `Int`, R3 conditions
d'un `if` englobant, et depuis la 1.2 R4 intervalles
compositionnels). Les statuts possibles sont `PROVED`,
`RUNTIME_CHECKED` et `FAILED` ; la règle invariante, déjà rencontrée
au chapitre des contrats, est qu'un statut incertain n'est jamais
présenté comme `PROVED`. Un `FAILED` n'est pas bloquant : c'est un
avertissement `TOM-VERIFY-002`, et `tomc` termine avec le code 0 si
le reste compile. Surtout, même `PROVED` ne supprime pas le contrôle
à l'exécution émis par la passe 6.

```tom
def racine_carree(x: Int) -> Int:
    requires x >= 0
    ensures result >= 0
    let mut r = 0
    while (r + 1) * (r + 1) <= x:
        r += 1
    return r

def main() -> Int:
    return racine_carree(17)
```

```cli tomc check --contracts {f}
```

```sortie
racine_carree requires "x >= 0" main.tom:2:5 RUNTIME_CHECKED P2 []
racine_carree ensures "result >= 0" main.tom:3:5 RUNTIME_CHECKED P3 []
```

Les deux obligations restent `RUNTIME_CHECKED` : la boucle échappe
aux règles R1–R3, et le prouveur, honnête, s'abstient.

**La production de l'IR.** Depuis le jalon 0.6, la fin de la passe 5
émet en outre la **TOM-IR** du programme entier (§14.8) : tous les
modules chargés, avec les spécialisations génériques
*monomorphisées* — chaque fonction générique effectivement utilisée
est dupliquée en autant de versions concrètes que de combinaisons
de types rencontrées, avec un plafond de 1024 spécialisations par
programme. Ce n'est pas une septième passe : c'est le second produit
de la passe 5, et seuls les backends LLVM et natif le consomment.

## 14.7 Passe 6 : la génération de code

**Rôle.** La passe 6 abaisse le programme vérifié en code machine,
par l'intermédiaire d'un langage cible : C11 pour le backend par
défaut, LLVM IR pour le backend LLVM, assembleur x86-64 pour le
backend natif (§14.9). Le code produit
s'appuie sur un petit *runtime* C (`tom_runtime.h`) qui fournit les
chaînes à compteur de références, les tableaux à copie à l'écriture,
l'arithmétique vérifiée et les diagnostics d'exécution
`TOM-RUN-*`.

Le backend C11 travaille directement depuis l'AST typée. Son
abaissement évalue les opérandes dans des temporaires, de gauche à
droite, sans exception : l'ordre d'évaluation de TOM est donc
garanti par construction. Les contrôles qui font la sûreté du
langage sont *émis* ici : débordement d'entier (`TOM-RUN-001`),
division par zéro (`TOM-RUN-002`), bornes de tableau
(`TOM-RUN-008`), clauses de contrats (`TOM-RUN-011`).

Si le compilateur C échoue sur le code produit, `tomc` rapporte
`TOM-BUILD-001` et termine avec le code 3. Les codes de sortie de
`tomc` lui-même forment un petit contrat, utile aux scripts :

- `0` : succès (les avertissements n'empêchent pas la compilation) ;
- `1` : erreurs de compilation ;
- `2` : usage incorrect ou fichier illisible ;
- `3` : échec du compilateur C, de l'outillage LLVM ou de
  l'assemblage du backend natif ;
- sous `tomc run`, le code du programme exécuté (`101` pour une
  erreur d'exécution TOM).

## 14.8 La TOM-IR : une forme textuelle SSA sans phi

**Définition.** La *TOM-IR* est la représentation intermédiaire
textuelle de TOM, produite en fin de passe 5 et consommée par les
backends LLVM et natif. Son format est **stable** : même programme, même IR,
octet pour octet — propriété vérifiée par des instantanés dans la
suite de tests. On l'obtient par la commande `tomc ir`.

Sa forme combine deux disciplines :

- les **variables locales vivent dans des emplacements** : chaque
  liaison source reçoit un `%sN = alloc : T` dans le bloc d'entrée,
  et toutes les lectures/écritures passent par `load` et `store` ;
- les **expressions sont en SSA** (*single static assignment*) :
  chaque sous-expression produit une valeur temporaire `%tN`
  nouvelle, jamais réaffectée.

Conséquence directe : l'IR n'a **aucun nœud phi**. Dans les IR SSA
classiques, un phi fusionne, à la jonction de deux branches, les
valeurs qu'une même variable peut y prendre ; ici, la variable est
un emplacement mémoire, les deux branches y écrivent par `store`, et
la jonction lit par `load`. Le prix est quelques accès mémoire que
le backend LLVM élimine ; le gain est un émetteur et un format
nettement plus simples.

Le programme le plus petit qui soit suffit à voir la structure —
en-tête, point d'entrée, un bloc, une constante, un retour :

```tom
def main() -> Int:
    return 0
```

```cli tomc ir {f}
```

```sortie
; TOM-IR 0.6
; source : main.tom

entry @tom_f_main

def @tom_f_main() -> Int:
entry:
    %t1 = const 0 : Int
    ret %t1
```

La [[fig:ir]] montre la même commande sur un programme moins
trivial — une factorielle sous contrat : on y lit les appels
(`call @tom_u0_tom_f_factorielle(...)`), les appels au prélude
(`call @builtin.to_string`, `call @builtin.stdout_write`), les
emplacements des résultats de `stdout_write` et les positions
source (`@8:37`) portées par les instructions qui peuvent échouer.

@figure: ir | La TOM-IR d'une factorielle : emplacements, temporaires SSA et positions source.

Le vocabulaire complet de l'IR tient en quelques familles, décrites
par `spec/ir.md` : constantes et copies d'emplacements
(`const`, `alloc`, `load`, `store`), propriété (`retain`,
`release`, émis exactement aux endroits où le backend C11 retient
et libère), arithmétique vérifiée (`iadd`, `isub`, `imul`, `idiv`,
`imod` et leurs cousines `UInt` et `Float`, avec la position source
en suffixe — depuis la 1.2, les formes suffixées `n`, comme `iaddn`,
sont les variantes *natives* émises par le Proof-Guided Optimization
pour les opérations prouvées sans débordement, voir le chapitre 7),
appels directs et appels de fermetures, constructions
et projections (`make.struct`, `make.variant`, `get.tag`,
`get.field`, `get.index`, `set.field`, `set.index`, `detach` pour la
copie à l'écriture), contrats (`check.contract`) et contrôle (`br`,
`cbr`, `ret`, `unreachable`). Deux détails méritent l'attention :

- les noms sont *manglés* comme dans le backend C11 et préfixés de
  `@` ; les fonctions TOM portent le préfixe `tom_f_` pour ne jamais
  entrer en collision avec les symboles du runtime ;
- les blocs `unsafe:` sont **transparents** dans l'IR : un appel
  `extern` y est un `call` ordinaire vers une déclaration `extern`
  de l'en-tête. La frontière du chapitre 13 est une affaire de
  typage, pas de représentation intermédiaire. De même, l'IR ne
  connaît aucun nœud « zêta » : les `run` y sont déjà abaissés en
  appels (chapitre 15).

:::idee Pourquoi une IR textuelle ?
Parce qu'elle se lit, se compare et se teste. Le format textuel
permet les instantanés octet pour octet, les revues de code du code
*produit*, et un débogage où l'on voit exactement ce que les backends
LLVM et natif recevront. Une IR binaire serait plus compacte et totalement
opaque : pour un compilateur qui se veut auditable, le texte est un
choix, pas un défaut.
:::

## 14.9 Trois backends, une sémantique

Le backend **C11** (défaut) consomme l'AST typée ; le backend
**LLVM** (`--backend llvm`) consomme la TOM-IR, la traduit en LLVM
IR, compile le runtime C en bitcode, lie l'ensemble par
`llvm-link-18` et produit le binaire par `clang-18 -O2`. Un échec
de cet outillage est rapporté `TOM-BUILD-004`, code de sortie 3.
Depuis tomc 2.0.0, un troisième backend, le backend **natif**
(`--backend native`), consomme lui aussi la TOM-IR et la traduit
directement en assembleur x86-64 : c'est l'objet de la section
suivante.

Que plusieurs chemins de génération coexistent est un risque classique :
ils peuvent diverger. La parade de TOM est la **parité
comportementale**, testée par un différentiel : un corpus de
programmes est compilé par les trois backends et leurs sorties —
stdout, stderr, code de sortie — sont comparées octet pour octet.
La [[fig:parite]] en montre le principe sur la factorielle : les
trois binaires affichent le même `3628800`.

@figure: parite | Parité des backends : la même factorielle, compilée en C11, en LLVM et en natif, produit le même résultat.

:::remarque Une divergence assumée, et son correctif
Le fait que le backend C11 descende de l'AST pendant que le backend
LLVM descend de l'IR est une divergence d'architecture assumée
(décision OD-077), maintenue au jalon 1.0 : la parité étant prouvée
par le différentiel, réécrire le backend C11 sur l'IR n'apporterait
aucun gain vérifiable. Elle a néanmoins eu un coût réel : le
correctif 1.1.1 a réparé trois défauts du *chemin d'écriture* de
l'émetteur IR — projection de champ manquante avant rangement,
détachements absents avant les projections d'index intermédiaires,
libération prématurée de l'ancienne valeur — que le backend C11,
qui descend la lvalue directement, n'avait pas. Chacun est couvert
par un test de parité dédié. Leçon du chapitre : les backends ne
sont égaux que là où un différentiel les compare.
:::

### 14.9.1 Le backend natif (tomc 2.0.0)

**Ce qu'il est.** Le backend natif est la nouveauté de tomc
2.0.0 (décembre 2026) — une version majeure du *compilateur*, sans
aucun changement du langage : TOM reste en 1.6, aucune règle,
aucune sémantique, aucun diagnostic existant n'est modifié. Là où
les deux autres backends délèguent la fin du travail à un
compilateur extérieur (le compilateur C du système, ou la chaîne
LLVM), le backend natif traduit lui-même la TOM-IR en
**assembleur x86-64** (syntaxe GAS) ; l'assembleur et l'éditeur de
liens du système n'ont plus qu'à transformer cet assembleur en
exécutable ELF. Il ne vise que Linux x86-64.

**L'utiliser.** L'option est `--backend native`, pour `build`
comme pour `run` :

```shell
tomc build fact.tom --backend native -o fact_nat
```

Et comme chaque backend a son option pour *lire* ce qu'il produit
— `--emit-c` pour C11, `--emit-llvm` pour LLVM —, le natif a la
sienne : `--emit-asm fichier.s` écrit l'assembleur x86-64 émis
depuis la TOM-IR, sans produire d'exécutable. C'est le même
réflexe d'auditabilité que la TOM-IR textuelle : le code machine
final a un texte source, signé par tomc, que l'on peut lire.

**Le refus explicite.** Si une forme de la TOM-IR sort du
périmètre du backend natif, ou si l'assemblage ou l'édition de
liens échoue, la compilation s'arrête sur le diagnostic
`TOM-BUILD-006` — jamais sur un binaire silencieusement faux.
Sa fiche, comme celle de tous les codes, se lit par `tomc explain` :

```tom
def main() -> Int:
    return 0
```

```cli tomc explain TOM-BUILD-006
```

**Sa preuve.** Le backend natif est soumis au même différentiel
que les autres : sur le corpus de référence du kit (186
programmes couvrant tout le langage), ses sorties sont identiques,
octet pour octet, à celles des backends C11 et LLVM. Il passe
aussi l'épreuve de la section 14.12, à sa manière : un `tomc`
compilé par le backend natif recompile le compilateur et régénère
un texte C **identique** à celui de la voie historique
(stageN2.c ≡ stageN3.c ≡ stage2.c). La génération est
déterministe : même programme, même assembleur, à l'octet près.

:::remarque Un défaut trouvé en chemin, et corrigé deux fois
Le chantier du backend natif a mis au jour un défaut que les
programmes courts ne montraient pas : dans les backends qui
consomment la TOM-IR, la traduction des constructions
(`make.struct`, `make.variant`, `make.array`) omettait de libérer
les opérandes — une référence orpheline par construction, invisible
sur un exemple, mais qui a fait échouer par manque de mémoire
l'auto-compilation du compilateur par la voie native. Le défaut
était présent à l'identique dans le backend LLVM ; la version
2.0.0 le corrige dans les deux backends (sur la sonde du kit, la
mémoire du backend LLVM passe de 1 252 Mio à 11 Mio, sortie
inchangée). Leçon, encore : c'est le différentiel — et ici
l'auto-compilation, le plus gros programme TOM disponible — qui a
rendu le défaut visible.
:::

## 14.10 Optimisation : ce que tomc fait, et ne fait pas

Soyons factuels, en ne retenant que ce que la documentation du
compilateur établit.

**Ce que tomc fait.** La monomorphisation supprime le coût des
génériques : il ne reste au niveau du code produit que des fonctions
concrètes et des appels directs. Les chaînes de zêtas sont abaissées
statiquement en appels directs (chapitre 15). Depuis la 1.2, le
prouveur de la passe 5 alimente en outre le **PGO**
(*proof-guided optimization*, décision OD-096) : quand l'absence de
débordement d'une opération entière précise est *formellement
démontrée*, le backend émet l'opération native plutôt que l'aide
vérifiée — les contrôles de contrats, eux, restent toujours
exécutés, et `--no-pgo` désactive l'allègement. Depuis la 1.5, une
couche nommée **TOM Optimizer** (décision OD-099, `spec/optimizer.md`)
formalise l'architecture TOM-IR → TOM Optimizer → backends et ajoute
deux passes sur l'IR : un **pliage de constantes gardé** — une
opération entière vérifiée n'est pliée que si elle ne peut pas
échouer ; `9223372036854775807 + 1` n'est *pas* plié, l'instruction
reste et lèvera TOM-RUN-001 à l'exécution — et une **élimination de
code mort à liste blanche** : blocs inaccessibles, et instructions
inutilisées seulement si elles sont non fautives et sans effet de
bord (jamais une opération vérifiée, jamais un appel, jamais un
`check.contract`). `--no-opt` désactive la couche et rend une IR
strictement identique à celle de la 1.4.0. Enfin, tomc délègue :
le C produit est compilé par le compilateur C du système avec
`-std=c11 -O2 -lm` (variable `TOM_CC`, `cc` par défaut), et le
chemin LLVM lie avec `clang-18 -O2` ; les optimisations de bas
niveau — registres, en ligne — restent celles, éprouvées, des
compilateurs C et LLVM en aval.

**Ce que tomc ne fait pas.** Pas d'inlineur TOM, pas de propagation
de constantes à travers les emplacements, pas d'élimination de
`store` mort, pas de réordonnancement. Et surtout, la règle
permanente du projet : **aucune optimisation ne sacrifie
silencieusement une garantie du langage**. Un contrôle ne disparaît
que sous preuve formelle (PGO) ou parce qu'il est devenu
inatteignable (code mort), jamais par heuristique ; tout ce que
l'Optimizer transforme est validé différentiellement — mêmes
sorties, mêmes codes d'erreur, sur les deux backends, optimiseur
actif ou non (corpus `tests/optimizer/`).

## 14.11 Lire un diagnostic : `tomc explain`

Chaque code de diagnostic est stable et documenté. La commande
`tomc explain` en donne la fiche, sans avoir à ouvrir la
spécification :

```tom
def main() -> Int:
    return 0
```

```cli tomc explain TOM-TYPE-001
```

```sortie
TOM-TYPE-001
  sévérité : erreur
  description : Types incompatibles
  statut : enregistré
```

La fiche donne la sévérité, une description et le statut du code.
Pour les codes riches, elle ajoute l'aide que le diagnostic affiche
aussi au point d'erreur : essayez `tomc explain TOM-TYPE-021` ou
`tomc explain TOM-TYPE-025`, dont les aides résument la règle violée
et la correction attendue. Réflexe à acquérir : devant un code
inconnu, `explain` d'abord, recherche ensuite.

Les familles de codes racontent, à elles seules, l'architecture du
chapitre : `LEX` et `PARSE` pour les passes 1 et 2, `NAME` pour la
passe 3, `TYPE` et `MUT` pour la passe 4, `VERIFY` pour la passe 5,
`BUILD` pour la passe 6 et ses outils, `RUN` pour les erreurs
d'exécution détectées par le code produit, `LINT` pour les
avertissements consultatifs de la commande `tomc lint`, qui
n'influencent ni `check`, ni `build`, ni `run`.

## 14.12 L'auto-hébergement : le compilateur écrit en TOM

Reste la question la plus vertigineuse du kit : tomc peut-il se
compiler lui-même ? La réponse du jalon 1.0 est oui, avec un
périmètre dit honnêtement.

**Le bootstrap C.** Le compilateur de référence, dit *bootstrap*,
est écrit en C11 dans `compiler/`. C'est lui que `make` construit
(`build/tomc`), lui qui couvre tout le langage, et le seul artefact
dont la chaîne d'amorçage suppose l'existence au départ. Il se
reconstruit entièrement depuis ses sources C.

**tomc-sh.** Le second compilateur, `tomc-sh`, est le même
compilateur réécrit en TOM dans `selfhost/` (8 449 lignes : un
module par passe, un module `ast.tom` pour les représentations
partagées, un module `main.tom` pour le pilote). Il ne couvre pas
tout le langage, mais un sous-ensemble défini par `spec/selfhost.md`
et nommé **TOM-SH 1.0** : modules relatifs, `struct`/`enum` non
génériques, `match` complet, opérateur `?`, contrats vérifiés à
l'exécution, le prélude des jalons 0.1 à 0.5. En sont exclus — et
refusés explicitement par le diagnostic `TOM-BUILD-005`, jamais par
un comportement silencieux — les génériques utilisateur, les traits,
les lambdas, la FFI, les imports `std.*`, les zêtas, et le backend
LLVM : tomc-sh n'a qu'un backend, C11, et pas de prouveur de
contrats (toute obligation y reçoit le statut `RUNTIME_CHECKED`,
jamais `PROVED`).

**La chaîne d'amorçage.** Le script `scripts/bootstrap_selfhost.sh`
enchaîne trois compilations des mêmes sources `selfhost/*.tom` :

1. **stage0 → stage1** : le bootstrap C compile tomc-sh et produit
   le binaire `stage1` — tomc-sh compilé par le C ;
2. **stage1 → stage2.c** : `stage1` compile tomc-sh et produit
   `stage2.c`, compilé en binaire `stage2` — tomc-sh compilé par
   lui-même, à une génération ;
3. **stage2 → stage3.c** : `stage2` compile tomc-sh et produit
   `stage3.c`.

**Le point fixe.** La preuve d'auto-hébergement est la comparaison
finale : `stage2.c` et `stage3.c` sont **identiques octet pour
octet** (empreintes SHA-256 égales, publiées au rapport du jalon).
Le compilateur compilé par lui-même régénère exactement le même
code C que le compilateur produit par l'intermédiaire de stage1 :
la fonction « compiler tomc-sh » est un point fixe. Deux preuves
complètent le tableau : stage1 et stage2 produisent le même
`stage2.c`, et un corpus de 32 programmes TOM-SH est compilé et
exécuté par stage2 en parité complète avec le bootstrap (stdout,
stderr, code de sortie).

:::piege Ce que le point fixe ne prouve pas
Le point fixe ne prouve ni que tomc-sh couvre tout TOM (il couvre
TOM-SH, et le dit), ni que les *binaires* stage1 et stage2 sont
identiques : stage1.c, produit par le bootstrap, et stage2.c,
produit par tomc-sh, sont deux textes C différents — deux
compilateurs distincts n'émettent pas le même C — donc leurs
binaires diffèrent. Le critère retenu (décision OD-080) est
l'identité des *sorties* et le point fixe stage2.c ≡ stage3.c :
c'est la propriété vérifiable, et c'est elle qui est testée à
chaque `make test`. Notez aussi un piège de méthode signalé par le
guide d'amorçage : le C généré embarque le chemin de la source tel
qu'il est passé en argument ; comparer deux C produits avec des
formes de chemin différentes donne une fausse divergence sur cette
seule ligne. La chaîne invoque donc toutes ses étapes avec le même
chemin relatif, `selfhost/main.tom`.
:::

:::parallele Python et Haskell, côté compilateurs
CPython est écrit en C et ne se compile pas lui-même ; l'analogue
Python de tomc-sh serait PyPy, un interpréteur Python écrit en
Python (restreint), traduit par une chaîne d'amorçage. GHC, le
compilateur Haskell, est écrit en Haskell et amorcé par une version
antérieure de lui-même : c'est le schéma stage0/stage1 classique,
dont TOM reprend la discipline — un bootstrap de référence, des
étapes nommées, et un critère d'identité publié plutôt qu'une
promesse.
:::

## 14.13 La conformité : la spec contre le compilateur, règle par règle

Un compilateur ne vaut que par l'écart — mesuré — entre ce que sa
spécification promet et ce qu'il fait. TOM entretient cet écart
sous surveillance permanente. La commande `make conformance`
relance la suite complète et des contrôles croisés entre artefacts
(grammaire, spec, livre, backends) : graphe zêta confronté à son
schéma, FFI exercée contre la vraie bibliothèque zlib du système,
exemples de ce livre ré-exécutés par le compilateur courant,
corpus différentiels du PGO et de l'Optimizer.

Depuis la 1.5, la couverture des deux piliers du langage —
contrats et zêtas — est en outre mesurée **règle par règle** : la
matrice de conformité du kit inventorie 174 règles normatives
extraites de la spécification (chaque règle du prouveur, chaque
diagnostic, chaque décision de conception des zêtas) et attribue à
chacune un statut et les cas qui la couvrent : 148 couvertes, 20
partielles, 6 trous — nommés, avec leur raison (bilan après le
correctif 1.5.1, voir ci-dessous). Un contrôle
mécanique échoue si un cas référencé disparaît : la couverture ne
peut pas régresser en silence. La même honnêteté vaut pour les
écarts découverts en chemin : la campagne 1.5 en a consigné trois
entre la spec et le compilateur (dont une règle du prouveur qui ne
tenait pas encore sa promesse sur la division), laissés ouverts et
documentés plutôt que corrigés en douce ou maquillés par un test
complaisant. Le correctif **1.5.1** les a refermés un à un, le
compilateur rejoignant la spec dans les trois cas : la division
et le modulo du prouveur tiennent désormais leur promesse, le
diagnostic des valeurs Zeta interdites est celui que la spec
prescrit, et le plus délicat des trois — un cas limite où le
prouveur démontrait une clause en simplifiant une expression qui
pouvait déborder — a été tranché par un arbitrage explicite :
la spec gagne, le prouveur renonce à cette simplification.
C'est la même discipline que celle des statuts
`PROVED` : ne jamais présenter comme établi ce qui ne l'est pas.

## Résumé

- tomc compile en six passes enchaînées, chacune conditionnée au
  succès des précédentes : lexer (`TOM-LEX-*`), parser
  (`TOM-PARSE-*`), résolution (`TOM-NAME-*`), typage (`TOM-TYPE-*`,
  `TOM-MUT-*`), vérification des contrats puis émission de l'IR
  (`TOM-VERIFY-*`), génération (`TOM-BUILD-*`). L'AST n'est jamais
  modifiée par les passes 3 et 4, qui écrivent dans des tables.
- La TOM-IR, produite en fin de passe 5, est un format textuel
  stable : emplacements pour les variables, SSA pour les
  expressions, aucun nœud phi. `tomc ir` la montre.
- Trois backends partagent une sémantique : C11 depuis l'AST
  (défaut), LLVM et natif depuis l'IR — le natif (2.0.0) émettant
  directement l'assembleur x86-64. Leur égalité est comportementale
  et prouvée par un différentiel, pas par construction.
- L'optimisation propre à TOM est étroite et prouvée : PGO sous
  preuve formelle (1.2), pliage gardé et code mort à liste blanche
  dans la couche TOM Optimizer (1.5), le tout désactivable et
  validé différentiellement ; le reste est délégué à `cc -O2` ou
  `clang -O2`.
- `tomc explain <code>` donne la fiche de tout diagnostic.
- L'auto-hébergement est prouvé par une chaîne stage0 → stage1 →
  stage2 → stage3 et le point fixe stage2.c ≡ stage3.c, sur le
  sous-ensemble TOM-SH 1.0 ; le bootstrap C reste le compilateur de
  référence du langage complet.

## Exercices

### Exercice 1 — Ranger les diagnostics
Pour chacun des programmes fautifs des chapitres précédents dont
vous disposez encore, relevez le code du diagnostic et la passe qui
l'émet. Trouvez un programme qui échoue en passe 1 et un qui
n'échoue qu'en passe 4, et expliquez pourquoi le second ne pouvait
pas être rejeté plus tôt.

### Exercice 2 — Lire une IR
Choisissez un programme de cinq à dix lignes utilisant un `while`
et un `match`. Produisez son IR par `tomc ir`, repérez les
emplacements `%sN`, les temporaires `%tN`, et l'abaissement du
`match` en `get.tag` et sauts conditionnels. Où sont les positions
source, et sur quelles instructions ?

### Exercice 3 — Parité expérimentale
Compilez trois programmes des chapitres précédents avec les trois
backends et comparez stdout, stderr et code de sortie. Incluez un
programme qui échoue à l'exécution (code 101) : le message
`TOM-RUN-*` est-il identique sur les trois binaires ?

### Exercice 4 — Le contrat des codes de sortie
Écrivez un script shell qui distingue, pour une même commande
`tomc`, les cas 0, 1, 2 et 3, et qui, sous `tomc run`, distingue un
code 101 d'un code rendu par le programme. Quels programmes
d'exemple produisent chaque cas ?

### Exercice 5 — Ce que PROVED ne dit pas
Construisez une fonction dont une clause est `PROVED` par
`tomc check --contracts` et une dont la clause reste
`RUNTIME_CHECKED`. Pour la première, montrez expérimentalement que
le contrôle à l'exécution subsiste : que se passe-t-il si vous
modifiez le corps pour violer la clause sans changer la clause ?

### Exercice 6 — Lire l'Optimizer au travail
Sur le programme ci-dessous, produisez l'IR deux fois : `tomc ir`
puis `tomc ir --no-opt`. Relevez (a) le pliage effectué sur
`2 * 30 + 1`, (b) le bloc qui disparaît et pourquoi il était mort,
(c) deux instructions que l'Optimizer n'a *pas* éliminées alors
que leurs résultats semblent inutiles, et la raison de chaque
conservation.

```tom
def aire(l: Int, h: Int) -> Int:
    requires l >= 0 and h >= 0
    return l * h

def main() -> Int:
    let seuil = 2 * 30 + 1
    let double = seuil + seuil
    if double > 100:
        return aire(3, 4)
    return 0
```


---

<!-- Chapitre : 15-zetas.md -->
# Les zêtas

## 15.1 Le problème : des calculs métier enchaînés

Considérez un traitement métier ordinaire — inscrire un utilisateur. Le code s'écrit naturellement comme un enchaînement : *nettoyer* les données reçues, *valider* le résultat (ce qui peut échouer), puis *présenter* l'utilisateur validé. Écrit avec des fonctions ordinaires, cet enchaînement a trois défauts que les chapitres précédents ne traitent pas.

1. **Les dépendances sont implicites.** Si `valide` a besoin d'une
configuration, d'un seuil, d'une base de données, cette ressource arrive par un paramètre noyé parmi d'autres, une variable capturée, ou pire, un état global. En lisant l'appel, on ne voit pas ce que le calcul *requiert*.
2. **Les erreurs se propagent à la main.** Chaque étape qui rend un
`Result` impose un `match` ou un `?` au point d'appel ; la logique d'enchaînement — « continuer seulement si tout va bien » — est réécrite à chaque site, et peut diverger d'un site à l'autre.
3. **L'enchaînement n'a pas de nom.** La suite d'appels vit dans le
corps d'une fonction, anonyme : on ne peut ni la réutiliser comme un tout, ni la décrire (graphe, trace), ni raisonner sur ses effets d'un seul coup d'œil.

**Définition.** Une *zêta* est un **calcul nommé, typé, à un paramètre d'entrée**, déclaré pour être **composé** avec d'autres zêtas en chaînes vérifiées à la compilation, et **exécuté** explicitement. Le système ZÊTA, livré avec tomc 1.1.0, fait des zêtas les unités de *composition architecturale* du programme : les fonctions restent les unités de transformation, les traits les unités d'abstraction, les monades les outils de composition fonctionnelle — les zêtas décrivent comment les calculs s'assemblent.

:::idee Ce qu'une zêta n'est pas
Une zêta n'est ni une fonction (elle ne s'appelle pas), ni un objet (pas de méthodes, pas d'état caché), ni un nœud d'un moteur d'orchestration (il n'y a **aucun runtime d'orchestration** : après compilation, il ne reste que des appels de fonctions). C'est une valeur de *compilation*, de type `Zeta[In, Out]`, éliminée par l'abaissement statique.
:::

## 15.2 Déclarer une zêta

La déclaration ressemble à celle d'une fonction, avec le mot-clé `zeta`, et le retour se fait par `return`, comme partout en TOM :

```tomrun
zeta double(x: Int) -> Int:
    return x * 2

zeta plus_un(x: Int) -> Int:
    return x + 1

def main() -> Int:
    let r = run(zeta double >> zeta plus_un, 20)
    let _r = stdout_write(concat(to_string(r), "\n"))
    return 0
```

```sortie
41
```

Lisez ce programme en entier, il contient déjà tout le vocabulaire :

- `zeta double` et `zeta plus_un` **déclarent** deux calculs ; rien
ne s'exécute à la déclaration ;
- l'expression `zeta double` est une **référence** à la zêta : elle
la désigne sans l'exécuter, et son type est `Zeta[Int, Int]` ;
- `>>` **compose** les deux références en une chaîne
`Zeta[Int, Int]` ;
- `run(chaîne, entrée)` **exécute** la chaîne sur la valeur `20` :
`double` donne 40, `plus_un` donne 41.

En v1, une zêta a **exactement un paramètre** : son entrée, que la composition transmet de valeur en valeur. Un calcul à plusieurs entrées les regroupe dans un `struct`. Il n'y a **pas de zêtas génériques** en v1. Les deux restrictions portent le même diagnostic :

```tomerr
zeta somme(a: Int, b: Int) -> Int:
    return a + b

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-028
```

```tomerr
zeta identite[T](x: T) -> T:
    return x

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-028
```

Le diagnostic de la première précise la parade : « regrouper les entrées dans un « struct », ou n'en garder qu'une ».

:::piege Une zêta ne s'appelle pas
L'erreur la plus naturelle en arrivant des fonctions :

```tomerr
zeta double(x: Int) -> Int:
    return x * 2

def main() -> Int:
    return double(3)
```

```diag
TOM-TYPE-028
```

« La zêta « double » ne s'appelle pas directement », répond le compilateur, qui suggère la forme `run(...)`. Symétriquement, une référence `zeta <nom>` qui ne désigne pas une déclaration de zêta est `TOM-NAME-012`, et une valeur `Zeta` n'est légale qu'en quatre endroits : opérande d'une composition, premier argument de `run`, valeur d'un `let` immuable local ensuite ainsi utilisé, membre droit d'une déclaration `chain`. Ni paramètre de fonction, ni champ de `struct`, ni élément de tableau : la composition est statique, et `TOM-TYPE-028` garde la frontière.
:::

## 15.3 Composition simple : `>>`

**Règle de typage.** Si `a : Zeta[I1, O1]` et `b : Zeta[I2, O2]`, alors `a >> b` exige `O1 == I2` — égalité **exacte** des types, sans aucune conversion implicite — et produit `Zeta[I1, O2]`, dont le contexte est la fusion des contextes (§15.6) et les effets l'union des effets (§15.7). L'opérateur a la précédence 25 et est associatif à gauche : `a >> b >> c` se lit `(a >> b) >> c`.

```tomerr
zeta double(x: Int) -> Int:
    return x * 2

zeta texte(x: String) -> String:
    return x

def main() -> Int:
    let r = run(zeta double >> zeta texte, 3)
    return 0
```

```diag
TOM-TYPE-025
```

Le message réel dit tout : « composition incompatible : l'étape de gauche produit Int, celle de droite attend String en entrée », et l'aide ajoute la parade — aligner exactement les types, ou insérer une zêta de conversion *explicite*. C'est le réflexe TOM, déjà rencontré pour les conversions numériques : ce qui change de type se voit dans le source.

## 15.4 Composition avec propagation : `>>?`

La composition `>>` transmet une valeur ordinaire. Mais les étapes métier échouent : elles rendent `Option[T]` ou `Result[T, E]`. La composition `>>?` est faite pour elles.

**Règle de typage.** `a >>? b` exige que la sortie de `a` soit `Option[T]` ou `Result[T, E]`, et que l'entrée de `b` soit exactement `T`. Le type du résultat suit la règle du `flat_map` des opérations fonctionnelles (chapitre des monades concrètes) : si `b` rend déjà la même monade — un `Option[U]`, ou un `Result[U, E]` de **même erreur** `E` — le résultat est le type de sortie de `b` tel quel ; sinon, la sortie de `b` est enveloppée une fois dans `Option` ou `Result`. Les validations s'enchaînent donc **sans imbrication** : pas de `Result[Result[...]]`.

**Sémantique.** `>>?` *est* le `flat_map` : si `a` produit `None` ou `Err(e)`, `b` n'est **pas exécutée**, et la valeur d'arrêt devient le résultat de la chaîne. Sinon, la charge est transmise à `b`. Les deux opérateurs se mélangent librement ; chacun est vérifié avec sa propre règle.

```tomrun
zeta non_vide(s: String) -> Result[String, String]:
    if byte_len(s) == 0:
        return Err("vide")
    return Ok(s)

zeta assez_long(s: String) -> Result[String, String]:
    if byte_len(s) < 3:
        return Err("trop court")
    return Ok(s)

zeta normalise(s: String) -> String:
    return concat("[", concat(s, "]"))

def main() -> Int:
    let a = run(zeta non_vide >>? zeta assez_long >>? zeta normalise, "tom")
    match a:
        Ok(v):
            let _r = stdout_write(concat(v, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    let b = run(zeta non_vide >>? zeta assez_long >>? zeta normalise, "go")
    match b:
        Ok(v):
            let _s = stdout_write(concat(v, "\n"))
        Err(e):
            let _s = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0
```

```sortie
[tom]
erreur: trop court
```

Sur `"tom"`, les trois étapes s'exécutent. Sur `"go"`, `non_vide` réussit, `assez_long` échoue : `normalise` n'est jamais appelée — nous le *prouverons* par la trace au §15.10, au lieu de le croire.

Notez le second `>>?` : `assez_long` rend un `Result[String, String]` et `normalise` attend un `String` nu. Le `>>?` déballe, transmet, et ré-enveloppe le `String` final en `Result[String, String]` puisque `normalise` ne rend pas elle-même un `Result`. Retenez ce point, il resservira au chapitre 16 : après un `>>?`, la sortie de la chaîne reste un `Option`/`Result` tant que la dernière étape ne l'a pas « refermée » elle-même.

:::piege `>>?` avec une entrée qui n'est pas la charge

```tomerr
zeta divise(x: Int) -> Result[Int, String]:
    return Ok(x)

zeta texte(s: String) -> String:
    return s

def main() -> Int:
    let r = run(zeta divise >>? zeta texte, 3)
    return 0
```

```diag
TOM-TYPE-025
```

« L'entrée de l'étape de droite doit être le type porté par l'Option ou le Result de gauche » : ici la charge est `Int`, et `texte` attend `String`. Même code `TOM-TYPE-025` que pour `>>` : les deux règles de composition partagent le diagnostic.
:::

## 15.5 Nommer une chaîne : `chain`

Une composition utilisée telle quelle dans `run` est anonyme. La déclaration **`chain`**, au niveau fichier, lui donne un nom :

```tomrun
zeta plus_un(x: Int) -> Int:
    return x + 1

zeta double(x: Int) -> Int:
    return x * 2

zeta carre(x: Int) -> Int:
    return x * x

chain calcul = zeta plus_un >> zeta double >> zeta carre

def main() -> Int:
    let r = run(calcul, 3)
    let _r = stdout_write(concat(to_string(r), "\n"))
    return 0
```

```sortie
64
```

Une chaîne nommée s'utilise partout où une valeur `Zeta` est légale, y compris **dans une autre chaîne** — c'est ainsi qu'on factorise les tronçons communs : avec `chain base = zeta double >> zeta plus_un`, on peut déclarer `chain etendue = base >> zeta double` et `chain autre = base >> zeta plus_un`, qui prolongent le même tronçon de deux façons. Une chaîne qui se référence elle-même, directement ou par un cycle de chaînes, est rejetée (`TOM-TYPE-025`). Et une chaîne déclarée n'exécute rien : seul `run` exécute.

Le graphe de cette chaîne `calcul` servira d'exemple au §15.10 ; retenez dès maintenant sa forme JSON, produite par `tomc check --zeta-graph json` sur le programme ci-dessus :

```cli tomc check --zeta-graph json {f}
```

```sortie
{"version": 1, "zetas": [{"name": "plus_un", "module": "main", "input": "Int", "output": "Int", "context": [], "effects": ["Pure"]}, {"name": "double", "module": "main", "input": "Int", "output": "Int", "context": [], "effects": ["Pure"]}, {"name": "carre", "module": "main", "input": "Int", "output": "Int", "context": [], "effects": ["Pure"]}], "chains": [{"name": "calcul", "module": "main", "steps": [{"zeta": "plus_un", "op": ">>"}, {"zeta": "double", "op": ">>"}, {"zeta": "carre", "op": null}]}]}
```

## 15.6 Le contexte : des ressources nommées et injectées

Revenons au premier défaut du §15.1 : les dépendances implicites. ZÊTA les rend explicites par la clause **`context`**, placée en tête du corps de la zêta, avant toute instruction — comme `requires` et `ensures`, avec lesquels elle cohabite librement.

**Définition.** Une *ressource de contexte* est un paramètre immuable supplémentaire de la zêta, déclaré par `context nom: Type` (plusieurs ressources peuvent être séparées par des virgules, et plusieurs clauses sont admises). Dans le corps, la ressource est un nom en portée, au même titre que le paramètre d'entrée. Ce n'est **jamais** une variable globale : c'est une dépendance déclarée.

```tomrun
struct Config:
    facteur: Int

struct Seuil:
    minimum: Int

zeta scale(x: Int) -> Int:
    context cfg: Config
    return x * cfg.facteur

zeta borne(x: Int) -> Int:
    context seuil: Seuil
    if x < seuil.minimum:
        return seuil.minimum
    return x

def main() -> Int:
    let r = run(zeta scale >> zeta borne, 4, cfg = Config(3), seuil = Seuil(20))
    let _r = stdout_write(concat(to_string(r), "\n"))
    return 0
```

```sortie
20
```

Lisez l'exécution : `4 × 3 = 12`, puis `12` relevé au seuil `20`. À la composition, les contextes des étapes sont **fusionnés** par nom : la chaîne `scale >> borne` requiert exactement `{cfg: Config, seuil: Seuil}`. Sa *signature de contexte* est l'ensemble des ressources, rangé en forme normale triée par nom. Deux règles gardent la fusion :

- même nom, même type : une seule ressource, partagée par les
étapes qui la déclarent ;
- même nom, types différents : **conflit**, `TOM-TYPE-026`.

```tomerr
struct A:
    v: Int

struct B:
    v: Int

zeta f(x: Int) -> Int:
    context cfg: A
    return x + cfg.v

zeta g(x: Int) -> Int:
    context cfg: B
    return x + cfg.v

def main() -> Int:
    return run(zeta f >> zeta g, 1, cfg = A(1))
```

```diag
TOM-TYPE-026
```

Le conflit n'attend pas l'exécution : il est détecté à la composition, car fusionner deux exigences incompatibles sous un même nom rendrait l'injection (§15.8) indécidable.

:::piege Une clause `context` mal placée
Comme les contrats, les clauses de tête de corps n'ont qu'une place légale. Dans une fonction ordinaire, ou après une première instruction, la clause est refusée dès l'analyse :

```tomerr
def f(x: Int) -> Int:
    context cfg: Int
    return x

def main() -> Int:
    return 0
```

```diag
TOM-PARSE-012
```
:::

Deux avertissements de lint, consultatifs, complètent le tableau : `TOM-LINT-006` signale une zêta privée jamais référencée, et `TOM-LINT-007` une ressource de contexte déclarée et jamais lue.

## 15.7 Les effets déclarés

Une zêta déclare ses effets par la clause **`effects`**, elle aussi en tête de corps. L'ensemble des catégories est **fermé** : `Pure`, `IO`, `State`, `Database`, `Network`, `Unsafe`.

**Règles.** Sans clause `effects`, une zêta est `Pure` — le défaut le plus strict. Le compilateur calcule les effets *réellement utilisés* par le corps : un appel à une fonction impure produit `IO`, la présence d'un bloc `unsafe:` produit `Unsafe`, un `run` interne produit les effets de la chaîne exécutée. Les effets utilisés doivent être **inclus** dans les effets déclarés, sinon `TOM-TYPE-024`. Un effet déclaré n'a pas à être utilisé.

Ainsi la zêta `affiche` qui écrit sur la sortie standard doit déclarer `effects IO` en tête de corps pour que son `stdout_write` soit admis. Sans la clause, le même corps est rejeté :

```tomerr
zeta affiche(x: Int) -> Int:
    let _r = stdout_write(to_string(x))
    return x

def main() -> Int:
    return run(zeta affiche, 1)
```

```diag
TOM-TYPE-024
```

« La zêta « affiche » utilise l'effet IO sans le déclarer. » Les effets d'une composition sont l'**union** des effets des étapes : un effet `Unsafe` ne disparaît jamais par composition. `Pure` signifie « aucun effet » et ne se combine à rien ; une catégorie inconnue ou `Pure` combiné sont `TOM-TYPE-029` :

```tomerr
zeta f(x: Int) -> Int:
    effects Pure, IO
    return x

def main() -> Int:
    return 0
```

```diag
TOM-TYPE-029
```

:::remarque Honnêteté de la v1 : trois catégories déclaratives
En v1, aucune construction du langage ne *produit* les effets `State`, `Database` et `Network` : il n'existe ni état global, ni bibliothèque standard de base de données ou de réseau. Ces catégories sont **déclaratives** : elles se déclarent, se propagent par composition (l'union les conserve), figurent dans le graphe (§15.10), et documentent l'intention — par exemple une zêta qui interroge une « base » simulée par une ressource de contexte déclarera `effects Database`. Mais le compilateur ne les exige jamais d'un corps, puisqu'aucun corps ne peut les utiliser. Les seuls effets *vérifiés par usage* en v1 sont `IO` et `Unsafe`, plus la propagation des effets des chaînes exécutées par `run`.
:::

Dernier chaînon : dans un `pure def`, `run` n'accepte qu'une chaîne d'effets `Pure` — c'est la règle de pureté ordinaire, `TOM-TYPE-013`, qui s'applique à l'exécution de chaînes comme aux appels.

## 15.8 Exécuter : `run` et les injections nommées

La forme **`run(chaîne, entrée, nom = valeur, ...)`** est le seul point d'exécution d'une zêta. Ce n'est pas une fonction du prélude mais une forme du langage. Ses règles :

- le premier argument doit être de type `Zeta` (référence, chaîne
nommée ou composition) ;
- le second doit avoir **exactement** le type d'entrée de la
chaîne ;
- si le contexte fusionné est non vide, chaque ressource est
fournie par un argument nommé, et l'ensemble des noms fournis doit être **exactement** la signature fusionnée : ni plus, ni moins ;
- le type du résultat est le type de sortie de la chaîne, déterminé
statiquement.

Toute violation est `TOM-TYPE-027`, et le diagnostic nomme la ressource fautive :

```tomerr
struct A:
    v: Int

zeta f(x: Int) -> Int:
    context cfg: A
    return x + cfg.v

def main() -> Int:
    return run(zeta f, 1)
```

```diag
TOM-TYPE-027
```

« Contexte incomplet pour « run » : la ressource « cfg » (A) n'est pas injectée. » Le programme symétrique — injecter `cfg = 3` dans une chaîne sans contexte — donne le même code : « injection « cfg » inconnue ». Il n'existe ni valeur par défaut, ni injection implicite, ni ressource optionnelle : ce qui n'est pas déclaré n'existe pas, et ce qui est déclaré doit être fourni, nommément.

L'exécution est **abaissée statiquement** (chapitre 14) : chaque zêta devient une fonction du backend — paramètre d'entrée, puis ressources de contexte triées par nom — et chaque `run` devient une suite d'appels directs, avec court-circuit sur `None`/`Err` aux étapes `>>?`. Aucun interpréteur de graphe, aucun dispatch dynamique : après compilation, il ne reste que des appels.

## 15.9 Fil rouge : l'inscription d'un utilisateur

Assemblons tout sur l'exemple d'ouverture, en deux temps. Premier temps : un nettoyage pur, `nettoie`, qui enlève les espaces de bord du nom et rend un `Utilisateur` — même type en entrée et en sortie — suivi de la validation, qui peut échouer et rend donc un `Result` :

```tomrun
import std.text

struct Utilisateur:
    nom: String
    age: Int

zeta nettoie(u: Utilisateur) -> Utilisateur:
    return Utilisateur(text.trim_ascii(u.nom), u.age)

zeta valide(u: Utilisateur) -> Result[Utilisateur, String]:
    if byte_len(u.nom) == 0:
        return Err("nom vide")
    if u.age < 0:
        return Err("âge négatif")
    return Ok(u)

def main() -> Int:
    let r = run(zeta nettoie >> zeta valide, Utilisateur("  Ada  ", 36))
    match r:
        Ok(u):
            let _r = stdout_write(concat(u.nom, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0
```

```sortie
Ada
```

Notez le premier opérateur : `nettoie >> valide`, et non `>>?`. `nettoie` rend un `Utilisateur` ordinaire ; c'est `valide` qui introduit le `Result`. La chaîne est donc de type `Zeta[Utilisateur, Result[Utilisateur, String]]`, et le `match` du `main` traite le résultat global.

Troisième étape, la présentation — qui ne doit travailler que sur un utilisateur *validé*, donc derrière un `>>?` :

```tomrun
import std.text

struct Utilisateur:
    nom: String
    age: Int

zeta nettoie(u: Utilisateur) -> Utilisateur:
    return Utilisateur(text.trim_ascii(u.nom), u.age)

zeta valide(u: Utilisateur) -> Result[Utilisateur, String]:
    if byte_len(u.nom) == 0:
        return Err("nom vide")
    if u.age < 0:
        return Err("âge négatif")
    return Ok(u)

zeta presente(u: Utilisateur) -> String:
    return concat(u.nom, concat(" (", concat(to_string(u.age), " ans)")))

chain inscription = zeta nettoie >> zeta valide >>? zeta presente

def main() -> Int:
    let r = run(inscription, Utilisateur("  Ada  ", 36))
    match r:
        Ok(s):
            let _r = stdout_write(concat(s, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0
```

```sortie
Ada (36 ans)
```

La chaîne complète, `nettoie >> valide >>? presente`, est de type `Zeta[Utilisateur, Result[String, String]]` : `presente` rend un `String` nu, que le `>>?` ré-enveloppe en `Result` (règle du §15.4). Si le nom nettoyé était vide, `valide` rendrait `Err("nom vide")` et `presente` ne serait jamais exécutée : c'est exactement la promesse du court-circuit. La chaîne est ici nommée `inscription` : elle devient réutilisable, descriptible par le graphe du §15.10, et c'est sous cette forme qu'elle apparaît à la [[fig:zeta-graphe]].

**Contrats.** Les clauses `requires`/`ensures` s'appliquent aux zêtas sans changement : mêmes obligations, même prouveur, même contrôle à l'exécution (`TOM-RUN-011`), et le rapport `tomc check --contracts` les liste sous le nom de la zêta :

```tom
zeta double(x: Int) -> Int:
    requires x >= 0
    ensures result >= x
    return x * 2

def main() -> Int:
    return run(zeta double, 3)
```

```cli tomc check --contracts {f}
```

```sortie
double requires "x >= 0" main.tom:2:5 RUNTIME_CHECKED P2 []
double ensures "result >= x" main.tom:3:5 RUNTIME_CHECKED P3 []
```

## 15.10 Observer : trace et graphe

Deux outils rendent les chaînes observables, tous deux **à la demande** : sans leurs drapeaux, ils ne coûtent rien.

**La trace.** `tomc run --zeta-trace` (backend C11) instrumente, à la compilation, chaque étape exécutée. Pendant le `run`, chaque étape produit sur **stderr** deux lignes — début, puis fin avec statut et durée mesurée par l'horloge monotone — sans jamais tracer aucune valeur du programme :

```text
zeta-trace: début propre
zeta-trace: fin propre statut=ok duree_ns=3425
```

La [[fig:zeta-trace]] montre la trace réelle de l'exemple « pipeline » du kit (trois étapes de texte : `propre`, `minuscules`, `souligne`). Deux lectures comptent : une étape court-circuitée par `>>?` ne produit **aucune** ligne — c'est la preuve observable du §15.4 — et une étape dont le contrat est violé produit sa ligne de début, puis le diagnostic `TOM-RUN-011` et l'arrêt du programme, sans ligne de fin.

@figure: zeta-trace | Trace d'exécution d'une chaîne : début et fin de chaque étape, sur stderr.

**Le graphe.** `tomc check --zeta-graph dot|json` imprime, après une compilation réussie, le graphe des zêtas et des chaînes du programme — unité d'entrée et modules importés. Le JSON est versionné et déterministe : nous l'avons produit au §15.5 sur la chaîne `calcul`. Chaque zêta y est décrite par son nom, son module, ses types d'entrée et de sortie, son contexte et ses effets ; chaque chaîne déclarée, par son nom, son module et la liste de ses étapes — chacune portant l'opérateur qui la relie à la suivante. Le format DOT, produit par la même commande en variante `dot` sur le même programme, est un `digraph zeta` équivalent — nœuds pour les zêtas et les chaînes, arêtes de la chaîne vers sa première étape puis d'étape en étape :

```text
digraph zeta {
  "plus_un" [shape=box];
  "double" [shape=box];
  "carre" [shape=box];
  "chain:calcul" [shape=ellipse];
  "chain:calcul" -> "plus_un";
  "plus_un" -> "double" [label=">>"];
  "double" -> "carre" [label=">>"];
}
```

La [[fig:zeta-graphe]] visualise, à partir du JSON réellement émis, la chaîne `inscription` du fil rouge : trois boîtes — `nettoie`, `valide`, `presente` — reliées dans l'ordre de la composition déclarée `nettoie >> valide >>? presente`.

@figure: zeta-graphe | Le graphe de la chaîne « inscription », construit à partir du JSON de `tomc check --zeta-graph`.

:::remarque Un écart entre la spec et l'outil, corrigé par la 1.1.2
Vérification faite sur tomc 1.1.1 : le JSON listait alors les étapes d'une chaîne par leurs **noms seuls** (`"steps": ["plus_un", "double", "carre"]`), les arêtes DOT ne portaient **aucune étiquette** d'opérateur, et le champ `module` prévu par la spec n'était pas émis. La spécification (`spec/zeta.md`, §10.2) attendait davantage : des étapes décrites par des objets `{"zeta": ..., "op": ">>"}` et des arêtes DOT « étiquetées par l'opérateur ». À partir du graphe 1.1.1 seul, on ne pouvait donc pas distinguer un `>>` d'un `>>?` — il fallait relire la déclaration de la chaîne. **La version 1.1.2 a mis l'implémentation en conformité** : c'est le format conforme à §10.2 que montrent les exemples de ce chapitre (étapes en objets, opérateur sortant porté par chaque étape et `null` sur la dernière, champ `module`, arêtes DOT étiquetées). Nous conservons la mention de l'écart d'origine : vérifier un outil par la commande plutôt que par sa documentation reste le réflexe que ce livre essaie de transmettre — et c'est un audit de ce type qui a fait corriger l'écart.
:::

## 15.11 Facultativité

ZÊTA est entièrement facultative. Un programme qui ne déclare ni n'utilise aucune zêta compile exactement comme avant : le C émis ne contient **aucun** symbole `tom_zeta` ni auxiliaire d'exécution de chaîne — propriété vérifiée par la suite de tests du compilateur, qui émet le C d'un programme classique et y recherche ces symboles. Réciproquement, un programme à zêtas n'a besoin d'aucune dépendance supplémentaire. Deux limites d'outillage à connaître : la trace n'existe que sur le backend C11, et le compilateur auto-hébergé tomc-sh ne connaît pas ZÊTA (hors sous-ensemble TOM-SH) : il rejette les programmes à zêtas par un diagnostic propre, et le bootstrap C reste le compilateur de référence pour ce chapitre. Le graphe, lui, n'est pas limité à l'unité d'entrée : il inclut aussi les zêtas importées des modules du programme, émises dans l'ordre des modules puis dans l'ordre du source.

:::parallele Haskell : monades et `ReaderT`
Le `>>?` de TOM est le `>>=` (bind) des monades, restreint à `Option` et `Result` et appliqué à des étapes nommées ; le contexte injecté évoque la monade `Reader` (ou le transformateur `ReaderT`), où un environnement en lecture seule est transmis à tout le calcul. Les différences sont les choix de TOM : pas de types d'ordre supérieur (*higher-kinded types*, HKT) — `Zeta[In, Out]` est une sorte dédiée, pas un paramètre de monade —, pas de loi de monade à prouver par l'utilisateur, et une composition **statique** : là où Haskell manipule des valeurs de calcul à l'exécution, une valeur `Zeta` TOM n'existe qu'à la compilation.
:::

:::parallele Python : pipelines et orchestrateurs
En Python, on enchaîne volontiers des fonctions par composition manuelle, ou l'on confie l'ordonnancement à un framework d'orchestration (files de tâches, graphes de dépendances exécutés par un moteur). TOM refuse précisément ce second modèle : **pas de runtime d'orchestration**, pas d'exécution parallèle automatique, pas de cache automatique, pas d'interpréteur permanent de graphes. La chaîne est vérifiée à la compilation — types, contexte, effets — puis abaissée en appels directs. Ce qu'on perd en dynamisme, on le gagne en prévisibilité : le graphe du §15.10 est un *rapport*, pas le plan d'un moteur.
:::

## Résumé

- Une zêta est un calcul nommé à **un** paramètre, déclaré par
`zeta`, référencé par `zeta <nom>` (type `Zeta[In, Out]`, valeur de compilation), jamais appelé directement (`TOM-TYPE-028`), sans génériques en v1.
- `>>` compose des valeurs ordinaires à types exactement égaux ;
`>>?` compose à travers `Option`/`Result` avec la sémantique du `flat_map` : court-circuit, pas d'imbrication (violations : `TOM-TYPE-025`). `chain` nomme une composition au niveau fichier.
- `context` déclare des ressources immuables, fusionnées par nom à
la composition (conflit : `TOM-TYPE-026`) et injectées nommément, exactement, à l'exécution (défaut ou excès : `TOM-TYPE-027`).
- `effects` déclare les effets dans un ensemble fermé ; défaut
`Pure` ; effet utilisé non déclaré : `TOM-TYPE-024`. En v1, `State`, `Database`, `Network` sont déclaratifs ; seuls `IO` et `Unsafe` sont vérifiés par l'usage.
- `run` est le seul point d'exécution ; l'abaissement est statique,
sans runtime d'orchestration. Les contrats s'appliquent aux zêtas.
- `--zeta-trace` et `--zeta-graph` observent sans coût par défaut ;
le graphe, vérifié par la commande, décrit chaque étape par un objet `{"zeta", "op"}` et étiquette les arêtes DOT par l'opérateur, conformément à la spec §10.2 (conforme depuis la 1.1.2 ; la 1.1.1 listait les étapes par noms, sans étiquettes).

## Exercices

### Exercice 1 — Une chaîne de texte
En vous inspirant de l'exemple « pipeline » du kit, écrivez trois zêtas de transformation de `String` (nettoyer, mettre en minuscules, encadrer) et une chaîne nommée. Exécutez-la sur `"  TOM ZÊTA  "` et prédisez la sortie avant de lancer le programme.

### Exercice 2 — Prouver un court-circuit
Reprenez la chaîne de validation du §15.4 et ajoutez une quatrième étape qui affiche un message. À l'aide de `--zeta-trace`, montrez qu'elle n'est pas exécutée quand la deuxième étape échoue, et comptez les lignes de trace dans chaque cas.

### Exercice 3 — Un contexte partagé
Écrivez deux zêtas qui déclarent la **même** ressource (même nom, même type) et une troisième qui en déclare une autre. Composez les trois, déterminez la signature fusionnée, et exécutez avec les injections exactes. Puis changez le type de la ressource dans une seule zêta et relevez le diagnostic.

### Exercice 4 — Effets et pureté
Écrivez une zêta d'effet `IO` et une fonction `pure def` qui tente de l'exécuter par `run`. Relevez le diagnostic, puis rendez le programme correct de deux manières différentes et comparez ce que chaque correction *déclare*.

### Exercice 5 — Lire un graphe
Sur la chaîne de l'exercice 1, produisez `--zeta-graph json` et `--zeta-graph dot`. Quelles informations le graphe donne-t-il que la source ne donne pas d'un coup d'œil ? Quelle information la source donne-t-elle que le graphe ne donne pas ? (Si vous disposez encore d'un tomc 1.1.1, comparez : son graphe ne distinguait pas `>>` de `>>?` ; la 1.1.2 a mis le graphe en conformité avec la spec §10.2.)

### Exercice 6 — Refactoriser le fil rouge
Reprenez l'inscription du §15.9 et ajoutez une étape d'enrichissement qui requiert une ressource de contexte (par exemple un domaine de messagerie par défaut, dans un `struct`). La chaîne reste-t-elle exécutable depuis le même `main` ? Quelles injections faut-il ajouter, et que dit le compilateur si vous les oubliez ?


---

<!-- Chapitre : 16-projet-final.md -->
# Projet final guidé : un analyseur de position d'échecs

## 16.1 Le projet et sa position de départ

Ce dernier chapitre assemble tout le livre dans un seul programme, construit **par étapes** : chaque étape est un programme complet, vérifié, qui étend le précédent. Le projet est un *analyseur de position d'échecs* : il reçoit la description d'une position, la décode, compte les pièces, évalue le matériel et affiche un rapport. À l'étape finale, l'analyse sera organisée en chaîne de zêtas (chapitre 15).

La position de départ est celle de la partie espagnole après **1. e4 e5 2. Cf3 Cc6 3. Fb5 a6** — la position de la [[fig:plateau]]. Aux échecs, une position se décrit par la notation **FEN** (*Forsyth-Edwards Notation*) ; nous n'en utilisons que le premier champ, la *chaîne de placement*, qui décrit les 8 rangées de l'échiquier, de la rangée 8 à la rangée 1, séparées par `/` :

```text
r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R
```

Les règles de lecture sont simples : une lettre désigne une pièce (`P` pion, `N` cavalier, `B` fou, `R` tour, `Q` dame, `K` roi dans la notation anglaise de la FEN ; majuscule = blanc, minuscule = noir), un chiffre désigne un nombre de cases vides consécutives, et chaque rangée décrit exactement 8 cases. Vérifions la première rangée sur la [[fig:plateau]] : `r1bqkbnr` — tour noire, case vide, fou noir, dame noire, roi noir, fou noir, cavalier noir, tour noire. C'est bien la rangée 8 de la position espagnole.

@figure: plateau | La position du projet : partie espagnole après 1. e4 e5 2. Cf3 Cc6 3. Fb5 a6.

:::idee Le programme en cinq étapes
1. Représenter les pièces et l'échiquier (§16.2).
2. Analyser la chaîne de placement, avec ses erreurs (§16.3).
3. Compter les pièces de chaque camp (§16.4).
4. Évaluer le matériel et afficher le rapport complet (§16.5).
5. Organiser l'analyse en chaîne de zêtas (§16.6).

Chaque étape reprend le code de la précédente en l'étendant ; le programme final du §16.6 est l'assemblage complet.
:::

## 16.2 Étape 1 : représenter les pièces

Les pièces sont une énumération fermée de cas : c'est le travail d'un `enum`. Nous distinguons les six types de pièces dans les deux couleurs, plus le cas `Vide` pour une case inoccupée — treize variantes. L'échiquier est un `struct Position` portant un tableau de 64 cases ; la case d'indice `rangée * 8 + colonne`, où la rangée 0 est la rangée 8 de la notation (celle que la chaîne de placement décrit en premier) et la colonne 0 la colonne a. Ainsi e2 — rangée 2, colonne e — est à l'indice `6 * 8 + 4 = 52`, et e7 à l'indice `1 * 8 + 4 = 12`.

```tomrun
import std.text

# Analyseur de position d'échecs : chaîne de placement FEN -> rapport.
enum Piece:
    Vide
    PionB
    CavalierB
    FouB
    TourB
    DameB
    RoiB
    PionN
    CavalierN
    FouN
    TourN
    DameN
    RoiN

struct Position:
    cases: Array[Piece]

struct Rapport:
    effectifs: Array[Int]
    materiel_blancs: Int
    materiel_noirs: Int

pure def pieces_toutes() -> Array[Piece]:
    return [PionB, CavalierB, FouB, TourB, DameB, RoiB, PionN, CavalierN, FouN, TourN, DameN, RoiN]

pure def indice_piece(p: Piece) -> Int:
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if pieces[i] == p:
            return i
        i += 1
    return -1

pure def compter(pos: Position) -> Array[Int]:
    let mut eff = array_new[Int]()
    let mut i = 0
    while i < 12:
        eff = array_push[Int](eff, 0)
        i += 1
    let mut k = 0
    while k < 64:
        let idx = indice_piece(pos.cases[k])
        if idx >= 0:
            eff[idx] = eff[idx] + 1
        k += 1
    return eff


pure def nom_piece(p: Piece) -> String:
    if p == Vide:
        return "."
    let i = indice_piece(p)
    return text.slice("PCFTDRpcftdr", i, 1)

pure def position_vide() -> Position:
    let mut cases = array_new[Piece]()
    let mut i = 0
    while i < 64:
        cases = array_push[Piece](cases, Vide)
        i += 1
    return Position(cases)

def main() -> Int:
    let mut pos = position_vide()
    pos.cases[52] = PionB
    pos.cases[12] = PionN
    let _a = stdout_write(concat("cases : ", concat(to_string(array_len[Piece](pos.cases)), "\n")))
    let _b = stdout_write(concat("e2 : ", concat(nom_piece(pos.cases[52]), "\n")))
    let _c = stdout_write(concat("e7 : ", concat(nom_piece(pos.cases[12]), "\n")))
    return 0
```

```sortie
cases : 64
e2 : P
e7 : p
```

Trois choix méritent un commentaire. D'abord, `Position` a une *sémantique de valeur* : `let mut pos = position_vide()` reçoit sa propre copie, et l'écriture `pos.cases[52] = PionB` détache le tableau avant de le modifier (copie à l'écriture) — aucun autre tableau ne sera affecté. Ensuite, le programme pose dès maintenant la *table de correspondance* du projet : `pieces_toutes()` énumère les douze pièces dans un ordre fixe (blancs puis noirs ; pion, cavalier, fou, tour, dame, roi), et `indice_piece` retrouve la position d'une pièce dans cette table par l'égalité structurelle des `enum` — ou rend `-1` pour `Vide`, absent de la table. Enfin, `nom_piece` combine cet indice avec la chaîne `"PCFTDRpcftdr"` : la lettre française d'une pièce est le caractère de même rang, extrait par `text.slice(chaîne, début, longueur)`. Les lettres FEN anglaises auront leur propre table à l'étape 2, alignée sur la même table de pièces.

## 16.3 Étape 2 : analyser la chaîne de placement

Analyser (*parser*) la chaîne est un parcours caractère par caractère. TOM n'indexe pas les chaînes directement, mais le prélude offre `byte_at(s, i) -> Int`, le code de l'octet à la position `i` — suffisant ici, car la chaîne de placement est purement ASCII : `/` vaut 47 et les chiffres `1` à `8` valent 49 à 56. Pour les lettres, plutôt que douze comparaisons de codes, `piece_depuis_code` cherche le code dans la table `"PNBRQKpnbrqk"` — les lettres FEN dans le même ordre que `pieces_toutes()` — et rend la pièce de même rang ; un code absent de la table est une lettre inconnue.

La fonction `analyser` rend un `Result[Position, String]` : l'analyse peut échouer, et l'échec fait partie du contrat. Les erreurs détectées sont : une rangée incomplète au moment d'un `/`, une rangée de plus de 8 cases, plus de 8 rangées, une lettre inconnue (déléguée à `piece_depuis_code`, elle aussi en `Result`), et une chaîne qui ne décrit pas exactement 8 rangées de 8 cases à la fin du parcours. Le programme de l'étape ajoute `piece_depuis_code`, `analyser` et la fonction `nom_piece` de l'étape 1, et son `main` éprouve l'analyseur sur la position du projet puis sur une chaîne tronquée :

```tomrun
import std.text

# Analyseur de position d'échecs : chaîne de placement FEN -> rapport.
enum Piece:
    Vide
    PionB
    CavalierB
    FouB
    TourB
    DameB
    RoiB
    PionN
    CavalierN
    FouN
    TourN
    DameN
    RoiN

struct Position:
    cases: Array[Piece]

struct Rapport:
    effectifs: Array[Int]
    materiel_blancs: Int
    materiel_noirs: Int

pure def pieces_toutes() -> Array[Piece]:
    return [PionB, CavalierB, FouB, TourB, DameB, RoiB, PionN, CavalierN, FouN, TourN, DameN, RoiN]

pure def piece_depuis_code(code: Int) -> Result[Piece, String]:
    let lettres = "PNBRQKpnbrqk"
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if byte_at(lettres, i) == code:
            return Ok(pieces[i])
        i += 1
    return Err("lettre inconnue")

pure def analyser(placement: String) -> Result[Position, String]:
    let mut cases = array_new[Piece]()
    let mut i = 0
    while i < 64:
        cases = array_push[Piece](cases, Vide)
        i += 1
    let mut rangee = 0
    let mut colonne = 0
    let mut k = 0
    let n = byte_len(placement)
    while k < n:
        let code = byte_at(placement, k)
        if code == 47:
            if colonne != 8:
                return Err("rangée incomplète avant /")
            rangee += 1
            colonne = 0
            if rangee > 7:
                return Err("trop de rangées")
        elif code >= 49 and code <= 56:
            colonne += code - 48
            if colonne > 8:
                return Err("rangée trop longue")
        else:
            if colonne >= 8:
                return Err("rangée trop longue")
            match piece_depuis_code(code):
                Ok(p):
                    cases[rangee * 8 + colonne] = p
                    colonne += 1
                Err(e):
                    return Err(e)
        k += 1
    if rangee != 7 or colonne != 8:
        return Err("la chaîne ne décrit pas 8 rangées de 8 cases")
    return Ok(Position(cases))


pure def indice_piece(p: Piece) -> Int:
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if pieces[i] == p:
            return i
        i += 1
    return -1

pure def compter(pos: Position) -> Array[Int]:
    let mut eff = array_new[Int]()
    let mut i = 0
    while i < 12:
        eff = array_push[Int](eff, 0)
        i += 1
    let mut k = 0
    while k < 64:
        let idx = indice_piece(pos.cases[k])
        if idx >= 0:
            eff[idx] = eff[idx] + 1
        k += 1
    return eff


pure def nom_piece(p: Piece) -> String:
    if p == Vide:
        return "."
    let i = indice_piece(p)
    return text.slice("PCFTDRpcftdr", i, 1)

def main() -> Int:
    let fen = "r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R"
    match analyser(fen):
        Ok(pos):
            let _a = stdout_write(concat("position acceptée : ", concat(to_string(array_len[Piece](pos.cases)), " cases\n")))
            let _b = stdout_write(concat("b5 : ", concat(nom_piece(pos.cases[25]), "\n")))
        Err(e):
            let _a = stdout_write(concat("erreur : ", concat(e, "\n")))
    match analyser("r1bq/8"):
        Ok(pos):
            let _c = stdout_write("acceptée à tort\n")
        Err(e):
            let _c = stdout_write(concat("chaîne refusée : ", concat(e, "\n")))
    return 0
```

```sortie
position acceptée : 64 cases
b5 : F
chaîne refusée : rangée incomplète avant /
```

La case b5 — rangée 5, colonne b, indice `3 * 8 + 1 = 25` — contient bien le fou blanc qui vient de jouer Fb5. Notez la discipline du parcours : `colonne` et `rangee` ne sont jamais utilisés comme indices avant d'avoir été validés, et l'écriture `cases[rangee * 8 + colonne] = p` n'a lieu que lorsque `colonne < 8` est établi. L'accès hors bornes resterait de toute façon intercepté (`TOM-RUN-008`), mais un analyseur correct n'a pas à s'en remettre au garde-fou.

:::piege Pourquoi pas un simple découpage par `/` ?
Il serait tentant de découper la chaîne en rangées puis de traiter chaque rangée séparément. Mais les erreurs intéressantes sont précisément *entre* les rangées (une rangée de 7 cases suivie d'un `/` semble localement correcte si l'on ne compte pas) et *dans* les rangées (un chiffre qui déborde). Le parcours unique, avec ses deux compteurs et ses contrôles à chaque caractère, détecte chaque erreur au caractère qui la commet — et son message dit lequel.
:::

## 16.4 Étape 3 : compter les pièces

Compter, c'est projeter chaque case sur l'indice de compteur que `indice_piece` a défini à l'étape 1 : les douze pièces sur `0..11` (0 à 5 : les blancs, 6 à 11 : les noirs) et `Vide` sur `-1`, donc ignorée. `compter` parcourt les 64 cases et incrémente le compteur correspondant :

```tomrun
import std.text

# Analyseur de position d'échecs : chaîne de placement FEN -> rapport.
enum Piece:
    Vide
    PionB
    CavalierB
    FouB
    TourB
    DameB
    RoiB
    PionN
    CavalierN
    FouN
    TourN
    DameN
    RoiN

struct Position:
    cases: Array[Piece]

struct Rapport:
    effectifs: Array[Int]
    materiel_blancs: Int
    materiel_noirs: Int

pure def pieces_toutes() -> Array[Piece]:
    return [PionB, CavalierB, FouB, TourB, DameB, RoiB, PionN, CavalierN, FouN, TourN, DameN, RoiN]

pure def piece_depuis_code(code: Int) -> Result[Piece, String]:
    let lettres = "PNBRQKpnbrqk"
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if byte_at(lettres, i) == code:
            return Ok(pieces[i])
        i += 1
    return Err("lettre inconnue")

pure def analyser(placement: String) -> Result[Position, String]:
    let mut cases = array_new[Piece]()
    let mut i = 0
    while i < 64:
        cases = array_push[Piece](cases, Vide)
        i += 1
    let mut rangee = 0
    let mut colonne = 0
    let mut k = 0
    let n = byte_len(placement)
    while k < n:
        let code = byte_at(placement, k)
        if code == 47:
            if colonne != 8:
                return Err("rangée incomplète avant /")
            rangee += 1
            colonne = 0
            if rangee > 7:
                return Err("trop de rangées")
        elif code >= 49 and code <= 56:
            colonne += code - 48
            if colonne > 8:
                return Err("rangée trop longue")
        else:
            if colonne >= 8:
                return Err("rangée trop longue")
            match piece_depuis_code(code):
                Ok(p):
                    cases[rangee * 8 + colonne] = p
                    colonne += 1
                Err(e):
                    return Err(e)
        k += 1
    if rangee != 7 or colonne != 8:
        return Err("la chaîne ne décrit pas 8 rangées de 8 cases")
    return Ok(Position(cases))


pure def indice_piece(p: Piece) -> Int:
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if pieces[i] == p:
            return i
        i += 1
    return -1

pure def compter(pos: Position) -> Array[Int]:
    let mut eff = array_new[Int]()
    let mut i = 0
    while i < 12:
        eff = array_push[Int](eff, 0)
        i += 1
    let mut k = 0
    while k < 64:
        let idx = indice_piece(pos.cases[k])
        if idx >= 0:
            eff[idx] = eff[idx] + 1
        k += 1
    return eff

def main() -> Int:
    let fen = "r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R"
    match analyser(fen):
        Ok(pos):
            let eff = compter(pos)
            let _a = stdout_write(concat("pions blancs : ", concat(to_string(eff[0]), "\n")))
            let _b = stdout_write(concat("cavaliers noirs : ", concat(to_string(eff[7]), "\n")))
            let _c = stdout_write(concat("dames : ", concat(to_string(eff[4]), concat(" / ", concat(to_string(eff[10]), "\n")))))
        Err(e):
            let _a = stdout_write(concat("erreur : ", concat(e, "\n")))
    return 0
```

```sortie
pions blancs : 8
cavaliers noirs : 2
dames : 1 / 1
```

Le tableau d'effectifs `Array[Int]` de 12 compteurs est notre format d'échange pour la suite : simple, d'accès direct, et produit par une fonction `pure` — `compter` ne fait que lire la position. Faites le compte à la main sur la [[fig:plateau]] : les blancs ont perdu aucune pièce (8 pions, 2 cavaliers, 2 fous, 2 tours, 1 dame, 1 roi = 16 pièces), et les noirs non plus — le pion a6 est le pion a7 avancé, pas une pièce supplémentaire.

## 16.5 Étape 4 : évaluer le matériel et afficher le rapport

L'évaluation la plus ancienne des échecs est le *matériel* : chaque type de pièce vaut un nombre de points — pion 100, cavalier 300, fou 300, tour 500, dame 900, roi 0 (le roi ne se capture pas ; sa « valeur » matérielle est nulle par convention). La fonction `valeur_indice` donne la valeur d'un indice de compteur, `evaluer` produit un `struct Rapport` (les effectifs et les deux totaux), et `presenter` met le rapport en texte : lignes d'effectifs, nombre de pièces, matériels, balance signée (blancs moins noirs) et avantage en clair. Le `main` enchaîne les trois fonctions par un `match` sur le résultat de l'analyse :

```tomrun
import std.text

# Analyseur de position d'échecs : chaîne de placement FEN -> rapport.
enum Piece:
    Vide
    PionB
    CavalierB
    FouB
    TourB
    DameB
    RoiB
    PionN
    CavalierN
    FouN
    TourN
    DameN
    RoiN

struct Position:
    cases: Array[Piece]

struct Rapport:
    effectifs: Array[Int]
    materiel_blancs: Int
    materiel_noirs: Int

pure def pieces_toutes() -> Array[Piece]:
    return [PionB, CavalierB, FouB, TourB, DameB, RoiB, PionN, CavalierN, FouN, TourN, DameN, RoiN]

pure def piece_depuis_code(code: Int) -> Result[Piece, String]:
    let lettres = "PNBRQKpnbrqk"
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if byte_at(lettres, i) == code:
            return Ok(pieces[i])
        i += 1
    return Err("lettre inconnue")

pure def analyser(placement: String) -> Result[Position, String]:
    let mut cases = array_new[Piece]()
    let mut i = 0
    while i < 64:
        cases = array_push[Piece](cases, Vide)
        i += 1
    let mut rangee = 0
    let mut colonne = 0
    let mut k = 0
    let n = byte_len(placement)
    while k < n:
        let code = byte_at(placement, k)
        if code == 47:
            if colonne != 8:
                return Err("rangée incomplète avant /")
            rangee += 1
            colonne = 0
            if rangee > 7:
                return Err("trop de rangées")
        elif code >= 49 and code <= 56:
            colonne += code - 48
            if colonne > 8:
                return Err("rangée trop longue")
        else:
            if colonne >= 8:
                return Err("rangée trop longue")
            match piece_depuis_code(code):
                Ok(p):
                    cases[rangee * 8 + colonne] = p
                    colonne += 1
                Err(e):
                    return Err(e)
        k += 1
    if rangee != 7 or colonne != 8:
        return Err("la chaîne ne décrit pas 8 rangées de 8 cases")
    return Ok(Position(cases))


pure def indice_piece(p: Piece) -> Int:
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if pieces[i] == p:
            return i
        i += 1
    return -1

pure def compter(pos: Position) -> Array[Int]:
    let mut eff = array_new[Int]()
    let mut i = 0
    while i < 12:
        eff = array_push[Int](eff, 0)
        i += 1
    let mut k = 0
    while k < 64:
        let idx = indice_piece(pos.cases[k])
        if idx >= 0:
            eff[idx] = eff[idx] + 1
        k += 1
    return eff

pure def valeur_indice(idx: Int) -> Int:
    if idx == 0 or idx == 6:
        return 100
    if idx == 1 or idx == 2 or idx == 7 or idx == 8:
        return 300
    if idx == 3 or idx == 9:
        return 500
    if idx == 4 or idx == 10:
        return 900
    return 0

pure def evaluer(pos: Position) -> Rapport:
    let eff = compter(pos)
    let mut mb = 0
    let mut mn = 0
    let mut i = 0
    while i < 6:
        mb += eff[i] * valeur_indice(i)
        mn += eff[i + 6] * valeur_indice(i + 6)
        i += 1
    return Rapport(eff, mb, mn)

pure def ligne_effectifs(titre: String, eff: Array[Int], base: Int) -> String:
    let noms = "PCFTDR"
    let mut s = concat(titre, ":")
    let mut i = 0
    while i < 6:
        s = concat(s, concat(" ", concat(text.slice(noms, i, 1), concat("=", to_string(eff[base + i])))))
        i += 1
    return s

pure def presenter(r: Rapport) -> String:
    let balance = r.materiel_blancs - r.materiel_noirs
    let mut avantage = "matériel égal"
    if balance > 0:
        avantage = concat("avantage blancs : +", to_string(balance))
    if balance < 0:
        avantage = concat("avantage noirs : ", to_string(balance))
    let mut total_b = 0
    let mut total_n = 0
    let mut i = 0
    while i < 6:
        total_b += r.effectifs[i]
        total_n += r.effectifs[i + 6]
        i += 1
    let mut s = ligne_effectifs("Blancs", r.effectifs, 0)
    s = concat(s, concat("\n", ligne_effectifs("Noirs", r.effectifs, 6)))
    s = concat(s, concat("\nPièces : ", concat(to_string(total_b), concat(" blancs, ", concat(to_string(total_n), " noirs")))))
    s = concat(s, concat("\nMatériel blancs : ", to_string(r.materiel_blancs)))
    s = concat(s, concat("\nMatériel noirs : ", to_string(r.materiel_noirs)))
    s = concat(s, concat("\nBalance : ", to_string(balance)))
    s = concat(s, concat("\n", avantage))
    return s


def main() -> Int:
    let fen = "r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R"
    match analyser(fen):
        Ok(pos):
            let _a = stdout_write(concat(presenter(evaluer(pos)), "\n"))
        Err(e):
            let _a = stdout_write(concat("erreur d'analyse : ", concat(e, "\n")))
    return 0
```

```sortie
Blancs: P=8 C=2 F=2 T=2 D=1 R=1
Noirs: P=8 C=2 F=2 T=2 D=1 R=1
Pièces : 16 blancs, 16 noirs
Matériel blancs : 3900
Matériel noirs : 3900
Balance : 0
matériel égal
```

Le rapport confirme le comptage manuel : 16 pièces de chaque côté, `8×100 + 2×300 + 2×300 + 2×500 + 900 = 3900` points partout, balance nulle — après 3...a6, le matériel est rigoureusement égal, ce que tout joueur d'espagnole sait, et que notre programme *démontre* désormais. La sortie est déterministe : même entrée, même rapport, octet pour octet. C'est la sortie de référence du projet ; l'étape 5 devra la reproduire à l'identique.

:::remarque Ce que cette évaluation ne sait pas
Le matériel n'est qu'une composante de l'évaluation d'une position : il ignore la structure de pions, la mobilité, la sécurité des rois, le contrôle du centre. Notre `evaluer` est volontairement le plus simple possible — c'est un projet de fin de livre de *langage*, pas un moteur d'échecs. Les exercices proposent des extensions dans cette direction.
:::

## 16.6 Étape 5 : couronnement — l'analyse en chaîne de zêtas

Il reste à donner à l'analyse sa forme architecturale. Les trois temps du programme — analyser (peut échouer), évaluer (pur), présenter (pur) — sont trois zêtas :

- `analyse : Zeta[String, Result[Position, String]]`, qui délègue à `analyser` ;
- `evaluation : Zeta[Position, Rapport]`, qui délègue à `evaluer` ;
- `presentation : Zeta[Rapport, String]`, qui délègue à `presenter`.

La composition doit traverser le `Result` de la première étape : c'est un `>>?`. Mais attention au second opérateur — c'est le piège annoncé au chapitre 15 :

:::piege `>>?` puis `>>` ne suffit pas
On écrirait volontiers `analyse >>? evaluation >> presentation`. Le compilateur refuse, et il a raison : après `analyse >>? evaluation`, la sortie de la chaîne est `Result[Rapport, String]` — `evaluation` rend un `Rapport` nu, que le `>>?` a enveloppé. L'étape `presentation` attend un `Rapport`, pas un `Result[Rapport, String]` ; la composition simple `>>` exige l'égalité exacte et échoue :

```tomerr
struct Position:
    cases: Array[Piece]

enum Piece:
    Vide

struct Rapport:
    effectifs: Array[Int]

zeta analyse(placement: String) -> Result[Position, String]:
    return Err("invalide")

zeta evaluation(pos: Position) -> Rapport:
    return Rapport(array_new[Int]())

zeta presentation(r: Rapport) -> String:
    return ""

def main() -> Int:
    let r = run(zeta analyse >>? zeta evaluation >> zeta presentation, "x")
    return 0
```

```diag
TOM-TYPE-025
```

La correction est d'un caractère : le second opérateur est aussi un `>>?`, qui déballe le `Result[Rapport, String]`, transmet le `Rapport` à `presentation`, et ré-enveloppe son `String` en `Result[String, String]`. Règle pratique : tant qu'une chaîne est « dans » un `Result`, chaque étape suivante se branche par `>>?`.
:::

Voici donc le programme complet et final du projet — les étapes 1 à 4, couronnées par les trois zêtas, la chaîne nommée `chaine_analyse` et son exécution par `run` :

```tomrun
import std.text

# Analyseur de position d'échecs : chaîne de placement FEN -> rapport.
enum Piece:
    Vide
    PionB
    CavalierB
    FouB
    TourB
    DameB
    RoiB
    PionN
    CavalierN
    FouN
    TourN
    DameN
    RoiN

struct Position:
    cases: Array[Piece]

struct Rapport:
    effectifs: Array[Int]
    materiel_blancs: Int
    materiel_noirs: Int

pure def pieces_toutes() -> Array[Piece]:
    return [PionB, CavalierB, FouB, TourB, DameB, RoiB, PionN, CavalierN, FouN, TourN, DameN, RoiN]

pure def piece_depuis_code(code: Int) -> Result[Piece, String]:
    let lettres = "PNBRQKpnbrqk"
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if byte_at(lettres, i) == code:
            return Ok(pieces[i])
        i += 1
    return Err("lettre inconnue")

pure def analyser(placement: String) -> Result[Position, String]:
    let mut cases = array_new[Piece]()
    let mut i = 0
    while i < 64:
        cases = array_push[Piece](cases, Vide)
        i += 1
    let mut rangee = 0
    let mut colonne = 0
    let mut k = 0
    let n = byte_len(placement)
    while k < n:
        let code = byte_at(placement, k)
        if code == 47:
            if colonne != 8:
                return Err("rangée incomplète avant /")
            rangee += 1
            colonne = 0
            if rangee > 7:
                return Err("trop de rangées")
        elif code >= 49 and code <= 56:
            colonne += code - 48
            if colonne > 8:
                return Err("rangée trop longue")
        else:
            if colonne >= 8:
                return Err("rangée trop longue")
            match piece_depuis_code(code):
                Ok(p):
                    cases[rangee * 8 + colonne] = p
                    colonne += 1
                Err(e):
                    return Err(e)
        k += 1
    if rangee != 7 or colonne != 8:
        return Err("la chaîne ne décrit pas 8 rangées de 8 cases")
    return Ok(Position(cases))


pure def indice_piece(p: Piece) -> Int:
    let pieces = pieces_toutes()
    let mut i = 0
    while i < 12:
        if pieces[i] == p:
            return i
        i += 1
    return -1

pure def compter(pos: Position) -> Array[Int]:
    let mut eff = array_new[Int]()
    let mut i = 0
    while i < 12:
        eff = array_push[Int](eff, 0)
        i += 1
    let mut k = 0
    while k < 64:
        let idx = indice_piece(pos.cases[k])
        if idx >= 0:
            eff[idx] = eff[idx] + 1
        k += 1
    return eff

pure def valeur_indice(idx: Int) -> Int:
    if idx == 0 or idx == 6:
        return 100
    if idx == 1 or idx == 2 or idx == 7 or idx == 8:
        return 300
    if idx == 3 or idx == 9:
        return 500
    if idx == 4 or idx == 10:
        return 900
    return 0

pure def evaluer(pos: Position) -> Rapport:
    let eff = compter(pos)
    let mut mb = 0
    let mut mn = 0
    let mut i = 0
    while i < 6:
        mb += eff[i] * valeur_indice(i)
        mn += eff[i + 6] * valeur_indice(i + 6)
        i += 1
    return Rapport(eff, mb, mn)

pure def ligne_effectifs(titre: String, eff: Array[Int], base: Int) -> String:
    let noms = "PCFTDR"
    let mut s = concat(titre, ":")
    let mut i = 0
    while i < 6:
        s = concat(s, concat(" ", concat(text.slice(noms, i, 1), concat("=", to_string(eff[base + i])))))
        i += 1
    return s

pure def presenter(r: Rapport) -> String:
    let balance = r.materiel_blancs - r.materiel_noirs
    let mut avantage = "matériel égal"
    if balance > 0:
        avantage = concat("avantage blancs : +", to_string(balance))
    if balance < 0:
        avantage = concat("avantage noirs : ", to_string(balance))
    let mut total_b = 0
    let mut total_n = 0
    let mut i = 0
    while i < 6:
        total_b += r.effectifs[i]
        total_n += r.effectifs[i + 6]
        i += 1
    let mut s = ligne_effectifs("Blancs", r.effectifs, 0)
    s = concat(s, concat("\n", ligne_effectifs("Noirs", r.effectifs, 6)))
    s = concat(s, concat("\nPièces : ", concat(to_string(total_b), concat(" blancs, ", concat(to_string(total_n), " noirs")))))
    s = concat(s, concat("\nMatériel blancs : ", to_string(r.materiel_blancs)))
    s = concat(s, concat("\nMatériel noirs : ", to_string(r.materiel_noirs)))
    s = concat(s, concat("\nBalance : ", to_string(balance)))
    s = concat(s, concat("\n", avantage))
    return s

zeta analyse(placement: String) -> Result[Position, String]:
    return analyser(placement)

zeta evaluation(pos: Position) -> Rapport:
    return evaluer(pos)

zeta presentation(r: Rapport) -> String:
    return presenter(r)

chain chaine_analyse = zeta analyse >>? zeta evaluation >>? zeta presentation

def main() -> Int:
    let fen = "r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R"
    let r = run(chaine_analyse, fen)
    match r:
        Ok(s):
            let _r = stdout_write(concat(s, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur d'analyse : ", concat(e, "\n")))
    return 0
```

```sortie
Blancs: P=8 C=2 F=2 T=2 D=1 R=1
Noirs: P=8 C=2 F=2 T=2 D=1 R=1
Pièces : 16 blancs, 16 noirs
Matériel blancs : 3900
Matériel noirs : 3900
Balance : 0
matériel égal
```

La sortie est **identique**, ligne pour ligne, à celle de l'étape 4 : la réorganisation en zêtas n'a rien changé au calcul, seulement à son architecture. Et cette architecture se laisse observer : `tomc run --zeta-trace` montrerait les trois étapes s'exécuter dans l'ordre (`analyse`, `evaluation`, `presentation`), et sur une chaîne invalide, la trace s'arrêterait après `analyse` — le court-circuit du `>>?`, visible. Le programme, compilé par le backend C11 ou par le backend LLVM, produit le même rapport sur les deux chemins.

:::idee Ce que le projet a mobilisé
Relisez le programme final comme une table des matières du livre : un `enum` et un `struct` à sémantique de valeur, un tableau à copie à l'écriture, des fonctions `pure` annoncées et vérifiées, un `Result` qui porte les erreurs d'analyse sans exception, des `match` exhaustifs, une évaluation par des fonctions composées à la main — puis, au-dessus, des zêtas qui nomment l'enchaînement, le typent et le rendent observable. Chaque couche a été introduite pour résoudre le problème de la couche précédente ; aucune n'est décorative.
:::

:::parallele Et en Python ? Et en Haskell ?
Le même programme en Python tiendrait en quelques lignes de compréhension de listes et un dictionnaire de valeurs — plus bref, mais l'analyse y accepterait silencieusement une rangée de 9 cases jusqu'à ce qu'un accès explose, et rien n'y distinguerait les fonctions pures des autres. En Haskell, on écrirait naturellement `analyser` en `Either String Position` et la chaîne finale en composition de Kleisli (`>=>`), l'analogue exact de nos `>>?` — au prix des types d'ordre supérieur que TOM a refusés. La version TOM est la plus longue des trois ; c'est aussi la seule où chaque erreur du projet — chaîne invalide, composition incompatible, étape court-circuitée — est soit un type, soit un diagnostic, soit une trace.
:::

## Résumé

- Le projet analyse la chaîne de placement FEN de la position espagnole (1. e4 e5 2. Cf3 Cc6 3. Fb5 a6) en cinq étapes, chacune étant un programme complet qui étend le précédent.
- Représentation : `enum Piece` à 13 variantes, `struct Position` portant 64 cases, indice `rangée * 8 + colonne` avec la rangée 0 en haut de l'échiquier.
- Analyse : parcours par `byte_at`, compteurs de rangée et de colonne contrôlés à chaque caractère, erreurs rendues par `Result[Position, String]` — jamais par un plantage.
- Comptage et évaluation : effectifs projetés sur 12 compteurs, valeurs matérielles 100/300/300/500/900/0, rapport déterministe — 16 pièces et 3 900 points de chaque côté, balance 0, « matériel égal ».
- Couronnement : la chaîne `analyse >>? evaluation >>? presentation`, exécutée par `run`, reproduit la sortie de l'étape fonctionnelle à l'identique ; le second `>>?` est imposé par le typage (`TOM-TYPE-025` sinon), parce que la sortie reste un `Result` après la première propagation.

## Exercices

### Exercice 1 — La chaîne complète FEN
Étendez l'analyseur pour accepter les champs suivants d'une FEN complète (trait, droits de roque, case de prise en passant, demi-coups et numéro de coup), en les rangeant dans des champs supplémentaires de `Position`. La chaîne du projet, qui ne contient que le placement, doit rester acceptée.

### Exercice 2 — Positions invalides de tournoi
Ajoutez à `analyser` des contrôles positionnels : exactement un roi par camp, aucun pion sur les rangées 1 et 8, au plus 8 pions et 16 pièces par camp. Chaque contrôle violé doit produire un message d'erreur distinct, et la position du projet doit toujours être acceptée.

### Exercice 3 — Une évaluation moins aveugle
Enrichissez `evaluer` d'un bonus de 30 points par fou de la *paire de fous* (un camp qui a ses deux fous) et d'un malus de 50 points par pion doublé (deux pions d'un même camp sur une même colonne). La position du projet doit rester à balance 0 ; construisez une position où les deux règles font la différence et vérifiez le rapport à la main.

### Exercice 4 — D'autres positions
Faites analyser par le programme final la position de départ complète (`rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR`) et une position de votre choix tirée d'une partie célèbre. Prédisez chaque rapport avant exécution, puis comparez.

### Exercice 5 — La chaîne devient bibliothèque
Extrayez les zêtas et la chaîne dans un module `pub`, et écrivez un second programme qui importe la chaîne et l'exécute sur une position lue par `arg`. Que faut-il rendre `pub` exactement, et que se passe-t-il si la chaîne reste privée ?

### Exercice 6 — Vers un vrai moteur
Esquissez, sans l'implémenter entièrement, la génération des coups pseudo-légaux du cavalier et du fou à partir de notre `Position` : quelles fonctions, quels types de retour, et où les erreurs (case de départ vide, pièce adverse) se signalent-elles ? Comparez votre esquisse à l'architecture du moteur SYBIL écrit en TOM, dont les sources accompagnent le kit.


---

<!-- Chapitre : 17-bibliotheque-confort.md -->
# TOM Flow — La bibliothèque de confort et de composition

## 17.1 Le problème : le même code, partout

Ouvrons ce chapitre sur un problème concret, que nous résoudrons deux fois à la fin du chapitre : une fois avec les outils des chapitres 11 et 12, une fois avec la bibliothèque présentée ici.

Vous tenez les notes d'une partie d'échecs sous forme de liste de coups et de scores, et vous voulez, à partir d'une liste de nombres relevés pendant l'analyse : (1) ne garder que les scores positifs, (2) les doubler pour les ramener à une échelle commune, (3) connaître leur somme et leur nombre, (4) afficher le premier d'entre eux, et savoir proprement dire qu'il n'y en a aucun quand la liste filtrée est vide.

Écrit avec les seuls outils des chapitres 11 et 12, ce programme fonctionne — le §17.3 le donne en entier, vérifié par le compilateur. Mais relisez-le : l'essentiel de ses lignes ne dit pas *ce que vous voulez*, il dit *comment parcourir un tableau*. Ce motif — parcourir, tester, accumuler — se répète dans presque tous les programmes un peu longs : l'analyseur du chapitre 16 compte ainsi ses pièces à la main, et le moteur SYBIL-TOM, écrit en TOM, aligne des centaines de boucles d'accumulation du même dessin.

:::idee Le projet présenté dans ce chapitre
Cette bibliothèque a un nom : **TOM Flow**. C'est un ensemble de fonctions libres, courtes et typées — sélectionner, transformer, filtrer, agir — qui nomment ces motifs une fois pour toutes. Son cahier des charges, version 0.1, a fixé son périmètre, ses signatures et ses règles ; sa spécification 0.2 a intégré les décisions D1 à D10, arrêtées par Thomas le 12 décembre 2026, et ses signatures ont été vérifiées par compilation (voir le §17.6).

**État réel, à la date de cette édition (12 décembre 2026) : TOM Flow est implémentée et livrée dans `tomc` 1.6.0.** Le core (étape 0.3 : sélections, transformations, tri, rendu, statistiques, passerelles) et le regroupement (étape 0.4) forment le module `std.flow` de la bibliothèque standard : `import std.flow` fonctionne, et tous les exemples de ce chapitre qui l'utilisent sont, comme partout dans ce livre, compilés et exécutés par `tomc`, avec leur sortie réelle.
:::

## 17.2 Philosophie : sélectionner, transformer, filtrer, agir

L'inspiration revendiquée est celle des bibliothèques qui ont rendu un environnement plus agréable sans en changer le langage — l'esprit de jQuery pour le web, transposé à un langage natif, statiquement typé et sans méthodes. La transposition impose trois fidélités au langage, qui sont les règles non négociables du cahier des charges :

1. **Immutabilité par défaut.** Filtrer, transformer ou trier produit une *nouvelle* valeur ; la collection de départ n'est jamais modifiée en douce. C'est la sémantique de valeur de TOM, prolongée.
2. **Aucune variante mutante.** Décision D4, arrêtée le 12 décembre 2026 : TOM Flow ne propose ni variante à suffixe `_mut`, ni variante à préfixe `mut_`, ni homonyme mutant d'une fonction pure. Une éventuelle mutation future exigerait une décision nouvelle et un nom distinct ; elle n'est ni préparée ni préfigurée.
3. **Erreurs explicites en valeurs.** Une absence se dit `Option`, un échec se dit `Result` — jamais un code sentinelle, jamais une exception.

Et une fidélité de forme, décidée dès l'audit des zêtas (décision D-02) : **TOM n'a pas de méthodes**. La bibliothèque ne propose donc aucun enchaînement par points. On écrit des fonctions libres composées, des liaisons nommées, et — pour les traitements composés — des zêtas reliées par `>>` et `>>?` (chapitre 15).

## 17.3 Aujourd'hui : le même programme, avec le TOM existant

Voici le problème du §17.1, résolu avec les outils déjà livrés — prélude (`filter_array`, `map_array`) et `std.collections` (`fold`, `count_if`, `find`). Ce programme est complet et vérifié ; exécutez-le.

```tomrun
import std.collections

def main() -> Int:
    let scores = [5, 12, 7, 20, 3]
    let positifs = filter_array[Int](scores, x => x > 10)
    let doubles = map_array[Int, Int](positifs, x => x * 2)
    let total = collections.fold[Int, Int](doubles, 0, (acc, x) => acc + x)
    let n = collections.count_if[Int](doubles, x => x > 0)
    let _a = stdout_write(concat("total=", concat(to_string(total), "\n")))
    let _b = stdout_write(concat("nombre=", concat(to_string(n), "\n")))
    match collections.find[Int](doubles, x => x > 0):
        Some(v):
            let _c = stdout_write(concat("premier=", concat(to_string(v), "\n")))
        None:
            let _c = stdout_write("premier=aucun\n")
    return 0
```

```sortie
total=64
nombre=2
premier=24
```

Lisez ce programme comme une liste de courses : chaque ligne nomme une intention (*filtrer*, *transformer*, *réduire*, *compter*, *chercher*), mais l'intention est dispersée entre trois provenances (prélude, module, motifs de boucle déguisés en lambdas) et l'ordre de lecture suit l'ordre d'exécution pas à pas. C'est exactement l'écart que TOM Flow réduit — sans rien retirer au typage : remarquez les crochets génériques obligatoires, `filter_array[Int]`, `map_array[Int, Int]`, qui restent la règle.

Le même écart se voit sur les données structurées. Voici, toujours en TOM existant et vérifié, la lecture d'une petite donnée JSON avec `std.json` (chapitre 12) :

```tomrun
import std.json

def main() -> Int:
    match json.parse("{\"n\": 42}"):
        Ok(v):
            match json.get(v, "n"):
                Some(x):
                    match json.as_int(x):
                        Some(n):
                            let _r = stdout_write(concat(to_string(n), "\n"))
                        None:
                            let _r = stdout_write("pas un entier\n")
                None:
                    let _r = stdout_write("absent\n")
        Err(e):
            let _r = stdout_write("erreur json\n")
    return 0
```

```sortie
42
```

Trois `match` imbriqués pour une lecture — correcte, explicite, mais lourde à répéter à chaque champ. Le cahier des charges y répond par des passerelles composées sur `std.json` et `std.fs`, dont les échecs restent des `Result` rendus sous une erreur unifiée, `DataError` (décision D8), qui transporte l'erreur d'origine elle-même : pour un échec JSON, l'offset et le message de l'erreur d'origine sont conservés, ainsi que le chemin du fichier en cause. Le §17.4 les met en œuvre.

## 17.4 Les programmes, avec TOM Flow

TOM Flow est un module de la bibliothèque standard (décision D3) : on l'importe par `import std.flow`, et ses fonctions s'appellent sous le qualificatif `flow.`, comme `json.` ou `collections.` pour leurs modules respectifs. Voici le programme du §17.3, réécrit avec TOM Flow — même entrée, même sortie, vérifiée :

```tomrun
import std.flow

def main() -> Int:
    let scores = [5, 12, 7, 20, 3]
    let positifs = flow.where[Int](scores, x => x > 10)
    let doubles = flow.map[Int, Int](positifs, x => x * 2)
    let total = flow.sum_int(doubles)
    let n = array_len[Int](doubles)
    let _a = stdout_write(concat("total=", concat(to_string(total), "\n")))
    let _b = stdout_write(concat("nombre=", concat(to_string(n), "\n")))
    match flow.first[Int](doubles):
        Some(v):
            let _c = stdout_write(concat("premier=", concat(to_string(v), "\n")))
        None:
            let _c = stdout_write("premier=aucun\n")
    return 0
```

```sortie
total=64
nombre=2
premier=24
```

Ce qui change : un vocabulaire unique et court (`where`, `map`, `first` — décision D5 : un seul nom par opération, sans doublon ; `keep` et `pluck` ont été écartés, `drop` est reporté), une provenance unique, et des spécialisations sans lambda quand le motif est banal (`sum_int`). Ce qui ne change pas : les génériques explicites, les lambdas de la forme `x => expression`, l'absence rendue par `Option` (`first` rend `Option[Int]`, à déballer par `match` ou `?`), et l'immutabilité — `scores` et `positifs` restent intacts. Le module offre aussi `last` (le symétrique de `first`) et `each`, le parcours terminal « pour agir », seule fonction dont l'effet est le but.

Le tri par clé extraite est l'autre geste courant. `sort_by` est la seule fonction de tri retenue (décision D7) ; `min_opt` et `max_opt` sont reportés. Comparer les clés exige un ordre déclaré : la bibliothèque définit pour cela un trait d'ordre nommé `Ordre`, dont elle fournit les implémentations pour `Int`, `Float` et `String` ; un programme implémente `Ordre` pour ses propres types de clés, dans le module qui possède ces types. Le tri est croissant et **stable** : à score égal, `d4` reste devant `Cf3`, comme dans l'entrée.

```tomrun
import std.flow

struct Coup:
    nom: String
    score: Int

def main() -> Int:
    let coups = [Coup("e4", 30), Coup("d4", 10), Coup("Cf3", 10),
                 Coup("c4", 20)]
    let tries = flow.sort_by[Coup, Int](coups, m => m.score)
    let noms = flow.map[Coup, String](tries, m => m.nom)
    let _r = stdout_write(concat(flow.render[String](noms, " "), "\n"))
    return 0
```

```sortie
d4 Cf3 c4 e4
```

Le regroupement repose sur un type défini par la bibliothèque, la struct générique `Groupe[K, T]` (décision D9) : un groupe est une clé (`cle`) et le tableau de ses éléments (`elements`). `group_by` rend les groupes dans l'ordre de première apparition de leur clé, éléments dans l'ordre d'origine ; la comparaison des clés passe par un trait `Egalite`, dont la bibliothèque fournit les implémentations pour `Int` et `String`. Et `count_by` compte par clé — avec une lecture qu'il faut énoncer honnêtement : sa signature rend des `Groupe[K, Int]`, donc chaque groupe y regroupe les **positions** (les indices dans l'entrée) des éléments de sa clé ; l'effectif d'une clé est la longueur de son tableau `elements`, égale à la taille du groupe `group_by` correspondant.

```tomrun
import std.flow

def ligne(s: String):
    let _r = stdout_write(concat(s, "\n"))

def main() -> Int:
    let mots = ["un", "deux", "trois", "quatre", "cinq"]
    let groupes = flow.group_by[String, Int](mots, m => byte_len(m))
    for g in groupes:
        ligne(concat(concat(to_string(g.cle), ": "),
                     flow.render[String](g.elements, " ")))
    let comptes = flow.count_by[String, Int](mots, m => byte_len(m))
    for c in comptes:
        ligne(concat(concat(to_string(c.cle), ": effectif "),
                     concat(to_string(array_len[Int](c.elements)),
                            concat(", positions ",
                                   flow.render[Int](c.elements, ",")))))
    return 0
```

```sortie
2: un
4: deux cinq
5: trois
6: quatre
2: effectif 1, positions 0
4: effectif 2, positions 1,4
5: effectif 1, positions 2
6: effectif 1, positions 3
```

Le rendu `render` (décision D10) est inclus, texte seulement : il joint les éléments convertis en chaînes — par le trait `Affichable` de `std.text` — avec un séparateur, sans préfixe ni suffixe. Les statistiques simples complètent le volet données : sommes spécialisées (`sum_int`, `sum_float`) et moyenne rendue en `Option` (`mean` rend `None` sur un tableau vide, jamais une erreur).

```tomrun
import std.flow

def ligne(s: String):
    let _r = stdout_write(concat(s, "\n"))

def main() -> Int:
    ligne(flow.render[String](["Thomas", "Emilie", "TOM"], ", "))
    ligne(flow.render[Int]([1, 2, 3], "-"))
    let notes = [12.0, 15.0, 9.0]
    ligne(concat("somme=", float_to_string(flow.sum_float(notes))))
    match flow.mean(notes):
        Some(m):
            ligne(concat("moyenne=", float_to_string(m)))
        None:
            ligne("moyenne=aucune")
    ligne(concat("entiers=", to_string(flow.sum_int([1, 2, 3]))))
    return 0
```

```sortie
Thomas, Emilie, TOM
1-2-3
somme=36
moyenne=12
entiers=6
```

Restent les passerelles de données. `read_json` lit un fichier et l'analyse en une seule étape ; ses échecs sont des `Err(DataError)` (décision D8, §17.3) : le variant `Fichier` porte l'erreur d'E/S d'origine et le chemin, le variant `Json` porte la `JsonError` d'origine — offset et message conservés — et le chemin. L'extraction des champs, ensuite, reste l'affaire des accesseurs de `std.json`, comme au §17.3.

```tomrun
import std.flow
import std.fs
import std.json

def ligne(s: String):
    let _r = stdout_write(concat(s, "\n"))

def decrit(e: flow.DataError) -> String:
    match e:
        Fichier(_, chemin):
            return concat("fichier: ", chemin)
        Json(je, chemin):
            return concat("json: ", concat(chemin,
                          concat(" offset ", to_string(je.offset))))

def main() -> Int:
    let _w = fs.write_text("donnees.json", "{\"n\": 42}")
    match flow.read_json("donnees.json"):
        Ok(v):
            match json.get(v, "n"):
                Some(x):
                    match json.as_int(x):
                        Some(n):
                            ligne(concat("n=", to_string(n)))
                        None:
                            ligne("pas un entier")
                None:
                    ligne("absent")
        Err(e):
            ligne(decrit(e))
    match flow.read_json("absent.json"):
        Ok(_):
            ligne("ok inattendu")
        Err(e):
            ligne(decrit(e))
    let _w2 = fs.write_text("invalide.json", "{\"a\": 42,}")
    match flow.read_json("invalide.json"):
        Ok(_):
            ligne("ok inattendu")
        Err(e):
            ligne(decrit(e))
    return 0
```

```sortie
n=42
fichier: absent.json
json: invalide.json offset 9
```

Lisez la dernière ligne : le fichier est mal formé (virgule traînante), et l'erreur qui remonte est celle du parseur JSON d'origine — détection à l'offset 9 — transportée, non résumée, par `DataError`, avec le chemin en cause. La passerelle symétrique, `write_json`, sérialise une `JsonValue` et l'écrit dans un fichier, sous la même erreur unifiée.

Pour les traitements composés, TOM Flow ne crée rien : elle réutilise les zêtas du chapitre 15, les fonctions de la bibliothèque étant appelées *à l'intérieur* des étapes. La composition reste `>>` pour les étapes totales et `>>?` pour celles qui rendent `Option` ou `Result`, avec `run` pour exécuter. Le chapitre 15 reste donc, tel quel, le mode d'emploi de cette intégration.

Le périmètre arrêté par les décisions D1 à D10 tient en un seul module, `std.flow`, organisé en deux sections internes — la distinction « core / data » de la 0.1 est une organisation interne du module, pas deux espaces de noms :

- **Core** : `where`, `map`, `first`, `last`, `each`, en reprenant le socle existant (`map_array`, `filter_array` du prélude, auxquels `where` et `map` délèguent) sans le dupliquer.
- **Data** : tri par clé extraite (`sort_by` et le trait `Ordre`), regroupement (`Groupe`, le trait `Egalite`, `group_by`, `count_by`), statistiques simples (sommes spécialisées, moyenne rendue en `Option`), rendu texte (`render`), et passerelles JSON/fichiers appuyées sur la bibliothèque standard livrée, sous l'erreur unifiée `DataError`.

Deux volets restent **explicitement exclus**, et le cahier des charges le dit noir sur blanc : le DOM et le navigateur (TOM est natif, il n'y a pas de document web à sélectionner) et l'asynchrone/événementiel (la concurrence est écartée à ce stade du langage ; les idées `watch` et `bind` de la note d'origine sont repoussées, porte ouverte proprement pour une version ultérieure si le langage tranche un modèle d'exécution). Le nom `grab`, un temps envisagé pour une sélection à la jQuery, est écarté et simplement réservé pour une version ultérieure (décision D6) : il ne désigne aucune fonction de TOM Flow.

Une limite, enfin, doit être dite sans détour — elle relève du compilateur, pas de la bibliothèque. Le regroupement fonctionne sur les deux backends pour les clés et éléments primitifs (`Int`, `String`, …), comme dans les exemples ci-dessus. Mais une clé ou un élément de type struct défini par l'utilisateur n'est générable que sur le backend C11 : le backend LLVM refuse tout struct générique instancié avec un type struct en argument de type (diagnostic TOM-BUILD-004, frontière connue du compilateur, dite OD-078). Un programme qui regrouperait par un type clé maison à égalité propre — le trait `Egalite` le permet, et le cas est écrit et vérifié sur C11 — attend donc, pour tourner aussi sur LLVM, un chantier du compilateur ; aucune forme dégradée ne lui est substituée dans la bibliothèque.

## 17.5 Le problème du début, résolu deux fois

Revenons au problème du §17.1. Il est résolu **des deux façons**, et les deux programmes sont vérifiés, avec la même sortie réelle : par le programme du §17.3, en TOM existant (prélude et `std.collections`), et par le programme du §17.4, en TOM Flow (`where`, `map`, `sum_int`, `first`) — `total=64`, `nombre=2`, `premier=24` dans les deux cas.

La différence n'est pas la puissance : TOM Flow n'ajoute aucune capacité que le TOM actuel n'ait déjà. La différence est le *coût de lecture* des programmes ordinaires, payé à chaque relecture, par chaque lecteur. C'est un objectif modeste et mesurable — et c'est pour cela qu'il a été mené comme un projet conçu, spécifié puis implémenté, chiffré par un inventaire du code répétitif réel (boucles d'accumulation de SYBIL-TOM, comptages du chapitre 16, tris écrits à la main), plutôt que comme une promesse.

## 17.6 Feuille de route et décisions arrêtées

Les décisions D1 à D10 ont été rendues par Thomas le 12 décembre 2026 ; elles sont arrêtées, et ce chapitre les présente comme telles :

- **D1 — Nom : TOM Flow.** **D2 — Titre de ce chapitre** : « TOM Flow — La bibliothèque de confort et de composition ». **D3 — Espace de noms** : module `std.flow`, intégré à la bibliothèque standard et versionné avec TOM ; appels `flow.<fonction>`.
- **D4 — Aucune variante mutante** : ni `_mut`, ni `mut_`, ni homonyme mutant (§17.2). **D5 — Vocabulaire unique** : `where`, `map`, `first`, `last`, `each` retenus ; `keep` et `pluck` écartés comme doublons ; `drop` reporté. **D6 — `grab` écarté**, nom réservé pour une version ultérieure.
- **D7 — `sort_by` seul**, avec un trait d'ordre nommé `Ordre` défini par la bibliothèque ; `min_opt` et `max_opt` reportés. **D8 — Erreur unifiée `DataError`**, qui préserve l'erreur d'origine (offset et message JSON conservés, origine portée par chaque variant). **D9 — Struct générique `Groupe[K, T]` retenue** et validée par compilation ; son implémentation attendait la correction du compilateur décrite ci-dessous, sans contournement. **D10 — `render` inclus**, texte seulement.

La feuille de route est aujourd'hui entièrement parcourue :

- **0.1 — Cahier des charges : livrée.** Périmètre, signatures typées, règles d'immutabilité et d'erreurs, intégration aux zêtas, plan de tests de conformité.
- **0.2 — Spécification arbitrée : livrée.** Arbitrages D1–D10 rendus par Thomas le 12 décembre 2026, intégrés au cahier des charges, et signatures vérifiées par compilation sur `tomc` 1.5.1 : des programmes de sonde ont compilé et exécuté les formes retenues — import d'un module `std.*`, vocabulaire, `sort_by` avec le trait `Ordre`, `DataError`, le type `Groupe[K, T]` — et établi le défaut du backend C11 qui conditionnait `group_by`. Aucune implémentation n'était contenue dans cette étape.
- **0.3 — Core : livrée, intégrée à `tomc` 1.6.0.** Sélections et transformations, `sort_by` et le trait `Ordre`, `render`, statistiques simples et passerelles sous `DataError`, fermée par la suite de tests du cahier des charges : immutabilité vérifiée entrée par entrée, cas vides, lois de composition, propagation des erreurs, et parité des deux backends, C11 et LLVM.
- **0.4 — Regroupement : livré, intégré à `tomc` 1.6.0.** Le défaut du backend C11 qui le conditionnait (un struct générique à champ tableau manipulé depuis une fonction générique y produisait un code C invalide) a été corrigé à la racine par `tomc` 1.5.2 ; `Groupe`, le trait `Egalite`, `group_by` et `count_by` sont alors livrés sous leurs signatures figées, sans aucune forme dégradée. Reste la frontière OD-078, honnêtement mentionnée au §17.4 : sur le backend LLVM, les clés et éléments de regroupement de type struct restent refusés (TOM-BUILD-004) ; leur levée relèvera d'un chantier du compilateur.
- **Plus tard, seulement sur décision nouvelle** : retour éventuel de `min_opt`/`max_opt` et de `drop` sur usage attesté, `grab`, sélection sur des structures typées, articulation avec une éventuelle interface graphique native, et volet événementiel si le langage l'admet un jour.

Le statut d'ensemble, à la date de cette édition, tient en une phrase : TOM Flow est **conçue (0.1), arbitrée et spécifiée (0.2), implémentée et livrée (0.3 et 0.4) dans `tomc` 1.6.0** — `import std.flow` fonctionne.

:::remarque Comment lire la suite de ce livre
Ce chapitre est le dernier chapitre numéroté du cours. Les annexes qui suivent restent l'outil de travail quotidien : corrigés de tous les exercices — y compris ceux de ce chapitre — en annexe A, diagnostics en annexe B, aide-mémoire en annexe C.
:::

## Résumé

- TOM Flow, la bibliothèque de confort de TOM, est **conçue** (cahier des charges 0.1 livré), **arbitrée et spécifiée** (0.2 : décisions D1–D10 arrêtées par Thomas le 12 décembre 2026, signatures vérifiées par compilation) et **implémentée** : le core (0.3) et le regroupement (0.4) sont livrés dans `tomc` 1.6.0, et `import std.flow` fonctionne.
- Sa philosophie — sélectionner, transformer, filtrer, agir — se traduit dans les idiomes réels de TOM : fonctions libres (jamais de méthodes), génériques explicites, lambdas `x => expression`, composition par zêtas en `>>` et `>>?`.
- Ses trois règles : immutabilité par défaut, aucune variante mutante, erreurs en `Option`/`Result` — avec, pour les passerelles de données, l'erreur unifiée `DataError` qui préserve l'erreur d'origine.
- Son périmètre : un seul module, `std.flow` (appels `flow.<fonction>`), en deux sections — core (`where`, `map`, `first`, `last`, `each`) et data (`sort_by` et le trait `Ordre`, `Groupe`, le trait `Egalite` et le regroupement, statistiques simples, `render` en texte seulement, JSON et fichiers sur la bibliothèque standard). DOM et asynchrone sont explicitement exclus ; `grab` est un nom réservé, pas une fonction.
- `count_by` regroupe, par clé, les positions des éléments : l'effectif d'une clé est la longueur du tableau `elements` de son groupe, égale à la taille du groupe `group_by` correspondant.
- Le regroupement par un type clé struct défini par l'utilisateur reste limité au backend C11 : le backend LLVM refuse les structs génériques à argument de type struct (TOM-BUILD-004, frontière OD-078), chantier du compilateur à venir.
- Tout ce que TOM Flow raccourcit s'écrit aussi en TOM existant : le §17.3 en est la preuve exécutable, et le §17.5 montre les deux résolutions du même problème, à sortie égale.

## Exercices

### Exercice 1 — Relire le programme du §17.3

Sans changer sa sortie, réécrivez le programme du §17.3 en remplaçant l'appel à `collections.count_if` par un `collections.fold` équivalent. Prédisez la sortie, puis vérifiez en exécutant.

### Exercice 2 — Le cas vide, aujourd'hui

Modifiez le programme du §17.3 pour que la liste de départ ne contienne aucun score supérieur à 10. Prédisez les trois lignes de sortie, en justifiant le comportement de chaque étape (filtrage, transformation, réduction, recherche), puis vérifiez en exécutant.

### Exercice 3 — Forme visée, lecture critique

On vous propose, pour une future bibliothèque, l'écriture `scores.where(x => x > 10).sort()` présentée comme « du TOM ». Relevez au moins trois raisons pour lesquelles cette écriture n'est pas du TOM, en citant les règles du langage vues dans ce livre. Cet exercice est un exercice de lecture : il n'y a rien à compiler, et c'est le sujet.

### Exercice 4 — Concevoir sans implémenter

Choisissez un motif de boucle que vous avez écrit au chapitre 16 (par exemple le comptage des pièces). Rédigez, en français et en signatures TOM, la fonction de bibliothèque qui le nommerait : nom, paramètres génériques, type de retour, comportement sur l'entrée vide, et justification par l'usage réel. Ne l'implémentez pas : la conception d'abord, comme le cahier des charges.


---

<!-- Chapitre : 90-annexe-a-corriges.md -->
# Annexe A — Corrigés des exercices

Les corrigés qui contiennent du code sont, comme tous les exemples de ce livre, compilés et exécutés par `tomc` 2.0.0 : les sorties reproduites sont les sorties réelles. Pour les exercices de réflexion, le corrigé donne les éléments de réponse essentiels — votre formulation peut différer, c'est la justesse du raisonnement qui compte.

## A.1 Chapitre 1 — Introduction

**Exercice 1.** Un programme possible :

```tomrun
def main() -> Int:
    let _a = stdout_write("Ada\n")
    let _b = stdout_write("Paris\n")
    return 0
```

```sortie
Ada
Paris
```

**Exercice 2.** Rendre 7 : le programme s'exécute normalement et `echo $?` affiche 7. Rendre 300 : le code de sortie d'un processus est un octet ; TOM le refuse proprement — l'exécution se termine par l'erreur fatale `TOM-RUN-004` (« main rend une valeur hors de 0..255 »), code 101. C'est un exemple typique de la discipline du langage : plutôt que tronquer 300 en 44 en silence, TOM arrête le programme.

**Exercice 3.**

```tomrun
def somme_carres_jusqua(n: Int) -> Int:
    let mut total = 0
    let mut i = 1
    while i <= n:
        total += i * i
        i += 1
    return total

def main() -> Int:
    let _r = stdout_write(concat(to_string(somme_carres_jusqua(10)), "\n"))
    return 0
```

```sortie
385
```

**Exercice 4.** Le diagnostic est `TOM-TYPE-001` : « types incompatibles : attendu Int, obtenu String ». `tomc explain TOM-TYPE-001` le décrit comme l'erreur de types incompatibles. La réparation : rendre un entier, ou déclarer un autre type de retour pour une fonction qui n'est pas `main`.

## A.2 Chapitre 2 — Le paradigme

**Exercice 1.** Dans la somme des carrés, seuls l'accumulateur (`total`) et le compteur de boucle (`i`) doivent être `mut` : ce sont les deux noms dont la valeur évolue au fil du calcul. Le paramètre `n` et toute liaison calculée en une fois restent des `let`.

**Exercice 2.** Le programme déclenche `TOM-MUT-001` (« réaffectation impossible : "x" est une liaison immuable »), avec l'aide « déclarer avec "let mut" ». `tomc explain TOM-MUT-001` confirme : la famille `MUT` sanctionne les mutations non déclarées.

**Exercice 3.** (a) Valeur : la saisie de l'utilisateur est par nature imprévisible — `parse_int` rend un `Result`. (b) Fatal : l'indice faux est une contradiction interne du programme (`TOM-RUN-008`). (c) Valeur : un fichier absent est un événement du monde, `read_file_text` rend un `Result`. (d) Fatal : le dépassement est une violation de l'arithmétique vérifiée (`TOM-RUN-001`).

**Exercice 4.** Les points à ne pas oublier : immuabilité par défaut, pureté déclarée, erreurs en valeurs ou arrêts nets, conversions explicites — et le prix de chacun.

## A.3 Chapitre 3 — Valeurs, types et expressions

**Exercice 1.** (a) `Int`, 3 (troncature vers zéro) ; (b) `Int`, 1 ; (c) `Int`, -3, et le reste vaudrait -1 (signe du dividende) ; (d) `Float`, 3.5 ; (e) `Int`, 18 ; (f) `Int`, 3 ; (g) `Int`, 2 — le `ζ` occupe deux octets en UTF-8.

**Exercice 2.** Le dépassement est toujours détecté : la vérification porte sur l'*opération*, pas sur la forme du texte. `4611686018427387904 * 2` vaut exactement la borne, puis `+ 1` déclenche `TOM-RUN-001` à l'exécution. Le compilateur ne peut pas le refuser à la compilation car, en général, les valeurs dépendent des entrées : il vérifie les types, pas les valeurs (sauf le domaine étroit du prouveur de contrats).

**Exercice 3.**

```tomrun
def main() -> Int:
    let mot = "zêta"
    let triple = concat(concat(mot, mot), mot)
    let _a = stdout_write(concat("octets : ", to_string(byte_len(mot))))
    let _b = stdout_write(concat("\ntriple : ", triple))
    let _c = stdout_write("\n")
    return 0
```

```sortie
octets : 5
triple : zêtazêtazêta
```

Deux appels à `concat` pour trois exemplaires : chaque appel joint deux chaînes, il faut donc *n* − 1 appels pour *n* morceaux.

**Exercice 4.** Les trois erreurs : `2e3` — littéral flottant mal formé, `TOM-LEX-006` (famille lexicale) ; `let x: String = 42` — `TOM-TYPE-001` (famille des types) ; `x = "ok"` — `TOM-MUT-001` (famille des mutations), car `x` est un `let`. Le compilateur s'arrête à la première famille qui échoue : on les découvre donc une par une, dans l'ordre des passes.

**Exercice 5.** `2 + 3 * 4 % 5` : `*` et `%` (niveau 50) d'abord, de gauche à droite : `3 * 4 = 12`, `12 % 5 = 2`, puis `2 + 2 = 4`. `not true == false` : `not` (niveau 60) lie plus fort que `==` (niveau 30) : `(not true) == false`, soit `false == false`, donc `true`. `1 + 2 == 3 and 4 < 5` : les comparaisons (30) avant `and` (20) : `(3 == 3) and (4 < 5)`, donc `true`.

## A.4 Chapitre 4 — Fonctions et pureté

**Exercice 1.**

```tomrun
pure def maximum(a: Int, b: Int) -> Int:
    if a >= b:
        return a
    return b

pure def maximum3(a: Int, b: Int, c: Int) -> Int:
    return maximum(maximum(a, b), c)

def main() -> Int:
    let _r = stdout_write(concat(to_string(maximum3(4, 9, 9)), "\n"))
    return 0
```

```sortie
9
```

**Exercice 2.** Le diagnostic est `TOM-TYPE-013` : une fonction pure ne peut appeler une fonction impure, et `random_int` est impure (son résultat ne dépend pas que de ses arguments). La bonne réparation est de retirer `pure` de la fonction *appelante* — celle qui a besoin du hasard —, non de « déclasser » `random_int`, dont l'impureté est un fait.

**Exercice 3.** La version naïve recalcule chaque valeur une multitude de fois (croissance exponentielle) ; la version itérative ne fait qu'une addition par rang. Conclusion : la récursion exprime la *définition*, la boucle exprime le *calcul efficace* ; TOM laisse le choix, en connaissance de cause.

**Exercice 4.**

```tomrunerr
def somme_jusqua(n: Int) -> Int:
    requires n >= 0
    ensures (n != 0) or (result == 0)
    let mut total = 0
    let mut i = 1
    while i <= n:
        total += i
        i += 1
    return total

def main() -> Int:
    let _r = stdout_write(concat(to_string(somme_jusqua(-1)), "\n"))
    return 0
```

```diag
TOM-RUN-011
```

L'appel avec `-1` viole le `requires` : le diagnostic nomme la fonction et la clause, et le programme s'arrête au lieu de rendre 0 en silence.

## A.5 Chapitre 5 — Contrôle de flux et filtrage par motifs

**Exercice 1.**

```tomrun
pure def etapes_collatz(depart: Int) -> Int:
    let mut n = depart
    let mut k = 0
    while n != 1:
        if n % 2 == 0:
            n = n / 2
        else:
            n = 3 * n + 1
        k += 1
    return k

def main() -> Int:
    let _r = stdout_write(concat(to_string(etapes_collatz(27)), "\n"))
    return 0
```

```sortie
111
```

**Exercice 2.** Avec un `for`, on maintient un compteur d'indice à côté de la variable de parcours. Le problème de fond demeure : le type `Int` de retour doit coder deux informations disjointes — « trouvé à l'indice i » et « absent » — dans un seul entier, d'où la convention fragile du `-1`. Le chapitre 8 y répond par `Option[Int]`, où l'absence est un cas du type, pas une valeur magique.

**Exercice 3.** Sans motif « ou », on regroupe par la *logique* plutôt que par les bras : soit on calcule d'abord une catégorie (par exemple le trimestre ou un booléen par saison), soit on accepte les douze bras — qui ont l'avantage d'être exhaustifs et relisibles un par un. La version par calcul intermédiaire est généralement la plus claire en TOM.

**Exercice 4.**

```tomrun
pure def pgcd(a: Int, b: Int) -> Int:
    let mut x = a
    let mut y = b
    while y != 0:
        let r = x % y
        x = y
        y = r
    return x

def main() -> Int:
    let _a = stdout_write(concat(to_string(pgcd(48, 36)), "\n"))
    let _b = stdout_write(concat(to_string(pgcd(17, 5)), "\n"))
    return 0
```

```sortie
12
1
```

Le variant est `y` : le reste `x % y` est strictement inférieur à `y` (pour `y > 0`), donc `y` décroît strictement vers 0 — la boucle termine.

**Exercice 5.** Le parcours décroissant utilise `i -= 1` et la condition `i >= 1` ; le comptage sans affichage remplace l'écriture par `compte += 1`, et `continue` permet de sauter d'emblée les non-multiples de 3 pour garder le corps de boucle minimal.

## A.6 Chapitre 6 — Données

**Exercice 1.**

```tomrun
struct Rectangle:
    largeur: Int
    hauteur: Int

pure def aire(r: Rectangle) -> Int:
    return r.largeur * r.hauteur

pure def perimetre(r: Rectangle) -> Int:
    return 2 * (r.largeur + r.hauteur)

pure def est_carre(r: Rectangle) -> Bool:
    return r.largeur == r.hauteur

def main() -> Int:
    let r = Rectangle(3, 4)
    let _a = stdout_write(concat(to_string(aire(r)), concat(" ", concat(to_string(perimetre(r)), concat(" ", bool_to_string(est_carre(r)))))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
12 14 false
```

`Rectangle(3)` et `Rectangle(3, 4, 5)` sont refusés à la compilation : le constructeur exige exactement les champs déclarés, dans l'ordre.

**Exercice 2.** Après ajout de `Clignotant`, le compilateur signale le `match` d'`action` comme non exhaustif (`TOM-TYPE-011`) ; c'est le seul endroit à traiter si `Lumiere` n'est filtré qu'à cet endroit — sinon, il les désigne tous, un par un.

**Exercice 3.**

```tomrun
enum Forme:
    Cercle(Int)
    Carre(Int)
    Rectangle(Int, Int)

pure def aire_approx(f: Forme) -> Int:
    let mut a = 0
    match f:
        Cercle(r):
            a = 3 * r * r
        Carre(c):
            a = c * c
        Rectangle(l, h):
            a = l * h
    return a

def main() -> Int:
    let _r = stdout_write(concat(to_string(aire_approx(Rectangle(3, 4))), "\n"))
    return 0
```

```sortie
12
```

**Exercice 4.** (a) `b[0] = 9` est refusé : `b` est une liaison immuable, l'affectation par indice est une mutation (`TOM-MUT-001`). (b) Avec `let mut b = a` : après `b[0] = 9`, `a[0]` vaut toujours 1 et `b[0]` vaut 9 — la première écriture a détaché le stockage de `b` (copie à l'écriture). (c) Même comportement : le `struct` est copié, son champ tableau est partagé jusqu'à la première écriture, qui détache sans toucher l'original.

```tomerr
def main() -> Int:
    let a = [1, 2]
    let b = a
    b[0] = 9
    return 0
```

```diag
TOM-MUT-001
```

**Exercice 5.**

```tomrun
enum Arbre:
    Feuille(Int)
    Noeud(Array[Arbre])

pure def profondeur(a: Arbre) -> Int:
    let mut p = 1
    match a:
        Feuille(v):
            p = 1
        Noeud(enfants):
            let mut m = 0
            for e in enfants:
                let pe = profondeur(e)
                if pe > m:
                    m = pe
            p = 1 + m
    return p

pure def nombre_de_feuilles(a: Arbre) -> Int:
    let mut n = 0
    match a:
        Feuille(v):
            n = 1
        Noeud(enfants):
            for e in enfants:
                n += nombre_de_feuilles(e)
    return n

def main() -> Int:
    let a = Noeud([Feuille(1), Noeud([Feuille(2), Feuille(3)]), Feuille(4)])
    let _a = stdout_write(concat(to_string(profondeur(a)), concat(" ", to_string(nombre_de_feuilles(a)))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
3 4
```

(La fonction est déclarée `pure` à titre d'exercice : la récursion et les boucles n'entament pas la pureté.)

## A.7 Chapitre 7 — Contrats

**Exercice 1.**

```tomrunerr
def quotient_sur(a: Int, b: Int) -> Int:
    requires b != 0
    ensures result * b <= a
    return a / b

def main() -> Int:
    let _r = stdout_write(concat(to_string(quotient_sur(10, 0)), "\n"))
    return 0
```

```diag
TOM-RUN-011
```

Le diagnostic cite la clause `requires` de `quotient_sur` : c'est l'appelant qui a rompu la promesse.

**Exercice 2.** Pour `plus_un` : le `requires x >= 0` reste `RUNTIME_CHECKED` (c'est une hypothèse, rien ne la démontre à la compilation) ; et — surprise instructive — l'`ensures result > x` reste lui aussi `RUNTIME_CHECKED` : bien que `result` vaille `x + 1`, le prouveur actuel ne démontre pas cette clause. Retenez la leçon du chapitre : le statut réel est celui du rapport, pas celui de votre intuition, et une clause « évidente » non prouvée n'en est pas moins vérifiée à chaque appel.

**Exercice 3.** Les deux clauses sont `ensures result >= a and result >= b`… non : il faut *deux* clauses ou une conjonction, plus la clause d'atteinte `result == a or result == b`. Ensemble, elles caractérisent le maximum. Leurs statuts réels, sur le compilateur actuel, réservent une surprise : les deux clauses `result >= a` et `result >= b` restent `RUNTIME_CHECKED`, mais la clause d'atteinte `result == a or result == b` est **PROVED** par intervalles (R2) — le prouveur y parvient en suivant les deux sorties du `if`. Morale : ne devinez jamais les statuts, lisez le rapport.

**Exercice 4.** Premier programme fautif : l'appel avec un indice hors bornes viole le `requires` — le diagnostic accuse l'appel (clause `requires` de `indice_valide`). Second programme : l'appel est licite, mais l'`ensures result == a[i]` est violé dès que `i != 0` — le diagnostic accuse la fonction (clause `ensures`). Même code d'erreur, deux responsabilités opposées : c'est toute la valeur du dispositif.

**Exercice 5.** Le bon contrat est (b), augmenté de ce qui rend (c) : sans opérateur d'implication, on écrit la contraposée par cas — `ensures (x < lo or result == lo) and (x > hi or result == hi) and (x < lo or x > hi or result == x)`… plus simplement : `ensures result >= lo and result <= hi` et `ensures x < lo or x > hi or result == x`. Et il faut un `requires lo <= hi` : sans lui, les deux bornes peuvent se contredire et aucun résultat ne peut tenir la postcondition — le contrat le dit avant que le code ne le subisse.

## A.8 Chapitre 8 — Les erreurs sans exceptions

**Exercice 1.** Avec un argument, `arg(0)` vaut `Some("bonjour")` et le programme affiche « premier argument : bonjour ». `arg(1)` vaut `None` (il n'y a qu'un argument), et `arg(-1)` vaut `None` également : les indices négatifs sont hors plage, pas des parcours à rebours.

**Exercice 2.**

```tomrun
def division(a: Int, b: Int) -> Result[Int, String]:
    if b == 0:
        return Err("division par zéro")
    return Ok(a / b)

def decrire(r: Result[Int, String]) -> String:
    let mut t = ""
    match r:
        Ok(v):
            t = to_string(v)
        Err(m):
            t = concat("erreur : ", m)
    return t

def main() -> Int:
    let _a = stdout_write(concat(decrire(division(100, 5)), "\n"))
    let _b = stdout_write(concat(decrire(division(100, 0)), "\n"))
    return 0
```

```sortie
20
erreur : division par zéro
```

**Exercice 3.** `moyenne_deux` s'écrit comme `somme_deux_nombres` de la section 8.5, en rendant `(x + y) / 2`. Si le premier texte est invalide, le premier `?` termine la fonction : le second texte n'est même pas examiné. Si seul le second est invalide, le premier a été converti, puis le second `?` propage l'erreur. Dans les deux cas, l'appelant reçoit un `Err` de type `ParseError`.

**Exercice 4.** Le `-1` magique perd trois choses : la *distinction* (la conversion légitime de `"-1"` devient indiscernable d'un échec) ; l'*obligation* (rien n'oblige l'appelant à tester la valeur, alors que `Result` déclenche `TOM-TYPE-007` s'il est ignoré) ; la *cause* (un `Err` transporte le pourquoi, un entier non). Et la signature ment : `-> Int` ne dit pas que l'échec est possible.

**Exercice 5.** (a) Fatal, `TOM-RUN-009` : la conversion est hors capacité. (b) Valeur : `Err` de `ParseError`. (c) Valeur : `None`. (d) Fatal, `TOM-RUN-008`. (e) Fatal, `TOM-RUN-011`. (f) Fatal, `TOM-RUN-007` (pile épuisée).

## A.9 Chapitre 9 — Génériques

**Exercice 1.**

```tomrun
def troisieme[T](a: Array[T]) -> Option[T]:
    if array_len[T](a) < 3:
        return None
    return Some(a[2])

def decrire(o: Option[Int]) -> String:
    let mut t = ""
    match o:
        Some(v):
            t = to_string(v)
        None:
            t = "rien"
    return t

def main() -> Int:
    let _a = stdout_write(concat(decrire(troisieme[Int]([10, 20, 30, 40])), "\n"))
    let _b = stdout_write(concat(decrire(troisieme[Int]([])), "\n"))
    return 0
```

```sortie
30
rien
```

(Le même corps sert pour `String` : seuls les crochets de l'appel changent — c'est exactement la promesse du générique.)

**Exercice 2.** (a) Ne compile pas : `TOM-TYPE-014`, l'appel d'une fonction générique exige les crochets — écrire `premier[Int]([1, 2])`. (b) Ne compile pas : `Pile[Int, String]` fournit deux arguments de type pour un paramètre — `TOM-TYPE-014` à la construction (et `TOM-TYPE-006` en simple annotation) ; écrire `Pile[Int](…)`. (c) Ne compile pas : le corps additionne des valeurs de type abstrait `T`, opération interdite — `TOM-TYPE-001` ; au stade du chapitre 9, il faut une version par type concret (ou attendre les bornes de traits du chapitre 10). (d) Ne compile pas : `Pleine(3)` sans crochets donne `TOM-TYPE-014` (« "Pleine" attend 1 argument de type, 0 fourni ») ; la correction est `Pleine[Int](3)` — vérifié par `tomc`.

**Exercice 3.**

```tomrun
struct Couple[T, U]:
    premier: T
    second: U

def premier_du_couple[T, U](c: Couple[T, U]) -> T:
    return c.premier

def echange_couple[T, U](c: Couple[T, U]) -> Couple[U, T]:
    return Couple[U, T](c.second, c.premier)

def main() -> Int:
    let c = Couple[Int, String](42, "réponse")
    let e = echange_couple[Int, String](c)
    let _a = stdout_write(concat(to_string(premier_du_couple[Int, String](c)), "\n"))
    let _b = stdout_write(concat(e.premier, concat(" / ", to_string(e.second))))
    let _c = stdout_write("\n")
    return 0
```

```sortie
42
réponse / 42
```

**Exercice 4.** Détecter un doublon exige de *comparer* les éléments (`==`). Or le corps d'une fonction générique est vérifié avec `T` abstrait, et aucune opération — pas même `==` — n'y est admise : la fonction est donc impossible au stade du chapitre 9. Les versions concrètes `contient_doublon_int` et `contient_doublon_chaine` ne diffèrent que par le type dans la signature et les crochets des appels internes : tout le reste du code est identique, ce qui motive précisément les bornes de traits (`[T: …]`) du chapitre 10 — à ceci près que l'égalité structurelle, elle, est déjà définie pour les types concrets comparables.

**Exercice 5.**

```tomrun
def queue[T](a: Array[T]) -> Array[T]:
    let mut r = array_new[T]()
    let mut i = 1
    while i < array_len[T](a):
        r = array_push[T](r, a[i])
        i += 1
    return r

def renverse_rec[T](a: Array[T]) -> Array[T]:
    if array_len[T](a) == 0:
        return a
    return array_push[T](renverse_rec[T](queue[T](a)), a[0])

def main() -> Int:
    let r = renverse_rec[Int]([1, 2, 3])
    let _a = stdout_write(concat(to_string(r[0]), concat(to_string(r[1]), to_string(r[2]))))
    let _b = stdout_write("\n")
    return 0
```

```sortie
321
```

**Exercice 6.** La monomorphisation produit une spécialisation par combinaison d'arguments de type *effectivement appelée*, pour les fonctions comme pour les types (noms manglés visibles dans `tomc ir` : `identite__int`, etc.). Ajouter un appel `empiler[Bool]` ajoute toutes les spécialisations `Bool` de la chaîne d'appels concernée — ni plus (les combinaisons jamais appelées ne sont pas produites), ni moins. La vérification se fait en comparant les sorties de `tomc ir` avant et après.

## A.10 Chapitre 10 — Traits

**Exercice 1.**

```tomrun
trait Nom:
    def nom(x: Self) -> String

struct Personne:
    prenom: String

struct Equipe:
    titre: String

impl Nom for Personne:
    def nom(x: Personne) -> String:
        return x.prenom

impl Nom for Equipe:
    def nom(x: Equipe) -> String:
        return x.titre

def salue[T: Nom](v: T) -> String:
    return concat("bonjour, ", nom(v))

def main() -> Int:
    let _a = stdout_write(concat(salue[Personne](Personne("Ada")), "\n"))
    let _b = stdout_write(concat(salue[Equipe](Equipe("TOM FC")), "\n"))
    return 0
```

```sortie
bonjour, Ada
bonjour, TOM FC
```

**Exercice 2.** Pour `Int`, `quadruple(3)` rend 12. Pour `String` : le programme est refusé à la compilation par `TOM-TYPE-019` (« borne de trait non satisfaite : aucune implémentation de "Double" pour String »), produit *au point d'appel*, lors de la vérification de la spécialisation `quadruple[String]` — pas à l'exécution, et pas dans le corps générique, qui lui est correct sous l'hypothèse de la borne.

**Exercice 3.** (a) `TOM-TYPE-019` : l'implémentation doit définir exactement les méthodes de la signature ; ajouter la méthode manquante (ou la retirer du trait). (b) `TOM-NAME-010` : deux implémentations du même couple (trait, type) dans le programme ; n'en conserver qu'une. (c) `TOM-TYPE-019` : « aucune borne de trait de T ne fournit la méthode » ; déclarer le paramètre `[T: LeTrait]`.

**Exercice 4.**

```tomrun
import std.text

enum Forme:
    Cercle(Int)
    Carre(Int)

struct Adresse:
    rue: String
    ville: String

impl text.Affichable for Forme:
    pure def affiche(x: Forme) -> String:
        let mut s = ""
        match x:
            Cercle(r):
                s = concat("cercle de rayon ", to_string(r))
            Carre(c):
                s = concat("carré de côté ", to_string(c))
        return s

impl text.Affichable for Adresse:
    pure def affiche(x: Adresse) -> String:
        return concat(x.rue, concat(", ", x.ville))

def main() -> Int:
    let _a = stdout_write(concat(text.vers_chaine[Int](42), "\n"))
    let _b = stdout_write(concat(text.vers_chaine[Bool](true), "\n"))
    let _c = stdout_write(concat(text.vers_chaine[Forme](Cercle(3)), "\n"))
    let _d = stdout_write(concat(text.vers_chaine[Adresse](Adresse("1 rue des Lilas", "Paris")), "\n"))
    return 0
```

```sortie
42
true
cercle de rayon 3
1 rue des Lilas, Paris
```

(Les deux `impl` sont licites : ils sont dans le module des types — la règle de l'orphelin est satisfaite par le type, le trait appartenant à `std.text`.)

**Exercice 5.** Le point délicat est le tableau vide : une méthode de trait reçoit toujours une valeur de `Self` en premier argument, il n'existe donc pas de « zéro » accessible sans valeur témoin. La conception propre consiste à ne déclarer que l'addition et à rendre une `Option` :

```tomrun
trait Somme:
    def plus(a: Self, b: Self) -> Self

impl Somme for Int:
    def plus(a: Int, b: Int) -> Int:
        return a + b

impl Somme for Float:
    def plus(a: Float, b: Float) -> Float:
        return a + b

def somme_tous[T: Somme](a: Array[T]) -> Option[T]:
    if array_len[T](a) == 0:
        return None
    let mut total = a[0]
    let mut i = 1
    while i < array_len[T](a):
        total = plus(total, a[i])
        i += 1
    return Some(total)

def main() -> Int:
    let r = somme_tous[Int]([1, 2, 3, 4])
    let mut t = ""
    match r:
        Some(v):
            t = to_string(v)
        None:
            t = "vide"
    let _a = stdout_write(concat(t, "\n"))
    return 0
```

```sortie
10
```

**Exercice 6.** `impl Dessinable for Carte` est légal dans `jeu.tom` (module du type) et dans `affichage.tom` (module du trait) ; partout ailleurs, `TOM-NAME-011` (implémentation orpheline). Pour `impl Dessinable for Int` : `Int` appartient au module racine de la bibliothèque standard ; l'implémentation n'est donc licite que dans `affichage.tom` (module du trait) — dans `jeu.tom`, elle serait orpheline des deux côtés.

## A.11 Chapitre 11 — Lambdas et style fonctionnel

**Exercice 1.**

```tomrun
def compte_si(a: Array[Int], p: fn(Int) -> Bool) -> Int:
    let mut n = 0
    for x in a:
        if p(x):
            n += 1
    return n

def est_pair(x: Int) -> Bool:
    return x % 2 == 0

def main() -> Int:
    let a = [1, 2, 3, 4, 5, 6]
    let _a = stdout_write(concat(to_string(compte_si(a, est_pair)), "\n"))
    let _b = stdout_write(concat(to_string(compte_si(a, x => x > 4)), "\n"))
    return 0
```

```sortie
3
2
```

**Exercice 2.** La première lambda capture `seuil` *par valeur* au moment de sa création : elle compare donc toujours à 10, même après `seuil = 100`. Sur `[5, 15, 50, 150]`, le premier `filter_array` rend `[15, 50, 150]` ; la lambda fraîche, créée après la mutation, capture 100 et rend `[150]`. Les trois règles qui expliquent tout : capture à la création, par valeur, immuable dans la lambda.

**Exercice 3.**

```tomrun
def pipeline(s: String) -> Result[String, ParseError]:
    let double = map_result[Int, Int, ParseError](parse_int(s), x => 2 * x)
    return map_result[Int, String, ParseError](double, y => to_string(y))

def main() -> Int:
    let mut t = ""
    match pipeline("21"):
        Ok(v):
            t = v
        Err(e):
            t = "échec"
    match pipeline("abc"):
        Ok(v):
            t = concat(t, concat(" / ", v))
        Err(e):
            t = concat(t, " / échec")
    let _a = stdout_write(concat(t, "\n"))
    return 0
```

```sortie
42 / échec
```

À la première étape, `T = Int`, `U = Int`, `E = ParseError` ; à la seconde, `T = Int`, `U = String`, `E = ParseError` — l'erreur ne change jamais de type dans une chaîne `map_result`.

**Exercice 4.** L'adaptation suit le programme de la section 11.5.2 en remplaçant `Option` par `Result[Int, String]`, `Some` par `Ok`, et en choisissant un `g` qui rend `Err` sur certaines entrées : les lois restent vraies *y compris sur les chemins d'échec*, parce que `flat_map_result` ne touche pas aux `Err`. L'égalité structurelle est indispensable : comparer deux `Result` par `==` compare le constructeur *et* la charge ; sans elle, il faudrait décomposer chaque résultat à la main pour énoncer la moindre loi — et les lois sont des égalités, il leur faut un `==` de plein droit.

**Exercice 5.**

```tomrun
import std.collections

def main() -> Int:
    let a = [5, 12, 7, 20, 3]
    let gardes = filter_array[Int](a, x => x > 6)
    let plus_un = map_array[Int, Int](gardes, x => x + 1)
    let total = collections.fold[Int, Int](plus_un, 0, (acc, x) => acc + x)
    let _a = stdout_write(concat(to_string(total), "\n"))
    return 0
```

```sortie
42
```

([12, 7, 20] filtrés, [13, 8, 21] après `map`, somme 42.) La version fonctionnelle énonce le *quoi* en trois lignes sans variable d'état ; la version impérative montre le *comment* et expose les états intermédiaires. La préférence se discute — mais notez que la version fonctionnelle n'a ni indice à borner ni accumulateur à initialiser : deux classes de fautes ont disparu.

**Exercice 6.** Le corps de `trie` appellerait `cmp`, une *valeur* fonction reçue : sa pureté est inconnue du compilateur, donc l'appel est refusé dans un `pure def` (`TOM-TYPE-013`). Deux remaniements : (1) passer la comparaison par un *trait* borné (`[T: Comparable]`-style, méthodes déclarées `pure`) : la résolution statique rend la pureté vérifiable — on perd la souplesse des lambdas ad hoc, on gagne la garantie ; (2) retirer `pure` de `trie` : on garde la souplesse, on perd la garantie pour tous les appelants. Le choix dépend de ce que les appelants font de la pureté — c'est un arbitrage d'architecture, pas de syntaxe.

## A.12 Chapitre 12 — Modules et bibliothèque standard

**Exercice 1.** À publier : le type et exactement les opérations que `main` utilise (constructeur compris, via le type `pub`). Restent privés : les fonctions auxiliaires internes et tout champ d'implémentation qui n'a pas de raison d'être connu. La règle de décision : un nom est `pub` s'il fait partie du *contrat* du module, pas de sa cuisine.

**Exercice 2.** (a) `TOM-NAME-006` (nom non public d'un autre module) : rendre `secret` public, ou mieux, exposer une fonction publique qui l'emploie. (b) `TOM-NAME-008` (cycle d'imports) : casser le cycle en extrayant le code commun dans un troisième module. (c) `TOM-PARSE-010` : remonter l'`import` en tête de fichier. (d) `TOM-NAME-007` (module introuvable) : le module s'appelle `std.text`, sans « e ».

**Exercice 3.** Le projet `chaines` (structure vérifiée par `tomc test`). La fonction compte les voyelles ASCII octet par octet, via `string_bytes` :

```tom fichier=mots.tom
pub def compte_voyelles(s: String) -> Int:
    let bs = string_bytes(s)
    let mut n = 0
    for b in bs:
        if b == 97 or b == 101 or b == 105 or b == 111 or b == 117:
            n += 1
    return n
```

```tom fichier=tests/tests_mots.tom
import mots

pub def test_voyelles():
    assert(mots.compte_voyelles("bonjour") == 3, "bonjour a 3 voyelles")
    assert(mots.compte_voyelles("") == 0, "vide")
    assert(mots.compte_voyelles("bcdfg") == 0, "aucune")
    assert(mots.compte_voyelles("aeiou") == 5, "toutes")
```

```tom fichier=tom.toml
name = "chaines"
version = "0.1.0"
entry = "main.tom"
```

```tom
import mots

def main() -> Int:
    let _r = stdout_write(concat(to_string(mots.compte_voyelles("bonjour")), "\n"))
    return 0
```

```cli tomc test
PASS tests_mots::test_voyelles
tests : 1 PASS, 0 FAIL
```

Casser la fonction (par exemple compter aussi les consonnes) fait passer le test en `FAIL tests_mots::test_voyelles` et le résumé en `1 FAIL` : c'est ce rapport, lu avant tout débogage, qui désigne le test — donc le comportement — fautif.

**Exercice 4.**

```tomrun
import std.collections

def afficher(a: Array[Int]) -> String:
    let mut s = ""
    for x in a:
        s = concat(s, concat(to_string(x), " "))
    return s

def main() -> Int:
    let a = [4, 8, 15, 16, 23, 42]
    let produit = collections.fold[Int, Int](a, 1, (acc, x) => acc * x)
    let _a = stdout_write(concat("produit : ", concat(to_string(produit), "\n")))
    let trouve = collections.find[Int](a, x => x % 7 == 0)
    match trouve:
        Some(v):
            let _b = stdout_write(concat("divisible par 7 : ", concat(to_string(v), "\n")))
        None:
            let _b = stdout_write("aucun\n")
    let pairs = collections.count_if[Int](a, x => x % 2 == 0)
    let _c = stdout_write(concat("pairs : ", concat(to_string(pairs), "\n")))
    let r = collections.reverse[Int](a)
    let _d = stdout_write(concat("renversé : ", concat(afficher(r), "\n")))
    let _e = stdout_write(concat("original : ", concat(afficher(a), "\n")))
    return 0
```

```sortie
produit : 7418880
divisible par 7 : 42
pairs : 4
renversé : 42 23 16 15 8 4 
original : 4 8 15 16 23 42 
```

**Exercice 5.** Le programme suit le schéma : `now()` au démarrage, `read_text("journal.txt")` traité par `match` (un `Err` signifie « pas encore de journal » : on part d'un contenu vide), calcul de `elapsed_since`, concaténation de l'ancienne et de la nouvelle ligne, `write_text` traité par `match`. La durée est positive ou nulle parce que l'horloge *monotone* ne recule jamais : `monotonic_ns` est non décroissante dans un processus, contrairement à l'heure civile, qu'un réglage d'horloge peut faire reculer — c'est exactement pour cela que `std.time` mesure des durées et ne donne pas l'heure.

**Exercice 6.** Le graphe d'imports doit être acyclique : `fraction_io` importe `fraction` et `std.text`/`std.io` ; le programme d'exemple importe les deux modules métier ; `fraction` n'importe rien de métier. Noms `pub` de `fraction` : le type `Fraction`, son constructeur normalisant, les opérations arithmétiques et la comparaison — pas les auxiliaires de calcul (pgcd interne). Noms `pub` de `fraction_io` : `lire_fraction` (qui rend un `Result`, l'analyse pouvant échouer) et `fraction_vers_chaine`. Tout le reste est privé : c'est la liste des `pub` qui constitue l'API, et elle se justifie nom par nom.

**Exercice 7.** (a) `base64_encode_string("TO")` vaut `VE8=` (deux octets, un groupe de trois incomplet, d'où le padding `=`) et `hex_encode_string("TO")` vaut `544f` (0x54 = « T », 0x4F = « O », en minuscules). (b) Il affiche `2100-03-01T00:00:00Z` : 2100 est une année siècle non divisible par 400, donc non bissextile — février 2100 n'a que 28 jours, comme 1900 dans l'exemple du chapitre (2000, divisible par 400, était l'exception bissextile). (c) Parce que `log10` n'est pas une primitive : `std.math` le dérive de `log` — un logarithme népérien correctement arrondi suivi d'une division par `log(10)`, elle-même arrondie ; la composition perd quelques ulp (2.9999999999999996 au lieu de 3). La perte est bornée et documentée au catalogue `spec/stdlib-api.toml` [stdlib_1_5], au même titre que les domaines des fonctions : c'est le prix, affiché, de ne pas avoir fait de `log10` une douzième primitive libm.

## A.13 Chapitre 13 — FFI et `unsafe`

**Exercice 1.** Le programme complet (le C est dans `helper.c`, lié par `--link`) :

```tom fichier=helper.c
#include <stdint.h>

int64_t c_double(int64_t x) { return 2 * x; }
int64_t c_carre(int64_t x) { return x * x; }
```

```tom
unsafe module

extern def c_double(x: Int) -> Int
extern def c_carre(x: Int) -> Int

def main() -> Int:
    let mut r = 0
    unsafe:
        r = c_carre(7)
    let _a = stdout_write(concat(to_string(r), "\n"))
    return 0
```

```cli tomc build main.tom --link helper.c -o appelc
```

Le seul bloc `unsafe:` du programme contient les deux appels ou un seul — ici un seul suffit. L'exécution de `appelc` affiche 49 (c'est la session réelle de la figure du chapitre 13, étendue à `c_carre`).

**Exercice 2.** Les trois fautes minimales : (a) un `import` placé avant la ligne `unsafe module` — `TOM-PARSE-011` ; correction : la ligne `unsafe module` redevient la première du fichier. (b) Un programme *sans* `unsafe module` qui déclare un `extern def` ou contient un bloc `unsafe:` — `TOM-TYPE-022` ; correction : ajouter la ligne en tête, ou renoncer à la FFI dans ce module. (c) Un appel à l'`extern` hors d'un bloc `unsafe:` dans un module pourtant déclaré — `TOM-TYPE-021` ; correction : déplacer l'appel dans un bloc `unsafe:`. Dans les trois cas, la correction porte sur la ligne qui *déclare* le franchissement de frontière, jamais sur l'appel lui-même : c'est le principe du chapitre.

**Exercice 3.** L'enveloppe est nécessaire pour deux raisons. D'abord le nom : `sqrt` est déjà une fonction du prélude TOM ; déclarer `extern def sqrt` entrerait en collision avec elle. Ensuite la liaison : le symbole C appelé est le nom TOM exact, et l'enveloppe `c_racine` maîtrise entièrement sa propre définition (elle appelle `sqrt` de `<math.h>` dans le C, où les conventions de la bibliothèque mathématique sont chez elles). Le programme TOM ne voit qu'un `extern def c_racine(x: Float) -> Float` scalaire, parfaitement dans les règles.

**Exercice 4.** Le module enveloppe déclare `unsafe module`, les deux `extern`, et deux fonctions `pub` ordinaires qui contiennent, chacune, le bloc `unsafe:` nécessaire. Le programme principal importe ce module et appelle les fonctions `pub` : il ne contient ni `extern` ni bloc `unsafe:`, et compile *sans* la ligne `unsafe module` — vérifié par `tomc check`. La frontière dangereuse est ainsi confinée dans un seul fichier, auditable en une lecture ; tout le reste du projet vit dans le monde sûr. (La liaison, elle, reste une affaire de construction : `tomc build … --link` au moment de produire l'exécutable.)

**Exercice 5.** Le refus est `TOM-TYPE-023`, mais sa raison a changé de nature depuis la 1.3 : `String` est désormais admise en *paramètre* d'`extern` (prototype dérivé pointeur + longueur, §13.9) — c'est le *retour* qui reste interdit, car rendre une chaîne obligerait à trancher implicitement qui possède le tampon rendu et qui le libère. Deux voies licites : (1) `CString` : déclarer `extern def nom_biblio() -> CString` et convertir immédiatement le résultat par `cstr_to_string` dans le bloc `unsafe:` — le `CString` rendu est *emprunté* à la bibliothèque (souvent une chaîne statique), TOM ne le libère jamais ; la copie produite par la conversion est une `String` TOM ordinaire, propriété du programme, qui vit aussi longtemps que nécessaire. (2) Un tampon prêté en `mut` : déclarer un `Array[Byte]` rempli par le C (paramètre `mut buf: Array[Byte]`, longueur rendue par un paramètre `out` ou en retour) — le tampon reste une allocation TOM, propriété du programme TOM avant, pendant et après l'appel ; le C n'y écrit que pendant l'appel et ne le libère jamais. Dans les deux cas, la propriété est écrite dans la déclaration : c'est exactement ce qu'un retour `String` ne pourrait pas dire.

**Exercice 6.** Les trois déclarations (la poignée est un `extern type` déclaré dans le même module) :

```tom
unsafe module

extern type Flux
extern def flux_ouvre(out f: Flux) -> Int
extern def flux_remplit(f: Flux, mut buf: Array[Byte],
                        out n: Int) -> Int
extern def flux_ferme(owned f: Flux)
```

Justifications par la matrice du §13.10 : la poignée fabriquée par l'ouverture arrive par un paramètre `out` (admis sur les types opaques : le C écrit le pointeur dans l'emplacement de la variable `let mut` de l'appelant). Le tampon est un emprunt `mut` : le C y écrit pendant l'appel, mais le tampon reste une allocation TOM — `owned` y est *interdit* (matrice : `Array[T]` refuse `owned`), parce que le tampon vit dans une allocation à en-tête (compteur, longueur, capacité) que le C ne peut pas libérer correctement. La longueur utile est un `out` sur scalaire. La fermeture prend la poignée en `owned` : la propriété est transférée au C, qui la détruit ; après l'appel, le programme TOM ne doit plus utiliser la valeur — `owned` le documente dans la signature, là où un emprunt par défaut le tairait.

## A.14 Chapitre 14 — Comment TOM compile

**Exercice 1.** La passe se lit dans la famille du code : `LEX` = passe 1, `PARSE` = passe 2, `NAME` = passe 3, `TYPE` = passe 4, `VERIFY` (contrats) = passe 5, `BUILD` = passe 6 et au-delà. Un échec de passe 1 : le `1e3` du chapitre 3 (`TOM-LEX-006`) — le texte n'est même pas découpé en jetons valides. Un échec qui ne peut survenir qu'en passe 4 : `TOM-TYPE-013` (pureté) ou `TOM-TYPE-001` — il faut avoir résolu les noms (passe 3) et construit l'arbre pour seulement *énoncer* le problème ; aucune passe antérieure ne dispose des informations nécessaires.

**Exercice 2.** Dans l'IR d'un tel programme, on repère : les emplacements `%sN` (variables locales allouées), les temporaires `%tN` (résultats intermédiaires, en forme SSA — une seule affectation chacun), et le `match` abaissé en lecture de l'étiquette (`get.tag`) suivie de comparaisons et de sauts conditionnels vers les blocs des bras. Les positions source (`@ligne:colonne`) sont portées par les instructions qui correspondent à des opérations du programme source — appels, opérations —, pas par la machinerie (allocations, sauts).

**Exercice 3.** Le résultat attendu, et constaté sur le corpus du chapitre : identité complète — stdout, stderr et code de sortie —, y compris pour le programme en échec : le message `TOM-RUN-*` est émis par le *runtime*, commun aux deux backends, donc identique au caractère près, et le code est 101 des deux côtés. C'est la propriété de parité : le backend change la manière de produire le code, jamais la sémantique observable.

**Exercice 4.** Le script distingue d'abord le code de `tomc` lui-même : 0 (succès), 1 (programme refusé — lire les diagnostics), 2 (usage — relire la commande), 3 (échec d'outillage du backend, par exemple `TOM-BUILD-004` côté LLVM). Sous `tomc run`, un code 101 signale une erreur fatale *du programme* (le message `TOM-RUN-*` le confirme), tandis que tout autre code non nul est le code rendu par le `main` du programme — un succès du point de vue du langage. Les programmes d'exemple : un chapitre quelconque pour 0 ; `types.tom` du chapitre 3 pour 1 ; une commande mal formée pour 2 ; les programmes à dépassement ou à contrat violé pour 101.

**Exercice 5.** L'expérience montre la discipline complète : les contrats sont *ré-analysés à chaque vérification*. Si vous modifiez le corps de façon à violer la clause, soit le prouveur ne peut plus la démontrer — le rapport la fait repasser en `RUNTIME_CHECKED` —, soit, dans tous les cas, le contrôle à l'exécution, qui subsiste même pour les clauses PROVED, arrête le programme fautif par `TOM-RUN-011` dès qu'un appel la viole. Il n'existe donc pas d'état « prouvé une fois, faux pour toujours » : PROVED est un jugement sur le programme *tel qu'il est écrit*, recalculé à chaque `check`.

**Exercice 6.** (a) Dans l'IR optimisée, `2 * 30 + 1` n'apparaît plus comme deux opérations : `%t5 = const 61 : Int` alimente directement le `store` de `seuil` — le pliage de constantes a évalué l'expression à la compilation, ce qui était licite car ces opérations (ici sous formes natives `imuln`/`iaddn`, prouvées par le PGO) ne peuvent pas échouer. Avec `--no-opt`, les deux instructions subsistent. (b) Le bloc de jonction vide `bb3` (un simple `br -> bb4`) disparaît : une fois le branchement abaissé, plus aucun bloc ne saute vers lui — bloc inaccessible, donc mort par construction ; sa suppression ne peut rien changer, pas même un piège, puisqu'il ne s'exécutait jamais. (c) Deux conservations typiques : le `check.contract` de `aire` — un contrôle de contrat n'est jamais éliminé, même quand son résultat semble certain (OD-069) — et l'appel `call @…aire(…)` lui-même : un appel peut avoir des effets, il est hors de la liste blanche de l'élimination. Plus généralement, toute opération entière *vérifiée* dont le résultat serait inutilisé resterait en place : elle peut lever TOM-RUN-001, et supprimer un piège serait changer le programme.

## A.15 Chapitre 15 — Les zêtas

**Exercice 1.**

```tomrun
import std.text

zeta propre(s: String) -> String:
    return text.trim_ascii(s)

zeta minuscules(s: String) -> String:
    return text.to_lower_ascii(s)

zeta encadre(s: String) -> String:
    return concat("[", concat(s, "]"))

chain nettoyage = zeta propre >> zeta minuscules >> zeta encadre

def main() -> Int:
    let r = run(nettoyage, "  TOM ZÊTA  ")
    let _a = stdout_write(concat(r, "\n"))
    return 0
```

```sortie
[tom zÊta]
```

La prédiction demandait d'anticiper le piège du chapitre : `to_lower_ascii` ne convertit que l'ASCII — le `Ê`, caractère multi-octets, survit inchangé au milieu du mot en minuscules.

**Exercice 2.** La trace compte deux lignes par étape *exécutée* (début, fin). Chaîne de quatre étapes : succès complet = 8 lignes. Échec à la deuxième étape = 4 lignes (les deux étapes atteintes), et les étapes 3 et 4 n'y laissent *aucune* ligne — pas même un « début » : la trace prouve le court-circuit, elle ne le raconte pas. L'étape d'affichage ajoutée en quatrième position reste donc muette dans le cas d'échec, ce qui est exactement la démonstration demandée.

**Exercice 3.**

```tomrun
struct Config:
    facteur: Int

struct Seuil:
    minimum: Int

zeta scale(x: Int) -> Int:
    context cfg: Config
    return x * cfg.facteur

zeta amplifie(x: Int) -> Int:
    context cfg: Config
    return x + cfg.facteur

zeta borne(x: Int) -> Int:
    context seuil: Seuil
    if x < seuil.minimum:
        return seuil.minimum
    return x

def main() -> Int:
    let r = run(zeta scale >> zeta amplifie >> zeta borne, 4, cfg = Config(3), seuil = Seuil(20))
    let _a = stdout_write(concat(to_string(r), "\n"))
    return 0
```

```sortie
20
```

La signature fusionnée est `{cfg: Config, seuil: Seuil}` : la ressource `cfg`, déclarée à l'identique par deux étapes, n'y figure qu'*une* fois — c'est le sens de la fusion. Changer le type de `cfg` dans une seule zêta (par exemple `context cfg: Seuil` dans `amplifie`) rend la fusion impossible : `TOM-TYPE-026`, conflit de contextes.

**Exercice 4.** Le diagnostic est `TOM-TYPE-013` : dans un `pure def`, `run` n'accepte qu'une chaîne d'effets `Pure` — la règle de pureté ordinaire s'applique à l'exécution de zêtas. Deux corrections : (1) retirer `pure` de la fonction — la fonction *déclare* alors, par l'absence du mot-clé, qu'elle peut avoir des effets, et ses propres appelants en sont informés ; (2) purifier la chaîne — retirer l'effet `IO` de la zêta (en sortant l'affichage de son corps) : la chaîne *déclare* `Pure`, et la fonction peut garder son `pure`. La première correction déplace l'impureté vers le haut, la seconde l'élimine à la source ; le compilateur ne choisit pas, il fait en sorte que le choix soit écrit.

**Exercice 5.** Le graphe donne, d'un coup d'œil, ce que la source disperse : l'inventaire complet des zêtas du programme (tous modules confondus), leurs types d'entrée/sortie, leurs contextes et leurs effets, et l'ordre des chaînes. Depuis la 1.1.2, il donne aussi les *opérateurs* : chaque étape porte l'opérateur qui la relie à la suivante (`"op": ">>"` ou `">>?"`, `null` sur la dernière) et les arêtes DOT sont étiquetées — on sait donc quelle étape court-circuite sans relire la déclaration. Ce que la source seule donne encore : les corps des zêtas (le graphe ne décrit que les signatures et la composition) et les contrats. Note historique : en 1.1.1, ni le JSON (étapes listées par noms) ni le DOT (arêtes sans étiquette) ne distinguaient `>>` de `>>?` — c'était l'écart spec/implémentation signalé dans le chapitre, corrigé par la 1.1.2.

**Exercice 6.** La chaîne reste exécutable depuis le même `main`, à une condition : chaque site `run` doit fournir la ressource nouvelle. La signature fusionnée grandit d'une ressource ; oublier l'injection donne `TOM-TYPE-027`, dont le diagnostic *nomme* la ressource manquante. Aucune autre partie du programme n'est à toucher : ni les étapes existantes, ni leurs corps — c'est la propriété de composition que le chapitre annonçait, vérifiée par l'expérience.

## A.16 Chapitre 16 — Projet final

**Exercice 1.** Les champs supplémentaires se rangent dans `Position` (trait au coup : `String` ou `Bool` selon le niveau de fidélité choisi, droits de roque : quatre `Bool` ou une `String`, case en passant : `Option[Int]`, compteurs : deux `Int`). Le point de conception : l'étape d'analyse doit traiter l'absence des champs comme le cas de base (chaîne de placement seule) et leur présence comme des extensions — la FEN complète et la FEN réduite du projet partagent le même premier champ, lu en premier ; la suite est optionnelle, ce que le type de retour de l'analyseur doit refléter honnêtement.

**Exercice 2.** Les quatre contrôles se placent dans l'étape `analyser` (ou une étape de validation chaînée par `>>?`), chacun rendant son `Err` distinct : « deux rois blancs », « pion sur la rangée 8 », etc. La position du projet les satisfait tous (un roi par camp, aucun pion sur les rangées extrêmes, 8 pions et 16 pièces par camp au plus) — elle doit rester acceptée, et c'est le premier test à réécrire après l'ajout des contrôles.

**Exercice 3.** Dans la position du projet : les Blancs ont leurs deux fous (b5 et c1) → +30 ; les Noirs ont aussi les leurs (c8 et f8) → +30 ; aucun pion doublé dans aucun camp (colonnes toutes distinctes de part et d'autre). Balance inchangée : 0 — c'est le test de non-régression. Pour faire la différence, une position où un camp a la paire de fous et des pions doublés, l'autre non : l'écart prédit à la main (bonus et malus signés) doit se retrouver au point près dans le rapport du programme.

**Exercice 4.** La position de départ donne le même rapport que celle du projet : 16 pièces et 3 900 points par camp, balance 0, « matériel égal » — les deux positions ont des effectifs complets et identiques, seul leur *placement* diffère, et notre évaluation, purement matérielle, est aveugle au placement (c'est sa limite documentée). Pour une position de partie célèbre, la prédiction se fait en comptant les pièces présentes sur le diagramme et en appliquant le barème du projet ; tout écart entre prédiction et rapport désigne une erreur de comptage — d'un côté ou de l'autre — et se tranche en recomptant.

**Exercice 5.** À rendre `pub` : les trois déclarations de zêtas et la déclaration `chain` (ainsi que les types `Position` et `Rapport` qu'elles mentionnent, faute de quoi la chaîne publique parlerait de types invisibles). Si la chaîne reste privée, le second programme est refusé à l'importation de son nom (`TOM-NAME-006`, nom non public d'un autre module) alors même que les zêtas seraient publiques : une chaîne est un nom comme un autre, et sa visibilité se déclare comme les autres.

**Exercice 6.** Esquisse attendue : une fonction de génération par pièce, recevant la `Position` et la case de départ, rendant un `Array[Int]` de cases d'arrivée (ou un `Result` si l'on veut distinguer les refus) ; les erreurs se rangent en deux familles — case de départ vide ou adverse : échec *prévisible* de l'appel, donc `Option`/`Result` ; case hors plateau produite par le calcul : contradiction interne, que les types (cases 0..63) et, si l'on veut, un contrat `requires` doivent rendre impossible. La comparaison avec SYBIL montre la même ossature — représentation, génération, évaluation séparées — à une tout autre échelle : c'est la marque que les constructions du livre portent au-delà du projet.

## A.17 Chapitre 17 — Une bibliothèque de confort pour TOM (projet conçu)

**Exercice 1.** Le comptage par `fold` : plier la liste doublée avec l'accumulateur `0` et la fonction `(acc, x) => acc + 1` quand `x > 0`, `acc` sinon — en TOM, une lambda est une expression, donc on écrit le test dans l'expression rendue par la lambda du pli, ou plus simplement on compte les positifs avant doublement. La sortie est inchangée : `total=64`, `nombre=2`, `premier=24`. Le point de l'exercice : `count_if` n'est qu'un pli spécialisé, et c'est précisément ce genre de spécialisation que la bibliothèque de confort propose de nommer.

**Exercice 2.** Avec aucun score supérieur à 10 : le filtrage rend un tableau vide, la transformation d'un tableau vide est un tableau vide, le pli sur un tableau vide rend l'accumulateur initial (`total=0`), le comptage vaut 0, et `find` rend `None`, donc la troisième ligne est `premier=aucun`. Sortie prédite et vérifiée par exécution : `total=0`, `nombre=0`, `premier=aucun`. Aucune étape ne déclenche d'erreur fatale : le cas vide est un cas ordinaire, et c'est la propriété que `first` devra conserver en rendant `None`.

**Exercice 3.** Trois raisons, au moins : (1) TOM n'a pas de méthodes (décision D-02) — l'appel se fait par fonctions libres, jamais par point sur une valeur ; (2) tout appel générique exige ses crochets explicites (`TOM-TYPE-014`) — ni `where` ni `sort` ne peuvent deviner leurs paramètres de type dans cette écriture ; (3) un tri sans clé ni ordre déclaré contredit la discipline du langage — l'ordre utilisé doit être écrit (clé extraite ou trait d'ordre), pas hérité d'une convention invisible. On peut ajouter : la chaîne par points masque les valeurs intermédiaires, là où TOM compose par liaisons nommées ou par zêtas en `>>`/`>>?`.

**Exercice 4.** Éléments de réponse attendus, sur l'exemple du comptage des pièces : une signature du type `count_by[T, K](a: Array[T], cle: fn(T) -> K)` rendant des groupes étiquetés par clé ; comportement sur l'entrée vide : aucun groupe, jamais d'erreur ; justification : le comptage par catégorie du chapitre 16 et les effectifs de SYBIL-TOM. La formulation exacte peut différer ; sont jugés la présence des génériques explicites, le traitement du cas vide en valeur (`Option`/`Result` ou collection vide selon le cas), et la justification par un usage réel plutôt que par goût.


---

<!-- Chapitre : 91-annexe-b-diagnostics.md -->
# Annexe B — Lire les diagnostics

## B.1 L'anatomie d'un diagnostic

Tout message de `tomc` suit le même format, qu'il faut savoir décomposer :

```text
fichier.tom:ligne:colonne: erreur[TOM-TYPE-001]: types incompatibles : attendu Int, obtenu String
  aide : …
  note : …
```

- la **position** (fichier, ligne, colonne) désigne l'endroit du texte responsable — pour une violation de contrat, c'est la position de la clause ; pour une erreur d'exécution, celle de l'opération ;
- la **sévérité** : `erreur` (bloquant), `avertissement` (non bloquant, mais à lire), `erreur d'exécution` (le programme tournait, code de sortie 101) ;
- le **code** `TOM-<FAMILLE>-<NNN>`, stable d'une version à l'autre, qui identifie la règle enfreinte ;
- le **message**, puis éventuellement une ligne `aide` (la correction probable) et des `note` (les positions liées, par exemple la première déclaration d'un nom redéclaré).

Les familles : `LEX` (texte et littéraux), `PARSE` (grammaire), `NAME` (noms, visibilité, modules), `TYPE` (types, pureté, contrats statiques, zêtas), `MUT` (mutations non déclarées), `RUN` (erreurs d'exécution), `VERIFY` (vérificateur), `BUILD` (construction, manifeste, amorçage), `LINT` (avertissements de style, jamais bloquants).

## B.2 `tomc explain` : la fiche de chaque code

Chaque code possède une fiche intégrée au compilateur :

```tom
def main() -> Int:
    return 0
```

```cli tomc explain TOM-RUN-008
TOM-RUN-008
  sévérité : erreur
  description : Accès à un tableau hors bornes (DR-06, 0.3)
  statut : enregistré
```

Réflexe à acquérir : devant un code inconnu, `tomc explain <code>` *avant* toute autre recherche. La fiche donne la sévérité, la description normative et le statut du code.

## B.3 Les codes rencontrés dans ce livre

Compilation — `TOM-LEX-002` indentation irrégulière (saut de plus d'un niveau, tabulation) ; `TOM-LEX-005` échappement inconnu dans une chaîne ; `TOM-LEX-006` littéral numérique mal formé (`1e3`) ; `TOM-PARSE-003` comparaisons chaînées ; `TOM-PARSE-004` mot réservé utilisé comme construction (`throw`, `try`…) ; `TOM-PARSE-009` clause de contrat mal placée ; `TOM-PARSE-010` import après une déclaration ; `TOM-PARSE-011` `unsafe module` mal placé ; `TOM-PARSE-012` clause `context`/`effects` hors d'une zêta ; `TOM-PARSE-013` déclaration FFI 1.3 mal formée (`extern type` sans nom, `extern struct` sans champ, `export` non suivi de `def`, mode écrit hors d'un paramètre FFI) ; `TOM-NAME-002` nom redéclaré dans une portée ; `TOM-NAME-004` `main` absent ; `TOM-NAME-005` nom de type ou de variant déjà pris ; `TOM-NAME-006` nom non public d'un autre module ; `TOM-NAME-007` module introuvable ; `TOM-NAME-008` cycle d'imports ; `TOM-NAME-009` alias d'import déjà pris ; `TOM-NAME-010` deux implémentations d'un même couple (trait, type) ; `TOM-NAME-011` implémentation orpheline ; `TOM-NAME-012` `zeta <nom>` ne désigne pas une zêta ; `TOM-TYPE-001` types incompatibles ; `TOM-TYPE-006` opération non supportée sur ce type (moins unaire sur `UInt`, `==` sur `Unit`, indexation d'un non-tableau…) ; `TOM-TYPE-007` avertissement : `Result` ignoré ; `TOM-TYPE-009` type indéterminé pour `None`/`Ok`/`Err` ou un littéral vide ; `TOM-TYPE-010` `?` incompatible avec le type de retour ; `TOM-TYPE-011` `match` non exhaustif ; `TOM-TYPE-012` motif invalide ; `TOM-TYPE-013` pureté violée ; `TOM-TYPE-014` crochets de générique manquants ou faux à l'appel ; `TOM-TYPE-016` clause de contrat non booléenne ; `TOM-TYPE-017` `result` hors d'un `ensures` ; `TOM-TYPE-018` `?` dans une clause de contrat ; `TOM-TYPE-019` implémentation de trait non conforme, ou borne non satisfaite ; `TOM-TYPE-020` paramètre de lambda sans type inférable ; `TOM-TYPE-021` appel `extern`, accès à un champ d'`extern struct` ou fonction FFI du prélude hors d'un bloc `unsafe:` ; `TOM-TYPE-022` FFI hors d'un module `unsafe module` ; `TOM-TYPE-023` type non admis dans une signature `extern` (ensemble 1.3 : scalaires, `Byte`, opaques, `extern struct`, `Array`/`String`/`CString` en paramètres, callbacks ; jamais `String`, `Array` ou `extern struct` par valeur en retour) ; `TOM-TYPE-030` type non admis comme champ d'`extern struct` ou dans une signature de callback ; `TOM-TYPE-031` mode de propriété (`mut`, `owned`, `out`) incompatible avec le type du paramètre ; `TOM-TYPE-032` argument d'un paramètre `out` qui n'est pas le nom d'une variable locale `let mut` ; `TOM-TYPE-033` callback non conforme (lambda avec captures, `def` de signature incompatible, autre valeur fonction) ; `TOM-TYPE-034` `export def` hors du module principal ou signature d'export non conforme ; `TOM-TYPE-024` effet de zêta utilisé mais non déclaré ; `TOM-TYPE-025` composition de zêtas incompatible ou chaîne cyclique ; `TOM-TYPE-026` conflit de fusion de contextes ; `TOM-TYPE-027` `run` invalide (entrée ou injections) ; `TOM-TYPE-028` valeur `Zeta` hors composition/exécution, ou zêta générique ; `TOM-TYPE-029` catégorie d'effet inconnue ou `Pure` combiné ; `TOM-MUT-001` mutation d'une liaison immuable (y compris capture de lambda).

Exécution (toutes fatales, code de sortie 101) — `TOM-RUN-001` dépassement entier ; `TOM-RUN-002` division ou reste par zéro ; `TOM-RUN-003` `assert` faux ; `TOM-RUN-004` retour de `main` hors de 0..255 ; `TOM-RUN-005` erreur interne du runtime ; `TOM-RUN-006` `random_int(a, b)` avec `a > b` ; `TOM-RUN-007` pile d'appels épuisée ; `TOM-RUN-008` indice hors bornes ; `TOM-RUN-009` conversion impossible ; `TOM-RUN-010` décalage de bits ≥ 64 ; `TOM-RUN-011` violation de contrat ; `TOM-RUN-012` conversion `int_to_byte` hors de [0, 255].

Avertissements de lint — `TOM-LINT-005` bras de `match` redondant ; `TOM-LINT-006` zêta privée inutilisée ; `TOM-LINT-007` ressource de contexte inutilisée. Les avertissements n'empêchent jamais la compilation ; les ignorer systématiquement est néanmoins une mauvaise habitude : ils signalent presque toujours une intention mal exprimée.

## B.4 Méthode de débogage en cinq temps

1. **Lire le code d'abord**, le message ensuite : la famille dit quelle passe parle, donc quelle sorte de faute chercher.
2. **Aller à la position** et relire la ligne *dans son contexte* — la faute est souvent dans la déclaration du nom ou du type, pas à l'endroit du message (les `note` pointent ces endroits liés).
3. **Suivre l'`aide`** lorsqu'elle existe : elle propose la correction la plus probable, pas toujours la bonne.
4. **Réduire** : extraire un programme minimal qui reproduit le diagnostic ; neuf fois sur dix, la réduction *est* l'explication.
5. **Vérifier une hypothèse à la fois** : corriger, relancer `tomc check`, relire. Le compilateur est déterministe — même texte, même diagnostic ; si le message change, vous avez appris quelque chose.


---

<!-- Chapitre : 92-annexe-c-aide-memoire.md -->
# Annexe C — Aide-mémoire du langage

## C.1 Le programme minimal

```tom
def main() -> Int:
    let _r = stdout_write("Bonjour, TOM !\n")
    return 0
```

Un fichier = un module. Au niveau fichier : uniquement des déclarations (`def`, `enum`, `struct`, `trait`, `impl`, `extern def`, `zeta`, `chain`) et des `import` en tête. Indentation : 4 espaces par niveau, jamais de tabulation. Commentaires par `#`. Pas de `;`, pas d'accolades.

## C.2 Types

```text
Int      entiers signés 64 bits, arithmétique vérifiée
UInt     entiers non signés 64 bits, bits (bit_and, shl…)
Float    IEEE-754 double précision
Bool     true / false
String   UTF-8 immuable ; longueurs et indices en octets (byte_len)
Unit     absence de valeur utile ; retour par défaut
Option[T]        Some(v) | None
Result[T, E]     Ok(v) | Err(e)
Array[T]         tableau à sémantique de valeur
fn(P1, P2) -> R  fonction (fermeture)
Zeta[In, Out]    zêta (valeur de compilation, chapitre 15)
```

Littéraux : `42`, `1_000_000`, `0xFF`, `0b1010`, `1.5`, `1.0e9` (partie fractionnaire obligatoire), `true`, `"texte\n"`, `[1, 2, 3]`.

## C.3 Liaisons et contrôle

```text
let x = e            liaison immuable (type inféré)
let x: T = e         liaison annotée (type vérifié)
let mut x = e        liaison mutable
x = e ; x += e …     affectations (=, +=, -=, *=, /=, %=)
p.champ = e ; a[i] = e    cibles membre et indexée
if c: … elif c: … else: …
while c: …
for x in tableau: …        (Array seulement, x immuable)
break ; continue ; return [e]
match v:                   motifs : littéraux, nom, _, V(x, y),
    Motif: …                 struct positionnel, imbriqués
```

## C.4 Fonctions, contrats, génériques

```text
[pub] [pure] def nom[T, U](x: T) -> U:
    requires <Bool>          clauses en tête de corps seulement
    ensures <Bool, result>   result : valeur de retour, ensures seul
    …
appel générique : f[T, U](args)   — crochets obligatoires
constructeur générique : Pile[Int](…)
lambda : x => e ; (x, y) => e ; (x: Int) => e   captures figées
```

## C.5 Priorités des opérateurs

```text
10  or                         (court-circuit)
20  and                        (court-circuit)
25  >>  >>?                    composition des zêtas, associatif à gauche
30  == != < <= > >=            non associatives
40  + -
50  * / %
60  not, - unaire
70  .  []  ()  ?               postfixes
```

## C.6 Prélude (sans import) — l'essentiel

```text
to_string(Int) -> String          float_to_string, uint_to_string,
                                  bool_to_string
stdout_write(String) -> Result[Unit, IoError]     [impure]
stdin_read_line() -> Result[String, IoError]      [impure]
parse_int(String) -> Result[Int, ParseError]
parse_float(String) -> Result[Float, ParseError]
int_to_float, float_to_int (†), int_to_uint (†), uint_to_int (†)
                                  († : échec fatal TOM-RUN-009)
concat(String, String) -> String ; byte_len(String) -> Int
assert(Bool, String) -> Unit      (faux : TOM-RUN-003)
abs, min, max (Int) ; sqrt, sin, cos, log, pow (Float)
arg_count() -> Int ; arg(Int) -> Option[String]
random_int(Int, Int) -> Int       [impure] inclusif ; a > b : RUN-006
bit_and, bit_or, bit_xor, bit_not (UInt) ; shl, shr (≥ 64 : RUN-010)
array_new[T]() ; array_len[T](a) ; array_push[T](a, x) -> nouveau
read_file / write_file / read_file_text / write_file_text  [impures]
path_exists, path_is_dir, list_dir, create_dir, remove_file,
remove_dir  (1.4)  [impures]
string_bytes, string_from_bytes, byte_at, monotonic_ns [impure]
map_option, flat_map_option, filter_option, unwrap_or_option
map_result, flat_map_result, map_error_result, unwrap_or_result
map_array, flat_map_array, filter_array   (crochets obligatoires)
```

## C.7 Bibliothèque standard (par `import std.<nom>`)

```text
std.text        trait Affichable (affiche) ;
                vers_chaine[T: Affichable](x) -> String ;
                repeat, is_empty, slice, starts_with,
                trim_ascii, to_upper_ascii, to_lower_ascii
std.collections fold, find, count_if, reverse,
                concat_arrays, slice_array
std.io          read_text, write_text, read_bytes, write_bytes
std.time        Instant, Duration (champ ns: Int) ; now,
                elapsed_since, between, duration_ms,
                duration_ns, add, sub ;
                (1.5) WallTime, Civil ; wall_now, wall_ns,
                to_civil, from_civil, format_iso,
                format_duration  [UTC seulement]
std.math (1.5)  pi, e, tau, log10, log2, abs_float, min_float,
                max_float, clamp, to_radians, to_degrees,
                is_nan, is_inf, is_finite, gcd, lcm  [pures]
                (+ prélude 1.5 : exp, tan, asin, acos, atan,
                atan2, hypot, floor, ceil, trunc, round,
                realtime_ns)
std.encoding    hex_encode, hex_decode, base64_encode,
(1.5)           base64_decode, hex_encode_string,
                hex_decode_string, base64_encode_string,
                base64_decode_string  [pures, erreurs : None]
std.json (1.4)  JsonValue (Null, Boolean, Integer, Floating, Text,
                List, Object), JsonEntry (key, value),
                JsonError (offset, message) ;
                parse -> Result, stringify, pretty,
                get, has, as_int, as_float, as_string, as_bool
                [fonctions pures]
std.path (1.4)  join, normalize, filename, dirname, extension,
                stem  [lexical POSIX, fonctions pures]
std.fs (1.4)    exists, is_dir, read_text, write_text, read_bytes,
                write_bytes, read_dir, make_dir, delete_file,
                delete_dir  [impures]
```

## C.8 Traits

```text
trait Nom:
    def methode(x: Self) -> T        signatures sans corps

impl[T] Nom for Type:
    def methode(x: Type) -> T: …     définitions complètes

borne : def f[T: Nom](x: T) -> …     un impl par couple (trait, type) ;
                                     module du trait ou du type
```

## C.9 Zêtas

```text
zeta nom(x: In) -> Out:
    context res: TypeRes, …          tête de corps, zêtas seulement
    effects Pure | IO, State, …      catégories fermées ; défaut Pure
    requires … ; ensures …           contrats ordinaires
    return …

référence : zeta nom                 type Zeta[In, Out]
composition : a >> b                 sortie == entrée, exact
              a >>? b                sortie Option/Result, court-circuit
chaîne : chain nom = zeta a >> zeta b >>? zeta c
exécution : run(chaine, entrée, res = valeur, …)
            injections nommées = contexte fusionné, exactement
outils : tomc run --zeta-trace ; tomc check --zeta-graph dot|json
```

## C.10 La commande `tomc`

```text
tomc check <f.tom> [--contracts] [--zeta-graph dot|json]
tomc build <f.tom> [-o exe] [--backend c11|llvm] [--link f.c]
                   [--zeta-trace] [--manifest m.json]
                   [--header h.h] [--shared]   (FFI 1.3, build seul)
tomc run <f.tom> [--zeta-trace] [-- args…]
tomc test [projet]      tomc fmt [--check] <f…>
tomc lint <f.tom>       tomc ir <f.tom>
tomc explain <TOM-XXX-NNN>    tomc --version
codes de sortie : 0 ok ; 1 programme refusé ; 2 usage ;
101 erreur fatale du programme exécuté
```

## C.11 FFI

```text
unsafe module                       première ligne significative du fichier
extern def nom(x: Int) -> Int       sans corps ; types admis 1.3 ci-dessous
unsafe:                             seul lieu d'appel des extern et
    r = nom(21)                     d'accès aux champs d'extern struct
liaison : tomc build f.tom --link aide.c

Byte                    uint8_t C ; int_to_byte (vérifiée, TOM-RUN-012),
                        byte_to_int ; aucune arithmétique, aucun littéral
extern type Nom         poignée opaque ; seule opération : == / !=
Option[Nom]             NULL <-> None (paramètre et retour)
extern struct Nom:      boîte à disposition C ; Nom() zéro,
    champ: Type         Nom(v1, ...) tous les champs ; passage par pointeur
Array[T], String        paramètres seulement : pointeur + longueur,
                        sans copie ; jamais en retour
CString                 const char * ; cstr_to_string / str_as_cstr
                        (bloc unsafe: seulement)
modes (extern/export)   défaut : emprunt lecture (pointeur const)
  mut                   Array, String, extern struct : écriture par C
  owned                 opaque, extern struct : propriété transférée au C
  out                   scalaire, opaque, Option[opaque], extern struct ;
                        à l'appel : nom d'une variable let mut
callback fn(P) -> R     def nommée ou lambda SANS capture (TOM-TYPE-033) ;
                        P, R : scalaires, Byte, opaques
export def nom(...)     module principal seul ; mêmes règles qu'extern
tomc build --header h.h en-tête C généré (TOM_FFI_ABI_VERSION 1)
tomc build --shared     bibliothèque partagée, sans main exigé
```


---

# QUATRIÈME PARTIE — DOCUMENTS NORMATIFS DE LA SPÉCIFICATION


---

## Fichier normatif : cli.toml
```toml
version = "2.0.0"
revision = "2026-12-21 (2.0 : backend natif x86-64 — option --backend native pour build et run, option --emit-asm pour build, diagnostic TOM-BUILD-006 ; 1.4, OD-098 : stdlib std.json/std.path/std.fs, aucune commande ni option nouvelle ; 1.3, OD-097 : --header et --shared pour build, spec/ffi.md §7.3 et §7.4 ; 1.2, OD-096 : option --no-pgo pour build, run et ir ; jalon 0.6 : backend llvm, commande ir, --link ; jalon 0.5 : tomc test, tom.toml, programmes multi-modules)"
status = "proposed"

[project]                       # OD-070, 0.5
file = "tom.toml, dans le répertoire du fichier d'entrée (build/run/check) ou à la racine du projet (test)"
fields = "name, version, entry : chaînes entre guillemets, une par ligne « champ = \"valeur\" » ; champ inconnu ou valeur non chaîne : TOM-BUILD-003 ; fichier facultatif"
modules = "build, run, check et lint acceptent un programme multi-modules : les imports du fichier d'entrée sont chargés récursivement (DR-07, OD-070) ; les diagnostics portent le nom du fichier où ils se produisent"

[exit_codes]                    # OD-014, ratifié
success = 0
compile_errors = 1
usage_or_io = 2
c_compiler_failure = 3
run = "tomc run rend le code de sortie du programme (101 pour une erreur d'exécution)"

[implementation_0_1]
implemented = ["check", "build", "run", "lint", "explain", "fmt", "test", "ir"]
not_implemented = []
build_output = "-o <exécutable> (par défaut : nom du source sans .tom) ; --emit-c <fichier.c> pour conserver le C produit ; --manifest <fichier.json> pour écrire un manifeste de build (SHA-256, DR-10)"
format = "--format human|json pour check, build et lint"
lint = "avertissements consultatifs TOM-LINT-001 à 007 (dont TOM-LINT-006 et 007, propres aux zêtas : spec/zeta.md §12) ; code 0 même avec avertissements, 1 si erreurs de compilation ; n'affecte ni check ni build (audit 2026-12-09, AUD-TOOL-002 ; plage corrigée par l'audit TOM Laboratory 2026-12-11, N4)"
process = "le compilateur C et le programme (tomc run) sont lancés sans shell (fork/execvp) ; TOM_CC est découpé sur les blancs (AUD-BACK-003)"
reproducibility = "le C est toujours compilé sous un nom fixe dans un répertoire temporaire : même source et même compilateur C donnent le même binaire (AUD-BACK-004)"
c_compiler = "variable d'environnement TOM_CC, sinon cc ; options -std=c11 -O2, édition de liens avec -lm"
platform = "POSIX (Linux, macOS) en 0.1"
[commands.check]
syntax = "tomc check <source.tom>"
contracts = "tomc check <source.tom> --contracts [--format human|json] : affiche le rapport des obligations de contrats (une entrée par clause, triée par position : fonction, sorte requires/ensures, texte source de la clause, position, statut PROVED/RUNTIME_CHECKED/UNKNOWN/FAILED, niveau P0 à P5, règles R1/R2/R3 et raison si PROVED ou FAILED). Le format JSON est normatif : {\"contracts\": {\"obligations\": [{\"function\": ..., \"kind\": \"requires\"|\"ensures\", \"clause\": ..., \"position\": {\"file\": ..., \"line\": ..., \"column\": ...}, \"status\": ..., \"level\": \"P0\"..\"P5\", \"rules\": [\"R1\"...], \"reason\": ...}]}} ; le format humain est une ligne par obligation avec les mêmes champs, dans le même ordre. La passe 5 s'exécute dans tous les cas ; --contracts ne fait qu'afficher le rapport. Sans --contracts, le rapport n'est pas affiché mais l'avertissement TOM-VERIFY-002 (obligation FAILED) reste émis. --contracts avec une autre commande (build, run, lint, fmt) est refusé (code 2, usage). Si la compilation échoue, aucun rapport n'est produit. Code de sortie : 0 si le programme compile (même avec des obligations FAILED, avertissement seulement), 1 si erreurs de compilation, 2 si usage ou lecture impossible. Spécification complète : spec/contracts.toml §9."
zeta_graph = "jalon ZÊTA (OD-092, spec/zeta.md §10.2) : « tomc check <source.tom> --zeta-graph dot|json » écrit sur stdout, après une compilation réussie, le graphe des zêtas et des chaînes du programme (nœuds : zêtas et chaînes ; arêtes : étapes étiquetées >> ou >>?). Le JSON est versionné ({\\\"version\\\": 1, \\\"zetas\\\": [...], \\\"chains\\\": [...]}) et déterministe (ordre des modules puis du source) ; le DOT est un « digraph zeta » équivalent. --zeta-graph avec une autre commande que check ou build est refusé (code 2, usage), comme --contracts ; une valeur autre que dot ou json est refusée (code 2, usage). Si la compilation échoue, aucun graphe n'est produit"
[commands.build]
syntax = "tomc build <source.tom> --target native --backend c11|llvm|native"
zeta = "jalon ZÊTA (OD-092, spec/zeta.md §10) : « --zeta-graph dot|json » comme pour check ; « --zeta-trace » émet dans le binaire l'instrumentation de trace des étapes (lignes « zeta-trace: … » sur stderr à l'exécution, aucune valeur du programme tracée) ; sans --zeta-trace, aucune instrumentation n'est émise (coût nul). --zeta-trace avec une autre commande que build ou run est refusé (code 2, usage)"
backend = "0.6 (OD-078) : --backend c11 (défaut) produit du C11 compilé par TOM_CC ; --backend llvm produit du LLVM IR assemblé et lié par clang-18 et llvm-link-18 (LLVM 18.1.3), avec le runtime C compilé en bitcode ; tout échec de l'outillage LLVM est TOM-BUILD-004 et le code de sortie est 3 ; --emit-llvm <fichier.ll> conserve le LLVM IR produit (avec --backend llvm seulement) ; un backend autre que c11 ou llvm est refusé (code 2, usage). Avec --backend llvm, le champ « tomc » du manifeste porte la version et le champ « command » décrit la chaîne LLVM normalisée ; c_sha256 devient l'empreinte du LLVM IR produit. 2.0 (TOM 2.0, chantier backend natif) : --backend native produit de l'assembleur x86-64 (syntaxe GAS) depuis la même TOM-IR que le backend llvm, après la couche d'optimisation existante, assemblé et lié par les outils système (cc pilote as/ld), avec le runtime C compilé en objet par TOM_CC ; Linux x86-64 seulement ; --emit-asm <fichier.s> conserve l'assembleur produit (avec --backend native seulement) ; tout refus de forme ou échec de l'outillage natif est TOM-BUILD-006 et le code de sortie est 3 ; --zeta-trace et --shared sont refusés explicitement avec le backend natif (code 2, usage). Avec --backend native, le champ « command » du manifeste décrit la chaîne native normalisée et c_sha256 devient l'empreinte de l'assembleur produit"
link = "0.6 (OD-079) : --link <fichier> (répétable) ajoute des fichiers sources C ou objets à la compilation / édition de liens, pour les deux backends ; sert à fournir les symboles des fonctions « extern » (FFI)"
header = "1.3 (OD-097, spec/ffi.md §7.3) : « tomc build --header <chemin> » écrit en outre un en-tête C des exports du programme : garde et macro TOM_FFI_ABI_VERSION (ABI FFI v1), typedefs des types opaques, déclarations des « extern struct » concernés, prototypes dérivés des « export def » et déclarations des aides publiques tom_ffi_abi_version, tom_ffi_alloc et tom_ffi_free ; en-tête autonome (<stdint.h>, <stdbool.h>) et déterministe ; sans aucun export, en-tête réduit à la garde, à la macro et aux aides — pas une erreur. Accepté par build seulement ; avec toute autre commande : refus d'usage (code 2)"
shared = "1.3 (OD-097, spec/ffi.md §7.4) : « tomc build --shared » produit une bibliothèque partagée sans main (runtime inclus ; seuls les symboles des « export def » et les aides tom_ffi_* sont visibles), pour les deux backends ; en ce mode, « main » n'est pas exigé (dérogation à TOM-NAME-004 propre au mode) et un « main » présent n'est pas exporté ; se combine avec --header et --link ; échec d'outillage : TOM-BUILD-001 (C11) ou TOM-BUILD-004 (LLVM). Accepté par build seulement ; avec toute autre commande : refus d'usage (code 2)"
pgo = "1.2 (OD-096, spec/pgo.md) : par défaut, le Proof-Guided Optimization est actif : les opérations arithmétiques entières dont la passe 5 prouve l'absence de débordement sont émises en forme native (les autres gardent l'aide vérifiée du runtime). « --no-pgo » désactive l'optimisation : émission intégralement vérifiée, comme en 1.1.2. L'option ne change ni la sémantique, ni les diagnostics, ni l'ordre d'évaluation ; elle est acceptée par build, run et ir, et refusée (code 2, usage) avec les autres commandes"
optimizer = "1.5 (OD-099, spec/optimizer.md) : par défaut, la couche TOM Optimizer est active sur l'IR produite en fin de passe 5 (pliage de constantes gardé, élimination de code mort à liste blanche) pour « tomc ir » et le backend llvm. « --no-opt » la désactive : l'IR est strictement identique à celle de la 1.4.0, à PGO égal. L'option ne change ni la sémantique, ni les diagnostics, ni l'ordre d'évaluation ; elle est acceptée par build, run et ir, refusée (code 2, usage) avec les autres commandes, et se combine librement avec --no-pgo. Le backend c11, qui ne consomme pas l'IR, est insensible à --no-opt"
manifest = "tomc build <source.tom> --manifest <fichier.json> : écrit après un build réussi un JSON déterministe {tomc, target, command, source, source_sha256, c_sha256, binary_sha256} ; commande C normalisée (TOM_CC découpé sur les blancs, puis -std=c11 -O2 -w -o <sortie> programme.c -lm ; le C est nommé « programme.c », aucun chemin temporaire) ; aucun manifeste si le build échoue ; un manifeste préexistant n'est pas supprimé en cas d'échec ; vérifié par scripts/check_manifest.sh"
[commands.run]
syntax = "tomc run <source.tom> [--backend c11|llvm] [--link <fichier>]... [--zeta-trace] [--no-pgo] [--no-opt] [-- arguments du programme...]"
backend = "0.6 : --backend llvm compile le programme par le backend LLVM avant de l'exécuter (mêmes règles que build) ; défaut c11"
link = "0.6 (OD-079) : --link <fichier> (répétable) ajoute des fichiers sources C ou objets à la compilation / édition de liens du build préalable à l'exécution, comme pour build ; sert à fournir les symboles des fonctions « extern » (FFI). L'implémentation l'a toujours accepté pour run ; la présente entrée corrige la documentation (audit TOM Laboratory 2026-12-11, point 4)"
zeta_trace = "jalon ZÊTA (OD-092) : « tomc run <source.tom> --zeta-trace » transmet l'instrumentation de trace au build préalable (voir [commands.build] zeta) ; la syntaxe devient « tomc run <source.tom> [--backend c11|llvm] [--link <fichier>]... [--zeta-trace] [-- arguments du programme...] »"
[commands.ir]
syntax = "tomc ir <source.tom> [--no-pgo] [--no-opt]"
spec = "0.6 (OD-077, DR-09, spec/ir.md) : écrit sur la sortie standard la TOM-IR du programme entier (tous les modules, spécialisations monomorphisées), telle que produite en fin de passe 5. Aucun fichier produit. Codes de sortie : 0 si le programme compile, 1 si erreurs de compilation (diagnostics sur la sortie d'erreur, comme check), 2 si usage ou lecture impossible. La sortie est déterministe : même programme, même IR, octet pour octet. 1.2 (OD-096) : l'IR contient les formes natives suffixées « n » des opérations prouvées (spec/ir.md §4, spec/pgo.md) ; « --no-pgo » produit l'IR intégralement vérifiée de la 1.1.2. 1.5 (OD-099, spec/optimizer.md) : l'IR écrite est l'IR optimisée (pliage de constantes, code mort éliminé) ; « --no-opt » produit l'IR non optimisée, strictement identique à celle de la 1.4.0 à PGO égal"
[commands.test]
syntax = "tomc test [chemin]"
spec = "chemin : un fichier .tom de test, ou un répertoire de projet (par défaut : le répertoire courant). Racine du projet : le répertoire donné, ou le premier répertoire contenant « tom.toml » en remontant depuis le chemin ; fichiers de test : « tests/*.tom » sous la racine (plus le fichier donné directement). Une fonction de test est une fonction « pub def test_<nom>() -> Bool » (succès si elle rend true) ou « -> Unit » (succès si elle s'exécute sans erreur ; « assert » est utilisable) d'un fichier de test. Le pilote génère, pour chaque fonction, un programme harnais temporaire qui importe le module du fichier de test et appelle la fonction, et l'exécute dans un processus séparé (une erreur d'exécution ne masque pas les autres tests). Sortie : une ligne « PASS <module>::<fonction> » ou « FAIL <module>::<fonction> » par test, dans l'ordre des fichiers puis des fonctions, puis une ligne de résumé « tests : N PASS, M FAIL ». Codes de sortie : 0 si tous les tests passent, 1 si au moins un test échoue ou si un fichier de test ne compile pas, 2 si usage ou lecture impossible (dont projet invalide : TOM-BUILD-003). Identifiant d'un test : « <module>::<fonction> » (module = nom du fichier sans .tom)."
[commands.fmt]
syntax = "tomc fmt [--check] <fichier.tom>..."
exit_codes = "0 : fichiers déjà formatés (ou réécrits) ; 1 : au moins un fichier non analysable ou, avec --check, au moins un fichier qui changerait ; 2 : usage ou lecture/écriture impossible"
rules = 'indentation 4 espaces ; une espace autour des opérateurs binaires et après chaque virgule ; aucune espace intérieure aux parenthèses ni avant une virgule ; une ligne vide entre deux fonctions ; fichier terminé par un seul « \n » ; littéraux repris tels quels (0xFF reste 0xFF) ; parenthèses explicites conservées ; commentaires conservés (seuls sur leur ligne à l’indentation de l’instruction suivante, en fin de ligne après deux espaces) ; formatage idempotent ; aucune limite de longueur de ligne (une longue expression reste sur une seule ligne)'
[commands.lint]
syntax = "tomc lint <source.tom> [--format human|json]"
[commands.explain]
syntax = "tomc explain <diagnostic-code>"

```


---

## Fichier normatif : contracts.toml
```toml
# TOM 0.4 — Contrats (DR-08, option A, ratifiée le 2026-12-09)
#
# Source de vérité pour les contrats `requires` / `ensures` et pour le
# prouveur sûr et limité de la passe 5. Statut : SPÉCIFIÉ le 2026-12-09,
# IMPLÉMENTÉ et TESTÉ (jalon 0.4, clôture 2026-12-09 ; voir
# docs/milestones/0.4.md et spec/STATUS.md, section 0.4).
#
# Références : AGENT_MISSION.md §5 (jalon 0.4), docs/audit/DECISIONS_REQUIRED.md
# (DR-08), spec/OPEN_DECISIONS.md (OD-012, OD-056), spec/error-model.md §5,
# spec/grammar.ebnf (révision 0.4), spec/types.toml [contracts],
# spec/diagnostics.toml (TOM-PARSE-009, TOM-TYPE-016/017/018, TOM-RUN-011,
# TOM-VERIFY-002), spec/cli.toml ([commands.check] --contracts).
#
# Principes (DR-08) :
# - en 0.4, TOUTES les obligations ont le statut RUNTIME_CHECKED, sauf
#   celles que le prouveur démontre (PROVED) ou réfute (FAILED) ;
# - règle invariante : UNKNOWN n'est jamais PROVED ;
# - en 0.4, le statut UNKNOWN n'est produit par aucune règle (toutes les
#   obligations sont vérifiées à l'exécution) ; il reste dans le schéma
#   du rapport pour les jalons ultérieurs (voir [report]) ;
# - six passes, pas de septième : la production des obligations et le
#   prouveur appartiennent à la passe 5 existante (compiler/verifier/) ;
#   les contrôles à l'exécution appartiennent au backend (passe 6) et au
#   runtime, comme les autres contrôles TOM-RUN-*.

version = "0.4.0"
revision = "2026-12-12 (1.5.1 : arbitrage EC-2, OD-101 — marquage « débordement possible » absolu au §6.3, annulation symbolique refusée ; R4 §6.8 appliqué à la liaison de `result`, écart EC-1 corrigé) ; 2026-12-11 (1.2, OD-096 : R2 admet la multiplication par une constante, §6.3 ; nouvelle règle R4 — intervalles compositionnels, §6.8 ; le PGO fait l'objet de spec/pgo.md et ne change aucun statut d'obligation)"
status = "implemented-2026-12-09"

# ======================================================================
# 1. Syntaxe
# ======================================================================
# Une clause est une ligne en tête du corps d'une fonction, avant toute
# autre instruction :
#
#     def diviser(a: Int, b: Int) -> Int:
#         requires b != 0
#         ensures result * b + a % b == a
#         return a / b
#
# Grammaire (spec/grammar.ebnf, révision 0.4) :
#   contract_clause = ("requires" | "ensures") expression NEWLINE
# Les clauses font partie du bloc du corps de la fonction ; elles ne
# forment pas une section séparée entre la signature et le corps, et
# elles ne modifient pas l'ordre des modificateurs [pub] [pure] def.
#
# Règles de placement :
# - zéro, une ou plusieurs clauses de chaque sorte, dans n'importe quel
#   ordre (plusieurs `requires` successifs, `ensures` avant `requires`,
#   etc.) ; l'ordre du source est l'ordre d'évaluation (§4).
# - toutes les clauses précèdent la première instruction non-clause du
#   corps. Une clause après une instruction (let, if, return, ...) est
#   TOM-PARSE-009. Une clause hors d'un corps de fonction (niveau
#   fichier, bloc if/while/for, bras de match) est TOM-PARSE-009.
# - un corps qui ne contient que des clauses est non vide (OD-028) ; une
#   fonction non Unit qui ne contient que des clauses est refusée par
#   TOM-TYPE-004 (chemin sans retour), comme sans clause.
# - les clauses sont des instructions du bloc : `tomc fmt` les formate
#   comme les autres instructions (indentation 4 espaces, une espace
#   autour des opérateurs binaires) et ne les réordonne jamais.

[syntax]
clause = "\"requires\" | \"ensures\", suivi d'une expression, une clause par ligne, en tête du corps de la fonction"
multiple = "autorisées, dans n'importe quel ordre ; l'ordre du source est l'ordre d'évaluation"
misplaced = "TOM-PARSE-009 (clause après une instruction, ou hors d'un corps de fonction)"

# ======================================================================
# 2. Expressions admises dans une clause
# ======================================================================
# Une clause est une expression ordinaire du langage (même grammaire
# `expression` que partout ailleurs), avec les restrictions suivantes,
# qui sont les SEULES restrictions propres aux clauses :
#
# - la clause doit être de type Bool (sinon TOM-TYPE-016) ;
# - l'opérateur `?` est interdit dans une clause (TOM-TYPE-018) : une
#   clause ne peut pas provoquer un retour anticipé de la fonction ;
#   `?` reste utilisable dans le corps, où il déclenche la vérification
#   des `ensures` (§4) ;
# - `result` n'est disponible que dans une clause `ensures`
#   (TOM-TYPE-017 dans une clause `requires`) ; dans le corps de la
#   fonction, `result` est un identifiant ordinaire (TOM-NAME-001 s'il
#   n'est lié par rien) ;
# - une clause ne peut pas être une affectation (la grammaire ne
#   l'autorise pas : une clause est une expression, pas une instruction
#   d'affectation) ; elle ne peut pas contenir de `return`, `break`,
#   `continue`, `match` ou `for` (ce sont des instructions, pas des
#   expressions).
#
# Tout le reste est admis : appels de fonctions (y compris récursifs,
# voir §5), indexation, accès membre, littéraux de tableau, opérateurs,
# comparaisons chaînées interdites comme partout (TOM-PARSE-003),
# parenthèses et continuation entre parenthèses/crochets (OD-023).
# Une clause peut mentionner n'importe quelle fonction du fichier
# (OD-045) et n'importe quel paramètre de la fonction. Elle NE PEUT PAS
# mentionner une variable locale du corps (`let` du corps) : les clauses
# précèdent le corps, ces noms ne sont pas encore déclarés à cet
# endroit ; un tel nom est TOM-NAME-001. Deux clauses ne peuvent pas se
# mentionner entre elles (une clause ne nomme rien).

[expressions]
grammar = "expression ordinaire du langage (spec/grammar.ebnf)"
must_be_bool = "TOM-TYPE-016 sinon (message : attendu : Bool, trouvé : <type>)"
question_mark = "interdit : TOM-TYPE-018"
result_scope = "ensures seulement : TOM-TYPE-017 dans requires ; identifiant ordinaire dans le corps"
visible_names = "paramètres de la fonction (+ `result` dans ensures) et fonctions du fichier ; jamais les `let` du corps (TOM-NAME-001)"
not_expressions = "affectation, return, break, continue, match, for : ce sont des instructions, la grammaire les exclut"

# ======================================================================
# 3. Typage
# ======================================================================
# Le typage des clauses est celui des expressions (§2), avec :
#
# - `result` a le type de retour déclaré de la fonction. Dans une
#   fonction `-> Unit`, `result` est de type `Unit` : toute opération
#   sur `result` y est refusée comme sur toute valeur `Unit`
#   (`result == 0` : TOM-TYPE-001, opérandes de types incompatibles ;
#   `result == result` : TOM-TYPE-006, `==` non supporté en 0.1 pour
#   `Unit`, OD-049 — K019, K085), sauf le passer tel quel
#   (une clause `ensures true` ne mentionne pas `result` et reste la
#   forme utile pour une fonction `Unit`).
# - `==` / `!=` restent refusés sur `enum`, `struct`, `Array` et sur
#   les paramètres de type abstraits (TOM-TYPE-001) ; sur `Option`,
#   `Result` et `Unit` (opérandes de même type des deux côtés), ils
#   sont refusés avec TOM-TYPE-006 (« non supporté en 0.1 », OD-049),
#   comme dans le corps (K019 pour `Unit`, K021 pour les
#   constructeurs) : une clause `ensures result == Some(1)` est donc
#   refusée avec TOM-TYPE-006, et non TOM-TYPE-001 comme l'affirmait
#   la première rédaction de cette spécification (amendement de
#   clôture 0.4).
# - une clause qui appelle une fonction inexistante ou avec une mauvaise
#   arité est refusée comme tout appel (TOM-NAME-001, TOM-TYPE-005).
# - dans une fonction générique, les clauses sont vérifiées UNE FOIS, les
#   paramètres de type étant abstraits, exactement comme le corps
#   (spec/types.toml [generics]) : `result` y a le type `T` (abstrait) ;
#   aucune opération n'est admise sur une valeur de type `T`, hors
#   affectation, passage en argument et retour ; `ensures result == x`
#   dans une fonction générique est donc TOM-TYPE-001, comme `x + 1`
#   dans le corps. Chaque spécialisation (monomorphisation) reçoit ses
#   propres contrôles à l'exécution, par substitution (voir §4).
# - une clause de type non Bool est TOM-TYPE-016, y compris quand le
#   type fautif vient d'une spécialisation générique mal formée.
#
# Pureté (DR-01) : les clauses font partie de la fonction pour la
# règle de pureté. Dans une `pure def`, une clause ne peut appeler que
# des fonctions pures (prélude pur ou `pure def`) : appeler une fonction
# impure (`stdout_write`, `stdin_read_line`, `random_int`, ou une `def`
# non pure) depuis une clause d'une fonction pure est TOM-TYPE-013,
# exactement comme depuis le corps. Dans une fonction non pure, une
# clause peut appeler n'importe quelle fonction, pure ou non ; les
# effets de ces appels (E/S, hasard) ont lieu à l'évaluation de la
# clause (§4) — c'est autorisé, et c'est une raison de plus de ne jamais
# prouver une clause qui contient un appel (§6, R1/R2/R3).

[typing]
result_type = "type de retour déclaré de la fonction ; `result: T` (abstrait) dans une fonction générique"
bool_required = "TOM-TYPE-016"
purity = "clauses soumises à TOM-TYPE-013 dans une `pure def` ; appels impurs admis dans une fonction non pure"
generic_checking = "vérification unique, paramètres de type abstraits, comme le corps (types.toml [generics])"

# ======================================================================
# 4. Évaluation (sémantique d'exécution)
# ======================================================================
# Les contrôles de contrats sont des contrôles à l'exécution, comme
# `assert` et les autres contrôles TOM-RUN-*. Ils sont évalués
# EXACTEMENT UNE FOIS par appel de fonction et par clause, dans l'ordre
# du source, et ne sont jamais réévalués.
#
# 4.1 `requires` (préconditions).
# - Évaluées à l'entrée de la fonction, avant la première instruction
#   du corps, dans l'ordre du source, avec l'ordre d'évaluation
#   ordinaire à l'intérieur de chaque clause (OD-048 : gauche à droite,
#   `and` / `or` en court-circuit).
# - Si une clause est fausse : erreur d'exécution TOM-RUN-011 (§7), le
#   corps n'est pas exécuté, la fonction ne rend rien.
# - Si l'évaluation d'une clause elle-même lève une erreur d'exécution
#   (ex. `requires a[0] > 0` sur un tableau vide : TOM-RUN-008 ;
#   division par zéro dans la clause : TOM-RUN-002 ; dépassement :
#   TOM-RUN-001), c'est CETTE erreur qui est levée, avec son code :
#   la clause n'est pas « violée », son évaluation a échoué.
#
# 4.2 `ensures` (postconditions).
# - `result` est lié à la valeur rendue, déjà calculée, avant
#   l'évaluation des clauses. `result` est une valeur, pas une variable :
#   il n'est pas réaffectable et n'a pas d'adresse.
# - Évaluées à CHAQUE sortie de la fonction, dans l'ordre du source :
#   * `return expr` : `expr` est évaluée, `result` est lié à sa valeur,
#     les clauses `ensures` sont évaluées, puis la valeur est rendue ;
#   * `return` sans valeur (fonction `Unit`) : `result` est la valeur
#     `Unit`, les clauses sont évaluées, puis la fonction rend ;
#   * fin du corps d'une fonction `Unit` sans `return` : même règle
#     (la sortie implicite est une sortie comme les autres) ;
#   * retour anticipé par `?` : la valeur propagée (`None` ou `Err(e)`)
#     devient `result`, les clauses `ensures` sont évaluées, puis la
#     valeur est propagée à l'appelant. Un `?` ne contourne donc jamais
#     les postconditions.
# - Si une clause `ensures` est fausse : erreur d'exécution TOM-RUN-011
#   (§7) ; la valeur n'est pas rendue à l'appelant.
# - Si l'évaluation d'une clause `ensures` lève une erreur d'exécution,
#   c'est cette erreur qui est levée (même règle qu'en 4.1).
# - Une fonction n'a qu'une seule sortie empruntée par appel : les
#   clauses `ensures` sont donc évaluées au plus une fois par appel.
#   En particulier, un `return` dans une boucle ou dans un `match`
#   évalue les `ensures` une fois, au moment de ce `return`.
#
# 4.3 Portée des vérifications.
# - Chaque APPEL vérifie ses propres contrats : une fonction récursive
#   vérifie ses clauses à chaque activation (chaque niveau de récursion
#   évalue ses `requires` à l'entrée et ses `ensures` à la sortie).
#   Une récursion dans une clause elle-même (clause qui appelle la
#   fonction qu'elle contrat) est autorisée et se comporte comme tout
#   appel récursif (risque TOM-RUN-007 si elle ne termine pas).
# - Les clauses d'une fonction ne sont PAS vérifiées aux sites d'appel
#   par l'appelant : elles sont vérifiées par la fonction appelée, à
#   son entrée et à ses sorties. Un appelant ne peut pas observer un
#   contrat autrement que par l'erreur fatale TOM-RUN-011.
# - Les contrats de `main` sont vérifiés comme ceux de toute fonction :
#   `requires` au démarrage du programme, `ensures` avant que la valeur
#   de `main` ne devienne le code de sortie.
# - Une clause fausse est une erreur FATALE (code de sortie 101, sortie
#   standard vidée, message sur la sortie d'erreur) : elle n'est jamais
#   un `Result`, jamais rattrapable (spec/error-model.md §1).
#
# 4.4 Ce que les clauses ne font pas.
# - Une clause ne modifie pas les paramètres ni les variables du corps
#   (une clause est une expression ; les seules écritures possibles
#   passent par des appels de fonctions, qui ne peuvent pas écrire dans
#   les locaux de l'appelant — il n'y a pas de références en TOM).
# - Une clause n'est pas un invariant de boucle et n'est pas une
#   assertion du corps : `assert` (prélude, TOM-RUN-003) garde son rôle
#   pour les vérifications ponctuelles à l'intérieur du corps.
# - Les contrats ne changent pas le typage du corps et n'ajoutent pas
#   de chemin de retour : une fonction non Unit doit toujours rendre
#   une valeur sur chaque chemin (TOM-TYPE-004).

[evaluation]
requires_when = "à l'entrée, avant le corps, dans l'ordre du source"
ensures_when = "à chaque sortie : return expr, return sans valeur, fin implicite (Unit), retour anticipé par `?` ; `result` lié à la valeur rendue avant l'évaluation"
once_per_call = "chaque clause est évaluée exactement une fois par appel (la sortie empruntée est unique)"
recursion = "chaque activation vérifie ses propres contrats ; récursion autorisée dans les clauses"
clause_error = "une erreur d'exécution levée pendant l'évaluation d'une clause est levée avec son propre code (TOM-RUN-001/002/008/...) ; la clause n'est pas « violée »"
violation = "clause fausse : TOM-RUN-011, erreur fatale, code 101 (voir [runtime_error])"

# ======================================================================
# 5. Obligations et rapport (passe 5)
# ======================================================================
# La passe 5 produit UNE obligation par clause de contrat et par
# fonction (une fonction générique produit une obligation par clause,
# sur sa définition générique — pas une par spécialisation). Une
# obligation porte : la fonction, la sorte (requires/ensures), le texte
# source de la clause, sa position, son statut, son niveau, et, si elle
# est PROVED ou FAILED, la ou les règles du prouveur utilisées et la
# raison (§6).
#
# Statuts (DR-08) :
# - PROVED : le prouveur a démontré la clause (§6) sur toutes les
#   sorties concernées (à l'entrée pour `requires`, à chaque sortie
#   pour `ensures`). La clause reste vérifiée à l'exécution : PROVED
#   ne supprime PAS le contrôle à l'exécution en 0.4 (aucune
#   optimisation de suppression n'est spécifiée ici ; la supprimer
#   serait une décision d'optimisation à demander).
# - RUNTIME_CHECKED : statut par défaut en 0.4. Le prouveur n'a ni
#   démontré ni réfuté la clause ; elle est vérifiée à l'exécution (§4).
# - FAILED : le prouveur a établi que la clause est fausse sur au
#   moins une sortie atteignable (§6). La clause reste vérifiée à
#   l'exécution (elle échouera à l'exécution sur cette sortie, en
#   TOM-RUN-011) ; FAILED est en outre signalé par l'avertissement
#   TOM-VERIFY-002 (non bloquant, voir [diagnostics]).
# - UNKNOWN : NON PRODUIT en 0.4. Toute obligation est vérifiée à
#   l'exécution, donc toute obligation non prouvée et non réfutée est
#   RUNTIME_CHECKED. UNKNOWN reste dans le schéma du rapport pour les
#   jalons ultérieurs (par exemple si un jour une clause ne peut pas
#   être vérifiée à l'exécution : code `unsafe` après la FFI, 0.6).
#   L'avertissement TOM-VERIFY-001 (« obligation non résolue ») n'est
#   donc émis pour aucune obligation en 0.4.
#
# Niveaux P0 à P5 (DR-08 : présentation seulement, AUCUNE sémantique) :
# ordre d'affichage du rapport, du plus urgent au moins urgent :
# - P0 : FAILED
# - P1 : UNKNOWN (aucune obligation en 0.4)
# - P2 : RUNTIME_CHECKED, clause `requires`
# - P3 : RUNTIME_CHECKED, clause `ensures`
# - P4 : PROVED, clause `requires`
# - P5 : PROVED, clause `ensures`
# Un niveau ne change rien au langage, à la compilation ni à
# l'exécution ; deux rapports ne se comparent que par leurs statuts.

[obligations]
one_per_clause = true
generic_function = "une obligation par clause, sur la définition générique (pas une par spécialisation)"
proved_keeps_runtime_check = true
failed_keeps_runtime_check = true
unknown_produced_in_0_4 = false

[levels]
P0 = "FAILED"
P1 = "UNKNOWN (aucune en 0.4)"
P2 = "RUNTIME_CHECKED, requires"
P3 = "RUNTIME_CHECKED, ensures"
P4 = "PROVED, requires"
P5 = "PROVED, ensures"
semantics = "aucune : présentation seulement"

# ======================================================================
# 6. Prouveur sûr et limité
# ======================================================================
# Le prouveur raisonne sur l'AST (pas d'IR avant le jalon 0.6, DR-09) :
# il ne voit que les clauses, les signatures, les conditions des `if`
# englobants et les expressions de retour. Il n'analyse PAS le corps
# au-delà des sorties et des `if` englobants (pas d'analyse des
# affectations hors §6.3, pas d'interprétation abstraite du corps).
#
# 6.1 Fragment prouvable (F).
# Le prouveur ne raisonne que sur des expressions Bool construites avec :
# - des littéraux `Int`, `UInt`, `Bool` ;
# - des variables de type `Int` (paramètres, `result` quand il est `Int`) ;
# - les opérateurs `+ - * / %` (sur `Int`/`UInt`), unaires `-` et `not`,
#   les comparaisons `== != < <= > >=`, `and`, `or` ;
# - des expressions linéaires en `Int` (§6.2) pour la règle R2.
# Tout le reste est hors fragment et ne prouve RIEN : flottants et NaN,
# chaînes, tableaux (littéraux, indexation, `array_len`, ...), accès
# membre, appels de fonctions (purs ou non, constants ou non), effets
# de bord, `Option` / `Result` / `enum` / `struct` comme valeurs,
# aliasing (sans objet en TOM pour les valeurs, mais aucune hypothèse
# d'alias n'est faite). Une clause hors fragment n'est JAMAIS PROVED
# par le prouveur ; elle reste RUNTIME_CHECKED (sauf réfutation par
# composition, voir §6.4).
#
# 6.2 Règle R1 — évaluation constante.
# Conditions d'application : la (sous-)expression est entièrement
# constituée de littéraux `Int` / `UInt` / `Bool` et des opérateurs du
# fragment (§6.1), sans variable, sans appel, sans flottant, sans
# chaîne, sans tableau.
# - Si l'évaluation constante donne `true` : la (sous-)expression est
#   PROVED (par R1).
# - Si elle donne `false` : la (sous-)expression est FAILED (par R1).
# - Si l'évaluation constante lèverait une erreur d'exécution
#   (dépassement TOM-RUN-001, division ou reste par zéro TOM-RUN-002) :
#   la règle ne s'applique PAS (ni PROVED ni FAILED) : l'évaluation de
#   la clause à l'exécution lèverait cette erreur avant de donner un
#   booléen, et le prouveur ne doit pas prétendre connaître le résultat.
#   Exemple : `requires 9223372036854775807 + 1 == 0` n'est ni PROVED
#   ni FAILED (à l'exécution : TOM-RUN-001).
# Limites : R1 ne touche jamais aux flottants (même `1.0 == 1.0`), aux
# chaînes (même `"a" == "a"`), aux tableaux, aux appels.
#
# 6.3 Règle R2 — intervalles sur Int.
# Conditions d'application : comparaisons entre expressions linéaires
# en `Int` (variables `Int`, littéraux `Int`, `+` / `-` par un littéral,
# `-` unaire). La multiplication, la division et le reste sont EXCLUS
# de R2 (sauf dans R1, sur des littéraux uniquement) : `2 * x <= 10`
# n'est pas prouvé par R2.
# 1.2 (OD-096) : la multiplication par une constante non nulle est
# admise dans les formes linéaires — un produit dont un membre est
# une constante du fragment (littéral, ou expression constante au
# sens de R1) et l'autre une forme linéaire est une forme linéaire
# (coefficients et constante multipliés par cette constante, en
# entiers exacts ; si un coefficient sort de la représentation, la
# forme est abandonnée). `2 * x <= 10` devient donc prouvable par R2
# quand les faits bornent `x`. La division et le reste restent
# exclus des formes linéaires (voir R4, §6.8, pour leur traitement
# par intervalles).
# Faits disponibles : un ensemble de faits est constitué, selon
# l'obligation (§6.5), de comparaisons du fragment. De chaque fait, le
# prouveur extrait des intervalles [bas, haut] (bornes en entiers
# mathématiques exacts) pour les variables `Int` :
# - `x == c` donne [c, c] ; `x <= c` donne haut = c ; `x < c` donne
#   haut = c - 1 ; `x >= c` donne bas = c ; `x > c` donne bas = c + 1
#   (c littéral `Int` ; si c = INT64_MAX, `x > c` donne un intervalle
#   vide : faits contradictoires, voir ci-dessous) ;
# - `not (comparaison)` retourne l'opérateur (`not (x < c)` vaut
#   `x >= c`) ; une conjonction (`and`) de faits fournit chaque fait ;
#   une disjonction (`or`) ne fournit AUCUN intervalle ;
# - une comparaison entre deux expressions linéaires dont l'une a un
#   intervalle connu borne l'autre par décalage (ex. fait `x <= y`,
#   intervalle de `y` connu : haut(x) = haut(y)).
# Décision d'une comparaison `e1 <op> e2` entre expressions linéaires
# dont les intervalles sont connus :
# - PROVED si les intervalles décident la comparaison dans le sens
#   vrai (ex. haut(e1) < bas(e2) prouve `e1 < e2` ; intervalles
#   disjoints prouvent `e1 != e2` ; intervalles singletons égaux
#   prouvent `e1 == e2`) ;
# - FAILED si les intervalles décident la comparaison dans le sens
#   faux (ex. bas(e1) >= haut(e2) réfute `e1 < e2` ; singletons
#   distincts réfutent `e1 == e2`) ;
# - sinon (intervalles qui se chevauchent) : ni PROVED ni FAILED.
# Débordement : les bornes d'intervalle sont calculées en entiers
# exacts ; si une borne sort de [INT64_MIN, INT64_MAX], l'intervalle
# est ramené à la plage `Int` ET la (sous-)expression concernée est
# marquée « débordement possible » : aucune preuve R2 ne peut
# l'utiliser. Le prouveur ne suppose JAMAIS un dépassement silencieux
# (l'arithmétique `Int` est toujours vérifiée, OD-053). Le marquage
# est absolu (arbitrage EC-2, OD-101, 2026-12-12) : il interdit
# aussi la décision par annulation symbolique de termes identiques
# dans une différence de formes — R2 décide sur les intervalles des
# membres de la comparaison, et un membre marqué interdit la preuve,
# même si la différence des formes se simplifie en une constante.
# Faits contradictoires : si l'ensemble de faits donne un intervalle
# vide à une variable (ex. `x >= 0` et `x < 0`), la sortie concernée
# est inatteignable : l'obligation est PROVED pour cette sortie
# (preuve par vacuité), et le rapport l'indique explicitement
# (règle R2, raison « faits contradictoires : sortie inatteignable »).
# La vacuité ne s'applique qu'aux faits, jamais à une hypothèse
# inventée : un fait contradictoire doit provenir d'une clause
# `requires` ou d'une condition de `if` réelle.
# Limites : R2 ne touche jamais aux `UInt` (les comparaisons `UInt`
# ne fournissent pas d'intervalles : les bornes `UInt` et les
# conversions ne sont pas traitées), jamais aux flottants, chaînes,
# tableaux, appels.
#
# 6.4 Règle R3 — conditions déjà établies par un `if` englobant.
# Conditions d'application (pour prouver une clause `ensures`, par
# sortie) : la sortie (le `return`, le `?` ou la fin implicite) est
# textuellement à l'intérieur d'une ou plusieurs branches `if` /
# `elif` / `else`. Chaque branche englobante fournit un fait :
# - branche `if c:` : fait `c` ;
# - branche `elif c:` : faits `not c1`, ..., `not c(n-1)` (conditions
#   des `if` / `elif` précédents de la même chaîne) et `c` ;
# - branche `else:` : faits `not c1`, ..., `not cn` (toutes les
#   conditions de la chaîne).
# Conditions supplémentaires, toutes obligatoires :
# (a) la condition `c` est dans le fragment (§6.1) : sinon elle ne
#     fournit aucun fait (elle n'empêche pas les autres faits) ;
# (b) aucune variable mentionnée dans le fait n'est réaffectée entre
#     l'évaluation de la condition et la sortie (affectation `=`, `+=`,
#     `-=`, `*=`, `/=`, `%=` sur cette variable ; une affectation membre
#     ou indexée ne peut pas toucher une variable `Int`, qui est une
#     valeur). Les faits portent sur des liaisons résolues (identifiant
#     de nœud), pas sur des noms : un `let` qui masque le nom entre la
#     condition et la sortie désigne une autre liaison et ne reçoit pas
#     le fait ;
# (c) les faits d'un `if` ne valent que pour les sorties situées DANS
#     sa branche : une condition d'un `if` qui ne contient pas la sortie
#     ne fournit rien (piège : `if x > 0: ...` suivi, hors du `if`, de
#     `return x` — le fait `x > 0` ne vaut pas pour ce `return`).
# Ce qui ne fournit JAMAIS de fait : une condition de `while` (la
# condition n'est pas nécessairement vraie au moment d'une sortie
# située dans le corps : le corps peut avoir modifié les variables, et
# une sortie après la boucle n'est pas dans la condition), un motif de
# `match` (aucune information sur les valeurs `Int` n'en est extraite
# en 0.4), une condition hors fragment, une condition portant sur une
# variable réaffectée depuis.
# Les faits R3 s'ajoutent aux faits des clauses `requires` (§6.5) et
# sont utilisés par R2 (intervalles) et par la décision directe des
# comparaisons (un fait `x > 0` prouve la clause `x > 0`).
#
# 6.5 Faits disponibles selon l'obligation.
# - Obligation `requires` numéro i (dans l'ordre du source) : faits =
#   les clauses `requires` 1 à i-1, supposées vraies (elles sont
#   évaluées avant, dans le même ordre, et un échec arrête le programme
#   avant la clause i). Aucun fait de `if` (l'entrée n'est dans aucun
#   `if`), aucune clause `ensures` (non encore évaluée).
# - Obligation `ensures` : faits = TOUTES les clauses `requires` de la
#   fonction (vérifiées à l'entrée ; si l'une était fausse, le corps
#   n'aurait pas été exécuté) + les faits R3 propres à chaque sortie
#   (§6.4). La preuve doit réussir pour CHAQUE sortie de la fonction
#   (chaque `return`, chaque `?`, la fin implicite `Unit`).
# - Sortie par `?` : la valeur propagée est `None` ou `Err(e)`, pas une
#   expression du fragment : `result` n'a pas de forme prouvable à
#   cette sortie. La clause n'y est prouvable que si elle ne mentionne
#   pas `result` et suit des faits (R2/R3), ou si elle est constante
#   (R1). Sinon, cette sortie rend l'obligation RUNTIME_CHECKED.
#
# 6.6 Composition.
# Le prouveur évalue la clause récursivement, en combinant les statuts
# des sous-expressions :
# - `a and b` : PROVED si `a` et `b` sont PROVED ; FAILED si `a` ou `b`
#   est FAILED (le court-circuit rend l'autre côté sans effet sur la
#   fausseté) ; sinon RUNTIME_CHECKED.
# - `a or b` : PROVED si `a` ou `b` est PROVED ; FAILED si `a` et `b`
#   sont FAILED ; sinon RUNTIME_CHECKED.
# - `not a` : PROVED si `a` est FAILED ; FAILED si `a` est PROVED ;
#   sinon RUNTIME_CHECKED.
# - une comparaison du fragment : PROVED / FAILED par R2 (§6.3) avec
#   les faits disponibles, ou par décision directe (la comparaison est
#   elle-même un fait) ; sinon RUNTIME_CHECKED.
# - toute sous-expression hors fragment (appel, flottant, chaîne,
#   tableau, membre, index, valeur `Option`/`Result`/`enum`/`struct`) :
#   ni PROVED ni FAILED pour cette partie ; elle ne peut pas rendre la
#   clause PROVED, mais elle ne l'empêche pas d'être FAILED par une
#   autre partie (composition `and`/`or` ci-dessus).
# - une clause est PROVED si et seulement si elle est PROVED pour
#   chaque sortie concernée (toutes les sorties pour `ensures` ;
#   l'entrée pour `requires`) ; FAILED si elle est FAILED pour au moins
#   une sortie ATTEIGNABLE (une sortie aux faits contradictoires ne
#   compte pas comme FAILED : elle est PROVED par vacuité, §6.3) ;
#   sinon RUNTIME_CHECKED.
#
# 6.7 Ce que le prouveur ne prouve JAMAIS (récapitulatif normatif).
# - rien qui touche aux flottants ou à NaN (même une égalité constante
#   entre littéraux flottants) ;
# - rien qui touche aux chaînes (même une égalité constante entre
#   littéraux de chaînes) ;
# - rien qui touche aux tableaux (littéral, indexation, longueur,
#   `array_len`, `array_push`, `for`) ;
# - rien qui touche à un appel de fonction, même pure, même constante
#   (une fonction pure peut rendre une valeur qui dépend de ses
#   arguments ; le prouveur ne l'évalue pas) ;
# - rien qui dépend d'un effet de bord ou d'une valeur produite par
#   une E/S ou par le hasard ;
# - rien qui dépend de l'aliasing ou d'une mutation entre la condition
#   et la sortie (R3, condition (b)) ;
# - rien qui dépend d'une condition de `while` ou d'un motif de `match` ;
# - rien sur une valeur de type `T` abstrait (fonction générique), hors
#   le passage tel quel de la valeur ;
# - rien sur une sortie par `?` qui mentionne `result`.
# Tout cas hors de cette liste fermée de règles reste RUNTIME_CHECKED.
# Un doute = RUNTIME_CHECKED, jamais PROVED.
#
# 6.8 Règle R4 — intervalles compositionnels (1.2, OD-096).
# Conditions d'application : une comparaison du fragment (§6.1) entre
# deux expressions arithmétiques en `Int` quelconques (pas seulement
# linéaires). Le prouveur calcule l'intervalle de chaque membre par
# arithmétique d'intervalles compositionnelle, à partir des
# intervalles des variables (faits §6.5, extraits comme en R2) :
# littéral = singleton ; variable = son intervalle ; `-e` = négation ;
# `e1 + e2` / `e1 - e2` = somme / différence d'intervalles ;
# `e1 * e2` = enveloppe des quatre produits des bornes ;
# `e1 / e2` et `e1 % e2` = intervalle plein si l'intervalle du
# diviseur contient 0, sinon enveloppe des quotients des bornes
# (division tronquée vers zéro) resp. borne par le module maximal du
# diviseur et le signe du dividende. Tout sous-expression hors
# fragment arithmétique (appel, index, membre, tableau, chaîne,
# flottant) donne l'intervalle plein, donc ne décide rien.
# Décision : comme R2 — PROVED si les deux intervalles décident la
# comparaison dans le sens vrai, FAILED dans le sens faux, sinon la
# règle ne s'applique pas. Une sous-expression dont l'évaluation
# constante lèverait une erreur (§6.2) exclut la règle, comme pour
# R2. R4 est créditée « R4 » dans le rapport quand elle décide (seule
# ou avec R2/R3). Limites : `Int` seulement (jamais `UInt`, jamais
# les flottants), aucun fait nouveau (R4 consomme les mêmes faits
# que R2), aucune analyse du corps (l'analyse d'intervalles du corps
# de spec/pgo.md est un mécanisme distinct, sans effet sur les
# statuts d'obligations).

[prover]
rules = ["R1 : évaluation constante (Int/UInt/Bool littéraux seulement)", "R2 : intervalles sur Int (expressions linéaires ; multiplication par une constante admise depuis la 1.2, OD-096)", "R3 : conditions d'un `if` englobant (par sortie, sans réaffectation entre la condition et la sortie)", "R4 : intervalles compositionnels sur Int (1.2, OD-096 — arithmétique d'intervalles sur les expressions arithmétiques quelconques, mêmes faits que R2)"]
fragment = "littéraux Int/UInt/Bool, variables Int, + - * / % unaires -/not, comparaisons, and/or ; hors fragment : Float, String, Array, membre, index, appels, Option/Result/enum/struct"
never_proved = ["flottants / NaN", "chaînes", "tableaux", "appels de fonctions (purs ou non)", "effets de bord", "aliasing / mutation entre condition et sortie", "conditions de while", "motifs de match", "valeurs de type T abstrait", "sortie par `?` mentionnant `result`"]
composition = "and/or/not sur les statuts des sous-expressions ; une clause est PROVED seulement si elle l'est pour chaque sortie concernée"

# ======================================================================
# 7. Erreur d'exécution en cas de violation
# ======================================================================
# Une clause fausse est TOM-RUN-011 (code DÉDIÉ, alloué en 0.4).
# TOM-RUN-003 (« assert faux ») n'est PAS réutilisé : il désigne
# l'échec de `assert` dans le corps, et la règle OD-054 interdit de
# réutiliser un code existant pour un cas distinct. DR-08 et
# AGENT_MISSION.md §5 laissaient le choix (« TOM-RUN-003 ou un code
# dédié ») : le code dédié est retenu parce que la distinction
# assert/contrat doit être lisible dans les journaux et dans les tests
# (un programme qui viole un contrat n'a pas « asserté »).
#
# Format (spec/error-model.md §3) : position = position du mot-clé
# `requires` ou `ensures` de la clause violée ; message en français :
#
#     f.tom:3:5: erreur d'exécution[TOM-RUN-011]: contrat « requires » violé dans « diviser » : b != 0
#     f.tom:4:5: erreur d'exécution[TOM-RUN-011]: contrat « ensures » violé dans « diviser » : result >= 0
#
# Le texte de la clause est reproduit tel qu'écrit dans le source,
# avec les fins de ligne éventuelles (continuation entre parenthèses)
# remplacées par une seule espace. Code de sortie du programme : 101,
# sortie standard vidée avant le message (comme toutes les erreurs
# d'exécution).

[runtime_error]
code = "TOM-RUN-011"
message_requires = "contrat « requires » violé dans « <fonction> » : <texte de la clause>"
message_ensures = "contrat « ensures » violé dans « <fonction> » : <texte de la clause>"
position = "position du mot-clé `requires` / `ensures` de la clause violée"
exit_code = 101

# ======================================================================
# 8. Diagnostics de compilation liés aux contrats
# ======================================================================
# - TOM-PARSE-009 : clause mal placée (voir [syntax]).
# - TOM-TYPE-016 : clause de type non Bool (voir §2/§3). TOM-TYPE-016
#   était non alloué en 0.3 (voir spec/diagnostics.toml) : il est
#   alloué ici, ce qui ne réutilise aucun code existant.
# - TOM-TYPE-017 : `result` hors d'une clause `ensures`.
# - TOM-TYPE-018 : opérateur `?` dans une clause.
# - TOM-VERIFY-002 (avertissement, non bloquant) : obligation FAILED.
#   Émis par la passe 5, que `tomc check` soit appelé avec ou sans
#   `--contracts` ; le détail (fonction, clause, règle) figure dans le
#   rapport `--contracts`. La compilation n'est pas bloquée : FAILED
#   reste un avertissement en 0.4 — rendre FAILED bloquant est une
#   question laissée à l'humain (voir docs/milestones/0.4-plan-tests.md
#   §9, question 1).
# - TOM-VERIFY-001 (avertissement « obligation non résolue ») : non
#   émis en 0.4 (aucune obligation UNKNOWN, voir §5).
# Registre : spec/diagnostics.toml.

[diagnostics]
parse_009 = "clause mal placée"
type_016 = "clause de type non Bool"
type_017 = "`result` hors `ensures`"
type_018 = "`?` dans une clause"
verify_002 = "avertissement non bloquant : obligation FAILED"

# ======================================================================
# 9. Rapport `tomc check --contracts`
# ======================================================================
# Commande : `tomc check <source.tom> --contracts [--format human|json]`
# (spec/cli.toml). La passe 5 s'exécute dans tous les cas (elle fait
# partie de la chaîne) ; `--contracts` ne fait qu'afficher le rapport.
# `tomc check` sans `--contracts` n'affiche pas le rapport, mais les
# avertissements TOM-VERIFY-002 restent émis. `--contracts` avec une
# autre commande (`build`, `run`, `lint`, `fmt`) est refusé (code 2,
# usage). Si la compilation échoue (code 1), aucun rapport n'est
# produit : une passe ne s'exécute que si les précédentes n'ont produit
# aucune erreur.
#
# Contenu du rapport : une entrée par obligation, triée par position
# dans le source (fichier, puis ligne, puis colonne). Chaque entrée
# porte : fonction, sorte (requires/ensures), texte source de la clause,
# position (fichier, ligne, colonne), statut, niveau (P0 à P5, §5),
# et, si PROVED ou FAILED, la ou les règles utilisées (R1, R2, R3) et
# la raison en français (ex. « constante fausse », « intervalles :
# haut(result) < bas(0) », « faits contradictoires : sortie
# inatteignable »).
#
# Le format JSON est normatif (clés ci-dessous) ; le format humain est
# une ligne par obligation avec les mêmes champs, dans le même ordre.
# Code de sortie de `tomc check --contracts` : 0 si le programme
# compile (même avec des obligations FAILED — avertissement seulement),
# 1 si erreurs de compilation, 2 si usage ou lecture impossible.

[report]
command = "tomc check <source.tom> --contracts [--format human|json]"
json_keys = ["function", "kind", "clause", "position{file, line, column}", "status", "level", "rules", "reason"]
order = "par position dans le source (fichier, ligne, colonne)"
exit_codes = "0 : programme compile (FAILED = avertissement seulement) ; 1 : erreurs de compilation ; 2 : usage ou lecture"

# ======================================================================
# 10. Décisions 0.5 sur les contrats (OD-069)
# ======================================================================
# Décidées le 2026-12-09 par Muse, sur délégation de Thomas
# (spec/OPEN_DECISIONS.md, OD-069) :
# 1. FAILED reste NON BLOQUANT (avertissement TOM-VERIFY-002) : le
#    code de sortie de « tomc check --contracts » est 0 si le programme
#    compile, même avec des obligations FAILED (voir [report]).
# 2. Le contrôle à l'exécution est CONSERVÉ même pour une obligation
#    PROVED : la passe 6 émet le contrôle TOM-RUN-011 pour toutes les
#    clauses, prouvées ou non.
# 3. « result » n'est PAS un mot réservé : c'est une liaison
#    contextuelle des clauses « ensures » (TOM-TYPE-017 hors ensures).
# 4. L'égalité structurelle de la 0.5 (OD-073) s'applique dans les
#    clauses comme ailleurs : « ensures result == Some(1) » est
#    désormais acceptée. Le prouveur ne prouve AUCUNE obligation dont
#    la clause contient une égalité composite (enum, struct, Array,
#    Option, Result) : statut RUNTIME_CHECKED au mieux — les règles
#    R1/R2/R3 ne portent que sur Int/UInt/Bool et les littéraux
#    scalaires, comme en 0.4.
# 5. L'ordre des niveaux P0 à P5 (§5) est conservé.
# 6. Le prélude n'a pas de clauses : ses préconditions sont spécifiées
#    dans spec/stdlib-api.toml et signalées par leurs codes dédiés.

[decisions_0_5]
failed_blocking = false
runtime_check_when_proved = true
result_reserved = false
structural_equality_in_clauses = "oui, mêmes règles que le corps (OD-073) ; jamais prouvée par R1/R2/R3"
levels_order = "P0..P5 conservé (§5)"
prelude_clauses = false

```


---

## Fichier normatif : diagnostics.toml
```toml
version = "1.3.0"
revision = "2026-12-11 (1.3, OD-097 : TOM-RUN-012, TOM-TYPE-030 à 034, TOM-PARSE-013 ; résumés de TOM-TYPE-021, 022 et 023 mis à jour — voir spec/ffi.md §9)"
status = "registry-1.3"
scheme = "TOM-<PHASE>-<NNN>"   # OD-054 ratifié ; le schéma TOM-E001… de la spec 1.0 est abandonné
fields = ["code", "severity", "primary_span", "message", "help", "labels"]   # labels : au plus un label secondaire (audit 2026-12-09, AUD-TOOL-003)

# --- Lexer
[[diagnostic]]
code = "TOM-LEX-001"
severity = "error"
summary = "Séquence lexicale invalide"
status = "registered"

[[diagnostic]]
code = "TOM-LEX-002"
severity = "error"
summary = "Indentation invalide : tabulation, largeur non multiple de 4, saut de plus d'un niveau, retour à une largeur inconnue"
status = "registered"

[[diagnostic]]
code = "TOM-LEX-003"
severity = "error"
summary = "Séquence UTF-8 invalide"
status = "registered"

[[diagnostic]]
code = "TOM-LEX-004"
severity = "error"
summary = "Chaîne non terminée"
status = "registered"

[[diagnostic]]
code = "TOM-LEX-005"
severity = "error"
summary = "Séquence d'échappement invalide"
status = "registered"

[[diagnostic]]
code = "TOM-LEX-006"
severity = "error"
summary = "Littéral numérique mal formé"
status = "registered"

[[diagnostic]]
code = "TOM-LEX-007"
severity = "error"
summary = "Caractère de contrôle ou CR isolé interdit"
status = "registered"

# --- Parser
[[diagnostic]]
code = "TOM-PARSE-001"
severity = "error"
summary = "Syntaxe inattendue"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-002"
severity = "error"
summary = "Cible d'affectation invalide (admis en 0.3 : identifiant, accès membre, indexation, chaînés ; jamais un appel ni « ? »)"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-003"
severity = "error"
summary = "Comparaisons chaînées interdites"
help = "Écrire a < b and b < c"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-004"
severity = "error"
summary = "Construction ou mot-clé non supporté en 0.1"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-005"
severity = "error"
summary = "Bloc indenté attendu après ':'"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-006"
severity = "error"
summary = "Imbrication trop profonde (limite d'implémentation, TOM_PARSE_MAX_DEPTH = 1000)"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-007"
severity = "error"
summary = "« break » ou « continue » hors boucle (DR-04, 0.2)"
help = "« break » et « continue » doivent se trouver dans un « while »"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-008"
severity = "error"
summary = "Déclaration enum ou struct mal formée (enum sans variant, struct sans champ, variant ou champ mal formé, paramètres de type mal formés)"
help = "Écrire enum Nom: suivi de variants indentés, ou struct Nom: suivi de champs nom: Type indentés"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-009"
severity = "error"
summary = "Clause de contrat « requires » ou « ensures » mal placée (DR-08, 0.4) : les clauses se placent en tête du corps de la fonction, avant toute autre instruction ; jamais après une instruction, jamais hors d'un corps de fonction (bloc if/while/for, bras de match, niveau fichier)"
help = "Placer les clauses « requires » / « ensures » juste après la ligne « def …: », avant la première instruction du corps"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-010"
severity = "error"
summary = "Déclaration « import » mal placée (DR-07, OD-070, 0.5) : les imports se placent en tête de fichier, avant toute autre déclaration"
help = "Déplacer l'import en tête du fichier, avant la première déclaration"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-011"
severity = "error"
summary = "Déclaration « unsafe module » mal placée (OD-079, 0.6) : elle n'est admise qu'en première ligne significative du fichier, avant les imports, et au plus une fois"
help = "Déplacer la ligne « unsafe module » en première ligne significative du fichier, ou la retirer"
status = "registered"

# --- Resolver
[[diagnostic]]
code = "TOM-NAME-001"
severity = "error"
summary = "Nom non résolu"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-002"
severity = "error"
summary = "Redéclaration dans la même portée"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-003"
severity = "warning"
summary = "Masquage d'un nom d'une portée englobante"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-004"
severity = "error"
summary = "Point d'entrée main absent"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-005"
severity = "error"
summary = "Nom de type utilisateur, de variant ou de champ redéfini (noms de types uniques dans le fichier, noms de variants uniques dans tout le fichier, champs uniques dans leur struct ; un paramètre de type ne peut pas porter le nom d'un type existant)"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-006"
severity = "error"
summary = "Nom non public d'un autre module (DR-07, OD-070, 0.5) : seuls les noms déclarés « pub » sont accessibles depuis un autre module"
help = "Déclarer le nom « pub » dans son module, ou passer par un nom public qui l'expose"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-007"
severity = "error"
summary = "Module introuvable (DR-07, OD-070, 0.5) : aucun fichier ne correspond au chemin de l'import, et ce n'est pas un module « std.* » de la bibliothèque standard"
help = "Vérifier le chemin de l'import : « a.b » désigne le fichier « a/b.tom » relatif au fichier important"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-008"
severity = "error"
summary = "Cycle d'imports (DR-07, OD-070, 0.5) : un module s'importe lui-même, directement ou par une chaîne d'imports"
help = "Rompre le cycle : extraire les déclarations communes dans un troisième module"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-009"
severity = "error"
summary = "Alias de module déjà pris (DR-07, OD-070, 0.5) : le dernier segment de l'import désigne déjà un autre module importé ou une déclaration du fichier"
help = "Renommer le module ou la déclaration en conflit"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-010"
severity = "error"
summary = "Deux implémentations du même couple (trait, type) (DR-13, OD-068, OD-072, 0.5) : une seule implémentation applicable par couple est admise"
help = "Supprimer l'une des deux implémentations"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-011"
severity = "error"
summary = "Implémentation orpheline (DR-13, OD-068, OD-072, 0.5) : une implémentation doit être définie dans le module qui possède le trait ou dans celui qui possède le type"
help = "Déplacer l'implémentation dans le module du trait ou dans celui du type"
status = "registered"

# --- Typage
[[diagnostic]]
code = "TOM-TYPE-001"
severity = "error"
summary = "Types incompatibles"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-002"
severity = "error"
summary = "Condition non Bool"
aliases = ["TOM-TYPE-BOOL"]
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-003"
severity = "error"
summary = "Littéral hors plage du type"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-004"
severity = "error"
summary = "Un chemin d'exécution ne retourne pas de valeur"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-005"
severity = "error"
summary = "Nombre d'arguments incorrect"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-006"
severity = "error"
summary = "Construction ou opération non supportée (types génériques hors Option/Result/Array et types utilisateur en 0.1-0.2 ; fonction comme valeur, + unaire, - sur UInt… ; en 0.3 : indexation d'un non-Array, arité d'une annotation générique — voir spec/types.toml, amendements de clôture 0.3)"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-007"
severity = "warning"
summary = "Valeur Result ignorée"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-008"
severity = "error"
summary = "Signature de main invalide (attendu : def main() -> Int)"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-009"
severity = "error"
summary = "Type de None, Ok ou Err indéterminé : annoter la variable ou le retour"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-010"
severity = "error"
summary = "Opérateur ? incompatible avec le type de retour de la fonction"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-011"
severity = "error"
summary = "match non exhaustif"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-012"
severity = "error"
summary = "Motif de match invalide (en 0.3, le cas « branche inaccessible » devient l'avertissement TOM-LINT-005)"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-013"
severity = "error"
summary = "Une fonction pure appelle une fonction qui n'est pas pure (DR-01, 0.2)"
help = "Appeler une fonction pure, ou retirer « pure » de la déclaration"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-014"
severity = "error"
summary = "Appel générique ou constructeur générique sans arguments de type, ou nombre d'arguments de type incorrect (OD-007 : les crochets sont obligatoires, avec le bon nombre d'arguments ; aucun argument de type n'est inféré à l'appel). Réservé aux appels et aux constructeurs : une annotation de type avec un mauvais nombre d'arguments relève de TOM-TYPE-006 (amendement de clôture 0.3)"
help = "Écrire f[T](...) avec un argument de type par paramètre de type déclaré"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-015"
severity = "error"
summary = "Paramètre de type non capitalisé (OD-007 : les paramètres de type sont des identifiants capitalisés, comme Int)"
help = "Écrire [T] ou [T, U] après le nom, avec des noms capitalisés"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-016"
severity = "error"
summary = "Clause de contrat de type non Bool (DR-08, 0.4) : une clause « requires » ou « ensures » doit être de type Bool (message : attendu : Bool, trouvé : <type>)"
help = "Écrire une condition de type Bool (comparaison, and, or, not, appel rendant Bool)"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-017"
severity = "error"
summary = "« result » n'est disponible que dans une clause « ensures » (DR-08, 0.4) : « result » désigne la valeur rendue par la fonction, qui n'existe pas encore dans une clause « requires »"
help = "Utiliser « result » seulement dans une clause « ensures » ; dans « requires », ne parler que des paramètres"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-018"
severity = "error"
summary = "Opérateur « ? » interdit dans une clause de contrat (DR-08, 0.4) : une clause ne peut pas provoquer un retour anticipé de la fonction"
help = "Retirer « ? » de la clause ; « ? » reste utilisable dans le corps, où il déclenche la vérification des clauses « ensures »"
status = "registered"

# TOM-TYPE-019 et TOM-TYPE-020 sont alloués en 0.5 (traits et lambdas,
# voir ci-dessous). (TOM-TYPE-016, non alloué en 0.3, a été alloué en
# 0.4 aux clauses de contrat de type non Bool — voir spec/contracts.toml §8.)

[[diagnostic]]
code = "TOM-TYPE-019"
severity = "error"
summary = "Trait non satisfait (DR-02 partie 2, DR-13, OD-072, 0.5) : pas d'implémentation du trait pour le type du premier argument, implémentation qui ne respecte pas la signature (méthode manquante, en trop, ou de type différent), borne de trait non satisfaite à la spécialisation, ou appel de méthode ambigu entre deux traits"
help = "Ajouter l'implémentation manquante dans le module du trait ou du type, ou corriger sa signature"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-020"
severity = "error"
summary = "Type d'une lambda non inférable (DR-13, OD-071, 0.5) : les paramètres sans annotation n'ont pas de type attendu par le contexte (argument d'un paramètre de type fonction, annotation de « let », type de retour)"
help = "Annoter les paramètres de la lambda, ou l'utiliser à une place où un type fonction est attendu"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-021"
severity = "error"
summary = "Opération FFI hors d'un bloc « unsafe: » (OD-079, 0.6 ; étendu en 1.3, OD-097, spec/ffi.md FFI-A-02) : appel d'une fonction « extern », accès (lecture ou écriture) à un champ d'un « extern struct », ou appel à une fonction FFI du prélude (« cstr_to_string », « str_as_cstr ») hors d'un bloc unsafe ; ces opérations ne sont admises qu'à l'intérieur d'un bloc unsafe"
help = "Placer l'opération dans un bloc « unsafe: » du même module, lui-même déclaré « unsafe module »"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-022"
severity = "error"
summary = "Déclaration « extern » (« extern def », « extern type », « extern struct » — 1.3, OD-097) ou bloc « unsafe: » dans un module non déclaré non sûr (OD-079, 0.6) : seul un module dont la première ligne significative est « unsafe module » peut en contenir"
help = "Ajouter la ligne « unsafe module » en première ligne significative du fichier, ou retirer la déclaration externe / le bloc unsafe"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-023"
severity = "error"
summary = "Type non admis dans une signature « extern » (OD-079, 0.6 ; ensemble admis étendu en 1.3, OD-097, spec/ffi.md §3.1 et FFI-C-02 — TOM-TYPE-023 reste le diagnostic émis pour les signatures « extern def », avec la liste 1.3) : admis en 1.3 — Int, UInt, Float, Bool, Byte, Unit (retour), types opaques, « extern struct » (par pointeur), Array[T] en paramètre (T ∈ Int, UInt, Float, Bool, Byte), String en paramètre, CString, Option[opaque], et fn(...) -> ... en paramètre (callback) ; restent interdits notamment : String et Array en retour, « extern struct » en retour par valeur, Option[T] pour T non opaque, tout type utilisateur ordinaire"
help = "Utiliser un type de l'ensemble admis 1.3 (spec/ffi.md §3.1), un paramètre « out » pour rendre une valeur composée, ou traiter la conversion dans le module non sûr"
status = "registered"

[[diagnostic]]
code = "TOM-MUT-001"
severity = "error"
summary = "Réaffectation d'une liaison immuable"
status = "registered"

# --- Vérificateur
[[diagnostic]]
code = "TOM-VERIFY-001"
severity = "warning"
summary = "Obligation de preuve non résolue (UNKNOWN, jamais PROVED)"
status = "registered"
# En 0.4, aucune obligation n'a le statut UNKNOWN (toutes les
# obligations sont vérifiées à l'exécution : voir spec/contracts.toml
# §5) ; TOM-VERIFY-001 n'est donc émis pour aucune obligation en 0.4.
# Il reste enregistré pour les jalons ultérieurs.

[[diagnostic]]
code = "TOM-VERIFY-002"
severity = "warning"
summary = "Obligation de contrat prouvée fausse (FAILED, DR-08, 0.4) : le prouveur a établi que la clause est fausse sur au moins une sortie atteignable ; la clause reste vérifiée à l'exécution (TOM-RUN-011 à l'exécution) ; avertissement non bloquant"
help = "Corriger la clause ou le corps de la fonction ; le détail (fonction, clause, règle) figure dans le rapport « tomc check --contracts »"
status = "registered"

# --- Exécution (runtime) : message sur la sortie d'erreur, code de sortie 101 (OD-001, OD-002, OD-040)
[[diagnostic]]
code = "TOM-RUN-001"
severity = "error"
summary = "Dépassement arithmétique (Int ou UInt)"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-002"
severity = "error"
summary = "Division entière par zéro"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-003"
severity = "error"
summary = "Assertion échouée"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-004"
severity = "error"
summary = "Valeur rendue par main hors de 0..255"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-005"
severity = "error"
summary = "Erreur interne du runtime (état jugé inatteignable par le compilateur)"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-006"
severity = "error"
summary = "random_int : borne inférieure supérieure à la borne supérieure"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-007"
severity = "error"
summary = "Pile d'appels épuisée (récursion trop profonde) ; message sans position ; POSIX uniquement (AUD-SEM-001)"
help = "Réduire la profondeur de récursion ou la transformer en boucle while"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-008"
severity = "error"
summary = "Accès à un tableau hors bornes (DR-06, 0.3)"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-009"
severity = "error"
summary = "Conversion hors plage ou valeur non convertible (DR-03, 0.2) : float_to_int sur NaN, infini ou valeur hors de Int ; int_to_uint sur un Int négatif ; uint_to_int sur un UInt supérieur à INT64_MAX"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-010"
severity = "error"
summary = "Décalage bit à bit supérieur ou égal à 64 (DR-05, 0.2) : shl, shr"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-011"
severity = "error"
summary = "Contrat violé (DR-08, 0.4) : une clause « requires » ou « ensures » est fausse à l'exécution ; code dédié, TOM-RUN-003 (« assert » faux) n'est pas réutilisé ; message : contrat « requires » (ou « ensures ») violé dans « <fonction> » : <texte de la clause> ; position : mot-clé requires/ensures de la clause violée"
status = "registered"

# --- Lint (tomc lint) : avertissements consultatifs, sans effet sur check/build/run (AUD-TOOL-002)
[[diagnostic]]
code = "TOM-LINT-001"
severity = "warning"
summary = "Variable locale ou nom lié par un motif jamais lu (exemptés : noms commençant par _)"
status = "registered"

[[diagnostic]]
code = "TOM-LINT-002"
severity = "warning"
summary = "Variable déclarée avec let mut mais jamais réaffectée"
status = "registered"

[[diagnostic]]
code = "TOM-LINT-003"
severity = "warning"
summary = "Instruction inaccessible (après return, if/else ou match qui rendent sur toutes les branches, while true)"
status = "registered"

[[diagnostic]]
code = "TOM-LINT-004"
severity = "warning"
summary = "not a == b se lit (not a) == b (OD-032)"
help = "Parenthéser selon l'intention : (not a) == b ou not (a == b)"
status = "registered"

[[diagnostic]]
code = "TOM-LINT-005"
severity = "warning"
summary = "Bras de match redondant : motif déjà couvert par un bras précédent, ou bras placé après « _ » (DR-02, 0.3)"
help = "Retirer le bras, ou le déplacer avant le bras qui le couvre"
status = "registered"

# --- Construction (tomc)
[[diagnostic]]
code = "TOM-BUILD-001"
severity = "error"
summary = "Échec du compilateur C ou de l'écriture des fichiers produits"
status = "registered"

[[diagnostic]]
code = "TOM-BUILD-002"
severity = "error"
summary = "Backend demandé non disponible (en 0.1 : llvm ; depuis 0.6, llvm est disponible — OD-078 — et ce code ne couvre plus que les backends inconnus de cette version)"
status = "registered"

[[diagnostic]]
code = "TOM-BUILD-004"
severity = "error"
summary = "Échec de l'outillage LLVM (OD-078, 0.6) : clang-18 ou llvm-link-18 introuvable, ou échec d'assemblage / d'édition de liens du module LLVM produit"
help = "Vérifier que LLVM 18.1.3 est installé (clang-18 et llvm-link-18 dans le PATH) ; le détail de la commande en échec accompagne le diagnostic"
status = "registered"

[[diagnostic]]
code = "TOM-BUILD-003"
severity = "error"
summary = "Fichier projet « tom.toml » mal formé ou projet invalide pour « tomc test » (OD-070, 0.5) : champ inconnu, valeur qui n'est pas une chaîne, ou aucun fichier de test trouvé"
help = "Le fichier tom.toml ne connaît que les champs « name », « version » et « entry », à valeurs chaînes ; les tests vivent dans « tests/*.tom » à la racine du projet"
status = "registered"

[[diagnostic]]
code = "TOM-BUILD-005"
severity = "error"
summary = "Construction hors du sous-ensemble d'auto-hébergement TOM-SH 1.0 (OD-080, 1.0) : le compilateur auto-hébergé tomc-sh a rencontré une construction du langage complet qu'il ne couvre pas (génériques utilisateur, traits, lambdas, FFI, imports std.*, backend LLVM…)"
help = "Compiler ce programme avec le bootstrap C11 (tomc), qui couvre tout le langage ; le périmètre exact de tomc-sh est défini dans spec/selfhost.md §2"
status = "registered"

[[diagnostic]]
code = "TOM-BUILD-006"
severity = "error"
summary = "Échec du backend natif x86-64 (TOM 2.0) : forme TOM-IR hors du périmètre du backend natif (refusée explicitement), ou échec de l'assemblage / de l'édition de liens par les outils système"
help = "Compiler ce programme avec le backend C11 ou LLVM, qui couvrent tout le langage ; le détail de l'étape en échec accompagne le diagnostic"
status = "registered"

[[diagnostic]]
code = "TOM-PARSE-012"
severity = "error"
summary = "Clause « context » ou « effects » mal placée (jalon ZÊTA, OD-086/OD-087) : ces clauses ne sont admises qu'en tête du corps d'une déclaration « zeta », avant toute autre instruction ; jamais dans un corps de fonction, jamais après une instruction, jamais hors d'un corps"
help = "Placer les clauses « context » / « effects » juste après la ligne « zeta …: », avant la première instruction du corps"
status = "registered"

[[diagnostic]]
code = "TOM-NAME-012"
severity = "error"
summary = "La référence « zeta <nom> » ne désigne pas une déclaration de zêta (jalon ZÊTA, spec/zeta.md §3) : nom inconnu, ou nom d'une fonction, d'un type ou d'une autre déclaration"
help = "Une référence « zeta nom » exige une déclaration « zeta nom(...) » dans le fichier ou dans un module importé (forme qualifiée « zeta alias.nom »)"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-024"
severity = "error"
summary = "Effet utilisé mais non déclaré dans le corps d'une zêta (jalon ZÊTA, spec/zeta.md §7) : appel impur (IO), bloc « unsafe: » (Unsafe) ou exécution d'une chaîne dont les effets ne sont pas inclus dans les effets déclarés de la zêta englobante"
help = "Déclarer l'effet manquant par une clause « effects … » en tête du corps de la zêta, ou retirer l'opération qui le produit"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-025"
severity = "error"
summary = "Composition de zêtas incompatible (jalon ZÊTA, spec/zeta.md §4) : pour « >> », le type de sortie de l'étape de gauche diffère du type d'entrée de l'étape de droite ; pour « >>? », la sortie de gauche n'est ni Option ni Result, ou l'entrée de droite diffère du type porté ; ou déclaration « chain » cyclique"
help = "La composition n'admet aucune conversion implicite : aligner exactement les types, ou insérer une zêta de conversion explicite"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-026"
severity = "error"
summary = "Conflit de fusion de contextes (jalon ZÊTA, spec/zeta.md §6) : deux étapes d'une composition déclarent la même ressource de contexte avec des types différents"
help = "Donner le même type à la ressource dans toutes les étapes, ou renommer l'une des deux ressources"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-027"
severity = "error"
summary = "Exécution « run » invalide (jalon ZÊTA, spec/zeta.md §5) : premier argument qui n'est pas de type Zeta, entrée d'un type différent du type d'entrée de la chaîne, injection de contexte manquante, inconnue ou d'un type incompatible, ou argument positionnel surnuméraire"
help = "Écrire run(chaine, entrée) puis un argument nommé « nom = valeur » par ressource du contexte fusionné, ni plus ni moins"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-028"
severity = "error"
summary = "Valeur de type Zeta hors d'un contexte de composition ou d'exécution (jalon ZÊTA, spec/zeta.md §3) : paramètre ou retour de fonction, élément de tableau, champ, « let mut », comparaison, appel direct d'une zêta comme une fonction, membre droit d'une « chain » qui n'est pas de type Zeta ; couvre aussi les zêtas génériques, non supportées en v1 (OD-091)"
help = "Une valeur Zeta ne sert qu'à composer (>>, >>?) et à exécuter (run) ; la composition est statique et n'a pas de représentation à l'exécution"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-029"
severity = "error"
summary = "Clause « effects » invalide (jalon ZÊTA, spec/zeta.md §2.2) : catégorie d'effet inconnue (ensemble fermé : Pure, IO, State, Database, Network, Unsafe), ou « Pure » combiné à d'autres catégories"
help = "« Pure » signifie « aucun effet » et s'écrit seul ; les autres catégories se combinent librement"
status = "registered"

[[diagnostic]]
code = "TOM-LINT-006"
severity = "warning"
summary = "Zêta privée (non « pub ») déclarée et jamais référencée dans son fichier (jalon ZÊTA, spec/zeta.md §12)"
help = "Référencer la zêta dans une composition ou un « run », la déclarer « pub », ou la supprimer"
status = "registered"

[[diagnostic]]
code = "TOM-LINT-007"
severity = "warning"
summary = "Ressource de contexte déclarée par une clause « context » et jamais utilisée dans le corps de sa zêta (jalon ZÊTA, spec/zeta.md §12)"
help = "Utiliser la ressource dans le corps, ou retirer la clause « context » qui la déclare"
status = "registered"

# --- FFI 1.3 (OD-097, spec/ffi.md §9)

[[diagnostic]]
code = "TOM-PARSE-013"
severity = "error"
summary = "Déclaration FFI 1.3 mal formée (OD-097, spec/ffi.md FFI-I-02) : « extern type » sans nom ou avec un corps, « extern struct » sans champ ou champ mal formé, « export » non suivi de « def », mode de propriété (« mut », « owned », « out ») écrit à une place qui n'est pas un paramètre de déclaration « extern » / « export »"
help = "Écrire « extern type Nom », « extern struct Nom: » suivi de champs indentés « nom: Type », « export def nom(...) », et les modes uniquement en préfixe d'un paramètre d'une déclaration « extern » ou « export »"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-030"
severity = "error"
summary = "Type non admis dans un contexte FFI autre qu'une signature « extern def » (OD-097, 1.3, spec/ffi.md FFI-C-02) : champ d'un « extern struct » d'un type autre que Int, UInt, Float, Bool, Byte, type opaque ou « extern struct » (les types fonction, Array, String, CString, Option, Result et les types utilisateur ordinaires sont interdits comme champs), ou type de paramètre / de retour d'un callback autre qu'un scalaire, Byte ou un type opaque. Pour une signature « extern def », c'est TOM-TYPE-023 qui est émis ; pour une signature « export », TOM-TYPE-034"
help = "Pour un champ : n'utiliser que Int, UInt, Float, Bool, Byte, un type opaque ou un « extern struct » ; pour un callback : ne faire traverser que des scalaires, des Byte et des types opaques"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-031"
severity = "error"
summary = "Mode de propriété incompatible avec le type du paramètre (OD-097, 1.3, spec/ffi.md FFI-F-08) : « mut » n'est admis que sur Array[T], String et « extern struct » ; « owned » que sur les types opaques et les « extern struct » (interdit notamment sur Array et String, dont le tampon vit dans l'allocation TOM à en-tête) ; « out » que sur les scalaires, Byte, les types opaques, Option[opaque] et les « extern struct » (interdit sur Array, String, CString et les callbacks)"
help = "Choisir un mode admis pour ce type par la matrice de spec/ffi.md §6.5, ou retirer le mode (emprunt en lecture par défaut)"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-032"
severity = "error"
summary = "Argument d'un paramètre « out » non conforme (OD-097, 1.3, spec/ffi.md FFI-F-07) : à l'appel, l'argument d'un paramètre déclaré « out » doit être le nom d'une variable locale déclarée « let mut » — ni un littéral, ni une expression, ni un champ, ni un élément de tableau, ni une variable immuable"
help = "Déclarer une variable locale « let mut nom: Type = … », puis passer son seul nom en argument du paramètre « out »"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-033"
severity = "error"
summary = "Callback non conforme (OD-097, 1.3, spec/ffi.md FFI-G-02) : l'argument d'un paramètre « extern » de type fonction doit être le nom d'une « def » de niveau fichier de signature correspondante, ou une lambda sans capture ; une lambda avec captures, une « def » de signature incompatible ou toute autre valeur fonction sont refusées (un pointeur de fonction C ne peut pas porter l'environnement d'une fermeture TOM)"
help = "Passer le nom d'une « def » de niveau fichier de même signature, ou une lambda qui ne capture aucun nom"
status = "registered"

[[diagnostic]]
code = "TOM-TYPE-034"
severity = "error"
summary = "Export non conforme (OD-097, 1.3, spec/ffi.md FFI-G-07) : « export def » hors du module principal du programme construit, ou signature d'export qui ne suit pas les règles FFI (type non admis, retour interdit — String, Array, « extern struct » par valeur). Un mode incompatible dans une signature d'export reste TOM-TYPE-031"
help = "Ne déclarer les exports que dans le fichier d'entrée du programme, avec une signature conforme à spec/ffi.md §3.1 et §4"
status = "registered"

[[diagnostic]]
code = "TOM-RUN-012"
severity = "error"
summary = "Conversion « int_to_byte » hors limites (OD-097, 1.3, spec/ffi.md FFI-C-06) : la valeur Int convertie en Byte est hors de [0, 255] ; code de sortie 101, régime ordinaire des erreurs d'exécution"
status = "registered"

```


---

## Fichier normatif : error-model.md
# Modèle d'erreur de TOM (DR-11, option A)

Révision 2026-12-09 — jalon 0.4 (contrats : §5 réécrit, TOM-RUN-011).
Source de vérité pour le modèle d'erreur ; référencé par `spec/STATUS.md`.
Aucune règle nouvelle n'est introduite ici : ce document formalise ce qui
est déjà ratifié et implémenté en 0.1–0.2, puis spécifié en 0.4 pour les
contrats (DR-08, `spec/contracts.toml`).

## 1. Principe : deux familles, pas d'exceptions

TOM n'a pas d'exceptions (`throw` / `catch` / `finally` restent des mots
réservés, TOM-PARSE-004). Toute erreur appartient à exactement une des
deux familles suivantes, qui ne se mélangent pas :

1. **Erreurs prévisibles** : représentées par des valeurs, dans le type
   de retour, au moyen de `Result[T, E]` et `Option[T]`. Le programme les
   traite explicitement (`match`, opérateur `?`).
2. **Erreurs d'exécution fatales** : violations d'invariants ou pannes
   que le programme ne peut pas traiter. Elles arrêtent le programme
   immédiatement, avec un message sur la sortie d'erreur et le code de
   sortie **101**.

Règle invariante : **une erreur d'exécution ne peut pas être rattrapée**.
Il n'existe aucun mécanisme pour reprendre après une erreur d'exécution,
et aucun `Result` ne la représente. Un programme qui veut traiter un cas
d'échec doit le modéliser comme un `Result` avant qu'il ne devienne une
violation d'invariant.

## 2. Erreurs prévisibles : Result et Option

- `Result[T, E]` : `Ok(valeur)` en cas de succès, `Err(erreur)` en cas
  d'échec prévisible. `E` est en 0.3 `IoError`, `ParseError`, ou un type
  utilisateur (enum/struct) le cas échéant.
- `Option[T]` : `Some(valeur)` ou `None`, quand l'absence de valeur est
  un cas normal (ex. `arg(i)` hors plage).
- Un `Result` ignoré dans une instruction-expression produit
  l'avertissement TOM-TYPE-007 (non bloquant) ; un `match` sur ce
  `Result` le fait disparaître.
- Opérateur `?` (OD-065) : sur `Option[T]` dans une fonction qui rend
  un `Option`, sur `Result[T, E]` dans une fonction qui rend un
  `Result[_, E]` de même `E` ; sinon TOM-TYPE-010. `?` propage l'erreur
  comme valeur de retour de la fonction appelante ; il ne transforme
  jamais une erreur prévisible en erreur d'exécution.
- `None`, `Ok` et `Err` exigent un type attendu par le contexte, sinon
  TOM-TYPE-009. `==` reste refusé sur `Option` et `Result` en 0.3
  (comme sur les enum, struct et `Array` — voir `spec/types.toml`).

Exemples de cas prévisibles (donc `Result`, jamais fatals) : fin de
fichier ou ligne non UTF-8 dans `stdin_read_line`, texte non convertible
dans `parse_int` / `parse_float`, `arg(i)` hors plage (`None`).

## 3. Erreurs d'exécution fatales

Format du message (OD-001, OD-002, OD-040) :

    fichier.tom:ligne:colonne: erreur d'exécution[TOM-RUN-00N]: …

après vidage de la sortie standard. Code de sortie du programme : 101.
Le code 3 reste réservé à l'échec du compilateur C ; aucun autre code de
sortie d'erreur d'exécution n'est introduit sans décision.

Table des codes (registre : `spec/diagnostics.toml`) :

| Code | Cas | Source |
|---|---|---|
| TOM-RUN-001 | Dépassement arithmétique (Int ou UInt, y compris `INT_MIN / -1`, `-INT_MIN`, `abs(INT_MIN)`, `0 - 1` sur UInt) | OD-001, OD-053 |
| TOM-RUN-002 | Division ou reste entier par zéro | OD-002 |
| TOM-RUN-003 | `assert` faux (message affiché) | prélude 0.1 |
| TOM-RUN-004 | `main` rend une valeur hors de 0..255 | OD-040 |
| TOM-RUN-005 | Erreur interne du runtime (état jugé inatteignable par le compilateur : fin de fonction atteinte sans `return`, accès mémoire invalide) | — |
| TOM-RUN-006 | `random_int(a, b)` avec a > b | OD-067 |
| TOM-RUN-007 | Pile d'appels épuisée (récursion trop profonde) ; message sans position ; POSIX uniquement. Détecté par un gestionnaire de signal : seules `write` et `_exit` y sont permises ; la base de la pile est `argv` | AUD-SEM-001 |
| TOM-RUN-008 | Accès à un tableau hors bornes (`i < 0` ou `i >= longueur`, indice `Int`) | DR-06, 0.3 |
| TOM-RUN-009 | Conversion hors plage ou valeur non convertible (`float_to_int` sur NaN, infini ou valeur hors de Int ; `int_to_uint` sur un Int négatif ; `uint_to_int` sur un UInt supérieur à INT64_MAX) | DR-03, 0.2 |
| TOM-RUN-010 | Décalage bit à bit supérieur ou égal à 64 (`shl`, `shr`) | DR-05, 0.2 |
| TOM-RUN-011 | Clause de contrat `requires` ou `ensures` fausse à l'exécution (code dédié, 0.4 ; TOM-RUN-003 n'est pas réutilisé) | DR-08, 0.4 |

Règles qui décident de la famille :

- Un dépassement arithmétique est fatal (TOM-RUN-001) : l'arithmétique
  entière est toujours vérifiée, sans option globale (OD-053). Le
  wrapping explicite par opération reste à définir (OD-001, ouvert) ;
  en attendant, il n'existe aucun moyen d'obtenir un dépassement
  silencieux.
- Une conversion qui peut échouer de façon prévisible est une fonction
  qui rend un `Result` (`parse_int`, `parse_float`) ; une conversion
  dont l'échec est une violation de l'hypothèse du programmeur est
  fatale (`float_to_int` sur NaN : TOM-RUN-009).
- Une violation de contrat (`requires` / `ensures`) est fatale :
  erreur d'exécution TOM-RUN-011, code dédié alloué en 0.4 (voir §5) ;
  elle ne sera jamais un `Result`.

## 4. Ce qui n'existe pas en 0.4

- Pas d'exceptions, pas de `try` / `catch` / `finally`, pas de `throw`.
- Pas de reprise après une erreur d'exécution, pas de gestionnaire
  d'erreur utilisateur.
- Pas de code d'erreur d'exécution au-delà de TOM-RUN-011 : tout
  nouveau cas fatal exige un nouveau code dans `spec/diagnostics.toml`
  (statut `proposed` puis `registered`), jamais la réutilisation d'un
  code existant (OD-054).
- Les erreurs de compilation (TOM-LEX-*, TOM-PARSE-*, TOM-NAME-*,
  TOM-TYPE-*, TOM-MUT-*, TOM-VERIFY-*, TOM-BUILD-*) ne sont pas des
  erreurs d'exécution : elles empêchent la production d'un binaire
  (code de sortie de tomc : 1) et ne concernent pas ce document, sauf
  pour rappeler qu'une passe ne s'exécute que si les précédentes n'ont
  produit aucune erreur.

## 5. Contrats : spécifiés en 0.4, erreur fatale TOM-RUN-011

Les obligations de contrats (`requires` / `ensures`, DR-08, OD-012,
OD-056) sont spécifiées au jalon 0.4 dans `spec/contracts.toml`
(source de vérité : syntaxe, typage, évaluation, prouveur, rapport).
La passe 5 (vérificateur) produit une obligation par clause, avec un
des quatre statuts (PROVED, RUNTIME_CHECKED, UNKNOWN, FAILED) ; en
0.4, UNKNOWN n'est produit par aucune règle (toutes les obligations
sont vérifiées à l'exécution) et la règle invariante « UNKNOWN n'est
jamais PROVED » tient par construction.

Ce qui est figé en 0.4 :

- quatre statuts d'obligation : PROVED, RUNTIME_CHECKED, UNKNOWN,
  FAILED ; niveaux P0 à P5 = présentation seulement ;
- vérification à l'exécution d'abord : une obligation violée à
  l'exécution est une erreur fatale **TOM-RUN-011** (code dédié —
  TOM-RUN-003, « assert faux », n'est pas réutilisé, OD-054) ;
  message : `contrat « requires » violé dans « <fonction> » :
  <texte de la clause>` (ou `« ensures »`), position = mot-clé
  `requires` / `ensures` de la clause violée, code de sortie 101 ;
- `result` disponible dans `ensures` (type = type de retour déclaré) ;
- une erreur d'exécution levée pendant l'évaluation d'une clause
  (dépassement, division par zéro, hors bornes, ...) est levée avec
  son propre code : la clause n'est pas « violée » ;
- le rapport `tomc check --contracts` et le prouveur sûr et limité
  (R1 évaluation constante, R2 intervalles sur Int, R3 conditions
  d'un `if` englobant) sont ceux du jalon 0.4
  (`spec/contracts.toml` §6 et §9, `spec/cli.toml`).

Distinction `assert` / contrat : `assert` (prélude, TOM-RUN-003) est
une vérification ponctuelle écrite dans le corps, à un endroit choisi
par le programmeur ; un contrat est une obligation attachée à la
fonction, vérifiée à son entrée (`requires`) et à chacune de ses
sorties (`ensures`), y compris les retours anticipés par `?`. Les
deux codes restent distincts dans les journaux et dans les tests.


---

## Fichier normatif : ffi.md
# TOM — FFI C : spécification de référence, 1.3 (OD-097)

**Statut :** spécification du chantier 1.3 « FFI » de la feuille de
route TOM (gestion déléguée jusqu'à la 1.5, Thomas, 2026-12-11).
Décision : **OD-097** (`spec/OPEN_DECISIONS.md`). Texte normatif de
la FFI 1.3 ; il étend le socle 0.6 (OD-079) sans le contredire :
tout ce que la 0.6 admettait reste admis, avec les mêmes
diagnostics, sauf le résumé de TOM-TYPE-023, mis à jour (§3.1).
**État d'implémentation** (voir `spec/STATUS.md`) : spécifié
avant tomc 1.2.0 ; le type `Byte`, le niveau A (§5), le niveau B
(§6, modes de propriété) et le niveau C (§7, callbacks, exports,
`--header`, `--shared`) sont implémentés dans **tomc 1.3.0** —
la FFI 1.3 est complète.

**Principe directeur.** La frontière C reste entièrement contenue
dans le monde `unsafe` (module déclaré, blocs `unsafe:`). La 1.3
n'ajoute aucune construction au langage sûr : elle élargit ce qui
peut traverser la frontière (types), la façon dont la propriété des
valeurs prêtées ou transférées se déclare (modes), et les deux sens
de traversée (callbacks, exports). Chaque règle est numérotée
(préfixe `FFI`) pour que les tests de conformité s'y réfèrent, selon
la règle « un test par règle » d'`AGENT_MISSION.md`.

Conventions de lecture : « vérifié statiquement » = refusé à la
compilation par le diagnostic indiqué ; « obligation du
programmeur » = condition de correction que le compilateur ne
vérifie pas, dont la violation est un comportement indéfini au sens
du §8.3, jamais une erreur TOM rattrapable.

---

## 1. Cadre et monde unsafe

### 1.1 Héritage du socle 0.6 (OD-079, inchangé)

- **FFI-A-01.** Un fichier ne peut contenir de déclarations FFI
  (`extern def`, `extern type`, `extern struct`, §5) ni de blocs
  `unsafe:` que s'il est déclaré non sûr par la ligne
  `unsafe module`, en première ligne significative, avant tout
  `import` (ailleurs ou en double : TOM-PARSE-011). Une déclaration
  FFI ou un bloc `unsafe:` dans un module non déclaré non sûr est
  **TOM-TYPE-022** — la 1.3 étend TOM-TYPE-022 aux nouvelles
  déclarations (`extern type`, `extern struct`), sans nouveau code.
- **FFI-A-02.** Un appel à une fonction `extern`, l'accès (lecture
  ou écriture) à un champ d'`extern struct` (§5.2) et l'appel aux
  fonctions FFI du prélude (§4.4) ne sont admis qu'à l'intérieur
  d'un bloc `unsafe:`. Hors d'un tel bloc : **TOM-TYPE-021**. La
  1.3 étend donc le champ de TOM-TYPE-021, dont le résumé est mis
  à jour en conséquence dans `spec/diagnostics.toml` (le code et le
  régime — même bloc, même module — sont inchangés).
- **FFI-A-03.** Les fonctions `extern` et les fonctions `export`
  sont impures. Un bloc `unsafe:` dans une `pure def` reste refusé
  par la règle de pureté (TOM-TYPE-013, OD-079 point 3).
- **FFI-A-04.** Après typage, les blocs `unsafe:` restent
  transparents : aucune trace dans l'IR ni dans le code produit,
  hors les appels et accès eux-mêmes (OD-079 point 4, inchangé).
- **FFI-A-05.** Liaison : `tomc build --link <fichier>` (répétable,
  OD-079 point 5) reste le moyen de fournir les symboles des
  fonctions `extern`, pour les deux backends. La 1.3 y ajoute
  `--header` et `--shared` (§7.3, §7.4), qui ne remplacent pas
  `--link`.

### 1.2 Ce que la 1.3 ajoute, par niveau

- **FFI-A-06.** Niveau A (§5) : types opaques, structures extern,
  tableaux et chaînes en paramètres, type `CString`, type
  scalaire `Byte`.
- **FFI-A-07.** Niveau B (§6) : modes de propriété des paramètres —
  emprunt (défaut), `mut`, `owned`, `out` — vérifiés statiquement
  par une matrice mode × type.
- **FFI-A-08.** Niveau C (§7) : callbacks TOM appelables depuis C,
  exports `export def`, en-tête C généré (`--header`) et
  bibliothèques partagées (`--shared`).
- **FFI-A-09.** Hors sous-ensemble TOM-SH : tomc-sh refuse la FFI
  1.3 comme il refuse la FFI 0.6 (TOM-BUILD-005 ; précédents
  OD-093, OD-096). Le type `Byte` est refusé par tomc-sh au même
  titre (§3.2). Le point fixe d'auto-hébergement est insensible à
  la présente spécification : les sources de tomc-sh n'utilisent
  aucune construction FFI.

---

## 2. ABI FFI versionnée — version 1

- **FFI-B-01.** L'ABI FFI a une version majeure : **1** pour la
  1.3. Elle couvre : les correspondances de types (§3), les règles
  de prototypes dérivés (§4), les modes (§6), la disposition des
  `extern struct` (§5.2) et les aides publiques du runtime
  (`tom_ffi_*`, §5.2 et §7.3).
- **FFI-B-02.** Tout changement **incompatible** de l'un de ces
  éléments incrémente la version majeure de l'ABI. Un changement
  compatible (ajout d'un type échangeable, d'une aide, d'un mode)
  ne l'incrémente pas. La version de l'ABI est indépendante de la
  version de tomc : tomc 1.3.0 émet l'ABI 1.
- **FFI-B-03.** L'en-tête C généré (§7.3) porte, avant tout
  prototype :

  ```c
  #define TOM_FFI_ABI_VERSION 1
  ```

  et une garde contre l'inclusion mixte de versions majeures
  différentes, de la forme :

  ```c
  #if defined(TOM_FFI_ABI_VERSION_SEEN) && \
      (TOM_FFI_ABI_VERSION_SEEN != TOM_FFI_ABI_VERSION)
  #error "versions majeures de l'ABI FFI TOM incompatibles"
  #endif
  ```

  (la macro témoin exacte est fixée par l'implémentation et figée
  par les tests de l'en-tête ; la propriété normative est : inclure
  dans une même unité de traduction deux en-têtes générés de
  versions majeures différentes est une erreur de compilation C.)
- **FFI-B-04.** Le runtime expose :

  ```c
  int64_t tom_ffi_abi_version(void);
  ```

  qui rend la version majeure de l'ABI avec laquelle le programme
  ou la bibliothèque a été produit (1 pour la 1.3).
- **FFI-B-05.** La « négociation » de version est un patron
  d'exécution, pas un protocole : le code C hôte vérifie la version
  en début d'exécution, avant tout autre appel FFI :

  ```c
  #include "programme.h" /* en-tête généré, §7.3 */
  if (tom_ffi_abi_version() != TOM_FFI_ABI_VERSION) {
      /* refuser de continuer : ABI incompatible */
  }
  ```

  Un échec de cette vérification est une erreur du programme hôte,
  traitée par lui ; TOM ne définit ni diagnostic ni code de sortie
  pour ce cas.
- **FFI-B-06.** Plateforme de référence de l'ABI v1 : **Linux
  x86-64 (System V AMD64)**. Les correspondances du §3, la
  convention du paramètre C `int` 32 bits (§4.5) et le layout des
  `extern struct` (§5.2) ne sont garantis que sur cette plateforme.
  Les autres plateformes sont **hors garantie documentée** : un
  programme FFI peut y compiler, aucun comportement n'y est promis.

---

## 3. Types échangeables et correspondances TOM ↔ C

### 3.1 Ensemble admis, et diagnostics

- **FFI-C-01.** L'ensemble des types admis dans un contexte FFI en
  1.3 est, selon le contexte :

  | Contexte | Types admis |
  |---|---|
  | Paramètre `extern`/`export` (sans mode) | scalaires (§3.2), `Byte`, opaque, `extern struct`, `Array[T]` (T scalaire admis, §4.2), `String`, `CString`, `Option[opaque]`, `fn(...) -> ...` (callback, §7.1) |
  | Retour `extern`/`export` | scalaires, `Byte`, opaque, `CString`, `Option[opaque]`, `Unit` ; jamais `Array`, `String`, `extern struct` (§4.6) |
  | Champ d'`extern struct` | `Int`, `UInt`, `Float`, `Bool`, `Byte`, opaque, `extern struct` (§5.2) |
  | Paramètre / retour de callback | scalaires, `Byte`, opaques (§7.1) |

- **FFI-C-02. — Choix de diagnostic (tranché par la présente
  spécification).** TOM-TYPE-023 **reste le diagnostic émis** pour
  un type non admis dans une signature `extern def`, avec son
  résumé mis à jour pour lister l'ensemble admis 1.3 (le code, la
  phase et la référence historique OD-079 sont conservés ; aucun
  programme refusé en 0.6 pour un type qui reste non admis ne
  change de code). Le nouveau **TOM-TYPE-030** couvre les autres
  contextes FFI : champ d'`extern struct` de type non admis et
  type de paramètre ou de retour de callback non admis. Une
  signature d'`export def` non conforme relève de TOM-TYPE-034
  (§7.2), qui prime sur TOM-TYPE-023 et TOM-TYPE-030 pour les
  exports. Justification : réutiliser 023 là où il était déjà émis
  préserve les snapshots et `tomc explain` des programmes 0.6 ;
  allouer 030 évite de faire porter à 023 des contextes (champs,
  callbacks) qu'il n'a jamais désignés.

### 3.2 Le type scalaire `Byte`

- **FFI-C-03.** `Byte` est un nouveau type scalaire du langage :
  entier **non signé de 8 bits** (plage 0 à 255). C'est une
  infrastructure FFI : il n'existe que pour échanger des octets
  avec C et manipuler des données binaires élément par élément.
- **FFI-C-04.** Opérations admises sur `Byte` : égalité (`==`,
  `!=`) et comparaisons d'ordre (`<`, `<=`, `>`, `>=`),
  l'affectation, le passage en argument et le retour. **Aucune
  arithmétique** : `+`, `-`, `*`, `/`, `%`, décalages et moins
  unaire sur un `Byte` sont refusés (TOM-TYPE-001, types
  incompatibles — aucun nouveau code : c'est le régime ordinaire
  d'une opération non définie sur un type). Aucune conversion
  implicite entre `Byte` et un autre type (règle générale
  d'absence de conversions implicites, inchangée).
- **FFI-C-05.** `Byte` n'a **aucun littéral propre** : un littéral
  entier ne prend jamais le type `Byte` par le contexte. Les
  valeurs de type `Byte` proviennent uniquement : des conversions
  du prélude (FFI-C-06), de la lecture d'un élément de
  `Array[Byte]` ou d'un champ de type `Byte`, et des retours et
  paramètres `out` d'appels `extern`.
- **FFI-C-06.** Conversions du prélude (fonctions ordinaires du
  prélude, pures, disponibles sans import, appelables partout — ce
  ne sont **pas** des fonctions FFI au sens de FFI-A-02) :

  ```tom
  int_to_byte(Int) -> Byte
  byte_to_int(Byte) -> Int
  ```

  `byte_to_int` est totale (tout `Byte` est dans la plage de
  `Int`). `int_to_byte` est **vérifiée** : un argument hors de
  [0, 255] lève l'erreur d'exécution **TOM-RUN-012** (nouveau code,
  code de sortie 101, régime ordinaire des erreurs d'exécution).
- **FFI-C-07.** `Byte` est admis partout où un scalaire l'est :
  variables (`let`, `let mut`), paramètres et retours de fonctions
  TOM ordinaires, champs de `struct` TOM, éléments de tableau
  (`Array[Byte]`, dont chaque élément occupe **un octet** dans le
  stockage du tableau — c'est ce qui rend `Array[Byte]` directement
  prêtable à C, §4.2), arguments de `Option[Byte]` et
  `Result[Byte, E]` selon les règles ordinaires de ces types.
- **FFI-C-08.** Correspondances : C11 — `uint8_t` (`<stdint.h>`) ;
  LLVM — `i8`. Dans un `extern struct`, un champ `Byte` suit les
  règles d'alignement C de `uint8_t` (alignement 1).
- **FFI-C-09.** Hors sous-ensemble TOM-SH (FFI-A-09) : tomc-sh
  refuse `Byte` (TOM-BUILD-005), comme la FFI.

### 3.3 Table de correspondance normative

- **FFI-C-10.** Sur la plateforme de référence (FFI-B-06), les
  correspondances suivantes font partie de l'ABI v1. Elles valent
  pour les deux backends ; le backend LLVM utilise les types LLVM
  indiqués et la même disposition mémoire que le backend C11.

  | TOM | C11 | LLVM | Remarque |
  |---|---|---|---|
  | `Int` | `int64_t` | `i64` | §4.5 pour le cas C `int` 32 bits |
  | `UInt` | `uint64_t` | `i64` (bits) | même représentation que `Int` |
  | `Float` | `double` | `double` | IEEE-754 binary64 |
  | `Bool` | `bool` (`<stdbool.h>`) | `i8` (0/1) | valeurs autres que 0/1 : obligation du programmeur côté C |
  | `Byte` | `uint8_t` | `i8` | FFI-C-08 |
  | `Unit` | `void` | `void` | en retour seulement ; un paramètre `Unit` est non admis (TOM-TYPE-023) |
  | type opaque `Nom` | `Nom` (pointeur typedef, §5.1) | `ptr` | au niveau ABI : un pointeur |
  | `Option[Nom]` (opaque) | `Nom` | `ptr` | `NULL` ↔ `None` (§5.1) |
  | `extern struct Nom` | `Nom *` en signature ; `struct` C miroir (§5.2) | `ptr` en signature ; type struct miroir | passage par pointeur (§5.2) |
  | `CString` | `const char *` | `ptr` | §5.4 |
  | `String` (paramètre) | `const char *, int64_t` | `ptr, i64` | prototype dérivé, §4.3 |
  | `Array[T]` (paramètre) | `T *, int64_t` | `ptr, i64` | prototype dérivé, §4.2 |
  | callback `fn(P…) -> R` | pointeur de fonction `R (*)(P…)` | `ptr` | §7.1 |

---

## 4. Prototypes dérivés

La signature C d'une déclaration `extern` ou `export` n'est jamais
écrite à la main : elle se **déduit mécaniquement** de la signature
TOM par les règles de cette section. Ces règles font partie de
l'ABI (FFI-B-01) : les changer de façon incompatible incrémente la
version majeure.

- **FFI-D-01.** Scalaires : `Int` → `int64_t`, `UInt` → `uint64_t`,
  `Float` → `double`, `Bool` → `bool`, `Byte` → `uint8_t`,
  `Unit` → `void` (retour). Le nom du symbole C est le nom TOM,
  exactement (OD-079 point 2, inchangé, étendu aux exports §7.2).
- **FFI-D-02.** Paramètre `Array[T]`, avec `T` ∈ {`Int`, `UInt`,
  `Float`, `Bool`, `Byte`} : **deux** paramètres C, dans l'ordre,
  à la place du paramètre TOM : `<T C> *<nom>`, puis
  `int64_t <nom>_len`. Le pointeur désigne les données contiguës
  du tableau, dans l'ordre des indices ; `<nom>_len` est le nombre
  d'éléments. Aucune copie n'est faite. Un tableau vide donne
  `<nom>_len == 0` ; le pointeur reste valide (non `NULL`) mais ne
  doit pas être déréférencé. `Array[T]` pour tout autre `T`, et
  `Array` en retour, sont non admis (TOM-TYPE-023 en signature
  `extern`).
- **FFI-D-03.** Paramètre `String` : **deux** paramètres C :
  `const char *<nom>`, puis `int64_t <nom>_len` (longueur en
  **octets**). Le pointeur désigne les octets UTF-8 de la chaîne,
  sans copie. Le runtime garantit qu'un octet NUL suit le dernier
  octet de la chaîne ; des octets NUL **internes** sont possibles :
  le code C doit utiliser `<nom>_len`, jamais la seule terminaison,
  pour connaître la longueur (obligation du programmeur, §8).
  `String` en retour est interdit (FFI-D-06).
- **FFI-D-04.** Type `CString` : un seul paramètre C
  `const char *` (ou, en retour, un `const char *` rendu). Chaîne
  terminée par NUL, **empruntée** : voir §5.4 pour les durées et les
  conversions du prélude.
- **FFI-D-05.** Paramètre C `int` (32 bits) : TOM n'a pas de type
  entier 32 bits et la 1.3 n'en introduit pas. Pour appeler une
  fonction C dont le prototype réel attend un `int`, on déclare
  `Int` côté TOM ; à l'appel, la valeur transite dans le registre
  64 bits de l'ABI System V dont l'appelé lit la partie basse
  (32 bits de poids faible). C'est une **convention documentée de
  l'ABI v1**, valable sur la seule plateforme de référence
  (FFI-B-06). Il appartient au programmeur de garantir que la
  valeur tient dans un `int` C et que la fonction appelée a bien
  ce prototype réel ; le compilateur ne peut pas le vérifier
  (obligation du programmeur, §8). Même convention, symétrique,
  pour un retour C `int` lu dans la partie basse du registre de
  retour (les bits de poids fort ne sont pas garantis).
  **Précision constatée à la validation zlib (1.3, 2026-12-11) :**
  sur la plateforme de référence, l'appelé C écrit son résultat
  `int` dans `eax`, ce qui met à zéro les bits de poids fort du
  registre de retour — un retour C `int` lu comme `Int` TOM est
  donc, en pratique, **étendu à zéro** : un code d'erreur négatif
  (par exemple -1 ou -5) y apparaît comme un grand positif
  (2³² + valeur, soit 4294967291 pour -5, vérifié sur les deux
  backends). Conséquence normative pour les programmes : le signe
  d'un tel retour n'est **pas** observable côté TOM ; un programme
  ne doit tester que les chemins de succès de ces retours (valeur
  positive attendue, ou 0 quand le C rend 0 en cas de succès,
  comme `gzclose` de zlib). Détecter une erreur C négative exige
  une fonction dont le prototype réel rend un type 64 bits, ou un
  paramètre `out` — pas un retour `int` déclaré `Int`.
- **FFI-D-06.** Retours interdits en signature `extern`/`export` :
  `String`, `Array[T]` (tout `T`), `extern struct` par valeur.
  Diagnostic : TOM-TYPE-023 (signature `extern`) ou TOM-TYPE-034
  (signature `export`, FFI-C-02). Pour rendre une `extern struct`,
  utiliser un paramètre `out` (§6.4) ; pour rendre du texte,
  `CString` si la durée de vie le permet (§5.4), sinon remplir un
  tampon prêté en mode `mut` (§6.2).
- **FFI-D-07.** L'ordre des paramètres C est l'ordre des paramètres
  TOM, chaque paramètre TOM contribuant un ou deux paramètres C
  selon les règles ci-dessus, à sa place. Les modes (§6) modifient
  le type C du ou des paramètres contribués selon la matrice du
  §6.5, jamais leur nombre, sauf `out` sur un scalaire ou un opaque
  qui ajoute un niveau de pointeur (§6.4).

---

## 5. Niveau A — opaques, extern struct, tableaux, chaînes, CString

### 5.1 Types opaques

```tom
unsafe module

extern type sqlite3
extern def sqlite3_libversion() -> CString
```

- **FFI-E-01.** Déclaration : `extern type Nom`, au niveau fichier,
  dans un module `unsafe module` seulement (sinon TOM-TYPE-022,
  FFI-A-01). `Nom` est un nom de type capitalisé, unique dans le
  fichier selon les règles ordinaires des noms de types
  (TOM-NAME-005 en cas de redéfinition). Forme mal formée :
  TOM-PARSE-013 (§9).
- **FFI-E-02.** Une valeur de type opaque est un **pointeur C
  opaque** : TOM ne connaît ni sa taille, ni sa disposition, ni
  son contenu, et ne le déréférence jamais. Représentation générée
  C11 : `typedef struct tom_opaque_Nom *Nom ;` — un pointeur vers
  une structure incomplète distincte par type opaque, ce qui donne
  la sûreté de typage du C produit (deux types opaques distincts
  sont incompatibles en C). Au niveau ABI, c'est un pointeur
  (LLVM : `ptr`).
- **FFI-E-03.** Usages admis d'une valeur opaque : paramètre et
  retour de fonctions `extern`/`export`, variable (`let`,
  `let mut`), champ de `struct` TOM, passage en argument,
  affectation. TOM ne gère **aucune durée de vie** pour les valeurs
  opaques : ni création, ni destruction, ni comptage de
  références ; un champ opaque d'un `struct` TOM est copié comme
  le pointeur qu'il est, sans retenue.
- **FFI-E-04.** Seule opération TOM sur un opaque : l'égalité
  `==` / `!=`, définie comme la comparaison des pointeurs. Toute
  autre opération (arithmétique, ordre, affichage, conversion) est
  refusée (TOM-TYPE-001). En particulier, un type opaque n'est pas
  comparable au sens de l'égalité structurelle de la 0.5 : seule
  l'identité du pointeur est comparée.
- **FFI-E-05.** `Option[Nom]` est admis en signature `extern` /
  `export` (paramètre et retour) pour un type opaque `Nom` :
  correspondance C = le pointeur seul (FFI-C-10) ; `NULL` ↔ `None`
  et pointeur non nul ↔ `Some(valeur)`, dans les deux sens, à
  l'appel comme au retour. `Option[T]` pour tout autre `T` reste
  non admis en signature FFI (TOM-TYPE-023 / TOM-TYPE-034).
  Hors signature FFI, `Option[Nom]` suit les règles ordinaires des
  `Option` (construction, `match`), la valeur portée étant
  l'opaque lui-même.
- **FFI-E-06.** Création : une valeur opaque ne peut naître que
  d'un appel `extern` — comme valeur de retour, ou par un
  paramètre `out` (§6.4, patron `sqlite3_open`). Aucun littéral,
  aucun constructeur TOM. Une variable opaque non initialisée par
  un tel appel ne peut pas exister : les règles ordinaires
  d'initialisation des `let` s'appliquent.

### 5.2 Structures extern

```tom
unsafe module

extern struct PointC:
    x: Float
    y: Float

extern def point_norme(p: PointC) -> Float
```

- **FFI-E-07.** Déclaration : `extern struct Nom:` suivi de champs
  indentés `nom: Type`, un par ligne, au moins un champ (forme mal
  formée ou sans champ : TOM-PARSE-013). Module `unsafe module`
  seulement (sinon TOM-TYPE-022). `Nom` suit les règles ordinaires
  des noms de types (TOM-NAME-005).
- **FFI-E-08.** Types de champs admis : `Int`, `UInt`, `Float`,
  `Bool`, `Byte`, un type opaque, un `extern struct` (imbrication
  **par valeur**). Sont interdits comme champs : les types fonction
  (`fn(...) -> ...`), `Array[T]`, `String`, `CString`, `Option`,
  `Result`, les `struct`/`enum` TOM ordinaires et tout autre type :
  **TOM-TYPE-030**.
- **FFI-E-09.** Représentation TOM : une **boîte sur le tas**. Le
  stockage comprend un en-tête à compteur de références géré par
  le runtime, suivi des champs dans la disposition C (§FFI-E-12).
  Les aides publiques, déclarées dans l'en-tête généré (§7.3),
  sont :

  ```c
  void *tom_ffi_alloc(int64_t size);   /* allocation zéro-initialisée */
  void  tom_ffi_free(void *ptr);       /* libération d'une boîte */
  ```

  **Signatures figées par l'implémentation (niveau A, 2026-12-11)**
  — exactement celles ci-dessus, réalisées dans
  `runtime/tom_runtime.h` : `tom_ffi_alloc(size)` rend le pointeur
  sur les **données** (l'en-tête, un `tom_ffi_hdr` — compteur
  `size_t` uni à un `max_align_t`, donc données à alignement
  maximal — le précède immédiatement), zéro-initialisées, compteur
  à 1 ; échec d'allocation = TOM-RUN (OOM du runtime), jamais NULL.
  `tom_ffi_free(ptr)` prend le même pointeur de données, décrémente
  le compteur et libère à zéro ; NULL est un no-op. Aide associée :
  `void *tom_ffi_retain(void *ptr)` (incrémente, rend `ptr`). Ces
  trois aides sont publiques et stables dans l'ABI v1 ; l'en-tête
  généré du niveau C les reprendra telles quelles.
- **FFI-E-10.** Copie : affecter, passer ou rendre une valeur
  d'`extern struct` entre variables TOM **partage le stockage**
  (sémantique de référence) : les deux noms désignent la même
  boîte, et une écriture par l'un est visible par l'autre. C'est
  un **écart documenté** avec la sémantique de valeur des `struct`
  TOM, confiné au monde `unsafe` : un `extern struct` ne peut
  apparaître que dans un module non sûr, et l'écart ne traverse
  pas la frontière du module sûr autrement que par les valeurs
  scalaires qu'on en extrait. Le compteur de références de
  l'en-tête gouverne la libération du stockage côté TOM ; le mode
  `owned` (§6.3) peut transférer cette charge à C.
- **FFI-E-11.** Construction : forme **positionnelle**, identique à
  celle des `struct` TOM — `Nom()` alloue une boîte **zéro** (tous
  les champs à 0, 0.0, `false`, pointeur nul pour un opaque, boîte
  zéro pour un `extern struct` imbriqué), et `Nom(v1, ..., vn)`
  fournit **tous** les champs dans l'ordre de déclaration (aucune
  fourniture partielle : un nombre d'arguments fautif ou une
  expression d'un type différent du champ déclaré relève du régime
  ordinaire des constructions de struct). TOM n'a aucun littéral à
  accolades et la FFI n'en introduit pas (forme arrêtée à la revue
  de spécification du chantier, 2026-12-11). La construction alloue
  une boîte fraîche (FFI-E-09). C'est une expression ordinaire du
  module non sûr ; elle n'exige pas un bloc `unsafe:` (aucun accès
  C n'a encore lieu) — seuls les **accès aux champs** l'exigent
  (FFI-E-12).
- **FFI-E-12.** Accès aux champs : la lecture `p.champ` et
  l'écriture `p.champ = expr` (et les affectations composées sur un
  champ scalaire) ne sont admises qu'à l'intérieur d'un bloc
  `unsafe:` (sinon TOM-TYPE-021, FFI-A-02). Disposition mémoire :
  **règles C de la plateforme** (ordre de déclaration, alignement
  naturel, remplissage) ; le backend C11 déclare la même structure
  en C ; le backend LLVM déclare un type struct miroir et s'appuie
  sur le layout de la cible. Les champs de bits et les structures
  `packed` sont **exclus** : aucune syntaxe ne les exprime, et une
  structure C réelle qui en dépend ne correspond pas à la
  déclaration TOM (obligation du programmeur, §8).
- **FFI-E-13.** En signature `extern`/`export`, un `extern struct`
  passe **par pointeur** : la fonction C reçoit `Nom *` (le
  pointeur de la boîte, en-tête exclu : le pointeur désigne le
  premier champ). Le retour par valeur est interdit (FFI-D-06) ;
  utiliser `out` (§6.4) ou un paramètre en mode `mut`.

### 5.3 Tableaux et chaînes en paramètres

- **FFI-E-14.** Les règles de prototypes dérivés FFI-D-02
  (`Array[T]`) et FFI-D-03 (`String`) définissent entièrement le
  passage : pointeur sur les données contiguës + longueur, sans
  copie, adresse stable pendant l'appel (pas de GC déplaçant :
  le runtime TOM ne déplace jamais les allocations ; FFI-F-05).
- **FFI-E-15.** Un `Array[Byte]` prêté donne au code C un accès
  direct, octet par octet, au contenu binaire du tableau ; c'est
  le canal prévu pour les tampons (images, flux, paquets). La
  longueur prêtée est le nombre d'éléments, donc le nombre
  d'octets pour `Array[Byte]`.

### 5.4 `CString`

- **FFI-E-16.** `CString` est un nouveau type FFI : la vue d'une
  chaîne C terminée par NUL. Correspondance : `const char *`
  unique (FFI-D-04). Il n'est admis qu'en signature `extern` /
  `export` (paramètre et retour) et comme opérande des conversions
  de FFI-E-17 ; comme type d'une variable, d'un champ ou d'un
  élément de tableau, il est non admis (TOM-TYPE-030 hors
  signature, TOM-TYPE-023 en signature `extern` selon le contexte —
  en pratique : `CString` n'apparaît dans un programme que dans
  les signatures et dans les expressions des blocs `unsafe:` qui
  consomment immédiatement la valeur rendue ou produite).
- **FFI-E-17.** Conversions du prélude, **fonctions FFI** —
  appelables uniquement dans un bloc `unsafe:` (même régime que
  les appels `extern` : TOM-TYPE-021 hors bloc, FFI-A-02) :

  ```tom
  cstr_to_string(CString) -> String
  str_as_cstr(String) -> CString
  ```

  `cstr_to_string` **copie** les octets jusqu'au premier NUL dans
  une `String` TOM (la valeur rendue est une chaîne TOM ordinaire,
  à durée de vie propre). `str_as_cstr` rend un pointeur
  **emprunté** sur les octets de la chaîne TOM, terminé par le NUL
  que le runtime garantit après le dernier octet (FFI-D-03) ;
  valide **tant que la chaîne vit** et qu'elle n'est pas modifiée ;
  des NUL internes à la chaîne TOM deviennent, vus comme `CString`,
  une terminaison anticipée (le code C ne verra que le préfixe) —
  obligation du programmeur.
- **FFI-E-18.** Un `CString` **rendu** par une fonction `extern`
  (ex. `zlibVersion`) est emprunté à C : sa durée de vie est celle
  que la bibliothèque C garantit (souvent statique) ; TOM ne le
  libère jamais et ne le copie pas implicitement. Le convertir
  immédiatement par `cstr_to_string` est le patron recommandé dès
  que la valeur doit survivre à l'appel.

---

## 6. Niveau B — modes de propriété

Les modes sont des **préfixes de paramètre**, écrits dans les
déclarations `extern` et `export` seulement :

```tom
extern def traite(mut buf: Array[Byte], owned h: Handle, out n: Int) -> Int
```

- **FFI-F-01.** Un mode est l'un des mots contextuels `mut`,
  `owned`, `out`, placé immédiatement avant le nom du paramètre,
  dans une déclaration `extern def` ou `export def` seulement.
  Partout ailleurs (paramètre de `def` ordinaire, de trait, de
  zêta), `owned` et `out` sont des identifiants ordinaires et `mut`
  garde son rôle existant (`let mut`) ; un préfixe `owned`/`out`
  dans une signature ordinaire n'a aucun sens spécial et n'est pas
  analysé comme un mode. La liste des paramètres d'une déclaration
  FFI mélange librement paramètres sans mode et paramètres avec
  mode.
- **FFI-F-02. Défaut — emprunt lecture.** Sans mode, un paramètre
  est un emprunt en lecture pour la durée de l'appel : pour
  `Array[T]` et `String`, le pointeur C est `const` ; pour un
  `extern struct`, le pointeur est `const Nom *` ; pour les
  scalaires et opaques, passage par valeur ordinaire. Aucune
  copie ; l'adresse prêtée est stable pendant l'appel (FFI-F-05) ;
  le code produit relâche la référence du temporaire d'argument
  après l'appel (l'appelé C ne relâche aucun paramètre TOM —
  discipline précisée à la validation zlib 1.3, 2026-12-11, après
  un constat LSan de fuite par appel sur les emprunts à compteur) ;
  C ne doit ni écrire par ce pointeur, ni le conserver après le
  retour, ni le libérer (obligations du programmeur, §8).
  *Note d'implémentation (niveau A, 2026-12-11) : au niveau A — où
  les modes n'existent pas encore — le prototype dérivé d'un
  paramètre `extern struct` est le pointeur **non const** sur la
  struct miroir : FFI-E-13 et le remplissage d'une boîte par le C
  (construction `Nom()` puis écriture des champs par le callee)
  l'exigent. La constance du pointeur relève du niveau B : elle
  arrivera avec les modes, qui distingueront l'emprunt lecture de
  l'emprunt mutable ; au niveau A, la discipline « ne pas écrire
  hors intention » est une obligation documentée du programmeur
  (§8), pas une propriété du prototype.*
  **Résolue au niveau B (2026-12-11)** : les modes sont implémentés ;
  l'emprunt lecture d'un `extern struct` donne désormais le
  prototype `const Nom *` sur le backend C11 (le backend LLVM, à
  pointeurs opaques, ne distingue pas la constance), et l'écriture
  des champs par le callee passe par un paramètre déclaré `mut`
  (le test niveau A `struct_remplie` a été adapté en ce sens ; les
  aides en lecture seule de `struct_construite` sont devenues
  `const` côté C). Sur le backend C11, un paramètre `Array[T]` prêté
  en `mut` est détaché (copie à l'écriture, `tom_arr_detach`) avant
  l'appel quand son tampon est partagé : la mutation de C n'est
  visible que par la référence passée à l'appel. Aucun détachement
  n'existe pour `String` en `mut` (le runtime n'a pas d'équivalent
  pour les chaînes) : la validité des octets écrits reste une
  obligation du programmeur (FFI-F-03, §8.3).
- **FFI-F-03. `mut` — emprunt mutable.** Durée = l'appel, comme
  l'emprunt lecture, mais le pointeur C n'est pas `const` : C peut
  écrire dans les données prêtées (`Array[T]`, `String` — les
  octets, jamais la longueur ; `extern struct` — les champs).
  Écrire dans les octets d'une `String` prêtée en `mut` peut y
  introduire des octets non UTF-8 ou des NUL : la chaîne TOM reste
  une suite d'octets de même longueur, sa validité UTF-8 après
  l'appel est une obligation du programmeur. Admis sur : `Array[T]`,
  `String`, `extern struct`. Sur un scalaire ou un opaque, `mut`
  est sans effet distinct du passage par valeur et est refusé
  (TOM-TYPE-031 : le mode serait mensonger).
- **FFI-F-04. `owned` — transfert de propriété à C.** Admis sur :
  types opaques et `extern struct`. Sur un opaque, c'est une
  **annotation sans effet de code** : la durée de vie était déjà à
  la charge du programmeur (FFI-E-03) ; `owned` la documente dans
  la signature — après l'appel, TOM ne doit plus utiliser la
  valeur. Sur un `extern struct`, le code produit **ne relâche pas
  la boîte** après l'appel : C en devient propriétaire et la libère
  par `tom_ffi_free`, ou la rend à TOM par un appel ultérieur.
  **Interdit sur `Array` et `String`** (TOM-TYPE-031) : leur tampon
  vit dans une allocation TOM à en-tête (compteur, longueur,
  capacité) que C ne peut pas libérer correctement. Interdit aussi
  sur les scalaires, `CString` et `Option[opaque]` (TOM-TYPE-031).
- **FFI-F-05. Pinning et durée des emprunts.** La validité de tout
  pointeur prêté (emprunt lecture, `mut`, `str_as_cstr`) est
  **bornée à la durée de l'appel** qui le prête. Le runtime ne
  déplace jamais les allocations (pas de GC déplaçant) : l'adresse
  est stable pendant l'appel. En revanche : muter un tableau prêté
  depuis un callback invoqué pendant l'appel, ou conserver un
  pointeur prêté après le retour de l'appel, sont des obligations
  du programmeur (§8) — jamais des garanties de TOM. Le compilateur
  ne suit pas les pointeurs une fois la frontière franchie.
- **FFI-F-06. `out` — paramètre écrit par C.** C reçoit un pointeur
  vers l'emplacement à écrire : scalaire `T` → `T *` ; opaque
  `Nom` → `Nom *` au niveau du typedef, c'est-à-dire un pointeur
  vers le pointeur opaque (`T **` au niveau ABI, patron
  `sqlite3_open`) ; `extern struct` → `Nom **`, et une **boîte
  fraîche** (zéro-initialisée, FFI-E-09) est allouée avant l'appel
  et son adresse passée à C, qui peut écrire les champs par le
  pointeur ou remplacer la boîte. Admis sur : scalaires (dont
  `Byte`), opaques, `extern struct`, `Option[opaque]` (C écrit
  `NULL` ou un pointeur). Interdit sur `Array`, `String`,
  `CString`, callbacks (TOM-TYPE-031).
- **FFI-F-07. Argument d'un paramètre `out` à l'appel.** L'argument
  doit être **le nom d'une variable locale `let mut`** — ni un
  littéral, ni une expression, ni un champ, ni un élément de
  tableau, ni une variable immuable (`let`). Vérifié par le
  typechecker ; toute autre forme : **TOM-TYPE-032**. Après
  l'appel, la variable contient la valeur écrite par C (pour un
  `extern struct` : la boîte fraîche, éventuellement remplacée par
  C). Le type de la variable doit être exactement le type déclaré
  du paramètre (règles ordinaires, TOM-TYPE-001 sinon).

### 6.5 Matrice mode × type (vérification statique)

- **FFI-F-08.** La matrice suivante est normative. « ✓ » = admis,
  « — » = refusé par **TOM-TYPE-031** (mode incompatible avec le
  type), dans une déclaration `extern` comme `export`.

  | Type du paramètre | (défaut) | `mut` | `owned` | `out` |
  |---|---|---|---|---|
  | `Int`, `UInt`, `Float`, `Bool`, `Byte` | ✓ | — | — | ✓ |
  | type opaque | ✓ | — | ✓ | ✓ |
  | `Option[opaque]` | ✓ | — | — | ✓ |
  | `extern struct` | ✓ | ✓ | ✓ | ✓ |
  | `Array[T]` (T admis, FFI-D-02) | ✓ | ✓ | — | — |
  | `String` | ✓ | ✓ | — | — |
  | `CString` | ✓ | — | — | — |
  | callback `fn(...) -> ...` | ✓ | — | — | — |
  | `Unit` (paramètre) | — (TOM-TYPE-023) | — | — | — |

- **FFI-F-09.** Les modes ne s'appliquent ni au type de retour, ni
  aux champs d'`extern struct`, ni aux types de callback : un mode
  écrit à l'une de ces places est une forme fautive
  (TOM-PARSE-013 si la forme n'est pas analysable, TOM-TYPE-031 si
  elle l'est mais désigne un emplacement sans mode).

---

## 7. Niveau C — callbacks, exports, en-tête, bibliothèques partagées

### 7.1 Callbacks

```tom
unsafe module

extern def trie(tab: Array[Int], cmp: fn(Int, Int) -> Int) -> Unit

def compare(a: Int, b: Int) -> Int:
    if a < b:
        return -1
    if a > b:
        return 1
    return 0
```

- **FFI-G-01.** Un paramètre `extern` de type `fn(P, ...) -> R`,
  avec `P` et `R` ∈ {scalaires, `Byte`, types opaques}, est un
  **pointeur de fonction C** : `R (*)(P, ...)` selon les
  correspondances du §3. Tout autre type dans la signature du
  callback (`Array`, `String`, `CString`, `extern struct`,
  `Option`, fonction imbriquée) : **TOM-TYPE-030**.
- **FFI-G-02.** À l'appel, l'argument d'un paramètre callback doit
  être : le **nom d'une `def` de niveau fichier** de signature
  correspondante (types égaux après correspondance du §3), ou une
  **lambda sans capture**. Une lambda **avec captures** est
  refusée : **TOM-TYPE-033** (un pointeur de fonction C ne peut pas
  porter l'environnement d'une fermeture TOM). Une `def` de
  signature incompatible, une valeur fonction quelconque (variable
  de type `fn`, fonction de trait) ou toute autre expression :
  TOM-TYPE-033 également.
- **FFI-G-03.** Durée d'invocation : le callback peut être invoqué
  pendant l'appel qui l'enregistre, ou plus tard, **tant que le
  programme TOM vit** ; jamais après la fin de `main` (le code C
  qui conserverait le pointeur au-delà viole une obligation du
  programmeur, §8). Le pointeur transmis pour une `def` nommée est
  l'adresse d'un point d'entrée généré stable pendant toute
  l'exécution ; pour une lambda sans capture, de même.
- **FFI-G-04.** Fils d'exécution : le runtime TOM n'est **pas** sûr
  face à des rappels depuis des fils d'exécution étrangers sans
  synchronisation externe (les compteurs de références ne sont pas
  atomiques). Invoquer un callback TOM depuis un fil créé par C
  sans synchronisation externe est une obligation du programmeur
  (§8), jamais une garantie.
- **FFI-G-05.** Erreurs : une erreur d'exécution TOM levée dans un
  callback appelé depuis C (débordement, contrat violé, accès hors
  bornes…) **arrête le processus** avec le régime ordinaire
  (message, code de sortie 101) : les erreurs TOM ne traversent pas
  la frontière — aucun `Result` n'est fabriqué pour C, aucune
  reprise n'est tentée après le retour en C.

### 7.2 Exports

```tom
export def carre(x: Int) -> Int:
    return x * x
```

- **FFI-G-06.** `export def nom(...)` déclare une fonction TOM dont
  la signature suit **les mêmes règles FFI** que les signatures
  `extern` : types admis (§3.1), prototypes dérivés (§4), modes
  admis (§6, matrice FFI-F-08). Le programme produit expose le
  **symbole C de nom exact `nom`**, appelable par du code C lié ou
  chargé, avec le prototype dérivé de la signature.
- **FFI-G-07.** Un `export def` n'est admis que dans le **module
  principal** du programme construit (le fichier d'entrée de
  `tomc build` / `tomc run`). Dans tout autre module du programme :
  **TOM-TYPE-034**. Une signature d'export non conforme (type non
  admis, retour interdit, mode incompatible — ce dernier cas reste
  TOM-TYPE-031) : TOM-TYPE-034. Le corps d'un `export def` est un
  corps TOM ordinaire (contrats admis, règles ordinaires) ; la
  fonction reste appelable depuis TOM par son nom, comme une `def`.
- **FFI-G-08.** Un module contenant un `export def` n'a pas à être
  `unsafe module` : exporter n'expose le programme à aucun code C
  entrant autre que les appels eux-mêmes, dont les arguments sont
  reçus selon les règles du §6 (les obligations du §8 s'appliquent
  aux valeurs reçues de C : un pointeur reçu n'est jamais
  déréférencé par TOM hors des règles des types opaques et des
  `extern struct`). En revanche, un `export def` dont le corps
  appelle des fonctions `extern` suit le régime ordinaire
  (FFI-A-01, FFI-A-02).

### 7.3 En-tête généré : `--header`

- **FFI-G-09.** `tomc build --header <chemin>` écrit, en plus du
  produit ordinaire, un **en-tête C** des exports du programme :
  la garde et la macro de version (FFI-B-03), les typedefs des
  types opaques et les déclarations des `extern struct` exportés
  ou traversant une signature d'export, les **prototypes dérivés**
  (§4) de chaque `export def`, et les déclarations des aides
  publiques `tom_ffi_abi_version`, `tom_ffi_alloc`, `tom_ffi_free`.
  L'en-tête est autonome : il inclut `<stdint.h>`, `<stdbool.h>` et
  ne suppose rien d'autre. Il est déterministe (même programme,
  même en-tête, octet pour octet).
- **FFI-G-10.** `--header` sans aucun `export def` dans le module
  principal produit un en-tête réduit à la garde, à la macro de
  version et aux aides publiques — ce n'est pas une erreur.
  `--header` est accepté par `build` seulement ; avec toute autre
  commande : refus d'usage (code de sortie 2, régime ordinaire des
  options, comme `--no-pgo` hors de ses commandes).

### 7.4 Bibliothèques partagées : `--shared`

- **FFI-G-11.** `tomc build --shared` produit une **bibliothèque
  partagée** (`.so` sur la plateforme de référence) au lieu d'un
  exécutable : **sans `main`**, runtime inclus, seuls les symboles
  des `export def` (et les aides `tom_ffi_*`) sont visibles ; tout
  autre symbole TOM est local à la bibliothèque. Les deux backends
  supportent `--shared` (C11 : compilation en objet partagé par
  TOM_CC ; LLVM : même chaîne que `build --backend llvm`, produit
  partagé). Tout échec d'outillage suit le régime ordinaire
  (TOM-BUILD-001 côté C11, TOM-BUILD-004 côté LLVM).
- **FFI-G-12.** En mode `--shared`, la présence d'un `main` n'est
  **pas exigée** (dérogation à TOM-NAME-004, propre à ce mode) ;
  si le module principal définit un `main`, il n'est ni requis ni
  exporté comme point d'entrée de la bibliothèque (il reste une
  fonction interne, sauf s'il est lui-même déclaré `export`, ce
  que sa signature `def main() -> Int` ne permet pas : TOM-TYPE-034
  si tenté). `--shared` se combine avec `--header` (patron
  recommandé : livrer la bibliothèque et son en-tête) et avec
  `--link`. Avec `run`, `check`, `ir`, `test`, `fmt`, `lint` :
  refus d'usage (code 2).

---

## 8. Règles de sûreté

### 8.1 Ce qui reste unsafe

- **FFI-H-01.** Tout ce que la FFI touche reste dans le monde
  `unsafe` : le compilateur ne prouve rien sur le code C appelé,
  sur les pointeurs reçus, ni sur le respect des durées déclarées.
  La frontière est **déclarative** : signatures, modes et types
  disent ce que TOM attend ; C peut toujours mentir.

### 8.2 Ce qui est vérifié par le compilateur

- **FFI-H-02.** Sont vérifiés statiquement, avec diagnostics
  stables : le confinement au module `unsafe module` et aux blocs
  `unsafe:` (TOM-TYPE-021, TOM-TYPE-022, TOM-PARSE-011) ; les types
  admis par contexte (TOM-TYPE-023, TOM-TYPE-030, TOM-TYPE-034) ;
  la matrice mode × type (TOM-TYPE-031) ; la forme des arguments
  `out` (TOM-TYPE-032) ; la conformité des callbacks
  (TOM-TYPE-033) ; la place des exports (TOM-TYPE-034) ; les formes
  syntaxiques nouvelles (TOM-PARSE-013). À l'exécution, seul
  `int_to_byte` ajoute un contrôle (TOM-RUN-012).

### 8.3 Ce qui est obligation documentée du programmeur

- **FFI-H-03.** La violation de chacune des obligations suivantes
  est un comportement indéfini du programme entier (corruption
  mémoire possible), sans diagnostic TOM exigible : ne pas écrire
  par un pointeur d'emprunt lecture ; ne pas conserver ni libérer
  un pointeur prêté après le retour de l'appel (FFI-F-05) ; ne pas
  muter un tableau prêté depuis un callback pendant l'appel qui le
  prête ; utiliser `<nom>_len` pour les `String` prêtées
  (FFI-D-03) ; garantir la plage d'un paramètre C `int` 32 bits
  (FFI-D-05) ; libérer exactement une fois, par `tom_ffi_free`,
  une boîte reçue en `owned`, ou la rendre à TOM ; ne pas invoquer
  un callback après la fin de `main` (FFI-G-03) ni depuis un fil
  étranger sans synchronisation (FFI-G-04) ; garantir la validité
  UTF-8 d'une `String` après écriture en mode `mut` (FFI-F-03) ;
  faire correspondre la structure C réelle à la déclaration
  `extern struct` (pas de champs de bits ni `packed`, FFI-E-12) ;
  respecter la durée de vie des `CString` empruntés (FFI-E-18).

---

## 9. Diagnostics de la 1.3 (récapitulatif)

- **FFI-I-01.** Nouveaux codes alloués (enregistrés dans
  `spec/diagnostics.toml`, jamais réutilisés ensuite) :

  | Code | Objet | Section |
  |---|---|---|
  | TOM-RUN-012 | `int_to_byte` hors de [0, 255] | FFI-C-06 |
  | TOM-TYPE-030 | type non admis : champ d'`extern struct`, signature de callback | FFI-C-02 |
  | TOM-TYPE-031 | mode de propriété incompatible avec le type | FFI-F-08 |
  | TOM-TYPE-032 | argument d'un paramètre `out` non conforme | FFI-F-07 |
  | TOM-TYPE-033 | callback non conforme (captures, signature, forme) | FFI-G-02 |
  | TOM-TYPE-034 | `export` hors module principal ou signature d'export non conforme | FFI-G-07 |
  | TOM-PARSE-013 | forme syntaxique fautive d'une déclaration FFI 1.3 | FFI-I-02 |

- **FFI-I-02.** TOM-PARSE-013 est alloué (et non réutilisé un code
  existant) parce qu'aucun code PARSE existant ne désigne les
  formes nouvelles : TOM-PARSE-008 vise les `enum`/`struct` TOM
  ordinaires, TOM-PARSE-011 la seule ligne `unsafe module`.
  TOM-PARSE-013 couvre : `extern type` sans nom ou avec un corps,
  `extern struct` sans champ ou champ mal formé, `export` non suivi
  de `def`, mode écrit à une place non analysable comme paramètre
  FFI. Toute forme **analysable** mais sémantiquement
  fautive relève des codes TYPE du tableau FFI-I-01, pas de
  TOM-PARSE-013.
- **FFI-I-03.** Codes existants dont le résumé est mis à jour sans
  changement de code ni de régime : TOM-TYPE-021 (étendu aux accès
  aux champs d'`extern struct` et aux fonctions FFI du prélude),
  TOM-TYPE-022 (étendu à `extern type` et `extern struct`),
  TOM-TYPE-023 (liste des types admis portée à l'ensemble 1.3,
  FFI-C-02).

---

## 10. Matrice de parité C11 / LLVM

- **FFI-J-01.** Chaque règle de la présente spécification vaut pour
  les deux backends. En particulier : correspondances du §3
  (types LLVM de FFI-C-10), prototypes dérivés du §4, disposition
  des `extern struct` (FFI-E-12 : struct C déclarée / type struct
  miroir LLVM appuyé sur le layout de la cible), modes (§6 : les
  modes ne changent pas le code émis autrement que par le prototype
  et, pour `owned` sur `extern struct`, la suppression de la
  relâche après l'appel — identique dans les deux backends),
  callbacks (§7.1 : points d'entrée générés dans les deux
  backends), exports, `--header` (en-tête unique, indépendant du
  backend) et `--shared` (FFI-G-11).
- **FFI-J-02.** Critère de conformité : le corpus FFI de
  l'implémentation devra compiler et exécuter chaque programme de
  test avec les deux backends, avec sorties, codes de sortie et
  codes d'erreur identiques — le régime de parité ordinaire
  (OD-078 point 4), étendu aux programmes FFI liés par `--link`.

---

## 11. Limites et horizons

- **FFI-K-01.** Ne font **pas** partie de la 1.3 : l'accès aux
  variables globales C ; les unions C ; les champs de bits et le
  `packed` (FFI-E-12) ; les fonctions C variadiques ; les callbacks
  avec captures (refusés, FFI-G-02) ; la FFI depuis un module sûr ;
  toute plateforme autre que Linux x86-64 (FFI-B-06) ; un type
  entier 32 bits (contourné par FFI-D-05).
- **FFI-K-02.** Horizons nommés, **pas des livrables** de la 1.3 :
  la liaison des tables de finales **Syzygy via Fathom** pour
  SYBIL-TOM (consommatrice attendue des types opaques, des
  `Array[Byte]` prêtés et des callbacks) et le **pont Rust de
  TOM UI** (mission TOM UI & SENTINEL GPX : le moteur Rust/wgpu
  sera appelé depuis TOM par cette FFI ; les types opaques y
  porteront les handles graphiques et les callbacks y porteront
  les événements). Ces horizons justifient des choix de la présente
  spécification (opaques d'abord, callbacks sans captures) sans
  rien y ajouter : aucune règle ci-dessus ne dépend d'eux.


---

## Fichier normatif : grammar.ebnf
```
(* TOM — grammaire du langage (révision 1.3, FFI)                       *)
(* Révision 2026-12-11 (chantier 1.3 « FFI » ; OD-097, spec/ffi.md) :   *)
(* « extern def » étendu (modes de paramètres « mut » / « owned » /      *)
(* « out », types Byte, CString, opaques, extern struct, Array, String,  *)
(* Option[opaque], fn(...) -> ... en paramètre) ; nouvelles productions  *)
(* extern_type_decl (« extern type »), extern_struct_decl                 *)
(* (« extern struct »), export_decl (« export def ») ; la construction *)
(* d'un extern struct est positionnelle, comme celle des struct TOM.   *)
(* mot-clé actif (il était réservé). Le reste est la révision ZÊTA.      *)
(* Révision 2026-12-10 (jalon ZÊTA ; OD-082 à OD-093, spec/zeta.md) :    *)
(* déclarations « zeta » et « chain », clauses « context » et « effects » *)
(* en tête de corps de zêta, référence « zeta nom », opérateurs de        *)
(* composition « >> » et « >>? » (niveau 25), forme d'exécution « run »   *)
(* à arguments nommés d'injection. Le reste est la révision 0.6.          *)
(* Révision 2026-12-09 (jalon 0.6, spécification ; OD-076 à OD-079) :    *)
(* en-tête « unsafe module », déclarations « extern def », blocs          *)
(* « unsafe: » (FFI C, DR-08 partie B). Le reste est la révision 0.5.      *)
(* Révision 2026-12-09 (jalon 0.5, spécification ; DR-07, DR-02 partie 2, *)
(* DR-13 part 0.5, OD-068 à OD-073). Ajouts : import en tête de fichier,  *)
(* déclarations trait et impl, lambdas (x => expression), types fonction *)
(* fn(...) -> ..., types qualifiés module.Type, bornes de paramètres de  *)
(* type [T: Trait]. Le reste est la révision 0.4 (contrats).              *)
(* Décisions appliquées : OD-016 def ; OD-025 NEWLINE ; OD-026 seules    *)
(* des déclarations au niveau fichier ; OD-027 pas de def imbriquée ;    *)
(* OD-028 pas de bloc vide ; OD-029 cible = identifiant (étendue en 0.3  *)
(* aux cibles membre et indexée) ; OD-031 pas de ~ ; OD-033 appel        *)
(* générique f[T](...) ; OD-034 littéral de tableau [1, 2, 3] ;           *)
(* OD-036 let mut ; OD-064 match ; DR-02 enum/struct et match étendu ;   *)
(* DR-06 Array[T], indexation, for sur tableau ; OD-007 génériques        *)
(* utilisateur par monomorphisation, crochets après le nom.               *)
(* NEWLINE, INDENT, DEDENT et EOF sont émis par le lexer.                *)

(* ===== Syntaxe ===== *)

program          = { NEWLINE } [ unsafe_module ] { import_decl }
                   { top_decl { NEWLINE } } EOF ;
top_decl         = function_decl | type_decl | trait_decl | impl_decl
                 | extern_decl | extern_type_decl | extern_struct_decl
                 | export_decl | zeta_decl | chain_decl ;

(* Zêtas (jalon ZÊTA, spec/zeta.md) : une déclaration « zeta » a la
   forme d'une fonction (paramètres, retour, contrats) mais ne se
   définit ni « pure » ni générique en v1 (paramètres de type :
   TOM-TYPE-028). Son corps peut ouvrir par des clauses « context »
   et « effects » en plus des clauses de contrat (zeta_clause) ;
   toute clause « context »/« effects » ailleurs, ou après une
   instruction, est TOM-PARSE-012. *)
zeta_decl        = [ "pub" ] "zeta" identifier
                   "(" [ parameters ] ")"
                   [ "->" type_expr ] ":" block ;
zeta_clause      = context_clause | effects_clause ;
context_clause   = "context" context_resource { "," context_resource } ;
context_resource = identifier ":" type_expr ;
effects_clause   = "effects" identifier { "," identifier } ;
(* Déclaration de chaîne (OD-089) : nomme une composition au niveau
   fichier ; le membre droit doit être de type Zeta (TOM-TYPE-028
   sinon). Elle n'exécute rien. *)
chain_decl       = [ "pub" ] "chain" identifier "=" expression NEWLINE ;

(* Module non sûr (OD-079, DR-08 partie B) : la ligne « unsafe module »
   n'est admise qu'en première ligne significative du fichier
   (commentaires et lignes vides peuvent la précéder), avant les
   imports ; ailleurs, ou en double : TOM-PARSE-011. Seul un module
   déclaré non sûr peut contenir des déclarations extern et des blocs
   unsafe: (TOM-TYPE-022 sinon). *)
unsafe_module    = "unsafe" "module" NEWLINE ;

(* Déclaration externe (OD-079 ; étendue en 1.3, OD-097, spec/ffi.md) :
   forme signature, sans corps ni « : » final, comme les signatures de
   trait. Le symbole C appelé est le nom TOM. Types admis en 0.6 :
   Int, UInt, Float, Bool, Unit ; en 1.3 : en outre Byte, CString,
   types opaques, extern struct, Array[T] et String en paramètre,
   Option[opaque], et fn(...) -> ... en paramètre (callback) —
   TOM-TYPE-023 sinon (liste normative : spec/ffi.md §3.1). Les
   paramètres peuvent porter un mode de propriété (ffi_parameter).
   Les fonctions extern sont impures. *)
extern_decl      = [ "pub" ] "extern" "def" identifier
                   "(" [ ffi_parameters ] ")" [ "->" type_expr ] NEWLINE ;
(* Paramètres d'une déclaration « extern » ou « export » (OD-097,
   spec/ffi.md §6) : le mode est un préfixe contextuel — « mut » est
   le mot-clé existant, « owned » et « out » sont des identifiants
   reconnus comme modes à cette seule place (partout ailleurs, ce
   sont des identifiants ordinaires). Un mode sur un type
   incompatible : TOM-TYPE-031 ; un mode écrit à une place non
   analysable comme paramètre FFI : TOM-PARSE-013. *)
ffi_parameters   = ffi_parameter { "," ffi_parameter } ;
ffi_parameter    = [ "mut" | "owned" | "out" ] parameter ;

(* Type opaque (OD-097, spec/ffi.md §5.1) : déclaration d'une ligne,
   sans corps ; la valeur est un pointeur C opaque. Module
   « unsafe module » seulement (TOM-TYPE-022 sinon) ; forme mal
   formée : TOM-PARSE-013. *)
extern_type_decl = [ "pub" ] "extern" "type" identifier NEWLINE ;

(* Structure extern (OD-097, spec/ffi.md §5.2) : champs indentés
   « nom: Type » (production field_decl, partagée avec struct) ; au
   moins un champ (sinon TOM-PARSE-013). Types de champs admis :
   Int, UInt, Float, Bool, Byte, type opaque, extern struct
   (TOM-TYPE-030 sinon). Module « unsafe module » seulement
   (TOM-TYPE-022 sinon). *)
extern_struct_decl
                 = [ "pub" ] "extern" "struct" identifier ":"
                   NEWLINE INDENT field_decl { field_decl } DEDENT ;

(* Export (OD-097, spec/ffi.md §7.2) : une « def » ordinaire (corps,
   contrats admis) dont la signature suit les règles FFI des
   déclarations extern (ffi_parameters, prototypes dérivés) ; le
   programme produit expose le symbole C du nom exact. « export »
   devient un mot-clé actif en 1.3 (il était réservé : TOM-PARSE-004
   avant la 1.3). Module principal du programme seulement, et
   signature conforme : TOM-TYPE-034 sinon. *)
export_decl      = "export" "def" identifier
                   "(" [ ffi_parameters ] ")"
                   [ "->" type_expr ] ":" block ;

(* Imports (DR-07, OD-070) : en tête de fichier, avant toute autre
   déclaration ; un import après une déclaration est TOM-PARSE-010.
   « import a.b.c » charge a/b/c.tom relatif au fichier important ;
   « import std.nom » charge un module embarqué de la stdlib.
   L'alias local est le dernier segment (« c »). *)
import_decl      = "import" identifier { "." identifier } NEWLINE ;

(* Traits (DR-02 partie 2, OD-072) : un trait déclare des signatures
   sans corps ; « Self » désigne le type receveur dans les signatures
   et les implémentations. *)
trait_decl       = [ "pub" ] "trait" identifier ":"
                   NEWLINE INDENT trait_method { trait_method } DEDENT ;
trait_method     = [ "pure" ] "def" identifier [ type_params ]
                   "(" [ parameters ] ")" [ "->" type_expr ] NEWLINE ;
(* Implémentations : les paramètres de type de l'implémentation se
   déclarent entre crochets après « impl ». Le nom du trait peut être
   qualifié (module.Trait). *)
impl_decl        = [ "pub" ] "impl" [ type_params ] [ identifier "." ]
                   identifier "for" type_expr ":"
                   NEWLINE INDENT function_decl { function_decl } DEDENT ;

(* Déclarations de types (DR-02). Un type générique déclare ses paramètres
   entre crochets après le nom : struct Pile[T]: — OD-007. Les paramètres
   de type sont des identifiants capitalisés (vérifié en passe 3/4, pas
   par la grammaire) ; aucune borne en 0.3 (traits en 0.5). *)
type_decl        = enum_decl | struct_decl ;
enum_decl        = [ "pub" ] "enum" identifier [ type_params ] ":"
                   NEWLINE INDENT variant_decl { variant_decl } DEDENT ;
(* Au moins un variant ; un enum sans variant est TOM-PARSE-008. *)
variant_decl     = identifier [ "(" [ type_expr { "," type_expr } ] ")" ] NEWLINE ;
struct_decl      = [ "pub" ] "struct" identifier [ type_params ] ":"
                   NEWLINE INDENT field_decl { field_decl } DEDENT ;
(* Au moins un champ ; un struct sans champ est TOM-PARSE-008. *)
field_decl       = identifier ":" type_expr NEWLINE ;

(* Paramètres de type, avec borne de trait facultative (OD-072) :
   « [T: Affichable] » ; la borne est un nom de trait, éventuellement
   qualifié. Sans borne en 0.3 ; les bornes arrivent avec les traits. *)
type_params      = "[" type_param { "," type_param } "]" ;
type_param       = identifier [ ":" [ identifier "." ] identifier ] ;

function_decl    = [ "pub" ] [ "pure" ] "def" identifier [ type_params ]
                   "(" [ parameters ] ")"
                   [ "->" type_expr ] ":" block ;
(* Les clauses de contrat (requires/ensures) se placent en tête du
   `block` du corps, voir `contract_clause` ci-dessous ; elles ne
   modifient pas la ligne de signature. *)
parameters       = parameter { "," parameter } ;
parameter        = identifier ":" type_expr ;
(* Un nom de type suivi de crochets : Array[Int], Option[T], Pile[Int].
   Un paramètre de type (T) s'écrit comme un nom de type simple ; le
   resolver le rattache au paramètre de type de la déclaration englobante,
   sinon c'est un nom inconnu (TOM-NAME-001).
   En 0.5 : un type peut être qualifié par son module (temps.Instant —
   voir import_decl) et un type fonction s'écrit fn(P, ...) -> R
   (OD-071) ; « Self » est un type spécial des signatures de trait et
   des implémentations (OD-072). *)
(* En 1.3 (OD-097) : « Byte » et « CString » sont des noms de types
   du prélude FFI, reconnus en passe 3/4 comme Int ou String — ce
   sont des identifiants capitalisés ordinaires pour la grammaire,
   pas des mots-clés. Les types opaques et les extern struct se
   notent par leur nom déclaré, comme les types utilisateur. *)
type_expr        = [ identifier "." ] identifier [ "[" type_expr { "," type_expr } "]" ]
                 | "fn" "(" [ type_expr { "," type_expr } ] ")" "->" type_expr ;

block            = NEWLINE INDENT statement { statement } DEDENT ;
(* Contrats (DR-08, OD-012, OD-056 ; spec/contracts.toml) : une clause
   est une instruction qui ne peut apparaître qu'en tête du bloc du
   corps d'une fonction, avant toute autre instruction ; zéro, une ou
   plusieurs clauses de chaque sorte, dans n'importe quel ordre. Une
   clause après une instruction, ou hors d'un corps de fonction
   (bloc if/while/for, bras de match, niveau fichier), est
   TOM-PARSE-009. `result` n'est lié que dans les clauses `ensures`
   (TOM-TYPE-017 dans `requires`) ; `?` est interdit dans une clause
   (TOM-TYPE-018) ; une clause doit être Bool (TOM-TYPE-016). *)
contract_clause  = ( "requires" | "ensures" ) expression ;

statement        = simple_statement NEWLINE
                 | if_stmt | while_stmt | for_stmt | match_stmt
                 | unsafe_stmt ;

(* Bloc non sûr (OD-079) : les appels aux fonctions extern ne sont
   admis qu'à l'intérieur d'un bloc unsafe: (TOM-TYPE-021 sinon), et
   seulement dans un module déclaré « unsafe module » (TOM-TYPE-022
   sinon). Après typage, le bloc est transparent. *)
unsafe_stmt      = "unsafe" ":" block ;
simple_statement = let_stmt | assign_stmt | return_stmt | break_stmt
                 | continue_stmt | contract_clause | zeta_clause | expression ;
break_stmt       = "break" ;
continue_stmt    = "continue" ;

let_stmt         = "let" [ "mut" ] identifier [ ":" type_expr ] "=" expression ;
(* Cibles d'affectation en 0.3 : identifiant, accès membre (p.x) ou
   indexation (a[i]), éventuellement chaînés (a[i].x, p.f[0]) ; jamais
   un appel, jamais « ? ». L'affectation composée (+=, -=, *=, /=, %=)
   est admise sur ces trois formes ; la base et l'indice sont évalués
   une seule fois, de gauche à droite (OD-048). « %= » est introduit en
   0.3 avec les cibles indexées (OD-029 restait ouvert sur ce point). *)
assign_stmt      = assign_target assign_operator expression ;
assign_target    = postfix_target ;
postfix_target   = identifier { member_suffix | index_suffix } ;
assign_operator  = "=" | "+=" | "-=" | "*=" | "/=" | "%=" ;
return_stmt      = "return" [ expression ] ;

if_stmt          = "if" expression ":" block
                   { "elif" expression ":" block }
                   [ "else" ":" block ] ;
while_stmt       = "while" expression ":" block ;
(* for (DR-06) : accepté en 0.3 quand l'expression est un Array[T] ;
   la variable est une liaison immuable, limitée au corps de la boucle
   (OD-044). Sur tout autre type : TOM-TYPE-001. *)
for_stmt         = "for" identifier "in" expression ":" block ;

(* match étendu (DR-02, OD-064) : motifs variant, struct, imbriqués,
   littéraux et joker. Un motif est une expression de motif, pas une
   expression ordinaire : les identifiants minuscules lient, les
   identifiants capitalisés désignent un variant sans charge (ou, avec
   parenthèses, un variant / un struct avec charges). *)
match_stmt       = "match" expression ":" NEWLINE INDENT match_arm { match_arm } DEDENT ;
match_arm        = pattern ":" block ;
pattern          = wildcard_pattern | literal_pattern | binding_pattern
                 | ctor_pattern ;
wildcard_pattern = "_" ;
literal_pattern  = integer_literal | float_literal | string_literal
                 | "true" | "false" ;
binding_pattern  = identifier ;
(* V(x, y) : V est un variant avec charges ou un nom de struct (motif
   struct positionnel, une sous-motif par champ, dans l'ordre) ; V nu
   (sans parenthèses) : variant sans charge. Un identifiant minuscule
   suivi de parenthèses est un motif invalide (TOM-TYPE-012). *)
ctor_pattern     = identifier [ "(" [ pattern { "," pattern } ] ")" ] ;

expression       = logical_or ;
logical_or       = logical_and { "or" logical_and } ;
logical_and      = composition { "and" composition } ;
(* Composition ZÊTA (OD-085) : niveau 25, associativité gauche ;
   « >> » exige sortie == entrée, « >>? » exige une sortie
   Option/Result (TOM-TYPE-025 sinon) — voir spec/zeta.md §4. *)
composition      = comparison { ( ">>" | ">>?" ) comparison } ;
(* comparaisons non associatives (OD-030). *)
comparison       = additive [ compare_operator additive ] ;
compare_operator = "==" | "!=" | "<" | "<=" | ">" | ">=" ;
additive         = multiplicative { ( "+" | "-" ) multiplicative } ;
multiplicative   = unary { ( "*" | "/" | "%" ) unary } ;
(* + unaire : analysé, refusé au typage (OD-031). *)
unary            = ( "not" | "-" | "+" ) unary | postfix ;
(* . [] : accès membre et indexation acceptés en 0.3 (DR-02, DR-06) ;
   ? : OD-065. *)
postfix          = primary { call_suffix | member_suffix | index_suffix | "?" } ;
(* Appel générique (OD-033, OD-007) : les arguments de type, entre
   crochets, précèdent immédiatement la parenthèse d'appel et ne sont
   admis que directement après l'identifiant appelé : f[T](x),
   array_new[Int](). Un appel à une fonction générique sans crochets
   est rejeté (TOM-TYPE-014). Ambiguïté avec l'indexation : « a[i] »
   reste une indexation ; « f[T](...) » est un appel générique quand le
   contenu des crochets s'analyse comme une liste de type_expr et que
   la parenthèse d'appel suit immédiatement le « ] ». Le parser tranche
   par anticipation (lookahead) sur le segment entre crochets, sans
   modifier l'AST après coup. Le callee admis est un identifiant simple
   ou, depuis la 0.5 (DR-07), un nom qualifié « alias.fonction » :
   collections.fold[Int, Int](a, init, f), text.vers_chaine[Point](x)
   (les arguments de type sont alors dans list3 du nœud CALL, dont a
   est le nœud MEMBER). Un appel générique sur toute autre expression
   (parenthésée, indexée, résultat d'appel…) est refusé
   (TOM-PARSE-001).
   Les constructeurs de types génériques admettent la même forme :
   Pile[Int](x) ; sans crochets : TOM-TYPE-014, même quand le type
   attendu est connu (amendement 2026-12-09, ratifié par l'humain,
   OD-007). Exceptions : variant nu d'un enum générique et motif de
   match (aucune syntaxe d'appel), type déduit du contexte. *)
call_suffix      = [ "[" type_expr { "," type_expr } "]" ] "(" [ arguments ] ")" ;
arguments        = expression { "," expression } ;
(* Forme d'exécution ZÊTA (OD-083, spec/zeta.md §5) : quand l'appelé
   est l'identifiant « run », les arguments qui suivent l'entrée
   peuvent être des injections nommées « nom = expression », une par
   ressource du contexte fusionné (TOM-TYPE-027 sinon). Cette forme
   n'est admise que pour « run » ; partout ailleurs, « nom = » dans
   un appel est TOM-PARSE-001. *)
run_arguments    = expression "," expression
                   { "," identifier "=" expression } ;
member_suffix    = "." identifier ;
index_suffix     = "[" expression "]" ;
primary          = identifier | integer_literal | float_literal | string_literal
                 | "true" | "false" | "(" expression ")" | array_literal
                 | lambda | zeta_ref ;
(* Construction d'un extern struct (OD-097, spec/ffi.md FFI-E-11) :
   forme positionnelle ordinaire, identique à celle des struct TOM —
   « Nom() » alloue une boîte zéro, « Nom(v1, ..., vn) » fournit tous
   les champs dans l'ordre de déclaration. TOM n'a aucun littéral à
   accolades et la FFI n'en introduit pas. Nombre d'arguments ou type
   d'un champ fautif : régime ordinaire des constructions de struct. *)
(* Référence de zêta (spec/zeta.md §3) : désigne la déclaration sans
   l'exécuter ; le nom peut être qualifié par un alias d'import.
   Un nom qui ne désigne pas une zêta est TOM-NAME-012. *)
zeta_ref         = "zeta" [ identifier "." ] identifier ;
(* Lambdas (DR-13, OD-071) : le corps est une expression unique ; les
   paramètres peuvent être annotés ; sans annotation, leurs types sont
   inférés du type fonction attendu par le contexte, sinon
   TOM-TYPE-020. Une parenthèse ouvrante suivie de paramètres puis de
   « => » est une lambda ; sinon, c'est une expression parenthésée —
   le parser tranche par anticipation jusqu'à la parenthèse fermante. *)
lambda           = identifier "=>" expression
                 | "(" [ lambda_param { "," lambda_param } ] ")" "=>" expression ;
lambda_param     = identifier [ ":" type_expr ] ;
(* Littéral de tableau (OD-034, DR-06) : éléments de même type ;
   « [] » vide exige un type attendu par le contexte, sinon
   TOM-TYPE-009. Un « [ » en tête d'expression est un littéral ; après
   une expression, c'est une indexation (index_suffix). *)
array_literal    = "[" [ expression { "," expression } ] "]" ;

(* Implémentation : assign_stmt et expression commencent tous deux par *)
(* un identifiant ; le parser lit l'expression puis regarde si le token *)
(* suivant est un assign_operator. Pour une cible membre/indexée, le    *)
(* parser ne retient comme assign_stmt que les postfixes sans appel et  *)
(* sans « ? » ; tout autre postfix suivi d'un assign_operator est       *)
(* TOM-PARSE-002.                                                       *)

(* ===== Lexique ===== *)

(* Identifiants ASCII en 0.1 (OD-024), hors mots de keywords.txt. *)
identifier       = id_start { id_continue } ;
id_start         = letter | "_" ;
id_continue      = letter | digit | "_" ;
letter           = "A".."Z" | "a".."z" ;
digit            = "0".."9" ;

(* OD-020 : préfixes 0x/0b ratifiés en 0.2 (DR-05) ; 0o toujours refusé ;
   pas de suffixe ; zéros en tête des décimaux : ouvert. *)
integer_literal  = digit { [ "_" ] digit }
                 | "0x" hex_digit { [ "_" ] hex_digit }
                 | "0b" binary_digit { [ "_" ] binary_digit } ;
hex_digit        = digit | "a".."f" | "A".."F" ;
binary_digit     = "0" | "1" ;
(* OD-021 : exposant ratifié en 0.2 (DR-12) ; il exige une partie
   fractionnaire, donc « 1.0e-9 » est accepté mais « 1e3 » est rejeté ;
   « _ » est admis entre deux chiffres de l'exposant. *)
float_literal    = digit { [ "_" ] digit } "." digit { [ "_" ] digit }
                   [ exponent ] ;
exponent         = ( "e" | "E" ) [ "+" | "-" ] digit { [ "_" ] digit } ;
(* Une seule ligne, pas d'interpolation (OD-022). *)
string_literal   = '"' { string_char | escape } '"' ;
(* Tout autre échappement : TOM-LEX-005. *)
escape           = "\\" ( "\\" | '"' | "n" | "r" | "t" ) ;
string_char      = ? tout scalaire Unicode sauf '"', '\', LF, CR et contrôles ? ;

(* ## et ### sont de simples commentaires (OD-019). *)
comment          = "#" { ? tout caractère sauf fin de ligne ? } ;

(* « => » (lambdas, OD-071) est un seul jeton du lexer, distinct de
   « = » suivi de « > » : dans « x => e », le lexer émet FATARROW ;
   « a = > b » n'est pas une lambda (le « = » d'affectation termine
   l'instruction simple avant le « > » de comparaison). *)

(* ===== Mise en page (OD-018, OD-023, OD-024) ===== *)
(* - Fichier UTF-8 ; BOM initial ignoré ; CRLF et LF normalisés en LF ;  *)
(*   CR isolé et contrôles (hors TAB, LF, CR) : TOM-LEX-007.             *)
(* - Ligne vide, d'espaces ou de commentaire seul : n'affecte pas la     *)
(*   pile et n'émet pas de NEWLINE.                                      *)
(* - Indentation : espaces uniquement, largeur multiple de 4, un seul    *)
(*   niveau à la fois, retour à une largeur déjà empilée ; sinon         *)
(*   TOM-LEX-002. Tabulation dans l'indentation : TOM-LEX-002.           *)
(* - Entre ( ) et [ ], fins de ligne et indentation sont ignorées.       *)
(* - Pas de continuation par "\".                                        *)
(* - À EOF : NEWLINE implicite si absent, puis les DEDENT, puis EOF.     *)
(* - Espaces de fin de ligne ignorés.                                    *)
(* - Les déclarations de variants et de champs suivent la même règle :  *)
(*   un niveau d'indentation sous la ligne « enum …: » / « struct …: ».  *)

```


---

## Fichier normatif : keywords.txt
```
# TOM 0.6 — mots-clés (OD-017, ratifié le 2026-12-09 ; match actif : OD-064 ;
# enum/struct actifs : DR-02, OD-007 ratifié le 2026-12-09 ; for actif : DR-06 ;
# requires/ensures actifs : DR-08, OD-012, OD-056 ratifié le 2026-12-09,
# spécifiés au jalon 0.4 — voir spec/contracts.toml ; require/ensure restent
# réservés, le pluriel seul est le mot-clé ;
# import/trait/impl/fn/Self actifs : DR-07, DR-02 partie 2, DR-13 — OD-070,
# OD-071, OD-072, spécifiés au jalon 0.5 ;
# unsafe/extern actifs : OD-079, spécifiés au jalon 0.6 — « module » reste
# réservé seul, il n'est reconnu que dans la ligne « unsafe module » ;
# export actif : OD-097, chantier 1.3 niveau C (spec/ffi.md §7.2) —
# il était réservé avant la 1.3 ;
# zeta/context/effects/chain actifs : OD-084, spécifiés au jalon ZÊTA —
# voir spec/zeta.md)
# Tous sont réservés : ils ne peuvent pas servir d'identifiants.
# Format : un mot par ligne, puis le statut.
# Statuts (DR-12, OD-059) : active (mot-clé du langage), parsed-only
# (analysé mais rejeté par une passe ultérieure), reserved (mot réservé
# pour une version future, diagnostic TOM-PARSE-004).

# --- Actifs dans le sous-ensemble 0.3
def        active
pub        active
pure       active
let        active
mut        active
return     active
if         active
elif       active
else       active
while      active
break      active
continue   active
for        active
in         active
and        active
or         active
not        active
true       active
false      active
match      active
enum       active
struct     active
requires   active
ensures    active
import     active
trait      active
impl       active
fn         active
Self       active
unsafe     active
extern     active
export     active
zeta       active
context    active
effects    active
chain      active

# --- Analysés mais rejetés par une passe ultérieure
# (aucun en 0.3 : for est accepté sur les tableaux depuis DR-06.)

# --- Réservés pour une version future (diagnostic TOM-PARSE-004)
function   reserved
type       reserved
class      reserved
interface  reserved
module     reserved
const      reserved
case       reserved
do         reserved
try        reserved
catch      reserved
finally    reserved
throw      reserved
is         reserved
as         reserved
extends    reserved
override   reserved
final      reserved
abstract   reserved
sealed     reserved
private    reserved
public     reserved
protected  reserved
require    reserved
ensure     reserved
self       reserved

```


---

## Fichier normatif : operators.toml
```toml
version = "0.1.0"
revision = "2026-12-09"
status = "ratified"            # OD-003 ratifié le 2026-12-09 pour le sous-ensemble 0.1
notes = "~ retiré (OD-031) ; + unaire analysé mais rejeté au typage ; comparaisons non associatives (OD-030) ; not plus prioritaire que == (OD-032)"

[[precedence]]
level = 10
associativity = "left"
operators = ["or"]
short_circuit = true          # proposé, OD-048

[[precedence]]
level = 20
associativity = "left"
operators = ["and"]
short_circuit = true          # proposé, OD-048

[[precedence]]
level = 25
associativity = "left"
operators = [">>", ">>?"]
notes = "Composition ZÊTA (OD-085, jalon ZÊTA) : jetons uniques du lexer, plus long préfixe avant > et >= ; jamais au niveau 30 (non associatif)"

[[precedence]]
level = 30
associativity = "non_associative"
operators = ["==", "!=", "<", "<=", ">", ">="]
chain_diagnostic = "TOM-PARSE-003"

[[precedence]]
level = 40
associativity = "left"
operators = ["+", "-"]

[[precedence]]
level = 50
associativity = "left"
operators = ["*", "/", "%"]

[[precedence]]
level = 60
associativity = "right"
operators = ["not", "unary+", "unary-"]

[[precedence]]
level = 70
associativity = "left"
operators = [".", "[]", "()", "?"]

# Instructions, hors table d'expressions : "=", "+=", "-=", "*=", "/=" (cible = identifiant, OD-029)

```


---

## Fichier normatif : stdlib-api.toml
```toml
version = "1.4.0"
revision = "2026-12-09"
status = "catalogue-proposed"
# 0.6 : [functional_ops_0_6] (opérations fonctionnelles du prélude, DR-13).
# 0.5 : [prelude_0_5] (primitives runtime du jalon 0.5) et [stdlib_0_5]
# (modules écrits en TOM, stdlib/).
# Signatures DOCUMENTAIRES en 0.1, analysables en 0.3 : la notation
# f[T](...) est analysable depuis OD-007/OD-033 (appel générique).
# Aucun import en 0.3 ; prélude ratifié (OD-058, OD-066) : voir la section prelude_0_1,
# étendue par prelude_0_3 (DR-06).
# Types référencés mais non spécifiés : voir types.toml [declared_only] (OD-042).
# Écarts avec TOM_02 non encore justifiés : bit_*, popcount, trailing_zeros (OD-004).
# Omissions justifiées : map_get, map_insert (modèle d'alias, OD-005).
# E/S : la pureté n'est pas vérifiée en 0.1 (OD-041) ; vérifiée sur option en 0.2 (DR-01).

[prelude_0_3]
status = "ratified"             # DR-06, OD-007 ; 0.3
note = "Ajouts du prélude 0.3, disponibles sans import. Fonctions génériques : l'appel exige les crochets avec le bon nombre d'arguments de type (TOM-TYPE-014 sinon). Toutes les trois sont pures (DR-01)."
apis = ["array_new[T]() -> Array[T]", "array_len[T](Array[T]) -> Int", "array_push[T](Array[T], T) -> Array[T]"]
semantics = [
  "array_new[T]() : tableau vide (longueur 0)",
  "array_len[T](a) : nombre d'éléments, de type Int (divergence documentaire consignée sous [[module]] collections : l'ancien texte documentaire donnait UInt)",
  "array_push[T](a, x) : rend un NOUVEAU tableau égal à a suivi de x ; a n'est pas modifié (sémantique de valeur, usage a = array_push(a, x))",
  "l'indexation a[i] (i: Int) remplace array_get : lecture directe, hors bornes (i < 0 ou i >= longueur) : TOM-RUN-008, code 101",
]

[prelude_0_1]
status = "ratified"             # OD-058, étendu par OD-066 et OD-067 ; DR-03 en 0.2
note = "Fonctions disponibles sans import. Pas de surcharge. Un Result ignoré produit TOM-TYPE-007."
apis = ["to_string(Int) -> String", "assert(Bool, String) -> Unit", "stdout_write(String) -> Result[Unit, IoError]", "abs(Int) -> Int", "sqrt(Float) -> Float", "sin(Float) -> Float", "cos(Float) -> Float", "log(Float) -> Float", "pow(Float, Float) -> Float", "stdin_read_line() -> Result[String, IoError]", "parse_int(String) -> Result[Int, ParseError]", "arg_count() -> Int", "arg(Int) -> Option[String]", "random_int(Int, Int) -> Int", "min(Int, Int) -> Int", "max(Int, Int) -> Int", "int_to_float(Int) -> Float", "float_to_int(Float) -> Int", "int_to_uint(Int) -> UInt", "uint_to_int(UInt) -> Int", "int_to_byte(Int) -> Byte", "byte_to_int(Byte) -> Int", "float_to_string(Float) -> String", "uint_to_string(UInt) -> String", "bool_to_string(Bool) -> String", "concat(String, String) -> String", "byte_len(String) -> Int", "parse_float(String) -> Result[Float, ParseError]", "bit_and(UInt, UInt) -> UInt", "bit_or(UInt, UInt) -> UInt", "bit_xor(UInt, UInt) -> UInt", "bit_not(UInt) -> UInt", "shl(UInt, UInt) -> UInt", "shr(UInt, UInt) -> UInt"]
semantics = [
  "assert faux : TOM-RUN-003, message affiché",
  "abs(INT_MIN) : TOM-RUN-001",
  "sqrt, log, pow : IEEE-754 (NaN, inf)",
  "stdout_write : écriture sans fin de ligne ajoutée ; sortie vidée à la fin du programme",
  "stdin_read_line : vide d'abord la sortie standard ; lit une ligne sans sa fin (LF ou CRLF) ; fin de fichier sans caractère lu, erreur de lecture ou ligne non UTF-8 : Err",
  "parse_int : accepte [+-]?[0-9]+ entouré d'espaces ou tabulations éventuels ; hors plage de Int ou autre texte : Err",
  "arg_count / arg : arguments du programme, nom de l'exécutable exclu ; arg(i) rend None si i < 0 ou i >= arg_count()",
  "random_int(a, b) : entier uniforme dans [a, b] ; a > b : TOM-RUN-006 ; graine : horloge, ou variable TOM_SEED (OD-067)",
  "int_to_float : conversion exacte ou arrondie au plus proche (IEEE-754), jamais d'erreur",
  "float_to_int : troncature vers zéro ; NaN, infini ou valeur hors de Int : TOM-RUN-009",
  "int_to_uint : valeur négative : TOM-RUN-009",
  "uint_to_int : valeur supérieure à INT64_MAX : TOM-RUN-009",
  "float_to_string : plus courte représentation décimale qui relit la même valeur (strtod) ; NaN rend « nan », +inf « inf », -inf « -inf »",
  "uint_to_string : écriture décimale sans signe",
  "bool_to_string : « true » ou « false »",
  "int_to_byte (1.3, OD-097, FFI-C-06) : conversion vérifiée ; argument hors de [0, 255] : TOM-RUN-012 ; byte_to_int : totale (extension zéro)",
  "concat : concaténation des deux chaînes, dans l'ordre",
  "byte_len : nombre d'octets UTF-8 de la chaîne, pas de caractères",
  "parse_float : accepte [espaces][+-]?chiffres[.chiffres][(e|E)[+-]?chiffres][espaces] ; « .5 », « 5. », « nan », « inf » et l'hexadécimal sont rejetés ; débordement vers l'infini : Err (hors plage) ; le dépassement inférieur rend 0.0 (avec le signe)",
  "pureté (DR-01, 0.2) : impures — stdout_write, stdin_read_line, random_int ; toutes les autres fonctions du prélude sont pures, y compris arg, arg_count et assert (ni E/S ni hasard) ; une fonction pure ne peut appeler qu'une fonction pure (TOM-TYPE-013) ; une « pure def main » est admise (elle ne peut rien afficher)",
  "bit_and, bit_or, bit_xor, bit_not : opérations bit à bit sur UInt (DR-05) ; bit_not(0) vaut UInt max",
  "shl, shr : décalage de UInt ; décalage supérieur ou égal à 64 : TOM-RUN-010",
]
implementation_points_to_confirm = ["espaces autour du nombre acceptés par parse_int", "ligne non UTF-8 traitée comme une erreur de lecture", "générateur : splitmix64 + tirage sans biais par rejet"]

[[module]]
name = "core"
apis = ["to_string(Int) -> String", "assert(Bool, String) -> Unit"]
[[module]]
name = "collections"
apis = ["array_new[T]() -> Array[T]", "array_len[T](Array[T]) -> Int", "array_push[T](Array[T], T) -> Array[T]", "map_new[K,V]() -> Map[K,V]"]
# Divergence documentaire (0.3) : le texte documentaire antérieur donnait
# array_len[T](Array[T]) -> UInt et un array_get[T](Array[T], UInt) -> Option[T].
# En 0.3, array_len rend Int — cohérent avec les indices Int de DR-06
# (OD-047 : l'indice est un Int) — et array_get est RETIRÉ au profit de la
# syntaxe a[i] (lecture directe, hors bornes = TOM-RUN-008, pas Option).
# array_push rend un NOUVEAU tableau (sémantique de valeur) ; usage :
# a = array_push(a, x). Les trois fonctions sont génériques : l'appel
# exige les crochets (OD-007), ex. array_new[Int](), array_len[Int](a).
[[module]]
name = "text"
apis = ["parse_int(String) -> Result[Int, ParseError]", "parse_float(String) -> Result[Float, ParseError]"]
[[module]]
name = "io"
apis = ["read_file(String) -> Result[Array[UInt], IoError]", "write_file(String, Array[UInt]) -> Result[Unit, IoError]", "stdout_write(String) -> Result[Unit, IoError]"]
[[module]]
name = "math"
apis = ["abs(Int) -> Int", "sqrt(Float) -> Float", "sin(Float) -> Float", "cos(Float) -> Float", "log(Float) -> Float", "pow(Float, Float) -> Float"]
[[module]]
name = "time"
apis = ["monotonic_now() -> Instant", "elapsed(Instant) -> Duration"]
[[module]]
name = "process"
apis = []
[[module]]
name = "sync"
apis = []
[[module]]
name = "net"
apis = []
[[module]]
name = "crypto"
apis = []

[prelude_0_5]
status = "decided-2026-12-09"   # jalon 0.5 : couche runtime minimale des modules std.*
note = "Primitives ajoutées en 0.5, disponibles sans import (prélude). Elles forment la couche runtime minimale sur laquelle les modules std.* écrits en TOM s'appuient (fichiers, octets des chaînes, horloge monotone). Pas de surcharge."
apis = ["read_file(String) -> Result[Array[UInt], IoError]", "write_file(String, Array[UInt]) -> Result[Unit, IoError]", "read_file_text(String) -> Result[String, IoError]", "write_file_text(String, String) -> Result[Unit, IoError]", "string_bytes(String) -> Array[UInt]", "string_from_bytes(Array[UInt]) -> Result[String, ParseError]", "byte_at(String, Int) -> Int", "monotonic_ns() -> Int"]
semantics = [
  "read_file : contenu complet du fichier en octets ; fichier absent, illisible ou erreur de lecture : Err(IoError)",
  "write_file : écrit (crée ou tronque) le fichier avec les octets donnés ; chaque octet est la valeur modulo 256 de l'élément UInt ; erreur d'ouverture ou d'écriture : Err(IoError) ; succès : Ok(unit)",
  "read_file_text : comme read_file, avec validation UTF-8 du contenu ; contenu non UTF-8 : Err(IoError)",
  "write_file_text : écrit la chaîne telle quelle (UTF-8) ; erreur : Err(IoError)",
  "string_bytes : les octets UTF-8 de la chaîne, dans l'ordre",
  "string_from_bytes : la chaîne formée par les octets (chaque élément modulo 256) ; octets non UTF-8 : Err(ParseError)",
  "byte_at(s, i) : l'octet d'indice i (0 = premier), valeur de 0 à 255 ; i hors de [0, byte_len(s)) : TOM-RUN-008, comme un indice de tableau",
  "monotonic_ns : horloge monotone en nanosecondes (origine arbitraire, jamais décroissante dans un même processus) ; destinée aux mesures de durée, pas à l'heure civile",
  "pureté (DR-01) : impures — read_file, write_file, read_file_text, write_file_text, monotonic_ns ; pures — string_bytes, string_from_bytes, byte_at",
]

[functional_ops_0_6]
status = "decided-2026-12-09"   # DR-13 (option B ratifiée), OD-076 ; 0.6
note = "Opérations fonctionnelles sur Option, Result et Array : fonctions génériques du prélude, disponibles sans import. Noms : nom d'opération de DR-13 suffixé par le type (pas de surcharge ni de méthodes en TOM, OD-072). L'appel exige les crochets avec tous les arguments de type, dans l'ordre de la signature (TOM-TYPE-014 sinon). Lois : voir semantics et OD-076 point 5."
apis = ["map_option[T, U](Option[T], fn(T) -> U) -> Option[U]", "flat_map_option[T, U](Option[T], fn(T) -> Option[U]) -> Option[U]", "filter_option[T](Option[T], fn(T) -> Bool) -> Option[T]", "unwrap_or_option[T](Option[T], T) -> T", "map_result[T, U, E](Result[T, E], fn(T) -> U) -> Result[U, E]", "flat_map_result[T, U, E](Result[T, E], fn(T) -> Result[U, E]) -> Result[U, E]", "map_error_result[T, E, F](Result[T, E], fn(E) -> F) -> Result[T, F]", "unwrap_or_result[T, E](Result[T, E], T) -> T", "map_array[T, U](Array[T], fn(T) -> U) -> Array[U]", "flat_map_array[T, U](Array[T], fn(T) -> Array[U]) -> Array[U]", "filter_array[T](Array[T], fn(T) -> Bool) -> Array[T]"]
semantics = [
  "map_option : Some(x) -> Some(f(x)) ; None -> None (f n'est pas appelée)",
  "flat_map_option : Some(x) -> f(x) ; None -> None (f n'est pas appelée)",
  "filter_option : Some(x) -> Some(x) si p(x), None sinon ; None -> None (p n'est pas appelée)",
  "unwrap_or_option : Some(x) -> x ; None -> la valeur par défaut",
  "map_result : Ok(x) -> Ok(f(x)) ; Err(e) -> Err(e) (f n'est pas appelée)",
  "flat_map_result : Ok(x) -> f(x) ; Err(e) -> Err(e) (f n'est pas appelée)",
  "map_error_result : Err(e) -> Err(f(e)) ; Ok(x) -> Ok(x) (f n'est pas appelée)",
  "unwrap_or_result : Ok(x) -> x ; Err(e) -> la valeur par défaut",
  "map_array : applique f à chaque élément, dans l'ordre ; le résultat a la même longueur ; le tableau d'entrée n'est pas modifié",
  "flat_map_array : applique f à chaque élément et concatène les tableaux obtenus, dans l'ordre ; le tableau d'entrée n'est pas modifié",
  "filter_array : conserve les éléments pour lesquels p rend true, dans l'ordre ; le tableau d'entrée n'est pas modifié",
  "évaluation : l'argument valeur est évalué une fois, puis la fonction est appelée dans l'ordre des éléments ; une erreur d'exécution dans f se propage telle quelle (code 101, DR-11)",
  "pureté (DR-01, OD-076) : impures — toutes les opérations qui prennent une valeur fonction (elles l'appellent, sa pureté est inconnue) ; pures — unwrap_or_option, unwrap_or_result",
  "lois (DR-13 §6, tests de propriétés) : pour chaque type M et son constructeur pur (Some / Ok / singleton [x]) : flat_map(pur(x), f) == f(x) ; flat_map(m, pur) == m ; flat_map(flat_map(m, f), g) == flat_map(m, x => flat_map(f(x), g)) — égalité structurelle (OD-073)",
]

[stdlib_0_5]
status = "decided-2026-12-09"   # mission 0.5 : bibliothèque standard écrite en TOM
note = "Modules écrits en TOM (répertoire stdlib/ du kit), embarqués dans tomc et importables par « import std.<nom> ». Tous leurs noms publics sont « pub ». Les signatures ci-dessous sont celles des sources stdlib/*.tom, qui font foi avec elles."

[[stdlib_module]]
name = "std.text"
apis = ["trait Affichable (affiche(x: Self) -> String) ; implémentations pour Int, UInt, Float, Bool, String", "vers_chaine[T: Affichable](x: T) -> String", "repeat(String, Int) -> String", "is_empty(String) -> Bool", "slice(String, Int, Int) -> String", "starts_with(String, String) -> Bool", "trim_ascii(String) -> String", "to_upper_ascii(String) -> String", "to_lower_ascii(String) -> String"]
semantics = [
  "affiche : Int/UInt/Float/Bool comme to_string et variantes du prélude ; String : la chaîne elle-même",
  "repeat(s, n) : s répété n fois ; n <= 0 : chaîne vide",
  "is_empty(s) : byte_len(s) == 0",
  "slice(s, debut, longueur) : la sous-chaîne d'octets [debut, debut+longueur), bornes ramenées dans la chaîne ; debut négatif traité comme 0 ; travail au niveau octet ; si la coupe traverse un caractère UTF-8 multi-octets, les octets de ce caractère sont omis du résultat (OD-074 : aucune primitive ne permet de produire une chaîne d'octets invalide)",
  "starts_with(s, prefixe) : vrai si les octets de s commencent par ceux de prefixe",
  "trim_ascii(s) : retire en tête et en queue les octets d'espacement ASCII (espace, tabulation, LF, CR)",
  "to_upper_ascii(s) : a-z deviennent A-Z ; les autres octets sont inchangés (les octets UTF-8 >= 0x80 ne sont pas modifiés)",
  "to_lower_ascii(s) : A-Z deviennent a-z ; les autres octets sont inchangés (les octets UTF-8 >= 0x80 ne sont pas modifiés)",
]

[[stdlib_module]]
name = "std.collections"
apis = ["fold[T, U](Array[T], U, fn(U, T) -> U) -> U", "find[T](Array[T], fn(T) -> Bool) -> Option[T]", "count_if[T](Array[T], fn(T) -> Bool) -> Int", "reverse[T](Array[T]) -> Array[T]", "concat_arrays[T](Array[T], Array[T]) -> Array[T]", "slice_array[T](Array[T], Int, Int) -> Array[T]"]
semantics = [
  "fold(a, init, f) : f(...f(f(init, a[0]), a[1])..., a[n-1]), de gauche à droite",
  "find(a, pred) : le premier élément qui satisfait pred, ou None",
  "count_if(a, pred) : nombre d'éléments qui satisfont pred",
  "reverse(a) : nouveau tableau, éléments en ordre inverse ; a inchangé",
  "concat_arrays(a, b) : nouveau tableau, éléments de a puis de b",
  "slice_array(a, debut, longueur) : sous-tableau, bornes ramenées dans le tableau ; debut négatif traité comme 0",
  "map, flat_map et filter ne sont PAS dans la 0.5 : opérations monadiques au jalon 0.6 (DR-13)",
]

[[stdlib_module]]
name = "std.io"
apis = ["read_text(String) -> Result[String, IoError]", "write_text(String, String) -> Result[Unit, IoError]", "read_bytes(String) -> Result[Array[UInt], IoError]", "write_bytes(String, Array[UInt]) -> Result[Unit, IoError]"]
semantics = ["enveloppes des primitives read_file_text, write_file_text, read_file, write_file du prélude (mêmes comportements)"]

[[stdlib_module]]
name = "std.time"
apis = ["struct Instant (ns: Int)", "struct Duration (ns: Int)", "now() -> Instant", "elapsed_since(Instant) -> Duration", "between(Instant, Instant) -> Duration", "duration_ms(Duration) -> Int", "duration_ns(Duration) -> Int", "add(Duration, Duration) -> Duration", "sub(Duration, Duration) -> Duration"]
semantics = [
  "now() : Instant de l'horloge monotone (monotonic_ns)",
  "elapsed_since(i) : durée entre i et maintenant (négative si i est dans le futur de l'horloge)",
  "between(a, b) : b - a, en nanosecondes",
  "duration_ms(d) : nanosecondes / 1_000_000, tronqué vers zéro",
  "add/sub : somme et différence de durées, arithmétique vérifiée de TOM",
]

[prelude_1_4]
status = "decided-2026-12-12"   # jalon 1.4 (OD-098) : primitives système de fichiers minimales
note = "Primitives ajoutées en 1.4, disponibles sans import (prélude). Elles étendent la couche runtime minimale de 0.5 (fichiers : contenu) au système de fichiers lui-même (existence, répertoires). Le module std.fs écrit en TOM s'appuie dessus. Pas de surcharge. Toutes impures (DR-01) : elles interrogent ou modifient l'état du système de fichiers. Elles entrent dans le sous-ensemble TOM-SH (précédent 0.5 ; OD-098 point 8)."
apis = ["path_exists(String) -> Bool", "path_is_dir(String) -> Bool", "list_dir(String) -> Result[Array[String], IoError]", "create_dir(String) -> Result[Unit, IoError]", "remove_file(String) -> Result[Unit, IoError]", "remove_dir(String) -> Result[Unit, IoError]"]
semantics = [
  "path_exists(chemin) : true si un élément (fichier, répertoire ou autre) existe à ce chemin ; false si absent, et false sur toute erreur d'interrogation (les deux cas sont indistinguables, documenté OD-098 point 7)",
  "path_is_dir(chemin) : true si le chemin existe et désigne un répertoire ; false sinon (absent, fichier ordinaire, ou erreur d'interrogation)",
  "list_dir(chemin) : noms des entrées du répertoire, SANS préfixe de chemin ; « . » et « .. » exclus ; tri par ordre d'octets croissant (déterministe, identique sur les deux backends) ; chemin absent, non-répertoire ou illisible : Err(IoError)",
  "create_dir(chemin) : crée UN répertoire (un seul niveau) ; la cible existe déjà, le parent manque ou l'accès est refusé : Err(IoError) ; pas de création récursive des parents en 1.4",
  "remove_file(chemin) : supprime un fichier (unlink) ; absent, répertoire ou accès refusé : Err(IoError)",
  "remove_dir(chemin) : supprime un répertoire VIDE (rmdir) ; absent, non-répertoire, non vide ou accès refusé : Err(IoError)",
  "pureté (DR-01) : les six primitives sont impures",
]

[stdlib_1_4]
status = "decided-2026-12-12"   # jalon 1.4 (OD-098) : std.json, std.path, std.fs
note = "Modules écrits en TOM (répertoire stdlib/ du kit), embarqués dans tomc et importables par « import std.<nom> ». Tous leurs noms publics sont « pub ». Les signatures ci-dessous sont celles des sources stdlib/*.tom, qui font foi avec elles. Aucun de ces modules n'entre dans le sous-ensemble TOM-SH : tomc-sh refuse tout « import std.* » (TOM-BUILD-005), comme pour les modules 0.5."

[[stdlib_module]]
name = "std.json"
apis = ["enum JsonValue (Null, Boolean(Bool), Integer(Int), Floating(Float), Text(String), List(Array[JsonValue]), Object(Array[JsonEntry]))", "struct JsonEntry (key: String, value: JsonValue)", "struct JsonError (offset: Int, message: String)", "parse(String) -> Result[JsonValue, JsonError]", "stringify(JsonValue) -> String", "pretty(JsonValue) -> String", "get(JsonValue, String) -> Option[JsonValue]", "has(JsonValue, String) -> Bool", "as_int(JsonValue) -> Option[Int]", "as_float(JsonValue) -> Option[Float]", "as_string(JsonValue) -> Option[String]", "as_bool(JsonValue) -> Option[Bool]"]
semantics = [
  "représentation (OD-098 point 1) : un objet JSON est un Array[JsonEntry] dans l'ordre du texte source ; les clés dupliquées sont conservées ; get et has portent sur la PREMIÈRE occurrence ; la recherche est linéaire (documenté)",
  "parse : grammaire JSON stricte (RFC 8259) — espaces : espace, tabulation, LF, CR ; nombres : pas de zéro initial superflu, pas de signe +, fraction et exposant exigent au moins un chiffre ; chaînes : caractères de contrôle < 0x20 non échappés interdits, échappements admis : guillemet, antislash, barre oblique, \b \f \n \r \t et les échappements unicode (antislash-u suivi de quatre chiffres hexadécimaux) ; un surrégat haut (D800 à DBFF) suivi d'un surrégat bas (DC00 à DFFF) est combiné en un point de code ; un surrégat isolé est une erreur",
  "parse : littéral entier (ni fraction ni exposant) tenant dans Int -> Integer ; littéral entier hors plage de Int -> Floating par conversion (approximation documentée) ; littéral avec fraction ou exposant -> Floating ; magnitude dépassant Float (débordement vers l'infini) -> Err ; dépassement inférieur (sous-flux) -> Floating 0.0 signé (comportement hérité de parse_float)",
  "parse : profondeur d'imbrication (List et Object confondus) limitée à 128 niveaux ; au-delà : Err(JsonError) ; tout contenu après la valeur de tête (hors espaces) est une erreur ; l'entrée vide ou réduite aux espaces est une erreur",
  "parse : tout échec est un Err(JsonError) dont offset est l'indice d'octet (base 0) du point de détection dans le texte source et message un texte français stable par catégorie ; aucune entrée ne provoque de crash ni d'erreur d'exécution TOM",
  "stringify : forme compacte, sans espaces ; paires d'objet dans l'ordre de la représentation ; Integer en décimal exact ; Floating par float_to_string (plus courte représentation relisible) ; Floating non fini (NaN, +inf, -inf) émis comme null (JSON n'a pas de littéral pour ces valeurs) ; chaînes : guillemet et antislash échappés, contrôles < 0x20 échappés (\b \f \n \r \t nommés, autres sous forme antislash-u00XX en hexadécimal minuscule) ; les octets >= 0x20, UTF-8 multi-octets compris, sont émis tels quels",
  "aller-retour : pour toute valeur v produite par parse, parse(stringify(v)) == v ; sur le corpus de conformité, stringify(parse(x)) est un point fixe de parse puis stringify",
  "pretty : indentation de deux espaces par niveau ; objet : « { », une paire par ligne « \"cle\" : valeur », virgules en fin de ligne, « } » au niveau parent ; tableau : même disposition, un élément par ligne ; conteneurs vides : « {} » et « [] » sans retour à la ligne ; scalaires comme stringify ; pas de retour à la ligne final",
  "get(v, cle) : si v est un Object, la valeur de la première entrée de clé égale à cle, sinon None ; si v n'est pas un Object : None",
  "has(v, cle) : true si et seulement si get(v, cle) est un Some",
  "as_int(v) : Integer(x) -> Some(x) ; Floating(f) -> Some(troncature) si f est exactement entier et dans la plage de Int, sinon None ; autres variants : None",
  "as_float(v) : Integer(x) -> Some(int_to_float(x)) ; Floating(f) -> Some(f) ; autres variants : None",
  "as_string(v) : Text(s) -> Some(s) ; autres variants : None",
  "as_bool(v) : Boolean(b) -> Some(b) ; autres variants : None",
  "pureté : toutes les fonctions de std.json sont pures",
]

[[stdlib_module]]
name = "std.path"
apis = ["join(String, String) -> String", "normalize(String) -> String", "filename(String) -> String", "dirname(String) -> String", "extension(String) -> String", "stem(String) -> String"]
semantics = [
  "module PUREMENT lexical (POSIX) : aucune fonction n'accède au système de fichiers ; séparateur « / » ; le caractère « \\ » est un caractère ordinaire ; sémantique Windows non promise (OD-098 point 6). Toutes les fonctions sont pures",
  "join(a, b) : si b commence par « / » : b ; si a est vide : b ; si b est vide : a ; si a se termine par « / » : a concaténé à b ; sinon a + « / » + b",
  "normalize(p) : découpe p en composants séparés par « / » ; les composants vides (slashs répétés) et « . » sont éliminés ; « .. » élimine le composant normal précédent s'il en existe un, sinon : pour un chemin absolu il est éliminé, pour un chemin relatif il est conservé en tête ; le résultat n'a pas de slash final (sauf la racine « / ») ; un chemin relatif qui se réduit à rien donne « . » ; exemples : normalize(\"a//b/./c\") = \"a/b/c\" ; normalize(\"a/b/../c\") = \"a/c\" ; normalize(\"/../a\") = \"/a\" ; normalize(\"../a\") = \"../a\" ; normalize(\"a/../../b\") = \"../b\" ; normalize(\"\") = \".\" ; normalize(\"/\") = \"/\" ; normalize(\"./\") = \".\"",
  "filename(p) : les slashs finaux sont ignorés (un chemin réduit à des slashs donne « ») ; le dernier composant après le dernier « / » ; exemples : filename(\"a/b/c.txt\") = \"c.txt\" ; filename(\"a/b/\") = \"b\" ; filename(\"c.txt\") = \"c.txt\" ; filename(\"/\") = \"\" ; filename(\"\") = \"\"",
  "dirname(p) : les slashs finaux sont ignorés ; tout ce qui précède le dernier « / » du reste ; sans « / » : « » ; si le dernier « / » est le premier caractère : « / » ; exemples : dirname(\"a/b/c.txt\") = \"a/b\" ; dirname(\"c.txt\") = \"\" ; dirname(\"/c.txt\") = \"/\" ; dirname(\"/\") = \"/\" ; dirname(\"a/b/\") = \"a\" ; dirname(\"\") = \"\"",
  "extension(p) : porte sur filename(p) ; le texte après le dernier « . » du nom, sans le point ; « » si le nom n'a pas de point, si le dernier point est le premier caractère du nom (fichier caché) ou le dernier caractère ; exemples : extension(\"a/b.txt\") = \"txt\" ; extension(\"archive.tar.gz\") = \"gz\" ; extension(\".bashrc\") = \"\" ; extension(\"a.\") = \"\" ; extension(\"sans\") = \"\"",
  "stem(p) : filename(p) privé de son extension et du point qui la précède, quand extension(p) est non vide ; sinon filename(p) ; exemples : stem(\"a/b.txt\") = \"b\" ; stem(\"archive.tar.gz\") = \"archive.tar\" ; stem(\".bashrc\") = \".bashrc\" ; stem(\"a.\") = \"a.\"",
]

[[stdlib_module]]
name = "std.fs"
apis = ["exists(String) -> Bool", "is_dir(String) -> Bool", "read_text(String) -> Result[String, IoError]", "write_text(String, String) -> Result[Unit, IoError]", "read_bytes(String) -> Result[Array[UInt], IoError]", "write_bytes(String, Array[UInt]) -> Result[Unit, IoError]", "read_dir(String) -> Result[Array[String], IoError]", "make_dir(String) -> Result[Unit, IoError]", "delete_file(String) -> Result[Unit, IoError]", "delete_dir(String) -> Result[Unit, IoError]"]
semantics = [
  "module du système de fichiers (OD-098 point 7, noms amendés par le point 9) : enveloppes TOM des primitives du prélude (0.5 pour le contenu, [prelude_1_4] pour l'existence et les répertoires) ; toutes les fonctions sont impures ; aucun échec ne provoque de crash : les erreurs sont des Err(IoError), les interrogations des Bool",
  "exists(chemin) = path_exists(chemin) ; is_dir(chemin) = path_is_dir(chemin)",
  "read_text, write_text, read_bytes, write_bytes : mêmes sémantiques que les fonctions de même nom de std.io (enveloppes de read_file_text, write_file_text, read_file, write_file) ; std.io reste inchangé et équivalent",
  "read_dir(chemin) = list_dir du prélude : noms seuls, « . » et « .. » exclus, tri par ordre d'octets",
  "make_dir(chemin) = create_dir du prélude : un seul niveau ; delete_file(chemin) = remove_file du prélude : fichier seulement ; delete_dir(chemin) = remove_dir du prélude : répertoire vide seulement",
  "noms (OD-098 point 9) : les enveloppes ne portent jamais le nom de la primitive qu'elles enveloppent — une fonction de module masque la fonction du prélude de même nom dans tout le module (TOM-NAME-003) et s'appellerait elle-même ; précédent : std.io (read_text / read_file_text)",
]

[prelude_1_5]
status = "decided-2026-12-12"   # jalon 1.5 (OD-100) : fonctions libm manquantes et horloge temps réel
note = "Primitives ajoutées en 1.5, disponibles sans import (prélude). Pas de surcharge. Les fonctions mathématiques sont pures et suivent la sémantique IEEE-754/libm de la plateforme, comme sqrt, sin, cos, log et pow de [prelude_0_1] : elles sont ajoutées en primitives plutôt que dérivées en TOM parce que les dérivations perdraient en précision ou en domaine (OD-100 point 1). realtime_ns est impure (DR-01), au précédent de monotonic_ns. Toutes entrent dans le sous-ensemble TOM-SH (identifiants 49 à 60 de tomc-sh ; OD-100 point 3)."
apis = ["exp(Float) -> Float", "tan(Float) -> Float", "asin(Float) -> Float", "acos(Float) -> Float", "atan(Float) -> Float", "atan2(Float, Float) -> Float", "hypot(Float, Float) -> Float", "floor(Float) -> Float", "ceil(Float) -> Float", "trunc(Float) -> Float", "round(Float) -> Float", "realtime_ns() -> Int"]
semantics = [
  "exp(x) : exponentielle ; débordement vers +infini au-delà d'environ 709.78 ; sous-flux vers 0.0 en dessous d'environ -745.13 ; exp(NaN) = NaN",
  "tan(x) : tangente (radians) ; tan(±infini) = NaN ; tan(NaN) = NaN",
  "asin(x) : arc sinus en radians, résultat dans [-pi/2, pi/2] ; |x| > 1 : NaN ; acos(x) : arc cosinus en radians, résultat dans [0, pi] ; |x| > 1 : NaN",
  "atan(x) : arc tangente en radians, résultat dans (-pi/2, pi/2) ; atan(±infini) = ±pi/2",
  "atan2(y, x) : arc tangente de y/x en radians, résultat dans (-pi, pi], signe et quadrant déterminés par les signes de y et de x ; atan2(0.0, 0.0) = 0.0 ; atan2(±0.0, -0.0) = ±pi (conventions IEEE-754/libm)",
  "hypot(x, y) : sqrt(x*x + y*y) calculé sans débordement intermédiaire : hypot(1e308, 1e308) est fini (environ 1.414e308) là où la formule naïve donnerait l'infini ; un argument infini donne +infini, même si l'autre est NaN (IEEE-754)",
  "floor(x) : plus grand entier (rendu en Float) inférieur ou égal à x ; ceil(x) : plus petit entier supérieur ou égal à x ; trunc(x) : partie entière, troncature vers zéro ; round(x) : entier le plus proche, les demis étant arrondis en s'éloignant de zéro (round(2.5) = 3.0, round(-2.5) = -3.0) ; les quatre propagent NaN et les infinis, et conservent le signe de zéro (floor(-0.0) = -0.0) ; le résultat est un Float, donc exact seulement jusqu'à 2^53 en valeur absolue",
  "realtime_ns : nanosecondes écoulées depuis l'époque Unix (1970-01-01T00:00:00Z), horloge murale du système (CLOCK_REALTIME) ; peut reculer si l'horloge système est réglée ; destinée à l'heure civile (std.time, WallTime), pas aux mesures de durée (utiliser monotonic_ns)",
  "pureté (DR-01) : pures — exp, tan, asin, acos, atan, atan2, hypot, floor, ceil, trunc, round ; impure — realtime_ns",
]

[stdlib_1_5]
status = "decided-2026-12-12"   # jalon 1.5 (OD-100) : std.math, std.time étendu, std.encoding ; std.collections mis au niveau ; std.regex, std.process, std.env reportés
note = "Modules écrits en TOM (répertoire stdlib/ du kit), embarqués dans tomc et importables par « import std.<nom> ». Tous leurs noms publics sont « pub ». Les signatures ci-dessous sont celles des sources stdlib/*.tom, qui font foi avec elles. Aucun de ces modules n'entre dans le sous-ensemble TOM-SH : tomc-sh refuse tout « import std.* » (TOM-BUILD-005), comme pour les modules 0.5 et 1.4 ; seules les primitives [prelude_1_5] y entrent."

[[stdlib_module]]
name = "std.math"
apis = ["pi() -> Float", "e() -> Float", "tau() -> Float", "log10(Float) -> Float", "log2(Float) -> Float", "abs_float(Float) -> Float", "min_float(Float, Float) -> Float", "max_float(Float, Float) -> Float", "clamp(Float, Float, Float) -> Float", "to_radians(Float) -> Float", "to_degrees(Float) -> Float", "is_nan(Float) -> Bool", "is_inf(Float) -> Bool", "is_finite(Float) -> Bool", "gcd(Int, Int) -> Int", "lcm(Int, Int) -> Int"]
semantics = [
  "module de fonctions PURES écrit en TOM au-dessus du prélude (sqrt, sin, cos, log, pow de [prelude_0_1] et les fonctions libm de [prelude_1_5], utilisées directement sous leur nom du prélude : exp, tan, asin, acos, atan, atan2, hypot, floor, ceil, trunc, round ne sont PAS redéfinies ici — une fonction de module masquerait la fonction du prélude de même nom et s'appellerait elle-même, précédent OD-098 point 9)",
  "pi() : le Float le plus proche de pi (3.141592653589793) ; e() : le Float le plus proche de e (2.718281828459045) ; tau() : le Float le plus proche de 2*pi (6.283185307179586) ; TOM n'a pas de constantes de module, ce sont des fonctions sans argument",
  "log10(x) = log(x) / log(10.0) et log2(x) = log(x) / log(2.0), dérivés en TOM pur (OD-100 point 1) : mêmes domaines que log — x < 0 : NaN ; x = 0.0 : -infini ; x = +infini : +infini ; NaN propagé ; la précision est celle de log suivie d'une division IEEE (perte bornée à quelques ulp, documentée)",
  "abs_float(x) : valeur absolue ; abs_float(-0.0) = 0.0 ; abs_float(NaN) = NaN ; abs_float(±infini) = +infini",
  "min_float(a, b) / max_float(a, b) : le plus petit / le plus grand des deux ; si l'un des opérandes est NaN, le résultat est NaN (propagation explicite, choix documenté) ; min_float(-0.0, 0.0) et max_float(-0.0, 0.0) rendent l'un des deux zéros, sans garantie de signe",
  "clamp(x, lo, hi) = min_float(max_float(x, lo), hi) : x ramené dans [lo, hi] ; NaN (en x, lo ou hi) propagé en NaN ; si lo > hi, le résultat est hi (conséquence de la définition, documentée)",
  "to_radians(d) = d * pi() / 180.0 ; to_degrees(r) = r * 180.0 / pi() ; conversions approchées à la précision Float, aller-retour à quelques ulp près",
  "is_nan(x) : x != x (IEEE-754 : NaN est la seule valeur différente d'elle-même) ; is_inf(x) : x égal à +infini ou -infini (infinis obtenus par débordement IEEE de pow(10.0, 400.0)) ; is_finite(x) : ni NaN ni infini",
  "gcd(a, b) : plus grand commun diviseur, par l'algorithme d'Euclide sur les valeurs absolues ; résultat toujours positif ou nul ; gcd(0, 0) = 0 ; gcd(a, 0) = abs(a) ; les signes des arguments sont ignorés ; abs(INT_MIN) lève TOM-RUN-001 (comportement hérité de abs du prélude, documenté)",
  "lcm(a, b) : plus petit commun multiple, toujours positif ou nul ; lcm(0, b) = lcm(a, 0) = 0 ; sinon abs(a) / gcd(a, b) * abs(b), la division étant faite AVANT la multiplication pour reculer le débordement ; si le résultat exact dépasse Int, la multiplication vérifiée lève TOM-RUN-001 (arithmétique vérifiée de TOM : jamais de débordement silencieux)",
]

[[stdlib_module]]
name = "std.time (extension 1.5)"
apis = ["struct WallTime (ns: Int)", "struct Civil (year: Int, month: Int, day: Int, hour: Int, minute: Int, second: Int, ns: Int)", "wall_now() -> WallTime", "wall_ns(WallTime) -> Int", "to_civil(WallTime) -> Civil", "from_civil(Civil) -> WallTime", "format_iso(WallTime) -> String", "format_duration(Duration) -> String"]
semantics = [
  "extension du module 0.5 (Instant, Duration et leurs fonctions sont INCHANGÉS) : WallTime est un instant de l'horloge MURALE (realtime_ns, époque Unix), type distinct de Instant (horloge monotone) pour que les deux familles ne se mélangent pas dans between ; wall_now est impure, les autres fonctions ajoutées sont pures",
  "fuseaux horaires HORS périmètre : toutes les conversions civiles sont en UTC, sans exception ; aucune fonction ne lit le fuseau du système",
  "domaine : w.ns est un Int en nanosecondes, donc WallTime ne couvre que les dates dont l'écart à l'époque tient dans un Int en nanosecondes, soit environ les années 1677 à 2262 ; hors de ce domaine, from_civil lève TOM-RUN-001 par l'arithmétique vérifiée (documenté, jamais de valeur fausse silencieuse)",
  "to_civil(w) : décomposition de w.ns en date et heure civiles UTC ; la conversion jours vers (année, mois, jour) est l'algorithme civil de H. Hinnant en TOM pur, avec divisions plancher explicites : les dates AVANT l'époque (ns négatifs) sont admises et exactes (1969-12-31T23:59:59 pour ns = -1_000_000_000) ; années bissextiles selon la règle grégorienne (divisible par 4, sauf les siècles non divisibles par 400 : 2000 bissextile, 1900 et 2100 non) ; Civil.ns est le reste sous la seconde, toujours dans [0, 999_999_999]",
  "from_civil(c) : inverse de to_civil pour une date valide ; AUCUNE validation n'est faite : un champ hors de sa plage (mois hors [1, 12], jour hors du mois, heure >= 24...) produit le résultat arithmétique de la formule, sans signification garantie (documenté) ; pour toute date valide, from_civil(to_civil(w)) == w et to_civil(from_civil(c)) == c",
  "format_iso(w) : format ISO 8601 UTC figé « AAAA-MM-JJTHH:MM:SSZ » — année complétée par des zéros à 4 chiffres si elle est dans [0, 9999], écrite en décimal simple sinon (années négatives ou à plus de 4 chiffres) ; mois, jour, heure, minute, seconde complétés à 2 chiffres ; pas de fraction de seconde (la partie sous la seconde est tronquée à l'affichage, la valeur Civil la conserve) ; exemples : format_iso(WallTime(0)) = « 1970-01-01T00:00:00Z » ; format_iso(WallTime(951782400000000000)) = « 2000-02-29T00:00:00Z » (2000 est bissextile)",
  "format_duration(d) : format lisible figé — signe « - » en tête si la durée est négative, puis les composantes de la plus grande non nulle (jours, puis heures, puis minutes) jusqu'aux secondes, qui sont TOUJOURS montrées ; les composantes intermédiaires sont montrées même nulles ; unités « d », « h », « m », « s » jointes par des espaces, sans complétion ; exemples : format_duration(Duration(0)) = « 0s » ; format_duration(Duration(5000000000)) = « 5s » ; format_duration(Duration(125000000000)) = « 2m 5s » ; format_duration(Duration(3723000000000)) = « 1h 2m 3s » ; format_duration(Duration(90061000000000)) = « 1d 1h 1m 1s » ; format_duration(Duration(86405000000000)) = « 1d 0h 0m 5s » ; si le reste sous la seconde est non nul, la composante des secondes porte des millisecondes tronquées sur trois chiffres : format_duration(Duration(1500000000)) = « 1.500s » ; format_duration(Duration(-90000000000)) = « -1m 30s » ; la décomposition porte sur la valeur absolue (division tronquée de TOM sur des durées négatives évitée) ; INT_MIN en ns lève TOM-RUN-001 via la négation vérifiée (documenté)",
]

[[stdlib_module]]
name = "std.encoding"
apis = ["hex_encode(Array[UInt]) -> String", "hex_decode(String) -> Option[Array[UInt]]", "base64_encode(Array[UInt]) -> String", "base64_decode(String) -> Option[Array[UInt]]", "hex_encode_string(String) -> String", "hex_decode_string(String) -> Option[String]", "base64_encode_string(String) -> String", "base64_decode_string(String) -> Option[String]"]
semantics = [
  "module de fonctions PURES écrit en TOM pur : encodages hexadécimal et base64 (RFC 4648, alphabet standard « A-Za-z0-9+/ », avec padding « = ») sur des octets représentés par Array[UInt] — la représentation de string_bytes et read_file ; chaque élément d'entrée est pris modulo 256 (précédent write_file du prélude) et le décodage ne produit que des valeurs dans [0, 255] ; une String TOM étant de l'UTF-8 valide, elle ne peut pas porter d'octets arbitraires : les enveloppes *_string convertissent par string_bytes / string_from_bytes",
  "hex_encode(data) : deux chiffres hexadécimaux minuscules par octet, dans l'ordre ; hex_encode([]) = « » ; hex_encode([0, 255, 16]) = « 00ff10 »",
  "hex_decode(s) : longueur impaire : None ; caractère hors [0-9a-fA-F] : None (majuscules et minuscules acceptées) ; sinon Some(octets) ; hex_decode(« ») = Some([])",
  "base64_encode(data) : groupes de trois octets en quatre caractères, dernier groupe complété par « = » (un octet restant : deux caractères et « == » ; deux octets : trois caractères et « = ») ; base64_encode([]) = « » ; exemples RFC 4648 : « f » -> « Zg== », « fo » -> « Zm8= », « foo » -> « Zm9v », « foobar » -> « Zm9vYmFy » (sur les octets UTF-8 des chaînes)",
  "base64_decode(s) : longueur non multiple de 4 : None ; caractère hors alphabet : None ; padding « = » admis seulement en fin, une ou deux fois, et seulement là où la longueur du groupe l'exige (les bits excédentaires du dernier caractère significatif ne sont PAS vérifiés : « Zh== » se décode comme « Zg== », choix documenté) ; espaces et retours à la ligne : None (pas de variante MIME) ; sinon Some(octets)",
  "aller-retour : pour tout tableau d'octets x, hex_decode(hex_encode(x)) == Some(x) et base64_decode(base64_encode(x)) == Some(x), y compris le tableau vide et les longueurs 1 et 2 modulo 3 en base64",
  "enveloppes *_string : hex_encode_string(s) = hex_encode(string_bytes(s)) (octets UTF-8 de s, donc les caractères non ASCII occupent plusieurs octets : hex_encode_string(« é ») = « c3a9 ») ; hex_decode_string et base64_decode_string rendent None si le décodage échoue OU si les octets décodés ne forment pas de l'UTF-8 valide ; pour toute chaîne s, hex_decode_string(hex_encode_string(s)) == Some(s) et base64_decode_string(base64_encode_string(s)) == Some(s)",
  "erreurs en valeur (précédent std.json, OD-100 point 6) : aucune entrée ne provoque ni crash ni erreur d'exécution TOM ; tout échec de décodage est un None",
]

[[stdlib_module]]
name = "std.collections (mise au niveau 1.5)"
apis = ["fold[T, U](Array[T], U, fn(U, T) -> U) -> U", "find[T](Array[T], fn(T) -> Bool) -> Option[T]", "count_if[T](Array[T], fn(T) -> Bool) -> Int", "reverse[T](Array[T]) -> Array[T]", "concat_arrays[T](Array[T], Array[T]) -> Array[T]", "slice_array[T](Array[T], Int, Int) -> Array[T]"]
semantics = [
  "module 0.5 INCHANGÉ dans son API et sa sémantique (voir [stdlib_0_5]) ; la 1.5 (OD-100 point 7) ajoute seulement sa couverture par le corpus tests/stdlib/collections, au même niveau que les modules 1.4 : chaque fonction sur les deux backends, cas limites compris (tableau vide, singleton, bornes négatives et débordantes de slice_array, entrée non modifiée par reverse et concat_arrays)",
]

[[stdlib_module]]
name = "std.regex / std.process / std.env (reportés en 1.5)"
apis = []
semantics = [
  "std.regex : REPORTÉ (OD-100 point 8) — aucun moteur d'expressions régulières n'existe dans TOM ; la syntaxe des motifs, la sémantique de correspondance et les garanties de complexité exigent une décision de conception dédiée",
  "std.process : REPORTÉ (OD-100 point 9) — surface impure non spécifiée (modèle d'exécution, capture des flux, code de sortie, isolement système) ; aucune primitive de processus n'existe",
  "std.env : REPORTÉ (OD-100 point 10) — aucune primitive d'accès à l'environnement n'existe ; le modèle (lecture/écriture, absence, effet sur la pureté et la reproductibilité) reste à trancher",
]

[stdlib_flow]
status = "decided-2026-12-12"   # TOM Flow 0.3 : std.flow, volet « core » et passerelles (cahier des charges 0.2, arbitrages D1–D10) ; 0.4 : regroupement livré (Groupe, Egalite, group_by, count_by), après le correctif du backend C11 de tomc 1.5.2
note = "Module écrit en TOM (stdlib/flow.tom), embarqué dans tomc et importable par « import std.flow » ; ses noms publics s'utilisent qualifiés par « flow. ». Tous ses noms publics sont « pub ». Les signatures ci-dessous sont celles de la source stdlib/flow.tom, qui fait foi avec elles. Aucune règle du langage ne change : c'est un ajout de bibliothèque. Comme les autres modules std.*, std.flow n'entre pas dans le sous-ensemble TOM-SH : tomc-sh refuse tout « import std.* » (TOM-BUILD-005)."

[[stdlib_module]]
name = "std.flow"
apis = ["where[T](Array[T], fn(T) -> Bool) -> Array[T]", "map[T, U](Array[T], fn(T) -> U) -> Array[U]", "first[T](Array[T]) -> Option[T]", "last[T](Array[T]) -> Option[T]", "each[T](Array[T], fn(T) -> Unit)", "trait Ordre (pure def compare(Self, Self) -> Int)", "impl Ordre for Int", "impl Ordre for Float", "impl Ordre for String", "sort_by[T, K: Ordre](Array[T], fn(T) -> K) -> Array[T]", "render[T: text.Affichable](Array[T], String) -> String", "sum_int(Array[Int]) -> Int", "sum_float(Array[Float]) -> Float", "mean(Array[Float]) -> Option[Float]", "enum DataError (Fichier(IoError, String), Json(json.JsonError, String))", "read_json(String) -> Result[json.JsonValue, DataError]", "write_json(String, json.JsonValue) -> Result[Unit, DataError]", "struct Groupe[K, T] (cle: K, elements: Array[T])", "trait Egalite (pure def egal(Self, Self) -> Bool)", "impl Egalite for Int", "impl Egalite for String", "group_by[T, K: Egalite](Array[T], fn(T) -> K) -> Array[Groupe[K, T]]", "count_by[T, K: Egalite](Array[T], fn(T) -> K) -> Array[Groupe[K, Int]]"]
semantics = [
  "immutabilité (D4) : aucune fonction du module ne mute son entrée ; toute transformation rend une nouvelle valeur ; il n'existe ni variante « _mut » ni variante « mut_ », ni aucun homonyme mutant d'une fonction pure",
  "un seul nom par opération (D5) : where est le nom officiel du filtrage et map celui de la transformation ; keep et pluck sont écartés, drop est reporté ; where délègue à filter_array du prélude et map à map_array du prélude — pas de seconde implémentation de ces opérations",
  "where(a, pred) : les éléments de a vérifiant pred, dans l'ordre d'origine ; contrat vérifié : la longueur du résultat est inférieure ou égale à celle de a ; tableau vide -> tableau vide",
  "map(a, f) : f appliquée à chaque élément de a, dans l'ordre ; contrat vérifié : la longueur du résultat égale celle de a ; tableau vide -> tableau vide",
  "first(a) / last(a) : premier / dernier élément de a en Some ; tableau vide -> None, jamais d'erreur fatale ; fonctions pures",
  "each(a, f) : parcours terminal « pour agir » — f appliquée à chaque élément dans l'ordre ; seule fonction du module dont l'effet est le but ; elle ne rend pas de collection et ne modifie pas la collection parcourue",
  "trait Ordre : mécanisme d'ordre minimal du module (cahier 0.2 §5.2) — compare(a, b) rend un entier négatif si a précède b, 0 si les deux clés sont équivalentes pour l'ordre, un entier positif sinon ; le trait est défini PAR std.flow et ses implémentations pour Int, Float et String sont fournies par le module lui-même (règle d'orphelin DR-13) ; un utilisateur implémente Ordre pour ses propres types dans le module qui possède ces types",
  "Ordre pour Float : NaN n'étant ni inférieur ni supérieur à quoi que ce soit, il compare égal à toute clé (les deux tests échouent) ; les clés NaN ne sont pas un usage visé du tri ; Ordre pour String : ordre lexicographique par octets, celui des chaînes TOM",
  "sort_by(a, cle) : tri croissant selon les clés extraites par cle, comparées par le trait Ordre de la clé ; tri STABLE (les éléments de clés égales conservent leur ordre relatif d'origine) ; cle est appelée au moins une fois par élément, le nombre exact d'appels n'est pas spécifié ; contrat vérifié : la longueur du résultat égale celle de a ; l'entrée est inchangée ; tableau vide -> tableau vide",
  "render(a, separateur) : les éléments, convertis par le trait std.text.Affichable, joints par separateur, sans préfixe ni suffixe (D10, rendu texte inclus) ; tableau vide -> chaîne vide ; un élément -> sa conversion, sans séparateur ; texte seulement : aucun rendu HTML, aucun DOM",
  "sum_int(a) : somme en arithmétique vérifiée du langage — un dépassement de la plage Int lève TOM-RUN-001, jamais de débordement silencieux ; tableau vide -> 0 ; fonction pure ; sum_float(a) : somme flottante de gauche à droite ; tableau vide -> 0.0 ; fonction pure",
  "mean(a) : moyenne arithmétique sum_float(a) / longueur ; tableau vide -> None ; fonction pure",
  "DataError (D8) : erreur unifiée des passerelles de données, en deux variants porteurs de l'erreur d'origine ELLE-MÊME — Fichier(IoError, String) porte l'IoError d'origine et le chemin en second champ ; Json(json.JsonError, String) porte la JsonError d'origine (offset et message conservés tels quels) et le chemin en second champ ; l'unification ne reconstruit ni ne résume l'erreur d'origine, elle la transporte ; DataError n'est pas comparable par == (le variant Fichier porte une IoError, non comparable) : le déballage se fait par match",
  "read_json(chemin) : lit le fichier (std.fs) puis l'analyse (std.json) ; échec de lecture -> Err(Fichier(erreur d'origine, chemin)) ; échec d'analyse -> Err(Json(erreur d'origine, chemin)) ; write_json(chemin, v) : sérialise par std.json.stringify (totale sur JsonValue, ne peut pas échouer) et écrit par std.fs ; échec d'écriture -> Err(Fichier(erreur d'origine, chemin))",
  "erreurs en valeurs : les fonctions de collection ne lèvent aucune erreur fatale nouvelle ; les cas vides rendent None (first, last, mean) ou la collection vide ; les échecs de données sont des Err(DataError)",
  "regroupement LIVRÉ à l'étape 0.4 (après le correctif du backend C11 de tomc 1.5.2, cas permanents M012/M013) : struct générique Groupe[K, T] (champs cle: K et elements: Array[T], telle que dessinée par D9 — aucun tableau parallèle, aucun contournement), trait Egalite, group_by et count_by, sous les signatures figées du cahier 0.2 §5.3, avec parité des backends C11 et LLVM",
  "trait Egalite : mécanisme d'égalité des clés de regroupement — comparer des clés par == sur un paramètre de type abstrait est refusé (TOM-TYPE-001), d'où la borne K: Egalite ; le trait est défini PAR std.flow et ses implémentations pour Int et String sont fournies par le module lui-même (règle d'orphelin DR-13) ; un utilisateur implémente Egalite pour ses propres types clés dans le module qui possède ces types, y compris une égalité plus lâche que l'égalité structurelle (p. ex. sur un seul champ)",
  "group_by(a, cle) : groupes dans l'ordre de première apparition de leur clé ; éléments dans l'ordre d'origine au sein de chaque groupe ; le résultat partitionne l'entrée (union des elements = entrée, groupes disjoints) ; l'entrée est inchangée ; tableau vide -> tableau vide",
  "count_by(a, cle) : mêmes clés et même ordre de groupes que group_by ; la signature rend des Groupe[K, Int] : chaque groupe regroupe les POSITIONS (indices dans l'entrée) des éléments de sa clé, dans l'ordre d'origine — count_by est group_by appliqué au tableau des positions, clé composée ; l'effectif d'une clé est donc la longueur de son tableau elements, égale à la taille du groupe correspondant de group_by ; l'entrée est inchangée ; tableau vide -> tableau vide",
  "frontière du compilateur (tomc 1.5.2, préexistante, OD-078) : le backend LLVM refuse (TOM-BUILD-004) tout struct générique instancié avec un type struct en argument de type ; pour le regroupement, les clés et éléments primitifs (Int, String) passent les deux backends, mais une clé ou un élément de type struct défini par l'utilisateur n'est générable que sur le backend C11 — preuve minimale et cas F13 (type clé utilisateur à égalité lâche, vérifié sur C11) dans tests/stdlib/flow/hors-corpus-od078/ ; la levée de cette frontière relève du compilateur, pas de la bibliothèque",
]

```


---

## Fichier normatif : types.toml
```toml
version = "1.3.0"
revision = "2026-12-11 (1.3, OD-097 : Byte, CString, types opaques, extern struct — spec/ffi.md)"
status = "partly-established"

[primitive.Int]
bits = 64
signed = true
representation = "two's complement"
status = "established"

[primitive.UInt]
bits = 64
signed = false
status = "established"

[primitive.Float]
format = "IEEE-754 binary64"
status = "established"

[primitive.Bool]
values = ["true", "false"]
status = "ratified"            # OD-042

[primitive.Unit]
meaning = "absence de valeur utile"
default_return_type = true     # OD-039
status = "ratified"

[primitive.String]
encoding = "UTF-8"
status = "established"
# 0.3 (DR-06, AUD-SEM-003) : les chaînes passent au comptage de
# références, comme les tableaux. En-tête à compteur avant les données ;
# littéraux immortels (compteur spécial, jamais libérés) ; le compteur
# pilote la copie à l'écriture des tableaux (les chaînes sont immuables,
# elles n'ont pas de copie à l'écriture). Limite 0.3 : le compteur ne
# fait que croître pour les temporaires (pas de libération complète des
# temporaires) ; la libération par décrément pour les variables nommées
# (réaffectation, sortie de portée, retour) est à implémenter par le
# codegen et à documenter comme limite si elle n'est pas complète.
# Mémoire rendue à la fin du processus, comme en 0.1 (OD-010).
memory_0_3 = "comptage de références ; en-tête {compteur, longueur en octets} avant les données ; littéral immortel"

[composite.Option]
parameters = ["T"]
variants = ["Some(T)", "None"]
status = "established"

[composite.Result]
parameters = ["T", "E"]
variants = ["Ok(T)", "Err(E)"]
status = "established"

# Types utilisés par stdlib-api.toml mais non spécifiés (OD-042) :
[composite_0_1]                  # OD-065, ratifié
usable = ["Option[T]", "Result[T, E]"]
arguments = "types de base, IoError, ParseError, Option et Result imbriqués"
constructors = ["Some(x)", "None", "Ok(x)", "Err(e)"]
note = "None, Ok et Err exigent un type attendu (TOM-TYPE-009). == refusé sur Option et Result en 0.1-0.4 ; égalité structurelle depuis la 0.5, voir [equality_0_5]."

[opaque_0_1]
names = ["IoError", "ParseError"]
note = "Utilisables comme type d'erreur d'un Result ; aucune opération en 0.1."

[declared_only]
names = ["Map"]
status = "open"
note = "Refusés dans les annotations en 0.5 (TOM-TYPE-006). Nom retenu : IoError. Char : ouvert (OD-022). Array est sorti de cette liste en 0.3 (voir [composite.Array]) ; Instant et Duration en sortent en 0.5 : ce sont des struct du module std.time (voir [stdlib_0_5])."

[operators_0_1]                 # OD-048 à OD-050, OD-053, OD-002 — ratifiés
arithmetic = "+ - * / sur Int, UInt, Float (même type) ; % sur Int, UInt"
integer_overflow = "erreur d'exécution TOM-RUN-001"
integer_division = "troncature vers zéro ; reste du signe du dividende ; /0 : TOM-RUN-002"
float = "IEEE-754 (inf, NaN, -0)"
equality = "== != sur Int, UInt, Float, Bool, String ; depuis la 0.5, égalité structurelle récursive sur enum, struct, Array, Option, Result à composants comparables (voir [equality_0_5])"
ordering = "< <= > >= sur Int, UInt, Float"
logic = "and or (court-circuit), not sur Bool"
unary_minus = "Int (dépassement vérifié), Float ; refusé sur UInt"
evaluation_order = "gauche à droite"

[inference]
local_bindings = true
public_signatures_explicit = true
implicit_numeric_conversions = false
integer_literals = "type attendu (Int ou UInt) si dans la plage, Int par défaut"  # OD-043
status = "ratified"

# ======================================================================
# 0.3 — Données (DR-02 partie 1, DR-06, OD-007)
# ======================================================================

[user_types]
status = "ratified-2026-12-09"   # DR-02 option A ; OD-007 (syntaxe des génériques)
# Un nom de type utilisateur est un identifiant capitalisé, unique dans
# le fichier ; un nom déjà pris par un type (primitif, opaque, Option,
# Result, Array, ou un autre type utilisateur) ou par un variant est
# refusé : TOM-NAME-005. Les noms de variants sont uniques dans tout le
# fichier (les constructeurs se résolvent par leur seul nom) : un variant
# déjà déclaré, dans le même enum ou un autre, est refusé : TOM-NAME-005.
# Les champs d'un struct sont uniques dans ce struct : TOM-NAME-005.
# Un type utilisateur peut être récursif (ex. enum Liste avec un variant
# portant un Array[Liste] ou un autre Liste par valeur indirecte) ; la
# récursion directe par valeur sans indirection est refusée au typage
# (taille infinie) : TOM-TYPE-001. Les types utilisateur sont visibles
# dans tout le fichier, comme les fonctions (OD-045).
# == et != restent refusés sur enum, struct et Array en 0.3
# (TOM-TYPE-001) ; l'égalité structurelle est reportée (question
# ouverte, voir docs/milestones/0.3-plan-tests.md). [Note 0.5 :
# introduite en 0.5, voir [equality_0_5].]

[user_types.enum]
syntax = "enum Nom: puis variants indentés ; Variant ou Variant(T1, T2) (0..n charges positionnelles)"
variant_names = "capitalisés"
constructor = "appel : Prendre(3) ; un variant sans charge s'utilise nu comme valeur, comme None"
# Exemple (0.3, non compilable sous tomc 0.2) :
#   enum Coup:
#       Prendre(Int)
#       Abandonner
layout_c = "struct { int tag ; union { <charge 1> ; <charge 2> ; ... } } ; tag = indice du variant dans l'ordre de déclaration, à partir de 0 ; la charge n d'un variant est un struct anonyme de ses n charges, dans l'ordre ; un variant sans charge n'a pas de membre d'union"
value_semantics = "par valeur (copie C du struct) ; une charge Array[T] ou String reste partagée par comptage de références, avec copie à l'écriture pour Array[T]"

[user_types.struct]
syntax = "struct Nom: puis champs indentés nom: Type"
constructor = "positionnel, dans l'ordre des champs : Point(1, 2)"
field_access = "p.nom (syntaxe membre, déjà dans la grammaire)"
field_assignment = "p.nom = v et p.nom += v admis en 0.3 (cible membre, voir grammar.ebnf) ; la base est évaluée une seule fois"
layout_c = "struct C dont les champs sont dans l'ordre de déclaration, avec le layout C du type de chaque champ"
value_semantics = "par valeur (copie C du struct) ; un champ Array[T] ou String reste partagé par comptage de références, avec copie à l'écriture pour Array[T]"

[composite.Array]               # DR-06 option A, ratifié 2026-12-09
parameters = ["T"]
syntax = "Array[T]"
construction = "littéral [1, 2, 3] (éléments de même type, sinon TOM-TYPE-001) ; [] vide exige un type attendu par le contexte, sinon TOM-TYPE-009 ; array_new[T]() -> Array[T] (tableau vide)"
indexing = "a[i], i: Int (un indice d'un autre type : TOM-TYPE-001 ; indexer autre chose qu'un Array : TOM-TYPE-006, par cohérence avec l'accès membre sur un non-struct — amendement de clôture 0.3, le code et les tests K051 disent TOM-TYPE-006) ; lecture et affectation a[i] = v ; affectation composée a[i] += v (et -=, *=, /=, %=) admise, base et indice évalués une seule fois, de gauche à droite"
bounds = "i < 0 ou i >= longueur : erreur d'exécution TOM-RUN-008, code 101"
value_semantics = "sémantique de valeur : let a = b partage le stockage (compteur +1) ; a[0] = 1 ne modifie jamais b (copie à l'écriture : détachement — copie de l'en-tête et des éléments — quand le compteur est > 1, écriture sur place quand il vaut 1)"
iteration = "for x in tableau : x liaison immuable, élément par élément, dans l'ordre ; longueur et tableau figés à l'entrée de la boucle (le tableau itéré est capturé, compteur +1) ; for sur un autre type : TOM-TYPE-001"
layout_c = "pointeur vers un en-tête { compteur (size_t, 0 = immortel — non utilisé pour les tableaux, réservé aux littéraux de chaîne), longueur (int64), capacité (int64), éléments } suivi des éléments ; la capacité peut dépasser la longueur (croissance par array_push)"
status = "ratified-2026-12-09"

[generics]                       # OD-007, ratifié 2026-12-09
syntax = "crochets après le nom : def identite[T](x: T) -> T: ; struct Pile[T]: ; enum ...[T]: ; appel identite[Int](42)"
type_parameters = "identifiants capitalisés, comme Int ; aucun paramètre de type ne peut porter le nom d'un type existant (TOM-NAME-005) ; deux paramètres de même nom dans une même déclaration : TOM-NAME-002"
bounds = "aucune contrainte ni borne en 0.3 (traits en 0.5)"
call_rule = "un appel à une fonction générique exige les crochets avec le bon nombre d'arguments de type : sans crochets, ou avec un mauvais nombre, TOM-TYPE-014 ; les arguments de type ne sont jamais inférés à l'appel (pas d'inférence inventée)"
annotation_rule = "une annotation de type générique exige le bon nombre d'arguments de type : un mauvais nombre (ex. Pile[Int, String] pour un type déclaré Pile[T], ou Array[Int, String]) est TOM-TYPE-006, et non TOM-TYPE-014 — amendement de clôture 0.3, le code et le test K066 disent TOM-TYPE-006. TOM-TYPE-014 est réservé aux appels de fonctions génériques et aux constructeurs génériques ; une annotation n'est ni l'un ni l'autre"
constructor_rule = "un constructeur de type générique (struct, ou variant d'enum avec charges) exige les crochets explicites avec le bon nombre d'arguments de type, ex. Pile[Int](x) ; sans crochets : TOM-TYPE-014, même quand le type attendu est connu (amendement 2026-12-09, ratifié par l'humain, OD-007 : Pile([1]) est rejeté même avec let p: Pile[Int] = ...) ; avec un mauvais nombre : TOM-TYPE-014. Exceptions : variant nu (sans charge) d'un enum générique — aucune syntaxe d'appel, donc aucun emplacement pour les crochets : le type est déduit du type attendu, sinon TOM-TYPE-009 ; motif de match — les motifs ne portent pas de crochets, le type du constructeur en motif est déduit du type examiné"
checking = "le corps d'une fonction générique est vérifié une fois, le paramètre de type étant un type abstrait (aucune opération n'est admise sur une valeur de type T, hors affectation, passage en argument et retour) ; chaque spécialisation est ensuite vérifiée par substitution"
implementation = "monomorphisation : une spécialisation C par combinaison d'arguments de type effectivement utilisée (file de travail : un appel générique, y compris récursif avec de nouveaux arguments, ajoute sa spécialisation) ; nom C manglé à partir des types manglés existants, ex. identite__int, pile__int"
status = "ratified-2026-12-09"

[match_0_3]                      # DR-02, OD-064 étendu
patterns = ["motif variant V(x, y) (charges positionnelles, une sous-motif par charge)", "variant nu V", "motif struct Point(x, y) (positionnel, une sous-motif par champ, dans l'ordre)", "motifs imbriqués", "motifs littéraux : entier, flottant, chaîne, booléen", "_ (joker et nom ignoré, ex. Err(_))"]
binding_rule = "un identifiant minuscule en position de motif lie la valeur ; un identifiant capitalisé désigne un variant ; un identifiant minuscule suivi de parenthèses est un motif invalide (TOM-TYPE-012)"
exhaustiveness = "enum : tous les variants couverts ou _ ; struct : motif struct ou _ ; Option/Result : inchangé (OD-065) ; un motif littéral ne couvre jamais à lui seul son type (il faut _ ou les autres bras) ; un variant n'est couvert entièrement que par un bras dont toutes les sous-motifs sont des liaisons ou _ (règle conservative : un bras à sous-motif littéral ne couvre pas le variant, _ reste exigé) ; non exhaustif : TOM-TYPE-011"
invalid_pattern = "motif invalide : TOM-TYPE-012 (motif qui ne correspond pas au type examiné, arité de motif incorrecte, identifiant minuscule suivi de parenthèses)"
redundant_arm = "bras redondant (motif déjà couvert par un bras précédent, ou bras après _) : AVERTISSEMENT TOM-LINT-005 (lint, non bloquant) ; TOM-TYPE-012 ne couvre plus le cas « branche inaccessible » en 0.3 (migration : les tests K existants qui attendaient TOM-TYPE-012 pour une branche inaccessible passent à TOM-LINT-005)"
status = "ratified-2026-12-09"

# ======================================================================
# 0.4 — Contrats (DR-08 option A, OD-012, OD-056)
# ======================================================================
# Spécification complète : spec/contracts.toml (source de vérité pour
# les contrats ; ce qui suit en est le résumé côté typage). Statut :
# SPÉCIFIÉ le 2026-12-09, IMPLÉMENTÉ et TESTÉ (jalon 0.4, clôture
# 2026-12-09). Plan de tests : docs/milestones/0.4-plan-tests.md.

[contracts]                      # DR-08 option A, ratifié 2026-12-09
status = "specified-2026-12-09"
syntax = "clauses `requires <expr>` / `ensures <expr>`, une par ligne, en tête du corps de la fonction, avant toute autre instruction ; zéro, une ou plusieurs de chaque sorte, dans n'importe quel ordre ; clause mal placée : TOM-PARSE-009 (voir spec/grammar.ebnf, contract_clause)"
clause_type = "une clause doit être Bool, sinon TOM-TYPE-016 (message : attendu : Bool, trouvé : <type>)"
result = "`result` n'est disponible que dans une clause `ensures` (TOM-TYPE-017 dans `requires`) ; dans le corps, `result` est un identifiant ordinaire (TOM-NAME-001 s'il n'est lié par rien) ; `result` a le type de retour déclaré de la fonction ; dans une fonction `-> Unit`, `result` est de type Unit (aucune opération admise dessus : TOM-TYPE-001 si les opérandes sont de types incompatibles, ex. `result == 0`, K085 ; TOM-TYPE-006 pour `==` entre deux valeurs `Unit`, K019)"
question_mark = "opérateur `?` interdit dans une clause : TOM-TYPE-018"
scope = "une clause voit les paramètres de la fonction (+ `result` dans ensures) et les fonctions du fichier ; jamais les `let` du corps (TOM-NAME-001) ; deux clauses ne se mentionnent pas entre elles"
purity = "les clauses font partie de la fonction pour DR-01 : dans une `pure def`, une clause ne peut appeler que des fonctions pures, sinon TOM-TYPE-013 ; dans une fonction non pure, une clause peut appeler n'importe quelle fonction"
generic = "clauses vérifiées une fois, paramètres de type abstraits, comme le corps ([generics]) : `result` y a le type `T` ; `ensures result == x` dans une fonction générique est TOM-TYPE-001, comme toute opération sur une valeur de type T"
evaluation = "requires à l'entrée avant le corps, ensures à chaque sortie (return, return sans valeur, fin implicite Unit, retour anticipé par `?`) avec `result` lié à la valeur rendue ; chaque clause est évaluée exactement une fois par appel, dans l'ordre du source ; chaque appel (chaque activation récursive) vérifie ses propres contrats ; une erreur d'exécution levée pendant l'évaluation d'une clause est levée avec son propre code"
violation = "clause fausse : erreur d'exécution fatale TOM-RUN-011 (code dédié, alloué en 0.4 — TOM-RUN-003 n'est pas réutilisé), code de sortie 101 ; position = mot-clé requires/ensures de la clause violée"
obligations = "une obligation par clause (fonction générique : une par clause, sur la définition) ; statuts PROVED, RUNTIME_CHECKED (défaut en 0.4), FAILED, UNKNOWN (non produit en 0.4) ; niveaux P0 à P5 = présentation seulement (P0 FAILED, P1 UNKNOWN, P2 RUNTIME_CHECKED requires, P3 RUNTIME_CHECKED ensures, P4 PROVED requires, P5 PROVED ensures)"
prover = "R1 évaluation constante (littéraux Int/UInt/Bool seulement ; débordement ou division par zéro en constante : ni PROVED ni FAILED), R2 intervalles sur Int (expressions linéaires seulement ; pas d'UInt, pas de multiplication/division), R3 conditions d'un `if` englobant (par sortie, sans réaffectation entre la condition et la sortie ; ni while ni match) ; composition and/or/not ; ne prouve JAMAIS : flottants/NaN, chaînes, tableaux, appels de fonctions, effets de bord, aliasing/mutation, while, match, type T abstrait, sortie par `?` mentionnant `result`"


# ======================================================================
# 0.5 — Modules, lambdas, traits, égalité (DR-07, DR-02 partie 2,
# DR-13 part 0.5 ; OD-068 à OD-073)
# ======================================================================

[modules]                        # DR-07 option A, OD-070
status = "ratified-2026-12-09"
rule = "un fichier = un module ; « import a.b.c » en tête de fichier (TOM-PARSE-010 sinon) charge a/b/c.tom relatif au fichier important, puis à défaut relatif à la racine du projet (OD-075) ; « import std.<nom> » charge un module embarqué de la bibliothèque standard ; alias = dernier segment ; noms étrangers toujours qualifiés (alias.nom) ; seuls les noms « pub » sont accessibles (TOM-NAME-006) ; module introuvable TOM-NAME-007 ; cycle TOM-NAME-008 ; alias déjà pris TOM-NAME-009 ; double import du même module admis, sans effet"
visibility = "un type « pub » expose son constructeur, ses champs et ses variants ; les fonctions et types non « pub » sont invisibles des autres modules ; « main » n'est jamais importé et doit être dans le fichier d'entrée"
identity = "un type utilisateur est identifié par (module, nom) : deux modules peuvent déclarer chacun un type « Point » sans collision ; dans les messages, un type étranger s'écrit « module.Nom »"
project_file = "tom.toml (OD-070) : champs name, version, entry (chaînes) ; facultatif ; mal formé : TOM-BUILD-003"

[function_types]                 # OD-071
status = "decided-2026-12-09"
syntax = "fn(P1, P2) -> R ; fn() -> R pour zéro paramètre ; « fn » est un mot-clé actif en position de type seulement"
semantics = "une valeur de type fonction est une fermeture : fonction nommée référencée sans appel, ou lambda ; l'appel se fait par la syntaxe d'appel ordinaire sur la valeur ; arité et types vérifiés statiquement"
comparable = false               # == sur un type fonction : TOM-TYPE-001
layout_c = "par signature distincte : struct { R (*call)(void *env, P1, P2); void *env; } ; env = captures par valeur, NULL pour une fonction nommée"

[lambdas]                        # DR-13, OD-071
status = "decided-2026-12-09"
syntax = "x => expression ; (x, y) => expression ; () => expression ; paramètres annotés admis : (x: Int) => ..."
inference = "sans annotation, les types des paramètres sont inférés du type fonction attendu par le contexte (paramètre de type fonction d'une fonction appelée, annotation d'un « let », type de retour de la fonction englobante) ; sans type attendu : TOM-TYPE-020 ; le type de retour de la lambda est le type de son expression, confronté au type attendu"
captures = "lexicales, par valeur : la valeur de chaque nom capturé est figée à la création de la lambda ; un nom capturé est immuable dans la lambda (l'affecter : TOM-MUT-001) ; capturer une variable « let mut » fige sa valeur courante ; les captures Array/String sont retenues (compteur +1) et jamais relâchées (limite mémoire, comme les temporaires) ; aucune forme de capture mutable en 0.5"
purity = "le corps est vérifié au point de définition avec les règles de la fonction englobante ; appeler une valeur fonction dans une « pure def » : TOM-TYPE-013, sauf lambda littérale ou fonction nommée pure (la pureté d'une valeur reçue est inconnue)"
generic_reference = "une fonction générique ne peut pas être référencée comme valeur sans spécialisation ; « f[T] » comme valeur n'est pas admis en 0.5 (limite) : passer par une lambda « x => f[T](x) »"

[traits]                         # DR-02 partie 2, DR-13, OD-068, OD-072
status = "decided-2026-12-09"
decl = "[pub] trait Nom: puis des signatures indentées « def nom(params) -> Type » sans corps ; « pure def » admis en signature (l'implémentation doit alors être « pure ») ; un trait sans signature est TOM-PARSE-008"
self = "« Self » désigne le type receveur dans les signatures et les implémentations ; ailleurs : TOM-TYPE-006"
impl = "[pub] impl[T, ...] Nom for Type: puis les définitions complètes ; le nom du trait peut être qualifié (module.Nom) ; l'implémentation doit définir exactement les méthodes de la signature, après substitution de Self et des paramètres de l'impl (manquante, en trop ou de type différent : TOM-TYPE-019)"
conflict = "deux implémentations du même couple (trait, type) dans le programme : TOM-NAME-010"
orphan = "l'implémentation doit être dans le module du trait ou dans celui du type (TOM-NAME-011 sinon) ; les types primitifs, Option, Result et Array appartiennent au module racine « std » : leurs implémentations vivent dans la bibliothèque standard, ou dans le module d'un trait utilisateur"
call = "appel comme une fonction ordinaire, par le nom de la méthode ; résolution statique par le type du premier argument ; aucune implémentation applicable, ou ambiguïté entre deux traits ayant chacun une implémentation pour ce type : TOM-TYPE-019 ; un nom de fonction ordinaire (hors trait) garde la priorité sur les méthodes de trait"
bounds = "paramètre de type « [T: Trait] » : dans le corps générique, les méthodes du trait borne sont appelables sur les valeurs de type T ; à la spécialisation, l'implémentation doit exister pour le type concret (TOM-TYPE-019 au point d'appel sinon)"
display = "trait Affichable (std.text) : méthode « affiche(x: Self) -> String » ; fonction std.text.vers_chaine[T: Affichable](x: T) -> String ; pas d'interpolation de chaînes (OD-022 inchangé)"

[equality_0_5]                   # OD-069 n°4, OD-073
status = "decided-2026-12-09"
rule = "== et != définis sur enum, struct, Array[T], Option[T], Result[T, E] si tous les composants sont comparables ; comparables : Int, UInt, Float (IEEE-754), Bool, String, et récursivement ces composites ; non comparables : Unit (TOM-TYPE-006), types fonction (TOM-TYPE-001), IoError, ParseError, paramètre de type abstrait (TOM-TYPE-001)"
semantics = "enum : même variant et charges égales ; struct : champs égaux dans l'ordre de déclaration ; Array : même longueur, éléments égaux dans l'ordre ; Option/Result : même constructeur et charge égale ; != est la négation de =="
ordering = "les opérateurs d'ordre (<, <=, >, >=) restent refusés sur les composites"
contracts = "dans une clause de contrat, l'égalité suit les mêmes règles ; le prouveur ne prouve aucune obligation contenant une égalité composite (RUNTIME_CHECKED au mieux)"

[stdlib_0_5]                     # mission 0.5 : bibliothèque standard en TOM
status = "decided-2026-12-09"
modules = ["std.text", "std.collections", "std.io", "std.time"]
note = "Sources TOM dans stdlib/, embarquées dans tomc ; signatures dans spec/stdlib-api.toml [stdlib_0_5]. Instant et Duration sont des struct de std.time (champ unique ns: Int), plus des types déclarés seulement."

# ======================================================================
# 1.3 — FFI (OD-097 ; spécification complète : spec/ffi.md)
# ======================================================================

[primitive.Byte]                 # OD-097, 1.3 — spec/ffi.md §3.2 (FFI-C-03 à FFI-C-09)
bits = 8
signed = false
status = "specified-2026-12-11"
note = "Type scalaire d'infrastructure FFI : entier non signé 8 bits (0 à 255). Opérations : égalité et comparaisons seulement, aucune arithmétique (TOM-TYPE-001 sinon), aucune conversion implicite. Aucun littéral propre : les valeurs viennent du prélude (int_to_byte / byte_to_int), des lectures de tableaux et de champs, et des appels extern. Admis partout où un scalaire l'est : variables, champs de struct TOM, Array[Byte] (éléments d'un octet). Correspondance C : uint8_t ; LLVM : i8. Hors sous-ensemble TOM-SH : tomc-sh le refuse (TOM-BUILD-005), comme la FFI."

[ffi_conversions]                # OD-097, 1.3 — spec/ffi.md FFI-C-06 et FFI-E-17
status = "specified-2026-12-11"
prelude = ["int_to_byte(Int) -> Byte", "byte_to_int(Byte) -> Int"]
prelude_regime = "fonctions ordinaires du prélude, pures, appelables partout (ce ne sont pas des fonctions FFI) ; int_to_byte est vérifiée : argument hors de [0, 255] : TOM-RUN-012 ; byte_to_int est totale"
ffi_functions = ["cstr_to_string(CString) -> String", "str_as_cstr(String) -> CString"]
ffi_functions_regime = "fonctions FFI : appelables uniquement dans un bloc « unsafe: » (TOM-TYPE-021 sinon, même régime que les appels extern) ; cstr_to_string copie jusqu'au premier NUL ; str_as_cstr rend un pointeur emprunté sur les octets de la chaîne, valide tant que la chaîne vit"

[ffi.CString]                    # OD-097, 1.3 — spec/ffi.md §5.4 (FFI-E-16 à FFI-E-18)
status = "specified-2026-12-11"
note = "Type FFI : vue d'une chaîne C terminée par NUL ; correspondance C : const char * unique, emprunté. Admis uniquement en signature extern/export (paramètre et retour) et comme opérande des conversions [ffi_conversions] ; non admis comme type de variable, de champ ou d'élément de tableau (TOM-TYPE-030 hors signature, TOM-TYPE-023 en signature extern). Un CString rendu par C est emprunté à C : TOM ne le libère jamais."

[ffi.opaque]                     # OD-097, 1.3 — spec/ffi.md §5.1 (FFI-E-01 à FFI-E-06)
status = "specified-2026-12-11"
decl = "« extern type Nom », au niveau fichier, dans un module « unsafe module » seulement (sinon TOM-TYPE-022) ; forme mal formée : TOM-PARSE-013 ; nom redéfini : TOM-NAME-005"
semantics = "valeur = pointeur C opaque ; représentation C11 générée : typedef struct tom_opaque_Nom *Nom (pointeur vers une structure incomplète distincte par type) ; au niveau ABI : un pointeur (LLVM : ptr). Admis : paramètres et retours extern/export, variables, champs de struct TOM, Option[Nom] en signature extern/export (NULL ↔ None dans les deux sens). Aucune gestion de durée de vie par TOM. Seule opération : == / != (comparaison de pointeurs) et passage en argument ; toute autre opération : TOM-TYPE-001. Création uniquement via extern (retour ou paramètre out)."

[ffi.extern_struct]              # OD-097, 1.3 — spec/ffi.md §5.2 (FFI-E-07 à FFI-E-13)
status = "specified-2026-12-11"
decl = "« extern struct Nom: » suivi de champs indentés « nom: Type », au moins un champ, dans un module « unsafe module » seulement (sinon TOM-TYPE-022) ; forme mal formée ou sans champ : TOM-PARSE-013"
fields = "types de champs admis : Int, UInt, Float, Bool, Byte, type opaque, extern struct (imbrication par valeur) ; types fonction, Array, String, CString, Option, Result et types utilisateur ordinaires interdits comme champs : TOM-TYPE-030"
representation = "boîte sur le tas : en-tête à compteur de références géré par le runtime, puis les champs en disposition C de la plateforme (ordre de déclaration, alignement naturel ; champs de bits et packed exclus) ; aides publiques tom_ffi_alloc / tom_ffi_free déclarées dans l'en-tête généré (--header)"
value_semantics = "sémantique de RÉFÉRENCE (écart documenté avec les struct TOM, confiné au monde unsafe) : la copie d'une variable partage le stockage. Construction positionnelle comme les struct TOM : « Nom() » (boîte zéro) ou « Nom(v1, ..., vn) » (tous les champs, dans l'ordre de déclaration) ; aucun littéral à accolades. Accès aux champs (lecture/écriture) uniquement dans un bloc « unsafe: » (TOM-TYPE-021 sinon). En signature extern/export : passage par pointeur (Nom*) ; retour par valeur interdit (TOM-TYPE-023 / TOM-TYPE-034) — utiliser un paramètre out"

[ffi.modes]                      # OD-097, 1.3 — spec/ffi.md §6 (FFI-F-01 à FFI-F-09)
status = "specified-2026-12-11"
note = "Préfixes de paramètre des déclarations extern/export seulement : (défaut) emprunt lecture, durée de l'appel, pointeur const pour Array/String/extern struct ; « mut » emprunt mutable durée d'appel ; « owned » transfert de propriété à C (opaques et extern struct seulement) ; « out » paramètre écrit par C (scalaires, opaques, Option[opaque], extern struct). Matrice mode × type normative : spec/ffi.md §6.5 ; mode incompatible : TOM-TYPE-031 ; argument d'un paramètre out non conforme (doit être le nom d'une variable locale « let mut ») : TOM-TYPE-032."

```


---

## Fichier normatif : zeta.md
# TOM ZÊTA — Spécification formelle (phase 2)

**Statut :** spécification du jalon ZÊTA (touche finale, post-1.0),
rédigée à partir du cahier des charges de Thomas (18 parties,
`docs/proposals/TOM-ZETA-cahier-des-charges.md`) et de l'audit de
phase 1 (`docs/proposals/ZETA-audit-phase1.md`, conflits C-01 à
C-18). Les décisions D-01 à D-12 de l'audit sont tranchées dans
`spec/OPEN_DECISIONS.md` (OD-082 à OD-093), par Muse, sur
délégation de Thomas (autonomie complète accordée le 2026-12-09).
En cas d'écart entre le cahier des charges et la présente
spécification, la présente spécification fait foi : chaque écart
renvoie au conflit de l'audit qu'il résout.

**Principe directeur.** Les fonctions restent les unités de
transformation, les traits les unités d'abstraction, les monades
les outils de composition fonctionnelle ; les zêtas sont les unités
de **composition architecturale** : des calculs déclarés, typés,
contextualisés, à effets déclarés, composables et exécutables
explicitement. Les zêtas sont **facultatives** : un programme TOM
classique ne nécessite ni le runtime Zêta ni aucune de ces
constructions (§11).

---

## 1. Déclaration d'une zêta

```tom
zeta normalize_email(email: String) -> String:
    requires byte_len(email) > 0
    let cleaned = to_lower_ascii(trim_ascii(email))
    ensures byte_len(result) > 0
    return cleaned
```

- Le mot-clé `zeta` (actif, D-03/OD-084) introduit une déclaration
  de niveau fichier, au même titre que `def`. La signature suit
  les mêmes règles qu'une fonction : paramètres typés, type de
  retour facultatif (`Unit` par défaut), `pub` facultatif.
- Le corps est un bloc indenté ordinaire. Le retour se fait par
  **`return`** (D-01/OD-082, cohérent avec OD-038) ; il n'existe
  pas de `yield`.
- **En v1, une zêta a exactement un paramètre** : son entrée, que
  la composition transmet de valeur en valeur. Une déclaration à
  zéro ou plusieurs paramètres est rejetée (TOM-TYPE-028) ; un
  calcul à plusieurs entrées passe par un `struct` d'entrée.
- Les clauses `requires`/`ensures` (DR-08) s'appliquent sans
  changement : mêmes nœuds, mêmes obligations, même prouveur, même
  rapport `--contracts`, même violation TOM-RUN-011. `result` est
  lié dans `ensures` comme pour une fonction.
- **Pas de zêtas génériques en v1** (D-10/OD-091) : une déclaration
  `zeta f[T](...)` est rejetée (TOM-TYPE-028).
- Une zêta n'est **pas** une fonction : elle ne peut pas être
  appelée directement (`normalize_email("x")` est une erreur de
  typage, TOM-TYPE-028), ni prise comme valeur `fn(...)`. Elle
  s'exécute uniquement par la forme `run` (§5), directement ou via
  une composition (§4).

## 2. Clauses de tête de corps : `context` et `effects`

Comme les contrats (TOM-PARSE-009), les clauses `context` et
`effects` sont des **instructions de tête de corps**, propres aux
corps de zêtas, placées avant toute autre instruction, dans
n'importe quel ordre relatif avec `requires`/`ensures`. Une clause
`context` ou `effects` hors d'un corps de zêta, ou après une
instruction, est **TOM-PARSE-012**.

```tom
zeta find_user(id: Int) -> Result[User, DbError]:
    context db: Database
    effects Database
    return db_find(db, id)
```

### 2.1 Clause `context`

`context nom: Type` déclare une **ressource** requise par la zêta.
Plusieurs clauses `context` sont admises ; chacune déclare une ou
plusieurs ressources séparées par des virgules
(`context db: Database, config: Config`). Dans le corps, chaque
ressource est un nom **immuable** en portée, de type déclaré, au
même titre qu'un paramètre. Un nom de ressource qui entre en
collision avec un paramètre ou une autre ressource suit les règles
ordinaires de redéclaration (passe 3).

La **signature de contexte** d'une zêta est l'ensemble de ses
ressources, représenté en forme normale **triée par nom** : deux
signatures égales par contenu sont le même objet interne, quelle
que soit l'ordre de déclaration.

### 2.2 Clause `effects`

`effects Cat1, Cat2, ...` déclare l'ensemble des catégories
d'effets de la zêta. L'ensemble des catégories est **fermé**
(D-09/OD-090) : `Pure`, `IO`, `State`, `Database`, `Network`,
`Unsafe`. Règles :

- `Pure` signifie « aucun effet » et ne peut pas être combiné à
  une autre catégorie (TOM-TYPE-029 sinon).
- Une catégorie inconnue est TOM-TYPE-029.
- Plusieurs clauses `effects` sont admises ; leurs ensembles
  s'unissent.
- **Sans clause `effects`, la zêta est `Pure`** (défaut le plus
  strict).
- La vérification est définie au §7.

## 3. Référence de zêta et type `Zeta`

L'expression `zeta nom` (référence de zêta) désigne la zêta
déclarée `nom`, **sans l'exécuter**. La forme qualifiée
`zeta alias.nom` désigne une zêta publique d'un module importé.
Si `nom` ne désigne pas une déclaration de zêta, c'est
**TOM-NAME-012**.

Le type d'une référence est le **type Zeta** de la zêta :

```
Zeta[Input, Output]   — avec signature de contexte et effets attachés
```

Représentation (D-07/OD-088, hybride) : une **sorte de type
dédiée** au typage (entrée, sortie, signature de contexte internée
en forme normale, masque d'effets), et **aucune représentation
runtime** : les valeurs de type Zeta sont des objets de
compilation, éliminés par l'abaissement statique (§5, §9). Le nom
affiché d'un type Zeta est `Zeta[Input, Output]`.

Une valeur de type Zeta n'est légale que :

- comme opérande d'une composition (§4) ;
- comme premier argument de `run` (§5) ;
- comme valeur d'un `let` immuable local, ensuite utilisée dans
  l'une des deux formes ci-dessus ;
- comme membre droit d'une déclaration `chain` (§4.3).

Tout autre usage — paramètre ou retour de fonction, élément de
tableau, champ de struct, `let mut`, affectation, comparaison — est
**TOM-TYPE-028**. En particulier, une fonction ne peut ni recevoir
ni rendre une valeur Zeta en v1 : la composition est statique.

## 4. Composition

### 4.1 Composition séquentielle `>>`

`a >> b`, où `a : Zeta[I1, O1]` et `b : Zeta[I2, O2]`, exige
`O1 == I2` (égalité exacte des types internés, aucune conversion
implicite), sinon **TOM-TYPE-025**. Le résultat est
`Zeta[I1, O2]`, de contexte la **fusion** des deux contextes (§6)
et d'effets l'**union** des deux ensembles d'effets.

`>>` est un opérateur binaire de **précédence 25** (entre `and`
20 et les comparaisons 30), **associatif à gauche**
(D-04/OD-085) : `a >> b >> c` se lit `(a >> b) >> c`. Les jetons
`>>` et `>>?` sont des jetons uniques du lexer (plus long
préfixe, avant `>` et `>=`).

### 4.2 Composition avec propagation `>>?`

`a >>? b` exige que la sortie de `a` soit `Option[T]` ou
`Result[T, E]`, et que l'entrée de `b` soit exactement `T`, sinon
**TOM-TYPE-025**. Le résultat suit la règle du `flat_map` (DR-13) :
si la sortie `O2` de `b` est déjà un `Option[O2']` (respectivement
un `Result[O2', E]` de même erreur `E`), le résultat est
`Zeta[I1, O2]` tel quel — les étapes qui rendent elles-mêmes un
`Option`/`Result` s'enchaînent donc sans imbrication ; sinon le
résultat est `Zeta[I1, Option[O2]]` ou `Zeta[I1, Result[O2, E]]`.
L'erreur `E` est conservée telle quelle (aucune conversion
d'erreur implicite ; les conversions passent par
`map_error_result`, DR-13).

Sémantique : `a >>? b` est **équivalent** au `flat_map` de DR-13
appliqué à la sortie de `a` — si `a` produit `None` ou `Err(e)`,
`b` n'est **pas exécutée** et la valeur d'arrêt devient le
résultat de la chaîne, convertie au type de sortie de la chaîne.
Il n'existe aucun mécanisme de propagation concurrent : `>>?` se
désucre sur les règles monadiques de DR-13 (C-17 de l'audit).

`>>` et `>>?` se mélangent librement dans une chaîne ; chaque
opérateur est vérifié avec sa propre règle.

### 4.3 Déclaration de chaîne au niveau fichier

(D-08/OD-089.) Une **déclaration de chaîne** nomme une composition
au niveau fichier :

```tom
chain registration = zeta normalize_email >> zeta validate_email >> zeta create_user
```

- `chain` est un mot-clé actif ; la déclaration est un `top_decl`.
- Le membre droit doit être de type Zeta (TOM-TYPE-028 sinon).
- Le nom de la chaîne est ensuite utilisable partout où une
  valeur Zeta est légale (§3), y compris qualifié
  (`alias.registration`) si la déclaration est `pub`.
- Une chaîne qui se référence elle-même, directement ou par un
  cycle de chaînes, est **TOM-TYPE-025**.
- Une chaîne déclarée n'exécute rien : seule la forme `run`
  exécute (§5).

## 5. Exécution : la forme `run`

L'exécution est **explicite** et seulement par la forme spéciale
`run` (D-02/OD-083 : pas de méthodes ; `run` est une forme du
langage, pas une fonction du prélude — une fonction utilisateur
nommée `run` la masque, ce qui est déconseillé et documenté) :

```tom
let user = run(registration, raw_email)
let found = run(zeta find_user, 42, db = connexion)
```

- `run(chaine, entrée)` : le premier argument doit être de type
  Zeta (TOM-TYPE-027 sinon) ; le second doit avoir exactement le
  type d'entrée de la chaîne (TOM-TYPE-027 sinon). Le type du
  résultat est le type de sortie de la chaîne, déterminé
  statiquement.
- **Injection de contexte** : si le contexte fusionné de la
  chaîne est non vide, chaque ressource est fournie par un
  argument nommé `nom = expression` après l'entrée. L'ensemble
  des noms fournis doit être **exactement** la signature fusionnée :
  ressource manquante, nom inconnu ou type incompatible sont
  **TOM-TYPE-027** (le diagnostic nomme la ressource). Si le
  contexte est vide, aucun argument nommé n'est admis.
  L'injection est donc explicite, sans variable globale ni valeur
  par défaut implicite (CdC §11–13 ; la forme à accolades
  `context { ... }` du cahier des charges est écartée par D-05 :
  TOM n'a pas d'accolades).
- `run` peut apparaître dans tout corps de fonction ou de zêta.
  Dans un `pure def`, la chaîne exécutée doit être d'effets
  `Pure` (TOM-TYPE-013 sinon, règle DR-01 ordinaire). Dans un
  corps de zêta, les effets de la chaîne doivent être inclus dans
  les effets déclarés de la zêta englobante (§7).

## 6. Fusion des contextes

La fusion de deux signatures de contexte est l'union par nom :

- même nom, même type : une seule ressource ;
- même nom, types différents : **TOM-TYPE-026** ;
- la signature fusionnée est en forme normale triée par nom,
  donc `A >> B` et toute parenthésisation équivalente ont la même
  signature de contexte.

Il n'existe ni contexte implicite, ni ressource optionnelle, ni
héritage de contexte : ce qui n'est pas déclaré n'existe pas.

## 7. Effets : vérification et propagation

L'ensemble d'effets **utilisés** par le corps d'une zêta est
calculé statiquement :

- appel d'une fonction ou d'un builtin **impur** (classification
  DR-01 existante) : `IO` ;
- présence d'un bloc `unsafe:` dans le corps : `Unsafe` (les
  règles FFI existantes continuent de s'appliquer à l'intérieur du
  bloc : TOM-TYPE-021/022/023) ;
- `run(chaine, ...)` dans le corps : les effets de la chaîne ;
- `State`, `Database`, `Network` : **aucune construction du
  langage ne les produit en v1** (il n'existe ni état global, ni
  stdlib base de données ou réseau) ; ce sont des catégories
  **déclaratives** : elles se déclarent, se propagent par
  composition et figurent dans le graphe, sans être exigées par un
  corps. Cette limite est assumée (C-07 de l'audit).

Vérification : les effets utilisés doivent être **inclus** dans
les effets déclarés de la zêta, sinon **TOM-TYPE-024** (le
diagnostic nomme l'effet manquant). Un effet déclaré n'a pas à
être utilisé (pas de diagnostic en v1). Les effets d'une
composition sont l'union des effets des étapes (§4.1) ; un effet
`Unsafe` ne disparaît jamais par composition : l'union le
conserve, il ne devient jamais implicitement sûr.

## 8. Contrats sur les zêtas

Les clauses des zêtas suivent **exactement** le système de
contrats des fonctions (spec/contracts.toml) : statuts PROVED /
RUNTIME_CHECKED / UNKNOWN / FAILED, mêmes règles du prouveur,
contrôle à l'exécution conservé même quand PROVED, rapport
`tomc check --contracts` incluant les clauses des zêtas (la
fonction y est désignée par le nom de la zêta). Aucune obligation
n'est présentée PROVED si elle ne l'est que dynamiquement. Les
postconditions sur `Option`/`Result` bénéficient de l'égalité
structurelle (OD-073) pour l'expression, sans que le prouveur
prouve d'égalité composite (limite 0.4/0.5 inchangée).

## 9. Abaissement et backends

- Chaque déclaration de zêta s'abaisse en **une fonction** du
  backend : paramètres déclarés, puis les ressources de contexte
  dans l'ordre de la forme normale (tri par nom). Les contrats
  sont émis comme pour une fonction.
- Chaque site `run(chaine, entrée, injections...)` s'abaisse en
  une **fonction auxiliaire statique** générée par le backend :
  elle appelle les étapes dans l'ordre, enchaîne les valeurs, et
  court-circuite sur `None`/`Err` aux étapes `>>?`. Aucun
  interpréteur de graphe, aucun descripteur runtime par défaut :
  après compilation, il ne reste que des appels de fonctions.
- Les deux backends (C11 depuis l'AST, LLVM depuis la TOM-IR)
  appliquent le même abaissement ; la parité comportementale est
  testée par le corpus différentiel, comme pour le reste du
  langage. La TOM-IR gagne deux formes : la déclaration de zêta y
  est émise comme une fonction dont les paramètres de contexte
  sont marqués, et `run` y est déjà abaissé en appels (l'IR ne
  connaît pas de nœud Zeta runtime).
- Le bootstrap C11 compile les fondamentaux : les constructions
  ZÊTA font partie du langage complet porté par le bootstrap.
  Le compilateur auto-hébergé `tomc-sh` couvre le sous-ensemble
  TOM-SH (spec/selfhost.md) : ZÊTA en est **hors périmètre** en
  v1, au même titre que les traits, les lambdas et la FFI ; la
  chaîne d'amorçage (stage2.c ≡ stage3.c) n'est pas affectée, les
  sources de tomc-sh n'utilisant pas ZÊTA.

## 10. Trace et graphe (outils)

### 10.1 Zeta Trace

`tomc run --zeta-trace` et `tomc build --zeta-trace`
(D-11/OD-092) : l'instrumentation est **émise à la compilation**
seulement quand le drapeau est présent (aucun coût ni aucune
sortie sinon). Pendant l'exécution d'un `run`, chaque étape
produit sur **stderr** deux lignes au format :

```
zeta-trace: début <nom de l'étape>
zeta-trace: fin <nom de l'étape> statut=ok duree_ns=<entier>
```

`duree_ns` est mesurée par l'horloge monotone du runtime. Une
étape court-circuitée par `>>?` ne produit aucune ligne (elle
n'est pas exécutée) ; une étape dont le contrat est violé produit
sa ligne de début, puis le diagnostic TOM-RUN-011 ordinaire et
l'arrêt du programme (code 101). Aucune valeur du programme
(entrée, sortie, contenu des ressources) n'est jamais tracée :
seuls les noms d'étapes, les statuts et les durées le sont.
Le drapeau est refusé avec les autres commandes (code 2, usage),
comme `--contracts`.

### 10.2 Zeta Graph

`tomc check --zeta-graph dot|json` et
`tomc build --zeta-graph dot|json` écrivent sur **stdout**, après
une compilation réussie, le graphe des zêtas et des chaînes du
programme :

- nœuds : chaque déclaration de zêta (nom, entrée, sortie,
  contexte, effets) et chaque déclaration de chaîne ;
- arêtes : pour chaque chaîne, les étapes dans l'ordre de la
  composition (arête étiquetée `>>` ou `>>?`).

Le format JSON est versionné et déterministe :

```json
{"version": 1,
 "zetas": [{"name": "...", "module": "...", "input": "...",
            "output": "...", "context": [{"name": "...", "type": "..."}],
            "effects": ["IO"]}],
 "chains": [{"name": "...", "module": "...",
             "steps": [{"zeta": "...", "op": ">>"}]}]}
```

L'opérateur porté par une étape est celui qui la relie à
l'étape suivante ; la dernière étape d'une chaîne porte
`"op": null` (aucun opérateur sortant). Dans le format DOT,
chaque arête entre deux étapes consécutives est étiquetée
par le même opérateur ; l'arête reliant une chaîne à sa
première étape ne porte pas d'étiquette.

Le format DOT est un `digraph zeta` équivalent (nœuds pour les
zêtas et les chaînes, arêtes étiquetées par l'opérateur). L'ordre
d'émission est l'ordre des modules puis l'ordre du source :
même programme, même graphe, octet pour octet. Le graphe est un
rapport : il ne modifie ni le binaire ni le résultat du programme.

## 11. Facultativité

Un programme qui ne déclare ni n'utilise aucune construction
ZÊTA compile exactement comme avant : le C (ou l'IR) produit ne
contient **aucun** symbole `tom_zeta` ni auxiliaire d'exécution de
chaîne, et aucun drapeau n'est requis. Cette propriété est testée
(émission du C d'un programme classique et recherche de symboles).

## 12. Lint

Deux avertissements consultatifs (jamais des erreurs) :

- **TOM-LINT-006** : une zêta privée (non `pub`) déclarée dans un
  fichier et jamais référencée dans ce fichier ;
- **TOM-LINT-007** : une ressource de contexte déclarée et jamais
  utilisée dans le corps de sa zêta.

## 13. Diagnostics ZÊTA (récapitulatif)

| Code | Règle |
|---|---|
| TOM-PARSE-012 | clause `context`/`effects` mal placée (hors tête de corps de zêta, ou après une instruction) |
| TOM-NAME-012 | `zeta <nom>` ne désigne pas une déclaration de zêta |
| TOM-TYPE-024 | effet utilisé non déclaré dans le corps d'une zêta |
| TOM-TYPE-025 | composition incompatible (`>>`, `>>?`) ou chaîne cyclique |
| TOM-TYPE-026 | conflit de fusion de contextes (même ressource, types différents) |
| TOM-TYPE-027 | exécution `run` invalide (argument, entrée, injection) |
| TOM-TYPE-028 | valeur Zeta hors composition/exécution ; zêta générique en v1 |
| TOM-TYPE-029 | catégorie d'effet inconnue, ou `Pure` combiné à d'autres catégories |
| TOM-LINT-006 | zêta privée inutilisée (avertissement) |
| TOM-LINT-007 | ressource de contexte inutilisée (avertissement) |

## 14. Exemples (formes corrigées par les décisions)

Les dix exemples pédagogiques du cahier des charges (§41) sont
réécrits contre le prélude et la stdlib réels (C-03 de l'audit) :
fonctions au lieu de méthodes (D-02), `return` au lieu de `yield`
(D-01), `byte_len` au lieu de `.length`, `trim_ascii` /
`to_lower_ascii` de `std.text`. Ils vivent dans `examples/` et
sont compilés et exécutés par la suite de tests : voir
`docs/ZETA.md` (guide) pour leur présentation.

## 15. Hors périmètre v1 (rappel du CdC §XVII)

Pas de HKT ; pas de second système de traits ; pas de runtime
d'orchestration ; pas d'exécution parallèle automatique ; pas de
cache automatique ; pas de variables globales implicites ; pas de
conversions arbitraires ; pas de mutation des captures ; pas
d'interpréteur permanent de graphes ; pas de zêtas génériques
(D-10) ; pas de valeurs Zeta de première classe au runtime (D-07).


---

# CINQUIÈME PARTIE — PROGRAMMES D'EXEMPLE VÉRIFIÉS

_Chaque programme ci-dessous a été compilé et exécuté par tomc 2.0.0 ; quand une sortie attendue existe, elle suit le programme._


---

## Exemple : EXEMPLES/kit/allumettes/main.tom

```tom
# Jeu des allumettes (jeu de nim, variante « qui prend la dernière perd »).
#
# Usage : tomc run examples/allumettes/main.tom -- [maximum] [humain|ordinateur]
#   maximum : nombre maximal d'allumettes du tas (au moins 20 ; 50 par défaut)
#   second argument : qui commence ; s'il manque, le programme le tire au sort.
# Le tas initial est tiré au hasard entre 20 et le maximum.
# Pour rejouer une partie à l'identique : variable d'environnement TOM_SEED.
#
# Réécrit en 0.2 avec break (DR-04) et conversions (DR-03).

def afficher(texte: String):
    stdout_write(texte)

def afficher_nombre(n: Int):
    stdout_write(to_string(n))

# Le tas dessiné : un « | » par allumette, suivi du nombre restant et du
# pourcentage du tas initial (conversions Int -> Float -> String, DR-03).
def dessiner(tas: Int, initial: Int):
    let mut i = 0
    while i < tas:
        afficher("|")
        i += 1
    afficher(" (")
    afficher_nombre(tas)
    afficher(")")
    let pct: Float = int_to_float(tas) / int_to_float(initial) * 100.0
    afficher(" = ")
    afficher(float_to_string(pct))
    afficher(" %)\n")

# Argument n°i converti en entier ; None s'il manque ou n'est pas un entier.
def argument_entier(i: Int) -> Option[Int]:
    let texte = arg(i)?
    match parse_int(texte):
        Ok(n):
            return Some(n)
        Err(_):
            return None

# Rend Some(nombre saisi), Some(0) si la saisie n'est pas un entier,
# None si l'entrée standard est fermée (aucun entier ne sert de valeur spéciale).
def joueur_humain(tas: Int) -> Option[Int]:
    afficher("Il reste ")
    afficher_nombre(tas)
    afficher(" allumette(s). Combien en retirez-vous (1 à ")
    afficher_nombre(min(3, tas))
    afficher(") ? ")
    match stdin_read_line():
        Ok(ligne):
            match parse_int(ligne):
                Ok(n):
                    return Some(n)
                Err(_):
                    return Some(0)
        Err(_):
            return None

def joueur_ordinateur(tas: Int) -> Int:
    return random_int(1, min(3, tas))

def coup_valide(n: Int, tas: Int) -> Bool:
    return n >= 1 and n <= min(3, tas)

def main() -> Int:
    # --- Données du programme
    let mut maximum = 50
    if arg_count() >= 1:
        match argument_entier(0):
            Some(m):
                maximum = m
            None:
                afficher("Le maximum doit être un nombre entier.\n")
                return 2
    if maximum < 20:
        afficher("Le maximum doit valoir au moins 20.\n")
        return 2
    let mut tour_humain = random_int(0, 1) == 0
    if arg_count() >= 2:
        match arg(1):
            Some(qui):
                if qui == "humain":
                    tour_humain = true
                elif qui == "ordinateur":
                    tour_humain = false
                else:
                    afficher("Second argument : humain ou ordinateur.\n")
                    return 2
            None:
                return 2

    let mut tas = random_int(20, maximum)
    let initial = tas
    afficher("Jeu des allumettes : celui qui retire la dernière a perdu.\n")
    afficher("Tas initial : ")
    dessiner(tas, initial)
    if tour_humain:
        afficher("Vous commencez.\n")
    else:
        afficher("L'ordinateur commence.\n")

    # --- Boucle principale : s'arrête quand le tas est vide (DR-04)
    while true:
        let mut n = 0
        if tour_humain:
            while true:
                match joueur_humain(tas):
                    Some(saisie):
                        n = saisie
                    None:
                        afficher("\nEntrée fermée : partie abandonnée.\n")
                        return 3
                if coup_valide(n, tas):
                    break
                afficher("Coup invalide : retirez entre 1 et ")
                afficher_nombre(min(3, tas))
                afficher(" allumette(s).\n")
        else:
            n = joueur_ordinateur(tas)
            assert(coup_valide(n, tas), "l'ordinateur joue un coup valide")
            afficher("L'ordinateur retire ")
            afficher_nombre(n)
            afficher(" allumette(s).\n")
        tas -= n
        dessiner(tas, initial)
        tour_humain = not tour_humain
        if tas == 0:
            break

    # Celui qui vient de jouer a pris la dernière allumette : il a perdu.
    # Le gagnant est celui qui a maintenant la main.
    if tour_humain:
        afficher("L'ordinateur a pris la dernière allumette : vous gagnez !\n")
    else:
        afficher("Vous avez pris la dernière allumette : l'ordinateur gagne.\n")
    return 0

```


---

## Exemple : EXEMPLES/kit/collatz/main.tom

```tom
# Suite de Syracuse : nombre d'étapes pour revenir à 1 ; arithmétique UInt et Float.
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
    let k = etapes(27)
    stdout_write("Syracuse(27) : ")
    if k == 111:
        stdout_write("111 étapes\n")
    let r = sqrt(2.0)
    assert(r * r > 1.999 and r * r < 2.001, "racine de 2")
    return 0

```


---

## Exemple : EXEMPLES/kit/fizzbuzz/main.tom

```tom
# FizzBuzz de 1 à 20.
def ligne(n: Int) -> String:
    if n % 15 == 0:
        return "FizzBuzz"
    elif n % 3 == 0:
        return "Fizz"
    elif n % 5 == 0:
        return "Buzz"
    else:
        return to_string(n)

def main() -> Int:
    let mut i = 1
    while i <= 20:
        stdout_write(ligne(i))
        stdout_write("\n")
        i += 1
    return 0

```


---

## Exemple : EXEMPLES/kit/hello/main.tom

```tom
# Bonjour TOM : affiche une ligne et rend le code de sortie 0.
def main() -> Int:
    stdout_write("Bonjour, TOM !\n")
    return 0

```


---

## Exemple : EXEMPLES/kit/interpreteur/main.tom

```tom
enum Op:
    Add
    Sub
    Mul
    Div

enum Expr:
    Lit(Int)
    Var(String)
    Bin(Op, Array[Expr])

struct Binding:
    name: String
    value: Int

def tete[T](a: Array[T]) -> T:
    return a[0]

def cherche(env: Array[Binding], nom: String) -> Int:
    for b in env:
        if b.name == nom:
            return b.value
    assert(false, "variable absente")
    return 0

def eval(e: Expr, env: Array[Binding]) -> Int:
    match e:
        Lit(n):
            return n
        Var(nom):
            return cherche(env, nom)
        Bin(op, enfants):
            let g = eval(tete[Expr](enfants), env)
            let d = eval(enfants[1], env)
            match op:
                Add:
                    return g + d
                Sub:
                    return g - d
                Mul:
                    return g * d
                Div:
                    return g / d

def affiche(n: Int):
    let _r = stdout_write(to_string(n))
    let _s = stdout_write("\n")

def main() -> Int:
    let env = [Binding("x", 10)]
    let e = Bin(Mul, [Bin(Add, [Lit(2), Lit(3)]), Var("x")])
    affiche(eval(e, env))
    return 0

```


---

## Exemple : EXEMPLES/kit/modules/main.tom

```tom
import util
import std.text
import std.collections
import std.time

# Démonstration multi-modules du jalon 0.5 : imports qualifiés,
# lambda avec capture dans un fold, affichage générique par le trait
# Affichable (sur un Int et sur le type utilisateur util.Point),
# égalité structurelle sur un tableau et sur un struct, et horloge
# monotone (seule une propriété déterministe est affichée).
# Aucun effet de bord fichier : la sortie est entièrement
# déterministe.

def ecrire(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let facteur = 3
    let nombres = [1, 2, 3, 4]
    let total = collections.fold[Int, Int](nombres, 0, (acc, x) => acc + x * facteur)
    ecrire(concat("total=", concat(text.vers_chaine[Int](total), "\n")))
    let p = util.Point(3, 4)
    ecrire(concat("point=", concat(text.vers_chaine[util.Point](p), "\n")))
    ecrire(concat("somme=", concat(to_string(util.somme(p)), "\n")))
    let memes_nombres = nombres == [1, 2, 3, 4]
    let meme_point = util.Point(3, 4) == p
    ecrire(concat("tableaux-egaux=", concat(bool_to_string(memes_nombres), "\n")))
    ecrire(concat("points-egaux=", concat(bool_to_string(meme_point), "\n")))
    let renverse = collections.reverse[Int](nombres)
    ecrire(concat("inverse-tete=", concat(to_string(renverse[0]), "\n")))
    ecrire(concat("repete=", concat(text.repeat("ab", 3), "\n")))
    let debut = time.now()
    let ecoule = time.elapsed_since(debut)
    ecrire(concat("ecoule>=0: ", concat(bool_to_string(time.duration_ns(ecoule) >= 0), "\n")))
    return 0

```


---

## Exemple : EXEMPLES/kit/modules/util.tom

```tom
import std.text

# Module local de démonstration : un type public Point, ses fonctions
# publiques, une implémentation du trait std.text.Affichable pour
# Point (licite : ce module possède le type), et une fonction non
# publique, code_interne, réservée à ce module.

pub struct Point:
    x: Int
    y: Int

pub def somme(x: Point) -> Int:
    return x.x + x.y

pub def deplace(p: Point, dx: Int, dy: Int) -> Point:
    return Point(p.x + dx, p.y + dy)

def code_interne() -> Int:
    return 7

impl text.Affichable for Point:
    pure def affiche(x: Point) -> String:
        return concat("(", concat(to_string(x.x), concat(", ", concat(to_string(x.y), ")"))))

```


---

## Exemple : EXEMPLES/kit/primes/main.tom

```tom
# Nombres premiers inférieurs à 100 (division d'essai) et récursion mutuelle.
def est_premier(n: Int) -> Bool:
    if n < 2:
        return false
    let mut d = 2
    while d * d <= n:
        if n % d == 0:
            return false
        d += 1
    return true

def pair(n: Int) -> Bool:
    if n == 0:
        return true
    return impair(n - 1)

def impair(n: Int) -> Bool:
    if n == 0:
        return false
    return pair(n - 1)

def main() -> Int:
    let mut n = 2
    let mut total = 0
    while n < 100:
        if est_premier(n):
            stdout_write(to_string(n))
            stdout_write(" ")
            total += 1
        n += 1
    stdout_write("\n")
    assert(total == 25, "il y a 25 nombres premiers sous 100")
    assert(pair(10) and impair(7), "récursion mutuelle")
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-base-de-donnees/main.tom

```tom
# ZÊTA — base de données simulée : la « base » est une ressource de
# contexte (un struct porteur de données), jamais un global.
struct Base:
    prix_unitaire: Int
    stock: Int

zeta commande(q: Int) -> Result[Int, String]:
    context base: Base
    if q > base.stock:
        return Err("rupture")
    return Ok(q * base.prix_unitaire)

zeta facture(total: Int) -> String:
    return concat("total: ", concat(to_string(total), " EUR"))

def main() -> Int:
    let r = run(zeta commande >>? zeta facture, 3, base = Base(10, 5))
    match r:
        Ok(s):
            let _r = stdout_write(concat(s, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-fichiers/main.tom

```tom
# ZÊTA — fichiers simulés : un « fichier » est un struct en mémoire ;
# la chaîne compte ses lignes puis formate un résumé.
struct Fichier:
    nom: String
    lignes: Int

zeta verifie(f: Fichier) -> Result[Fichier, String]:
    if byte_len(f.nom) == 0:
        return Err("sans nom")
    return Ok(f)

zeta resume(f: Fichier) -> String:
    return concat(f.nom, concat(": ", concat(to_string(f.lignes), " lignes")))

def main() -> Int:
    let r = run(zeta verifie >>? zeta resume, Fichier("notes.txt", 12))
    match r:
        Ok(s):
            let _r = stdout_write(concat(s, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-injection-contexte/main.tom

```tom
# ZÊTA — injection de contexte : deux ressources, fusionnées par la
# composition et fournies nommément à « run ».
struct Config:
    facteur: Int

struct Seuil:
    minimum: Int

zeta scale(x: Int) -> Int:
    context cfg: Config
    return x * cfg.facteur

zeta borne(x: Int) -> Int:
    context seuil: Seuil
    if x < seuil.minimum:
        return seuil.minimum
    return x

def main() -> Int:
    let r = run(zeta scale >> zeta borne, 4, cfg = Config(3), seuil = Seuil(20))
    let _r = stdout_write(concat(to_string(r), "\n"))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-math/main.tom

```tom
# ZÊTA — mathématiques : une chaîne de calculs purs.
# ((x + 1) * 2)^2 pour x = 3 donne 64.
zeta plus_un(x: Int) -> Int:
    return x + 1

zeta double(x: Int) -> Int:
    return x * 2

zeta carre(x: Int) -> Int:
    return x * x

chain calcul = zeta plus_un >> zeta double >> zeta carre

def main() -> Int:
    let r = run(calcul, 3)
    let _r = stdout_write(concat(to_string(r), "\n"))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-multi-dependances/main.tom

```tom
# ZÊTA — multi-dépendances : une chaîne en réutilise une autre ; le
# même maillon sert dans deux chaînes différentes.
zeta double(x: Int) -> Int:
    return x * 2

zeta plus_un(x: Int) -> Int:
    return x + 1

chain base = zeta double >> zeta plus_un
chain etendue = base >> zeta double
chain autre = base >> zeta plus_un

def main() -> Int:
    let a = run(etendue, 10)
    let b = run(autre, 10)
    let _r = stdout_write(concat(to_string(a), concat(" ", concat(to_string(b), "\n"))))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-option/main.tom

```tom
# ZÊTA — Option : la recherche échoue proprement avec None.
zeta indice(x: Int) -> Option[Int]:
    if x >= 0 and x < 5:
        return Some(x * 10)
    return None

zeta etiquette(v: Int) -> String:
    return concat("valeur ", to_string(v))

def main() -> Int:
    let a = run(zeta indice >>? zeta etiquette, 3)
    match a:
        Some(s):
            let _r = stdout_write(concat(s, "\n"))
        None:
            let _r = stdout_write("absent\n")
    let b = run(zeta indice >>? zeta etiquette, 9)
    match b:
        Some(s):
            let _s = stdout_write(concat(s, "\n"))
        None:
            let _s = stdout_write("absent\n")
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-pipeline/main.tom

```tom
# ZÊTA — pipeline de texte avec la bibliothèque standard.
import std.text

zeta propre(s: String) -> String:
    return text.trim_ascii(s)

zeta minuscules(s: String) -> String:
    return text.to_lower_ascii(s)

zeta souligne(s: String) -> String:
    return concat(s, concat("\n", "----------"))

def main() -> Int:
    let r = run(zeta propre >> zeta minuscules >> zeta souligne, "  TOM ZÊTA  ")
    let _r = stdout_write(concat(r, "\n"))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-result/main.tom

```tom
# ZÊTA — Result : division protégée, erreur propagée par « >>? ».
zeta divise(x: Int) -> Result[Int, String]:
    if x == 0:
        return Err("division par zéro")
    return Ok(100 / x)

zeta double(x: Int) -> Int:
    return x * 2

def main() -> Int:
    let a = run(zeta divise >>? zeta double, 5)
    match a:
        Ok(v):
            let _r = stdout_write(concat(to_string(v), "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-utilisateurs/main.tom

```tom
# ZÊTA — utilisateurs : normaliser, valider, enrichir (esprit du CdC).
import std.text

struct Utilisateur:
    nom: String
    age: Int

zeta nettoie(u: Utilisateur) -> Utilisateur:
    return Utilisateur(text.trim_ascii(u.nom), u.age)

zeta valide(u: Utilisateur) -> Result[Utilisateur, String]:
    if byte_len(u.nom) == 0:
        return Err("nom vide")
    if u.age < 0:
        return Err("âge négatif")
    return Ok(u)

zeta presente(u: Utilisateur) -> String:
    return concat(u.nom, concat(" (", concat(to_string(u.age), " ans)")))

def main() -> Int:
    let r = run(zeta nettoie >> zeta valide >>? zeta presente, Utilisateur("  Ada  ", 36))
    match r:
        Ok(s):
            let _r = stdout_write(concat(s, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0

```


---

## Exemple : EXEMPLES/kit/zeta-validation/main.tom

```tom
# ZÊTA — validation : « >>? » propage la première erreur rencontrée.
zeta non_vide(s: String) -> Result[String, String]:
    if byte_len(s) == 0:
        return Err("vide")
    return Ok(s)

zeta assez_long(s: String) -> Result[String, String]:
    if byte_len(s) < 3:
        return Err("trop court")
    return Ok(s)

zeta normalise(s: String) -> String:
    return concat("[", concat(s, "]"))

def main() -> Int:
    let a = run(zeta non_vide >>? zeta assez_long >>? zeta normalise, "tom")
    match a:
        Ok(v):
            let _r = stdout_write(concat(v, "\n"))
        Err(e):
            let _r = stdout_write(concat("erreur: ", concat(e, "\n")))
    let b = run(zeta non_vide >>? zeta assez_long >>? zeta normalise, "go")
    match b:
        Ok(v):
            let _s = stdout_write(concat(v, "\n"))
        Err(e):
            let _s = stdout_write(concat("erreur: ", concat(e, "\n")))
    return 0

```


---

## Exemple : EXEMPLES/selfhost/args.tom

```tom
# Corpus auto-hébergement — arguments du programme.
def out(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    out(concat(to_string(arg_count()), "\n"))
    let mut i = 0
    while i < arg_count():
        match arg(i):
            Some(a):
                out(concat(a, "\n"))
            None:
                out("?\n")
        i += 1
    match arg(99):
        Some(a):
            out(a)
        None:
            out("pas-d-arg-99\n")
    return 0

```

Sortie attendue :

```
3
alpha
beta
gamma
pas-d-arg-99
```


---

## Exemple : EXEMPLES/selfhost/arith.tom

```tom
# Corpus auto-hébergement — arithmétique vérifiée, comparaisons, unaires.
def out(s: String):
    let _r = stdout_write(s)

def ligne(n: Int):
    out(concat(to_string(n), "\n"))

def main() -> Int:
    ligne(7 + 5)
    ligne(7 - 12)
    ligne(6 * 7)
    ligne(17 / 5)
    ligne(17 % 5)
    ligne(-(3 - 10))
    ligne(abs(0 - 42))
    ligne(min(3, 9) + max(3, 9))
    if 3 < 4 and 5 >= 5 and 2 != 3 and not false:
        out("cmp-ok\n")
    let mut x = 10
    x += 5
    x -= 3
    x *= 4
    x /= 2
    x %= 7
    ligne(x)
    return 0

```

Sortie attendue :

```
12
-5
42
3
2
7
42
12
cmp-ok
3
```


---

## Exemple : EXEMPLES/selfhost/boucles.tom

```tom
# Corpus auto-hébergement — boucles while/for, break/continue, for sur tableau.
def out(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let mut somme = 0
    let mut i = 0
    while i < 100:
        i += 1
        if i % 2 == 0:
            continue
        if i > 21:
            break
        somme += i
    out(concat(to_string(somme), "\n"))
    let valeurs = [5, 8, 13, 21]
    let mut total = 0
    for v in valeurs:
        total += v
    out(concat(to_string(total), "\n"))
    let mut j = 0
    let mut produit = 1
    while j < 5:
        produit *= 3
        j += 1
    out(concat(to_string(produit), "\n"))
    return 0

```

Sortie attendue :

```
121
47
243
```


---

## Exemple : EXEMPLES/selfhost/chaines.tom

```tom
# Corpus auto-hébergement — chaînes : concat, octets, conversions, analyses.
def out(s: String):
    let _r = stdout_write(s)

def inverse(s: String) -> String:
    return inverse_octets(string_bytes(s))

def inverse_octets(octets: Array[UInt]) -> String:
    let mut rev = array_new[UInt]()
    let mut i = array_len[UInt](octets) - 1
    while i >= 0:
        rev = array_push[UInt](rev, octets[i])
        i -= 1
    match string_from_bytes(rev):
        Ok(t):
            return t
        Err(_):
            return ""

def main() -> Int:
    let s = concat("bon", concat("jour", " !"))
    out(concat(s, "\n"))
    out(concat(to_string(byte_len(s)), "\n"))
    out(concat(to_string(byte_at(s, 0)), "\n"))
    out(concat(inverse("abcdef"), "\n"))
    match parse_int("  -123 "):
        Ok(n):
            out(concat(to_string(n + 1), "\n"))
        Err(_):
            out("parse-int-err\n")
    match parse_int("12x"):
        Ok(_):
            out("parse-int-ok?\n")
        Err(_):
            out("parse-int-err-ok\n")
    match parse_float("2.5"):
        Ok(f):
            out(concat(float_to_string(f * 2.0), "\n"))
        Err(_):
            out("parse-float-err\n")
    out(concat(bool_to_string(true), concat(" ", concat(bool_to_string(false), "\n"))))
    if "abc" == concat("ab", "c") and "abc" != "abd":
        out("eq-ok\n")
    return 0

```

Sortie attendue :

```
bonjour !
9
98
fedcba
-122
parse-int-err-ok
5
true false
eq-ok
```


---

## Exemple : EXEMPLES/selfhost/contrat_viole.tom

```tom
# Corpus auto-hébergement — contrat violé : TOM-RUN-011, code 101.
def positif(x: Int) -> Int:
    requires x > 0
    return x

def main() -> Int:
    let _r = stdout_write("avant\n")
    let v = positif(0 - 3)
    let _r2 = stdout_write(to_string(v))
    return 0

```

Sortie attendue :

```
avant
```


---

## Exemple : EXEMPLES/selfhost/contrats.tom

```tom
# Corpus auto-hébergement — contrats vérifiés à l'exécution (respectés).
def out(s: String):
    let _r = stdout_write(s)

def racine_carree_entiere(n: Int) -> Int:
    requires n >= 0
    ensures result >= 0
    ensures result * result <= n
    let mut r = 0
    while (r + 1) * (r + 1) <= n:
        r += 1
    return r

def incremente(x: Int) -> Int:
    requires x < 1000
    ensures result == x + 1
    return x + 1

def main() -> Int:
    out(concat(to_string(racine_carree_entiere(50)), "\n"))
    out(concat(to_string(incremente(41)), "\n"))
    return 0

```

Sortie attendue :

```
7
42
```


---

## Exemple : EXEMPLES/selfhost/enum_nonpub/formes.tom

```tom
# Corpus auto-hébergement — enum non « pub » : ses variants doivent
# rester refusés sous forme qualifiée (TOM-NAME-006, correctif 1.4).
enum Cache:
    Secret(Int)
    Rien

```


---

## Exemple : EXEMPLES/selfhost/enum_nonpub/main.tom

```tom
import formes

def main() -> Int:
    let x = formes.Rien
    return 0

```


---

## Exemple : EXEMPLES/selfhost/enum_qualifie/formes.tom

```tom
# Corpus auto-hébergement — enum « pub » construit sous forme
# qualifiée depuis un autre module (correctif 1.4 resolver).
pub enum Forme:
    Cercle(Int)
    Rectangle(Int, Int)
    Point

pub def decris(f: Forme) -> String:
    match f:
        Cercle(r):
            return concat("cercle ", to_string(r))
        Rectangle(l, h):
            return concat("rectangle ", concat(to_string(l), concat("x", to_string(h))))
        Point:
            return "point"

```


---

## Exemple : EXEMPLES/selfhost/enum_qualifie/main.tom

```tom
import formes

def out(s: String):
    let _r = stdout_write(concat(s, "\n"))

def main() -> Int:
    out(formes.decris(formes.Cercle(3)))
    out(formes.decris(formes.Rectangle(2, 5)))
    out(formes.decris(formes.Point))
    return 0

```


---

## Exemple : EXEMPLES/selfhost/enums.tom

```tom
# Corpus auto-hébergement — enums à charges, match imbriqué, égalité.
enum Forme:
    Cercle(Int)
    Rectangle(Int, Int)
    Point

enum Signal:
    Rouge
    Vert
    Clignotant(Int)

def out(s: String):
    let _r = stdout_write(s)

def aire(f: Forme) -> Int:
    match f:
        Cercle(r):
            return r * r * 3
        Rectangle(l, h):
            return l * h
        Point:
            return 0
    return -1

def decrit(s: Signal) -> String:
    match s:
        Rouge:
            return "stop"
        Vert:
            return "go"
        Clignotant(n):
            if n > 2:
                return "clignote-vite"
            return "clignote"
    return "?"

def main() -> Int:
    out(concat(to_string(aire(Cercle(5))), "\n"))
    out(concat(to_string(aire(Rectangle(3, 4))), "\n"))
    out(concat(to_string(aire(Point)), "\n"))
    out(concat(decrit(Clignotant(5)), "\n"))
    out(concat(decrit(Vert), "\n"))
    if Cercle(5) == Cercle(5) and Cercle(5) != Rectangle(5, 5) and Rouge != Vert:
        out("eq-ok\n")
    let formes = [Cercle(1), Point, Rectangle(2, 3)]
    let mut total = 0
    for f in formes:
        total += aire(f)
    out(concat(to_string(total), "\n"))
    return 0

```

Sortie attendue :

```
75
12
0
clignote-vite
go
eq-ok
9
```


---

## Exemple : EXEMPLES/selfhost/err_byte.tom

```tom
def f(b: Byte) -> Int:
    return 0

def main() -> Int:
    return f(int_to_byte(1))

```


---

## Exemple : EXEMPLES/selfhost/err_cstring.tom

```tom
def f(s: CString) -> Int:
    return 0

def main() -> Int:
    return 0

```


---

## Exemple : EXEMPLES/selfhost/err_export.tom

```tom
unsafe module

export def carre(x: Int) -> Int:
    return x * x

def main() -> Int:
    return 0

```


---

## Exemple : EXEMPLES/selfhost/err_extern_callback.tom

```tom
unsafe module

extern def applique(n: Int, f: fn(Int) -> Int) -> Int

def main() -> Int:
    return 0

```


---

## Exemple : EXEMPLES/selfhost/err_extern_type.tom

```tom
unsafe module

extern type Handle

def main() -> Int:
    return 0

```


---

## Exemple : EXEMPLES/selfhost/err_generique.tom

```tom
# Corpus auto-hébergement — erreur : générique utilisateur, hors TOM-SH.
def identite[T](x: T) -> T:
    return x

def main() -> Int:
    return identite[Int](3)

```


---

## Exemple : EXEMPLES/selfhost/err_lambda.tom

```tom
# Corpus auto-hébergement — erreur : lambda, hors TOM-SH.
def main() -> Int:
    let f = x => x + 1
    return 0

```


---

## Exemple : EXEMPLES/selfhost/err_match.tom

```tom
# Corpus auto-hébergement — erreur : match non exhaustif.
enum Couleur:
    Rouge
    Vert
    Bleu

def nom(c: Couleur) -> Int:
    match c:
        Rouge:
            return 1
        Vert:
            return 2
    return 0

def main() -> Int:
    return nom(Rouge)

```


---

## Exemple : EXEMPLES/selfhost/err_mut.tom

```tom
# Corpus auto-hébergement — erreur : réaffectation d'une liaison immuable.
def main() -> Int:
    let x = 1
    x = 2
    return x

```


---

## Exemple : EXEMPLES/selfhost/err_nom.tom

```tom
# Corpus auto-hébergement — erreur : nom non résolu.
def main() -> Int:
    return fonction_inconnue(1)

```


---

## Exemple : EXEMPLES/selfhost/err_parse.tom

```tom
# Corpus auto-hébergement — erreur : comparaison chaînée.
def main() -> Int:
    if 1 < 2 < 3:
        return 1
    return 0

```


---

## Exemple : EXEMPLES/selfhost/err_retour.tom

```tom
# Corpus auto-hébergement — erreur : un chemin ne retourne pas de valeur.
def moitie(x: Int) -> Int:
    if x > 0:
        return x / 2

def main() -> Int:
    return moitie(4)

```


---

## Exemple : EXEMPLES/selfhost/err_type.tom

```tom
# Corpus auto-hébergement — erreur : types incompatibles.
def main() -> Int:
    let x = 1 + "deux"
    return x

```


---

## Exemple : EXEMPLES/selfhost/erreur_indice.tom

```tom
# Corpus auto-hébergement — indice hors bornes : TOM-RUN-008, code 101.
def main() -> Int:
    let a = [1, 2, 3]
    let _r = stdout_write("avant\n")
    let v = a[5]
    let _r2 = stdout_write(to_string(v))
    return 0

```

Sortie attendue :

```
avant
```


---

## Exemple : EXEMPLES/selfhost/fichiers.tom

```tom
# Corpus auto-hébergement — fichiers : texte et octets, aller-retour.
def out(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    match write_file_text("corpus_tmp.txt", "ligne un\nligne deux\n"):
        Ok(_):
            out("ecrit\n")
        Err(_):
            out("erreur-ecriture\n")
            return 1
    match read_file_text("corpus_tmp.txt"):
        Ok(texte):
            out(texte)
        Err(_):
            out("erreur-lecture\n")
            return 1
    let octets = string_bytes("AéZ")
    match write_file("corpus_tmp.bin", octets):
        Ok(_):
            out(concat(to_string(array_len[UInt](octets)), "\n"))
        Err(_):
            out("erreur-ecriture-bin\n")
            return 1
    match read_file("corpus_tmp.bin"):
        Ok(lus):
            match string_from_bytes(lus):
                Ok(t):
                    out(concat(t, "\n"))
                Err(_):
                    out("erreur-utf8\n")
        Err(_):
            out("erreur-lecture-bin\n")
            return 1
    match read_file_text("fichier_absent_zzz.txt"):
        Ok(_):
            out("present?\n")
        Err(_):
            out("absent-ok\n")
    return 0

```

Sortie attendue :

```
ecrit
ligne un
ligne deux
4
AéZ
absent-ok
```


---

## Exemple : EXEMPLES/selfhost/floats.tom

```tom
# Corpus auto-hébergement — flottants : arithmétique, math, conversions.
def out(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let x = 3.5
    let y = 1.25
    out(concat(float_to_string(x + y), "\n"))
    out(concat(float_to_string(x - y), "\n"))
    out(concat(float_to_string(x * y), "\n"))
    out(concat(float_to_string(x / y), "\n"))
    out(concat(float_to_string(sqrt(16.0)), "\n"))
    out(concat(float_to_string(pow(2.0, 10.0)), "\n"))
    out(concat(to_string(float_to_int(9.75)), "\n"))
    out(concat(float_to_string(int_to_float(7)), "\n"))
    if x > y and 2.5 >= 2.5 and 1.5 != 1.25:
        out("cmp-ok\n")
    out(concat(float_to_string(1.0e-3 * 1000.0), "\n"))
    let mut total = 0.0
    let mut i = 1
    while i <= 4:
        total += int_to_float(i) / 2.0
        i += 1
    out(concat(float_to_string(total), "\n"))
    return 0

```

Sortie attendue :

```
4.75
2.25
4.375
2.8
4
1024
9
7
cmp-ok
1
5
```


---

## Exemple : EXEMPLES/selfhost/for_continue.tom

```tom
# Régression : « continue » dans un « for » doit passer à l'élément
# suivant (la boucle tournait à l'infini dans le C produit par tomc-sh).
def main() -> Int:
    let valeurs = [1, 2, 3, 4]
    let mut directe = 0
    for v in valeurs:
        if v == 2:
            continue
        directe += v
    let _a = stdout_write(concat(to_string(directe), "\n"))
    let mut par_match = 0
    for v in valeurs:
        match v:
            2:
                continue
            _:
                par_match += v
    let _b = stdout_write(concat(to_string(par_match), "\n"))
    let mut imbriquee = 0
    for v in valeurs:
        for w in valeurs:
            if w == v:
                continue
            if w == 4:
                break
            imbriquee += w
    let _c = stdout_write(concat(to_string(imbriquee), "\n"))
    return 0

```

Sortie attendue :

```
8
8
18
```


---

## Exemple : EXEMPLES/selfhost/match_avance.tom

```tom
# Corpus auto-hébergement — motifs avancés : littéraux, imbrication, struct.
struct Point:
    x: Int
    y: Int

enum Boite:
    Vide
    Pleine(Point)
    Paire(Int, Int)

def out(s: String):
    let _r = stdout_write(s)

def classe(n: Int) -> String:
    match n:
        0:
            return "zéro"
        1:
            return "un"
        2:
            return "deux"
        _:
            return "autre"
    return "?"

def decrit(b: Boite) -> String:
    match b:
        Vide:
            return "vide"
        Pleine(Point(0, 0)):
            return "origine"
        Pleine(Point(x, y)):
            return concat("point ", to_string(x + y))
        Paire(a, b):
            if a == b:
                return "paire égale"
            return "paire"
    return "?"

def signe(p: Point) -> String:
    match p:
        Point(0, 0):
            return "origine"
        Point(x, 0):
            return concat("axe x ", to_string(x))
        Point(0, y):
            return concat("axe y ", to_string(y))
        Point(x, y):
            return concat("plan ", concat(to_string(x), concat(",", to_string(y))))
    return "?"

def main() -> Int:
    out(concat(classe(0), concat(" ", concat(classe(1), concat(" ", concat(classe(9), "\n"))))))
    out(concat(decrit(Vide), "\n"))
    out(concat(decrit(Pleine(Point(0, 0))), "\n"))
    out(concat(decrit(Pleine(Point(2, 3))), "\n"))
    out(concat(decrit(Paire(4, 4)), "\n"))
    out(concat(signe(Point(0, 0)), "\n"))
    out(concat(signe(Point(7, 0)), "\n"))
    out(concat(signe(Point(0, 8)), "\n"))
    out(concat(signe(Point(1, 2)), "\n"))
    return 0

```

Sortie attendue :

```
zéro un autre
vide
origine
point 5
paire égale
origine
axe x 7
axe y 8
plan 1,2
```


---

## Exemple : EXEMPLES/selfhost/multi_principal/geometrie.tom

```tom
# Corpus auto-hébergement — module importé : géométrie.
pub struct Point:
    x: Int
    y: Int

pub def norme2(p: Point) -> Int:
    return p.x * p.x + p.y * p.y

pub def deplace(p: Point, dx: Int, dy: Int) -> Point:
    return Point(p.x + dx, p.y + dy)

def secret() -> Int:
    return 1

```


---

## Exemple : EXEMPLES/selfhost/multi_principal/main.tom

```tom
# Corpus auto-hébergement — programme multi-modules (fichier principal).
import geometrie
import texte

def out(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let p = geometrie.Point(6, 8)
    out(concat(texte.entre("distance2", to_string(geometrie.norme2(p))), "\n"))
    let q = geometrie.deplace(p, 1, 1)
    out(concat(to_string(geometrie.norme2(q)), "\n"))
    out(concat(texte.repete("ab", 3), "\n"))
    return 0

```


---

## Exemple : EXEMPLES/selfhost/multi_principal/texte.tom

```tom
# Corpus auto-hébergement — module importé : aides de texte.
pub def entre(gauche: String, droite: String) -> String:
    return concat(gauche, concat("=", droite))

pub def repete(s: String, n: Int) -> String:
    let mut r = ""
    let mut i = 0
    while i < n:
        r = concat(r, s)
        i += 1
    return r

```


---

## Exemple : EXEMPLES/selfhost/options.tom

```tom
# Corpus auto-hébergement — Option/Result, propagation ?, chaînes d'appels.
def out(s: String):
    let _r = stdout_write(s)

def cherche(a: Array[Int], cible: Int) -> Option[Int]:
    let mut i = 0
    while i < array_len[Int](a):
        if a[i] == cible:
            return Some(i)
        i += 1
    return None

def double_indice(a: Array[Int], cible: Int) -> Option[Int]:
    let i = cherche(a, cible)?
    return Some(i * 2)

def divise(a: Int, b: Int) -> Result[Int, String]:
    if b == 0:
        return Err("division par zéro")
    return Ok(a / b)

def calcul(a: Int, b: Int, c: Int) -> Result[Int, String]:
    let q = divise(a, b)?
    let r = divise(q, c)?
    return Ok(r)

def main() -> Int:
    let valeurs = [10, 20, 30]
    match double_indice(valeurs, 30):
        Some(i):
            out(concat(to_string(i), "\n"))
        None:
            out("absent\n")
    match double_indice(valeurs, 99):
        Some(i):
            out(concat(to_string(i), "\n"))
        None:
            out("absent\n")
    match calcul(100, 5, 2):
        Ok(v):
            out(concat(to_string(v), "\n"))
        Err(m):
            out(concat("erreur:", concat(m, "\n")))
    match calcul(100, 0, 2):
        Ok(v):
            out(concat(to_string(v), "\n"))
        Err(m):
            out(concat("erreur:", concat(m, "\n")))
    let rien: Option[String] = None
    match rien:
        Some(t):
            out(t)
        None:
            out("rien\n")
    let r_ok: Result[Int, String] = Ok(1)
    let r_err: Result[Int, String] = Err("a")
    if Some(3) == Some(3) and r_ok == Ok(1) and r_err == Err("a"):
        out("eq-ok\n")
    return 0

```

Sortie attendue :

```
4
absent
10
erreur:division par zéro
rien
eq-ok
```


---

## Exemple : EXEMPLES/selfhost/recursion.tom

```tom
# Corpus auto-hébergement — récursion simple et mutuelle.
def out(s: String):
    let _r = stdout_write(s)

def fib(n: Int) -> Int:
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)

def est_pair(n: Int) -> Bool:
    if n == 0:
        return true
    return est_impair(n - 1)

def est_impair(n: Int) -> Bool:
    if n == 0:
        return false
    return est_pair(n - 1)

def somme_profonde(n: Int) -> Int:
    if n == 0:
        return 0
    return n + somme_profonde(n - 1)

def main() -> Int:
    out(concat(to_string(fib(15)), "\n"))
    out(concat(bool_to_string(est_pair(10)), "\n"))
    out(concat(bool_to_string(est_impair(7)), "\n"))
    out(concat(to_string(somme_profonde(1000)), "\n"))
    return 0

```

Sortie attendue :

```
610
true
true
500500
```


---

## Exemple : EXEMPLES/selfhost/repertoires.tom

```tom
# Corpus auto-hébergement — primitives FS 1.4 ([prelude_1_4]) :
# path_exists, path_is_dir, list_dir, create_dir, remove_file,
# remove_dir. Tout se passe dans un répertoire créé puis supprimé par
# le test lui-même (le harnais exécute le cas dans un répertoire
# vierge, une fois par compilateur : le nettoyage final rend la
# seconde exécution équivalente).
def out(s: String):
    let _r = stdout_write(s)

def outb(label: String, b: Bool):
    out(concat(label, concat(bool_to_string(b), "\n")))

def main() -> Int:
    outb("absent: ", path_exists("rep_corpus"))
    match create_dir("rep_corpus"):
        Ok(_):
            out("mkdir: ok\n")
        Err(_):
            out("mkdir: err\n")
            return 1
    match create_dir("rep_corpus"):
        Ok(_):
            out("mkdir-encore: ok?\n")
        Err(_):
            out("mkdir-encore: err\n")
    outb("exists: ", path_exists("rep_corpus"))
    outb("is_dir: ", path_is_dir("rep_corpus"))
    let mut ecrits = true
    match write_file_text("rep_corpus/c.txt", "c"):
        Ok(_):
            ecrits = ecrits and true
        Err(_):
            ecrits = false
    match write_file_text("rep_corpus/a.txt", "a"):
        Ok(_):
            ecrits = ecrits and true
        Err(_):
            ecrits = false
    match write_file_text("rep_corpus/b.txt", "b"):
        Ok(_):
            ecrits = ecrits and true
        Err(_):
            ecrits = false
    if ecrits:
        out("fichiers: ok\n")
    else:
        out("fichiers: err\n")
        return 1
    outb("is_dir-fichier: ", path_is_dir("rep_corpus/a.txt"))
    match list_dir("rep_corpus"):
        Ok(noms):
            out(concat("noms: ", concat(to_string(array_len[String](noms)), "\n")))
            let mut i = 0
            while i < array_len[String](noms):
                out(concat(noms[i], "\n"))
                i += 1
        Err(_):
            out("list_dir: err\n")
            return 1
    match list_dir("rep_corpus_absent"):
        Ok(_):
            out("list_dir-absent: ok?\n")
        Err(_):
            out("list_dir-absent: err\n")
    match remove_dir("rep_corpus"):
        Ok(_):
            out("rmdir-plein: ok?\n")
        Err(_):
            out("rmdir-plein: err\n")
    match remove_file("rep_corpus"):
        Ok(_):
            out("remove_file-rep: ok?\n")
        Err(_):
            out("remove_file-rep: err\n")
    let mut propre = true
    match remove_file("rep_corpus/a.txt"):
        Ok(_):
            propre = propre and true
        Err(_):
            propre = false
    match remove_file("rep_corpus/b.txt"):
        Ok(_):
            propre = propre and true
        Err(_):
            propre = false
    match remove_file("rep_corpus/c.txt"):
        Ok(_):
            propre = propre and true
        Err(_):
            propre = false
    match remove_dir("rep_corpus"):
        Ok(_):
            propre = propre and true
        Err(_):
            propre = false
    if propre:
        out("nettoyage: ok\n")
    else:
        out("nettoyage: err\n")
        return 1
    outb("exists-fin: ", path_exists("rep_corpus"))
    return 0

```

Sortie attendue :

```
absent: false
mkdir: ok
mkdir-encore: err
exists: true
is_dir: true
fichiers: ok
is_dir-fichier: false
noms: 3
a.txt
b.txt
c.txt
list_dir-absent: err
rmdir-plein: err
remove_file-rep: err
nettoyage: ok
exists-fin: false
```


---

## Exemple : EXEMPLES/selfhost/stdin.tom

```tom
# Corpus auto-hébergement — lecture de l'entrée standard, ligne par ligne.
def out(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let mut n = 0
    let mut continuer = true
    while continuer:
        match stdin_read_line():
            Ok(ligne):
                n += 1
                out(concat(to_string(n), concat(": ", concat(ligne, "\n"))))
            Err(_):
                continuer = false
    return 0

```

Sortie attendue :

```
1: première
2: deuxième
```


---

## Exemple : EXEMPLES/selfhost/structs.tom

```tom
# Corpus auto-hébergement — structs : champs, copie, égalité, imbrication.
struct Point:
    x: Int
    y: Int

struct Segment:
    a: Point
    b: Point
    etiquette: String

def out(s: String):
    let _r = stdout_write(s)

def deplace(p: Point, dx: Int, dy: Int) -> Point:
    return Point(p.x + dx, p.y + dy)

def main() -> Int:
    let mut p = Point(3, 4)
    out(concat(to_string(p.x + p.y), "\n"))
    p.x = 10
    out(concat(to_string(p.x + p.y), "\n"))
    let q = deplace(p, 1, 2)
    out(concat(to_string(q.x + q.y), "\n"))
    out(concat(to_string(p.x + p.y), "\n"))
    let s = Segment(Point(0, 0), Point(3, 4), "diag")
    out(concat(s.etiquette, concat(":", concat(to_string(s.b.x * s.b.y), "\n"))))
    if Point(1, 2) == Point(1, 2) and Point(1, 2) != Point(1, 3):
        out("eq-ok\n")
    let mut points = [Point(0, 0), Point(5, 5)]
    points[1].y = 6
    out(concat(to_string(points[1].x + points[1].y), "\n"))
    return 0

```

Sortie attendue :

```
7
14
17
14
diag:12
eq-ok
11
```


---

## Exemple : EXEMPLES/selfhost/tableaux.tom

```tom
# Corpus auto-hébergement — tableaux : valeur, COW, imbrication, push/len.
def out(s: String):
    let _r = stdout_write(s)

def affiche(a: Array[Int]):
    let mut i = 0
    let mut ligne = ""
    while i < array_len[Int](a):
        if i > 0:
            ligne = concat(ligne, ",")
        ligne = concat(ligne, to_string(a[i]))
        i += 1
    out(concat(ligne, "\n"))

def main() -> Int:
    let mut a = [10, 20, 30]
    a = array_push[Int](a, 40)
    affiche(a)
    a[1] = 99
    affiche(a)
    let mut b = a
    b[1] = 7
    affiche(a)
    affiche(b)
    let mut grille = array_new[Array[Int]]()
    grille = array_push[Array[Int]](grille, [1, 2])
    grille = array_push[Array[Int]](grille, [3, 4, 5])
    grille[1][0] = 33
    out(concat(to_string(grille[0][1] + grille[1][0] + grille[1][2]), "\n"))
    let vide = array_new[String]()
    out(concat(to_string(array_len[String](vide)), "\n"))
    let mots = ["un", "deux"]
    out(concat(mots[0], concat("-", concat(mots[1], "\n"))))
    return 0

```

Sortie attendue :

```
10,20,30,40
10,99,30,40
10,99,30,40
10,7,30,40
40
0
un-deux
```


---

## Exemple : EXEMPLES/selfhost/tri.tom

```tom
# Corpus auto-hébergement — algorithme : tri par insertion, accumulateur.
def out(s: String):
    let _r = stdout_write(s)

def tri_insertion(a: Array[Int]) -> Array[Int]:
    let mut r = array_new[Int]()
    for v in a:
        let mut i = 0
        let mut place = false
        let mut nouveau = array_new[Int]()
        while i < array_len[Int](r):
            if not place and v < r[i]:
                nouveau = array_push[Int](nouveau, v)
                place = true
            nouveau = array_push[Int](nouveau, r[i])
            i += 1
        if not place:
            nouveau = array_push[Int](nouveau, v)
        r = nouveau
    return r

def main() -> Int:
    let donnees = [42, 7, 13, 7, 99, 0, 25, 63, 3]
    let triees = tri_insertion(donnees)
    let mut ligne = ""
    let mut i = 0
    while i < array_len[Int](triees):
        if i > 0:
            ligne = concat(ligne, " ")
        ligne = concat(ligne, to_string(triees[i]))
        i += 1
    out(concat(ligne, "\n"))
    let mut somme = 0
    for v in triees:
        somme += v
    out(concat(to_string(somme), "\n"))
    return 0

```

Sortie attendue :

```
0 3 7 7 13 25 42 63 99
259
```


---

## Exemple : EXEMPLES/selfhost/uint.tom

```tom
# Corpus auto-hébergement — UInt et opérations bit à bit (DR-05).
def out(s: String):
    let _r = stdout_write(s)

def main() -> Int:
    let a = int_to_uint(60)
    let b = int_to_uint(13)
    out(concat(uint_to_string(bit_and(a, b)), "\n"))
    out(concat(uint_to_string(bit_or(a, b)), "\n"))
    out(concat(uint_to_string(bit_xor(a, b)), "\n"))
    out(concat(uint_to_string(shl(int_to_uint(3), int_to_uint(4))), "\n"))
    out(concat(uint_to_string(shr(int_to_uint(48), int_to_uint(3))), "\n"))
    out(concat(to_string(uint_to_int(bit_and(a, b))), "\n"))
    let grand = int_to_uint(0 - 1 + 1)
    out(concat(uint_to_string(grand + int_to_uint(41)), "\n"))
    let h = 0xFF
    out(concat(to_string(h), "\n"))
    let bin = 0b1010
    out(concat(to_string(bin), "\n"))
    let gros = 1_000_000
    out(concat(to_string(gros + 1), "\n"))
    return 0

```

Sortie attendue :

```
12
61
49
48
6
12
41
255
10
1000001
```


---

## Fichier de projet : EXEMPLES/kit/modules/tom.toml

```toml
name = "modules"
version = "0.5.0"
entry = "main.tom"

```


---

# SIXIÈME PARTIE — AJOUT DU 23 DÉCEMBRE 2026 : std.parallel

# Chapitre 18 — `std.parallel` : le parallélisme de données (marche 1)

> **Ajout du 23 décembre 2026.** Ce chapitre ne fait pas partie du
> langage TOM 1.6 d'origine : il décrit `std.parallel`, la **marche 1**
> du parallélisme en TOM, livrée et éprouvée le 23 décembre 2026 avec
> tomc 2.0.0. Tous les exemples de ce chapitre ont été compilés et
> exécutés par le compilateur réel lors de la mise à jour de ce kit ;
> les sorties montrées sont les sorties réelles observées.

## 1. Ce que c'est — et ce que ce n'est pas

`std.parallel` est une **bibliothèque**, pas une construction du
langage. Elle est écrite en TOM (`parallel.tom`) au-dessus d'une aide
C appelée par la FFI (`parallel_helper.c`), qui gère un **vivier de
fils fixe** (des *threads* POSIX créés une fois, réutilisés à chaque
appel). Le langage TOM lui-même n'a **ni fils, ni verrous, ni mot-clé
nouveau** : un programme qui utilise `std.parallel` reste un programme
TOM ordinaire, dans un `unsafe module` (le régime FFI habituel du
chapitre 13).

Ce que la marche 1 fournit : du **parallélisme de données** sur des
tableaux d'`Int` immuables — appliquer la même fonction pure à chaque
élément, et réduire les résultats. C'est le besoin d'un moteur
d'échecs qui évalue un lot de positions, ou d'un calcul scientifique
qui transforme un grand tableau.

Ce qui **n'existe pas encore**, ne le suppose jamais :

- **pas d'acteurs** ni de passage de messages (c'est une marche
  ultérieure, couplée à la conception du réseau) ;
- **pas de concurrence structurée** dans le langage ;
- **pas d'éléments autres que `Int`** dans cette interface : ni
  chaînes, ni tableaux, ni structures.

Décisions de conception que ce chapitre applique (elles font foi
pour la suite) : D-PAR-02 (marche 1 = bibliothèque FFI), D-PAR-05
(frontière sans partage), D-PAR-07 (déterminisme), D-PAR-08 (vivier
fixe géré par le runtime C).

## 2. Le patron d'enregistrement — le point à retenir

On ne passe **pas** sa fonction de travail directement à `map_par`.
On l'**enregistre une fois**, au début de `main`, par un appel
`extern` dédié :

```tom
unsafe module

import parallel

extern def par_enregistrer_map(f: fn(Int) -> Int) -> Int
extern def par_enregistrer_combine(f: fn(Int, Int) -> Int) -> Int

def mon_travail(x: Int) -> Int:
    ...

def main() -> Int:
    unsafe:
        let _r = par_enregistrer_map(mon_travail)
    let ys = parallel.map_par(xs, 4)
    ...
```

`par_enregistrer_map` sert aux transformations (`map_par`,
`map_reduce_somme`) ; `par_enregistrer_combine` sert à la réduction
générale (`reduce_par`). Les deux fonctions à enregistrer sont des
`def` **de niveau fichier**, **pures**, de signatures exactes
`Int -> Int` et `(Int, Int) -> Int`.

Pourquoi ce détour ? Deux règles de la FFI, vérifiées par les
diagnostics réels du compilateur :

- **TOM-TYPE-033** — une fonction TOM ordinaire **ne peut pas
  transmettre une valeur `fn` qu'elle a reçue en paramètre** à un
  appel `extern`. La règle FFI-G-02 n'autorise, comme argument
  callback d'un `extern`, que le **nom d'une `def` de niveau fichier**
  (ou une lambda sans capture) **à l'endroit même de l'appel**.
- **TOM-TYPE-021** — un appel `extern` est **confiné au module qui le
  déclare** : le module `parallel` ne peut donc pas appeler
  `par_enregistrer_map` à ta place, puisque c'est **ton** module qui
  doit nommer **ta** fonction.

L'enregistrement contourne proprement les deux règles : le pointeur
de fonction est remis une fois, depuis le module de l'utilisateur,
puis tous les appels passent par les fonctions TOM ordinaires du
module `parallel`. Retenir le patron tel quel — toute tentative de
passer un callback « à la volée » à travers une fonction
intermédiaire se heurtera à TOM-TYPE-033.

## 3. L'interface

Le programme utilisateur est un `unsafe module` qui fait
`import parallel`. Fonctions du module :

| Fonction | Effet |
|---|---|
| `nb_coeurs() -> Int` | Cœurs vus par la machine. |
| `definir_fils(n) -> Int` | Fixe la taille du vivier (rend la taille effective, bornée à 1–256). À appeler **hors de tout appel parallèle**. |
| `fils_actifs() -> Int` | Taille courante du vivier (0 = pas encore créé). |
| `map_par(xs, nfils) -> Array[Int]` | Transformation parallèle : `sortie[i] = travail(xs[i])`, chaque résultat à son indice. |
| `map_reduce_somme(xs, nfils) -> Int` | Transformation + somme, addition **vérifiée**. |
| `reduce_somme(xs, nfils) -> Int` | Somme parallèle, addition **vérifiée**. |
| `reduce_par(xs, init, nfils) -> Int` | Réduction par la combinaison enregistrée ; rend `init` si le tableau est vide. |

`nfils >= 1` règle le vivier sur cette taille pour l'appel ;
`nfils = 0` garde le vivier courant (créé aux cœurs disponibles au
premier appel). Le programme TOM ne crée jamais de fil directement :
le vivier est fixe, créé et géré par l'aide C (D-PAR-08).

## 4. Les garanties

- **Déterminisme par construction (D-PAR-07).** Le tableau est découpé
  en tranches contiguës **dans l'ordre des indices** ; chaque fil
  n'écrit que sa tranche de sortie ou sa case de partiel ; les
  partiels sont rassemblés **dans l'ordre des indices** par le fil
  appelant. Même programme, mêmes données, même résultat à chaque
  exécution — éprouvé : la batterie d'épreuve complète a été exécutée
  20 fois, 20 réussites, **une seule empreinte de sortie**.
  Conséquence pour `reduce_par` : la combinaison doit être
  **associative** ; elle n'a **pas** besoin d'être commutative — le
  résultat est alors exactement celui du pli séquentiel (éprouvé avec
  une concaténation décimale, associative et non commutative :
  exemple B ci-dessous).
- **Frontière sans partage (D-PAR-05).** Le tableau d'entrée est
  **prêté en lecture** et n'est jamais modifié (éprouvé) ; aucun
  compteur de références TOM n'est touché par les fils auxiliaires.
- **Un échec d'ouvrier arrête tout, jamais de résultat partiel.**
  Une faute TOM dans la fonction de travail exécutée par un fil — par
  exemple un débordement vérifié, **TOM-RUN-001** — arrête le
  processus entier, **code de sortie 101**, avec le diagnostic TOM
  ordinaire (règle FFI-G-05). Un débordement dans les sommes
  calculées côté C est détecté par addition vérifiée, remonté en
  statut, et le module lève une assertion fatale (**TOM-RUN-003**).
  Appeler `map_par` sans fonction enregistrée est également une faute
  fatale explicite, pas un résultat vide ou partiel.

## 5. Les limites écrites

1. **Fonctions de travail pures et sans allocation.** Les callbacks
   sont invoqués depuis des fils créés par C, régime que la FFI
   déclare « obligation du programmeur » (FFI-G-04) car les compteurs
   de références ne sont pas atomiques. Une fonction `Int -> Int` qui
   ne touche aucune valeur comptée est sûre ; une fonction qui
   allouerait des tableaux ou des chaînes ne l'est pas et n'est pas
   admise par cette interface.
2. **Diagnostic d'échec borné.** Au niveau bibliothèque/FFI, une
   faute d'ouvrier arrête le programme et le diagnostic nomme la
   faute et sa ligne dans la fonction de travail — mais **ni la
   tâche ni l'indice fautif**. Nommer la tâche relèvera d'une future
   construction du langage (décision D-PAR-06), pas de cette
   bibliothèque.
3. **Coût de sortie de `map_par`.** Le tableau de sortie est d'abord
   construit côté TOM (rempli de zéros) puis écrit en place par les
   fils : un coût d'allocation séquentiel en O(n), négligeable devant
   un travail par élément réel, mais réel pour des éléments triviaux.
4. **Mesures.** Les chiffres de la section 8 ont été pris sur une
   machine virtuelle partagée (voir l'étiquette) : une remesure sur
   machine calme reste en attente avant tout facteur de gain
   définitif.

## 6. Compiler un programme qui utilise `std.parallel`

Les sources du module sont fournies dans le kit :
`EXEMPLES/parallel/` contient `parallel.tom`,
`parallel_helper.c`, `parallel_helper.h`, les exemples de ce
chapitre et un script `compiler_exemple.sh` :

```sh
cd EXEMPLES/parallel
./compiler_exemple.sh ex1_map.tom
```

Le script copie le module et l'aide C à côté du programme, compile
l'aide (`cc -std=c11 -O2 -pthread`), puis compile et exécute le
programme avec tomc 2.0.0 (`tomc build ... --link helper.o`). La
variable `TOMC` permet de pointer un autre compilateur.

## 7. Exemples vérifiés

Les cinq programmes ci-dessous sont dans `EXEMPLES/parallel/` du
kit. Chacun a été compilé et exécuté par tomc 2.0.0 lors de la mise
à jour de ce kit ; les sorties sont reproduites telles qu'observées.

### Exemple A — une transformation : `map_par`

```tom
unsafe module

# Exemple A — transformation parallele (map_par).
# La fonction de travail est une def de niveau fichier, pure,
# Int -> Int. Elle est ENREGISTREE une fois (patron impose par les
# regles FFI, voir le chapitre), puis map_par l'applique a chaque
# element ; les resultats reviennent a leur indice.

import parallel

extern def par_enregistrer_map(f: fn(Int) -> Int) -> Int

def triple_plus_un(x: Int) -> Int:
    return 3 * x + 1

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def affiche(xs: Array[Int]):
    let mut s = ""
    let mut i = 0
    while i < array_len[Int](xs):
        if i > 0:
            s = concat(s, " ")
        s = concat(s, to_string(xs[i]))
        i += 1
    dit(s)

def main() -> Int:
    unsafe:
        let _r = par_enregistrer_map(triple_plus_un)
    let mut xs = array_new[Int]()
    let mut i = 1
    while i <= 8:
        xs = array_push[Int](xs, i)
        i += 1
    let ys = parallel.map_par(xs, 4)
    affiche(xs)
    affiche(ys)
    return 0
```

Sortie réelle :

```
1 2 3 4 5 6 7 8
4 7 10 13 16 19 22 25
```

Le tableau d'entrée est affiché inchangé (il est prêté en lecture),
puis le tableau transformé : chaque résultat est à l'indice de son
élément d'entrée.

### Exemple B — des réductions déterministes

```tom
unsafe module

# Exemple B — reductions paralleles deterministes.
# 1) reduce_somme : somme verifiee, meme total quel que soit le
#    nombre de fils.
# 2) reduce_par avec une combinaison associative mais NON
#    commutative (concatenation decimale vraie) : le resultat doit
#    etre celui du pli sequentiel, car les partiels sont rassembles
#    dans l'ordre des indices (D-PAR-07).

import parallel

extern def par_enregistrer_combine(f: fn(Int, Int) -> Int) -> Int

def chiffres(n: Int) -> Int:
    # nombre de chiffres decimaux de n (n >= 0)
    let mut c = 1
    let mut v = n
    while v >= 10:
        v = v / 10
        c += 1
    return c

def puissance10(n: Int) -> Int:
    let mut r = 1
    let mut i = 0
    while i < n:
        r = r * 10
        i += 1
    return r

def concat_dec(a: Int, b: Int) -> Int:
    # "a" suivi des chiffres de "b" : associative, non commutative.
    return a * puissance10(chiffres(b)) + b

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def main() -> Int:
    unsafe:
        let _r = par_enregistrer_combine(concat_dec)
    let mut xs = array_new[Int]()
    let mut i = 1
    while i <= 9:
        xs = array_push[Int](xs, i)
        i += 1
    let s1 = parallel.reduce_somme(xs, 1)
    let s4 = parallel.reduce_somme(xs, 4)
    dit(concat("somme 1 fil : ", to_string(s1)))
    dit(concat("somme 4 fils : ", to_string(s4)))
    let mut pli = xs[0]
    i = 1
    while i < array_len[Int](xs):
        pli = concat_dec(pli, xs[i])
        i += 1
    let r1 = parallel.reduce_par(xs, 0, 1)
    let r4 = parallel.reduce_par(xs, 0, 4)
    dit(concat("pli sequentiel : ", to_string(pli)))
    dit(concat("reduce_par 1 fil : ", to_string(r1)))
    dit(concat("reduce_par 4 fils : ", to_string(r4)))
    assert(s1 == s4 and r1 == pli and r4 == pli, "reduction parallele differente du sequentiel")
    dit("reductions identiques au sequentiel : OK")
    return 0
```

Sortie réelle :

```
somme 1 fil : 45
somme 4 fils : 45
pli sequentiel : 123456789
reduce_par 1 fil : 123456789
reduce_par 4 fils : 123456789
reductions identiques au sequentiel : OK
```

La somme ne dépend pas du nombre de fils. Et bien que la
concaténation décimale ne soit **pas commutative** (`concat_dec(1, 2)
= 12` mais `concat_dec(2, 1) = 21`), `reduce_par` donne le pli
séquentiel `123456789` à 1 comme à 4 fils : c'est le rassemblement
des partiels **dans l'ordre des indices** qui le garantit.

### Exemple C — π en parallèle contre séquentiel

Le cas historique de la conception : compter les nombres premiers
jusqu'à 60 000, élément par élément, seize fois — en séquentiel,
puis par `map_reduce_somme` à 1, 2 et 4 fils. Le programme affirme
lui-même l'égalité des quatre résultats.

```tom
unsafe module

# Exemple C — le cas du prototype de la conception, generalise :
# pi(60000) calcule element par element, en TOM sequentiel puis par
# std.parallel (fonction de travail TOM pure, vivier de fils fixe).
# Les resultats doivent etre identiques ; seuls les temps changent.

import parallel

extern def par_enregistrer_map(f: fn(Int) -> Int) -> Int

def compte_premiers(v: Int) -> Int:
    let mut total = 0
    let mut n = 2
    while n <= v:
        let mut premier = true
        let mut d = 2
        while d * d <= n:
            if n % d == 0:
                premier = false
            d += 1
        if premier:
            total += 1
        n += 1
    return total

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def temps_seq(xs: Array[Int]) -> Int:
    let t0 = monotonic_ns()
    let mut s = 0
    let mut i = 0
    while i < array_len[Int](xs):
        s += compte_premiers(xs[i])
        i += 1
    let t1 = monotonic_ns()
    dit(concat("sequentiel TOM : ", concat(to_string(s), concat(" en ", concat(to_string((t1 - t0) / 1000000), " ms")))))
    return s

def temps_par(xs: Array[Int], nfils: Int) -> Int:
    let t0 = monotonic_ns()
    let s = parallel.map_reduce_somme(xs, nfils)
    let t1 = monotonic_ns()
    dit(concat(concat("parallele ", concat(to_string(nfils), " fils : ")), concat(to_string(s), concat(" en ", concat(to_string((t1 - t0) / 1000000), " ms")))))
    return s

def main() -> Int:
    unsafe:
        let _r = par_enregistrer_map(compte_premiers)
    let mut donnees = array_new[Int]()
    let mut i = 0
    while i < 16:
        donnees = array_push[Int](donnees, 60000)
        i += 1
    let a = temps_seq(donnees)
    let b = temps_par(donnees, 1)
    let c = temps_par(donnees, 2)
    let d = temps_par(donnees, 4)
    assert(a == b and b == c and c == d, "resultats differents entre sequentiel et parallele")
    dit("resultats identiques : OK")
    return 0
```

Sortie réelle (temps relevés sur la machine de vérification, une
machine virtuelle partagée — ils varient d'une machine à l'autre ;
seuls les résultats sont garantis) :

```
sequentiel TOM : 96912 en 597 ms
parallele 1 fils : 96912 en 640 ms
parallele 2 fils : 96912 en 460 ms
parallele 4 fils : 96912 en 462 ms
resultats identiques : OK
```

π(60 000) = 6 057 ; seize fois : **96 912**, identique des quatre
façons.

### Exemple D — régler le nombre de fils

```tom
unsafe module

# Exemple D — regler le vivier de fils.
# nb_coeurs dit ce que la machine voit ; definir_fils(n) fixe la
# taille du vivier (rendue : la taille effective, bornee a 1..256)
# et doit etre appele EN DEHORS de tout appel parallele.
# Ensuite, nfils = 0 dans un appel garde le vivier courant.

import parallel

extern def par_enregistrer_map(f: fn(Int) -> Int) -> Int

def carre(x: Int) -> Int:
    return x * x

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def main() -> Int:
    unsafe:
        let _r = par_enregistrer_map(carre)
    dit(concat("coeurs vus par la machine : ", to_string(parallel.nb_coeurs())))
    dit(concat("fils actifs avant tout appel : ", to_string(parallel.fils_actifs())))
    let t = parallel.definir_fils(2)
    dit(concat("definir_fils(2) rend : ", to_string(t)))
    dit(concat("fils actifs apres definir_fils : ", to_string(parallel.fils_actifs())))
    let mut xs = array_new[Int]()
    let mut i = 1
    while i <= 100:
        xs = array_push[Int](xs, i)
        i += 1
    let total = parallel.map_reduce_somme(xs, 0)
    dit(concat("somme des carres de 1 a 100 : ", to_string(total)))
    return 0
```

Sortie réelle (le nombre de cœurs dépend de la machine ; 4 sur celle
de la vérification) :

```
coeurs vus par la machine : 4
fils actifs avant tout appel : 0
definir_fils(2) rend : 2
fils actifs apres definir_fils : 2
somme des carres de 1 a 100 : 338350
```

`definir_fils` fixe le vivier une fois ; l'appel suivant avec
`nfils = 0` réutilise ce vivier de 2 fils au lieu d'en recréer un.

### Exemple E — un lot d'évaluations, façon moteur d'échecs

512 positions (des entiers-graines) évaluées par une fonction pure
et déterministe ; le parallèle est comparé **élément par élément**
au séquentiel, puis le meilleur score du lot est obtenu par
`reduce_par` avec une combinaison `max`.

```tom
unsafe module

# Exemple E — proche de SYBIL : evaluation d'un lot de positions en
# parallele. Chaque position est un entier-graine ; l'evaluation est
# une fonction TOM pure et deterministe (marche pseudo-aleatoire
# figee, somme de valeurs de pieces). On compare, element par
# element, l'evaluation sequentielle et l'evaluation parallele, puis
# le meilleur score du lot par une reduction parallele (max).

import parallel

extern def par_enregistrer_map(f: fn(Int) -> Int) -> Int
extern def par_enregistrer_combine(f: fn(Int, Int) -> Int) -> Int

def eval_position(graine: Int) -> Int:
    # Marche deterministe bornee (modulo 2^31) : aucun debordement,
    # l'arithmetique TOM restant verifiee de bout en bout.
    let mut etat = (graine * 1103515245 + 12345) % 2147483648
    let mut score = 0
    let mut pas = 0
    while pas < 20000:
        etat = (etat * 1103515245 + 12345) % 2147483648
        let v = (etat / 65536) % 13
        score += (v - 6) * ((pas % 5) + 1)
        pas += 1
    return score

def max2(a: Int, b: Int) -> Int:
    if a > b:
        return a
    return b

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def main() -> Int:
    unsafe:
        let _r1 = par_enregistrer_map(eval_position)
        let _r2 = par_enregistrer_combine(max2)
    let n = 512
    let mut positions = array_new[Int]()
    let mut i = 0
    while i < n:
        positions = array_push[Int](positions, i + 1)
        i += 1
    let t0 = monotonic_ns()
    let mut seq = array_new[Int]()
    i = 0
    while i < n:
        seq = array_push[Int](seq, eval_position(positions[i]))
        i += 1
    let t1 = monotonic_ns()
    let par = parallel.map_par(positions, 4)
    let t2 = monotonic_ns()
    i = 0
    while i < n:
        assert(par[i] == seq[i], "evaluation parallele differente de la sequentielle")
        i += 1
    let meilleur_seq = parallel.reduce_par(seq, -999999999, 1)
    let meilleur_par = parallel.reduce_par(seq, -999999999, 4)
    assert(meilleur_seq == meilleur_par, "meilleur score different")
    dit(concat("positions evaluees : ", to_string(n)))
    dit(concat("sequentiel : ", concat(to_string((t1 - t0) / 1000000), " ms")))
    dit(concat("parallele 4 fils : ", concat(to_string((t2 - t1) / 1000000), " ms")))
    dit(concat("meilleur score du lot : ", to_string(meilleur_par)))
    dit("evaluations identiques element par element : OK")
    return 0
```

Sortie réelle (même réserve sur les temps que l'exemple C) :

```
positions evaluees : 512
sequentiel : 54 ms
parallele 4 fils : 21 ms
meilleur score du lot : 5071
evaluations identiques element par element : OK
```

## 8. Les chiffres de la marche 1

Mesures prises le 23 décembre 2026, **sur une machine virtuelle
partagée (~1,5 CPU effectif, 4 vCPU vus)** — à remesurer sur machine
calme avant tout facteur définitif :

- **Identité parallèle = séquentiel** : π(60 000)×16 = **96 912**
  des deux côtés ; transformation sur 1 000 éléments ; réduction
  ordre-sensible égale au pli séquentiel ; tableaux vide / 1 élément
  / 100 000 éléments ; entrée inchangée après les appels.
- **Déterminisme** : batterie complète exécutée **20 fois, 20/20
  réussies, une seule empreinte de sortie**.
- **Échecs** : trois programmes d'échec éprouvés, tous en sortie
  **101**, aucun résultat partiel présenté comme complet
  (TOM-RUN-001 côté ouvrier, TOM-RUN-003 côté sommes C).
- **Lot lourd** 256 × π(20 000), même code TOM des deux côtés :
  séquentiel **1 854 ms** ; 1 fil 1 851 ms ; 2 fils **1 295 ms** ;
  4 fils 1 200 ms. Sur cette VM plafonnée à ~1,5 CPU, le gain utile
  s'arrête vers 2 fils (≈ ×1,4–1,6) ; 4 fils n'ajoute rien de stable.
- **Évaluation de lot** type moteur d'échecs : 512 positions,
  **54 ms** séquentiel contre **20 ms** à 4 fils, évaluations
  identiques élément par élément.

En résumé, pour écrire du TOM parallèle aujourd'hui : une fonction
pure `Int -> Int`, enregistrée une fois par le patron de la section
2, un tableau immuable, et un résultat **déterministe** — le reste
(les acteurs, la concurrence structurée dans le langage) n'existe
pas encore et ne doit pas être supposé.


---

# SEPTIÈME PARTIE — AJOUT DU 31 DÉCEMBRE 2026 : std.net et les acteurs

Fiche de la bibliothèque (format des entrées de la bibliothèque
standard, à titre de repère — `std.net` n'est **pas** une entrée de
`LANGAGE/stdlib-api.toml` : ce n'est pas un module embarqué dans
`tomc`, mais une bibliothèque FFI livrée avec le kit, comme
`std.parallel` à la sixième partie) :

```text
nom              std.net (+ acteurs)
statut           bibliothèque ajoutée le 31 décembre 2026 ;
                 construite et éprouvée le 30 décembre 2026
                 (marches 1, 2, acteurs 0, v1), tomc 2.0.0
modules          net (unsafe, FFI) : demander_capacite, ecouter,
                 ecouter_sur, accepter, connecter, facettes,
                 lire, ecrire, envelopper_serveur,
                 envelopper_connexion, nouveau_gardien, revoquer,
                 fermer_connexion, fermer_serveur, nom_erreur ;
                 types CapaciteEcoute, Gardien, Serveur,
                 Connexion, FacetteLecture, FacetteEcriture,
                 PaireFacettes ; enum NetErreur
                 http (pur) : analyser, construire, reponse_texte,
                 entete, raison, fin_entetes, type_contenu,
                 resoudre_chemin, decoder_pourcent, octets_egaux,
                 limite_entetes, limite_corps ;
                 types Entete, Requete, Reponse ; enum ErreurHttp
                 http_client (pur) : construire_requete_get,
                 analyser_reponse, reponse_complete, entete_client,
                 nom_erreur_client ; type ReponseClient ;
                 enum ErreurClient
                 acteurs (unsafe, FFI) : creer, naitre, envoyer,
                 etat, morts, perdus, traites, fils_actifs,
                 fils_systeme, fermer ; enum ActErreur
                 acteurs_codec (pur) : emballer et accesseurs
                 taches (unsafe, FFI) : creer, soumettre, fermer,
                 soumises, traites, echecs, rejetes, fils_actifs,
                 fils_systeme, est_pleine, nom_erreur ;
                 enum TacheErreur
aides C          net_aide.c (sockets POSIX, version canonisée de
                 la marche v1 : verrou global de la table de
                 poignées) ; acteurs_aide.c + acteurs_aide.h
                 (moteur à messages et section ACTT, version
                 canonisée de la marche v1)
sources          EXEMPLES/net/ du kit (modules, programmes de
                 référence, tests, exemples vérifiés)
limites          pas de TLS, IPv4 seulement, pas de keep-alive,
                 chunked refusé ; handlers à messages en Int
                 seulement (marche D-PAR-11 à venir)
```

# Chapitre 19 — `std.net` : le réseau TCP et HTTP, et les acteurs

> **Ajout du 31 décembre 2026.** Ce chapitre ne fait pas partie du
> langage TOM 1.6 d'origine : il décrit `std.net`, la **bibliothèque**
> réseau (TCP et HTTP) et les **acteurs**, construits et éprouvés en
> quatre marches le 30 décembre 2026 avec tomc 2.0.0 (marche 1 :
> serveur séquentiel ; marche 2 : client ; prototype « acteurs 0 » ;
> marche v1 : serveur à acteurs de tâche), et intégrés à ce kit sur
> la décision de Thomas. Tous les exemples de ce chapitre ont été
> compilés et exécutés par le compilateur réel lors de l'intégration ;
> les sorties montrées sont les sorties réelles observées, et le
> script `EXEMPLES/net/exemples/verifier.sh` les rejoue toutes
> (6/6 lors de l'intégration, ainsi que les portes des quatre
> marches, rejouées contre le paquet du kit).

## 1. Ce que c'est — et ce que ce n'est pas

`std.net` est une **bibliothèque**, pas une construction du
langage — comme `std.parallel` au chapitre 18. Elle est écrite en
TOM au-dessus d'une aide C appelée par la FFI (sockets POSIX).
Le langage TOM lui-même n'a **ni socket, ni mot-clé nouveau** :
un programme qui utilise `std.net` reste un programme TOM
ordinaire ; les appels `extern` sont confinés au seul module
`net`, qui est le seul module `unsafe` de l'ensemble. Le code
utilisateur n'écrit jamais d'`unsafe`.

Ce que les trois marches fournissent aujourd'hui :

- **un transport TCP IPv4** : écouter, accepter, connecter, lire,
  écrire, fermer — avec des poignées opaques et des erreurs en
  valeurs (`Result`), jamais un arrêt du programme sur un échec
  réseau prévisible ;
- **un module HTTP pur** au-dessus du transport : analyser une
  requête et construire une réponse sont des calculs sur des
  tableaux d'octets, testables sans réseau ;
- **deux programmes de référence** : un serveur de fichiers
  statiques **séquentiel** (la v0, marche 1) et un **client HTTP**
  minimal (marche 2) ;
- **les acteurs**, en deux formes éprouvées : les acteurs à
  messages du prototype « acteurs 0 », et l'**acteur de tâche**
  dont le serveur **v1** (un acteur par connexion) est le premier
  consommateur.

Ce qui **n'existe pas**, ne le suppose jamais :

- **pas de TLS** : le chiffrement reste dehors (en production,
  un reverse proxy le termine devant le serveur TOM) ;
- **pas d'IPv6**, pas de DNS applicatif au-delà du résolveur
  système, pas de keep-alive, et l'encodage de transfert
  `chunked` est **refusé proprement**, pas décodé ;
- **pas de syntaxe d'acteurs dans le langage** : les acteurs
  livrés sont une bibliothèque (décision A-08 de la spec
  acteurs) ; les handlers à messages ne transportent que des
  `Int` (voir les limites, section 11).

Décisions de conception que ce chapitre applique : D-NET-01 à
D-NET-10 (note de conception `std.net`), D-PAR-07 et D-PAR-08
(déterminisme ; vivier fixe), A-01 à A-09 (spec acteurs v1,
validée par Thomas le 30 décembre 2026), et les trois principes
du langage E adoptés le 28 décembre 2026 (section 3).

## 2. Le modèle en un coup d'œil

```
programme TOM (serveur, client, démo)
   │  fonctions ordinaires, erreurs en Result
   ├── module http        PUR : octets -> Requete, Reponse -> octets
   ├── module http_client PUR : requete GET, analyse de reponse
   ├── module acteurs / taches : portées, files, vivier de fils
   └── module net         seul module unsafe : enveloppe FFI
          │  appels extern confinés ici
       aides C (sockets POSIX, table de poignées, vivier)
```

Trois disciplines traversent tout l'ensemble :

- **Le pur au centre, les effets aux bords.** Tout ce qui peut
  être un calcul l'est : l'analyseur HTTP est pur de bout en
  bout (20 fonctions sur 20 dans la marche 1). Seuls `net`, les
  aides C et les programmes font des effets.
- **Aucune entrée réseau ne peut tuer le serveur.** Tout ce qui
  vient du réseau est validé avant usage, borné (section 10),
  et tout échec prévisible est un `Err` nommé. Un arrêt fatal
  (code 101) provoqué par une entrée externe est un défaut,
  pas un comportement.
- **Le déterminisme où il est promis, dit où il ne l'est pas.**
  Le serveur v0 est séquentiel : mêmes requêtes, mêmes réponses,
  dans l'ordre. Le serveur v1 est concurrent : les réponses à
  chaque requête restent celles de la v0 (prouvé à l'octet près,
  porte V1-1), mais l'entrelacement des connexions dépend de
  l'arrivée réelle (spec acteurs, A-05).

## 3. Les principes d'E : capacité, facettes, gardien

L'API de `net` applique trois principes empruntés au langage E,
adoptés le 28 décembre 2026. Ce sont des **formes d'API** : ils
tiennent par construction, pas par vérification à l'exécution.

1. **Capacité d'écoute remise explicitement.** La seule façon
  d'écouter est `ecouter(cap, port)` ou `ecouter_sur(cap, …)`,
  qui exigent une valeur `CapaciteEcoute`. Cette valeur ne
  s'obtient que par `demander_capacite()`, pensée pour être
  appelée par le programme principal au démarrage, puis **remise**
  à qui doit écouter. Qui n'a pas reçu la capacité ne peut pas
  écouter. L'aide C vérifie en outre que le jeton a bien été
  émis : un jeton forgé (`CapaciteEcoute(999999)`) est refusé en
  `Err(AdresseIndisponible)` — démontré à l'exemple D.
2. **Facettes.** `accepter` et `connecter` rendent une
  `Connexion` ; `facettes(c)` la scinde en une `FacetteLecture`
  (seule fonction : `lire`) et une `FacetteEcriture` (seule
  fonction : `ecrire`). On peut transmettre la seule facette
  lecture à un sous-programme : il ne pourra pas écrire, parce
  qu'**aucune fonction d'écriture ne prend de `FacetteLecture`**
  — le programme qui essaie est refusé à la compilation
  (TOM-TYPE-001, porte N7 de la marche 1).
3. **Gardien révocable.** `envelopper_serveur` et
  `envelopper_connexion` associent un `Gardien` à un accès ;
  `revoquer(g)` coupe l'accès : les opérations suivantes rendent
  `Err(Revoquee)`, sans arrêt, et le programme continue —
  démontré à l'exemple D, où le même programme sert ensuite une
  requête complète sur un nouveau serveur.

## 4. L'interface du module `net`

Le programme utilisateur fait `import net`. Types opaques côté
TOM (des `struct` à un ou deux entiers : l'identifiant de la
poignée dans la table de l'aide C, et l'identifiant du gardien) :

| Type | Rôle |
|---|---|
| `CapaciteEcoute` | Jeton-capacité : condition pour écouter (principe 1). |
| `Gardien` | État révocable associable à un serveur ou une connexion (principe 3). |
| `Serveur` | Socket d'écoute. Ne s'obtient que par `ecouter` / `ecouter_sur`. |
| `Connexion` | Une connexion TCP, acceptée ou sortante. |
| `FacetteLecture` / `FacetteEcriture` | Vues réduites d'une connexion (principe 2). |
| `PaireFacettes` | Les deux facettes rendues ensemble par `facettes`. |

| Fonction | Effet |
|---|---|
| `demander_capacite() -> Result[CapaciteEcoute, NetErreur]` | Émet la capacité d'écoute (au démarrage, par le programme principal). |
| `nouveau_gardien() -> Result[Gardien, NetErreur]` | Crée un gardien actif. |
| `revoquer(g)` | Révoque un gardien : geste ordinaire, sans retour d'erreur. |
| `ecouter(cap, port) -> Result[Serveur, NetErreur]` | Écoute sur 127.0.0.1 (défaut D-NET-07). |
| `ecouter_sur(cap, adresse, port) -> Result[Serveur, NetErreur]` | Écoute sur une adresse IPv4 donnée. |
| `envelopper_serveur(s, g) -> Serveur` | Associe un gardien à un serveur. |
| `envelopper_connexion(c, g) -> Connexion` | Associe un gardien à une connexion. |
| `accepter(s) -> Result[Connexion, NetErreur]` | Accepte la prochaine connexion (bloquant ; `Err(Revoquee)` immédiat si le gardien du serveur est révoqué). |
| `connecter(hote, port) -> Result[Connexion, NetErreur]` | Connexion sortante (marche 2) : adresse IPv4 ou nom résolu par `getaddrinfo` côté C ; connexion bornée à 10 s. |
| `facettes(c) -> PaireFacettes` | Scinde une connexion en ses deux facettes. |
| `lire(f: FacetteLecture, maximum) -> Result[Array[UInt], NetErreur]` | Lit au plus `maximum` octets ; 0 octet du pair devient `Err(ConnexionFermee)`. |
| `ecrire(f: FacetteEcriture, octets) -> Result[Int, NetErreur]` | Écrit tous les octets ; rend le nombre écrit. |
| `fermer_connexion(c)`, `fermer_serveur(s)` | Fermetures. |
| `nom_erreur(e) -> String` | Nom lisible d'une erreur, pour les journaux. |

Les données voyagent en **octets** (`Array[UInt]`) : les
en-têtes HTTP sont de l'ASCII, mais les corps peuvent être
binaires (la marche 2 a fait traverser un PNG réel de
145 638 octets à l'octet près, dans les deux sens).

`NetErreur` est un `enum` fermé, traité par `match` :

| Variante | Quand |
|---|---|
| `AdresseIndisponible` | Port déjà pris, adresse invalide, nom d'hôte inconnu, jeton de capacité forgé. |
| `ConnexionFermee` | Le pair a fermé (lecture à 0 octet). |
| `DelaiDepasse` | Délai socket dépassé (10 s, côté aide C). |
| `Refusee` | Connexion sortante refusée par le pair (produite depuis la marche 2). |
| `Revoquee` | Opération sur un accès dont le gardien a été révoqué. |
| `Systeme` | Tout autre échec de l'aide C. |

## 5. Le module `http` : le HTTP est un calcul

Le HTTP ne vit **pas** dans le transport (D-NET-04). Le module
`http` est pur : `analyser(octets) -> Result[Requete, ErreurHttp]`
décode une requête complète (méthode, chemin, version, en-têtes,
corps selon `Content-Length`) ; `construire(reponse,
inclure_corps) -> Array[UInt]` produit les octets d'une réponse,
avec un `Content-Length` toujours compté **en octets** — le
piège classique : « é » vaut 1 caractère et 2 octets, et c'est
15 et non 14 qu'il faut annoncer pour « Club d'échecs » suivi
d'un saut de ligne (exemple A). Le module fournit aussi
`type_contenu(chemin)` (html, css, txt, jpg, png, sinon
`application/octet-stream`) et `resoudre_chemin(racine, demande)`
: décodage `%XX` **d'abord**, normalisation ensuite, et refus
(`None`) de toute traversée `..` — le fichier visé n'est jamais
servi (porte N3).

`ErreurHttp` a trois variantes : `Malformee`,
`EnTetesTropGrands`, `CorpsTropGrand` (bornes : en-têtes
≤ 16 Ko, corps ≤ 1 Mo — section 10).

### Exemple A — le module HTTP sans réseau (ex1_http_pur.tom)

```tom
# Exemple 1 — le module http, sans aucun reseau.
# Le module http est PUR : analyser une requete et construire une
# reponse sont des calculs sur des tableaux d'octets, testables
# sans socket. Ce programme n'ouvre rien : il montre l'analyseur,
# le constructeur, le piege caracteres/octets du Content-Length,
# les types de contenu et le confinement des chemins.
import http

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def nom_erreur_http(e: http.ErreurHttp) -> String:
    match e:
        Malformee:
            return "Malformee"
        EnTetesTropGrands:
            return "EnTetesTropGrands"
        CorpsTropGrand:
            return "CorpsTropGrand"

def main() -> Int:
    # 1) Analyser une requete figee.
    let bruts = string_bytes("GET /pages/le-club.html HTTP/1.0\r\nHost: exemple\r\n\r\n")
    match http.analyser(bruts):
        Err(e):
            dit(concat("analyse d'une bonne requete : Err(", concat(nom_erreur_http(e), ")")))
            return 1
        Ok(req):
            dit(concat("methode : ", req.methode))
            dit(concat("chemin : ", req.chemin))
            dit(concat("version : ", req.version))
            match http.entete(req, "host"):
                Some(v):
                    dit(concat("en-tete Host : ", v))
                None:
                    dit("en-tete Host : absent")
    # 2) Une requete absurde est une valeur d'erreur, pas un arret.
    match http.analyser(string_bytes("nimporte quoi\r\n\r\n")):
        Ok(_):
            dit("requete absurde : analysee a tort")
            return 1
        Err(e):
            dit(concat("requete absurde : Err(", concat(nom_erreur_http(e), ")")))
    # 3) Construire une reponse : Content-Length compte les OCTETS.
    #    « Club d'echecs » suivi d'un saut de ligne : 14 caracteres,
    #    mais 15 octets en UTF-8 (le e accentue en vaut 2).
    let rep = http.reponse_texte(200, "Club d'échecs\n")
    let octets = http.construire(rep, true)
    match string_from_bytes(octets):
        Ok(texte):
            dit("--- reponse construite ---")
            dit(texte)
            dit("--------------------------")
        Err(_):
            dit("reponse non convertible en texte")
            return 1
    dit(concat("octets du corps : ", to_string(array_len[UInt](rep.corps))))
    # 4) Types de contenu d'apres l'extension.
    dit(concat("page.html -> ", http.type_contenu("page.html")))
    dit(concat("photo.jpg -> ", http.type_contenu("photo.jpg")))
    dit(concat("image.png -> ", http.type_contenu("image.png")))
    dit(concat("archive.bin -> ", http.type_contenu("archive.bin")))
    # 5) Confinement : un chemin normal se resout sous la racine,
    #    une traversee (meme encodee) est refusee.
    match http.resoudre_chemin("site", "/pages/le-club.html"):
        Some(p):
            dit(concat("/pages/le-club.html -> ", p))
        None:
            dit("/pages/le-club.html -> refuse a tort")
            return 1
    match http.resoudre_chemin("site", "/../secret.txt"):
        Some(p):
            dit(concat("/../secret.txt -> ", concat(p, " (servi a tort !)")))
            return 1
        None:
            dit("/../secret.txt -> refuse")
    match http.resoudre_chemin("site", "/%2e%2e/secret.txt"):
        Some(p):
            dit(concat("/%2e%2e/secret.txt -> ", concat(p, " (servi a tort !)")))
            return 1
        None:
            dit("/%2e%2e/secret.txt -> refuse")
    return 0
```

Sortie réelle :

```
methode : GET
chemin : /pages/le-club.html
version : HTTP/1.0
en-tete Host : exemple
requete absurde : Err(Malformee)
--- reponse construite ---
HTTP/1.0 200 OK
Content-Type: text/plain; charset=utf-8
Content-Length: 15
Connection: close

Club d'échecs

--------------------------
octets du corps : 15
page.html -> text/html; charset=utf-8
photo.jpg -> image/jpeg
image.png -> image/png
archive.bin -> application/octet-stream
/pages/le-club.html -> site/pages/le-club.html
/../secret.txt -> refuse
/%2e%2e/secret.txt -> refuse
```

## 6. Le serveur séquentiel v0

La boucle de service est mince et impure : accepter → lire en
accumulant jusqu'à la fin des en-têtes (les lectures TCP sont
**partielles** : un seul `lire` ne rend presque jamais une
requête entière) → analyser par le module pur → servir le
fichier confiné à la racine → journaliser → fermer. Une ligne de
journal par requête (D-NET-09) : méthode, chemin, statut,
octets du corps servi. Le **mode borné** (D-NET-06) — au plus N
requêtes, puis arrêt propre, code 0, sockets fermées — est ce
qui rend le serveur testable de bout en bout sans signaux, que
TOM ne sait pas encore recevoir.

### Exemple B — un mini-serveur de fichiers statiques (ex2_mini_serveur.tom)

Version condensée, à but pédagogique, du programme `serveur.tom`
de la marche 1 : même bibliothèque, même modèle. Le pilote
Python de l'exemple joue quatre requêtes brutes : la page
d'accueil (corps comparé au fichier), un absent, un POST, une
traversée.

```tom
# Exemple 2 — un mini-serveur de fichiers statiques (v0 sequentielle).
# Version condensee, a but pedagogique, du programme serveur.tom de
# la marche 1 : meme bibliotheque (net + http), meme modele —
# accepter -> traiter -> fermer -> recommencer (D-NET-03) — et mode
# borne : au plus N requetes, puis arret propre (D-NET-06).
# La capacite d'ecoute est demandee par le programme principal puis
# remise a ecouter (principe E n.1) ; chaque connexion est traitee
# par ses facettes separees (principe E n.2).
# Usage : ex2_mini_serveur [racine] [port] [max_requetes]
import std.fs
import net
import http

def dit(s: String):
    let _r = stdout_write(s)

def journal(methode: String, chemin: String, statut: Int, octets: Int):
    dit(concat(methode, concat(" ", concat(chemin, concat(" ", concat(to_string(statut), concat(" ", concat(to_string(octets), "\n"))))))))

def entier_ou(texte: String, defaut: Int) -> Int:
    match parse_int(texte):
        Ok(v):
            return v
        Err(_):
            return defaut

def argument(indice: Int, defaut: String) -> String:
    if arg_count() > indice:
        match arg(indice):
            Some(s):
                return s
            None:
                return defaut
    return defaut

# Accumule les lectures jusqu'a la fin des en-tetes (les lectures
# TCP sont partielles : piege n.2 de la note de conception). Toute
# erreur rend None : l'appelant repond 400 ou ferme, jamais d'arret.
def lire_requete(f: net.FacetteLecture) -> Option[Array[UInt]]:
    let mut tampon = array_new[UInt]()
    let mut tours = 0
    while tours < 200:
        tours += 1
        if http.fin_entetes(tampon) >= 0:
            return Some(tampon)
        if array_len[UInt](tampon) > http.limite_entetes():
            return None
        match net.lire(f, 8192):
            Ok(morceau):
                for b in morceau:
                    tampon = array_push[UInt](tampon, b)
            Err(_):
                if array_len[UInt](tampon) > 0:
                    return Some(tampon)
                return None
    return Some(tampon)

def repondre(f: net.FacetteEcriture, rep: http.Reponse, inclure_corps: Bool):
    let _n = net.ecrire(f, http.construire(rep, inclure_corps))

def traiter(c: net.Connexion, racine: String):
    let paires = net.facettes(c)
    match lire_requete(paires.lecture):
        None:
            journal("-", "-", 400, 0)
        Some(octets):
            match http.analyser(octets):
                Err(_):
                    repondre(paires.ecriture, http.reponse_texte(400, "requete malformee\n"), true)
                    journal("-", "-", 400, 0)
                Ok(req):
                    if req.methode != "GET" and req.methode != "HEAD":
                        repondre(paires.ecriture, http.reponse_texte(405, "methode non geree\n"), true)
                        journal(req.methode, req.chemin, 405, 0)
                    else:
                        match http.resoudre_chemin(racine, req.chemin):
                            None:
                                repondre(paires.ecriture, http.reponse_texte(404, "introuvable\n"), req.methode == "GET")
                                journal(req.methode, req.chemin, 404, 0)
                            Some(chemin):
                                let mut cible = chemin
                                if fs.is_dir(cible):
                                    cible = concat(cible, "/index.html")
                                if not fs.exists(cible) or fs.is_dir(cible):
                                    repondre(paires.ecriture, http.reponse_texte(404, "introuvable\n"), req.methode == "GET")
                                    journal(req.methode, req.chemin, 404, 0)
                                else:
                                    match fs.read_bytes(cible):
                                        Ok(contenu):
                                            repondre(paires.ecriture, http.Reponse(200, http.type_contenu(cible), contenu), req.methode == "GET")
                                            journal(req.methode, req.chemin, 200, array_len[UInt](contenu))
                                        Err(_):
                                            repondre(paires.ecriture, http.reponse_texte(404, "introuvable\n"), req.methode == "GET")
                                            journal(req.methode, req.chemin, 404, 0)

def main() -> Int:
    let racine = argument(0, "site")
    let port = entier_ou(argument(1, "18941"), 18941)
    let maximum = entier_ou(argument(2, "1"), 1)
    match net.demander_capacite():
        Err(e):
            dit(concat("capacite refusee: ", concat(net.nom_erreur(e), "\n")))
            return 1
        Ok(cap):
            match net.ecouter(cap, port):
                Err(e):
                    dit(concat("ecoute impossible: ", concat(net.nom_erreur(e), "\n")))
                    return 1
                Ok(serveur):
                    dit(concat("EN_ECOUTE ", concat(to_string(port), "\n")))
                    let mut servi = 0
                    let mut en_panne = false
                    while servi < maximum and not en_panne:
                        match net.accepter(serveur):
                            Ok(c):
                                traiter(c, racine)
                                net.fermer_connexion(c)
                                servi += 1
                            Err(e):
                                dit(concat("acceptation impossible: ", concat(net.nom_erreur(e), "\n")))
                                en_panne = true
                    net.fermer_serveur(serveur)
                    dit(concat("ARRET_PROPRE requetes=", concat(to_string(servi), "\n")))
                    if en_panne:
                        return 1
                    return 0
```

Sortie réelle (le pilote, puis le journal du serveur) :

```
GET / -> 200, corps identique au fichier (164 octets) : oui
GET /absent -> 404
POST / -> 405
GET /../secret.txt -> 404
--- journal du serveur ---
EN_ECOUTE 18941
GET / 200 164
GET /absent 404 0
POST / 405 0
GET /../secret.txt 404 0
ARRET_PROPRE requetes=4
```

## 7. Le client

La marche 2 a ajouté `connecter(hote, port)` à la même
bibliothèque — extension additive, la marche 1 n'a pas été
réécrite. La `Connexion` rendue est une connexion ordinaire :
facettes, gardien et fermeture s'y appliquent tels quels.
Au-dessus, le module `http_client` est pur comme `http` :
`construire_requete_get(hote, port, chemin)` produit les octets
d'un GET HTTP/1.0, et `analyser_reponse(octets)` décode une
réponse (statut, en-têtes, corps selon `Content-Length` ;
`chunked` → `Err(EncodageNonGere)`, limite dite).

### Exemple C — le programme client de la marche 2 (ex3_client.tom)

C'est le programme livré par la marche 2, reproduit tel quel :
il écrit le corps reçu dans un fichier et rend 0 (200 écrit),
1 (erreur explicite) ou 2 (statut ≠ 200, corps non écrit).
L'exemple le lance contre un serveur indépendant
(`python3 -m http.server`, l'oracle de la porte C3), puis contre
un port fermé.

```tom
# Programme client : demonstration du client HTTP de std.net
# (marche 2). Role : ouvrir une connexion TCP par le module net
# (connecter), envoyer une requete GET construite par le module
# pur http_client, accumuler la reponse jusqu'a sa completion ou
# la fermeture du pair, l'analyser par http_client, et ecrire le
# corps recu dans un fichier (std.fs.write_bytes).
# Usage : client [hote] [port] [chemin] [fichier_sortie]
# Defauts : 127.0.0.1, 18731, /, recu.bin.
# Codes de sortie : 0 = reponse 200 ecrite ; 1 = erreur reseau,
# reponse inutilisable ou ecriture impossible (message explicite
# sur la sortie standard) ; 2 = statut HTTP autre que 200.
# Aucune erreur reseau ou reponse adverse ne provoque d'arret
# fatal : tout passe par Result (D-NET-05).
import std.fs
import net
import http
import http_client

def ecrire(s: String):
    let _r = stdout_write(s)

def entier_ou(texte: String, defaut: Int) -> Int:
    match parse_int(texte):
        Ok(v):
            return v
        Err(_):
            return defaut

def argument(indice: Int, defaut: String) -> String:
    if arg_count() > indice:
        match arg(indice):
            Some(s):
                return s
            None:
                return defaut
    return defaut

# Accumule la reponse : lit par morceaux jusqu'a ce que
# http_client la declare complete (Content-Length satisfait) ou
# que le pair ferme (fin normale d'une reponse delimitee par la
# fermeture). Toute autre erreur de lecture est rendue telle
# quelle. La taille totale est bornee (D-NET-05).
def lire_reponse(f: net.FacetteLecture) -> Result[Array[UInt], net.NetErreur]:
    let mut tampon = array_new[UInt]()
    let mut tours = 0
    while tours < 400:
        tours += 1
        if http_client.reponse_complete(tampon):
            return Ok(tampon)
        if array_len[UInt](tampon) > http.limite_entetes() + http.limite_corps():
            return Ok(tampon)
        match net.lire(f, 8192):
            Ok(morceau):
                for b in morceau:
                    tampon = array_push[UInt](tampon, b)
            Err(e):
                match e:
                    ConnexionFermee:
                        return Ok(tampon)
                    _:
                        return Err(e)
    return Ok(tampon)

def main() -> Int:
    let hote = argument(0, "127.0.0.1")
    let port = entier_ou(argument(1, "18731"), 18731)
    let chemin = argument(2, "/")
    let sortie = argument(3, "recu.bin")
    match net.connecter(hote, port):
        Err(e):
            ecrire(concat("connexion impossible: ", concat(net.nom_erreur(e), "\n")))
            return 1
        Ok(c):
            let paires = net.facettes(c)
            let requete = http_client.construire_requete_get(hote, port, chemin)
            match net.ecrire(paires.ecriture, requete):
                Err(e):
                    ecrire(concat("envoi impossible: ", concat(net.nom_erreur(e), "\n")))
                    net.fermer_connexion(c)
                    return 1
                Ok(_):
                    match lire_reponse(paires.lecture):
                        Err(e):
                            ecrire(concat("lecture impossible: ", concat(net.nom_erreur(e), "\n")))
                            net.fermer_connexion(c)
                            return 1
                        Ok(octets):
                            net.fermer_connexion(c)
                            if array_len[UInt](octets) > http.limite_entetes() + http.limite_corps():
                                ecrire("reponse trop grande\n")
                                return 1
                            match http_client.analyser_reponse(octets):
                                Err(e):
                                    ecrire(concat("reponse inutilisable: ", concat(http_client.nom_erreur_client(e), "\n")))
                                    return 1
                                Ok(rep):
                                    if rep.statut != 200:
                                        ecrire(concat("statut recu: ", concat(to_string(rep.statut), " (corps non ecrit)\n")))
                                        return 2
                                    match fs.write_bytes(sortie, rep.corps):
                                        Ok(_):
                                            ecrire(concat("STATUT 200 OCTETS ", concat(to_string(array_len[UInt](rep.corps)), "\n")))
                                            return 0
                                        Err(_):
                                            ecrire(concat("ecriture impossible: ", concat(sortie, "\n")))
                                            return 1
```

Sortie réelle :

```
$ client 127.0.0.1 18942 /index.html recu.html
STATUT 200 OCTETS 164
code de sortie : 0
corps recu : identique au fichier index.html
$ client 127.0.0.1 18999 / x.bin
connexion impossible: Refusee
code de sortie : 1
```

## 8. Les principes d'E en un programme

### Exemple D — capacité, facettes, gardien (ex5_principes_e.tom)

Version condensée de la démonstration `demo_e.tom` de la
marche 1 (porte N7). Le pilote joue les deux clients : le
premier ne reçoit **aucun octet** (l'écriture du serveur a été
révoquée avant d'avoir lieu) ; le second est servi par un
nouveau serveur du même programme, après les révocations.

```tom
# Exemple 5 — les trois principes d'E, en un programme (porte N7).
# Version condensee de la demonstration demo_e.tom de la marche 1.
#  1. Capacite : un jeton forge est refuse par l'aide C ; seule la
#     capacite remise par demander_capacite permet d'ecouter.
#  2. Facettes : la lecture passe par la FacetteLecture, l'ecriture
#     par la FacetteEcriture — le typage separe les deux pouvoirs
#     (le programme qui ecrit par une facette lecture ne compile
#     pas : voir demo_ecriture_interdite.tom de la marche 1).
#  3. Gardien revocable : apres revocation, ecrire et accepter
#     rendent Err(Revoquee) — et le programme CONTINUE : la phase 2
#     ouvre un nouveau serveur et sert une requete complete.
# Le pilote (pilote_ex5.py) joue les deux clients.
# Ports fixes : 18951 (phase 1) et 18952 (phase 2).
import net
import http

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def phase_1(cap: net.CapaciteEcoute) -> Int:
    match net.nouveau_gardien():
        Err(_):
            return 1
        Ok(gardien_serveur):
            match net.ecouter(cap, 18951):
                Err(e):
                    dit(concat("ecoute impossible: ", net.nom_erreur(e)))
                    return 1
                Ok(s0):
                    let serveur = net.envelopper_serveur(s0, gardien_serveur)
                    dit("EN_ECOUTE 18951")
                    match net.accepter(serveur):
                        Err(e):
                            dit(concat("acceptation impossible: ", net.nom_erreur(e)))
                            return 1
                        Ok(c0):
                            match net.nouveau_gardien():
                                Err(_):
                                    return 1
                                Ok(gardien_conn):
                                    let c = net.envelopper_connexion(c0, gardien_conn)
                                    let paires = net.facettes(c)
                                    match net.lire(paires.lecture, 8192):
                                        Ok(_):
                                            dit("lecture par la facette lecture : Ok")
                                        Err(e):
                                            dit(concat("lecture : Err(", concat(net.nom_erreur(e), ")")))
                                    net.revoquer(gardien_conn)
                                    match net.ecrire(paires.ecriture, http.construire(http.reponse_texte(200, "ne doit pas partir\n"), true)):
                                        Ok(_):
                                            dit("ecrire apres revocation : ACCEPTE A TORT")
                                            return 1
                                        Err(e):
                                            dit(concat("ecrire apres revocation : Err(", concat(net.nom_erreur(e), ")")))
                                    net.fermer_connexion(c)
                    net.revoquer(gardien_serveur)
                    match net.accepter(serveur):
                        Ok(c):
                            dit("accepter apres revocation : ACCEPTE A TORT")
                            net.fermer_connexion(c)
                            return 1
                        Err(e):
                            dit(concat("accepter apres revocation : Err(", concat(net.nom_erreur(e), ")")))
                    net.fermer_serveur(serveur)
                    return 0

def phase_2(cap: net.CapaciteEcoute) -> Int:
    match net.nouveau_gardien():
        Err(_):
            return 1
        Ok(g2):
            match net.ecouter(cap, 18952):
                Err(e):
                    dit(concat("ecoute 2 impossible: ", net.nom_erreur(e)))
                    return 1
                Ok(s2):
                    let serveur2 = net.envelopper_serveur(s2, g2)
                    dit("EN_ECOUTE 18952")
                    match net.accepter(serveur2):
                        Err(e):
                            dit(concat("acceptation 2 impossible: ", net.nom_erreur(e)))
                            return 1
                        Ok(c):
                            let paires = net.facettes(c)
                            match net.lire(paires.lecture, 8192):
                                Ok(_):
                                    let _n = net.ecrire(paires.ecriture, http.construire(http.reponse_texte(200, "ok-apres-revocation\n"), true))
                                Err(e):
                                    dit(concat("lecture 2 impossible: ", net.nom_erreur(e)))
                            net.fermer_connexion(c)
                            dit("requete apres revocation : servie")
                    net.fermer_serveur(serveur2)
                    return 0

def main() -> Int:
    match net.ecouter(net.CapaciteEcoute(999999), 18951):
        Ok(s):
            dit("jeton forge : ACCEPTE A TORT")
            net.fermer_serveur(s)
            return 1
        Err(e):
            dit(concat("jeton forge : Err(", concat(net.nom_erreur(e), ")")))
    match net.demander_capacite():
        Err(e):
            dit(concat("capacite refusee: ", net.nom_erreur(e)))
            return 1
        Ok(cap):
            let r1 = phase_1(cap)
            if r1 != 0:
                return r1
            let r2 = phase_2(cap)
            if r2 != 0:
                return r2
            dit("DEMO_E_TERMINEE")
            return 0
```

Sortie réelle (le pilote, puis le journal du programme) :

```
client 1 : octets recus = 0
client 2 : corps recu = ok-apres-revocation
--- journal du programme ---
jeton forge : Err(AdresseIndisponible)
EN_ECOUTE 18951
lecture par la facette lecture : Ok
ecrire apres revocation : Err(Revoquee)
accepter apres revocation : Err(Revoquee)
EN_ECOUTE 18952
requete apres revocation : servie
DEMO_E_TERMINEE
```

## 9. Les acteurs à messages (prototype « acteurs 0 »)

La spec acteurs (A-01 à A-09) définit la seule forme de
concurrence de TOM en dehors du parallélisme de données : un
**acteur** est un état privé et une file de messages ; il traite
ses messages **un par un, dans l'ordre** ; les acteurs ne
partagent **aucune mémoire** et coopèrent uniquement par
messages (des valeurs). Une adresse d'acteur est une capacité
(A-07) : on ne peut envoyer qu'à un acteur dont on détient
l'adresse. Les acteurs naissent dans une **portée** (A-04) qui
ne se ferme que lorsque tous ses acteurs sont terminés — pas
d'acteur orphelin, pas de fil oublié. Chaque boîte aux lettres
est **bornée** (A-03) : file pleine, l'envoi bloquant attend —
jamais de perte silencieuse. Un acteur dont le handler signale
une erreur **meurt seul** (A-06) : la portée est notifiée, ses
messages restants sont comptés, les autres continuent ; la
portée choisit à la création entre arrêt notifié et redémarrage
à l'état initial.

En bibliothèque (A-08), le handler est une `def` **pure**
`(etat: Int, message: Int) -> Int` du module de l'utilisateur,
**enregistrée** par le patron du chapitre 18 (TOM-TYPE-021/033 :
la bibliothèque ne peut pas enregistrer un handler à la place
du programme). Le `Int` rendu est un résultat **emballé** par le
module pur `acteurs_codec` : nouvel état, au plus un envoi
(destinataire + message), et un drapeau de mort. Le handler ne
fait donc aucun effet : ses envois sont des données que le
moteur route.

L'interface du module `acteurs` : `creer(nfils, mode)` ouvre une
portée (vivier fixe créé aussitôt) ; `naitre(p, handler, etat,
capacite)` fait naître un acteur et rend son adresse ;
`envoyer(p, adresse, message) -> Result[Unit, ActErreur]`
(`ActeurMort`, `PorteeFermee`, `DemandeInvalide`) ;
`etat(p, adresse)`, `morts(p)`, `perdus(p)`, `traites(p)`,
`fils_actifs(p)`, `fils_systeme()` donnent états et statistiques ;
`fermer(p)` ferme la portée et joint les fils.

### Exemple E — ping-pong entre deux acteurs (ex4_acteurs.tom)

A reçoit le compte à rebours 99 ; chaque acteur compte ses
messages et renvoie la balle décrémentée. Attendu : 100 messages
traités, 50 par acteur — l'ordre par file et l'isolation des
états rendent ce compte exact, pas approché.

```tom
unsafe module

# Exemple 4 — deux acteurs qui se renvoient la balle (acteurs 0).
# Un acteur est un etat prive et une file de messages : il traite
# ses messages un par un, dans l'ordre, et ne partage aucune
# memoire avec les autres (spec acteurs, A-01 et A-02).
# Le handler est une def PURE (etat, message) -> Int de ce module,
# enregistree une fois par le patron d'enregistrement (TOM-TYPE-
# 021/033, comme std.parallel) ; son resultat est emballe par
# acteurs_codec : nouvel etat + au plus un envoi, en donnees.
# Ici : A recoit le compte a rebours 99 ; chaque acteur compte ses
# messages dans son etat et renvoie la balle decrementee a l'autre.
# Total attendu : 100 messages traites, 50 par acteur.

import acteurs
import acteurs_codec

extern def act_enregistrer(f: fn(Int, Int) -> Int) -> Int

def h_a(etat: Int, message: Int) -> Int:
    # A renvoie a B (adresse 1) tant que la balle n'est pas a 0.
    if message > 0:
        return acteurs_codec.emballer(etat + 1, 1, message - 1, true, false)
    return acteurs_codec.emballer(etat + 1, 0, 0, false, false)

def h_b(etat: Int, message: Int) -> Int:
    # B renvoie a A (adresse 0), symetrique.
    if message > 0:
        return acteurs_codec.emballer(etat + 1, 0, message - 1, true, false)
    return acteurs_codec.emballer(etat + 1, 0, 0, false, false)

def dit(s: String):
    let _r = stdout_write(concat(s, "\n"))

def kv(nom: String, v: Int):
    dit(concat(nom, to_string(v)))

def main() -> Int:
    let mut i_a = -1
    let mut i_b = -1
    unsafe:
        i_a = act_enregistrer(h_a)
        i_b = act_enregistrer(h_b)
    let p = acteurs.creer(2, 0)
    let a = acteurs.naitre(p, i_a, 0, 64)
    let b = acteurs.naitre(p, i_b, 0, 64)
    if p < 0 or a != 0 or b != 1:
        dit("creation impossible")
        return 1
    match acteurs.envoyer(p, a, 99):
        Err(_):
            dit("envoi initial impossible")
            return 1
        Ok(_):
            let _x = 0
    # La portee ne se ferme que lorsque tous ses acteurs sont
    # termines (A-04) : apres fermer, etats et statistiques
    # restent lisibles.
    let _f = acteurs.fermer(p)
    kv("etat A = ", acteurs.etat(p, a))
    kv("etat B = ", acteurs.etat(p, b))
    kv("traites = ", acteurs.traites(p))
    kv("morts = ", acteurs.morts(p))
    kv("perdus = ", acteurs.perdus(p))
    kv("fils actifs = ", acteurs.fils_actifs(p))
    if acteurs.etat(p, a) == 50 and acteurs.etat(p, b) == 50 and acteurs.traites(p) == 100:
        dit("ping-pong exact : OK")
        return 0
    dit("ping-pong FAUX")
    return 1
```

Sortie réelle :

```
etat A = 50
etat B = 50
traites = 100
morts = 0
perdus = 0
fils actifs = 0
ping-pong exact : OK
```

Le banc complet du prototype (portes T1 à T6 de la spec) va plus
loin : ping-pong à 10 000 messages, acteur empoisonné qui meurt
sans toucher le témoin, boîte de capacité 16 sous un producteur
rapide (2 000 messages numérotés, zéro perte, ordre gardé),
compteur partagé par messages (4 producteurs × 2 500 = 10 000
exact, trois exécutions identiques), et zéro fil survivant
après fermeture de portée, vérifié aussi de l'extérieur
(`/proc/self/status`).

## 10. Le serveur v1 : un acteur de tâche par connexion

Les handlers à messages sont des fonctions pures en `Int` : ils
ne peuvent ni attendre sur une socket, ni manipuler les valeurs
comptées (chaînes, tableaux, fichiers) dont le service HTTP a
besoin. Le serveur v1 (premier consommateur des acteurs, A-09)
utilise donc l'autre forme éprouvée : l'**acteur de tâche**, via
le module `taches`. Il garde de la spec la portée structurante,
le vivier fixe, la borne nommée et les statistiques ; il change
la forme du traitement : une fonction de service
`(poignee: Int) -> Int`, enregistrée par nom, exécutée **une
fois par naissance** — la mort de l'acteur est le retour de la
fonction (non nul = échec compté).

L'acteur d'écoute (le programme principal) détient la capacité,
accepte, et confie chaque connexion à un acteur de service qui
reconstruit sa `Connexion` depuis la poignée et exécute le
traitement complet de **sa** connexion — dans le programme livré,
le bloc de service est la copie caractère pour caractère de
celui de la v0 (porte V1-0). Borne : au plus `nfils + capfile`
connexions dans le système (8 + 16 = 24 dans le programme
livré) ; au-delà, `soumettre` rend `Err(FilePleine)` et l'acteur
d'écoute répond un refus propre **503** — après avoir vidangé la
requête du client, car fermer une socket dont le tampon contient
des données non lues provoque une réinitialisation qui détruit
la réponse en vol (constaté à la porte V1-6, corrigé, consigné).

L'interface du module `taches` : `creer(nfils, capfile)` rend la
poignée de portée ; `soumettre(p, fonction, poignee) ->
Result[Unit, TacheErreur]` (`FilePleine`, `PorteeFermee`,
`DemandeInvalide`) ; `fermer(p)` attend toutes les tâches et
joint les fils ; `soumises`, `traites`, `echecs`, `rejetes`,
`fils_actifs`, `fils_systeme` donnent les statistiques.

### Exemple F — un mini-serveur v1 (ex6_mini_serveur_v1.tom)

Version condensée de `serveur_v1.tom` : 4 fils de service, 8 en
attente. Le pilote joue quatre requêtes séquentielles ; la
preuve de concurrence proprement dite (un client lent à 3 s
pendant que cinq clients normaux sont servis) est la porte V1-2
du rapport de la marche v1, citée en section 13.

```tom
unsafe module

# Exemple 6 — le serveur v1 : un acteur de tache par connexion.
# Version condensee, a but pedagogique, de serveur_v1.tom (marche
# v1, spec acteurs A-09). L'acteur d'ecoute — ce programme
# principal — detient la capacite d'ecoute, accepte, et confie
# chaque connexion a un acteur de service ne dans la portee de
# taches ; le service execute le traitement complet de SA
# connexion (meme code de service que l'exemple 2) et meurt a son
# retour. Aucun etat TOM n'est partage entre connexions.
# Bornes : 4 fils de service + 8 en attente = 12 connexions au
# plus dans le systeme ; au-dela, soumettre rend Err(FilePleine)
# et l'acteur d'ecoute refuse proprement en 503.
# La fonction de service est enregistree par le patron
# d'enregistrement (TOM-TYPE-021/033) : ce programme declare
# l'extern et nomme sa propre def.
# Usage : ex6_mini_serveur_v1 [racine] [port] [max_connexions]
import std.fs
import net
import http
import taches

extern def actt_enregistrer(f: fn(Int) -> Int) -> Int

def dit(s: String):
    let _r = stdout_write(s)

def journal(methode: String, chemin: String, statut: Int, octets: Int):
    dit(concat(methode, concat(" ", concat(chemin, concat(" ", concat(to_string(statut), concat(" ", concat(to_string(octets), "\n"))))))))

def entier_ou(texte: String, defaut: Int) -> Int:
    match parse_int(texte):
        Ok(v):
            return v
        Err(_):
            return defaut

def argument(indice: Int, defaut: String) -> String:
    if arg_count() > indice:
        match arg(indice):
            Some(s):
                return s
            None:
                return defaut
    return defaut

def lire_requete(f: net.FacetteLecture) -> Option[Array[UInt]]:
    let mut tampon = array_new[UInt]()
    let mut tours = 0
    while tours < 200:
        tours += 1
        if http.fin_entetes(tampon) >= 0:
            return Some(tampon)
        if array_len[UInt](tampon) > http.limite_entetes():
            return None
        match net.lire(f, 8192):
            Ok(morceau):
                for b in morceau:
                    tampon = array_push[UInt](tampon, b)
            Err(_):
                if array_len[UInt](tampon) > 0:
                    return Some(tampon)
                return None
    return Some(tampon)

def repondre(f: net.FacetteEcriture, rep: http.Reponse, inclure_corps: Bool):
    let _n = net.ecrire(f, http.construire(rep, inclure_corps))

def traiter(c: net.Connexion, racine: String):
    let paires = net.facettes(c)
    match lire_requete(paires.lecture):
        None:
            journal("-", "-", 400, 0)
        Some(octets):
            match http.analyser(octets):
                Err(_):
                    repondre(paires.ecriture, http.reponse_texte(400, "requete malformee\n"), true)
                    journal("-", "-", 400, 0)
                Ok(req):
                    if req.methode != "GET" and req.methode != "HEAD":
                        repondre(paires.ecriture, http.reponse_texte(405, "methode non geree\n"), true)
                        journal(req.methode, req.chemin, 405, 0)
                    else:
                        match http.resoudre_chemin(racine, req.chemin):
                            None:
                                repondre(paires.ecriture, http.reponse_texte(404, "introuvable\n"), req.methode == "GET")
                                journal(req.methode, req.chemin, 404, 0)
                            Some(chemin):
                                let mut cible = chemin
                                if fs.is_dir(cible):
                                    cible = concat(cible, "/index.html")
                                if not fs.exists(cible) or fs.is_dir(cible):
                                    repondre(paires.ecriture, http.reponse_texte(404, "introuvable\n"), req.methode == "GET")
                                    journal(req.methode, req.chemin, 404, 0)
                                else:
                                    match fs.read_bytes(cible):
                                        Ok(contenu):
                                            repondre(paires.ecriture, http.Reponse(200, http.type_contenu(cible), contenu), req.methode == "GET")
                                            journal(req.methode, req.chemin, 200, array_len[UInt](contenu))
                                        Err(_):
                                            repondre(paires.ecriture, http.reponse_texte(404, "introuvable\n"), req.methode == "GET")
                                            journal(req.methode, req.chemin, 404, 0)

# L'acteur de service : ne pour UNE connexion, il la traite en
# entier puis la ferme. Il ne recoit que la poignee (un Int) ; la
# racine servie est relue dans les arguments du programme.
def service_connexion(poignee: Int) -> Int:
    let c = net.Connexion(poignee, 0)
    traiter(c, argument(0, "site"))
    net.fermer_connexion(c)
    return 0

def refuser(c: net.Connexion):
    let paires = net.facettes(c)
    let _vidange = lire_requete(paires.lecture)
    repondre(paires.ecriture, http.reponse_texte(503, "serveur plein\n"), true)
    journal("REFUS", "-", 503, 0)
    net.fermer_connexion(c)

def attendre_un_peu():
    let mut b = 0
    let mut j = 0
    while j < 30000000:
        b = (b + j) % 1000003
        j += 1
    let _x = b

def main() -> Int:
    let mut idx_service = -1
    unsafe:
        idx_service = actt_enregistrer(service_connexion)
    if idx_service < 0:
        dit("enregistrement du service impossible\n")
        return 2
    let port = entier_ou(argument(1, "18961"), 18961)
    let maximum = entier_ou(argument(2, "1"), 1)
    match net.demander_capacite():
        Err(e):
            dit(concat("capacite refusee: ", concat(net.nom_erreur(e), "\n")))
            return 1
        Ok(cap):
            match net.ecouter(cap, port):
                Err(e):
                    dit(concat("ecoute impossible: ", concat(net.nom_erreur(e), "\n")))
                    return 1
                Ok(serveur):
                    let p = taches.creer(4, 8)
                    if p < 0:
                        dit("portee de taches impossible\n")
                        net.fermer_serveur(serveur)
                        return 1
                    dit(concat("EN_ECOUTE ", concat(to_string(port), "\n")))
                    let mut soumis = 0
                    let mut refus = 0
                    let mut en_panne = false
                    while soumis < maximum and not en_panne:
                        match net.accepter(serveur):
                            Ok(c):
                                match taches.soumettre(p, idx_service, c.id):
                                    Ok(_):
                                        soumis += 1
                                    Err(e):
                                        if taches.est_pleine(e):
                                            refuser(c)
                                            refus += 1
                                        else:
                                            dit(concat("soumission impossible: ", concat(taches.nom_erreur(e), "\n")))
                                            net.fermer_connexion(c)
                                            en_panne = true
                            Err(e):
                                dit(concat("acceptation impossible: ", concat(net.nom_erreur(e), "\n")))
                                en_panne = true
                    let _f = taches.fermer(p)
                    let n_traites = taches.traites(p)
                    let n_echecs = taches.echecs(p)
                    let n_rejetes = taches.rejetes(p)
                    let n_actifs = taches.fils_actifs(p)
                    let mut n_systeme = taches.fils_systeme()
                    let mut scrut = 0
                    while n_systeme > 1 and scrut < 50:
                        attendre_un_peu()
                        scrut += 1
                        n_systeme = taches.fils_systeme()
                    net.fermer_serveur(serveur)
                    dit(concat("ARRET_PROPRE requetes=", concat(to_string(n_traites), "\n")))
                    dit(concat("STATS traites=", concat(to_string(n_traites), concat(" echecs=", concat(to_string(n_echecs), concat(" rejetes=", concat(to_string(n_rejetes), concat(" refus=", concat(to_string(refus), "\n")))))))))
                    dit(concat("FILS actifs=", concat(to_string(n_actifs), concat(" systeme=", concat(to_string(n_systeme), "\n")))))
                    if en_panne or n_echecs > 0 or n_actifs != 0:
                        return 1
                    return 0
```

Sortie réelle (le pilote, puis le journal du serveur) :

```
GET / -> 200, corps identique : oui
GET /style.css -> 200, corps identique : oui
GET /absent -> 404
GET / (encore) -> 200, corps identique : oui
--- journal du serveur ---
EN_ECOUTE 18961
GET / 200 164
GET /style.css 200 57
GET /absent 404 0
GET / 200 164
ARRET_PROPRE requetes=4
STATS traites=4 echecs=0 rejetes=0 refus=0
FILS actifs=0 systeme=1
```

Après la fermeture de la portée : `traites=4`, aucun échec,
aucun rejet, et **zéro fil survivant** — le compteur du moteur
dit 0, et le compteur du processus, lu de l'extérieur, est
revenu à 1 (le seul fil principal).

## 11. Erreurs, bornes et garanties

**Bornes nommées (D-NET-05), constantes dans les modules :**
en-têtes ≤ 16 Ko (`limite_entetes()`), corps ≤ 1 Mo
(`limite_corps()`), délais socket de 10 s (connexion, lecture,
écriture, côté aide C), table de poignées de l'aide C bornée,
boîtes aux lettres et files de tâches bornées et nommées à la
création. Toute entrée qui dépasse une borne devient un `Err`
ou une réponse d'erreur (400), jamais un arrêt.

**Ce qui est garanti :**

- à requêtes égales en séquentiel, la v1 rend les **mêmes
  réponses à l'octet près** que la v0 (porte V1-1 : corpus de
  12 cas comparés en réponses brutes) ;
- l'ordre des messages d'un même expéditeur vers un même acteur
  est l'ordre de traitement ; l'état d'un acteur évolue de façon
  déterministe à suite de messages égale (A-05) ;
- une portée fermée ne laisse **aucun fil survivant** (portes
  T5 et V1-5, double comptage moteur et `/proc`) ;
- aucun échec de l'aide C ne termine le processus : tout revient
  en code, converti en `NetErreur` côté TOM.

**Ce qui n'est pas garanti, et dit :** l'entrelacement des
messages d'expéditeurs différents (acteurs) et des connexions
(v1) dépend de l'arrivée réelle. Les programmes qui exigent le
déterminisme complet (D-PAR-07, les moteurs d'échecs)
n'utilisent ni les acteurs ni la v1 pour leur cœur :
`std.parallel` et la v0 séquentielle restent leurs voies.

## 12. Les limites écrites

1. **Pas de TLS, IPv4 seulement.** Écoute éprouvée sur
   127.0.0.1 ; adresse paramétrable par `ecouter_sur`, non
   éprouvée au-delà du local. Client : IPv4 seulement (indice
   `AF_INET` à `getaddrinfo`) ; noms d'hôte éprouvés sur
   `localhost` uniquement, aucun nom externe testé.
2. **`chunked` refusé.** Une réponse en
   `Transfer-Encoding: chunked` rend `Err(EncodageNonGere)`
   côté client ; le serveur ne le produit pas. Pas de
   keep-alive : HTTP/1.0, `Connection: close`, une connexion
   par requête.
3. **Compteurs de références non atomiques — la discipline qui
   s'ensuit.** Le runtime TOM compte les références par
   incréments/décréments **non atomiques** (vérifié dans
   `tom_runtime.h`). La v1 est donc sûre **par discipline, pas
   par mécanisme** : les littéraux sont immortels (compteur
   jamais écrit), et chaque acteur de service ne touche que des
   valeurs qu'il a créées (sa requête, sa réponse, ses
   tampons) — aucun objet du tas n'est partagé entre fils. Le
   journal passe par `stdout_write` (un appel = un `fwrite`,
   verrouillé par la bibliothèque C) : les lignes restent
   entières. Une future syntaxe d'acteurs au niveau du langage
   devra trancher ce point dans le runtime ; la bibliothèque ne
   peut pas le régler à la place du langage.
4. **Acteur de tâche ≠ acteur à messages.** Pas de file de
   messages, pas d'état persistant entre naissances, pas de
   supervision A-06 pour les tâches : une tâche qui échoue est
   comptée (`echecs`), pas redémarrée. Le moteur à messages
   reste la voie pour les traitements purs en `Int`.
5. **Handlers à messages en `Int` seulement** (limite du patron
   d'enregistrement, A-08) : état < 2³¹, message d'envoi < 2²⁰,
   destinataire < 256, au plus un envoi par message traité (un
   handler qui doit émettre plusieurs messages s'envoie un
   message à lui-même pour continuer). Lever cette limite est la
   marche D-PAR-11 (construction encapsulant un callback
   générique), pas un contournement.
6. **L'acceptation reste séquentielle** (v1) : un seul acteur
   d'écoute accepte et confie ; seul le service est concurrent.
   Et le délai socket de 10 s borne aussi la nuisance : 24
   clients muets peuvent tenir la borne de la v1 pendant ~10 s
   (déni de service élémentaire, hors périmètre, mais dit).
7. **Détails assumés.** La raison du 503 est générique
   (`HTTP/1.0 503 Error` : `raison()` du module `http` ne connaît
   que 200/400/404/405 — le code est exact). La fuite connue du
   backend C11 sur `array_push` (~12 Mo par recréation de table,
   défaut déjà consigné du compilateur) n'a produit aucun effet
   mesurable sur 100 puis 200 requêtes ; un service de longue
   durée n'est pas éprouvé. Windows non éprouvé (aides POSIX
   seulement, D-NET-10).

## 13. Compiler les exemples de ce chapitre

Les sources des modules et des exemples sont fournies avec ce
chapitre dans le paquet `EXEMPLES/net/` du kit : les modules et
les aides C à la racine du paquet, les six programmes
`ex1_*.tom` à `ex6_*.tom` dans `EXEMPLES/net/exemples/`, avec
leurs pilotes et le site témoin (`exemples/site/`), et un script
qui fait tout :

```sh
cd EXEMPLES/net/exemples
./verifier.sh
```

Le script copie chaque exemple avec les modules dont il a besoin
dans un dossier de construction (`.build/`, recréé à chaque
run), compile les aides C (`cc -std=c11 -O2 -pthread`), compile
les programmes avec tomc 2.0.0 (`tomc build … --link …`), les
exécute — serveurs en local, ports hauts, mode borné, arrêt
propre — et compare chaque sortie à son fichier
`.attendu.txt`. La variable `TOMC` permet de pointer un autre
compilateur. À la main, les constructions sont celles des
marches, par exemple pour le serveur de l'exemple B :

```sh
cp ../net.tom ../http.tom ../net_aide.c ex2_mini_serveur.tom un-dossier/
cd un-dossier
tomc build ex2_mini_serveur.tom -o serveur --link net_aide.c
./serveur ../site 18941 4
```

## 14. Les chiffres des marches

Mesures des rapports de marche du 30 décembre 2026, prises sur
une machine virtuelle partagée (~1,5 CPU effectif) — les comptes
sont les faits, les durées sont indicatives :

- **Marche 1 (v0)** : `tomc test` 20 PASS, 0 FAIL ; `GET /` sur
  la sortie d'Atlas statique : 200, 1 240 octets, empreinte
  identique au fichier ; 100 requêtes enchaînées sans échec,
  pic mémoire ≈ +430 Ko entre petits lots et le lot de 100 (pas
  de fuite franche à cette échelle ; `ru_maxrss` donne un pic
  par processus, pas une courbe).
- **Marche 2 (client)** : `tomc test` 13 PASS, 0 FAIL ; PNG réel
  de 145 638 octets servi par le serveur TOM et récupéré par le
  client TOM, empreinte identique dans les deux sens (la réserve
  du témoin texte de la marche 1 est fermée) ; port fermé →
  `Err(Refusee)`, réponse absurde → `Err(Malformee)`, aucun code
  101 observé.
- **Acteurs 0** : portes T1 à T6, 6/6 — ping-pong 10 000 messages
  (5 000 + 5 000, zéro perdu) ; isolation (victime morte à 12,
  témoin intact à 100, 2 restants comptés ; en mode redémarrage :
  victime à 24, zéro perdu) ; boîte 16, 2 000 messages, zéro
  perte ; compteur 4 × 2 500 = 10 000, trois exécutions
  identiques ; zéro fil survivant après portée.
- **Marche v1** : portes V1-0 à V1-6, deux exécutions complètes
  « TOUTES PASS » — réponses égales à l'octet près à la v0 sur le
  corpus de 12 cas ; client lent à 3,00 s pendant que 5 clients
  normaux sont servis (le dernier fini 2,22 s / 2,30 s avant la
  fin du lent) ; 10 clients simultanés, 10 fichiers, chacun à
  l'octet près ; 200 requêtes (100 séquentielles + 100
  concurrentes), 0 échec, mémoire sans croissance mesurable,
  zéro fil survivant ; borne pleine → refus 503 propre, puis
  service normal repris.

## 15. Statut de ce chapitre

Ce chapitre a été **intégré au kit d'apprentissage le
31 décembre 2026**, sur la décision de Thomas, avec le paquet
`EXEMPLES/net/` (modules, aides C canonisées de la marche v1,
programmes de référence, tests et exemples vérifiés). Il reste
ce qu'il a toujours été : le chapitre d'une **bibliothèque
ajoutée**, pas du langage TOM 1.6 d'origine — `std.net` et les
acteurs s'utilisent en copiant les modules depuis
`EXEMPLES/net/`, pas par un `import std.net`, qui n'existe pas.
La provenance de chaque fichier du paquet (source de vérité par
marche, empreintes SHA-256) est consignée dans
`EXEMPLES/net/LISEZMOI.md` ; le rapport d'intégration, avec le
rejeu complet des portes contre le paquet, est conservé avec
les dossiers des marches.
