# TOM ZÊTA — Cahier des charges (référence)

**Source :** cahier des charges technique et fonctionnel complet fourni
par Thomas dans le chat TOM le 2026-12-09 (18 parties, I à XVIII). Le
texte intégral fait foi ; ce fichier en conserve la structure, les
décisions normatives et les exemples, pour le travail dans le dépôt.
**Statut :** spécification reçue, **phase 1 (audit) seulement autorisée
à ce stade** — aucune implémentation avant le rapport d'audit et la
validation de la spécification formelle (phase 2 du cahier des charges).

## Vision

Les Zêtas : mécanisme natif pour déclarer, composer, contextualiser,
vérifier et exécuter des unités de calcul. Une Zêta est une description
typée d'un calcul exécutable, enrichie : entrées/sorties typées,
dépendances explicites, contexte d'exécution, pré/postconditions,
nature des effets, composition, traçabilité, propagation des erreurs.
Ce n'est ni une fonction renommée, ni une monade supplémentaire, ni un
remplacement des traits, ni un workflow externe, ni du parallèle
obligatoire. Les Zêtas sont facultatives : un programme TOM classique
ne doit pas nécessiter le runtime Zêta.

Modèle conceptuel : `Zeta<Input, Output, Context, Effects>` — la
représentation exacte dans le système de types existant est à
déterminer (phase 1/2). Composants d'un seul système cohérent : Zeta,
Zeta Chain, Zeta Context, Zeta Contract, Zeta Trace, Zeta Graph.

## Syntaxe retenue par le cahier des charges

- Mot-clé `zeta` à introduire. Déclaration avec paramètres typés, type
  de sortie, contrats, corps indenté TOM :

```tom
zeta normalize_email(email: String) -> String:
    requires email.length > 0
    let cleaned = email.trim().lowercase()
    ensures result.length > 0
    yield cleaned
```

  Convention `yield` ou `return` : à choisir, une seule, selon les
  conventions actuelles du langage (voir conflits, rapport d'audit).
- Lambdas : `x => expression`, `(x, y) => expression` (déjà ratifié
  par DR-13 pour les monades) ; captures lexicales immuables par
  défaut ; pas de second système de fonctions pour les Zêtas.
- Référencement explicite : `zeta normalize_email` construit/récupère
  la description typée, sans exécuter. Le symbole grec `ζ` peut être
  étudié comme notation alternative ; la syntaxe officielle portable
  reste `zeta normalize_email`.
- Composition séquentielle : opérateur `>>`, vérification statique
  `Output(A) == Input(B)`, aucune conversion implicite arbitraire.
- Composition avec propagation : `>>?` pour `Option[T]` et
  `Result[T, E]` (compatibilité des types d'erreur vérifiée,
  conversions d'erreurs explicites), en réutilisant les règles
  monadiques de TOM (DR-13, option B), sans mécanisme concurrent.
- Exécution explicite seulement : `registration.run(raw_email)` ; le
  type du résultat est déterminé statiquement.

## Contextes

- Déclaration des ressources requises (syntaxe proposée `context
  (db: Database):` en clause de la déclaration — à valider par la
  grammaire EBNF) ; pas de variable globale implicite.
- Composition : les contextes se combinent à la compilation
  (`Database + ScoringConfig`) ; fusion des compatibles, détection des
  manquants, refus des conflits de nom à types incompatibles et des
  injections de mauvais type ; injection explicite à l'exécution
  (`run(..., context { db: ..., config: ... })`), vérifiée
  statiquement autant que possible, diagnostic clair si manquant.

## Contrats, effets, sécurité

- Pré/postconditions via le système de contrats existant (0.4) ;
  postconditions peuvent référencer le résultat ; vérification
  statique quand démontrable, sinon politique de contrats de TOM.
  Invariants : à étudier, non obligatoires en v1. Ne jamais prétendre
  PROVED ce qui n'est que contrôlé dynamiquement.
- Effets déclarés, catégories initiales à étudier : Pure, IO, State,
  Database, Network, Unsafe. Pas de système complet de types d'effets
  paramétriques imposé d'emblée ; vérifier les effets déclarés,
  détecter les incompatibilités évidentes, propager les effets à
  travers les compositions ; un Unsafe ne devient jamais implicitement
  Safe. Respect des règles Safe/Unsafe de TOM ; les optimisations ne
  suppriment jamais une vérification de sécurité nécessaire.

## Traçabilité et graphes

- Zeta Trace optionnelle : identifiant, nom, début/fin, durée, statut,
  type de résultat, dépendances, erreurs ; aucune valeur sensible
  enregistrée automatiquement ; activée par
  `tom run --zeta-trace program.tom` (CLI réelle : `tomc`, à aligner),
  désactivable en production.
- Erreurs associées à l'étape (ex. `ZETA_ERROR: operation / cause /
  stage`) ; distinguer erreur de compilation, de contrat, de contexte,
  d'exécution, et erreur métier via `Result`.
- Zeta Graph : représentation en graphe de la chaîne (dépendances,
  étapes inutiles, chemins d'erreur, ressources, effets) ; export
  `tom build --zeta-graph` (CLI réelle : `tomc`), formats à étudier :
  DOT/Graphviz, JSON (schéma documenté et versionné), texte ;
  facultatif, sans effet sur le résultat du programme.

## Intégration compilateur

- **Audit préalable obligatoire** (partie IX, §23) : architecture de
  tomc, six passes, lexer, parser, AST, EBNF, types, génériques,
  traits, fonctions/lambdas, Option/Result, contrats/preuves,
  Safe/Unsafe, backend LLVM, bootstrap C11, tomfmt, tomlint.
  Cartographie des composants impactés. Les hypothèses des discussions
  précédentes ne remplacent pas l'analyse du code réel.
- Lexer/parser : mot-clé `zeta`, référencement, `>>`, `>>?`, syntaxes
  contexte/contrats/effets ; `ζ` extension Unicode facultative, jamais
  une dépendance ; EBNF mise à jour ; chaque règle avec exemples
  acceptés et rejetés.
- AST : nœuds spécialisés selon les conventions du projet
  (ZetaDeclaration, ZetaReference, ZetaComposition, ZetaExecution,
  ZetaContext, ZetaContract, ZetaEffects) ; métadonnées distinctes du
  corps ; pas de duplication des nœuds existants.
- Analyse sémantique : existence, compatibilité paramètres et
  entrées/sorties, contextes, propagation d'erreurs, composition,
  contrats, effets, sécurité — le plus tôt possible.
- Six passes : intégrer dans les passes existantes ; pas de septième
  passe arbitraire (si indispensable : documenter utilité et coût).
- Backend LLVM : traduction native, aucune surcharge obligatoire pour
  une composition simple, réutilisation des fonctions, optimisation
  des chaînes, vérifications préservées, génération de code statique
  plutôt qu'un interpréteur Zêta permanent ; descriptions éliminables
  après compilation.
- Bootstrap C11 : doit rester capable de compiler les fondamentaux ;
  pas de runtime externe obligatoire ; bootstrap reproductible.

## Optimisations (partie X)

Autorisées à étudier : élimination des étapes inutilisées, fusion de
compositions compatibles, propagation de constantes, élimination des
redondances, simplification des chaînes, réduction des allocations,
inline — en respectant effets, contrats et sécurité. Parallèle :
extension avancée, jamais automatique en v1 (conditions :
indépendance, effets compatibles, pas de course, ressources
concurrentes, déterminisme) ; pas de dépendance obligatoire à un
runtime multithread. Cache : facultatif, seulement si sûr (pur
candidat ; IO/Network/Database jamais automatiquement mémorisables).

## Bibliothèque standard et interopérabilité

Fonctionner avec Int, Float, Bool, String, Array, types algébriques,
Option, Result, types utilisateur, structures génériques, traits —
sans créer de versions Zêta de ces types. Réutiliser les opérations
fonctionnelles de TOM (`map`, `flat_map`, `filter`, `map_error`,
DR-13) ; les trois lois monadiques continuent d'être testées
indépendamment du système Zêta.

## Tests et validation (partie XII)

Parser (déclarations, contrats, contexte, effets, référencement,
compositions, exécution, indentation invalide, types incompatibles,
ambiguïtés) ; types (compatibilité, inférence, génériques, lambdas,
captures, contextes, propagation, Result/Option, contrats, effets) ;
runtime (exécution simple et en chaîne, erreur en première/étape
intermédiaire/dernière étape, contextes manquants/incompatibles,
traces on/off, ressources, absence d'exécution prématurée) ;
performance (fonction classique vs Zêta, compositions de 3, 10, 50 —
temps de compilation, taille du binaire, temps d'exécution,
allocations, mémoire ; coût d'une composition simple aussi proche que
possible de l'équivalent en fonctions, surcharge résiduelle mesurée et
documentée) ; non-régression sur toutes les suites existantes (aucune
régression acceptée sans justification et décision explicite).

## Documentation et outils (parties XIII–XIV)

Chapitre Zêtas dans la documentation officielle (15 sujets, de la
philosophie aux limites) ; au moins dix exemples pédagogiques
compilables (math, validation, utilisateurs, fichiers, base de
données, pipeline, Option, Result, injection de contexte,
multi-dépendances) ; documentation interne développeurs (AST, typage,
transformations, LLVM, contextes, erreurs, optimisations, traces).
tomfmt : formatage des nouvelles constructions (4 espaces). tomlint :
Zêtas inutilisées, contextes/dépendances inutiles, contrats
potentiellement incohérents, effets mal déclarés, compositions
suspectes, opportunités d'optimisation — avertissements, pas erreurs.
Commandes : `tomc build/run/check`, `--zeta-graph`, `--zeta-trace`,
dans le respect de l'interface actuelle de tomc.

## Organisation (partie XV)

1. **Phase 1 — Audit** : examiner le dépôt, fonctionnalités réellement
   présentes, choix syntaxiques, cartographie des six passes,
   conflits, liste des modifications. Livrable : rapport d'audit
   technique.
2. **Phase 2 — Spécification formelle** : EBNF, sémantique, typage,
   composition, contextes, contrats, effets, AST. Aucune
   implémentation importante avant validation.
3. **Phase 3 — Prototype** : déclaration, référencement, composition
   stricte, exécution, propagation, contextes, contrats, effets —
   chaque étape testée avant la suivante.
4. **Phase 4 — Intégration compilateur** : tomc et backends, bootstrap,
   optimisations, compatibilité native.
5. **Phase 5 — Outils et traçabilité** : Trace, Graph, exports DOT et
   JSON, tomfmt, tomlint.
6. **Phase 6 — Validation finale** : conformité, performance,
   non-régression, rapport final.

## Critères d'acceptation (partie XVI)

Syntaxe (grammaire documentée et validée), Parser, AST, Typage
(statique), Composition, Erreurs, Contextes, Contrats, Effets, Runtime
(exécution explicite), LLVM, C11 (bootstrap fonctionnel), Trace
(facultative), Graph (export opérationnel), tomfmt, tomlint, Tests
(suite complète), Documentation (guide utilisateur et guide
technique).

## Hors périmètre v1 (partie XVII)

Pas de HKT obligatoires, pas de second système de traits, pas de
runtime d'orchestration externe, pas d'exécution parallèle
automatique, pas de cache automatique, pas de variables globales
implicites, pas de conversions arbitraires, pas de mutation implicite
des captures, pas d'interpréteur permanent de graphes. Le système
initial doit rester déterministe, prévisible, typé et léger.

## Gestion des divergences (partie XVIII)

Si une proposition du cahier des charges entre en conflit avec le code
existant : identifier précisément le conflit, expliquer son origine,
proposer une solution, évaluer son impact, préserver les
fonctionnalités existantes lorsque c'est possible. Ne jamais inventer
une fonctionnalité prétendument présente dans le dépôt. Ne jamais
remplacer silencieusement une architecture existante. Ne pas déclarer
le projet terminé sur la seule base d'une compilation réussie :
démonstration par des programmes réels, des tests, des mesures et la
validation du bootstrap.

## Identité

« Les fonctions restent les unités de transformation. Les traits
restent les unités d'abstraction. Les monades restent les outils de
composition fonctionnelle. Les Zêtas deviennent les unités de
composition architecturale. »
