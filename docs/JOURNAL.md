# Journal de la mission TOM 0.1 → 1.0

Coordinateur : agent Muse. Dépôt canonique : `~/workspace/tom/TOM_Developer_Kit_0.1.0`.
Suivi : goal_c60eafa4a746 « Langage TOM 0.1 → 1.0 ».

## 2026-12-09 — Étape 0 : lecture, ratifications, baseline

Plan : lire la mission et l'audit, enregistrer les ratifications DR-01 à DR-12,
vérifier la baseline et l'écart 219/253, initialiser git, extraire le PDF de
feuille de route et vérifier s'il ajoute des projets de test.

Fait :
- Lecture intégrale de `AGENT_MISSION.md`, `spec/STATUS.md`,
  `spec/OPEN_DECISIONS.md`, `docs/audit/AUDIT_SUMMARY.md`,
  `docs/audit/DECISIONS_REQUIRED.md`, `docs/audit/IMPLEMENTATION_ROADMAP.md`,
  `docs/audit/TEST_PLAN.md`.
- Ratifications DR-01 à DR-12 enregistrées dans `spec/OPEN_DECISIONS.md`
  (section « Ratifications du 2026-12-09 (DR-01 à DR-12) », mention
  « ratifié par l'humain ») et fiches OD-004, OD-005, OD-006/OD-041, OD-007,
  OD-012/OD-015/OD-056, OD-014, OD-021, OD-052, OD-055, OD-057, OD-059
  mises à jour ; `spec/STATUS.md` mis à jour.
- Git initialisé dans le dépôt canonique : commit baseline 0.1.0 (`783cad5`),
  puis `.gitignore` (`build/` hors suivi, `b617722`).
- Baseline vérifiée : `make CC=gcc test` = 219 PASS (47 lexer, 55 parser,
  59 compilateur, 10 lint, 48 outillage), exit 0.
- Écart 219/253 élucidé : `scripts/check_tooling.sh` saute les contrôles
  clang quand clang est absent. `apt-get install clang` a fonctionné
  (clang 18.1.3 installé) ; `make CC=clang test` = **253 PASS**
  (outillage 82). L'hypothèse « clang absent » est confirmée ; les tests
  clang sont désormais verts, pas seulement supposés.
- PDF de feuille de route extrait (`pdftotext`) : 14 projets de test
  PRJ-01 à PRJ-14, absents de `AGENT_MISSION.md`. Ils sont intégrés au plan
  comme corpus de validation (0.2 : PRJ-01, PRJ-02, PRJ-04 ; 0.3 : PRJ-03,
  PRJ-05 à PRJ-08 ; 0.5 : PRJ-09 à PRJ-14). Signalé dans `spec/STATUS.md`.
- `CAHIER-DES-CHARGES-0.2-0.4.md` fourni dans le même lot concerne le
  projet R-Compiler, pas TOM : sans effet sur cette mission.

Tests : gcc 219/219, clang 253/253.
Prochaine étape : jalon 0.2, dans l'ordre DR-12, DR-04, DR-03, DR-01, DR-05, DR-10.
