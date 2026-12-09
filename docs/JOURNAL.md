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

## 2026-12-09 — Jalon 0.2 (en cours)

Ordre suivi : DR-12, DR-04, DR-03, DR-01, DR-05, DR-10.

DR-12 (commit e0e3212, avec DR-04) : exposant flottant après partie
fractionnaire seulement (`1.0e-9` oui, `1e3` refusé, TOM-LEX-006) ; `for` en
`parsed-only` dans keywords.txt. Reste : champ `alias` (voir ci-dessous).

DR-04 (commit e0e3212) : `break`/`continue` (TOM-PARSE-007 hors boucle) ;
`while true` + break n'est plus divergent (typage et lint) ; codegen un pour
un. Tests : parser 58, compilateur 63, lint 11.

DR-03 (commit a21a5ec) : 10 conversions et fonctions de chaînes
(int_to_float, float_to_int, int_to_uint, uint_to_int, float_to_string,
uint_to_string, bool_to_string, concat, byte_len, parse_float) ; TOM-RUN-009.
float_to_string = plus courte représentation qui relit la même valeur.
Compilateur 68 PASS. Différentiel : 200 programmes, graine 20261209,
0 échec. Oracle contrôlé par mutation : break remplacé par `;` dans le
codegen → 3 échecs / 100 détectés (probabilité break boostée).

DR-01 (commit 08b3a28) : `pure def` (`[pub] [pure] def`), TOM-TYPE-013,
vérification nominale transitive par site d'appel. Classification des
builtins : impurs — stdout_write, stdin_read_line, random_int ; purs — tous
les autres, y compris arg, arg_count, assert. `pure def main` admise.
Tests : parser 59, compilateur 72 PASS.

DR-05 (commit 7c10d0e) : bit_and/or/xor/not, shl, shr sur UInt ;
littéraux 0x/0b (casse mixte, `_` entre chiffres) ; 0o toujours refusé ;
décalage ≥ 64 → TOM-RUN-010. Deux bogues corrigés en cours de route :
lex_based utilisait L->pos déjà avancé (valeur 0 et mauvaise aide).
Tests : lexer 48, compilateur 76 PASS. Différentiel : 200 programmes,
graine 20261209, 0 échec.

DR-12 (fin, commit d3a88b3) : champ `alias = "<PHASE>-<NNN>"` dans chaque
[[case]] des manifest.toml (149 alias) ; L015_hex_bin renommé L024 (L015
déjà pris par les chaînes) ; aucun doublon d'id.

Allumettes (commit d3a88b3) : main.tom réécrit avec `while true` + break
(boucle principale et saisie) et conversions (pourcentage restant via
int_to_float / float_to_string). Joueur automatique
scripts/joueur_allumettes.py : dialogue avec le binaire, coups valides et
invalides, vérification du tas, du pourcentage et du vainqueur ;
600 parties, 0 échec ; branché dans run_compiler_tests.sh (20 parties).

DR-10 (en cours, délégué à deux sous-agents) : (a) commentaires conservés
dans le lexer (tom_lex_with_comments, TomComment/TomCommentList) — fait et
vérifié (lexer 48 PASS) ; (b) `tomc fmt` + `fmt --check` (module
compiler/fmt, AST + commentaires, idempotence, AST identique avant/après) ;
(c) SHA-256 pur C11 + `tomc build --manifest` (JSON déterministe).

Décisions d'interprétation (à signaler au parent dans le rapport de jalon) :
TOM-RUN-009 dédié aux conversions, TOM-RUN-010 aux décalages (un code par
classe d'échec) ; classification de pureté ci-dessus ; 2e paramètre de
shl/shr : UInt ; bool_to_string = « true »/« false » ; exposant : point
obligatoire, `_` admis ; identifiants de tests : champ alias.

## 2026-12-09 — Jalon 0.2 livré

DR-10 (commit 4027dfa, deux sous-agents) : commentaires conservés dans le
lexer (tom_lex_with_comments, TomComment/TomCommentList, flux de tokens
inchangé) ; `tomc fmt` / `fmt --check` (module compiler/fmt, AST +
commentaires, idempotent, AST identique avant/après, 23 contrôles) ;
SHA-256 pur C11 + `tomc build --manifest` (JSON déterministe, commande C
normalisée, 15 contrôles check_manifest.sh). `tomc fmt` ne fait que lex +
parse ; manifeste seulement après un build réussi.

Corrections révélées par les gates (commit a00d136) : tomlex --format json
émettait le littéral `inf` (JSON invalide) pour un flottant débordé
(1.0e999, trouvé par fuzz_lexer itération 51) → chaîne "inf", test de
non-régression dans run_lexer_tests.sh (lexer 49 PASS) ; build_cc_command
passé aux ajouts bornés (cmd_append) après un refus -Wformat-truncation
sous ASan (-O1).

Gates : make CC=gcc test 334 PASS, make CC=clang test 334 PASS,
make sanitize 334 PASS, make fuzz vert (lexer 3 000, parser 1 500 + 300,
différentiel 500 programmes 0 échec), make pdf 7 PDF régénérés.
Joueur automatique : 600 parties, 0 échec.

Incident : VM reconstruite pendant le jalon — clang, reportlab et polices
DejaVu disparus ; réinstallés depuis le cache apt local (dpkg -i, paquets
32 bits incompatibles retirés, 0 paquet non configuré), reportlab 5.1.3 via
pip, fonts-dejavu-core + extra 2.37-8 téléchargées. apt-get direct bloqué
par le verrou du rejeu d'intention système (PID 966).

Rapport : docs/milestones/0.2.md. Archive :
~/workspace/your_files/TOM-Developer-Kit-0.2.zip.
Prochain jalon : 0.3 Données.
