# Audit TOM 0.1 — Feuille de route d'implémentation

Principe (phase 5 de la mission) : une priorité à la fois. Chaque priorité est livrée avec ses tests et sa documentation, et toute la suite doit passer avant d'attaquer la suivante.

## P1 — Corrections sans nouvelle sémantique (réalisées pendant l'audit)

Les corrections retenues remplissent trois conditions :

- elles font respecter une règle **déjà ratifiée** ;
- ou elles corrigent un texte erroné ;
- ou elles ajoutent un outil consultatif qui ne change pas ce que `check`, `build` et `run` acceptent ou produisent.

Elles ne demandent donc pas de décision.

| # | Travail | Constat | Justification | État |
|---|---|---|---|---|
| P1.1 | Épuisement de pile → TOM-RUN-007, code 101 (gestionnaire SIGSEGV sur pile alternative, POSIX) | AUD-SEM-001 | règle ratifiée « erreur d'exécution = message + code 101 » | fait |
| P1.2 | Aide de TOM-TYPE-007 alignée sur OD-065 | AUD-TYPE-007 | texte faux | fait |
| P1.3 | `fork`/`execvp` au lieu de `system()` ; nom de fichier C fixe dans le répertoire temporaire | AUD-BACK-003, AUD-BACK-004 | robustesse, reproductibilité ; aucun changement observable | fait |
| P1.4 | `tomc lint` : TOM-LINT-001 à TOM-LINT-004 | AUD-TOOL-002 | OD-032 (lint ratifié), mission (tomlint) | fait |
| P1.5 | Labels secondaires (TOM-NAME-002, TOM-NAME-003) | AUD-TOOL-003 | référentiel §4.3 ; champ JSON existant | fait |
| P1.6 | Tests : pile (X025, X026), lint (10 cas), reproductibilité, C produit en mode strict, exécution sans shell (82 contrôles) | AUD-SEM-001, AUD-BACK-003 à 005 | couverture | fait |
| P1.7 | Suppression de `scripts/__pycache__` | AUD-TOOL-006 | hygiène | fait |

Chaque point est reporté dans `spec/diagnostics.toml` (nouveaux codes), `spec/cli.toml` (commande `lint`), `docs/COMPILER.md` et les PDF.

## P2 — Après ratification des décisions (non commencé)

L'ordre proposé minimise les retouches. Chaque élément touche les six passes, sauf mention contraire.

1. **DR-04** `break`/`continue` : parser, typage (`stmt_returns`), lowering. Environ 1 jour.
2. **DR-03** conversions et chaînes : prélude et runtime uniquement. Environ 1 jour.
3. **DR-01** `pure def` : parser, typage. Environ 1 jour.
4. **DR-12** petites décisions : lexer (exposant), `keywords.txt`, identifiants de tests.
5. **DR-10** conservation des commentaires (lexer), puis tomfmt et `fmt --check`, puis `--manifest`.
6. **DR-02** `enum`/`struct` et `match` étendu : grammaire, résolution, typage, layout C. Le plus gros chantier de la 0.2.
7. **DR-06** `Array[T]`, `for`, comptage de références, TOM-RUN-006.
8. **DR-08** `requires`/`ensures` RUNTIME_CHECKED, rapport d'obligations dans la passe 5.
9. **DR-07** modules (0.3), **DR-09** IR, puis LLVM.

## Règles de livraison pour chaque priorité

- Mettre à jour d'abord la spécification maîtresse (`spec/*`). Le code vient ensuite, puis les tests et la documentation.
- Les tests de conformité découlent de la spécification (`TEST_PLAN.md` §4) et sont écrits avant le code.
- `make test`, `make sanitize` et le fuzzing différentiel doivent tous passer.
- Régénérer les PDF (`make pdf`, qui vérifie aussi les exemples du code).
- Ne jamais présenter une fonctionnalité comme implémentée sur la seule foi d'un document.
