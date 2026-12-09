# DR-13 — Monades dans TOM : OPTION B RATIFIÉE

**Statut : RATIFIÉ le 2026-12-09 par Thomas (auteur du langage).**
Option B retenue : traits et opérations monadiques concrètes par type,
sans introduction immédiate des types d'ordre supérieur (HKT).
L'option A reste une perspective d'évolution à long terme. L'option C
pourra être étudiée comme amélioration syntaxique complémentaire, mais ne
constitue pas le fondement de l'architecture.

**Portée de la ratification :** cette décision est une spécification
d'architecture pour les versions futures. Elle **ne modifie pas le
périmètre de TOM 0.4** (en cours) : aucun code de la 0.4 ne doit être
modifié pour elle. Son enregistrement dans `spec/OPEN_DECISIONS.md`
(nouvelle entrée OD, avec la date et la mention « ratifié par
l'humain ») sera fait **au démarrage du jalon 0.5**, pour ne pas
interférer avec le travail de clôture de la 0.4. Avant toute
implémentation (0.5), les éventuels conflits avec l'architecture
existante doivent être présentés et les corrections proposées.

Références : OD-007 (génériques, traits), OD-065 (Option/Result, `?`),
OD-041/DR-01 (pureté), DR-11 (modèle d'erreur), DR-02 partie 2 (traits
en 0.5), DR-07 (modules : un fichier = un module).

## 1. Décision générale

Après examen des trois propositions A, B et C, Thomas retient
l'OPTION B : traits et opérations monadiques concrètes par type, sans
introduction immédiate des HKT.

Cette décision doit permettre à TOM de développer une véritable
bibliothèque de programmation fonctionnelle tout en préservant la
simplicité de son système de types et la faisabilité de son
compilateur.

## 2. Principes architecturaux

- Ne pas introduire les HKT dans la version 0.5.
- Ne pas créer de trait `Monad` artificiellement générique que le
  système de types ne pourrait pas correctement exprimer.
- Préserver les génériques de premier ordre.
- Préserver la compatibilité avec `Option[T]`, `Result[T, E]` et
  l'opérateur `?`.
- Concevoir les traits de manière à permettre une éventuelle évolution
  vers les HKT.
- Éviter toute régression sur les fonctionnalités existantes.
- Préserver la syntaxe à indentation significative de TOM.

## 3. Décisions syntaxiques

### Nommage

Conventions retenues : `map`, `flat_map`, `filter`, `map_error`,
`unwrap_or`. Le nom `flat_map` est retenu comme convention principale
plutôt que `bind` ou `and_then`.

### Lambdas

Syntaxe proposée :

```tom
x => expression
(x, y) => expression
```

Les lambdas doivent pouvoir être utilisées comme arguments de fonctions
et comme valeurs. La syntaxe définitive devra être validée par la
grammaire EBNF et les tests du parseur.

Note de préparation : `fn` est un mot réservé et les sources
historiques l'utilisent pour les lambdas (`fn(x: Int) => x * k`) et les
types fonction (`fn(Int) -> Bool`). La syntaxe `x => ...` retenue ici
évite ce conflit ; le type d'une fonction comme valeur reste à définir
au démarrage de la 0.5 (voir §8, questions ouvertes).

### Captures

- Capture lexicale de l'environnement.
- Captures immuables par défaut.
- Pas de mutation implicite de variables capturées.
- Toute capture mutable devra être explicitement autorisée par le
  système de types et les règles de mutabilité de TOM.
- Ne pas introduire de complexité inutile dans le modèle de propriété
  et de mémoire (le comptage de références de la 0.3 doit être
  préservé : une lambda qui capture un `Array[T]` prolonge sa durée
  de vie).

## 4. Opérations monadiques par type

Les signatures ci-dessous sont des **contrats fonctionnels cibles**.
Leur syntaxe exacte devra être adaptée aux conventions définitives du
langage (en particulier : TOM n'a pas de méthodes avec `self` implicite
en 0.3 — la forme `map<U>(f: ...)` pourra devenir une fonction
`map_option[T, U](o: Option[T], f: ...)` ou une méthode selon la
décision prise sur les méthodes au démarrage de la 0.5 ; voir §8).

### Option[T]

```tom
map<U>(f: T => U) -> Option[U]
flat_map<U>(f: T => Option[U]) -> Option[U]
filter(predicate: T => Bool) -> Option[T]
unwrap_or(default: T) -> T
```

### Result[T, E]

```tom
map<U>(f: T => U) -> Result[U, E]
flat_map<U>(f: T => Result[U, E]) -> Result[U, E]
map_error<F>(f: E => F) -> Result[T, F]
unwrap_or(default: T) -> T
```

### Array[T]

```tom
map<U>(f: T => U) -> Array[U]
flat_map<U>(f: T => Array[U]) -> Array[U]
filter(predicate: T => Bool) -> Array[T]
```

## 5. Règles des traits

Le système de traits de TOM doit permettre :

- la déclaration de comportements abstraits ;
- l'implémentation de ces comportements pour des types concrets ;
- les implémentations génériques sur des types paramétrés ;
- la résolution déterministe des méthodes ;
- la détection des conflits d'implémentation.

**Règle de cohérence (orphelin), telle que ratifiée :** une
implémentation d'un trait doit être définie dans le module qui possède
le trait ou dans celui qui possède le type concerné. (Traduction du
terme « crate » de la décision d'origine : TOM n'a pas de crates, ses
modules sont des fichiers — DR-07, un fichier = un module. Le sens de
la règle est inchangé.)

Une seule implémentation applicable doit pouvoir être sélectionnée pour
un couple trait/type donné. Ne pas introduire de résolution ambiguë.
La règle d'orphelin des traits était ouverte (OD-007) : cette décision
la tranche dans le sens ci-dessus, à enregistrer dans OD-007 au
démarrage de la 0.5.

## 6. Tests mathématiques et fonctionnels

Les tests doivent vérifier les trois lois monadiques pour les types
auxquels elles s'appliquent :

- **Identité à gauche :** `pure(x).flat_map(f) == f(x)`
- **Identité à droite :** `m.flat_map(pure) == m`
- **Associativité :**
  `m.flat_map(f).flat_map(g) == m.flat_map(x => f(x).flat_map(g))`

Ces propriétés devront être vérifiées par des tests de propriétés
automatisés, avec plusieurs valeurs et cas limites.

Prévoir également : tests des valeurs `None` ; tests des erreurs
`Result` ; tests des tableaux vides ; tests de propagation avec `?` ;
tests de composition de plusieurs opérations ; tests de typage des
lambdas ; tests de captures ; tests de compilation des génériques ;
tests de non-régression.

Note de préparation : `==` est refusé sur `Option`/`Result` en 0.3 —
les lois devront être testées par `match` explicite, ou après la
décision sur l'égalité structurelle (à trancher au démarrage de la
0.5). `pure` désigne ici le constructeur (`Some`, `Ok`, ou le
singleton tableau) selon le type.

## 7. Compatibilité future avec les HKT

Même si les HKT sont exclus de cette étape, leur éventuelle
introduction doit rester possible. Documenter les points d'évolution :

- constructeurs de types comme paramètres ;
- types de fonctions d'ordre supérieur ;
- inférence des paramètres de constructeurs ;
- résolution des contraintes sur les types ;
- monomorphisation des abstractions génériques ;
- compatibilité avec les traits existants.

Aucune modification prématurée du système de types ne doit être
entreprise uniquement pour anticiper cette évolution.

## 8. Feuille de route

- **TOM 0.4 :** stabilisation du compilateur et des fonctionnalités
  existantes (en cours, périmètre inchangé).
- **TOM 0.5 :** traits, fonctions comme valeurs, lambdas et captures.
- **TOM 0.6 :** opérations fonctionnelles sur `Option`, `Result` et
  `Array`.
- **TOM 0.7 ou ultérieur :** étude technique des HKT et décision de
  leur éventuelle introduction.

**Conflit de feuille de route à résoudre avant l'implémentation
(signalé lors de l'enregistrement, non tranché) :** la mission
`AGENT_MISSION.md` §5 prévoit pour le jalon 0.6 l'IR, le backend LLVM
et Windows — pas les opérations fonctionnelles. Les opérations
fonctionnelles en 0.6 et l'IR/LLVM en 0.6 ne peuvent pas coexister sans
arbitrage : soit les opérations fonctionnelles rejoignent la 0.5 (avec
les traits), soit la 0.6 est scindée, soit IR/LLVM glisse en 0.7. Ce
point doit être présenté à Thomas au démarrage de la 0.5, avec les
options et une recommandation, avant tout code.

## 9. Consignes de développement

Pour le moment, ne pas modifier le code de la version 0.4 en cours.
Préparer cette décision comme spécification d'architecture pour les
versions futures.

Lorsque le développement de TOM 0.5 commencera :

1. Auditer le système de types existant.
2. Vérifier la compatibilité de la proposition avec la grammaire EBNF.
3. Définir les interfaces et signatures exactes.
4. Mettre à jour la documentation du langage.
5. Produire les tests unitaires et tests de propriétés.
6. Vérifier la compilation des exemples.
7. Documenter les limites et les perspectives d'évolution.

Avant toute implémentation, présenter les éventuels conflits avec
l'architecture existante et proposer les corrections nécessaires.

## 10. Questions ouvertes restantes (à trancher au démarrage de la 0.5)

1. **Forme des opérations :** méthodes (`o.flat_map(f)`) ou fonctions
   (`flat_map_option[T, U](o, f)`) ? TOM n'a pas de méthodes en 0.3 ;
   la décision conditionne la syntaxe des signatures du §4.
2. **Type d'une fonction comme valeur :** notation du type fonction
   (les sources historiques proposent `fn(Int) -> Bool`, en tension
   avec la syntaxe lambda `x => ...` retenue ici).
3. **Captures mutables :** quelle forme explicite autorise une capture
   mutable, et comment interagit-elle avec `let mut` et le comptage
   de références ?
4. **Égalité structurelle** sur `Option`/`Result`/`Array` (nécessaire
   pour tester les lois telles qu'énoncées au §6).
5. **Arguments de type des lambdas génériques :** explicites ou
   inférés, en cohérence avec la règle « crochets exigés partout »
   du 2026-12-09 ?
6. **Feuille de route 0.6** : voir le conflit signalé au §8.

## 11. Décision finale

La priorité est de faire de TOM un langage offrant une programmation
fonctionnelle moderne, expressive et robuste, sans sacrifier la
simplicité de son compilateur. Les monades concrètes constituent la
première étape. Les abstractions monadiques génériques avec HKT
restent une possibilité future, conditionnée par les besoins réels du
langage et la maturité de son système de types.

Cette décision ne modifie pas le périmètre de TOM 0.4.
