# Audit TOM 0.1 — Synthèse

**Date** : 2026-12-09.
**Objet** : tomc 0.1.0 (bootstrap C11), sous-ensemble 0.1 ratifié.
**Référentiel** : *Dossier de conception — Ruby / Haskell / audit TOM*, utilisé comme liste de cas à considérer, jamais comme modèle à copier.

## 1. Méthode

1. **Phase 1, en lecture seule.**
   - Inventaire de `spec/`, `compiler/`, `runtime/`, `tests/`, `docs/` et des exemples, soit environ 4 100 lignes de C.
   - Sondes exécutées sur le compilateur pour vérifier le comportement réel au-delà de la documentation : épuisement de pile, pureté, Float, reproductibilité, code mort.
   - Aucun fichier modifié pendant cette phase.
2. **Phase 2, les rapports.**
   - 55 constats au format demandé (ID, domaine, état, criticité, preuve, comportement, risque, comparaison, options, recommandation, tests), rangés dans neuf rapports thématiques.
   - Liste des décisions dans `DECISIONS_REQUIRED.md`.
3. **Phase 5, priorité P1 uniquement.**
   - Les corrections ne demandent aucune décision : elles appliquent une règle déjà ratifiée, corrigent un texte faux, ou ajoutent un outil consultatif.
   - Les phases 3 et 4 (mise à jour de la spécification et tests de conformité des nouvelles fonctionnalités) **attendent les décisions DR-01 à DR-12**.

Les constats sont identifiés `AUD-<DOMAINE>-<NNN>`. Le format `TOM-LEX-001` proposé par la mission entrerait en collision avec les codes de diagnostic existants (OD-054).

## 2. Verdict

Le sous-ensemble 0.1 est **cohérent, implémenté et testé** : la spécification, le code, les tests et la documentation concordent.

- **Spécification** : les règles du sous-ensemble 0.1 sont ratifiées.
- **Implémentation** : chacune de ces règles est appliquée par une passe identifiable.
- **Tests** :
  - 253 tests de suite et contrôles automatiques ;
  - fuzzing du lexer, du parser et différentiel, sans aucune divergence ;
  - les oracles sont validés par mutation.

Aucun constat n'est BLOCKER.

L'écart principal est ailleurs : il sépare **la vision décrite par la mission** de **ce que le dépôt contient réellement**. Les éléments suivants sont présentés comme acquis, mais n'existent qu'à l'état d'intention documentée, avec des mots réservés et des décisions ouvertes :
- traits et types algébriques ;
- contrats et niveaux de preuve ;
- Safe/Unsafe ;
- tomfmt ;
- backend LLVM ;
- pureté vérifiée.

Conformément à la consigne, ces divergences sont **documentées, pas corrigées**.

| Élément du contexte de la mission | Spécifié | Implémenté | Testé | Documenté |
|---|---|---|---|---|
| Indentation à 4 espaces, blocs `:` | ✔ | ✔ | ✔ | ✔ |
| `let` immuable, `mut` explicite (`let mut`) | ✔ | ✔ | ✔ | ✔ |
| Option/Result, `?` | ✔ | ✔ | ✔ | ✔ |
| Fonctions pures | ✘ (OD-041 : non vérifiée) | ✘ | ✘ | ✔ (limite) |
| Traits et types algébriques | ✘ (OD-007) | ✘ | ✘ | ✔ (intention) |
| Contrats, niveaux de preuve | ✘ (OD-012, OD-056) | ✘ (passe identité) | ✘ | ✔ (intention) |
| Safe/Unsafe | ✘ (OD-015) | — (tout est sûr en 0.1) | — | ✔ (intention) |
| tomfmt | ✘ | ✘ | ✘ | ✔ (commande réservée) |
| tomlint | ✔ (OD-032) | ✔ **(cet audit)** | ✔ **(cet audit)** | ✔ |
| Diagnostics structurés | ✔ | ✔ (+ labels, cet audit) | ✔ | ✔ |
| Six passes | ✔ | ✔ (passe 5 = identité) | ✔ | ✔ |
| C11, puis LLVM | ✔ | C11 ✔ / LLVM ✘ | C11 ✔ | ✔ |

## 3. Constats majeurs (criticité HIGH)

| ID | Constat | Suite |
|---|---|---|
| AUD-SEM-001 | Une récursion trop profonde provoquait un **crash** (SIGSEGV, code 139) au lieu d'une erreur d'exécution nommée, contrairement à la règle ratifiée | **corrigé** : TOM-RUN-007, code 101 |
| AUD-TYPE-002 | Aucune conversion Int/UInt/Float ; Float et Bool ne peuvent pas s'afficher | DR-03 |
| AUD-GRAM-004 | Ni types algébriques ni traits | DR-02 |
| AUD-CTR-001 | Ni syntaxe de contrats ni obligations | DR-08 |
| AUD-GRAM-009 | Pas de modules | DR-07 |
| AUD-LEX-003 | Les commentaires sont perdus au lexing, ce qui bloque tomfmt | DR-10 |
| AUD-TOOL-001 | tomfmt absent | DR-10 |

## 4. Réalisé en phase 5 (P1)

| Point | Effet | Fichiers |
|---|---|---|
| Épuisement de pile | message `erreur d'exécution[TOM-RUN-007]`, code 101, au lieu d'un crash | `runtime/tom_runtime.h` |
| Aide de TOM-TYPE-007 | « examiner le Result avec match ou le propager avec ? (OD-065) » au lieu d'un texte devenu faux | `typecheck.c` |
| Pilote sans shell | `fork`/`execvp` ; arguments et chemins transmis tels quels ; C compilé sous un nom fixe, d'où des binaires reproductibles | `driver/tomc.c` |
| `tomc lint` | TOM-LINT-001 à 004, dont le lint ratifié par OD-032 ; avertissements seulement | `compiler/lint/` |
| Labels secondaires | `note :` en sortie humaine, `labels` en JSON (redéclaration, masquage, code mort) | `diag/`, `resolver.c` |
| Tests | X025, X026 ; 10 cas de lint ; 82 contrôles d'outillage (C produit en mode strict gcc et clang, reproductibilité, absence de shell) | `tests/`, `scripts/` |
| Hygiène | suppression de `scripts/__pycache__` | — |

Résultats après les changements :
- lexer : 47 tests ; parser : 55 ; compilateur : 59 ; lint : 10 ; outillage : 82 contrôles, soit **253, tous réussis** ;
- résultats identiques avec gcc, avec clang et sous ASan/UBSan ;
- fuzzing : 3 000 entrées pour le lexer, 1 800 pour le parser, 500 programmes en différentiel, sans échec.

## 5. Décisions à prendre (résumé de `DECISIONS_REQUIRED.md`)

| DR | Recommandation |
|---|---|
| DR-01 Pureté | `pure def` facultatif et vérifié (mot déjà réservé, aucun programme cassé) |
| DR-02 Types algébriques et traits | `enum` et `struct` en 0.2, traits en 0.3 |
| DR-03 Conversions et chaînes | fonctions explicites et vérifiées (`int_to_float`, `float_to_string`, `concat`…) |
| DR-04 `break`/`continue` | oui, limités à la boucle englobante |
| DR-05 Bit à bit | fonctions sur UInt et littéraux `0x`/`0b` ; opérateurs plus tard si besoin |
| DR-06 Tableaux | `Array[T]` par valeur, bornes vérifiées, comptage de références |
| DR-07 Modules | un fichier égale un module, `import`, visibilité `pub` (0.3) |
| DR-08 Contrats | `requires`/`ensures` vérifiés à l'exécution d'abord ; 4 statuts ; Unsafe après la FFI |
| DR-09 IR | produite en fin de passe 5, avant LLVM, sans septième passe |
| DR-10 Outillage | tomfmt sans configuration, `--manifest` |
| DR-11 Erreurs | Result et erreurs fatales, sans exceptions |
| DR-12 Petites décisions | exposant des flottants, nom « TOM », identifiants de tests, colonne de statut des mots-clés |

## 6. Rapports

| Fichier | Contenu |
|---|---|
| `LANGUAGE_SPEC_GAPS.md` | index des 55 constats ; domaines A (identité) et K (outillage) détaillés |
| `LEXICAL_SPEC.md` | domaine B |
| `GRAMMAR_REVIEW.md` | domaine C |
| `TYPE_SYSTEM_REVIEW.md` | domaines D et E |
| `SEMANTICS_REVIEW.md` | domaines F et G |
| `STDLIB_REVIEW.md` | domaine H |
| `COMPILER_PIPELINE.md` | domaines I et J, avec la table de correspondance des six passes |
| `TEST_PLAN.md` | existant, ajouts, matrice de frontière, tests à écrire après décision |
| `DECISIONS_REQUIRED.md` | DR-01 à DR-12 |
| `IMPLEMENTATION_ROADMAP.md` | P1 (fait) et P2 (après décisions) |
