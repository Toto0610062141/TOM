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
