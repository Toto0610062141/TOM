# Jalon ZÊTA — rapport de livraison (tomc 1.1.0)

Date : 2026-12-10. Statut : **Testée (Linux)** — jamais testée sous
Windows. Point de départ : jalon 1.0 (commit `d97a450`, 919 PASS,
stage2.c ≡ stage3.c). Sources de vérité : cahier des charges
`docs/proposals/TOM-ZETA-cahier-des-charges.md` (18 parties) et audit
de phase 1 `docs/proposals/ZETA-audit-phase1.md`.

## Ce qui a été fait

ZÊTA est implémenté en entier sur le périmètre v1 tranché par les
décisions D-01 à D-12, sur les **deux backends** (C11 et LLVM/IR) :

- **Spécification d'abord** : `spec/zeta.md` (normative), grammaire,
  mots-clés `zeta`/`context`/`effects`/`chain` actifs,
  `operators.toml` (composition au niveau 25), `cli.toml`
  (`--zeta-trace`, `--zeta-graph`), 10 diagnostics alloués dans
  `spec/diagnostics.toml`.
- **Langage** : déclarations `zeta` à un paramètre d'entrée ;
  clauses `context` (ressources immuables) et `effects` (ensemble
  fermé Pure/IO/State/Database/Network/Unsafe) en tête de corps,
  en tout ordre relatif avec `requires`/`ensures` ; références
  `zeta <nom>` ; compositions `>>` et `>>?` ; déclarations `chain`
  au niveau fichier ; exécution par la forme spéciale
  `run(chaîne, entrée, nom = valeur...)` à injections nommées.
- **Typage** : sorte dédiée `Zeta[In, Out]` (entrée, sortie,
  signature de contexte internée triée par nom, masque d'effets) —
  aucune HKT, aucune représentation d'exécution. Fusion des
  contextes à la composition (conflit TOM-TYPE-026), effets utilisés
  calculés statiquement et vérifiés par inclusion (TOM-TYPE-024),
  cycles de chaînes rejetés (TOM-TYPE-025), usages d'une valeur
  Zeta restreints (TOM-TYPE-028). `>>?` suit la règle du `flat_map`
  de DR-13 : une étape qui rend déjà la même monade s'enchaîne sans
  imbrication (correction en cours de jalon, test X135).
- **Backends** : abaissement statique — une zêta devient une
  fonction ordinaire (paramètre, puis ressources triées par nom,
  contrats compris) ; chaque `run` devient des appels directs
  (helper statique par site en C11, expansion en ligne dans l'IR) ;
  aucun nœud Zeta dans l'IR, aucun dispatch dynamique. Discipline de
  propriété des temporaires vérifiée sous ASan/LSan.
- **Outils** : trace opt-in `--zeta-trace` (stderr, début/fin par
  étape, durée monotone du runtime, aucune valeur tracée) ; graphe
  `--zeta-graph dot|json` (JSON versionné, déterministe) ;
  vérificateur de contrats, `tomc fmt`, lint TOM-LINT-006/007 ;
  `std.text` gagne `to_lower_ascii`.
- **Facultativité démontrée** : le C émis pour un programme
  classique ne contient aucun symbole `tom_zeta`
  (`scripts/run_zeta_tests.sh`, branché à `make test`).
- **Corpus** : X125–X135 et K117–K134 (compilateur), M007
  (multi-modules), C037 (contrats), P18 (parité), I017 (snapshot IR),
  FMT012, LINT008–010, L118, P173/P174, 10 exemples `examples/zeta-*`,
  10 tests dédiés (trace, graphes figés, facultativité, contrat
  violé sous trace).

## Sort des décisions D-01 à D-12

Toutes tranchées selon les recommandations de l'audit, enregistrées
OD-082 à OD-093 dans `spec/OPEN_DECISIONS.md` avec la mention de la
délégation de Thomas (autonomie complète, 2026-12-09) :

| Décision | Sort |
|---|---|
| D-01 retour | `return` (pas de `yield`) — OD-082 |
| D-02 exécution | fonctions, pas de méthodes ; `run(...)` explicite — OD-083 |
| D-03 mot-clé | `zeta` actif, glyphe `ζ` refusé (TOM-LEX-001) — OD-084 |
| D-04 opérateurs | jetons uniques `>>`/`>>?`, précédence 25, associativité gauche — OD-085 |
| D-05 clauses | `context`/`effects` en tête de corps, injection nommée, pas d'accolades — OD-086/087 |
| D-06 (forme des clauses) | couverte par OD-086/087 |
| D-07 représentation | hybride : sorte de type au typage, abaissement statique, rien au runtime — OD-088 |
| D-08 chaînes | déclaration `chain nom = ...` au niveau fichier, mot-clé actif — OD-089 |
| D-09 effets | ensemble fermé ; State/Database/Network déclaratifs en v1 — OD-090 |
| D-10 génériques | pas de zêtas génériques en v1 — OD-091 |
| D-11 trace | opt-in `--zeta-trace`, stderr, format TOM — OD-092 |
| D-12 séquencement | ZÊTA après 1.0, bootstrap C seulement, TOM-SH hors périmètre — OD-093 |

**Conséquence concrète de D-08** : le mot-clé `chain` entrait en
collision avec une variable locale de `selfhost/codegen.tom`
(7 occurrences, 2 fonctions) — renommée `chaine`. La chaîne
d'amorçage reste verte (stage2.c ≡ stage3.c).

## Mesures (aucune annonce sans mesure)

Benchmark : chaînes de N étapes non trivialisables (étape LCG),
2 000 000 d'itérations, meilleur de 3 exécutions, binaires C11 -O2,
sorties identiques entre les deux versions :

| Étapes | Zêta (`run`) | Fonctions directes |
|---|---|---|
| 3 | 11 ms | 10 ms |
| 10 | 22 ms | 23 ms |
| 50 | 206 ms | 201 ms |

Le surcoût de l'abaissement Zêta est indiscernable du bruit de
mesure (±5 %) : la composition est résolue à la compilation et
n'ajoute ni dispatch ni allocation par rapport aux appels directs.

## Gates de clôture

- `make CC=gcc test` : **vert** — lexer 67, parser 120,
  compilateur 291, modules 7, tomc test 3 (projet : 19), contrats
  39, IR 37, parité 36, zeta 10, FFI 6, lint 16, fmt 58, outillage
  346, manifeste 15, corpus auto-hébergement 32, amorçage PASS
  (stage2.c ≡ stage3.c octet pour octet). Total : 1 083 contrôles,
  0 FAIL.
- `make CC=clang test` : **vert** — toutes les sections relancées
  une à une avec les binaires clang (BUILD=build-clang), mêmes
  totaux, 0 FAIL, amorçage PASS. (Le premier lancement groupé a été
  interrompu par un remplacement de VM ; clang 18.1.3 réinstallé
  par le rejeu d'intention du système.)
- `make sanitize` : **vert** (exit 0, toutes sections, 0 FAIL) —
  après correction d'une vraie fuite mémoire du backend C11
  détectée par LeakSanitizer : le tableau des sites `run`
  (`g->runsites`) n'était jamais libéré ; les 21 cas RUN Zêta
  échouaient avant le correctif.
- `make fuzz` : **vert** — fuzzing lexer/parser et différentiel
  compilateur (500 programmes, graine 20261209, 0 échec).
- PDF régénérés par `make pdf` (7 fichiers) ; archive
  `~/workspace/your_files/TOM-Developer-Kit-ZETA.zip` vérifiée
  depuis une extraction fraîche.

## Limites honnêtes

- Un seul paramètre d'entrée par zêta ; pas de zêtas génériques
  (relèverait de HKT, exclus par DR-13).
- Effets `State`, `Database`, `Network` déclaratifs seulement :
  aucun runtime associé en v1.
- Trace : backend C11 seulement (`--zeta-trace` refusé explicitement
  avec LLVM) ; graphe limité à l'unité d'entrée (les zêtas importées
  n'y figurent pas).
- tomc-sh ne connaît pas ZÊTA (hors TOM-SH, D-12) : il rejette ces
  programmes avec des diagnostics propres (TOM-PARSE-001,
  TOM-NAME-001 pour `run`), sans planter. Le bootstrap C est le
  compilateur de référence pour ZÊTA.
- Aucune optimisation de composition au-delà de l'abaissement
  statique (pas de fusion d'étapes prouvée nécessaire : les mesures
  montrent qu'il n'y a rien à gagner contre des appels directs).
- Windows jamais testé.
