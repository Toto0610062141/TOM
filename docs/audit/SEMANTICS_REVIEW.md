# Audit TOM 0.1 — Sémantique, runtime, contrats, Safe/Unsafe (domaines F et G)

Sources :

- `spec/OPEN_DECISIONS.md` : OD-001, OD-002, OD-010, OD-012, OD-015, OD-040, OD-041, OD-048, OD-053 et OD-067 ;
- `runtime/tom_runtime.h`.

Tests :

- X001 à X024 ;
- le test différentiel, qui compare tomc à un interpréteur Python indépendant ;
- 600 parties du jeu des allumettes, dont 300 sous ASan/UBSan.

## Sémantique constatée (domaine F)

| Question (réf. §3.4) | Règle TOM 0.1 | Preuve | S I T D |
|---|---|---|---|
| Ordre d'évaluation | gauche à droite, y compris pour les arguments | OD-048 ; X004 ; le lowering place chaque sous-expression dans un temporaire | ✔✔✔✔ |
| Court-circuit | `and` et `or` sont paresseux | X005 | ✔✔✔✔ |
| Dépassement | erreur d'exécution TOM-RUN-001, code de sortie 101 | OD-001, OD-053 ; X006 | ✔✔✔✔ |
| Division | troncature vers zéro ; division par zéro → TOM-RUN-002 ; `INT_MIN / -1` → dépassement | OD-002 ; X007, X012 | ✔✔✔✔ |
| Float | IEEE-754 ; `1.0/0.0` donne `inf` sans erreur | OD-049 ; X013 | ✔✔✔✔ |
| Mutabilité | `let` immuable, `let mut` réaffectable | OD-036 ; K014 | ✔✔✔✔ |
| Portée | lexicale ; masquage signalé par un avertissement | OD-044 ; X003 | ✔✔✔✔ |
| Fonctions | récursion autorisée ; ni surcharge, ni fonction valeur, ni fermeture | K018 | ✔✔✔✔ |
| Erreurs | Result/Option et `?` ; erreurs d'exécution fatales (code 101) ; pas d'exceptions | OD-065 ; OD-052 ouvert | ✔✔✔✔ |
| Mémoire | pas de GC ; libération à la fin du processus | OD-010 | ✔✔–✔ |
| Concurrence | aucune | OD-013 ouvert | OUT_OF_SCOPE |
| Conversions | aucune implicite, aucune explicite | voir AUD-TYPE-002 | ✔✔✔✔ |
| `main` | `def main() -> Int` ; code de sortie entre 0 et 255, sinon TOM-RUN-004 | OD-040 ; X009, X010, K013 | ✔✔✔✔ |

## Constats

### AUD-SEM-001 — Épuisement de la pile non diagnostiqué
- **Domaine** : F
- **État** : CONFLICTING. La règle ratifiée veut que toute erreur d'exécution donne un message et le code 101. Ce cas produit un crash.
- **Criticité** : HIGH
- **Preuve** : sonde du 2026-12-09. `f(n) = 1 + f(n - 1)` appelé avec `f(100000000)` affiche `Segmentation fault`, avec le code de sortie 139.
- **Comportement actuel** : le processus meurt sur SIGSEGV. Il n'y a ni message ni code stable.
- **Problème/risque** :
  - le message est inexploitable pour l'utilisateur ;
  - le comportement n'est pas portable : selon la plateforme on obtient 139, une valeur arbitraire, ou une exception Windows ;
  - cela contredit la sûreté annoncée.
- **Ruby/Haskell** :
  - Ruby lève `SystemStackError`, une exception récupérable ;
  - GHC signale `stack overflow` avec un code d'erreur, la taille de pile étant configurable (`+RTS -K`) ;
  - dans les deux langages, l'épuisement de la pile est une **erreur nommée**, jamais un crash.
- **Options** :
  - A) Gestionnaire de signal sur une pile alternative (`sigaltstack`) qui transforme SIGSEGV en TOM-RUN-007 avec le code 101.
    - Avantages : coût nul par appel, aucune limite arbitraire.
    - Inconvénients : pas de position dans le source ; spécifique à POSIX.
  - B) Compteur de profondeur à chaque appel, avec une limite fixe.
    - Avantages : déterministe et portable ; la position est connue.
    - Inconvénients : un coût à chaque appel, et une limite arbitraire qui est elle-même une décision sémantique.
- **Recommandation** : A. Cette option n'ajoute aucune règle : elle fait respecter la règle « erreur d'exécution = message et code 101 », déjà ratifiée.
  - Repli hors POSIX : comportement actuel, à documenter.
  - Nouveau code : `TOM-RUN-007 pile d'appels épuisée`.
  - **Implémenté en phase 5 (P1)**, dans `runtime/tom_runtime.h` (`tom_rt_install_stack_guard`). La base de la pile est l'adresse d'`argv`, car sous ASan une variable locale peut vivre sur une pile factice. Une faute hors de la zone de pile donne TOM-RUN-005 (« accès mémoire invalide, erreur interne »), elle aussi avec le code 101.
  - Format du message : `fichier.tom: erreur d'exécution[TOM-RUN-007]: pile d'appels épuisée (récursion trop profonde)`, sans ligne ni colonne. La sortie standard non encore vidée peut être perdue, car seules des fonctions sûres en gestionnaire de signal sont appelées.
  - Vérifié avec gcc -O0 et -O2, clang -O2, et gcc avec ASan/UBSan.
- **Tests ajoutés** : X025 (récursion non bornée → code 101 et TOM-RUN-007) ; X026 (profondeur 10 000 → succès, sans faux positif).

### AUD-SEM-002 — Pureté par défaut non vérifiée
- **Domaine** : F/G
- **État** : divergence documentée. La mission annonce des « fonctions pures », alors qu'OD-041 a ratifié l'option A (« la pureté n'est pas vérifiée en 0.1 »).
- **Criticité** : MEDIUM
- **Preuve** : OD-041 ; sonde : une fonction `f` qui appelle `stdout_write` est acceptée sans diagnostic.
- **Comportement actuel** : n'importe quelle fonction peut faire des entrées-sorties.
- **Problème/risque** : la documentation ne doit pas présenter la pureté comme garantie. Vérification faite, `TOM_03_Types_Contrats_Verification.md` annonce bien la limite.
- **Ruby/Haskell** :
  - Haskell sépare `IO` dans le type et a des effets algébriques en bibliothèque ;
  - Ruby n'a aucune notion de pureté ;
  - pour TOM, le modèle le plus léger compatible avec la vérification est un **marquage d'effet au niveau de la signature**, propagé transitivement. Ce n'est pas un système d'effets complet.
- **Options** : voir DR-01.
- **Recommandation** : DR-01, option A. Ce changement casse des programmes existants ; il faut donc le décider avant d'écrire plus de code TOM.
- **Tests à ajouter** :
  - une fonction non marquée qui appelle `stdout_write` doit être rejetée ;
  - la propagation transitive doit être vérifiée ;
  - `main` est implicitement à effets.

### AUD-SEM-003 — Mémoire sans GC
- **Domaine** : F · **État** : DEFINED (OD-010, limite annoncée) · **Criticité** : MEDIUM
- **Preuve** : `tom_runtime.h`, où les `tom_str` sont alloués sans jamais être libérés. Les tests ASan tournent avec `detect_leaks=0`.
- **Problème/risque** : une boucle longue qui lit `stdin_read_line` consomme de la mémoire sans limite.
- **Recommandation** : décider avant la 0.2 (DR-06). Pour les chaînes immuables, un comptage de références suffit et ne crée pas de cycles.

### AUD-SEM-004 — Cas limites de Float
- **Domaine** : F · **État** : DEFINED · **Criticité** : LOW
- **Constat** : `inf`, NaN et −0 suivent IEEE. Ils sont déjà figés par `tests/compiler/X013_float.tom`, au moyen d'`assert`, puisque Float ne peut pas s'afficher (AUD-TYPE-002).
- **Correction de l'audit** : une première lecture classait ce point UNTESTED. La vérification du corpus a montré que X013 le couvre ; le statut est corrigé.
- **Recommandation** : rien à faire. `sqrt(-1.0)` (NaN) pourra être ajouté à X013 lors de la prochaine série de tests.

## Contrats et Safe/Unsafe (domaine G)

### AUD-CTR-001 — Contrats : aucune syntaxe, vérificateur identité
- **Domaine** : G
- **État** : MISSING. OD-012 et OD-056 sont ouverts ; la mission présente les contrats comme un acquis, c'est une **divergence documentée**.
- **Criticité** : HIGH par rapport aux objectifs, OUT_OF_SCOPE pour 0.1.
- **Preuve** :
  - `compiler/verifier/verifier.c:3`, passe identité qui produit 0 obligation ;
  - `require`, `ensure`, `requires` et `ensures` sont réservés ;
  - `docs/COMPILER.md:35`.
- **Comportement actuel** : seul `assert(cond, msg)` existe. C'est un contrôle à l'exécution qui relève du statut RUNTIME_CHECKED (X008). Aucune preuve n'est revendiquée (`TOM_03 §6`).
- **Problème/risque** :
  - conflit de mots-clés : `requires/ensures` (D03) contre `require/ensure` (A01, V1) ;
  - conflit entre deux échelles de preuve : 4 statuts (D03) contre les niveaux P0 à P5 (V1).
- **Ruby/Haskell** : aucun des deux n'a de contrats natifs. Haskell les obtient par LiquidHaskell, avec des types raffinés vérifiés par un solveur SMT, en dehors du compilateur. Ruby passe par des bibliothèques à l'exécution. La leçon est que **la syntaxe doit exister avant le prouveur** : les contrats sont d'abord vérifiés à l'exécution, puis prouvés au cas par cas.
- **Options** : voir DR-08.
- **Recommandation** : DR-08, option A.
  - Mots-clés : `requires` et `ensures`, au pluriel, déjà réservés.
  - Statuts PROVED, RUNTIME_CHECKED, UNKNOWN et FAILED ; les niveaux P0 à P5 ne sont qu'une métrique de rapport.
  - Pour la 0.2, tout est RUNTIME_CHECKED.
  - Rappel de la règle du projet : « UNKNOWN n'est jamais PROVED ».

### AUD-CTR-002 — Safe/Unsafe
- **Domaine** : G · **État** : OUT_OF_SCOPE en 0.1 (OD-015 ouvert) · **Criticité** : LOW aujourd'hui
- **Preuve** : `unsafe` est réservé. TOM 0.1 ne contient aucune opération non sûre : pas de pointeurs ni de FFI, l'arithmétique est vérifiée et les bornes le seront.
- **Constat** : **tout TOM 0.1 est de fait « Safe »**. La frontière Unsafe ne devient utile qu'avec la FFI (OD-011) ou l'arithmétique modulaire explicite (OD-001, partie non ratifiée).
- **Ruby/Haskell** : Haskell signale ces fonctions par une convention de nommage (`unsafePerformIO`, `unsafeCoerce`) et par l'extension `Safe Haskell`, qui interdit de les importer. Ruby n'a pas de frontière. La leçon est qu'une **frontière au niveau du module** est plus vérifiable qu'au niveau du bloc.
- **Recommandation** : ne rien implémenter avant la FFI. Le jour venu, utiliser des blocs `unsafe:` dans des modules déclarés comme tels (DR-08, partie B).
