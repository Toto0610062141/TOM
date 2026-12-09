# Audit TOM 0.1 — Décisions requises

Les décisions ci-dessous modifient la sémantique observable ou la surface du langage. Conformément à la gouvernance du projet (« l'agent ne tranche pas seul »), **aucune n'est appliquée**. Chacune propose deux ou trois options au plus, une recommandation, ses conséquences et les tests qui en découleront.

Ordre de priorité conseillé : DR-01, DR-03, DR-04, DR-02, DR-06, DR-07, DR-08, puis DR-05 et les suivantes.

| DR | Sujet | OD liés | Constats | Version visée |
|---|---|---|---|---|
| DR-01 | Pureté et effets | OD-006, OD-041 | AUD-SEM-002 | 0.2 |
| DR-02 | Types algébriques et traits | OD-007, OD-008 | AUD-GRAM-004, AUD-GRAM-003 | 0.2 et 0.3 |
| DR-03 | Conversions et chaînes dans le prélude | OD-050, OD-058 | AUD-TYPE-002, AUD-STD-003 | 0.2 |
| DR-04 | `break` et `continue` | OD-035 | AUD-GRAM-005, AUD-TYPE-005 | 0.2 |
| DR-05 | Bit à bit, `0x`, `0b` | OD-004, OD-020 | AUD-LEX-005 | 0.2 |
| DR-06 | Tableaux, `for`, mémoire | OD-005, OD-010, OD-046, OD-047 | AUD-TYPE-008, AUD-SEM-003 | 0.2 |
| DR-07 | Modules et imports | OD-014 | AUD-GRAM-009, AUD-STD-005 | 0.3 |
| DR-08 | Contrats et Safe/Unsafe | OD-012, OD-015, OD-056 | AUD-CTR-001, AUD-CTR-002 | 0.2 (contrats vérifiés à l'exécution) |
| DR-09 | Emplacement de l'IR | OD-055 | AUD-PASS-007 | avant LLVM |
| DR-10 | tomfmt et manifeste de build | — | AUD-TOOL-001, AUD-BACK-004 | 0.1.x |
| DR-11 | Modèle d'erreur | OD-052 | — | à formaliser |
| DR-12 | Petites décisions | OD-021, OD-057, OD-059 | AUD-LEX-004, AUD-LEX-008, AUD-ID-001 | 0.1.x |

---

## DR-01 — Pureté et effets
**Constat.** La mission et D01 annoncent « fonctions pures par défaut ». OD-041 a ratifié « pureté non vérifiée en 0.1 ». Aujourd'hui, n'importe quelle fonction peut appeler `stdout_write`.

- **A) Pureté sur option, avec `pure def`.** `pure` est déjà un mot réservé. Une fonction marquée `pure` ne peut appeler que des fonctions `pure`. Les builtins sont classés : E/S et `random_int` ne sont pas purs, le reste l'est.
  - Avantages : aucun programme existant n'est cassé ; vérification simple, transitive, en passe 4.
  - Coût : environ 150 lignes, un code TOM-TYPE-013.
  - Conséquence : la pureté devient une garantie vérifiée là où elle est déclarée.
- **B) Pureté par défaut et marqueur d'effet.** Les fonctions à effets doivent le déclarer.
  - Avantages : conforme à la vision D01.
  - Coût : casse tous les programmes existants, et demande un nouveau marqueur syntaxique à inventer.
- **C) Statu quo**, la limite restant annoncée.

**Recommandation : A.** C'est le seul choix qui donne une garantie vérifiée sans inventer de syntaxe ni casser l'existant. B peut venir ensuite par simple changement de valeur par défaut.

**Tests :**
- une fonction `pure` qui appelle `stdout_write` → REJECT ;
- `pure` appelant `pure` → ACCEPT ;
- `pure` appelant une fonction non pure qui ne fait que du calcul → REJECT, car le marquage est nominal et non inféré.

## DR-02 — Types algébriques et traits
**Constat.** C'est le contexte de la mission. Rien n'est implémenté, et il y a un conflit de syntaxe : `type Option[T]:` (D01) contre `enum Option[T]:` (V1, GM, S10).

- **A) `enum` pour les sommes et `struct` pour les produits**, sans génériques utilisateur en 0.2. Les mots `enum` et `struct` sont déjà réservés, et c'est la forme des sources majoritaires (OD-061).
  - `match` s'étend aux variants utilisateur et aux motifs imbriqués.
  - Traits en 0.3, avec la règle d'une seule implémentation par couple (trait, type).
- **B) Un seul mot `type` pour les deux formes.**
  - Avantage : moins de mots-clés.
  - Inconvénients : le parser doit distinguer la forme d'après le contenu, et ce choix contredit trois sources sur quatre.
- **C) Types algébriques et traits ensemble en 0.2.** Coût et risque doublés.

**Recommandation : A.**

Exemple de syntaxe proposée (non normative) :

```
enum Coup:
    Prendre(Int)
    Abandonner
struct Point:
    x: Int
    y: Int
```

Ces formes suivent la règle « `:` et bloc indenté » déjà ratifiée.

**Tests :** série `GRAM-ADT-*` et `TYPE-ADT-*` (`TEST_PLAN.md` §4).

## DR-03 — Conversions et chaînes dans le prélude
- **A) Fonctions explicites et vérifiées.**
  - `int_to_float(Int) -> Float`
  - `float_to_int(Float) -> Int` : troncature ; NaN ou valeur hors plage → erreur d'exécution
  - `int_to_uint(Int) -> UInt` et `uint_to_int(UInt) -> Int` : valeur hors plage → erreur d'exécution
  - `float_to_string`, `uint_to_string`, `bool_to_string`
  - `concat(String, String) -> String`
  - `byte_len(String) -> Int`
  - `parse_float` (déjà spécifiée hors 0.1)
- **B) Conversions avec `as`** (mot réservé).
  - Inconvénient : le sens varie selon les types (troncature, erreur ou saturation), donc moins lisible.
- **C) Surcharge de `to_string`.**
  - Inconvénient : contredit OD-058 (pas de surcharge en 0.1).

**Recommandation : A.** Les noms explicites rendent visible chaque perte d'information. Pour l'affichage, `float_to_string` utilise la représentation la plus courte qui relit la même valeur (`%.17g` puis réduction), afin d'être déterministe.

## DR-04 — `break` et `continue`
- **A) Ajouter les deux mots**, ciblant le `while` qui les contient lexicalement.
  - Hors boucle : nouveau code TOM-PARSE-007.
  - `stmt_returns` : un `while true` contenant un `break` qui le cible n'est plus considéré comme divergent.
- **B) Statu quo.**

**Recommandation : A.** Les règles sont simples et le lowering C se fait un pour un. La fonctionnalité est attendue par les exemples du dépôt (allumettes).

## DR-05 — Opérations bit à bit et bases `0x`/`0b`
- **A) Opérateurs `& | ^ ~ << >>` sur UInt uniquement.** Il faut insérer de nouveaux niveaux dans la table de précédence ratifiée. La recommandation est de les placer entre les comparaisons et `+ -`, pour éviter le piège du C où `a & b == c` se lit `a & (b == c)`.
- **B) Fonctions `bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl`, `shr` sur UInt.** La grammaire ne change pas. Après lowering, le coût est nul.
- Dans les deux cas : littéraux `0x` et `0b`, sans zéros en tête pour les décimaux.

**Recommandation : B pour la 0.2**, réversible, avec les littéraux `0x` et `0b`. On passera à A si SYBIL montre que la lisibilité en souffre.

**Tests :**
- décalage ≥ 64 → erreur d'exécution ;
- `~0` = `UInt` max ;
- `0x` vide → REJECT.

## DR-06 — Tableaux, `for` et mémoire
- **A) `Array[T]` à sémantique de valeur**, copiée à l'affectation de façon optimisable par compteur de références et copie à l'écriture.
  - Indices `Int`, accès hors bornes → nouveau code TOM-RUN-008 (TOM-RUN-006 est déjà pris par `random_int`, TOM-RUN-007 par l'épuisement de pile).
  - `for x in tableau` en lecture seule.
  - Libération par compteur de références : pas de cycles possibles avec des valeurs.
- **B) Sémantique de référence**, comme Ruby. Elle impose un modèle d'alias (OD-005), une analyse plus lourde et des surprises connues.

**Recommandation : A.** C'est cohérent avec l'immutabilité de `let`. Un `let a = b` suivi de `a[0] = 1` ne modifie jamais `b`.

## DR-07 — Modules et imports
- **A) Un fichier égale un module.** `import chemin.module` au niveau fichier, et seuls les noms `pub` sont visibles. Pas d'import circulaire (diagnostic), noms qualifiés `module.nom`.
- **B) Imports avec sélection** (`import m (a, b)`).
  - Plus précis, mais demande davantage de grammaire.

**Recommandation : A en 0.3**, puis B si le besoin apparaît. Les modules sont un préalable à une bibliothèque standard écrite en TOM.

## DR-08 — Contrats et Safe/Unsafe
**Contrats :**
- **A)** `requires` et `ensures` (au pluriel, déjà réservés), avec `result` disponible dans `ensures`.
  - En 0.2, tous les contrats ont le statut RUNTIME_CHECKED et sont vérifiés à l'entrée et à la sortie de la fonction (TOM-RUN-003).
  - La passe 5 produit la liste des obligations et leurs statuts (PROVED, RUNTIME_CHECKED, UNKNOWN, FAILED).
  - Les niveaux P0 à P5 ne servent qu'à la présentation des rapports.
- **B)** `require` et `ensure` (singulier). Le choix entre A et B n'est qu'une question de nom.

**Safe/Unsafe :** rien avant la FFI. Le moment venu, `unsafe:` en bloc, autorisé seulement dans un module déclaré non sûr.

**Recommandation : A.** Règle invariante : « UNKNOWN n'est jamais PROVED ».

## DR-09 — Emplacement de l'IR
- **A)** L'IR est produite au début de la passe 6.
- **B)** L'IR est produite en fin de passe 5, qui devient « lowering et vérification » ; la passe 6 consomme une IR vérifiée.

Aucune des deux options n'ajoute de passe.

**Recommandation : B**, avant de commencer LLVM. Ce choix ne s'impose pas en 0.1.

## DR-10 — tomfmt et manifeste de build
- **tomfmt :**
  - **A) Format canonique sans configuration.**
    - 4 espaces.
    - Une espace autour des opérateurs binaires et après les virgules.
    - Aucune espace intérieure aux parenthèses.
    - Une ligne vide entre deux fonctions.
    - Commentaires conservés.
    - `tomc fmt --check` renvoie le code 1 si le fichier change.
  - **B) Format configurable.**
- **Manifeste :** `tomc build --manifest f.json` avec la version de tomc, la cible, la commande C, et les SHA-256 du source, du C produit et du binaire.

**Recommandation : A et le manifeste.** Prérequis : les commentaires doivent être conservés par le lexer (AUD-LEX-003).

## DR-11 — Modèle d'erreur
- **A)** Formaliser l'existant : erreurs prévisibles par `Result` et `Option`, violations d'invariants par une erreur d'exécution fatale (code 101). Pas d'exceptions.
- **B)** Ajouter `throw/catch/finally` (GM, S10).

**Recommandation : A.** C'est ce qui est implémenté et testé. B rendrait le flot de contrôle implicite et compliquerait les preuves.

## DR-12 — Petites décisions
1. Exposant des flottants (OD-021) : accepter `1.0e-9`.
2. Nom du langage (OD-057) : « TOM » partout, déjà l'usage du dépôt.
3. Identifiants des tests (OD-059) : schéma `<PHASE>-<NNN>`, avec les identifiants du kit (A001, R001…) conservés comme alias.
4. `keywords.txt` : colonne de statut sémantique (`active`, `parsed-only`, `reserved`). C'est une précision sans changement de comportement.

**Recommandation : les quatre, telles quelles.**
