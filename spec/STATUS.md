# État de la spécification TOM

Révision 2026-12-27 (J3 « socle natif macOS arm64 » implémenté :
`nativegen_arm64.c` émet du Mach-O AArch64 pour les fonctions Int,
jusqu'à huit paramètres, les emplacements Int/Bool, les appels directs,
l'arithmétique vérifiée ou prouvée PGO, les comparaisons et les
branchements ; les formes hors socle sont refusées par TOM-BUILD-006 ;
`make test` complet exit 0 et harnais macOS dédié 13/13 verts ; aucun
changement du langage TOM 1.6 ;
rapport `docs/milestones/native-arm64-j3.md`) ;
révision antérieure 2026-12-27 (OD-102 « LLVM macOS ARM64 » implémenté :
`--backend llvm` produit des exécutables Mach-O ARM64 avec LLVM 18.1.8 ;
détection Homebrew, cible native choisie par Clang 18, ABI AAPCS64
(`sret`, `Option[String]` = `[2 x i64]`), reproductibilité Mach-O et
`install name` de `--shared` corrigé ; `make test`, PGO 22/22, zlib 2/2
et test macOS dédié 13/13 verts sur macOS 27.2 ARM64 ; aucun changement
du langage TOM 1.6 ni du backend natif Linux x86-64 ; rapport
`docs/milestones/macos-llvm-arm64.md` ;
révision antérieure 2026-12-21 (version 2.0.0 « Backend natif » livrée :
troisième backend `--backend native` — assembleur x86-64 émis
depuis la TOM-IR, après la couche d'optimisation existante,
assemblé et lié par les outils système (Linux x86-64) ;
`--emit-asm`, diagnostic TOM-BUILD-006, fuzzing différentiel
étendu au natif ; point fixe natif démontré (stageN2 ≡ stageN3 ≡
stage2) et correctif de la fuite de références des constructeurs
porté au backend natif puis au backend LLVM ; aucun changement
d'aucune règle du langage (le langage reste TOM 1.6), seul le
compilateur gagne un backend ; rapport `docs/milestones/2.0.0.md` ;
révision antérieure 2026-12-12, version 1.6.0 « TOM Flow » livrée : module
`std.flow` de la bibliothèque standard intégré au kit — TOM Flow
étapes 0.3 (core et passerelles) et 0.4 (regroupement), catalogue
`spec/stdlib-api.toml` [stdlib_flow], corpus `tests/stdlib/flow`
F01–F12 ; aucun changement du compilateur ni d'aucune règle du
langage, seule la bibliothèque livrée s'enrichit ; rapport
`docs/milestones/1.6.0.md` ;
révision antérieure 2026-12-12, version 1.5.2 « Backend C11 : types génériques
abstraits » livrée : correctif du backend C11 isolé par la vérification
TOM Flow 0.2 — les types contenant un paramètre de type ne sont jamais
émis (callbacks d'éléments de tableau et typedefs Option/Result/fn
gardés), expression d'égalité de tableau construite dynamiquement ;
rapport `docs/milestones/1.5.2.md` ;
révision antérieure 2026-12-12, version 1.5.1 « Conformité du prouveur » livrée :
OD-101, arbitrage EC-2 ratifié par Thomas, écarts EC-1/EC-2/EC-3
corrigés, rapport `docs/milestones/1.5.1.md` ;
révision antérieure 2026-12-12, version 1.5.0 « Écosystème » livrée : OD-099 et OD-100,
`spec/optimizer.md`, `spec/stdlib-api.toml` [prelude_1_5]/[stdlib_1_5],
matrice `docs/conformance/matrice-contrats-zeta.md`, rapport
`docs/milestones/1.5.md` ;
révision antérieure 2026-12-12, version 1.4.0 « Stdlib » livrée : OD-098, `spec/stdlib-api.toml`
[prelude_1_4]/[stdlib_1_4], rapport `docs/milestones/1.4.md` ;
révision antérieure 2026-12-11, version 1.3.0 « FFI » livrée : OD-097, `spec/ffi.md`, rapport `docs/milestones/1.3.md` ;
révision antérieure 2026-12-10, jalon 1.0 livré : édition 1.0.0 figée ; révisions
antérieures 2026-12-09, audit T0 et ratifications, voir
`OPEN_DECISIONS.md`).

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

## Jalon 0.3 livré le 2026-12-09 — Données (DR-02 partie 1, DR-06, génériques OD-007, DR-11)

Commits : `aa0afad` (spec), `e1b3db4` (parser), `b9d4fc5` (types),
`9d319db` (codegen), clôture (STATUS, COMPILER, rapport de jalon,
journal, PDF régénérés). Rapport : `docs/milestones/0.3.md`. Archive :
`~/workspace/your_files/TOM-Developer-Kit-0.3.zip`.

- OD-007 ratifié par l'humain le 2026-12-09 : génériques utilisateur,
  crochets après le nom (`def identite[T](x: T) -> T:`,
  `identite[Int](42)`, `struct Pile[T]:`, `enum ...[T]:`), arguments de
  type explicites obligatoires à l'appel (TOM-TYPE-014) et, depuis
  l'amendement du 2026-12-09 (ratifié par l'humain), aux constructeurs
  génériques même avec un type attendu connu (TOM-TYPE-014), paramètres de
  type capitalisés (TOM-TYPE-015, alloué à l'implémentation), aucune
  borne en 0.3, monomorphisation (une spécialisation C par combinaison
  d'arguments utilisée, cap 1024).
- DR-02 partie 1 : `enum` (variants avec 0..n charges positionnelles,
  constructeur = appel, variant sans charge utilisable nu) et `struct`
  (champs `nom: Type`, constructeur positionnel, accès `p.nom`,
  affectation `p.nom = v` et `p.nom += v`) ; `match` étendu (motifs
  variant, struct positionnel, imbriqués, littéraux, `_`) ; exhaustivité
  par type (TOM-TYPE-011, règle conservative : un bras à sous-motif
  littéral ne couvre pas le variant) ; bras redondant = avertissement
  TOM-LINT-005 (TOM-TYPE-012 ne couvre plus la branche inaccessible —
  migration des tests existants faite).
- DR-06 : `Array[T]` par valeur (littéral `[1, 2, 3]`, `array_new[T]()`,
  `array_len[T]() -> Int`, `array_push[T]() -> Array[T]`), indexation
  `a[i]` (i: Int, hors bornes TOM-RUN-008), `for x in tableau`
  (liaison immuable, tableau et longueur figés à l'entrée), comptage de
  références et copie à l'écriture ; `array_get` retiré au profit de
  `a[i]` ; `array_len` rend `Int` (divergence avec l'ancien texte
  documentaire qui donnait `UInt`, consignée dans `stdlib-api.toml`).
- Chaînes au comptage de références (ferme AUD-SEM-003) ; littéraux
  immortels. Limites exactes (0.3, voir `docs/COMPILER.md`) : les
  temporaires ne sont jamais libérés ; le `return` anticipé de `?` ne
  libère pas les variables nommées ; `break` / `continue` sautent les
  releases de fin d'itération ; `ASAN_OPTIONS=detect_leaks=0` conservé.
  Cap de 1024 spécialisations génériques. Récursion par valeur via
  `Option` / `Result` acceptée au typage mais C produit incompilable
  (taille infinie) — hors périmètre du codegen 0.3.
- DR-11 : modèle d'erreur formalisé dans `spec/error-model.md` (deux
  familles, table TOM-RUN-001 à TOM-RUN-010, erreur d'exécution non
  rattrapable, contrats hors 0.3 → jalon 0.4).
- Nouveaux diagnostics `registered` : TOM-TYPE-014, TOM-NAME-005,
  TOM-PARSE-008, TOM-LINT-005, TOM-TYPE-015. TOM-TYPE-016 reste non
  alloué (type inconnu : TOM-NAME-001 ; redéfinition : TOM-NAME-005).
  TOM-RUN-008 déjà `registered`.
- Amendements de clôture 0.3 (décision du coordinateur, code gardé tel
  quel, spec amendée) : indexation d'un non-`Array` → TOM-TYPE-006 (la
  spec disait TOM-TYPE-001) ; arité en annotation générique (ex.
  `Pile[Int, String]`) → TOM-TYPE-006 (TOM-TYPE-014 réservé aux
  appels/constructeurs). Mis à jour : `spec/types.toml`,
  `spec/diagnostics.toml`, `docs/milestones/0.3-plan-tests.md` (cas
  TYPE-051 / K051 et TYPE-066 / K066).
- Décisions d'interprétation : constructeur générique sans crochets
  déduit du type attendu (comme `Ok` / `None`), sinon TOM-TYPE-009 —
  AMENDÉ le 2026-12-09 (ratifié par l'humain, OD-007, appliqué au
  jalon 0.4) : crochets exigés partout pour les constructeurs
  génériques, même avec un type attendu connu (`Pile([1])` rejeté,
  TOM-TYPE-014) ; exceptions : variant nu d'un enum générique et
  motif de `match` (aucune syntaxe de crochets), type déduit du
  contexte ; `==` / `!=` refusés sur enum, struct et `Array` (TOM-TYPE-001,
  égalité structurelle reportée) ; TOM-RUN-008 prime sur TOM-RUN-001
  dans une écriture indexée. Voir `docs/milestones/0.3.md` et `0.4.md`.
- Correctif de bug bloquant (resolver, 0.3) : `r.tparams` remis à NULL
  avant le parcours des corps — appel générique récursif ou annotation
  `x: T` rejetés en TOM-NAME-001 ; `r.tparams = NULL` déplacé après le
  parcours des corps.
- Programme de démonstration (critère de sortie) : petit interpréteur
  d'expressions (`examples/interpreteur/main.tom`, affiche 50, code 0),
  tests RUN X072–X076. Le noyau SYBIL de `examples/sybil-kernel` reste
  un placeholder.
- Gates : `make CC=gcc test` 536 PASS (lexer 51, parser 77,
  compilateur 156, lint 13, fmt 38, outillage 186, manifeste 15) ;
  `make CC=clang test` 536 PASS (clang 18.1.3) ; `make sanitize` 536
  PASS ; `make fuzz` vert (lexer 3 000 entrées, parser volet A 1 500
  entrées + volet B 300 paires, différentiel 500 programmes, 0 échec,
  graine 20261209) ; `make pdf` 7 PDF régénérés, exit 0. Environnement :
  VM reconstruite pendant la clôture — clang 18.1.3 et reportlab 5.1.3
  réinstallés (cache apt local + pip), polices DejaVu extra 2.37-8
  installées ; état dpkg final : 0 paquet non configuré.
- Restes connus : contrôle de l'oracle différentiel par mutation non
  rejoué pour le 0.3 (validé en 0.2 seulement) ; sources des PDF
  (`docs/pdf_src/`) non mises à jour pour le contenu 0.3 (ex. TOM_03
  dit encore qu'`Array` est refusé en annotation) — DETTE REPRISE AU
  JALON 0.4 (spécification) : sources des PDF mises à jour pour le
  contenu 0.3 dans le commit de spécification 0.4, sans régénération
  des PDF (la régénération appartient à la clôture 0.4).

## Jalon 0.4 livré le 2026-12-09 — Contrats (DR-08)

Spécification écrite le 2026-12-09 (commit « 0.4: spec (contrats,
prouveur, sources PDF 0.3) »), implémentation livrée le même jour.
Commits : `59a3089` (lexer), `0c57af4` (parser), `248d033` (typage),
`004017f` (vérificateur/prouveur + rapport `check --contracts`),
`0ad8645` (codegen/runtime), `0e01220` (93 cas de tests),
`16fbfdf` (différentiel + protocole de mutation), `42c5a33`
(`tom_result` lié seulement si les `ensures` le mentionnent),
`e8ee825` + `b800570` (B001 supprimé, double emploi avec X058),
`dd6f957` (STATUS/COMPILER à jour), `b9187a5` (retrait de
`docs/proposals/` de l'index — voir l'incident ci-dessous) ; clôture :
piège C033 (RUN-137, détecteur de la mutation R2(b)), amendements de
spec/docs, rapport `docs/milestones/0.4.md`, PDF régénérés.
Plan de tests : `docs/milestones/0.4-plan-tests.md`.

- Spécification : `spec/contracts.toml` (nouveau, source de vérité),
  `spec/grammar.ebnf` (révision 0.4 : `contract_clause` en tête de
  corps de fonction), `spec/types.toml` ([contracts]),
  `spec/diagnostics.toml` (version 0.4.0), `spec/cli.toml`
  (`check --contracts`), `spec/error-model.md` (§5, TOM-RUN-011),
  `spec/keywords.txt` (`requires` / `ensures` actifs).
- Décisions d'interprétation (spécification, non tranchées par les
  textes ratifiés — toutes justifiées dans `spec/contracts.toml`) :
  - clauses en tête du corps de la fonction (lignes `requires` /
    `ensures` avant toute autre instruction), une ou plusieurs de
    chaque sorte, dans n'importe quel ordre ; clause mal placée :
    TOM-PARSE-009 ;
  - violation de contrat : code dédié **TOM-RUN-011** (TOM-RUN-003,
    « assert faux », n'est PAS réutilisé, OD-054) ; message :
    `contrat « requires » violé dans « <fonction> » : <texte de la
    clause>` (ou `« ensures »`), position = mot-clé de la clause ;
  - clause de type non Bool : **TOM-TYPE-016** (non alloué en 0.3,
    alloué ici) ; `result` hors `ensures` : **TOM-TYPE-017** ;
    `?` dans une clause : **TOM-TYPE-018** ;
  - `ensures` vérifiés à chaque sortie, y compris le retour anticipé
    par `?` (`result` = valeur propagée) et la fin implicite d'une
    fonction `Unit` ; chaque clause est évaluée exactement une fois
    par appel ; chaque activation récursive vérifie ses propres
    contrats ; une erreur d'exécution levée pendant l'évaluation
    d'une clause est levée avec son propre code ;
  - clauses soumises à la pureté (TOM-TYPE-013 dans une `pure def`) ;
    appels (y compris impurs dans une fonction non pure, y compris
    récursifs) admis dans les clauses ; dans une fonction générique,
    clauses vérifiées une fois avec `T` abstrait (`result: T`) ;
  - prouveur R1 (constantes Int/UInt/Bool ; débordement ou division
    par zéro en constante : ni PROVED ni FAILED), R2 (intervalles
    sur Int, expressions linéaires seulement ; pas d'UInt, pas de
    multiplication/division ; faits contradictoires = sortie
    inatteignable = PROVED par vacuité, explicite dans le rapport),
    R3 (conditions d'un `if` englobant, par sortie, sans réaffectation
    entre la condition et la sortie ; ni `while` ni `match`) ;
    composition `and` / `or` / `not` ; statut UNKNOWN non produit en
    0.4 (toutes les obligations sont vérifiées à l'exécution) ;
    niveaux P0 à P5 = présentation seulement (P0 FAILED, P1 UNKNOWN,
    P2 RUNTIME_CHECKED requires, P3 RUNTIME_CHECKED ensures, P4
    PROVED requires, P5 PROVED ensures) ; FAILED = avertissement
    TOM-VERIFY-002 non bloquant (la compilation n'est pas bloquée) ;
    PROVED ne supprime pas le contrôle à l'exécution en 0.4.
- Dette 0.3 soldée (sources des PDF) : `docs/pdf_src/` mis à jour
  pour le contenu 0.3 — `Array[T]` accepté en annotation, génériques
  utilisateur (crochets après le nom, amendement 2026-12-09 :
  crochets exigés partout pour les constructeurs génériques,
  TOM-TYPE-014), `for` / indexation acceptés, `enum` / `struct`,
  modèle d'erreur (TOM-RUN-001 à TOM-RUN-011) ; exemples ```tom
  vérifiés avec le tomc 0.3 (build/tomc existant) ; PDF régénérés en
  clôture 0.4 (`make pdf`, exit 0, 7 PDF).
- `scripts/check_keywords.sh` est vert : `requires` / `ensures` sont
  actifs dans `compiler/lexer/lexer.c` depuis le commit `59a3089`.
  Les diagnostics `TOM-PARSE-009`, `TOM-TYPE-016/017/018`,
  `TOM-RUN-011`, `TOM-VERIFY-002` sont passés de `proposed` à
  `registered` dans `spec/diagnostics.toml`.
- Implémentation livrée : clauses en tête de corps de fonction (AST
  `TOM_N_CONTRACT`, ordre du source conservé) ; `result` lié dans
  `ensures` seulement (symbole `TOM_SYM_RESULT`, masqué par un
  paramètre nommé `result`) ; prouveur R1/R2/R3 sûr (statuts PROVED /
  RUNTIME_CHECKED / FAILED, UNKNOWN jamais produit ; niveaux P0–P5 ;
  `tomc check --contracts` humain + JSON normatif, nouveau corpus
  `tests/contracts/` + `scripts/run_contract_tests.sh`) ; contrôles à
  l'exécution (`requires` à l'entrée, `ensures` à chaque sortie
  — `return`, fin implicite `Unit`, retour anticipé par `?` —
  violation TOM-RUN-011, code 101, stdout vidée) ; différentiel mis
  à jour (`scripts/fuzz_compiler.py` : Interp + Gen).
- Gates (re-jouées en clôture sur l'arbre final, avec C033) :
  `make CC=gcc test` 691 PASS (lexer 51, parser 87, compilateur
  207, contrats 35, lint 13, fmt 43, outillage 240, manifeste 15) ;
  `make CC=clang test` 691 PASS (clang 18.1.3) ;
  `make sanitize` 691 PASS ; `make fuzz` vert (lexer 3 000 entrées,
  parser volet A 1 500 entrées + volet B 300 paires, différentiel
  500 programmes, 0 échec, graine 20261209 ; 16 programmes terminés
  normalement, 484 arrêtés par une erreur d'exécution) ; `make pdf`
  exit 0 (7 PDF régénérés).
- Protocole de mutation du prouveur (plan §8, re-joué en clôture,
  scripts `/tmp/mutate_prover.py`, rapport `/tmp/mutation-report.txt`) :
  13/15 mutations détectées par le corpus de pièges ; non détectée :
  R3(c) (masquage par `let` ignoré — les clés de variables sont des
  identifiants de symboles, le masquage est donc sain par
  construction ; vérifié par lecture de `compiler/verifier/verifier.c`,
  aucune correction possible par ajout de cas sans casser l'unicité
  des symboles) ; R3(e) sans cible naturelle (le parcours n'extrait
  aucun fait des motifs de `match`). R2(b) (UInt traité comme Int),
  annoncée non détectée par l'implémentation, est désormais détectée
  grâce au nouveau piège C033 (RUN-137, ajouté en clôture) : la
  mutation prouve à tort `result <= 0` par fausse vacuité.
  R2(a) et R2(d) détectées par changement de statut (preuve manquée /
  vacuité perdue), pas par faux PROVED ; R1(a), COMP(a) et COMP(b)
  également (statut changé, voir `docs/milestones/0.4.md`).
- Contrôle de l'oracle différentiel (dette 0.3, re-joué en clôture,
  script `/tmp/oracle_control.py`) : 3 bugs injectés (contrôle de
  `requires` supprimé, borne d'indexation non vérifiée, copie à
  l'écriture remplacée par un partage), tous les 3 détectés par le
  différentiel (200 programmes, graine 20261209 ; arrêt à 5 échecs).
- Divergences spec / code (résolues en clôture, voir
  `docs/milestones/0.4.md`) : `ensures result == Some(1)` donne
  TOM-TYPE-006 (comme dans le corps, K019/K021), pas TOM-TYPE-001
  comme l'affirmait la première rédaction de `spec/contracts.toml` §3
  — spec amendée ; les exemples littéraux du plan pour C006
  (`x = 0` sur un paramètre), C022/RUN-082 (`return o?` dans
  `-> Option[Int]`) sont mal typés (TOM-MUT-001 / TOM-TYPE-001) — les
  tests utilisent les formes bien typées équivalentes (`let mut y`,
  `let y = o?` + `return Some(y)`), consignées dans le plan.
- Questions laissées à l'humain (6, voir `docs/milestones/0.4.md` et
  `docs/milestones/0.4-plan-tests.md` §9, non tranchées) : FAILED
  doit-il bloquer la compilation ? supprimer le contrôle à l'exécution
  quand PROVED ? `result` doit-il être un mot réservé ? égalité
  structurelle dans les clauses ? ordre d'affichage des niveaux
  P0–P5 ? contrats sur les fonctions du prélude ?
- Incident de manipulation (clôture) : `git add -A` a indexé
  `docs/proposals/DR-13-monades.md` (travail parallèle DR-13, hors
  périmètre) dans `59a3089` ; retiré par `git rm --cached` en
  `b9187a5` — historique non réécrit, fichier sur disque intact et
  non suivi. Le commit de clôture n'ajoute jamais `docs/proposals/`.
- Limites restantes (voir `docs/milestones/0.4.md`) : message
  TOM-PARSE-004 « non supporté en 0.3 » conservé tel quel (trop de
  snapshots en dépendent) ; mutation R3(c) non détectée mais justifiée
  (masquage sain par construction) ; R3(e) sans cible ; temporaires
  jamais libérés (hérité du 0.3) ; non testé sous Windows.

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

## Jalon 0.5 livré le 2026-12-09 — Modules, bibliothèque standard, traits (DR-07, DR-02 partie 2, DR-13 partiel)

Rapport : `docs/milestones/0.5.md`. Archive :
`~/workspace/your_files/TOM-Developer-Kit-0.5.zip`. Critère de sortie
atteint : programme multi-modules utilisant la bibliothèque standard
(`examples/modules/`, exécuté par la suite compilateur) et `tomc test`
exécutant sa propre suite (`tests/projet/` : 18 tests PASS).

- **Enregistrements (spec d'abord)** : OD-068 (DR-13 ratifiée par
  Thomas), OD-069 (six décisions de contrats, par Muse sur
  délégation), OD-070 à OD-073 (formes de détail : modules, lambdas et
  types fonction, traits, égalité structurelle — par Muse sur
  délégation, autonomie complète du 2026-12-09), OD-074 (`slice` et
  l'UTF-8 : octets d'un caractère coupé omis), OD-075 (résolution des
  imports : secours par la racine du projet).
- **Implémenté** : imports et visibilité `pub` (TOM-NAME-006 à 011),
  `tom.toml` (TOM-BUILD-003), `tomc test` ; stdlib écrite en TOM
  (`std.text` avec le trait `Affichable`, `std.collections`, `std.io`,
  `std.time`) sur huit primitives nouvelles ; traits (signatures,
  `Self`, `impl[T] Nom for Type:`, bornes, orphelin, conflits) ;
  fonctions comme valeurs, lambdas à captures figées immuables, types
  `fn(P) -> R` (TOM-TYPE-013/019/020) ; égalité structurelle récursive
  (OD-073), jamais prouvée par le vérificateur (C034–C036).
- **Tests** : `make CC=gcc test` et `make CC=clang test` : lexer 55,
  parser 105, compilateur 226, modules 6, tomc test 3, contrats 38,
  lint 13, fmt 48, outillage 256, manifeste 15 = **765 PASS**, exit 0.
  `make sanitize` : **765 PASS**, exit 0. `make fuzz` : lexer 3 000,
  parser 1 500 + 300, différentiel 500 programmes, 0 échec (graine
  20261209 ; interpréteur Python étendu aux fermetures et à l'égalité
  profonde, générateur section 0.5 ; modules et traits hors
  générateur). PDF régénérés.
- **Limites** : environnements de lambdas jamais libérés ; référence
  de fonction générique comme valeur par lambda interposée ;
  affectation d'une capture syntaxiquement inatteignable (corps de
  lambda = expression) ; `slice` voir OD-074 ; non testé sous Windows.

## Jalon 0.6 livré le 2026-12-10 — IR, LLVM, plateformes ; opérations fonctionnelles (DR-13, DR-09, DR-08 partie B)

Rapport : `docs/milestones/0.6.md`. Archive :
`~/workspace/your_files/TOM-Developer-Kit-0.6.zip`. Critères de sortie
atteints : un binaire natif produit via LLVM ; l'IR est documenté
(`spec/ir.md`).

- **Enregistrements (spec d'abord, commit `484485b`)** : OD-076
  (arbitrage du conflit DR-13 §8 : le 0.6 livre les opérations
  fonctionnelles puis l'IR/LLVM ; forme des opérations), OD-077
  (TOM-IR), OD-078 (backend LLVM), OD-079 (FFI/Unsafe) — décidés par
  Muse sur délégation de Thomas (autonomie complète accordée le
  2026-12-09).
- **Opérations fonctionnelles** : 11 fonctions génériques du prélude
  (`map_option` … `filter_array`, `spec/stdlib-api.toml`
  [functional_ops_0_6]) ; substitution générique à 3 paramètres de
  type ; helpers C11 et LLVM par spécialisation ; trois lois des
  monades testées par propriétés (X117–X119) ; différentiel Python
  étendu, oracle contrôlé par mutation.
- **TOM-IR** : émis en fin de passe 5 (`compiler/ir/`), format
  textuel stable (`spec/ir.md`), `tomc ir` ; 26 tests IR (I001–I016,
  stabilités sur les exemples). Le backend C11 consomme toujours
  l'AST (OD-077 point 3, divergence assumée) ; le prouveur raisonne
  sur l'AST.
- **Backend LLVM** : `tomc build/run --backend llvm`, `--emit-llvm` ;
  runtime C en bitcode (`clang-18 -O0 -emit-llvm -c -Dstatic=
  -Dinline= -w`, parade vérifiée), `llvm-link-18`, `clang-18 -O2` ;
  TOM-BUILD-004 `registered`. **Parité différentielle C11/LLVM** :
  corpus dédié 25/25 et 119/119 programmes RUN identiques (stdout,
  stderr, code) ; zéro écart résiduel.
- **FFI/Unsafe** : `unsafe module` (TOM-PARSE-011), `extern def`
  (types scalaires, TOM-TYPE-023), blocs `unsafe:` (TOM-TYPE-021),
  modules déclarés seulement (TOM-TYPE-022), extern appelable dans
  son seul module déclarant ; `--link` aux deux backends ; harnais
  FFI bout en bout (3 programmes × 2 backends). Diagnostics
  TOM-PARSE-011, TOM-TYPE-021/022/023, TOM-BUILD-004 `registered`.
- **Tests** : `make CC=gcc test` et `make CC=clang test` : lexer 56,
  parser 108, compilateur 248, modules 6, tomc test 3, contrats 38,
  ir 26, parité 25, ffi 6, lint 13, fmt 53, outillage 276,
  manifeste 15 = **873 PASS, 0 FAIL** ; `make sanitize` **873
  PASS** ; `make fuzz` vert (différentiel 500 programmes, 0 échec,
  graine 20261209) ; `make pdf` 7 PDF régénérés.
- **Limites** : pas de CI Windows ni d'isolation os_win32 (aucune
  machine Windows ; « Testée (Linux) ») ; FFI scalaire seulement ;
  détails et périmètres exacts dans `docs/milestones/0.6.md`.

## Jalon 1.0 livré le 2026-12-10 — Auto-hébergement

Rapport : `docs/milestones/1.0.md`. Archive :
`~/workspace/your_files/TOM-Developer-Kit-1.0.zip`. Version du
compilateur : **1.0.0**. Critère central atteint et prouvé :
**tomc se compile lui-même à l'identique**.

- **Enregistrements (spec d'abord)** : `spec/selfhost.md`
  (sous-ensemble TOM-SH 1.0, chaîne d'amorçage, critères de preuve) ;
  OD-080 (périmètre TOM-SH ; critère = identité des sorties
  stage1/stage2 + point fixe stage2.c ≡ stage3.c ; écart assumé avec
  l'identité des binaires stage1/stage2, deux émetteurs C distincts) ;
  OD-081 (divergence OD-077 maintenue en 1.0, justification) —
  décidés par Muse sur délégation de Thomas (autonomie complète
  accordée le 2026-12-09). Diagnostic TOM-BUILD-005 `registered`
  (construction hors TOM-SH).
- **tomc-sh** (`selfhost/`, 8 449 lignes de TOM hors runtime généré) :
  les six passes réécrites en TOM (lexer, parser, resolver,
  typecheck, verifier, codegen C11), corpus `tests/selfhost/`
  (32 cas). Hors TOM-SH : génériques utilisateur, traits, lambdas,
  FFI, imports `std.*`, backend LLVM, prouveur (contrats toujours
  RUNTIME_CHECKED).
- **Preuves** (rejouées par `make test` via
  `scripts/bootstrap_selfhost.sh`) : stage2.c ≡ stage3.c octet pour
  octet (SHA-256
  `aa5559854160a84b3d49f161c824ec4d3ad13d5b01c67194eea18e7d72f10e73`) ;
  identité des sorties stage1/stage2 sur les sources de tomc-sh ;
  corpus 32/32 exécuté par stage2 en parité avec le bootstrap.
- **Défauts corrigés à la racine** : `%=` émettait du C invalide
  (X121) ; échelle mémoire du bootstrap (`tom_arr_push_owned` X122,
  COW X123, `sub_str` linéaire, lectures de membres sans copie
  épinglante X124, libération des temporaires d'opérandes) ;
  discipline de libération complète du codegen de tomc-sh (mesures
  dans `docs/milestones/1.0.md`).
- **Tests** : `make CC=gcc test` et `make CC=clang test` : lexer 56,
  parser 108, compilateur 252, modules 6, tomc test 3, contrats 38,
  ir 26, parité 25, ffi 6, lint 13, fmt 53, outillage 284,
  manifeste 15, auto-hébergement 34 = **919 PASS, 0 FAIL** ;
  `make sanitize` **919 PASS** ; `make fuzz` vert (lexer 3 000,
  parser 1 500 + 300, différentiel 500 programmes, 0 échec, graine
  20261209) ; `make pdf` 7 PDF régénérés. Guide de reconstruction :
  `docs/BOOTSTRAP.md`.
- **Limites** : TOM-SH seulement pour tomc-sh (le bootstrap C reste
  le compilateur de référence du langage complet) ; pas de LLVM ni
  de prouveur dans tomc-sh ; identité des binaires stage1/stage2 non
  retenue (OD-080) ; non testé sous Windows (« Testée (Linux) »).

## Jalon ZÊTA livré le 2026-12-10 — calculs composables (tomc 1.1.0)

- **Implémentation complète** sur les deux backends (C11 et
  LLVM/IR, parité vérifiée) : déclaration et typage des zêtas
  (sorte `Zeta[In, Out]` sans HKT), compositions `>>` et `>>?`
  (règle flat_map DR-13, sans imbrication), contextes fusionnés et
  injection nommée à `run`, effets vérifiés statiquement, contrats
  réutilisés, trace opt-in `--zeta-trace` (C11), graphe
  `--zeta-graph dot|json`, abaissement statique sans dispatch ;
  facultativité démontrée (aucun symbole `tom_zeta` dans le C d'un
  programme classique). Guide : `docs/ZETA.md` ; rapport :
  `docs/milestones/zeta.md`.
- **Renommage imposé par D-08** : le mot-clé `chain` a obligé à
  renommer une variable locale `chain` → `chaine` dans
  `selfhost/codegen.tom` (chaîne d'amorçage stage2 ≡ stage3
  toujours verte).

- **Spécification formelle** : `spec/zeta.md` (déclaration, clauses
  `context`/`effects`, référence `zeta nom`, compositions `>>` et
  `>>?` au niveau 25, déclarations `chain`, forme d'exécution
  `run` à injections nommées, fusion des contextes, vérification
  des effets par ensembles, abaissement statique sans runtime,
  Trace opt-in et Graph DOT/JSON). Grammaire, mots-clés
  (`zeta`, `context`, `effects`, `chain` actifs), opérateurs et
  diagnostics (TOM-PARSE-012, TOM-NAME-012, TOM-TYPE-024 à 029,
  TOM-LINT-006/007) mis à jour.
- **Décisions** : les 12 décisions D-01 à D-12 de l'audit de phase
  1 sont tranchées selon les recommandations de l'audit et
  enregistrées (OD-082 à OD-093), par Muse, sur délégation de
  Thomas (autonomie complète accordée le 2026-12-09).
- **Périmètre v1** : bootstrap C (les deux backends) ; tomc-sh
  (TOM-SH) ne couvre pas ZÊTA (OD-093) ; pas de zêtas génériques
  (OD-091) ; effets `State`/`Database`/`Network` déclaratifs
  (OD-090).

## Correctif 1.1.1 livré le 2026-12-10 — chemin d'écriture IR et backend LLVM

- **Défaut corrigé** (découvert par le portage SYBIL, reproduction
  minimale `tests/parity/P19_repro-llvm-ctx.tom`) : le chemin
  d'écriture de l'émetteur IR (passe 5) projetait mal les étapes
  intermédiaires et gérait la copie à l'écriture dans le désordre —
  IR mal typée pour `c.a[i] = v` (le contenant entier était rangé
  dans l'emplacement de la sous-valeur), détachements manquants
  avant les projections d'index, et libération de l'ancienne valeur
  avant les détachements qui la retiennent. Le backend C11, qui
  descend la lvalue directement, n'était pas affecté ; le backend
  LLVM recevait une IR invalide ou une discipline de propriété
  fausse (corruption de tas sur les écritures imbriquées d'un
  struct copié, cas central de SYBIL : `ctx.tt[b][i]`).
- **Correctifs** : projection `get.field` aux étapes MEMBER non
  finales ; nouvelle instruction IR `detach %s : Array[T]`
  (OD-094, spec/ir.md) émise avant chaque projection d'index
  intermédiaire (cascade miroir du C11) ; libération de l'ancienne
  valeur déplacée après l'écriture dans `ir_assign` ; parseur de
  types textuels du backend LLVM : identifiants à tirets acceptés
  (noms de modules issus de noms de fichiers) et garde contre les
  types illisibles (échec propre au lieu d'un segfault).
- **Preuves** : parité C11/LLVM 39 PASS (P19, P20, P21 nouveaux) ;
  snapshot IR I018 nouveau, I007 mis à jour (deux `detach`) ;
  SYBIL TOM complet validé sous backend LLVM (perft canoniques,
  dialogue UCI identique à la référence R, auto-jeu complet) —
  voir `docs/milestones/1.1.1.md`.
- **Point fixe d'auto-hébergement** : stage2.c ≡ stage3.c maintenu
  (l'émetteur IR n'existe que dans le bootstrap C ; tomc-sh inchangé).

## Version 1.1.2 livrée le 2026-12-11 — Consolidation (audit TOM Laboratory)

- **Point 6 (critique) corrigé** : double libération des contextes
  ZÊTA porteurs de tableaux — `zeta_leaf` (backend C11) retient les
  ressources de contexte avant l'appel, symétriquement à la valeur
  d'entrée ; le backend LLVM, qui inline les étapes sans aide `run`,
  est démontré exempt. ASan silencieux sur les deux backends ;
  test permanent `tests/zeta/ctx-array.tom` (suite zêta 14 PASS).
  Réserve : fuite préexistante du chemin IR/LLVM (direction opposée,
  aussi présente sans zêta), consignée dans le rapport de jalon.
- **Point 7 corrigé** : `array_push` sous LLVM retrouve la
  complexité amortie O(1) (pré-passe de reconnaissance du patron
  d'affectation dans llvmgen, émission `tom_arr_push_owned` ;
  20 000 poussées : 6,186 s → ~0,009 s ; 40 000 : OOM → 0,013 s) ;
  parité P22 nouveau (40 PASS). Patron multi-blocs ou place indexée :
  voie copiante conservée, jamais incorrecte.
- **Point 1 corrigé** : graphe zêta conforme à spec/zeta.md §10.2
  (étapes en objets `{"zeta", "op"}`, opérateur sortant, `null`
  final — OD-095 ; arêtes DOT étiquetées ; champ `module` émis,
  y compris pour les zêtas importées).
- **Points 2, 3, 4 et annexes N1–N5 corrigés** : formulations
  « première ligne significative » harmonisées (grammar.ebnf,
  diagnostics.toml PARSE-011 et TYPE-022, livre) ; catalogue
  stdlib actualisé après balayage exhaustif des 29 fonctions
  publiques (`to_lower_ascii` ajouté, en-tête text.tom réécrit) ;
  `run --link` documenté (cli.toml), `--help` complété d'après
  l'analyse réelle des arguments, plage lint TOM-LINT-001 à 007 ;
  livre §13.5 et §15 actualisés (verify.py 189/189).
- **Point 8 exclu par décision** (arithmétique vérifiée, OD-053 :
  chantier 1.2 de la feuille de route) ; point 5 réfuté par l'audit.
- **TOM Conformance (amorce)** : `make conformance` = suite complète
  + `scripts/run_conformance.sh` (schéma §10.2 du graphe, ASan LLVM
  ctx-array, canari `array_push`, exemples du livre) — 4 PASS, 0 FAIL.
- **Correctif d'outillage** : le pilote `joueur_allumettes.py`
  perdait la dernière sortie du programme sous charge (échecs
  intermittents du test d'intégration) ; dernier balayage du tampon
  après vidage final — 10 × 20 parties sans échec.
- **Portes** : `make test` gcc et clang **1 092 contrôles, 0 FAIL**
  chacun ; `make sanitize` vert ; `make fuzz` vert (3 000 + 1 800
  entrées, 500 programmes différentiels) ; point fixe
  stage2.c ≡ stage3.c maintenu ; 7 PDF du kit régénérés.
  Rapport : `docs/milestones/1.1.2.md`. Statut : Testée (Linux).

## Version 1.2.0 livrée le 2026-12-11 — Performance (feuille de route, chantier 1.2)

- **Proof-Guided Optimization (OD-096, `spec/pgo.md`)** : le
  prouveur de contrats gagne la multiplication par une constante
  dans les formes linéaires R2 (§6.3) et la règle **R4**
  (§6.8, intervalles compositionnels) ; la passe 5 produit en
  outre une analyse par intervalles du corps (point fixe de
  boucle, élargissement, marquage au passage final) qui marque
  les opérations entières prouvées sans débordement. Les
  backends émettent alors l'opération native (C parenthésé,
  formes IR `…n` §4, abaissement LLVM natif). Évolution bornée
  d'OD-069 : les contrôles de contrats restent toujours
  exécutés ; seuls les contrôles arithmétiques internes
  redondants avec une preuve sont allégés ; `--no-pgo`
  désactive tout. Un statut préexistant change, par l'amendement
  §6.3 lui-même : C031 passe PROVED (R2).
- **Sûreté du prouveur renforcée** : resserrement des faits
  divisé par le coefficient avec arrondi sûr (avant : borne non
  sûre constructible pour les coefficients de module > 1, déjà
  atteignables par `x + x`). Le fuzzing différentiel a attrapé
  deux défauts du nouveau code, corrigés : faux prouvé sur le
  couple `neg_literal` (l'intervalle plein du littéral brut,
  composé par la négation, perdait `INT64_MIN` ; §3.2 amendée —
  singleton exact obligatoire) et débordement `__int128` non
  gardé dans les produits de constantes R2 (abandon de forme).
  Corpus différentiel `tests/pgo/` : 22 cas × 4 configurations ;
  mutations du prouveur : 4/4 détectées.
- **Audit runtime et chemin IR/LLVM** : dépassement de tas
  corrigé dans `tom_arr_detach` (capacité déclarée supérieure à
  l'allocation sur la copie COW ; corruption malloc fatale en
  1.1.2, reproductible depuis un programme TOM) ; fuite IR/LLVM
  de la réserve 1.1.2 résorbée à la cause (`ir_call` : release
  des temporaires d'arguments des builtins) ; llvmgen : alloca
  hoistés hors des boucles (épuisement de pile), patron
  accumulateur restauré, `get.charge` sur `Result` dynamique ;
  pilote : bitcode runtime LLVM en -O2. Gains : boucle dense
  C11 ×1,8 (PGO), boucles chaudes LLVM ×2,4 à ×15 (surtout -O2
  et correctifs) ; SYBIL : perft identique, recherche +4 % à
  +13 %, NNUE −2 % à +20 % — la boucle NNUE multiplie des
  éléments de tableaux, pleins pour l'analyse (limite
  documentée). Fuites résiduelles documentées au rapport.
- **Portes** : `make test` gcc et clang-18 verts, `make
  sanitize` vert, `make fuzz` vert (500 programmes, graine
  20261209 ; passe étendue 1 500, 0 échec), `make conformance`
  5 PASS (section PGO ajoutée), point fixe stage2.c ≡ stage3.c
  maintenu. Rapport : `docs/milestones/1.2.md`. Statut :
  Testée (Linux).

## Chantier 1.3 livré le 2026-12-11 — FFI (feuille de route, chantier 1.3 ; spécifié puis implémenté le même jour, voir la clôture en fin de section)

- **Décision OD-097** (Muse, sur délégation de Thomas — gestion
  déléguée jusqu'à la 1.5, 2026-12-11) : texte normatif
  **`spec/ffi.md`** (règles numérotées FFI-A-01 à FFI-K-02), qui
  étend le socle 0.6 (OD-079) sans le contredire. Statut :
  **spécifié, implémentation à venir** — rien de la présente
  section n'est implémenté dans tomc 1.2.0, et aucun test ne la
  couvre encore (l'ordre de la mission est : spec d'abord, puis
  tests, puis code).
- **ABI FFI versionnée = version 1** : macro
  `TOM_FFI_ABI_VERSION 1` et garde d'inclusion dans l'en-tête
  généré, `tom_ffi_abi_version()` dans le runtime, prototypes
  dérivés (§4 de spec/ffi.md) partie intégrante de l'ABI ;
  négociation = vérification par le code C hôte en début
  d'exécution. Plateforme de référence : Linux x86-64 (System V) ;
  autres plateformes hors garantie documentée. OD-009 et OD-011
  (ABI/FFI détaillée, liste « À ratifier » ci-dessous) sont
  couverts pour le périmètre FFI par OD-097.
- **Types** : nouveau scalaire `Byte` (8 bits non signé, égalité et
  comparaisons seulement, aucun littéral ; prélude `int_to_byte`
  vérifiée — TOM-RUN-012 — et `byte_to_int` ; C `uint8_t`, LLVM
  `i8` ; hors TOM-SH) ; types opaques `extern type Nom`
  (représentation C11 `typedef struct tom_opaque_Nom *Nom`,
  `Option[Nom]` = NULL ↔ None) ; `extern struct` (boîte sur le tas,
  sémantique de référence documentée, construction positionnelle
  `Nom()` / `Nom(v1, ..., vn)` comme les struct TOM, champs
  accessibles uniquement en
  bloc `unsafe:`, passage par pointeur) ; `Array[T]` et `String`
  en paramètres par prototypes dérivés (pointeur + longueur, sans
  copie) ; `CString` et conversions `cstr_to_string` /
  `str_as_cstr` (fonctions FFI, bloc `unsafe:` seulement).
- **Modes de propriété (niveau B)** : emprunt lecture (défaut),
  `mut`, `owned`, `out`, préfixes de paramètres extern/export ;
  matrice mode × type vérifiée statiquement ; pinning borné à la
  durée de l'appel, le reste en obligations documentées du
  programmeur (spec/ffi.md §8.3).
- **Niveau C** : callbacks (`fn(...) -> ...` en paramètre extern ;
  `def` de niveau fichier ou lambda sans capture) ; exports
  `export def` (module principal seulement) ; CLI
  `tomc build --header <chemin>` et `tomc build --shared`
  (spec/cli.toml, version 1.3.0).
- **Diagnostics alloués** : TOM-RUN-012, TOM-TYPE-030 (contextes
  FFI hors signature extern : champs, callbacks — TOM-TYPE-023
  reste émis pour les signatures `extern def`, résumé mis à jour
  avec la liste 1.3), TOM-TYPE-031 (mode incompatible),
  TOM-TYPE-032 (argument `out`), TOM-TYPE-033 (callback),
  TOM-TYPE-034 (export), TOM-PARSE-013 (formes fautives des
  nouvelles déclarations) ; résumés de TOM-TYPE-021 et
  TOM-TYPE-022 étendus sans changement de code.
- **Fichiers mis à jour** : `spec/ffi.md` (nouveau),
  `spec/OPEN_DECISIONS.md` (OD-097), `spec/grammar.ebnf`
  (extern_decl étendu, extern_type_decl, extern_struct_decl,
  export_decl, construction des extern struct, types Byte/CString),
  `spec/types.toml` ([primitive.Byte], [ffi.*]),
  `spec/diagnostics.toml`, `spec/cli.toml` (--header, --shared,
  version 1.3.0 ; au passage, fusion du double en-tête
  `[commands.check]` préexistant qui rendait le fichier invalide
  pour un parseur TOML strict — contenu inchangé).
- **Byte implémenté (1.3, première étape d'implémentation)** :
  type scalaire `Byte` de bout en bout (prélude
  `int_to_byte`/`byte_to_int`, TOM-RUN-012 émis par le runtime,
  typecheck — comparaisons admises, arithmétique et conversions
  implicites refusées par TOM-TYPE-001 —, backends C11 `uint8_t` et
  LLVM `i8`, `Array[Byte]` à éléments d'un octet, champs de struct,
  `Option[Byte]`/`Result[Byte, E]`, refus TOM-SH par TOM-BUILD-005,
  exclusion du PGO comme les flottants) ; tests X136–X138, K135–K138,
  parité P23 et selfhost `err_byte`. Le reste de la FFI 1.3
  (opaques, extern struct, modes, callbacks, exports) reste spécifié,
  non implémenté.
- **Niveau A implémenté (1.3, 2026-12-11)** : `extern type`
  (opaques, C11 `typedef struct tom_opaque_Nom *Nom`, LLVM `ptr`,
  `==`/`!=` de pointeurs, aucun retain/release), `Option[opaque]`
  (NULL ↔ None dans les deux sens, marshalling généré sur les deux
  backends), `extern struct` (boîte tas du runtime — aides publiques
  figées `tom_ffi_alloc(int64_t)` / `tom_ffi_free(void *)`, en-tête
  à compteur avant les données à alignement maximal ; copie =
  partage de la boîte ; construction `Nom()` / `Nom(v1, ..., vn)` ;
  accès aux champs en bloc `unsafe:` seulement, TOM-TYPE-021 ;
  champs admis FFI-E-08, sinon TOM-TYPE-030 ; passage par pointeur,
  retour par valeur refusé), prototypes dérivés FFI-D (`Array[T]` et
  `String` en paramètres → `ptr + int64_t len`, sans copie ; retours
  Array/String/`extern struct` refusés par TOM-TYPE-023, liste 1.3),
  `CString` et les builtins FFI `cstr_to_string` / `str_as_cstr`
  (bloc `unsafe:` seulement). Chemin IR → LLVM complet : l'IR déclare
  `type @… = opaque` et `type @… = extern struct {…}`, les appels
  extern restent en types TOM et chaque backend dérive le prototype
  (docs/COMPILER.md). TOM-SH : refus TOM-BUILD-005 (`CString`,
  déclarations extern), point fixe maintenu. Tests : FFI bout en bout
  `opaque`, `option_opaque`, `struct_remplie`, `struct_construite`,
  `tableau_lecture`, `chaine_param`, `cstring` (× 2 backends) ;
  rejets K139–K145 et K115 (message 1.3) ; K114 supprimé (paramètre
  String désormais admis) ; parseur P175 ; selfhost `err_cstring`,
  `err_extern_type`. Restent spécifiés, non implémentés : niveau B
  (modes `mut`/`owned`/`out`) et niveau C (callbacks, `export`,
  `--header`, `--shared`).
- **Niveau B implémenté (1.3, 2026-12-11)** : modes de propriété
  `mut` / `owned` / `out` (préfixes de paramètres `extern def`,
  champ `ffi_mode` de l'AST ; mode écrit ailleurs — paramètre de
  `def` ordinaire, champ, type de retour — refusé par
  TOM-PARSE-013) ; matrice mode × type de spec/ffi.md §6.5 vérifiée
  au typage (TOM-TYPE-031) ; argument d'un paramètre `out` = nom
  d'une variable locale `let mut` (TOM-TYPE-032). Prototypes
  dérivés par mode sur les deux backends : emprunt lecture `const`
  y compris `const Nom *` pour les `extern struct` (note de
  FFI-F-02 résolue ; le test niveau A `struct_remplie` passe en
  `mut`, les aides en lecture de `struct_construite` sont `const`
  côté C), `mut` non const, `out` = adresse de la variable
  (scalaire `T *`, opaque `T **`, `extern struct` `Nom **` avec
  boîte fraîche allouée avant l'appel, `Option[opaque]` par
  temporaire pointeur répercuté). `mut` sur `Array[T]` :
  détachement copie-à-l'écriture (`tom_arr_detach` / instruction
  IR `detach`) avant l'appel si le tampon est partagé. `owned` sur
  `extern struct` : le code produit ne relâche pas la boîte ; les
  aides `tom_ffi_alloc` / `tom_ffi_free` / `tom_ffi_retain` sont
  devenues des symboles publics du runtime, appelables depuis une
  unité de traduction C séparée (preuve : test `owned_struct`).
  L'IR porte les modes dans l'en-tête `extern` et l'emplacement
  `%sN` comme argument `out` (snapshot I017). Tests : FFI bout en
  bout `mut_tableau` (avec cas de partage), `mut_struct`,
  `borrow_const`, `out_scalaire`, `out_opaque`, `out_option`,
  `out_struct`, `owned_struct` (× 2 backends) ; rejets K146–K151 ;
  parseur P176/P177 ; IR I017. Vérification LSan ciblée : aucune
  fuite ni double libération de boîte sur les tests `owned`/`out`
  (les seuls rapports sont les fuites de temporaires de chaînes
  préexistantes du backend C11, régime `detect_leaks=0` de
  `make sanitize` ; le backend LLVM est intégralement propre).
- **Niveau C implémenté (1.3, 2026-12-11) — la FFI 1.3 est
  complète** : callbacks (`fn(P…) -> R` en paramètre `extern def`,
  types du §7.1 sinon TOM-TYPE-030 ; à l'appel, `def` de niveau
  fichier de signature exacte ou lambda sans capture, sinon
  TOM-TYPE-033 ; trampolines sans environnement sur les deux
  backends — C11 `tom_cb_…`, LLVM `@tom_cb_<cible>` appelant
  l'adaptateur de fermeture à environnement nul ; patron contexte
  à poignée opaque et invocation différée couvert par un test) ;
  exports `export def` (mot-clé `export` actif,
  `spec/keywords.txt` à jour ; module principal seulement et
  signature conforme, sinon TOM-TYPE-034 ; mode incompatible
  TOM-TYPE-031 ; symbole C de nom exact par fonction enveloppe —
  C11 directe, LLVM depuis les lignes `export def` de l'en-tête
  IR, spec/ir.md ; conversions Array/String par copie
  `tom_ffi_arr_from` / `tom_ffi_str_from`, `extern struct` par
  retenue, callbacks reçus par adaptateurs d'entrée
  `tom_cbin_…`, répercussions `mut` / `out` ; un `export def`
  reste appelable depuis TOM comme une `def` ordinaire) ;
  en-tête généré `tomc build --header` (autonome C11 : garde
  d'inclusion, `TOM_FFI_ABI_VERSION 1` et garde de version
  majeure, typedefs opaques/miroirs des signatures, prototypes
  dérivés, aides publiques `tom_ffi_alloc` / `tom_ffi_free` /
  `tom_ffi_retain` / `tom_ffi_abi_version`) ; bibliothèque
  partagée `tomc build --shared` (exigence de `main` levée,
  FFI-G-12 ; C11 `cc -shared -fPIC` ; LLVM bitcode `-fPIC` puis
  `clang-18 -shared` sur le bitcode lié ; refus d'usage code 2
  hors `build` et avec `--manifest`). `tom_ffi_abi_version` est
  désormais un symbole public non statique du runtime (résoluble
  dans la bibliothèque partagée). TOM-SH : `export` et les
  signatures `extern` à callback refusés par TOM-BUILD-005
  (`err_export`, `err_extern_callback`), point fixe maintenu.
  Tests : harnais dédié `scripts/run_ffi_export_tests.sh`
  (callbacks synchrone/lambda/contexte et consommateur C sur
  en-tête généré, × 2 backends = 8 PASS) ; rejets K152–K155
  (033 ×2, 030, 034), module M008 (export en module importé,
  034) ; parseur P178 (TOM-PARSE-013) et P179. Version tomc
  **1.3.0**.
- **Validation par l'usage faite (1.3, 2026-12-11)** : programme
  TOM `tests/ffi_zlib/zlib_check` lié à la vraie libz système par
  `--link <libz.so>`, sans aucun shim C (déclarations `extern`
  directes depuis `<zlib.h>`) : `zlibVersion` (préfixe « 1. »
  vérifié, mineure non figée), `crc32`/`adler32` sur `String`
  (réponses connues pour « 123456789 » : 3421780262 et 152961502,
  adler initialisé à 1), `crc32_z` sur `Array[Byte]` (même réponse ;
  variante `size_t` documentée de zlib, TOM n'ayant pas de
  surcharge), `compressBound`, aller-retour gzip complet par
  `gzopen`/`gzwrite`/`gzclose`/`gzread` (52 octets relus identiques
  octet par octet ; le `.gz` produit est un gzip valide pour
  l'outil système). Harnais `scripts/run_ffi_zlib_tests.sh` branché
  dans `make test` (2 PASS, SKIP propre si libz absente), sorties
  identiques sur les deux backends. Note d'ABI consignée dans
  `spec/ffi.md` (FFI-D-05) : un retour C `int` lu comme `Int` est
  en pratique étendu à zéro — les codes d'erreur négatifs sont
  invisibles côté TOM, seuls les chemins de succès sont testables.
  Sanitizers sur les corpus `tests/ffi/`, `tests/ffi_export/` et
  `tests/ffi_zlib/` (ASan+UBSan, `detect_leaks=1`) : aucun défaut
  dur ; la passe a révélé et fait corriger trois déséquilibres de
  comptage de références aux frontières (commit dédié : relâche
  post-appel des arguments `extern` prêtés en C11 et en IR,
  retain de construction d'`extern struct` en IR aligné sur C11,
  relâche du temporaire de base après `get.field`/`get.index` en
  IR — fuite générale du backend LLVM, visible aussi hors FFI).
  Après correctif, il ne subsiste que les fuites de temporaires de
  chaînes (`tom_str_alloc`), régime préexistant documenté depuis
  le 0.3, aucune fuite attribuable à la machinerie FFI (boîtes,
  marshalling, trampolines, exports). Conformance : section FFI
  ajoutée (les trois harnais en contrôles croisés, FFI-J-02).
  Portes : `make test` gcc **1 179 PASS, 0 FAIL** ; `make test`
  clang-18 **1 179 PASS, 0 FAIL** ; `make sanitize` **1 179 PASS,
  0 FAIL** ; `make fuzz` vert (lexer 3 000, parser 1 500 + 300,
  différentiel 500 programmes, 0 échec) ; point fixe
  stage2.c ≡ stage3.c maintenu. `make conformance` : 6 PASS,
  1 FAIL — l'échec est la section livre, **préexistant** : les
  blocs `tomerr` 7 et 9 du chapitre 13 du livre affirment que
  `String` et `Array[Int]` sont refusés en paramètre `extern`,
  ce qui est faux depuis le niveau A (vérifié avec le tomc
  d'avant cette validation, commit `07aee12`) ; la mise à jour du
  livre relève de la phase suivante.
- **Version 1.3.0 livrée le 2026-12-11 — FFI complète (clôture
  du chantier 1.3)** : rapport de jalon `docs/milestones/1.3.md`
  (périmètre par phase, matrice de parité finale C11/LLVM,
  limites honnêtes : retours C `int` étendus à zéro, pas de type
  32 bits, pas d'`extern struct` par valeur, pas de callbacks
  avec captures, `owned` interdit sur Array/String, rappels
  depuis des fils étrangers non sûrs, FFI hors TOM-SH). Livre
  « Apprendre TOM » mis à jour : chapitre 13 réécrit pour la FFI
  complète (les deux blocs `tomerr` devenus faux au niveau A
  remplacés par des refus réels de la 1.3, vérifiés avec le tomc
  livré), annexes B et C actualisées, corrigés de l'annexe A
  (exercices 5 et 6), PDF régénéré (200 pages, livre 208/208
  blocs). `make conformance` : **7 PASS, 0 FAIL** — intégralement
  vert, section livre comprise. Archive
  `~/workspace/your_files/TOM-Developer-Kit-1.3.zip` vérifiée
  depuis une extraction fraîche (build + `make test` complets
  depuis l'extraction, `tomc --version` = 1.3.0). Horizons
  nommés, non livrés : Syzygy/Fathom pour SYBIL-TOM, pont Rust de
  TOM UI (spec/ffi.md §11).

- **Version 1.4.0 livrée le 2026-12-12 — Bibliothèque standard
  (clôture du chantier 1.4)** : rapport de jalon
  `docs/milestones/1.4.md` (OD-098 points 1 à 9, matrice de parité
  C11/LLVM des modules, limites honnêtes). Trois modules écrits en
  TOM, embarqués dans tomc : `std.json` (`enum JsonValue` en liste
  ordonnée de paires `JsonEntry` — ordre du texte et doublons
  conservés, recherche linéaire, première occurrence ; deux
  variants nombres `Integer`/`Floating` ; `JsonError` positionnée
  `offset`/`message` ; grammaire stricte RFC 8259, profondeur bornée
  à 128 ; `parse`/`stringify`/`pretty`, accesseurs
  `get`/`has`/`as_int`/`as_float`/`as_string`/`as_bool`, fonctions
  pures ; correctif d'aller-retour : les `Floating` entiers sont
  réémis avec « .0 » par `stringify` pour être relus `Floating`),
  `std.path` (`join`, `normalize`, `filename`, `dirname`,
  `extension`, `stem` — POSIX purement lexical, sémantique Windows
  non promise, écart assumé à la feuille de route) et `std.fs`
  (dix fonctions impures : `exists`, `is_dir`, `read_text`,
  `write_text`, `read_bytes`, `write_bytes`, `read_dir`,
  `make_dir`, `delete_file`, `delete_dir` — enveloppes renommées
  par le point 9 d'OD-098, au précédent de `std.io`, la primitive
  masquée de même nom s'appelant elle-même). Six primitives du
  prélude [prelude_1_4], toutes impures : `path_exists`,
  `path_is_dir`, `list_dir` (noms seuls, tri par ordre d'octets),
  `create_dir` (un seul niveau), `remove_file`, `remove_dir`
  (répertoire vide seulement) ; elles entrent dans TOM-SH
  (identifiants 43 à 48), les modules `std.*` 1.4 restent hors
  TOM-SH (TOM-BUILD-005), point fixe stage2.c ≡ stage3.c maintenu.
  Correctif resolver : la construction qualifiée des variants d'un
  `enum pub` étranger était refusée à tort par TOM-NAME-006 (la
  visibilité se lisait sur le nœud du variant, qui ne porte jamais
  `pub`) — `pub` se lit désormais sur la déclaration du type, dans
  le bootstrap comme dans tomc-sh (cas M009–M011, corpus selfhost
  `enum_qualifie`/`enum_nonpub`). Divergence connue préexistante,
  hors périmètre 1.4, consignée dans `spec/selfhost.md` : tomc-sh
  refuse un motif non qualifié portant sur un enum étranger
  (TOM-NAME-001) là où le bootstrap l'accepte. Tests : corpus
  `tests/stdlib/` branché dans `make test` (json 11 cas, path
  5 cas, fs 4 cas ; chaque cas sur les deux backends, répertoire
  vierge : 40 PASS) ; fuzz JSON à graine fixe (2 500 entrées,
  0 crash) ; section 7 de `make conformance` (corpus stdlib et
  fuzz JSON en contrôles croisés rattachés au catalogue). Portes :
  `make test` gcc **1 225 PASS, 0 FAIL** (1 179 de la 1.3, +46 au
  total, dont corpus stdlib 40, modules M009–M011 3 et corpus
  selfhost 2) ;
  `make test` clang-18 **1 225 PASS, 0 FAIL** ; `make sanitize`
  **1 225 PASS, 0 FAIL** ; `make fuzz` vert (lexer 3 000, parser
  1 500 + 300, différentiel 500 programmes, 0 échec) ;
  `make conformance` **9 PASS, 0 FAIL** (7 de la 1.3 + 2 de la
  section stdlib 1.4 ; livre 211/211 blocs). Livre « Apprendre
  TOM » mis à jour : chapitre 12 (sections `std.json`, `std.path`,
  `std.fs` et la règle de nommage du point 9 racontée comme leçon),
  annexe C (aide-mémoire), PDF régénéré (206 pages, 211/211
  blocs) ; PDF du kit TOM_02 régénéré par `make pdf`. Archive
  `~/workspace/your_files/TOM-Developer-Kit-1.4.zip` vérifiée
  depuis une extraction fraîche (build + `make test` complets
  depuis l'extraction, `tomc --version` = 1.4.0).

- **Version 1.5.0 livrée le 2026-12-12 — Écosystème (clôture de la
  feuille de route déléguée)** : rapport de jalon
  `docs/milestones/1.5.md` (rapports de travail des trois volets :
  `1.5-optimizer-travail.md`, `1.5-stdlib-travail.md`,
  `1.5-conformance-travail.md`). **Volet Optimizer (OD-099)** :
  couche TOM Optimizer formalisée dans `spec/optimizer.md`
  (architecture TOM-IR → TOM Optimizer → backends ; le PGO de la
  1.2 y prend sa place comme analyse de la couche, comportement
  inchangé) ; passes sur l'IR en fin de passe 5
  (`compiler/ir/optimizer.c`) : pliage de constantes gardé (une
  opération entière vérifiée n'est pliée que si elle ne peut pas
  échouer — débordement, diviseur nul, `INT64_MIN / -1` jugés en
  `__int128` exact ; sinon l'instruction reste et lève
  TOM-RUN-001/002) et élimination de code mort à liste blanche
  (blocs inaccessibles ; instructions inutilisées non fautives et
  sans effet seulement — opérations vérifiées, `get.index`,
  appels, `retain`/`release`, `make.*`, `store`, `check.contract`
  jamais éliminés) ; `--no-opt` (build, run, ir) rend l'IR
  strictement identique à celle de la 1.4.0 ; corpus différentiel
  `tests/optimizer/` (13 cas × 3 configurations + croisé PGO).
  tomc-sh n'implémente pas l'Optimizer (précédent OD-093).
  **Volet Stdlib (OD-100)** : douze primitives [prelude_1_5] —
  onze libm pures (`exp`, `tan`, `asin`, `acos`, `atan`, `atan2`,
  `hypot`, `floor`, `ceil`, `trunc`, `round` ; primitives car non
  dérivables proprement : domaine IEEE complet, pas de double
  arrondi) et `realtime_ns` (impure, CLOCK_REALTIME) — câblées
  partout, TOM-SH compris (identifiants 49–60) ; modules écrits en
  TOM : `std.math` (nouveau : `pi`/`e`/`tau` en fonctions,
  `log10`/`log2` dérivés de `log` avec perte bornée documentée,
  `abs_float`, `min_float`/`max_float`, `clamp`, degrés/radians,
  `is_nan`/`is_inf`/`is_finite`, `gcd`/`lcm`), `std.encoding`
  (nouveau, TOM pur : hexadécimal et base64 RFC 4648 sur
  `Array[UInt]` et enveloppes String, erreurs en valeur `None`),
  `std.time` étendu (`WallTime` distinct d'`Instant`, `Civil`,
  `to_civil`/`from_civil` en TOM pur, `format_iso`,
  `format_duration` — UTC seulement, fuseaux hors périmètre,
  domaine ≈ années 1677–2262) ; `std.collections` audité sain et
  couvert par un corpus dédié ; `std.regex`, `std.process`,
  `std.env` **reportés** par OD-100 points 8 à 10 (raisons
  consignées). Corpus `tests/stdlib/` : 7 modules, 74 PASS sur les
  deux backends. **Volet Conformance** : matrice
  `docs/conformance/matrice-contrats-zeta.md` — 174 règles
  normatives des deux piliers (92 contrats, 82 zêtas dont
  D-01 à D-12), statuts à la livraison : 145 COUVERT, 22 PARTIEL,
  7 TROU nommés ; 25 cas ajoutés (contrats C043–C054, compilateur
  K156–K165 et X139–X141, harnais zêta étendu) ; contrôle mécanique
  `scripts/check_matrice_conformance.py` (section 10 de la
  conformité). Trois écarts spec/compilateur consignés, **non
  corrigés** et non maquillés : EC-1 (R4 ne calcule pas les
  intervalles de la division et du modulo à diviseur sans zéro —
  TROU CT-6.8-02), EC-2 (marquage « débordement possible » du
  §6.3 contre annulation symbolique de R2 — PARTIEL CT-6.3-07,
  arbitrage requis), EC-3 (valeur Zeta en paramètre refusée par
  TOM-TYPE-001 au lieu du TOM-TYPE-028 prescrit — mineur,
  ZT-3-05). Portes : `make test` gcc **1 308 contrôles, 0 FAIL**
  (1 225 de la 1.4, +83 : corpus optimizer 13, corpus stdlib +34,
  contrats +12, compilateur +13, zêta +5, solde réparti sur les
  autres harnais) ;
  `make test` clang-18 **1 308, 0 FAIL** ; `make sanitize`
  **1 308, 0 FAIL** ; `make fuzz` vert (différentiel 500
  programmes, 0 échec) ; `make conformance` **13 PASS, 0 FAIL**
  (10 sections, livre 215/215 blocs, matrice cohérente) ; point
  fixe stage2.c ≡ stage3.c maintenu. Livre « Apprendre TOM » :
  chapitre 12 (horloge murale, sections `std.math` et
  `std.encoding`, exercice 7), chapitre 14 (PGO et Optimizer en
  §14.10, conformité en §14.13, exercice 6), annexes A (corrigés
  des exercices ajoutés) et C, PDF régénéré (209 pages, 215/215
  blocs vérifiés) ; PDF du kit TOM_02, TOM_04, TOM_05 régénérés
  par `make pdf`. Archive
  `~/workspace/your_files/TOM-Developer-Kit-1.5.zip` vérifiée
  depuis une extraction fraîche (build + `make test` complets
  depuis l'extraction, `tomc --version` = 1.5.0). **État de
  préparation TOM UI** (mission séparée du 18 déc.) : prérequis en
  place — FFI 1.3 (niveaux A/B/C, ABI versionnée, callbacks,
  exports, bibliothèques partagées) pour le pont Rust, stdlib 1.4
  et 1.5 ; restent hors langage : l'installation de cargo/rustc
  sur la machine, et `std.process`/`std.env` reportés (OD-100) si
  un besoin d'outillage les réclame. La feuille de route déléguée
  s'arrête à la 1.5 : aucun chantier ultérieur n'est lancé.

- **Version 1.5.1 livrée le 2026-12-12 — Conformité du prouveur
  (correctif)** : rapport de jalon `docs/milestones/1.5.1.md`.
  Les trois écarts consignés en 1.5 sont corrigés, le compilateur
  rejoint la spec dans les trois cas. **EC-2 (arbitrage OD-101,
  ratifié par Thomas le 2026-12-12, lecture A)** : le marquage
  « débordement possible » du §6.3 est absolu — R2 renonce à toute
  décision utilisant une sous-expression marquée, annulation
  symbolique comprise ; le cas limite `x <= INT64_MAX` /
  `result + 1 > result` retombe en RUNTIME_CHECKED (cas permanent
  C055) ; clarification rédactionnelle au §6.3, fond inchangé.
  Seul changement sur les cas existants : C031, PROVED inchangé,
  crédit R2 → R4 (la sous-expression `2 * x` est marquée faute de
  borne basse sur `x` ; R4 décide par sa borne haute exacte sous
  son régime §6.8). **EC-1** : R4 applique désormais §6.8 à la
  liaison de `result` (intervalle compositionnel de l'expression
  de retour) — division et modulo à diviseur sans zéro prouvés
  via `result`, signes couverts (cas C056 à C059) ; CT-6.8-02
  passe COUVERT. **EC-3** : une valeur Zeta passée en paramètre
  (fonction ordinaire ou builtin), fournie pour un champ de
  struct ou affectée est refusée par TOM-TYPE-028 comme prescrit
  par `spec/zeta.md` §3 (cas K166 à K169) ; ZT-3-05 passe
  COUVERT. Matrice après correctif : 148 COUVERT, 20 PARTIEL,
  6 TROU. Portes : `make test` gcc, clang-18 et `make sanitize`
  **1 317 contrôles, 0 FAIL** (1 308 de la 1.5, +9 cas : C055–C059,
  K166–K169) ; `make fuzz` vert ; `make conformance` **13 PASS,
  0 FAIL** (matrice cohérente, livre 217/217 blocs) ; point fixe
  stage2.c ≡ stage3.c maintenu ; mutations du prouveur : 4/4
  toujours détectées.

- **Version 1.5.2 livrée le 2026-12-12 — Backend C11 : types
  génériques abstraits (correctif)** : rapport de jalon
  `docs/milestones/1.5.2.md`. Défaut isolé par la vérification par la
  compilation de la spécification 0.2 de TOM Flow (sondes s-d9c et
  s-d9d-v2) : une struct générique à champ `Array` manipulée depuis
  un corps générique produisait un C invalide (TOM-BUILD-001) sur le
  backend C11, alors que le code est légal (OD-007) et que le backend
  LLVM l'exécutait correctement. Cause racine : trois sites du
  backend C11 émettaient des références à des spécialisations
  abstraites (types contenant un paramètre de type), que le backend
  n'émet jamais par ailleurs — les callbacks
  `tom_arr_retain/release_<élément>` d'`emit_helpers` et les typedefs
  Option/Result/fn d'`emit_type_rec` ; gardes `type_has_param`
  ajoutés, en cohérence avec la discipline déjà appliquée aux
  typedefs de types utilisateur, aux helpers composites, aux aides
  d'égalité et à `collect_op_specs`. Défaut voisin corrigé dans le
  même chantier : l'expression d'accès à l'élément de l'aide
  d'égalité d'un tableau était formée dans un tampon de 64 octets et
  tronquée pour les noms C de types longs (programme légal sans
  génériques, TOM-BUILD-001) ; construction dynamique désormais.
  Famille couverte et figée par les cas permanents M012 (reprise de
  s-d9c), M013 (reprise de s-d9d-v2), X142 à X146 (variantes :
  tableaux imbriqués, Option, Result, enum générique à charge Array,
  struct générique imbriquée), X147 (égalité, nom long) et le cas de
  parité P24. Aucun changement de langage, de spécification ni de
  statut de preuve. Le backend LLVM n'est pas modifié ; sa limite
  TOM-BUILD-004 sur les structs génériques imbriquées en argument de
  type (OD-078) est inchangée.

- **Version 1.6.0 livrée le 2026-12-12 — TOM Flow (bibliothèque
  standard)** : rapport de jalon `docs/milestones/1.6.0.md`. Ajout
  d'un module de bibliothèque standard, sans aucun changement du
  compilateur ni d'aucune règle du langage : `std.flow`
  (`stdlib/flow.tom`, embarqué dans tomc, importable par
  `import std.flow`), issu du cahier des charges TOM Flow 0.1/0.2 et
  des arbitrages D1–D10 de Thomas. Étape 0.3 (core) : `where`,
  `map`, `first`, `last`, `each`, trait `Ordre` et `sort_by`,
  `render`, `sum_int`, `sum_float`, `mean`, erreur unifiée
  `DataError` et passerelles `read_json`/`write_json`. Étape 0.4
  (regroupement, rendue possible par le correctif C11 de la 1.5.2) :
  struct `Groupe[K, T]`, trait `Egalite`, `group_by`, `count_by` —
  ce dernier en lecture « positions » : ses `Groupe[K, Int]`
  regroupent les indices des occurrences, l'effectif d'une clé est
  `array_len(elements)`, cohérent avec `group_by` par construction ;
  lecture à faire ratifier par Thomas. Corpus
  `tests/stdlib/flow` F01–F12 sur les deux backends ; le cas F13
  (type clé utilisateur à égalité définie) passe sur C11 mais reste
  hors corpus, bloqué sur LLVM par la frontière préexistante OD-078
  (TOM-BUILD-004), preuve dans
  `tests/stdlib/flow/hors-corpus-od078/`. Statut « Testée (Linux) »
  inchangé.

## Socle natif macOS ARM64 livré le 2026-12-27 — J3

- **Cible validée** : macOS 27.2 sur Apple Silicon, assemblage et liaison
  par Apple clang. `compiler/backend_native/nativegen_arm64.c` est sélectionné
  par le pilote uniquement sous macOS arm64 ; le générateur x86-64 historique
  reste inchangé sur les autres cibles.
- **Socle** : fonctions Int avec zéro à huit paramètres (x0–x7), valeurs
  Int/Bool en emplacements de pile de huit octets, constantes Int64 par
  movz/movk, appels TOM directs, aides arithmétiques du runtime, formes natives
  prouvées PGO, comparaisons, branchements, retours et point d'entrée C.
  Prologue/épilogue `stp`/`ldp x29, x30`, symboles Mach-O préfixés par `_`,
  labels assembleur-locaux `L…` et adresse du chemin source par
  `adrp`/`add @PAGEOFF`.
- **Refus explicite** : types utilisateur, agrégats, chaînes, UInt/Float,
  FFI, exports, fermetures et retain/release sont hors J3 et produisent
  TOM-BUILD-006. Maximum de 256 emplacements et huit paramètres par fonction,
  127 caractères par nom de cible d'appel ; aucun repli silencieux vers C11/LLVM.
- **Validation** : `make test` complet exit 0 ;
  `scripts/run_macos_native_arm64_tests.sh` — 13 PASS, 0 FAIL. Dix programmes
  comparés à C11 et LLVM en mode par défaut et `--no-pgo --no-opt` (codes,
  stdout, stderr), dont eq/!= Bool, divisions négatives et bornes INT64_MIN ;
  refus d'une chaîne hors socle, déterminisme de l'assembleur et du binaire,
  patrons Mach-O/AArch64 et trois gardes C sur les IR malformés. Le harnais est
  branché dans `make test` et ignoré hors macOS arm64 ou sans LLVM 18 Homebrew.
  Rapport `docs/milestones/native-arm64-j3.md`.
- **Limites** : J4-J5 restent à faire pour les agrégats et le reste du langage ;
  aucune mesure de performance du backend natif arm64 n'est revendiquée à J3.

## Portage macOS ARM64 livré le 2026-12-27 — backend LLVM (OD-102)

- **Cible validée** : macOS 27.2 sur Apple Silicon (`arm64`), LLVM 18.1.8
  Homebrew (`clang-18`, `llvm-link`). Le backend C11 reste le défaut ;
  OD-102 ne modifie pas le backend `--backend native` (le socle J3 est
  documenté séparément ci-dessus).
- **Outillage** : recherche de `clang-18` et `llvm-link-18` dans `PATH`,
  puis repli macOS sur `/opt/homebrew/opt/llvm@18/bin` et
  `/usr/local/opt/llvm@18/bin` ; `llvm-link` non suffixé n'est accepté
  que dans ce préfixe versionné. Échec : TOM-BUILD-004, code 3.
- **Cible LLVM IR** : sous macOS, l'émetteur n'impose ni triple ni data
  layout x86-64 ; Clang 18 choisit la cible native pour le runtime, le
  programme et la liaison. Seul l'avertissement `override-module` est
  désactivé.
- **ABI AAPCS64** : attributs `sret` sur les déclarations et appels des
  résultats de 24 octets ; `Option[String]` rendu par `tom_b_arg`
  déclaré et appelé en `[2 x i64]`. Signatures relevées avec l'oracle
  clang 18.1.8 et verrouillées par le test macOS.
- **Mach-O** : les exécutables sont liés sous un nom fixe puis installés
  sous le nom demandé, donc reproductibles ; `--shared` conserve son
  chemin final comme `install name`.
- **Validation** : `make test` exit 0 — lexer 67, parser 125, compilateur
  337, modules 13, stdlib 98, macOS 13, `tomc test` 3, contrats 61, IR 39,
  Optimizer 13, parité 42, ZÊTA 19, FFI 36, exports 8, zlib 2, lint 17,
  format 58, outillage 370, manifeste 15, auto-hébergement 41 ; PGO
  séparé 22/22. Les deux backends C11 et LLVM passent la stdlib, la
  parité, la FFI et zlib.
- **Limites** : portage validé sur macOS ARM64 uniquement, pas sur Mac
  Intel ; backend natif inchangé par OD-102 ; rapport
  `docs/milestones/macos-llvm-arm64.md`.

## Baseline vérifiée le 2026-12-09 (étape 0 de la mission 0.1 → 1.0)

- `make CC=gcc test` : lexer 47, parser 55, compilateur 59, lint 10, outillage 48 = **219 PASS**, exit 0.
- `make CC=clang test` : **253 PASS** (outillage 82) — clang 18.1.3 installé sur la VM le 2026-12-09 (`apt-get install clang`) ; l'écart 219/253 venait uniquement de l'absence de clang, qui faisait sauter les contrôles clang de `scripts/check_tooling.sh` (§1 et §3).
- Dépôt git initialisé dans le kit canonique : commit baseline 0.1.0, puis `.gitignore` (`build/` hors suivi).

## Implémentation

Compilateur complet du sous-ensemble 0.2 : `tomc` (voir `docs/COMPILER.md`).

Audit du 2026-12-09 (`docs/audit/`) : 55 constats, 12 décisions proposées (DR-01 à DR-12, **non ratifiées**). Corrections faites sans nouvelle sémantique : garde de pile (TOM-RUN-007), `tomc lint` (TOM-LINT-001 à 004, dont le lint d'OD-032), labels secondaires, pilote sans shell et builds reproductibles.

## À ratifier
Opérateurs bit à bit sous forme d'opérateurs (OD-004, reporté : fonctions en 0.2), wrapping explicite (OD-001), concurrence (OD-013), héritage (OD-008), ABI/FFI détaillée (OD-009, OD-011), GC (OD-010, après 0.3). La syntaxe des génériques (OD-007, 0.3) est ratifiée depuis le 2026-12-09 et retirée de cette liste. La règle d'orphelin des traits est tranchée par DR-13 (OD-068, 2026-12-09).

## Projets de test supplémentaires (hors AGENT_MISSION.md)

Feuille de route « 14 Projets Hors Ligne » (`~/workspace/user/files/Feuille_de_route_et_projets_de_test___Langage_TOM.pdf`, extraite le 2026-12-09) : PRJ-01 à PRJ-14, progressifs, 100 % hors ligne (calculatrice sécurisée, mots de passe, bonneteau, bâtonnets, notes, to-do, contacts/recettes, loto, morpion Minimax, chat modéré, blind test, vide-frigo, parking, tournoi). Ils exigent enum/struct, `Array`, `match` étendu, `Result`/`Option`, fonctions pures vs E/S et E/S fichiers : ils sont intégrés au plan comme corpus de validation des jalons 0.2 (PRJ-01, PRJ-02, PRJ-04), 0.3 (PRJ-03, PRJ-05 à PRJ-08) et 0.5 (PRJ-09 à PRJ-14, avec stdlib et modules). Le fichier `CAHIER-DES-CHARGES-0.2-0.4.md` fourni dans le même lot concerne le projet R-Compiler, pas TOM : sans effet sur cette mission.
