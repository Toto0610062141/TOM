# Audit TOM 0.1 — Grammaire (domaine C)

Sources de vérité :
- `spec/grammar.ebnf` (ratifiée) ;
- `spec/operators.toml` (ratifié, OD-003) ;
- décisions OD-025 à OD-037, OD-063 et OD-064.

Implémentation : `compiler/parser/parser.c`, analyseur à descente récursive. Les fonctions `parse_*` se trouvent aux lignes 199 à 688 ; la récupération d'erreur est assurée par `sync_line` (ligne 188).

Tests :
- `tests/parser/`, soit 43 sources et 55 cas ;
- `scripts/fuzz_parser.py` : 5 000 entrées aléatoires et 1 000 paires de programmes, avec un oracle de précédence validé par mutation.

## Grammaire constatée (résumé)

```
program      = { NEWLINE | function_decl } EOF
function_decl= ["pub"] "def" ident "(" params ")" ["->" type] ":" block
block        = NEWLINE INDENT stmt { stmt } DEDENT
stmt         = let | assign | if | while | for* | match | return | expr_stmt
let          = "let" ["mut"] ident [":" type] "=" expr
assign       = ident ("=" | "+=" | "-=" | "*=" | "/=") expr
match        = "match" expr ":" NEWLINE INDENT arm {arm} DEDENT
arm          = pattern ":" block ;  pattern = ident ["(" ident ")"]
expr         : or(10) < and(20) < comparaisons non assoc.(30) < + -(40)
               < * / %(50) < unaires not - +(60, droite) < postfixes . [] () ?(70)
```

`for*` est analysé mais refusé au typage, avec le code TOM-TYPE-006.

## Constats

### AUD-GRAM-001 — Conformité du parser à `grammar.ebnf`
- **Domaine** : C · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : P001 à P020 (cas acceptés), P101 à P123 (cas rejetés) ; oracle de précédence de `fuzz_parser.py`.
- **Comportement actuel** : chaque production correspond à une fonction `parse_*`. Les comparaisons chaînées sont rejetées (P103, OD-030).
- **Ruby/Haskell** : Ruby a une grammaire LALR très ambiguë (`a -1`, `foo [1]`). Haskell a des fixités déclarables. TOM évite les deux pièges, avec une table fixe et des comparaisons non associatives.
- **Recommandation** : conserver. Ajouter un test qui vérifie que `grammar.ebnf` et `operators.toml` décrivent le même ordre de précédence (aujourd'hui, la cohérence est seulement manuelle).
- **Tests à ajouter** : contrôle croisé automatique de `operators.toml` et de la table du parser.

### AUD-GRAM-002 — Blocs par `:` et indentation, aucun bloc sur une ligne
- **Domaine** : C · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : P105 (bloc sur la même ligne, rejeté), P106 (bloc vide, rejeté, OD-028), P121.
- **Recommandation** : conserver. Un bloc vide exigera un jour une instruction neutre (`pass` est refusé par OD-028). Aujourd'hui, `return` ou une expression en tient lieu.

### AUD-GRAM-003 — Motifs de `match` minimaux
- **Domaine** : C · **État** : PARTIAL · **Criticité** : MEDIUM
- **Preuve** : `grammar.ebnf`, `pattern = identifier [ "(" identifier ")" ]` ; `parser.c:572` `parse_match` ; P020, P123.
- **Comportement actuel** : seuls les constructeurs `Some(x)`, `None`, `Ok(v)` et `Err(e)` et le joker `_` sont acceptés. Pas de motifs imbriqués, de littéraux, de gardes ni d'alternatives.
- **Problème/risque** : suffisant pour Option et Result. Insuffisant dès que des types algébriques utilisateur existeront (AUD-GRAM-004).
- **Ruby/Haskell** : Haskell a des motifs imbriqués, des motifs `as`, des gardes `|` et des motifs paresseux ; l'exhaustivité est vérifiée en option. Ruby (`case/in`) a des motifs de tableau, de hash, `find` et des gardes `if`, mais sans exhaustivité statique. L'exhaustivité obligatoire de TOM est plus stricte que les deux, et c'est un atout à garder.
- **Options** :
  - A) Ajouter les motifs imbriqués et les littéraux (Int, Bool, String) en même temps que les types algébriques.
  - B) Ajouter aussi les gardes.
- **Recommandation** : A, couplée à DR-02. Les gardes affaiblissent la preuve d'exhaustivité : à reporter.
- **Tests à ajouter** : `Some(Some(x))`, littéral dans un `match` sur Int (exhaustivité avec `_` obligatoire), motif redondant (avertissement).

### AUD-GRAM-004 — Pas de déclaration de types, de types algébriques ni de traits
- **Domaine** : C/E · **État** : MISSING ; divergence avec le contexte de la mission · **Criticité** : HIGH par rapport aux objectifs, OUT_OF_SCOPE pour 0.1
- **Preuve** : `grammar.ebnf`, où `program` ne contient que `function_decl` ; `type`, `trait`, `impl`, `enum` et `struct` sont réservés (`keywords.txt`) ; OD-007 ouvert, avec un conflit entre `type Option[T]:` (D01) et `enum Option[T]:` (V1, GM, S10).
- **Comportement actuel** : `trait X:` produit TOM-PARSE-004 (P108).
- **Problème/risque** : la mission présente les traits et les types algébriques comme un acquis de conception. Dans le dépôt, ce n'est qu'une **intention documentée**, non implémentée. Conformément à la consigne, la divergence est signalée et n'est pas corrigée.
- **Ruby/Haskell** : Haskell sépare `data` (somme de produits), `newtype`, `class` et `instance`, avec la règle des instances orphelines et la cohérence globale. Ruby n'a pas de type somme : l'équivalent passe par les classes, les modules mixins et `Data.define`. Il n'y a rien à reprendre comme mots-clés (consigne). Le point à reprendre est la **cohérence des implémentations** (une instance par couple trait/type).
- **Options** : voir DR-02 dans `DECISIONS_REQUIRED.md`.
- **Recommandation** : DR-02, option A. Pour la 0.2 : types somme et produit déclarés avec `type`, `match` étendu ; traits ensuite (0.3).
- **Tests à ajouter** : la série `GRAM-ADT-*` décrite dans `TEST_PLAN.md`.

### AUD-GRAM-005 — `break` et `continue` réservés
- **Domaine** : C · **État** : MISSING (OD-035) · **Criticité** : MEDIUM
- **Preuve** : `keywords.txt`, P108.
- **Comportement actuel** : on ne sort d'une boucle que par la condition ou par `return`. Le jeu des allumettes le contourne avec des variables drapeaux.
- **Ruby/Haskell** : Ruby a `break`, `next` et `redo`. Haskell n'en a pas : récursion et combinateurs.
- **Options** :
  - A) Ajouter `break` et `continue`, uniquement dans le `while` qui les contient lexicalement.
  - B) Statu quo.
- **Recommandation** : A (DR-04). La sémantique est triviale, le lowering C11 est direct, et `stmt_returns` n'est pas touché (`while true` contenant un `break` ne garantit plus le retour : règle à écrire).
- **Tests à ajouter** : `break` hors boucle (REJECT), boucles imbriquées, `while true` avec `break` et un retour manquant (REJECT).

### AUD-GRAM-006 — `if` et `match` sont des instructions, pas des expressions
- **Domaine** : C · **État** : DEFINED (OD-038 : `return` explicite) · **Criticité** : LOW
- **Ruby/Haskell** : dans les deux langages, tout est expression.
- **Recommandation** : conserver en 0.1. Une forme expression demanderait des règles de typage des branches. À reconsidérer avec les types algébriques.

### AUD-GRAM-007 — Récupération d'erreurs et profondeur
- **Domaine** : C · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : `sync_line` (`parser.c:188`) ; `TOM_PARSE_MAX_DEPTH = 1000` (`parser.h:76`) ; P115, P116 ; le fuzzing confirme qu'il n'y a pas de crash.
- **Recommandation** : conserver.

### AUD-GRAM-008 — `let mut` contre « mut explicite » de la mission
- **Domaine** : C · **État** : DEFINED, pas de divergence · **Criticité** : LOW
- **Preuve** : OD-036 a ratifié `let mut x = 1`. P109 rejette `mut x = 1` sans `let`.
- **Constat** : la formule de la mission (« let immuable ; mut explicite ») est satisfaite. `mut` est explicite et attaché à `let`. Rien à changer.

### AUD-GRAM-009 — Pas de modules ni d'imports
- **Domaine** : C/H · **État** : MISSING (OD-014 partiel) · **Criticité** : HIGH dès qu'un programme dépasse un fichier
- **Preuve** : `import`, `module` et `export` sont réservés ; `tomc` prend un seul fichier source (`tomc.c`).
- **Recommandation** : voir DR-07. C'est prérequis à toute bibliothèque standard écrite en TOM et à l'auto-hébergement.
