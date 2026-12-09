# Audit TOM 0.1 — Système de types (domaines D et E)

**Sources** :
- `spec/types.toml` ;
- décisions OD-038 à OD-051 et OD-065.

**Implémentation** :
- `compiler/common/prelude.c` : types internés, chacun représenté par un `uint32` ;
- `compiler/resolver/resolver.c` ;
- `compiler/typecheck/typecheck.c`.

**Tests** :
- `tests/compiler/` K001 à K023 (rejets) et X001 à X024 (exécution) ;
- test différentiel `scripts/fuzz_compiler.py` : 2 360 programmes, aucune divergence.

## Résolution des noms (D)

| Règle | Preuve | S I T D |
|---|---|---|
| Portées : prélude, puis fichier, puis fonction, puis bloc ; chaque bras de `match` a sa propre portée | `resolver.c:325`, `resolver.c:154` `declare` | ✔✔✔✔ |
| Références anticipées et récursion mutuelle autorisées au niveau fichier | OD-045 ; K007, X014 | ✔✔✔✔ |
| Masquage autorisé dans un bloc imbriqué, avec l'avertissement TOM-NAME-003 ; redéclaration dans le même bloc refusée (TOM-NAME-002) | OD-044 ; X003, K002, K003 | ✔✔✔✔ |
| Fonctions dupliquées refusées (TOM-NAME-002) ; `main` obligatoire (TOM-NAME-004) | K004, K005 | ✔✔✔✔ |
| Tables auxiliaires indexées par l'identifiant de nœud ; l'AST n'est jamais modifié | `resolver.h`, `typecheck.h` | ✔✔–✔ |

### AUD-AST-001 — AST et identifiants stables
- **Domaine** : D · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : `parser.h` : `TomNode` porte un `id`, un `kind` et un `span`. `tomparse --dump` produit une S-expression, qui sert de golden dans les tests `tests/parser/*.expected`.
- **Problème/risque** : les identifiants de symboles sont des indices propres à une compilation. Ils ne permettent pas de qualifier les noms entre modules.
- **Ruby/Haskell** : GHC donne à chaque nom un `Unique` et un nom qualifié par module.
- **Recommandation** : introduire des noms qualifiés en même temps que les modules (DR-07). Rien à faire en 0.1.

### AUD-AST-002 — Le masquage produit un avertissement et non une erreur
- **Domaine** : D · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : sonde du 2026-12-09 : `let x = 2` dans un `if` → `TOM-NAME-003 « x » masque la variable de même nom`.
- **Ruby/Haskell** : Haskell autorise le masquage, avec un avertissement `-Wname-shadowing` optionnel. Ruby avertit dans certains cas de blocs. TOM est plus strict par défaut, ce qui est cohérent avec l'objectif de sûreté.
- **Recommandation** : conserver.

## Types (E)

| Type | Représentation | Opérations 0.1 | Preuve |
|---|---|---|---|
| Int | i64 | `+ - * / %` vérifiés ; comparaisons ; `-` unaire | X002, X006, X012 |
| UInt | u64 | `+ - * / %` vérifiés ; comparaisons ; pas de `-` unaire | X011 |
| Float | binary64 | `+ - * /`, comparaisons IEEE-754 | X013 |
| Bool | `bool` | `and or not`, `== !=` | X005 |
| String | UTF-8 immuable | `== !=` octet par octet ; ni `+` ni `<` | X015, OD-050 |
| Unit | — | aucune | X018, K019 |
| Option[T], Result[T, E] | structs C nommées par mangling (`tom_opt__int`) | constructeurs, `match`, `?` ; pas de `==` | X020, K020 à K022 |
| IoError, ParseError | opaques | aucune | `types.toml [opaque_0_1]` |
| Array, Map, Instant, Duration | déclarés seulement | refusés (TOM-TYPE-006) | `types.toml declared_only` |

### AUD-TYPE-001 — Typage des littéraux bidirectionnel limité
- **Domaine** : E · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : `typecheck.c:85` `is_int_literal`, étendu aux expressions faites uniquement de littéraux ; OD-043 ; K009 et X011.
- **Comportement actuel** : un littéral entier prend le type `UInt` si le contexte l'annonce (`let x: UInt = 3`), sinon `Int`.
- **Ruby/Haskell** : en Haskell, les littéraux sont polymorphes (`fromInteger`) et le type est fixé par défaut (*defaulting*). TOM se limite à une version fermée et sans classe de types, plus simple à expliquer.
- **Recommandation** : conserver.

### AUD-TYPE-002 — Aucune conversion numérique
- **Domaine** : E/H · **État** : MISSING · **Criticité** : HIGH pour l'utilisabilité
- **Preuve** : `spec/stdlib-api.toml [prelude_0_1]`, dont les 16 API ne contiennent aucune conversion Int↔UInt↔Float ; `to_string` n'existe que pour Int.
- **Comportement actuel** :
  - une valeur Float se calcule (`sqrt`, `pow`) mais ne peut ni s'afficher ni se convertir ;
  - une valeur UInt ne peut provenir que d'un littéral ;
  - un Bool ne peut s'afficher que par un `if`.
- **Problème/risque** : Float et UInt sont presque inutilisables dans un programme réel. Les jeux d'essai ne s'en aperçoivent pas, car ils n'exercent que la sortie.
- **Ruby/Haskell** :
  - Ruby convertit par messages (`to_i`, `to_f`, `to_s`) et lève une erreur en cas d'échec ;
  - Haskell convertit uniquement de façon explicite (`fromIntegral`, `truncate`, `round`, `show`) ;
  - le point important dans les deux cas est que la **troncature est explicite**.
- **Options** : voir DR-03.
- **Recommandation** : DR-03, option A. Fonctions explicites, vérifiées, dans le prélude.
- **Tests à ajouter** :
  - `int_to_uint(-1)` → erreur d'exécution ;
  - `float_to_int(NaN)` → erreur d'exécution ;
  - aller-retour `to_string(Float)` ;
  - bornes `2^63`.

### AUD-TYPE-003 — Pas de génériques utilisateur
- **Domaine** : E · **État** : MISSING (OD-007) · **Criticité** : MEDIUM en 0.1, HIGH ensuite
- **Preuve** : `typecheck.c` : seuls `Option` et `Result` acceptent des arguments (`tom_type_lookup` renvoie leur arité) ; `f[T](x)` est analysé comme une indexation (P016, OD-033).
- **Ruby/Haskell** :
  - Haskell : polymorphisme paramétrique avec contraintes de classes, compilé par dictionnaires (ou spécialisé) ;
  - Ruby : typage dynamique, pas de génériques ;
  - pour TOM, avec un backend C11, la **monomorphisation** est le choix naturel. Coût : taille du code ; gain : aucune indirection.
- **Recommandation** : à traiter dans DR-02 (types algébriques), puis à part (OD-007). Ne rien faire en 0.1.

### AUD-TYPE-004 — Égalité et ordre
- **Domaine** : E · **État** : DEFINED · **Criticité** : LOW
- **Preuve** :
  - OD-049 ratifié ;
  - sonde : `0.0/0.0 == 0.0/0.0` vaut `false`, conformément à IEEE ;
  - K015 et K019 : `==` refusé sur Unit, Option et Result.
- **Recommandation** : conserver. NaN, −0 et `1.0/0.0` sont déjà couverts par X013.

### AUD-TYPE-005 — Analyse des chemins de retour
- **Domaine** : E · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : `typecheck.c:516` `stmt_returns` ; K010 ; sondes :
  - `while n > 0: return 1` → TOM-TYPE-004 ;
  - `while true: return 0` → accepté, car `while true` est traité comme divergent (X016).
- **Problème/risque** : si `break` est ajouté (DR-04), `while true` ne garantira plus qu'on n'en sort pas. La règle devra être « `while true` sans `break` qui le cible ».
- **Tests à ajouter** : à écrire avec DR-04.

### AUD-TYPE-006 — Annotations de signature obligatoires, pas d'inférence globale
- **Domaine** : E · **État** : DEFINED (OD-039) · **Criticité** : LOW
- **Ruby/Haskell** : Haskell infère les types globalement (Hindley-Milner), mais recommande les signatures au niveau supérieur. TOM rend obligatoire ce que Haskell ne fait que recommander.
- **Recommandation** : conserver. Les diagnostics restent locaux et les erreurs ne se propagent pas loin de leur cause.

### AUD-TYPE-007 — Avertissement TOM-TYPE-007 au texte d'aide périmé
- **Domaine** : E/K · **État** : CONFLICTING (le message contredit OD-065) · **Criticité** : MEDIUM, car il trompe l'utilisateur
- **Preuve** :
  - sonde : `stdout_write(...)` ignoré produit l'aide « le Result ne peut pas encore être examiné en 0.1 (OD-058) » ;
  - or, depuis OD-065, `match` et `?` permettent d'examiner un Result ;
  - texte d'origine dans `typecheck.c` (TYPE-007, vers la ligne 478).
- **Recommandation** : correction de texte sans effet sur le comportement. **Fait en phase 5 (P1.2)** : l'aide devient « examiner le Result avec match ou le propager avec ? (OD-065) ».
- **Tests** : snapshots mis à jour (X001, X004, X005, X014, X015, X018, X020 à X024).

### AUD-TYPE-008 — Mutabilité et alias
- **Domaine** : E/F · **État** : DEFINED en 0.1, par absence de références · **Criticité** : LOW en 0.1
- **Preuve** :
  - OD-005 ouvert ;
  - toutes les valeurs 0.1 sont copiables : les String sont immuables et partagées, il n'existe aucun type référence ;
  - `let mut` n'autorise que la réaffectation de la variable elle-même (K014 et R001 refusent l'affectation d'une variable immuable).
- **Problème/risque** : la question des alias se posera dès que les tableaux ou les structures existeront (DR-06).
- **Ruby/Haskell** :
  - Ruby : tout est référence mutable, et `freeze` est facultatif. C'est la source classique d'alias imprévus ;
  - Haskell : immuabilité totale, la mutation passe par `IORef` ou `ST` ;
  - TOM 0.1 se rapproche de Haskell.
- **Recommandation** : choisir la sémantique par valeur pour les futurs tableaux (copie à l'affectation, optimisable). Voir DR-06.
