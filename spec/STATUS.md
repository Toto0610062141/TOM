# État de la spécification TOM

Révision 2026-12-09 (audit T0 et ratifications, voir `OPEN_DECISIONS.md`).

## Préséance des sources (OD-061, ratifié)
1. Décision explicitement ratifiée dans `OPEN_DECISIONS.md`.
2. Fichiers `spec/` (une fois ratifiés).
3. PDF TOM_01 à TOM_06.
4. Annexes et volumes 1.1.
5. Spécification 1.0, Manuel édition 1, Bibliothèque consolidée.
6. Grand Manuel (historique).

Les PDF contiennent des incohérences connues : voir `docs/ERRATA_PDF.md`.

## Direction déjà établie
- Int et UInt : 64 bits ; Float : IEEE-754 binary64.
- UTF-8 / Unicode ; extension `.tom`.
- `let` immuable ; `let mut` réassignable.
- `Option[T]`, `Result[T,E]` et propagation `?`.
- Indentation significative, quatre espaces, `:` ouvre un bloc ; ni accolades ni `;`.
- Backend bootstrap C11, LLVM ensuite.
- Six passes logiques : lexer, parser, resolver, type checker, verifier, backend.

## Ratifié le 2026-12-09
- Fonctions déclarées par `def` (OD-016) ; `fn` et `function` réservés.
- Compilateur de bootstrap écrit en C11 (OD-055).
- Portées (OD-044, OD-045) : redéclaration dans une même portée = erreur, masquage = avertissement ; fonctions visibles dans tout le fichier, liaisons locales après leur déclaration.
- Comportements du lexer et du parser documentés dans `docs/LEXER.md` et `docs/PARSER.md` (OD-062, OD-063).
- Table de priorité des opérateurs du sous-ensemble 0.1 (OD-003, `operators.toml`).
- Règles lexicales et syntaxiques du sous-ensemble 0.1 : OD-017 à OD-035, OD-037, OD-054 (`grammar.ebnf`, `keywords.txt`, `diagnostics.toml`).

- Typage et exécution du sous-ensemble 0.1 (OD-001 partiel, OD-002, OD-010, OD-014, OD-038 à OD-043, OD-046 à OD-051, OD-053, OD-058) : erreur d'exécution = code 101 ; Result ignoré = avertissement.

## Ratifié le 2026-12-09 — DR-01 à DR-12 (décisions de l'audit, ratifiées par l'humain)

Voir `spec/OPEN_DECISIONS.md`, section « Ratifications du 2026-12-09 (DR-01 à DR-12) ».

- DR-01 (option A) : `pure def`, pureté sur option, vérifiée (TOM-TYPE-013) — 0.2.
- DR-02 (option A) : `enum` et `struct` en 0.3, traits en 0.5 ; `match` étendu — 0.3 / 0.5.
- DR-03 (option A) : conversions et fonctions de chaînes explicites, vérifiées — 0.2.
- DR-04 (option A) : `break` et `continue` (TOM-PARSE-007 hors boucle) — 0.2.
- DR-05 (option B) : fonctions bit à bit sur UInt, littéraux `0x` et `0b` — 0.2.
- DR-06 (option A) : `Array[T]` par valeur, bornes vérifiées (TOM-RUN-008), comptage de références — 0.3.
- DR-07 (option A) : un fichier = un module, `import`, `pub` — 0.5.
- DR-08 (option A) : `requires`/`ensures`, vérifiés à l'exécution d'abord, quatre statuts — 0.4.
- DR-09 (option B) : IR produite en fin de passe 5 — 0.6.
- DR-10 (option A) : tomfmt sans configuration, `--manifest` — 0.2.
- DR-11 (option A) : `Result` et erreurs fatales, pas d'exceptions — formalisation 0.3 (`spec/error-model.md`).
- OD-007 (syntaxe des génériques) : ratifié par l'humain le 2026-12-09 — crochets après le nom (voir `spec/OPEN_DECISIONS.md`, section « Ratification OD-007 »).
- DR-12 : exposant des flottants, nom « TOM », identifiants de tests `<PHASE>-<NNN>`, colonne de statut dans `keywords.txt` — 0.2.

## Jalon 0.3 — spécification livrée le 2026-12-09 (implémentation à venir)

Spécification seule (agent de spécification) : `grammar.ebnf`,
`types.toml`, `stdlib-api.toml`, `diagnostics.toml`, `keywords.txt`,
`OPEN_DECISIONS.md` (OD-007), `error-model.md` (DR-11), `docs/COMPILER.md`
(conception 0.3) et `docs/milestones/0.3-plan-tests.md` (plan de tests et
programme de démonstration). Aucun code du compilateur n'est modifié à
cette étape ; les 7 suites de tests sont vertes (lexer 49, parser 59,
compilateur 77, lint 11, fmt 23, outillage 100, manifeste 15 = 334 PASS),
mais `make test` s'arrête sur `scripts/check_keywords.sh` — attendu :
`keywords.txt` (0.3) dit déjà `enum` / `struct` / `for` actifs alors que
la table du lexer (code 0.2) les marque encore réservés ; première
modification de code attendue de l'agent d'implémentation (voir
`docs/milestones/0.3-plan-tests.md` §10).

- OD-007 ratifié par l'humain le 2026-12-09 : génériques utilisateur,
  crochets après le nom (`def identite[T](x: T) -> T:`,
  `identite[Int](42)`, `struct Pile[T]:`, `enum ...[T]:`), arguments de
  type explicites obligatoires à l'appel (TOM-TYPE-014), paramètres de
  type capitalisés, aucune borne en 0.3, monomorphisation.
- DR-02 partie 1 : `enum` (variants avec 0..n charges positionnelles,
  constructeur = appel, variant sans charge utilisable nu) et `struct`
  (champs `nom: Type`, constructeur positionnel, accès `p.nom`) ;
  `match` étendu (motifs variant, struct positionnel, imbriqués,
  littéraux, `_`) ; exhaustivité par type ; bras redondant =
  avertissement TOM-LINT-005 (TOM-TYPE-012 ne couvre plus la branche
  inaccessible — migration des tests existants à prévoir).
- DR-06 : `Array[T]` par valeur (littéral `[1, 2, 3]`, `array_new[T]()`,
  `array_len[T]() -> Int`, `array_push[T]() -> Array[T]`), indexation
  `a[i]` (i: Int, hors bornes TOM-RUN-008), `for x in tableau`
  (liaison immuable, tableau et longueur figés à l'entrée), comptage de
  références et copie à l'écriture ; `array_get` retiré au profit de
  `a[i]` ; `array_len` rend `Int` (divergence avec l'ancien texte
  documentaire qui donnait `UInt`, consignée dans `stdlib-api.toml`).
- Chaînes au comptage de références (ferme AUD-SEM-003) ; littéraux
  immortels ; limite 0.3 : le compteur ne fait que croître pour les
  temporaires, la libération par décrément des variables nommées est à
  implémenter et à documenter comme limite si elle n'est pas complète.
- DR-11 : modèle d'erreur formalisé dans `spec/error-model.md` (deux
  familles, table TOM-RUN-001 à TOM-RUN-010, erreur d'exécution non
  rattrapable, contrats hors 0.3 → jalon 0.4).
- Nouveaux diagnostics (statut `proposed`, à passer à `registered` à
  l'implémentation) : TOM-TYPE-014, TOM-NAME-005, TOM-PARSE-008,
  TOM-LINT-005. Non alloués par décision : TOM-TYPE-015 (réutilisation
  de TOM-TYPE-011/012) et TOM-TYPE-016 (type inconnu : TOM-NAME-001 ;
  redéfinition : TOM-NAME-005). TOM-RUN-008 déjà `registered`.
- Programme de démonstration choisi (critère de sortie) : un petit
  interpréteur d'expressions (`enum Expr`, `struct`, `match` imbriqué,
  `Array`) — voir `docs/milestones/0.3-plan-tests.md` §9. Le noyau
  SYBIL de `examples/sybil-kernel` reste un placeholder (bitboards
  seuls : il exercerait moins de fonctionnalités 0.3).

## Jalon 0.2 livré le 2026-12-09 — langage utilisable (DR-12, DR-04, DR-03, DR-01, DR-05, DR-10)

- DR-12 : exposant flottant après partie fractionnaire ; `for` en `parsed-only` ; champ `alias = "<PHASE>-<NNN>"` dans chaque `[[case]]` des manifestes (149 alias, IDs du kit conservés).
- DR-04 : `break` / `continue` (TOM-PARSE-007 hors boucle) ; `while true` + break n'est plus divergent.
- DR-03 : conversions et fonctions de chaînes (`int_to_float`, `float_to_int`, `int_to_uint`, `uint_to_int`, `float_to_string`, `uint_to_string`, `bool_to_string`, `concat`, `byte_len`, `parse_float`) ; TOM-RUN-009.
- DR-01 : `pure def` (`[pub] [pure] def`), TOM-TYPE-013 ; impurs : `stdout_write`, `stdin_read_line`, `random_int` ; purs : tous les autres, y compris `arg`, `arg_count`, `assert`.
- DR-05 : `bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl`, `shr` sur UInt ; littéraux `0x`/`0b` (`0o` refusé) ; décalage ≥ 64 → TOM-RUN-010.
- DR-10 : commentaires conservés dans le lexer (`tom_lex_with_comments`) ; `tomc fmt` / `fmt --check` (forme canonique sans configuration, idempotent, AST identique avant/après) ; `tomc build --manifest` (JSON déterministe, SHA-256 du source, du C et du binaire).
- Critère de sortie : jeu des allumettes (`examples/allumettes`) réécrit avec `break` et conversions ; joueur automatique `scripts/joueur_allumettes.py` : **600 parties, 0 échec** (20 parties dans `make test`).
- `make CC=gcc test` : lexer 49, parser 59, compilateur 77, lint 11, fmt 23, outillage 100, manifeste 15 = **334 PASS**, exit 0.
- `make CC=clang test` : lexer 49, parser 59, compilateur 77, lint 11, fmt 23, outillage 100, manifeste 15 = **334 PASS**, exit 0 (clang 18.1.3 ; réinstallé depuis le cache apt local le 2026-12-09 après reconstruction de la VM — voir `docs/milestones/0.2.md`).
- `make sanitize` (ASan/UBSan) : **334 PASS**, exit 0.
- `make fuzz` : lexer 3 000 entrées 0 échec ; parser volet A 1 500 entrées 0 échec, volet B 300 paires 0 échec ; différentiel 500 programmes 0 échec (graine 20261209).
- Différentiel (`scripts/fuzz_compiler.py`, graine 20261209) : 200 programmes, 0 échec ; oracle contrôlé par mutation validé (3 échecs / 100 détectés).
- Rapport : `docs/milestones/0.2.md`. Archive : `~/workspace/your_files/TOM-Developer-Kit-0.2.zip`.

## Baseline vérifiée le 2026-12-09 (étape 0 de la mission 0.1 → 1.0)

- `make CC=gcc test` : lexer 47, parser 55, compilateur 59, lint 10, outillage 48 = **219 PASS**, exit 0.
- `make CC=clang test` : **253 PASS** (outillage 82) — clang 18.1.3 installé sur la VM le 2026-12-09 (`apt-get install clang`) ; l'écart 219/253 venait uniquement de l'absence de clang, qui faisait sauter les contrôles clang de `scripts/check_tooling.sh` (§1 et §3).
- Dépôt git initialisé dans le kit canonique : commit baseline 0.1.0, puis `.gitignore` (`build/` hors suivi).

## Implémentation

Compilateur complet du sous-ensemble 0.2 : `tomc` (voir `docs/COMPILER.md`).

Audit du 2026-12-09 (`docs/audit/`) : 55 constats, 12 décisions proposées (DR-01 à DR-12, **non ratifiées**). Corrections faites sans nouvelle sémantique : garde de pile (TOM-RUN-007), `tomc lint` (TOM-LINT-001 à 004, dont le lint d'OD-032), labels secondaires, pilote sans shell et builds reproductibles.

## À ratifier
Opérateurs bit à bit sous forme d'opérateurs (OD-004, reporté : fonctions en 0.2), wrapping explicite (OD-001), règle d'orphelin des traits (OD-007, 0.5), concurrence (OD-013), héritage (OD-008), ABI/FFI détaillée (OD-009, OD-011), GC (OD-010, après 0.3). La syntaxe des génériques (OD-007, 0.3) est ratifiée depuis le 2026-12-09 et retirée de cette liste.

## Projets de test supplémentaires (hors AGENT_MISSION.md)

Feuille de route « 14 Projets Hors Ligne » (`~/workspace/user/files/Feuille_de_route_et_projets_de_test___Langage_TOM.pdf`, extraite le 2026-12-09) : PRJ-01 à PRJ-14, progressifs, 100 % hors ligne (calculatrice sécurisée, mots de passe, bonneteau, bâtonnets, notes, to-do, contacts/recettes, loto, morpion Minimax, chat modéré, blind test, vide-frigo, parking, tournoi). Ils exigent enum/struct, `Array`, `match` étendu, `Result`/`Option`, fonctions pures vs E/S et E/S fichiers : ils sont intégrés au plan comme corpus de validation des jalons 0.2 (PRJ-01, PRJ-02, PRJ-04), 0.3 (PRJ-03, PRJ-05 à PRJ-08) et 0.5 (PRJ-09 à PRJ-14, avec stdlib et modules). Le fichier `CAHIER-DES-CHARGES-0.2-0.4.md` fourni dans le même lot concerne le projet R-Compiler, pas TOM : sans effet sur cette mission.
