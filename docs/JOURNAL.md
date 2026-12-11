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

## 2026-12-09 — Jalon 0.3 (spécification)

Commit aa0afad : `grammar.ebnf` (révision 0.3), `types.toml` (0.3.0),
`stdlib-api.toml` (prélude 0.3), `diagnostics.toml` (TOM-TYPE-014,
TOM-NAME-005, TOM-PARSE-008, TOM-LINT-005 en `proposed`), `error-model.md`
(DR-11, formalisation sans règle nouvelle), `OPEN_DECISIONS.md` (OD-007
ratifié par l'humain : crochets après le nom, arguments explicites,
monomorphisation), `docs/milestones/0.3-plan-tests.md` (plan de tests
LEX-113, PARSE-126 à 141, TYPE-032 à 061, RUN-036 à 076, LINT-006/007 et
programme de démonstration : petit interpréteur d'expressions),
`docs/COMPILER.md` (section « Conception 0.3 »). `keywords.txt` dit déjà
`enum` / `struct` / `for` actifs : `make test` s'arrête alors sur
`check_keywords.sh` (attendu, première modification de code du parser).

## 2026-12-09 — Jalon 0.3 (parser)

Commit e1b3db4 : `enum` / `struct` (déclarations, variants avec 0..n
charges, champs), génériques (`def f[T]`, `struct Pile[T]`, `enum ...[T]`,
appel `f[T](x)` tranché par anticipation sur le segment entre crochets
contre l'indexation `a[i]`), littéraux de tableau, motifs étendus
(variant, struct positionnel, imbriqués, littéraux, `_`), `for` basculé
en mot-clé actif dans le lexer et retiré de la liste `PARSED_ONLY` de
`check_keywords.sh` (le check redevient vert). `tomc fmt` couvre les
nouvelles constructions (FMT006–008 : enum/struct, générique/tableau,
match étendu ; idempotence et AST identique avant/après). Tests :
lexer L113, parser P126–P141 (16 cas), migration P123 (branche
inaccessible : TOM-TYPE-012 → TOM-LINT-005).

## 2026-12-09 — Jalon 0.3 (types)

Commit b9d4fc5 : table des types internés étendue (`ARRAY`, `USER`,
`TYPE_PARAM`) ; resolver (types utilisateur visibles dans tout le
fichier, noms de variants uniques dans tout le fichier, TOM-NAME-005 ;
paramètre de type minuscule → TOM-TYPE-015, alloué) ; typecheck (enum /
struct / `Array[T]` / génériques / `match` étendu avec exhaustivité
conservative TOM-TYPE-011 et motif invalide TOM-TYPE-012 ; appel
générique sans crochets ou de mauvaise arité → TOM-TYPE-014 ;
constructeur générique déduit du type attendu, sinon TOM-TYPE-009 ;
récursion directe par valeur refusée TOM-TYPE-001 ; `==` refusé sur
enum, struct et `Array` TOM-TYPE-001) ; prélude (`array_new[T]()`,
`array_len[T]()`, `array_push[T]()`, purs). Diagnostics TOM-TYPE-014,
TOM-NAME-005, TOM-PARSE-008, TOM-LINT-005, TOM-TYPE-015 passés à
`registered`. Tests : K032–K068 (dont cas supplémentaires TYPE-062 à
068 : affectation champ/indice immuable TOM-MUT-001, égalité
TOM-TYPE-001, prélude sans crochets TOM-TYPE-014, arité d'annotation
TOM-TYPE-006, récursion directe TOM-TYPE-001, récursion indirecte
acceptée).

Divergences spec/code consignées (code gardé tel quel, à trancher par
le coordinateur à la clôture) : indexation d'un non-`Array` →
TOM-TYPE-006 (la spec disait TOM-TYPE-001) ; arité en annotation
générique (`Pile[Int, String]`) → TOM-TYPE-006 (et non TOM-TYPE-014,
réservé aux appels/constructeurs).

## 2026-12-09 — Jalon 0.3 (codegen)

Commit 9d319db : monomorphisation par re-dérivation (substitution à la
volée, file de travail avec déduplication, cap 1024 spécialisations,
`exit(70)` si dépassé ; typedefs en ordre topologique) ; layout C
(`enum` = tag + union, `struct` = champs dans l'ordre, `Array[T]` /
`String` = en-tête à compteur) ; comptage de références et copie à
l'écriture (`tom_arr_detach`, retain profond, release des variables
nommées) ; `match` étendu abaissé en chaîne `if` / `else if` ;
`for x in tableau` (tableau et longueur figés à l'entrée) ; `array_push`
rend un nouveau tableau. Correctif de bug bloquant : `r.tparams` remis
à NULL avant le parcours des corps — un appel générique récursif ou une
annotation `x: T` dans un corps générique était rejeté en TOM-NAME-001
(`compiler/resolver/resolver.c`, `r.tparams = NULL` déplacé après le
parcours des corps). Démonstration : `examples/interpreteur/main.tom`
(`enum Op` / `enum Expr` avec `Bin(Op, Array[Expr])`, `struct Binding`,
`tete[T]`, `eval` avec `match` imbriqué ; affiche 50, code 0). Différentiel
mis à jour (`scripts/fuzz_compiler.py` : tableaux, indexation,
affectation indexée, `for`, `array_new` / `len` / `push`, enum/struct,
`match` étendu, appels génériques). Tests RUN X036–X076 (dont X072–X076
pour l'interpréteur).

## 2026-12-09 — Jalon 0.3 livré (clôture)

Amendements de spec (décision du coordinateur, code gardé tel quel) :
indexation d'un non-`Array` → TOM-TYPE-006 (spec/types.toml,
diagnostics.toml, plan-tests TYPE-051 / K051) ; arité en annotation
générique → TOM-TYPE-006, TOM-TYPE-014 réservé aux appels/constructeurs
(types.toml [generics] `annotation_rule`, diagnostics.toml, plan-tests
TYPE-066 / K066 ajouté au §6). Documentation : `spec/STATUS.md`
(jalon 0.3 livré), `docs/COMPILER.md` (titre 0.3, divergences tranchées,
limites 0.3, tableau de vérifications à 536 PASS),
`docs/milestones/0.3.md` (rapport de jalon), journal (étapes spec /
parser / types / codegen ci-dessus).

Gates : `make CC=gcc test` 536 PASS, `make CC=clang test` 536 PASS
(clang 18.1.3), `make sanitize` 536 PASS, `make fuzz` vert (lexer
3 000 entrées, parser volet A 1 500 + volet B 300 paires, différentiel
500 programmes, 0 échec, graine 20261209 ; 21 programmes terminés
normalement, 479 arrêtés par une erreur d'exécution — comparaison des
diagnostics), `make pdf` 7 PDF régénérés, exit 0. Démonstration :
`examples/interpreteur/main.tom` affiche 50, code 0.

Incident d'environnement : VM reconstruite pendant la clôture — clang
18.1.3 et reportlab disparus (polices DejaVu core présentes, extra
absente : `make pdf` échouait sur DejaVuSans-Oblique.ttf manquante).
Réinstallés depuis le cache apt local (`dpkg -i` clang-18 et
dépendances ; `libclang-rt-18-dev` retiré, ses dépendances 32 bits
incompatibles avec la libc 2.39-0ubuntu8.12 ; libpfm4, libobjc4 +
libgc1, libobjc-13-dev, libncurses-dev, libxml2-dev, libz3-dev,
python3-pygments ; `apt-get install -f` avait d'abord supprimé
clang au lieu de le réparer, réinstallé ensuite par `dpkg -i` ;
état dpkg final : 0 paquet non configuré), reportlab 5.1.3 via pip
(`--break-system-packages`), `fonts-dejavu-extra` 2.37-8 via apt.
Un premier `make CC=clang test` avant réinstallation donnait 2 échecs
d'outillage (clang introuvable) et 451 PASS côté gcc : cause
environnementale, pas le code — après réinstallation, 536 PASS des
deux côtés.

Restes connus (voir `docs/milestones/0.3.md`) : contrôle de l'oracle
différentiel par mutation non rejoué pour le 0.3 ; sources des PDF non
mises à jour pour le contenu 0.3 ; égalité structurelle reportée ;
noyau SYBIL toujours placeholder.

Rapport : docs/milestones/0.3.md. Archive :
~/workspace/your_files/TOM-Developer-Kit-0.3.zip.
Prochain jalon : 0.4 Contrats (DR-08).

## 2026-12-09 — Jalon 0.4 Contrats (DR-08) : implémentation et clôture

Spécification (3add2d1, amendement constructeurs génériques d8b2551) :
`spec/contracts.toml` (source de vérité), `spec/grammar.ebnf` rév. 0.4,
`spec/types.toml` [contracts], `spec/diagnostics.toml` 0.4.0
(TOM-PARSE-009, TOM-TYPE-016/017/018, TOM-RUN-011, TOM-VERIFY-002
`proposed` → `registered`), `spec/cli.toml` (`check --contracts`),
`spec/error-model.md` §5, `spec/keywords.txt` (`requires` / `ensures`
actifs). Implémentation : lexer 59a3089, parser 0c57af4, typage
248d033, vérificateur/prouveur R1/R2/R3 + rapport `check --contracts`
004017f, codegen/runtime (TOM-RUN-011) 0ad8645, 93 cas de tests 0e01220,
différentiel + protocole de mutation 16fbfdf, correctifs 42c5a33
(`tom_result` lié seulement si les `ensures` le mentionnent), e8ee825
+ b800570 (B001 supprimé, double emploi avec X058), dd6f957
(STATUS/COMPILER), b9187a5 (retrait de `docs/proposals/` de l'index).

Clôture : re-vérification complète des gates sur l'arbre final ;
protocole de mutation du prouveur re-joué (`/tmp/mutate_prover.py`,
`/tmp/mutation-report.txt`) ; contrôle de l'oracle différentiel re-joué
(`/tmp/oracle_control.py`, `/tmp/oracle-report.txt`) ; amendements de
spec/docs ; piège C033 (RUN-137) ajouté ; références B001 retirées ;
7 PDF régénérés.

Gates : `make CC=gcc test` 691 PASS (lexer 51, parser 87,
compilateur 207, contrats 35, lint 13, fmt 43, outillage 240,
manifeste 15), `make CC=clang test` 691 PASS (clang 18.1.3),
`make sanitize` 691 PASS, `make fuzz` vert (lexer 3 000 entrées,
parser volet A 1 500 + volet B 300 paires, différentiel 500
programmes, 0 échec, graine 20261209), `make pdf` exit 0 (7 PDF).
Compilation propre gcc : 33 s ; `tomc` 878 888 octets.

Critère de sortie : aucun faux PROVED sur le corpus de pièges
(19 pièges, RUN-137 ajouté en clôture). Protocole de mutation :
13/15 détectées ; R3(c) non détectée mais justifiée (masquage sain
par construction, clés = identifiants de symboles) ; R3(e) sans cible
(aucun fait extrait des motifs de `match`). R2(b) (UInt traité comme
Int) désormais détectée grâce à C033 (faux PROVED par fausse
vacuité). Oracle différentiel : 3/3 bugs injectés détectés
(`requires` supprimé, borne d'indexation non vérifiée, copie à
l'écriture remplacée par un partage ; 200 programmes, graine
20261209).

Divergences réglées en clôture (spec amendée, code inchangé) :
TYPE-082 `ensures result == Some(1)` → TOM-TYPE-006 (K019/K021) ;
C006 / C022 / RUN-082 tels que libellés dans le plan mal typés
(TOM-MUT-001 / TOM-TYPE-001), formes bien typées consignées dans le
plan ; message P150 « non supporté en 0.3 » conservé tel quel
(limite connue) ; règles [R2, R3] de C003 expliquées (la sortie
`return 0` est prouvée par la liaison `result == 0`, fait R2, pas
par R1).

Incident de manipulation : `git add -A` a indexé
`docs/proposals/DR-13-monades.md` (travail parallèle DR-13, hors
périmètre) dans 59a3089 ; retiré par `git rm --cached` en b9187a5 —
historique non réécrit, fichier sur disque intact et non suivi.

Incident d'environnement : `make pdf` en échec, reportlab absent
(VM reconstruite depuis la clôture 0.3) ; réinstallé (reportlab
5.1.3 via pip `--break-system-packages`) et police
DejaVuSans-Oblique.ttf absente ; réinstallée depuis le cache apt
local (`dpkg -i fonts-dejavu-extra_2.37-8_all.deb`). Deux lignes de
code des sources PDF dépassaient 90 caractères (TOM_04 ligne 14,
99 caractères ; lignes `make test` après l'ajout de « contrats ») ;
raccourcies. Clang 18.1.3 était présent (pas de réinstallation).

Restes connus (voir `docs/milestones/0.4.md`) : message P150 ;
mutation R3(c) non détectée mais justifiée ; R3(e) sans cible ;
temporaires jamais libérés (hérité du 0.3) ; égalité structurelle
reportée ; noyau SYBIL toujours placeholder ; non testé sous
Windows. Les 6 questions ouvertes du plan §9 restent ouvertes pour
l'humain.

Rapport : docs/milestones/0.4.md. Archive :
~/workspace/your_files/TOM-Developer-Kit-0.4.zip.
Prochain jalon : 0.5 (traits / lambdas ; DR-13 monades ratifiée,
option B). Le jalon 0.5 n'est pas commencé ici.

## 2026-12-09 — Jalon 0.5 livré (modules, stdlib, traits)

Spec d'abord : OD-068 (DR-13 ratifiée par Thomas), OD-069 (contrats,
délégation), OD-070 à OD-073 (formes de détail, délégation — autonomie
complète accordée par Thomas le 2026-12-09), puis OD-074 (slice/UTF-8)
et OD-075 (secours racine projet) pendant l'implémentation.

Livré : pilote multi-modules (`compiler/driver/program.c`, chargeur
d'imports, `tom.toml`, `tomc test`), resolver/typecheck/backend
multi-unités (fermetures `{call, env}`, traits, égalité structurelle
`tom_eq__*`), stdlib en TOM embarquée (`std.text`, `std.collections`,
`std.io`, `std.time`), 8 primitives runtime. Critère de sortie :
`examples/modules/` s'exécute ; `tomc test tests/projet` : 18 PASS.

Correctifs notables : helpers retain/release des types prédéfinis à
compteur émis par le codegen (bug latent depuis le 0.1 : lier
`stdin_read_line()` à un `let` ne liait pas) ; méthodes de trait
distinguées par le type cible dans les noms C ; `(void)` sur les
liaisons de motifs non lues (C strict) ; portabilité clang
(déclaration après étiquette, `realpath`).

Gates : 765 PASS sous gcc, clang et ASan/UBSan ; fuzz 3 000 + 1 500 +
300 + différentiel 500, 0 échec ; PDF régénérés. Migrations :
K018 (scindé), K021, K064 (RUN), K082 (ACCEPT), C029 (usage 0.5.0),
manifeste (version 0.5.0). Nouveaux corpus : X105–X110, K093–K104,
M001–M006, C034–C036, FMT010.

Rapport : docs/milestones/0.5.md. Archive :
~/workspace/your_files/TOM-Developer-Kit-0.5.zip.
Prochain jalon : 0.6 (arbitrage opérations fonctionnelles DR-13 /
IR/LLVM à son démarrage).

## 2026-12-09/10 — Jalon 0.6 : opérations fonctionnelles, IR, LLVM, FFI

Gouvernance : autonomie complète accordée par Thomas le 2026-12-09 au
soir — les points ouverts sont décidés par Muse selon les
recommandations documentées, mention « décidé par Muse, sur
délégation de Thomas » dans spec/OPEN_DECISIONS.md.

Spec d'abord (commit 484485b) : OD-076 (arbitrage du conflit de
feuille de route signalé par DR-13 §8 : le 0.6 livre les opérations
fonctionnelles PUIS l'IR/LLVM ; forme des opérations = fonctions
génériques du prélude nommées par type), OD-077 (TOM-IR en fin de
passe 5, format spec/ir.md, commande `tomc ir` ; le backend C11
continue de consommer l'AST — divergence assumée), OD-078 (backend
LLVM : runtime C compilé en bitcode, ABI calquée sur les typedef du
runtime), OD-079 (FFI/Unsafe : `unsafe module`, `extern def`, blocs
`unsafe:`, types scalaires seulement, TOM-PARSE-011,
TOM-TYPE-021/022/023, TOM-BUILD-004).

Livré en quatre parties coordonnées :
- A (opérations DR-13) : 11 builtins du prélude, substitution
  générique portée à 3 paramètres de type, helpers C11 spécialisés ;
  lois des monades testées par propriétés (X117–X119) ; différentiel
  Python étendu, oracle contrôlé par mutation.
- B (IR) : compiler/ir (~2 900 lignes, port de la logique de codegen),
  `tomc ir`, 25 tests de conformité (I001–I015, stabilités).
- C (LLVM) : compiler/backend_llvm (~3 200 lignes) consommant l'IR
  textuelle canonique ; runtime en bitcode (parade `-Dstatic=
  -Dinline=` validée par test éclair du coordinateur : sans elle, le
  bitcode du runtime est vide et llvm-link ne lie pas) ; parité
  différentielle : 25/25 programmes du corpus dédié et 119/119
  programmes RUN du corpus compilateur, stdout/stderr/code identiques.
- D (FFI/Unsafe) : lexer/parser/resolver/typecheck, C11 (symbole
  verbatim), IR (en-tête extern), LLVM (déclarations depuis
  l'en-tête) ; harnais FFI bout en bout sur les deux backends ;
  check_keywords redevient vert.

Gates de clôture : voir docs/milestones/0.6.md (873 PASS avant bump
de version ; totaux finaux dans le rapport). Rapport :
docs/milestones/0.6.md. Archive :
~/workspace/your_files/TOM-Developer-Kit-0.6.zip.
Prochain jalon : 1.0 (auto-hébergement), puis ZÊTA en touche finale.

## 2026-12-10 — Jalon ZÊTA livré (tomc 1.1.0)

Système de calculs composables et contextualisés, selon le cahier
des charges en 18 parties et l'audit de phase 1. Les 12 décisions
D-01 à D-12 sont tranchées selon les recommandations de l'audit
(OD-082 à OD-093), par Muse, sur délégation de Thomas (autonomie
complète accordée le 2026-12-09).

Livré : spec/zeta.md ; déclarations `zeta` (un paramètre, clauses
`context`/`effects` en tête de corps) ; compositions `>>` et `>>?`
(précédence 25, règle flat_map DR-13 — correction en cours de
jalon : pas d'imbrication quand l'étape de droite rend déjà la
monade, X135) ; déclarations `chain` ; exécution `run(...)` à
injections nommées ; contextes fusionnés (TOM-TYPE-026) ; effets
vérifiés statiquement (TOM-TYPE-024) ; abaissement statique sur
les deux backends (parité P18, snapshot IR I017) ; trace
`--zeta-trace` (C11) ; graphe `--zeta-graph dot|json` ;
facultativité prouvée (aucun symbole tom_zeta dans le C d'un
programme classique) ; 10 exemples examples/zeta-* ; std.text
gagne to_lower_ascii.

Point de vigilance : le mot-clé `chain` (D-08) a obligé à renommer
une variable locale de selfhost/codegen.tom en `chaine` ; la
chaîne d'amorçage stage2.c ≡ stage3.c reste verte. tomc-sh rejette
les programmes Zêta proprement (hors TOM-SH, D-12).

Mesures : chaînes de 3/10/50 étapes, 2M itérations — surcoût de
l'abaissement indiscernable du bruit face aux appels de fonctions
directs (voir docs/milestones/zeta.md).

Gates : make test gcc et clang verts (1 073 contrôles sous gcc),
sanitize et fuzz verts, PDF régénérés. Rapport :
docs/milestones/zeta.md. Archive :
~/workspace/your_files/TOM-Developer-Kit-ZETA.zip. Statut :
Testée (Linux).

## 2026-12-10 — Correctif 1.1.1 : chemin d'écriture IR / backend LLVM

Défaut découvert par le portage SYBIL (repro minimal
`tests/repro-llvm-ctx.tom` de SYBIL, devenu P19) : le backend
LLVM rejetait tout programme écrivant à travers un champ tableau
d'un struct copié. Diagnostic : trois défauts de l'émetteur IR
(passe 5), dont le chemin d'écriture ne reproduisait pas la
discipline du backend C11 — (1) étape MEMBER non finale sans
projection `get.field` (IR mal typée, TOM-BUILD-004) ; (2) aucun
détachement avant les projections d'index intermédiaires
(écritures en place dans des tableaux partagés) ; (3) ancienne
valeur libérée avant les détachements qui la retiennent
(corruption de tas sur l'idiome TT de SYBIL). Plus un défaut du
parseur de types de llvmgen (tirets des noms de modules refusés,
segfault au lieu de TOM-BUILD-004).

Correctifs à la racine dans compiler/ir/ir.c et
compiler/backend_llvm/llvmgen.c ; nouvelle instruction IR
`detach` (OD-094, spec/ir.md). Tests permanents : parité P19,
P20, P21 ; snapshot IR I018 nouveau, I007 régénéré (deux
`detach`). SYBIL TOM validé de bout en bout sous backend LLVM
(perft canoniques, UCI identique à la référence R, auto-jeu) ;
le binaire livré SYBIL-TOM reste le binaire C11. Rapport :
docs/milestones/1.1.1.md. Archive :
~/workspace/your_files/TOM-Developer-Kit-1.1.1.zip. Statut :
Testée (Linux).

## 2026-12-11 — 1.1.2 « Consolidation » (audit TOM Laboratory)

Suite à l'audit indépendant du livre/spec/compilateur et à la
feuille de route arrêtée par Thomas, version de cohérence sans
aucun changement de sémantique. Point 6 (critique) : double
libération des contextes ZÊTA à tableaux corrigée (retain dans
`zeta_leaf`, backend C11 ; LLVM démontré exempt), ASan silencieux
sur les deux backends, test permanent ctx-array. Point 7 :
`array_push` LLVM en O(1) amorti (reconnaissance du patron dans
llvmgen ; 20 000 poussées 6,186 s → 0,009 s, OOM 40 000 levé),
parité P22. Point 1 : graphe zêta conforme à §10.2 (étapes
objets, opérateur sortant, OD-095 ; DOT étiqueté ; `module` émis).
Points 2, 3, 4 et N1–N5 corrigés (formulations « première ligne
significative », catalogue stdlib balayé exhaustivement —
`to_lower_ascii` ajouté —, `run --link` documenté, `--help`
complété, livre §13.5/§15 actualisés, verify.py 189/189).
Point 8 exclu par décision (OD-053, chantier 1.2). Amorce TOM
Conformance : `make conformance` (suite + schéma §10.2, ASan
LLVM, canari push, exemples du livre) — 4 PASS. Découverte au
passage : course dans le pilote du test des allumettes
(dernière sortie perdue sous charge), corrigée dans le pilote,
10 × 20 parties sans échec. Portes : gcc et clang 1 092
contrôles 0 FAIL chacun, sanitize et fuzz verts, point fixe
stage2.c ≡ stage3.c maintenu, 7 PDF régénérés. La chaîne LLVM
18.1.3 a été reconstruite depuis le cache apt local (VM
remplacée pendant le chantier). Rapport :
docs/milestones/1.1.2.md. Statut : Testée (Linux).
