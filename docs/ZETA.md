# ZÊTA — guide du système de calculs composables

ZÊTA est le système de **calculs composables et contextualisés** de
TOM, livré avec tomc 1.1.0. La spécification normative est
`spec/zeta.md` ; ce guide en est la présentation pratique. Les
décisions D-01 à D-12 du cahier des charges sont enregistrées
OD-082 à OD-093 dans `spec/OPEN_DECISIONS.md`.

## 1. Idée

Une **zêta** est un calcul nommé, typé, à un paramètre d'entrée :

```tom
zeta double(x: Int) -> Int:
    return x * 2
```

Les zêtas se **composent** en pipelines vérifiés à la compilation
et s'**exécutent** explicitement avec la forme spéciale `run` :

```tom
zeta plus_un(x: Int) -> Int:
    return x + 1

def main() -> Int:
    return run(zeta double >> zeta plus_un, 20)   # 41
```

Une référence à une zêta s'écrit `zeta <nom>` : le mot-clé `zeta`
est actif (D-03) et distingue sans ambiguïté une valeur de calcul
d'une fonction ordinaire.

## 2. Composition

- `a >> b` : composition simple — la sortie de `a` doit être
  **exactement** le type d'entrée de `b` (TOM-TYPE-025 sinon).
- `a >>? b` : composition avec propagation — la sortie de `a` doit
  être `Option[T]` ou `Result[T, E]` et l'entrée de `b` exactement
  `T`. Sur `None`/`Err`, `b` n'est pas exécutée. La règle de type
  est celle du `flat_map` de DR-13 : si `b` rend déjà la même
  monade, le résultat est son type de sortie tel quel (les
  validations s'enchaînent sans imbrication) ; sinon sa sortie est
  enveloppée une fois dans `Option`/`Result`.

```tom
zeta non_vide(s: String) -> Result[String, String]:
    if byte_len(s) == 0:
        return Err("vide")
    return Ok(s)

zeta assez_long(s: String) -> Result[String, String]:
    if byte_len(s) < 3:
        return Err("trop court")
    return Ok(s)

# Result[String, String] — pas Result[Result[…], …]
chain validation = zeta non_vide >>? zeta assez_long
```

`>>` et `>>?` ont la précédence 25, sont associatifs à gauche et se
mélangent librement.

Une **chaîne nommée** se déclare au niveau fichier avec le mot-clé
`chain` (D-08) ; elle se référence par son nom et peut entrer dans
d'autres chaînes :

```tom
chain base = zeta double >> zeta plus_un
chain etendue = base >> zeta double
```

Les cycles de chaînes sont rejetés (TOM-TYPE-025).

## 3. Contextes

Une zêta déclare ses **ressources de contexte** en tête de corps,
avec la clause `context` (D-05). Les ressources sont des paramètres
immuables supplémentaires, jamais des variables globales :

```tom
struct Config:
    facteur: Int

zeta scale(x: Int) -> Int:
    context cfg: Config
    return x * cfg.facteur
```

À la composition, les contextes des étapes sont **fusionnés** :
même nom et même type = une seule ressource ; même nom, types
différents = TOM-TYPE-026. À l'exécution, `run` exige une
**injection nommée** pour chaque ressource de la signature
fusionnée — ni plus, ni moins (TOM-TYPE-027) :

```tom
let r = run(zeta scale >> zeta double, 5, cfg = Config(3))
```

## 4. Effets

La clause `effects`, elle aussi en tête de corps, déclare les
effets du calcul. L'ensemble est fermé (D-09) : `Pure` (défaut),
`IO`, `State`, `Database`, `Network`, `Unsafe`. Le compilateur
calcule les effets réellement utilisés (appel impur → `IO`, bloc
`unsafe:` → `Unsafe`, `run` → effets de la chaîne) et exige leur
déclaration (TOM-TYPE-024). En v1, `State`, `Database` et `Network`
sont **déclaratifs** : ils documentent et propagent l'intention,
sans ressource d'exécution associée. Un `pure def` ne peut exécuter
qu'une chaîne `Pure` (TOM-TYPE-013).

## 5. Exécution

`run(chaîne, entrée, nom = valeur...)` est le seul point d'exécution
(D-02) : pas d'appel direct d'une zêta, pas de méthode. Une valeur
de type `Zeta[In, Out]` n'est légale qu'en composition, en premier
argument de `run`, dans un `let` immuable local ou comme membre
droit d'une déclaration `chain` (TOM-TYPE-028 sinon).

L'exécution est **abaissée statiquement** : chaque zêta devient une
fonction ordinaire du backend (paramètre d'entrée, puis ressources
de contexte triées par nom) et chaque `run` devient une suite
d'appels directs. Il n'existe ni dispatch dynamique, ni
représentation d'exécution des chaînes (D-07) — les mesures du
rapport `docs/milestones/zeta.md` montrent un surcoût indiscernable
du bruit par rapport à des appels de fonctions équivalents.

## 6. Contrats

Les clauses `requires`/`ensures` du langage s'appliquent aux zêtas
sans changement : vérifiées statiquement quand le prouveur le peut
(statuts honnêtes du jalon 0.4), contrôlées à l'exécution sinon
(TOM-RUN-011, code de sortie 101).

## 7. Trace d'exécution

`tomc build|run --zeta-trace` (backend C11) instrumente chaque
étape exécutée, sur stderr, sans jamais tracer de valeur (D-11) :

```text
zeta-trace: début double
zeta-trace: fin double statut=ok duree_ns=1240
```

Une étape court-circuitée par `>>?` ne produit aucune ligne ; une
étape dont le contrat échoue produit sa ligne « début » sans ligne
« fin ». Sans l'option, aucune trace n'est émise.

## 8. Graphe de dépendances

`tomc check|build --zeta-graph dot|json` imprime le graphe des
zêtas et des chaînes déclarées de l'unité d'entrée. Le JSON est
versionné (`"version": 1`) et déterministe (ordre de déclaration) :

```json
{"version": 1, "zetas": [{"name": "double", "input": "Int", "output": "Int", "context": [], "effects": ["Pure"]}], "chains": [{"name": "calcul", "steps": ["double"]}]}
```

## 9. Facultativité

ZÊTA est entièrement facultative : un programme TOM classique ne
contient aucun symbole du runtime Zêta dans le C émis (vérifié par
`scripts/run_zeta_tests.sh`). Les programmes Zêta n'ont besoin
d'aucune dépendance supplémentaire.

## 10. Limites de la v1

- un seul paramètre d'entrée par zêta (TOM-TYPE-028) ;
- pas de zêtas génériques (D-10) ;
- `State`, `Database`, `Network` déclaratifs seulement ;
- trace et graphe : graphe limité à l'unité d'entrée ; trace sur le
  backend C11 seulement ;
- le compilateur auto-hébergé tomc-sh ne connaît pas ZÊTA (hors
  sous-ensemble TOM-SH, D-12) : il rejette les programmes Zêta avec
  des diagnostics propres (TOM-PARSE-001) ; le bootstrap C est le
  compilateur de référence pour ZÊTA.

## 11. Exemples

`examples/zeta-*/` : math, validation, utilisateurs, fichiers
(simulés), base de données (simulée), pipeline de texte, Option,
Result, injection de contexte, multi-dépendances — tous compilés et
exécutés par la suite de tests, sur les deux backends.
