# TOM ZÊTA — Rapport d'audit, phase 1

**Statut : rapport d'audit technique (phase 1 du cahier des charges
ZÊTA, §46). Aucune modification de code, de spec ou de tests n'a été
faite pour ce rapport ; la phase 2 (spécification formelle) n'est pas
commencée.** Date : 2026-12-09. Dépôt audité :
`~/workspace/tom/TOM_Developer_Kit_0.1.0`, état 0.4 livré (commit de
clôture `734734f`, arbre propre sauf `docs/proposals/` non suivi).

**Méthode.** Chaque affirmation ci-dessous a été vérifiée dans le code
ou la spec du dépôt (fichiers cités). Baseline revérifiée pendant
l'audit : `make CC=gcc test` termine avec le code 0, toutes les
sections affichées à `PASS, 0 FAIL` (la clôture 0.4 documente
691 PASS sous gcc et sous clang, voir `spec/STATUS.md`).

**Décisions récentes intégrées à cet audit (informations de Thomas,
2026-12-09) :**

1. Les 6 questions ouvertes des contrats du jalon 0.4 sont tranchées
   par délégation à Muse (à enregistrer dans
   `spec/OPEN_DECISIONS.md` au démarrage du 0.5) : FAILED non bloquant
   (avertissement) ; contrôle à l'exécution conservé même quand
   PROVED ; `result` non réservé globalement (liaison contextuelle
   dans `ensures`) ; égalité structurelle `==`/`!=` à introduire
   partout en 0.5 (enum, struct, Array, Option, Result,
   récursivement) ; ordre P0–P5 conservé ; pas de clauses sur le
   prélude (leurs codes d'erreur dédiés TOM-RUN-009/010 conservés).
   Conséquences pour ZÊTA : §3, conflits C-12 et C-13.
2. **« ZÊTA sera la touche finale »** : le séquencement proposé (§4)
   place ZÊTA en dernier, après les jalons centraux.

---

## 1. État réel vérifié du dépôt (0.4)

### 1.1 Architecture et passes

`tomc` est un pilote unique (`compiler/driver/tomc.c`, 687 lignes) qui
enchaîne les six passes dans `load()` : une passe ne s'exécute que si
les précédentes n'ont produit aucune erreur. La passe 6 (codegen) est
invoquée par les commandes `build`/`run`.

| Passe | Fichier | Rôle vérifié |
|---|---|---|
| 1 Lexer | `compiler/lexer/lexer.c` (772 l.) | tokens, indentation (pile, multiples de 4), commentaires conservés pour `fmt` |
| 2 Parser | `compiler/parser/parser.c` (1 631 l.) | AST `TomNode` (voir §1.3) |
| 3 Resolver | `compiler/resolver/resolver.c` (682 l.) | symboles `TomSymbol` (BUILTIN, CTOR, USER_CTOR, FUNC, PARAM, RESULT, LOCAL), types utilisateur déclarés |
| 4 Typecheck | `compiler/typecheck/typecheck.c` (1 444 l.) | types par id de nœud (tables latérales, AST jamais modifié), pureté DR-01 |
| 5 Verifier | `compiler/verifier/verifier.c` (1 400 l.) | obligations de contrats, prouveur R1/R2/R3 |
| 6 Backend C11 | `compiler/backend_c11/codegen.c` (1 946 l.) | émission C directe depuis l'AST, monomorphisation par file de travail |

Outils rattachés : `compiler/fmt/fmt.c` (imprimante pilotée par
l'AST), `compiler/lint/lint.c` (TOM-LINT-001 à 005), manifeste de build
(`compiler/driver/manifest.c`, SHA-256 maison `compiler/common/sha256.c`),
runtime unique `runtime/tom_runtime.h` (673 lignes, embarqué dans
chaque programme produit par `tools/embed.c`).

### 1.2 Ce qui existe et sur quoi ZÊTA peut s'appuyer

- **Fonctions** `def` (pub, pure), paramètres typés, retour explicite
  seul (OD-038 ratifié). Génériques par monomorphisation (OD-007) :
  `def f[T](x: T)`, appel `f[T](x)`, crochets exigés partout, cap
  1 024 spécialisations, corps vérifié une fois avec `T` abstrait.
- **Types** : représentation internée (`compiler/common/prelude.h`) —
  `TomType` est un identifiant dans une table unique ; sortes fermées :
  `BASE` (Int, UInt, Float, Bool, String, Unit, IoError, ParseError),
  `OPTION`, `RESULT`, `ARRAY`, `USER` (nom + arguments), `TYPE_PARAM`.
  L'égalité de types se teste par `==` sur l'identifiant interné.
- **enum/struct** (0.3), `match` exhaustif, `Array[T]` par valeur
  (comptage de références, copie à l'écriture), `for` sur tableaux.
- **Option/Result et `?`** (OD-065) ; modèle d'erreur formalisé
  (`spec/error-model.md`) : `Result` pour les erreurs métier, erreurs
  fatales TOM-RUN-* code 101, pas d'exceptions (DR-11).
- **Contrats** (0.4) : clauses `requires`/`ensures` en tête de corps de
  fonction (`TOM_N_CONTRACT`), `result` lié dans `ensures`, prouveur
  sûr et limité R1 (constantes Int/UInt/Bool), R2 (intervalles Int
  linéaires), R3 (`if` englobant) ; statuts PROVED / RUNTIME_CHECKED /
  UNKNOWN (jamais produit en 0.4) / FAILED (avertissement
  TOM-VERIFY-002) ; rapport `tomc check --contracts` humain + JSON
  normatif ; violation à l'exécution TOM-RUN-011.
- **Pureté** (DR-01) : `pure def` vérifié, classification nominale et
  transitive ; prélude : impurs = `stdout_write`, `stdin_read_line`,
  `random_int` ; tous les autres purs.
- **Prélude réel** (`spec/stdlib-api.toml`, sections ratifiées) :
  35 fonctions dont `concat`, `byte_len` (longueur **en octets**),
  conversions, `bit_*`/`shl`/`shr`, `array_new/array_len/array_push`.
- **CLI réelle** (`spec/cli.toml`, `compiler/driver/tomc.c`) :
  `tomc check|build|run|lint|fmt|explain` ; `--format human|json`,
  `--emit-c`, `--manifest`, `--contracts` (check seulement),
  `--backend` (seul `c11` accepté), `--target native`. Codes de
  sortie 0/1/2/3 (OD-014). `tomc test` spécifié mais **non
  implémenté**.

### 1.3 Ce qui est vérifié ABSENT (ne pas supposer le contraire)

| Élément | Preuve de l'absence |
|---|---|
| Traits | `trait`/`impl` = mots **réservés** (`spec/keywords.txt`), rejet TOM-PARSE-004 ; aucun nœud AST, aucune table |
| Lambdas, fonctions comme valeurs | aucun nœud AST ni sorte de type fonction ; « fonction comme valeur » figure dans le résumé de TOM-TYPE-006 (`spec/diagnostics.toml`) comme non supporté ; aucun token `=>` au lexer |
| Modules / `import` | `import`/`module` réservés ; un fichier = un programme ; symboles visibles dans tout le fichier (OD-045) |
| Backend LLVM | `tomc build --backend llvm` → erreur TOM-BUILD-002 « backend LLVM non disponible » (`compiler/driver/tomc.c`) ; aucun code LLVM dans le dépôt |
| IR | aucune : la passe 5 produit des obligations, la passe 6 émet du C directement depuis l'AST (DR-09 : IR en fin de passe 5, prévue en 0.6) |
| Safe/Unsafe | `unsafe` réservé seulement ; DR-08 partie B reportée après la FFI (0.6) ; tout le langage 0.4 est « sûr » sans distinction |
| Méthodes | l'accès membre `a.b` n'existe que pour les **champs de struct** : typecheck, `compiler/typecheck/typecheck.c` — « seul un struct a des champs » (TOM-TYPE-006) ; aucun appel de méthode, aucun récepteur implicite |
| `Map`, `Instant`, `Duration` | `[declared_only]` dans `spec/types.toml` : **refusés** en annotation (TOM-TYPE-006) ; le module `time` de `stdlib-api.toml` est documentaire (`monotonic_now`, `elapsed` ne sont pas des builtins) |
| E/S fichiers | `read_file`/`write_file` figurent dans un `[[module]]` documentaire de `stdlib-api.toml` (statut `catalogue-proposed`), **pas** dans le prélude ratifié ni dans `compiler/common/prelude.c` |
| API chaînes riche | aucun `trim`, `lowercase`, `uppercase` ni propriété `length` dans la spec, le prélude ou le runtime (recherche exhaustive négative) |
| `zeta`, `yield`, `context`, `effects` | absents de `spec/keywords.txt` (même pas réservés) et de la table des mots-clés du lexer |
| `>>`, `>>?` | absents de `spec/operators.toml` ; au lexer, `>` ne produit que `GT` ou `GE` : `a >> b` se lexerait aujourd'hui en deux tokens `GT GT` |
| Horloge pour l'utilisateur | le runtime n'utilise `timespec_get` que pour la graine de `random_int` (`runtime/tom_runtime.h`) ; aucun type temps exposé |
| Profils de build | aucun : options C fixes `-std=c11 -O2`, `--target native` seul |

---

## 2. Cartographie d'impact

Pour chaque composant du cahier des charges : où il se branche dans
l'existant, et l'ampleur (F = faible, M = moyenne, É = élevée).

| Composant ZÊTA (CdC) | Lexer | Parser/AST | Resolver | Typecheck | Verifier | Codegen C11 | Runtime | Driver/CLI | fmt/lint | Prérequis externes |
|---|---|---|---|---|---|---|---|---|---|
| Déclaration `zeta` (§6) | M (mot-clé) | É (nouveau `top_decl`, nœud dédié) | M (nouveau genre de symbole) | É (signature, corps) | M (contrats) | É (abaissement en fonction + descripteur) | F | F | M | — |
| Référencement `zeta nom` (§8) | F | É (nouvelle forme d'expression) | M | É (type d'une référence) | — | É (valeur ou élimination statique) | M/É selon représentation | — | M | fonctions comme valeurs (0.5) si valeur de première classe |
| Composition `>>` (§9) | M (nouveau token) | M (nouvel opérateur binaire) | — | É (compatibilité Output/Input, contextes, effets) | M | É (chaînage d'appels) | F si statique | — | M | — |
| Composition `>>?` (§9.2) | M (`>>?`, conflit avec `?`) | M | — | É (déballage Option/Result, erreurs) | M | M | F | — | M | DR-13 (0.5/0.6) |
| Exécution `.run(...)` (§10) | — | M | — | É (forme d'appel) | — | É | M/É | — | F | décision méthodes vs fonctions (D-02) |
| Contextes (§11–13) | M (mot-clé/clause) | É (clause + littéral `context {…}`) | É (ressources nommées) | É (fusion, conflits, injection) | M | É (paramètres cachés ou structure) | M | — | M | modules 0.5 (provenance des types de ressources) |
| Contrats (§14–15) | F (déjà là) | F (réutilisation `TOM_N_CONTRACT`) | F | M (portée des clauses sur une zeta) | M (obligations rattachées aux zêtas) | M (contrôles émis par l'abaissement) | F (TOM-RUN-011 existe) | F (rapport `--contracts`) | F | décisions 0.4 tranchées (voir C-12) |
| Effets (§17–18) | M (clause) | M | — | É (propagation, compatibilité) | M | F | — | — | M (lint effets mal déclarés) | `pure def` (existe) ; Safe/Unsafe (0.6) pour la catégorie Unsafe |
| Zeta Trace (§19) | — | — | — | — | — | M (instrumentation conditionnelle) | É (horloge, émission, étapes) | M (`--zeta-trace`) | — | stdlib temps (0.5) ; décision canal/format (D-11) |
| Zeta Graph (§21–22) | — | — | M (graphe depuis les tables) | M | F | — | — | É (`--zeta-graph`, émetteurs DOT/JSON) | — | IR (0.6) si le graphe doit refléter les optimisations |
| Optimisations (§30) | — | — | — | — | M | É (fusion, inline, élimination) | — | — | M | IR 0.6 fortement recommandée |
| Parallèle / cache (§31–32) | — | — | — | — | — | — | — | — | — | **hors périmètre v1 (CdC §XVII)** ; effets + pureté suffisent à l'analyse documentaire |
| tomfmt (§43) | F | M (cas d'impression pour chaque nouveau nœud) | — | — | — | — | — | F | É | — |
| tomlint (§44) | — | — | M (zêtas inutilisées : analogue aux symboles) | M | M | — | — | F | É | — |
| Documentation/exemples (§40–41) | — | — | — | — | — | — | — | — | — | exemples compilables : dépendent de la stdlib réelle (voir C-03) |

**Conclusion de la cartographie.** Aucune septième passe n'est
nécessaire : déclaration et référencement vivent en passes 2–4,
contrats et effets en passes 4–5, composition et contextes en passes
4 et 6, Trace et Graph sont des sorties du pilote au même titre que le
rapport `--contracts` (précédent existant : la passe 5 produit un
rapport que seul le pilote affiche). Le coût se concentre sur le
**typecheck** et le **codegen**, pas sur le lexer.

---

## 3. Conflits et écarts détaillés

Format : énoncé précis — origine — solution proposée — impact.

### C-01 — `yield` (CdC §6) contre `return` explicite seul (OD-038) — BLOQUANT

Le CdC fait terminer les corps de zêtas par `yield cleaned` /
`yield Ok(...)`, tout en demandant (§6) de « choisir une convention
unique entre yield et return selon les conventions actuelles ».
Origine : les conventions actuelles sont tranchées — OD-038 ratifié :
`return` explicite seul, retour obligatoire sur tous les chemins,
aucune valeur de dernière expression. `yield` n'existe ni dans
`keywords.txt` ni au lexer ; en programmation, `yield` évoque en
outre les générateurs (suspension/reprise), sémantique absente de
TOM et hors périmètre du CdC. Solution proposée : les corps de zêtas
utilisent `return`, comme les fonctions ; les exemples du CdC sont
réécrits en phase 2. Impact : **faible** si tranché ainsi (aucun code
à changer) ; **élevé** si `yield` est retenu (nouveau mot-clé,
nouvelle instruction, interaction avec l'analyse « tous les chemins
retournent », le prouveur R3 et les sorties de contrats).

### C-02 — Syntaxe de méthodes partout dans les exemples, méthodes absentes de TOM — BLOQUANT

Les exemples du CdC supposent des méthodes et des propriétés :
`email.trim().lowercase()`, `email.length`, `result.length`,
`db.find(id)`, `registration.run(raw_email)`,
`user_score.run(...)`. Vérifié : TOM n'a **aucune** méthode ;
`a.b` n'accède qu'à un champ de struct (typecheck : « seul un struct
a des champs », TOM-TYPE-006) ; `String` n'a pas de champ `length`.
Origine : exemples écrits dans un style orienté objet étranger à
TOM 0.4 ; la question « méthodes vs fonctions » est d'ailleurs restée
ouverte dans DR-13 (§10, question 1). Solution proposée : décision
D-02 — soit introduire une forme de méthode (chantier langage à part
entière : récepteur, résolution, interaction avec les traits 0.5),
soit réécrire les exemples en fonctions (`run(registration,
raw_email)`, `byte_len(email)`…) et réserver `.run` à une éventuelle
décision ultérieure. Impact : **élevé** — ce choix détermine la
grammaire de l'exécution ZÊTA et une partie de son identité
syntaxique.

### C-03 — API supposée par les exemples contre API réelle — MOYEN

`trim()`, `lowercase()` n'existent pas ; la longueur d'une chaîne
s'obtient par `byte_len(String) -> Int` (**octets** UTF-8, pas
caractères) ; `read_file` (§17 du CdC, exemple `load_config`) n'est
qu'une entrée documentaire non ratifiée de `stdlib-api.toml`, pas un
builtin ; les types `Database`, `User`, `UserId`, `DbError`,
`ScoringConfig`, `Config`, `MathError` des exemples ne sont pas
définis dans TOM (ils devraient être déclarés par l'utilisateur ou la
stdlib d'un domaine qui n'existe pas). Origine : exemples écrits
contre une stdlib imaginée. Solution proposée : en phase 2, réécrire
les dix exemples (§41) contre le prélude réel et des types
utilisateur déclarés dans l'exemple même ; noter au passage que
l'ajout éventuel de `trim`/`lowercase` à la stdlib relève du jalon
0.5 (stdlib en TOM), pas de ZÊTA. Impact : **moyen** (documentation
et exemples ; aucun conflit de fond).

### C-04 — Mots-clés `zeta`, `yield`, `context`, `effects` absents, même des réservés — MOYEN

Vérifié dans `spec/keywords.txt` et la table du lexer : aucun des
quatre n'existe, même au statut `reserved`. Aujourd'hui `zeta` et
`context` se lexent comme des identifiants ordinaires : les rendre
actifs cassera tout programme qui les utilise comme noms (risque
faible, langage jeune, mais la procédure du projet impose de le
consigner). Origine : les mots réservés ont été fixés par OD-017
avant le projet ZÊTA. Solution proposée : en phase 2, ajouter `zeta`
(et `context`/`effects` si la décision D-05/D-06 les retient comme
mots-clés plutôt que comme identifiants contextuels) à
`keywords.txt`, d'abord `reserved` dans un jalon de transition si l'on
veut un diagnostic doux, sinon directement `active`.
`scripts/check_keywords.sh` impose déjà la synchronisation
lexer/spec. Impact : **moyen**.

### C-05 — Opérateur `>>` et `>>?` : lexique, précédence, collision avec `?` — MOYEN

`spec/operators.toml` (OD-003 ratifié) fixe les niveaux : `or` 10,
`and` 20, comparaisons 30 (non associatives), `+ -` 40, `* / %` 50,
unaires 60, postfixes (`.`, `[]`, `()`, `?`) 70. `>>` n'y figure pas.
Au lexer, `>` ne connaît que `>` et `>=`. Points vérifiés : pas de
collision avec les génériques (TOM écrit `f[T]`, pas `f<T>` — le
problème C++ du `>>` fermant n'existe pas) ; en revanche `>>?` entre
en tension avec le postfixe `?` (niveau 70) et avec `>=` si le lexer
ne prend pas le plus long préfixe (`>>?` doit être un seul token,
avant `>=`). Pour la précédence : une composition doit lier **moins
fort** que les appels et les comparaisons, et être associative à
gauche pour lire `a >> b >> c` de gauche à droite ; un niveau nouveau
**25** (entre `and` 20 et comparaisons 30) ou **15** est à proposer
en phase 2 — jamais au niveau 30 (les comparaisons y sont non
associatives, TOM-PARSE-003 interdirait `a >> b >> c` par
contamination si l'on mélangeait les niveaux). Origine : table de
précédence ratifiée avant ZÊTA. Solution proposée : token unique
`>>` et token unique `>>?` au lexer (plus long préfixe), niveau de
précédence dédié, associativité gauche, exemples acceptés/rejetés
exigés par le CdC §24. Impact : **moyen** (lexer + parser +
`operators.toml` + fmt).

### C-06 — Clause `context` incohérente dans le CdC lui-même (§11 contre §12, et contre §6) — BLOQUANT pour la grammaire

Au §6, la déclaration porte `:` en fin de signature et les contrats
sont **dans** le corps. Au §11, la signature n'a **pas** de `:` :
c'est la ligne `context (db: Database):` qui porte le `:` et ouvre le
corps. Au §12, les deux exemples mélangent les deux formes
(`zeta find_user(...) -> Result[User, DbError]` suivi de `context
(db: Database):`, puis `zeta calculate_score(user: User) -> Score`
suivi de `context (config: ScoringConfig):`). Aucune des deux formes
ne dit où vont `requires`/`ensures` quand un contexte est présent.
Origine : cahier des charges rédigé par morceaux. Le précédent TOM
existant plaide pour l'uniformité : en 0.4, `requires`/`ensures` sont
des **instructions en tête de corps** (`contract_clause` dans
`spec/grammar.ebnf`, TOM-PARSE-009 si mal placées), pas des éléments
de signature. Solution proposée : décision D-05 — forme unique, de
préférence des clauses en tête de corps alignées sur les contrats
(`context db: Database` puis `effects …` puis corps), la signature
gardant son `:` comme `def`. Impact : **élevé** sur la grammaire,
**faible** si tranché avant la phase 2.

### C-07 — Catégories d'effets contre l'existant : `pure def` binaire, et des catégories sans référent — ÉLEVÉ

Le CdC §17 demande Pure / IO / State / Database / Network / Unsafe,
propagation par composition, et « un Unsafe ne devient jamais
implicitement Safe ». Vérifié : TOM ne connaît qu'une pureté
**binaire et nominale** (DR-01 : `pure def`, TOM-TYPE-013, prélude
classé à la main). Il n'existe **aucun** type ni aucune fonction
Database ou Network dans le langage (les modules `net`/`sync` de
`stdlib-api.toml` sont vides et documentaires) ; il n'existe pas
d'état global mutable auquel rattacher `State` (que des `let mut`
locaux) ; `Unsafe` n'existe pas (mot réservé, DR-08 partie B après la
FFI, jalon 0.6). Origine : le CdC projette des domaines que la
stdlib n'a pas. Solution proposée : en v1, un ensemble **fermé et
déclaratif** d'effets vérifié par comparaison d'ensembles lors des
compositions, adossé à la classification existante (Pure = DR-01 ;
IO = les trois builtins impurs et leurs successeurs) ; Database et
Network ne deviennent vérifiables que lorsqu'un module stdlib les
incarne (0.5+) ; Unsafe reste déclaratif jusqu'au 0.6, sans
prétendre à une vérification que le langage ne peut pas faire.
Impact : **élevé** (sémantique) mais borné si l'ensemble reste fermé
et déclaratif, comme le CdC §17 l'autorise (« ne pas imposer
immédiatement un système complet de types d'effets »).

### C-08 — Commandes écrites `tom …` contre CLI réelle `tomc …` — FAIBLE

Le CdC écrit `tom run --zeta-trace` et `tom build --zeta-graph`.
La CLI réelle est `tomc` (`spec/cli.toml`) ; aucun binaire `tom`
n'existe. Noté aussi : `cli.toml` [commands.build] mentionne déjà
`--backend c11|llvm` dans sa syntaxe alors que le pilote rejette
`llvm` (TOM-BUILD-002) — précédent de divergence doc/code à ne pas
reproduire pour `--zeta-*`. Solution proposée : `tomc run
--zeta-trace`, `tomc build --zeta-graph`, en suivant le modèle de
`--contracts` (option propre à une commande, refusée ailleurs avec
le code 2). Impact : **faible**.

### C-09 — Représentation de `Zeta<Input, Output, Context, Effects>` sans HKT — BLOQUANT (conception)

DR-13 ratifiée interdit les HKT : pas de paramètre qui soit un
constructeur de type. Or sur les quatre paramètres du modèle
conceptuel, deux ne sont **pas des types** TOM : Context est un
ensemble de ressources **nommées** (nom + type), et Effects est un
ensemble de catégories — TOM n'a ni types « ensembles de champs »
anonymes (un struct doit être déclaré et nommé), ni types
ensembles. Les sortes de `TomType` sont fermées (§1.2). Trois
représentations comparées :

- **(a) Type utilisateur ordinaire** `Zeta[I, O, C, E]` comme un
  `USER` à 4 arguments : exige que Context et Effects deviennent des
  types, donc soit des structs nommés déclarés (le contexte
  `Database + ScoringConfig` deviendrait un struct synthétique sans
  nom source), soit de nouveaux paramètres fantômes ; la fusion de
  contextes à la compilation devient une opération sur les types
  que le système d'internement ne sait pas faire (deux contextes
  égaux par contenu mais construits différemment doivent être le
  **même** type interné — il faut une forme normale triée).
- **(b) Nouvelle sorte de type dédiée** `TOM_TYK_ZETA` : entrée et
  sortie comme `TomType`, contexte comme signature internée
  (liste triée de (nom, type)), effets comme masque de bits dans la
  table d'internement. Cohérent avec l'architecture (Option/Result
  ont déjà leurs sortes), mais c'est une extension réelle du système
  de types : égalité, `tom_type_name`, mangling C, génériques.
- **(c) Pas de type du tout** : une référence de zêta est un objet
  **purement compile-time** (comme un nom de fonction aujourd'hui :
  les fonctions ne sont pas des valeurs), connu du resolver et du
  typecheck par des tables latérales, éliminé par le codegen qui
  émet des appels directs. C'est le plus fidèle au CdC §28 («
  génération de code statique plutôt qu'un interpréteur permanent »,
  « descriptions éliminées après compilation ») et au principe « un
  programme classique ne nécessite pas le runtime Zêta » ; en
  revanche on ne peut ni stocker une zêta dans un `Array`, ni la
  recevoir en paramètre d'une fonction ordinaire — le CdC §4 demande
  pourtant « utilisée comme une valeur typée », ce que (c) ne
  satisfait que partiellement (valeur de composition, pas valeur de
  données).

Solution proposée : décision D-07, avec recommandation pour un
hybride (b)+(c) : sorte dédiée au typage (la composition est
vérifiée statiquement, les chaînes sont des expressions typées),
représentation runtime **nulle** par défaut (abaissement statique),
descripteur runtime seulement si la Trace est activée. Impact :
**élevé** — c'est la décision d'architecture centrale du projet.

### C-10 — Prérequis non livrés dont ZÊTA dépend — BLOQUANT (calendrier)

Vérifiés absents (§1.3) : traits (0.5), lambdas et fonctions comme
valeurs (0.5, DR-13 : lambdas `x => expression`, captures immuables),
modules/`import` et stdlib en TOM dont le temps `Instant`/`Duration`
(0.5), IR et backend LLVM (0.6), FFI et blocs `unsafe` (0.6).
Dépendances concrètes : le CdC §7 exige les lambdas « sans second
système de fonctions » ; §28 et le tableau d'acceptation §XVI exigent
LLVM ; §19 (Trace) exige une horloge et des durées ; §13
(l'injection de contexte) prend tout son sens avec des modules
d'où viennent les types de ressources. Origine : le CdC est écrit
contre le langage **final**, pas contre 0.4. Solution proposée :
séquencement du §4 (ZÊTA après 0.5, 0.6 et 1.0). Impact :
**bloquant** pour toute implémentation immédiate, nul pour la
phase 2 (spécification) si elle attend les décisions du 0.5.

### C-11 — Déclarations de chaînes au niveau fichier impossibles (exemples §9, §12) — ÉLEVÉ

Les exemples écrivent au niveau fichier :
`let registration = zeta normalize_email >> zeta validate_email >>
…`. Or OD-026 ratifié : **seules des déclarations** sont admises au
niveau fichier (`top_decl = function_decl | type_decl` dans
`spec/grammar.ebnf`) ; une instruction ou un `let` au niveau fichier
est TOM-PARSE-001. Origine : exemples écrits comme dans un langage à
statements de niveau fichier. Solution proposée : soit les chaînes
vivent dans des corps de fonctions (`let` ordinaire — aucun
changement de langage, exemples réécrits), soit ZÊTA introduit une
**déclaration de chaîne** de niveau fichier (nouveau `top_decl`),
qui est aussi ce qu'il faut pour que Zeta Graph ait des chaînes
nommées à exporter. Décision D-08. Impact : **élevé** sur la
grammaire des déclarations.

### C-12 — Contrats des zêtas : réutilisation réelle mais portée limitée du prouveur — MOYEN

Bonne nouvelle vérifiée : les clauses 0.4 sont des nœuds
`TOM_N_CONTRACT` en tête de corps, les obligations sont produites
par fonction, la violation est TOM-RUN-011, le rapport existe. Une
déclaration `zeta` qui s'abaisse en fonction + descripteur hérite de
tout cela. Limites vérifiées du prouveur : R1/R2/R3 ne prouvent
**rien** sur les chaînes, les tableaux, les appels, les flottants —
l'exemple même du CdC (`requires email.length > 0`, membre sur
String) n'est même pas bien typé aujourd'hui (C-02) et, réécrit
`byte_len(email) > 0`, resterait RUNTIME_CHECKED (appel de fonction).
Le CdC §16 l'admet (« ne pas prétendre PROVED ce qui n'est que
contrôlé dynamiquement ») : il faut le dire dans la documentation
ZÊTA, chiffres à l'appui. Point d'attention issu des décisions 0.4
tranchées (voir en-tête) : l'égalité structurelle `==` partout en
0.5 rendra des postconditions sur `Result`/`Option` exprimables
(`ensures result == Ok(...)`) ; PROVED conserve le contrôle à
l'exécution, donc les zêtas PROVED paieront le même coût que les
fonctions. Impact : **moyen**.

### C-13 — Fusion de contextes : aucun mécanisme analogue dans TOM — ÉLEVÉ

`Database + ScoringConfig` calculé à la compilation, conflits de
noms à types incompatibles refusés, manquants diagnostiqués : TOM
n'a ni struct anonyme, ni somme de types, ni environnements typés
manipulables — les portées du resolver sont des piles d'indices de
symboles, pas des valeurs. La fusion devra être une opération
nouvelle du typecheck sur des signatures de contexte internées
(voir C-09b), avec une forme normale (tri par nom) pour que
l'égalité des contextes fusionnés soit décidable par `==` sur
l'identifiant interné. Le littéral d'injection `context { db: …,
config: … }` (§13) est une syntaxe nouvelle (les accolades sont
aujourd'hui un caractère inattendu au lexer, TOM-LEX-001, avec l'aide
« les blocs sont délimités par l'indentation ») : il faudra soit une
forme sans accolades cohérente avec TOM, soit assumer les accolades
comme unique exception. Décision D-05 (inclut la forme du littéral
d'injection). Impact : **élevé**.

### C-14 — Symbole `ζ` contre identifiants ASCII seulement (OD-024) — FAIBLE

Le CdC demande d'« étudier » `ζ` comme notation alternative, la forme
portable restant `zeta nom`. Vérifié : le lexer rejette tout caractère
non ASCII hors chaînes/commentaires (TOM-LEX-001, OD-024 ratifié :
« identifiants ASCII seulement en 0.1 »). `ζ` ne serait pas un
identifiant mais un **opérateur** : le lexer sait déjà décoder
l'UTF-8 pour le rejeter proprement, donc accepter la séquence de
`ζ` (U+03B6) comme token d'opérateur est techniquement simple ; il
faut néanmoins amender OD-024 ou documenter l'exception, et décider
si `tomlex`/tomfmt doivent l'accepter partout. Impact : **faible**.

### C-15 — Trace : horloge, canal et coût non spécifiés dans l'existant — MOYEN

Le runtime sait obtenir l'heure (pour la graine aléatoire) mais
n'expose ni `Instant` ni `Duration` (types `[declared_only]`,
refusés). Le CdC ne dit ni où la trace est écrite (stderr ? fichier ?
retournée au programme ?), ni son format (le `ZETA_ERROR:` du §20
n'est pas le format des diagnostics TOM, qui est
`erreur d'exécution[TOM-RUN-NNN]` avec position, code 101), ni
comment « désactivable en production » se traduit (tomc n'a aucun
profil de build ; il faudrait un drapeau de compilation, donc deux
chemins de codegen à tester). Une erreur d'étape tracée suppose en
outre que le runtime connaisse l'étape courante : état à maintenir
pendant `run`, coût non nul contraire à l'objectif « zéro surcharge
pour une composition simple » (§28) si la trace est compilée dans le
binaire par défaut. Solution proposée : trace **opt-in à la
compilation** (instrumentation émise seulement avec le drapeau),
sortie stderr au format TOM existant enrichi de champs d'étape,
horloge monotone du runtime sans exposer de type temps au langage
en v1. Décision D-11. Impact : **moyen**.

### C-16 — Graphe et optimisations sans IR — MOYEN

Il n'y a pas d'IR (DR-09 la place en fin de passe 5 au jalon 0.6) et
le codegen émet du C directement depuis l'AST ; il n'y a ni graphe
d'appels ni élimination de fonctions inutilisées (le lint signale
des variables et bras morts, pas des fonctions mortes : TOM-LINT-001
à 005 portent sur les locaux, les `let mut` jamais réaffectés, le
code inaccessible, `not ==` et les bras redondants). En revanche,
émettre du DOT ou du JSON a des précédents internes : le manifeste
de build et le rapport `--contracts` produisent déjà du JSON
déterministe et versionné de fait. Solution proposée : Zeta Graph
v1 construit depuis les tables resolver/typecheck (graphe des
chaînes déclarées), exports DOT + JSON (schéma versionné, sur le
modèle du manifeste) ; les optimisations de chaînes du §30 qui
exigent un graphe de programme (fusion, élimination prouvée)
attendent l'IR du 0.6. Impact : **moyen**.

### C-17 — `>>?` doit réutiliser DR-13, qui n'est pas encore implémentée — MOYEN

Le CdC §9.2 exige que `>>?` réutilise les règles monadiques « sans
mécanisme concurrent ». État réel : DR-13 est **ratifiée** (option
B : `map`/`flat_map`/`filter`/`map_error`/`unwrap_or`, lambdas
`x => expression`, captures immuables) mais **non implémentée** —
elle arrive avec les traits (0.5) et les opérations fonctionnelles
(0.6 selon DR-13). Le seul mécanisme de propagation existant est
l'opérateur `?` (OD-065), interne aux corps de fonctions. `>>?` est
donc, en l'état, un sucre de composition dont la sémantique doit
être définie comme équivalente à `flat_map` du type concerné ; si
les deux sont implémentés séparément, le risque de divergence est
réel (le CdC l'interdit). Solution proposée : spécifier `>>?` en
phase 2 comme désucrage vers les opérations DR-13, et l'implémenter
après elles. Impact : **moyen**.

### C-18 — Génériques, égalité et détails de typage non adressés par le CdC — MOYEN

Le CdC ne dit rien : (i) des zêtas génériques (`zeta f[T](…)` —
la règle OD-007 « crochets après le nom, exigés partout »
s'appliquerait, et la monomorphisation du codegen ne connaît que
les spécialisations de **fonctions**) ; (ii) de l'égalité des types
Input/Output exigée par `>>` — avec les types internés, `==` sur
`TomType` suffit pour les types clos, mais pour une zêta générique
vérifiée « une fois avec T abstrait » (règle 0.3), la compatibilité
devra suivre la même discipline ; (iii) de l'interaction entre
contexte et génériques (un paramètre de type peut-il être une
ressource de contexte ?). Solution proposée : v1 sans zêtas
génériques (les déclarer TOM-TYPE-006 « non supporté » proprement),
ou alignement complet sur OD-007 — décision D-10. Impact :
**moyen**.

---

## 4. Séquencement proposé (à valider par Thomas)

Contraintes qui ordonnent tout : C-10 (prérequis), C-09
(représentation), et l'instruction de Thomas « ZÊTA sera la touche
finale ». S'y ajoute un argument technique propre à ce dépôt :
**le jalon 1.0 réécrit tomc en TOM**. Toute fonctionnalité ajoutée
au compilateur **avant** l'auto-hébergement doit être réécrite une
seconde fois en TOM pour le 1.0 ; ajoutée **après**, elle n'est
écrite qu'une fois dans le langage d'implémentation alors en
vigueur — et le bootstrap C11 reste tenu de compiler les
fondamentaux du langage, pas nécessairement ZÊTA (CdC §29 : « les
fonctionnalités fondamentales »). Placer ZÊTA après le 1.0 est donc
à la fois l'instruction reçue et le choix qui minimise le coût
total.

| Étape | Contenu | Pourquoi à cette place |
|---|---|---|
| **0.5** (inchangé) | modules/`import`, stdlib en TOM (chaînes étendues, temps `Instant`/`Duration`, E/S fichiers), traits (DR-02 pt. 2, règle d'orphelin DR-13), lambdas et fonctions comme valeurs (DR-13), égalité structurelle partout (décision 0.4), `tomc test` ; enregistrement des décisions 0.4 et de DR-13 dans `OPEN_DECISIONS.md` | fournit lambdas, traits, modules, temps, E/S : quatre prérequis de ZÊTA |
| **0.6** (inchangé, conflit interne à arbitrer) | IR en fin de passe 5 (DR-09), backend LLVM, FFI et `unsafe:` (DR-08 pt. B), Windows ; **et** opérations fonctionnelles DR-13 (`map`/`flat_map`/…) qu'AGENT_MISSION ne plaçait pas là — conflit de feuille de route déjà signalé, à arbitrer par Thomas indépendamment de ZÊTA | fournit IR, LLVM, Unsafe : les trois autres prérequis ; `>>?` (C-17) suppose les opérations DR-13 livrées |
| **1.0** (inchangé) | auto-hébergement, spécification figée | fige le langage que ZÊTA étendra ; évite la double implémentation |
| **ZÊTA phase 2** — spécification formelle | EBNF, sémantique, typage, composition, contextes, contrats, effets, AST ; décisions D-01 à D-12 tranchées | peut être **rédigée dès la fin du 0.6** (le langage cible est alors connu), mais validée après le 1.0 |
| **ZÊTA phase 3** — prototype | déclaration, référencement, `>>`, exécution, `>>?`, contextes, contrats, effets — dans cet ordre, chaque étape testée (CdC §48) | implémentation dans tomc auto-hébergé ; le backend C11 reçoit l'abaissement minimal pour les exemples |
| **ZÊTA phase 4** — intégration | backends C11 **et** LLVM, bootstrap reproductible, optimisations de chaînes sur l'IR | le critère d'acceptation « LLVM » du CdC n'a de sens qu'ici |
| **ZÊTA phase 5** — outils | Trace, Graph (DOT/JSON), tomfmt, tomlint | suit le précédent `--contracts` : d'abord la sémantique, ensuite les rapports |
| **ZÊTA phase 6** — validation | conformité, performances comparées (CdC §38 : fonction vs zêta, chaînes de 3/10/50), non-régression complète, rapport final | critères du CdC §XVI et §XVIII |

Ce séquencement ne tranche rien seul : il suppose que Thomas valide
(a) ZÊTA en jalon post-1.0, (b) l'arbitrage du contenu du 0.6
(opérations DR-13 contre IR/LLVM), qui est un conflit préexistant à
ZÊTA.

---

## 5. Décisions à demander à Thomas

Chaque décision : options, avantages/coûts, recommandation de
l'audit. Aucune n'est tranchée par ce rapport.

### D-01 — Convention de retour dans les corps de zêtas
- **A. `return`** (OD-038, existant) : cohérence totale, coût nul.
  *Recommandée.*
- **B. `yield`** nouveau mot-clé réservé aux zêtas : identité
  visuelle propre, mais deux conventions de retour dans un même
  langage et une connotation « générateur » trompeuse.
- **C. `yield` alias de `return`** partout : le pire des deux.

### D-02 — Méthodes ou fonctions (exécution et exemples)
- **A. Fonctions** : `run(chain, args…)`, `byte_len(s)` ; aucun
  nouveau mécanisme ; exemples réécrits. Coût minimal, style TOM
  actuel. *Recommandée pour la v1.*
- **B. Méthodes à récepteur explicite** limitées aux chaînes
  (`chain.run(...)`) : meilleur rendu des exemples, mais introduit
  la résolution de méthodes avant les traits du 0.5.
- **C. Méthodes générales** (style des exemples du CdC) : chantier
  langage complet, à fusionner avec la question ouverte de DR-13 ;
  retarde ZÊTA d'un jalon entier.

### D-03 — Mot-clé `zeta` et symbole `ζ`
- **A. `zeta` actif, `ζ` refusé** (TOM-LEX-001 comme aujourd'hui) :
  portable, ASCII, cohérent avec OD-024. *Recommandée pour la v1.*
- **B. `zeta` actif, `ζ` accepté comme opérateur synonyme** :
  signature visuelle forte ; amende OD-024, cas particuliers dans
  tomfmt (forme canonique à choisir) et les snapshots.
- **C. `zeta` d'abord `reserved`** un jalon, puis actif :
  transition douce, un jalon de délai.

### D-04 — Précédence et lexique de `>>` et `>>?`
- **A. Tokens uniques, niveau 25, associativité gauche** (entre
  `and` 20 et comparaisons 30). *Recommandée.*
- **B. Tokens uniques, niveau 15** (entre `or` 10 et `and` 20) :
  la composition devient l'opération la plus lâche ; `a >> b` peut
  absorber des expressions logiques entières — surprenant.
- **C. Pas d'opérateur** : composition par fonction
  `compose(a, b)` ; perd la signature syntaxique du CdC.

### D-05 — Forme des clauses `context` et du littéral d'injection
- **A. Clauses en tête de corps**, alignées sur les contrats 0.4 :
  `context db: Database` (une ressource par ligne), signature avec
  `:` comme `def` ; injection par un struct nommé ou des arguments
  nommés à `run`. *Recommandée* (uniformité avec TOM-PARSE-009 et
  le prouveur, qui sait déjà traiter des clauses de tête).
- **B. Clauses de signature** avant le `:` (forme §11 du CdC
  régularisée) : lisible, mais crée un second régime de clauses,
  distinct des contrats.
- **C. Littéral `context { … }` à accolades** (§13 tel quel) :
  unique exception aux blocs par indentation dans tout TOM.

### D-06 — Forme de la clause `effects`
- **A. Clause en tête de corps** `effects IO, State`, ensemble fermé
  de catégories, vérification par ensembles (voir C-07).
  *Recommandée.*
- **B. Suffixe de signature** (`-> T effects (IO)`) : visible dans
  les signatures, mais contredit l'uniformité des clauses (D-05A).
- **C. Aucune clause en v1** : les effets déduits de `pure def` et
  des builtins seulement ; le CdC §17 ne serait que partiellement
  satisfait.

### D-07 — Représentation du type Zeta (décision centrale, C-09)
- **A. Hybride sorte dédiée + abaissement statique** : typage riche,
  zéro coût runtime par défaut. *Recommandée.*
- **B. Descripteurs runtime de première classe** : zêtas stockables
  et transmissibles partout ; runtime Zêta obligatoire dans les
  programmes qui s'en servent, contraire à l'esprit du §28 et au
  « pas de runtime obligatoire » du §I.
- **C. Type utilisateur ordinaire à 4 arguments** : aucun nouveau
  mécanisme de types, mais Context/Effects forcés dans des types
  pour lesquels ils ne sont pas faits (voir C-09a).

### D-08 — Chaînes au niveau fichier
- **A. Déclaration de chaîne de niveau fichier** (nouveau
  `top_decl`) : les exemples du CdC deviennent valides, Zeta Graph
  a des chaînes nommées. *Recommandée.*
- **B. Chaînes seulement en corps de fonction** (`let` ordinaire) :
  aucun changement de grammaire ; les exemples sont réécrits, le
  graphe n'exporte que des chaînes locales.

### D-09 — Effets : ensemble fermé ou extensible
- **A. Ensemble fermé** Pure/IO/State/Database/Network/Unsafe,
  vérifié par ensembles, catégories sans référent stdlib traitées
  comme déclaratives. *Recommandée pour la v1.*
- **B. Effets définis par l'utilisateur via les traits (0.5)** :
  extensible, mais lie ZÊTA à la forme finale des traits et
  complique la propagation.
- **C. Paramètres d'effets génériques** (types d'effets) : exclu
  par le CdC lui-même (§17) pour la première implémentation.

### D-10 — Zêtas génériques en v1
- **A. Non** : rejet propre TOM-TYPE-006, report après retour
  d'usage. *Recommandée.*
- **B. Oui, alignées sur OD-007** (`zeta f[T](…)`, monomorphisation
  étendue aux zêtas) : complet, mais ajoute la spécialisation des
  chaînes au codegen dès la v1.

### D-11 — Trace : activation, canal, format
- **A. Opt-in à la compilation** (`tomc run --zeta-trace`),
  instrumentation émise seulement dans ce mode, sortie stderr au
  format des diagnostics TOM enrichi (étape, opération, statut).
  *Recommandée.*
- **B. Drapeau d'exécution seulement**, instrumentation toujours
  compilée : contredit l'objectif zéro surcharge du §28.
- **C. Fichier de trace JSON** structuré : meilleur outillage, mais
  un second format à versionner dès la v1 (le JSON versionné est
  déjà prévu pour le graphe).

### D-12 — Placement dans la feuille de route
- **A. ZÊTA après le 1.0** (touche finale, §4 de ce rapport) :
  conforme à l'instruction de Thomas, une seule implémentation,
  tous les prérequis livrés. *Recommandée.*
- **B. ZÊTA entre 0.6 et 1.0** : ZÊTA arrive plus tôt, mais doit
  être réécrite en TOM pour l'auto-hébergement, et le critère 1.0
  de la mission devrait être amendé pour l'inclure ou l'exclure
  explicitement.
- **C. Spécification (phase 2) tôt, implémentation après le 1.0** :
  variante de A qui fige les décisions D-01 à D-11 dès la fin du
  0.6 ; risque : spécifier contre un langage qui bouge encore
  (traits, IR).

---

## 6. Synthèse

- **18 conflits/écarts** documentés (C-01 à C-18), dont **4
  bloquants** : C-01 (`yield`/`return`), C-02 (méthodes), C-06
  (forme de la clause `context`), C-09 (représentation du type
  Zeta) — plus C-10, bloquant de calendrier (prérequis 0.5/0.6).
- **Aucun conflit n'exige de toucher au code 0.4** : tous se
  règlent en phase 2, par décision de Thomas puis spécification.
- **Les fondations sont meilleures que le CdC ne le suppose** sur
  deux points : les contrats 0.4 sont directement réutilisables
  (C-12) et la composition statique sans runtime est exactement le
  modèle du codegen actuel (C-09, option hybride).
- **Les fondations sont plus faibles que le CdC ne le suppose**
  sur trois points : pas de méthodes (C-02), pas de stdlib de
  domaine (C-03, C-07), pas de déclarations au niveau fichier
  (C-11).
- **12 décisions** (D-01 à D-12) attendent Thomas avant la phase 2.
