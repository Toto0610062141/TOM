# Audit TOM 0.1 — Bibliothèque standard et modules (domaine H)

**Sources :**
- `spec/stdlib-api.toml` ([prelude_0_1], 16 API) ;
- OD-058, OD-066 et OD-067.

**Implémentation :**
- `compiler/common/prelude.c` (`TomBuiltinId`) ;
- `codegen.c` (correspondance avec le runtime) ;
- `runtime/tom_runtime.h`.

## Inventaire du prélude 0.1

| API | Sémantique | Preuve (test) | S I T D |
|---|---|---|---|
| `to_string(Int) -> String` | décimal, signe `-` | X015 | ✔✔✔✔ |
| `assert(Bool, String) -> Unit` | échec : TOM-RUN-003, code 101 | X008 | ✔✔✔✔ |
| `stdout_write(String) -> Result[Unit, IoError]` | écrit sans saut de ligne | X001 | ✔✔✔✔ |
| `abs(Int) -> Int` | `abs(INT_MIN)` déborde : TOM-RUN-001 | X017 | ✔✔✔✔ |
| `sqrt`, `sin`, `cos`, `log` (Float -> Float) ; `pow(Float, Float) -> Float` | libm, IEEE | X013 | ✔✔✔✔ |
| `stdin_read_line() -> Result[String, IoError]` | vide stdout, retire LF/CRLF, valide l'UTF-8 ; EOF → `Err` | X022 | ✔✔✔✔ |
| `parse_int(String) -> Result[Int, ParseError]` | ignore espaces et tabulations, signe optionnel, détecte la sortie de plage | X021 | ✔✔✔✔ |
| `arg_count() -> Int` ; `arg(Int) -> Option[String]` | arguments placés après `--` | X023 | ✔✔✔✔ |
| `random_int(Int, Int) -> Int` | splitmix64, rejet du biais ; graine `TOM_SEED` ou horloge ; `lo > hi` → TOM-RUN-005 | X024 ; χ² = 2,02 | ✔✔✔✔ |
| `min`, `max` (Int, Int) -> Int | — | X024 | ✔✔✔✔ |

Remarque : `spec/stdlib-api.toml` mentionne aussi `parse_float` dans un groupe non 0.1. Cette fonction n'est pas dans le prélude : elle est spécifiée pour plus tard, non implémentée.

## Constats

### AUD-STD-001 — Prélude fermé, cohérent, entièrement testé
- **État** : DEFINED · **Criticité** : LOW
- **Recommandation** : conserver le principe d'une **liste fermée** (OD-058). Toute nouvelle API passe par une décision.

### AUD-STD-002 — Ni conversions ni affichage de Float, UInt ou Bool
- **État** : MISSING · **Criticité** : HIGH
- Ce constat est le même qu'AUD-TYPE-002 et renvoie à DR-03.

### AUD-STD-003 — Aucune opération sur String
- **Domaine** : H · **État** : MISSING · **Criticité** : MEDIUM
- **Preuve** :
  - OD-050 refuse `+` ;
  - il n'existe ni longueur, ni concaténation, ni sous-chaîne, ni comparaison d'ordre ;
  - sonde : `"é" + "a"` donne TOM-TYPE-006.
- **Problème/risque** : construire un message demande plusieurs appels à `stdout_write`, comme le montre le jeu des allumettes.
- **Ruby/Haskell** :
  - Ruby : `+`, `<<` (mutation), interpolation ;
  - Haskell : `++` sur les listes de caractères, `Text.append`.
  - Le point délicat commun est la **longueur** : en octets, en points de code ou en graphèmes ?
- **Options** :
  - A) Fonctions `concat(String, String) -> String` et `byte_len(String) -> Int`, noms explicites, sans opérateur ;
  - B) `+` sur String, qui annule OD-050.
- **Recommandation** : A (DR-03). Pas d'interpolation avant les traits (le formatage dépend d'un trait d'affichage).

### AUD-STD-004 — Types déclarés mais inutilisables
- **État** : PARTIAL · **Criticité** : LOW
- **Preuve** : `types.toml declared_only = Array, Map, Instant, Duration`. Leur emploi donne TOM-TYPE-006.
- **Recommandation** : conserver la déclaration et la documenter comme « réservé ». Array relève de DR-06 ; Instant et Duration attendent une API temps.

### AUD-STD-005 — Pas de modules
- **État** : MISSING · **Criticité** : HIGH
- **Recommandation** : voir AUD-GRAM-009 et DR-07.

### AUD-STD-006 — Reproductibilité du hasard
- **État** : DEFINED · **Criticité** : LOW
- **Preuve** : OD-067, `tom_runtime.h:271`, `tests/compiler` exécutés avec `TOM_SEED=1`.
- **Ruby/Haskell** :
  - Ruby : `Random.new(seed)` ;
  - Haskell : `mkStdGen`, générateur pur dont l'état est explicite.
  - TOM utilise une graine globale fixée par une variable d'environnement : c'est suffisant tant qu'il n'y a pas de concurrence.
- **Recommandation** : conserver.
