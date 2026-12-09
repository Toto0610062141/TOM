# Audit T0 — TOM Developer Kit 0.1.0

Date : 2026-12-09 · Jalon : T0 (audit, aucun code) · Auteur : agent d'implémentation · Statut : **validé** — ratifications du même jour dans `spec/OPEN_DECISIONS.md` (notamment `def` et `let mut`, qui remplacent `fn` et `mut x` cités ci-dessous comme état d'avant audit). Corrections des PDF : `docs/ERRATA_PDF.md`.

Ce document ne crée aucune règle. Il classe ce qui existe, signale les conflits et renvoie chaque point non tranché vers `spec/OPEN_DECISIONS.md`.

---

## 0. Périmètre de lecture

| Source | Abréviation | Lecture |
|---|---|---|
| `spec/*` (8 fichiers), `docs/*`, `tests/*`, `examples/*`, `manifest.json`, `README.md` | **K** | intégrale |
| TOM_Developer_Kit_0.1.0_Guide.pdf | **KG** | intégrale |
| TOM_Reference_Technique_IA_Humain.pdf | **RT** | intégrale |
| TOM_01 … TOM_06 (Grammaire, Bibliothèque, Types, Architecture, Conformité, Guide IA) | **D01–D06** | intégrale |
| TOM_Annexe_01_Grammaire_et_Semantique.pdf | **A01** | intégrale |
| TOM_Volume_I_Reference_Language_1.1.pdf | **V1** | intégrale |
| Grand_Manuel_de_Référence_et_Encyclopédie_du_Langage_Tom.pdf | **GM** | pages 1–11 intégrales, reste par recherche ciblée |
| TOM_1.0_Specification_complete…, Manuel_complet…_Edition_1, Annexes 02–05, Volumes II–III, Référence_Technique_Complete_5_Dossiers, Bibliotheque_Complete_Edition_Consolidee | **S10, ME1, A02–A05, V2–V3, RT5, BC** | recherche ciblée par thème (mots-clés, opérateurs, diagnostics, dépassement, division, `main`, indentation, exceptions, passes) |

Remarque technique : plusieurs PDF (A01, A05, RT5…) contiennent des objets ReportLab bruts (`Paragraph(… ParaFrag …)`) au lieu du code mis en forme, et une liste non rendue (`<reportlab…ListFlowable object>` dans A01 §6 « Artefacts normatifs »). Le contenu de cette liste est **perdu** ; il faut régénérer ces PDF.

### Hiérarchie des sources (constat, pas décision)
- D06 : « les fichiers machine-readable doivent être la source de vérité … **une fois ratifiés** ». Aucun fichier de `spec/` n'est ratifié (statuts `proposed`, `partly-established`, `initial-registry`, `catalogue-proposed`).
- V1 déclare « ÉTABLI = explicitement présent dans le Grand Manuel TOM initial ». Or GM contredit K sur plusieurs points de syntaxe (§2). **La règle de préséance entre GM, la famille 1.1 (A0x/V1–V3/D0x) et K n'est écrite nulle part** → OD-061.

---

## 1. Matrice établi / proposé / ouvert

Légende : **ÉTABLI** = listé dans `STATUS.md` « Direction déjà établie » et sans contradiction · **ÉTABLI-CONTESTÉ** = établi dans STATUS mais forme exacte divergente selon les sources · **PROPOSÉ** = présent dans un fichier `spec/` au statut proposé, ou marqué PROPOSITION · **OUVERT** = non décidé ou absent · **CONFLIT** = sources incompatibles.

### 1.1 Lexique

| Règle | Statut | Sources | Décision |
|---|---|---|---|
| Encodage UTF-8, extension `.tom` | ÉTABLI | STATUS, manifest, D01, V1, GM | — |
| UTF-8 invalide = erreur lexicale | PROPOSÉ | A01 §1, S10 (TOM-E001) | OD-024 |
| CRLF et LF acceptés, normalisés en LF | PROPOSÉ | D01 §2, A01, V1 | OD-024 |
| BOM, CR seul, absence de NEWLINE final, espaces de fin de ligne | OUVERT | aucune | OD-024 |
| Indentation significative, `:` ouvre un bloc | ÉTABLI | STATUS, toutes sources | — |
| Quatre espaces par niveau, tabulations interdites en indentation | ÉTABLI-CONTESTÉ | STATUS « quatre espaces » ; D01 « un niveau vaut quatre espaces » ; A01 « pile d'entiers », toute largeur supérieure émet INDENT ; V1 « largeur normative **recommandée** » | OD-018 |
| Retrait vers une largeur inconnue = invalide ; DEDENT émis avant EOF ; lignes vides et commentaires seuls ignorés par la pile | PROPOSÉ | A01 §2 | OD-018 |
| Continuation de ligne dans `()` `[]`, pas de `\` | PROPOSÉ | A01 §2, V1 | OD-023 |
| Commentaire de ligne `#` | ÉTABLI (de fait) | D01, A01, V1, GM | — |
| Commentaire `/* … */` | CONFLIT | GM et S10 l'admettent ; V1 « à confirmer » ; K muet | OD-019 |
| Commentaire de documentation `###` ou `##` | CONFLIT | GM, V1 : `###` ; A01 : `##` | OD-019 |
| Identifiants sensibles à la casse ; lettre ou `_` puis lettres/chiffres/`_` | PROPOSÉ | D01, A01 | OD-024 |
| Identifiants Unicode, normalisation NFC | OUVERT | A01 « OUVERT », V1 | OD-024 |
| Liste des mots-clés réservés | OUVERT (fichier `keywords.txt` exigé par D06, **absent**) | D06 §4 | OD-017 |
| Mot-clé de fonction | CONFLIT | `fn` (K, D01–D05) ; `function` (A01–A05, V1–V3, RT5, BC) ; `def` (GM, S10, ME1) | OD-016 |
| Littéraux entiers décimaux | PROPOSÉ (non défini dans `grammar.ebnf`) | D01 | OD-020 |
| Hexadécimal, binaire, séparateur `_`, suffixes de type | OUVERT | A01 : `_` autorisé entre chiffres, suffixes « table fermée » non fournie | OD-020 |
| Signe moins = opérateur unaire ; littéral hors plage rejeté au typage | PROPOSÉ | D01 §2 | OD-020 (cas INT_MIN) |
| Littéraux flottants (forme, exposant) | OUVERT | aucune grammaire | OD-021 |
| Chaînes `"…"`, échappements `\\ \" \n \r \t` | PROPOSÉ | D01 §2 | OD-022 |
| Échappement inconnu, `\u{…}`, chaînes multilignes, interpolation `#{…}` | OUVERT / CONFLIT | GM et S10 utilisent `"#{x}"` ; K muet | OD-022 |
| `true` / `false` en minuscules | ÉTABLI (de fait) | GM, D01, K | — |
| Littéral `Char` `'a'` | OUVERT | A01, V1 « à confirmer » | OD-022 |

### 1.2 Syntaxe

| Règle | Statut | Sources | Décision |
|---|---|---|---|
| Pas d'accolades ni de `;` pour les blocs | ÉTABLI | STATUS, V1 §13, GM | — |
| `fn nom(params) -> Type:` | PROPOSÉ | K `grammar.ebnf` | OD-016 |
| Type de retour omis | OUVERT | K muet ; GM : inféré si privé | OD-039 |
| `pub` | CONFLIT | K, D01 : `pub` ; GM, S10 : `public/private/module` ; V1 : `private`, `protected` envisagés | OD-037 |
| `let x = e` immuable | ÉTABLI | STATUS, toutes sources | — |
| Forme mutable | ÉTABLI-CONTESTÉ | `mut x = e` (K, D01, D05, V1) ; `let mut x = e` (GM, S10, ME1, BC) | OD-036 |
| Affectation `= += -= *= /=` | PROPOSÉ | K | OD-029 (cible), OD-053 (dépassement) |
| `%=` absent | OUVERT | K | OD-029 |
| `if/elif/else`, `while`, `for x in e` | PROPOSÉ | K, D01, A01, V1, GM | OD-046 (sémantique de `for`) |
| `return [expr]` | PROPOSÉ | K | OD-038 |
| Terminaison d'instruction (NEWLINE) | OUVERT dans K | A01 met `NEWLINE` après chaque instruction ; K ne le fait pas | OD-025 |
| Instructions au niveau fichier | CONFLIT | K : `program = { declaration \| statement }` ; A01 : `file = { newline \| declaration }` | OD-026 |
| Fonctions imbriquées | OUVERT | K les admet (`block` contient `declaration`) sans sémantique de capture | OD-027 |
| Bloc vide / `pass` | OUVERT | aucune source | OD-028 |
| `break`, `continue`, `match` | Hors sous-ensemble K | définis dans A01, V1, GM, S10 | OD-035 |
| Littéraux de liste `[a, b]` | OUVERT | absents de `primary` ; utilisés par D05 T002, V1 | OD-034 |
| Appel générique explicite `f[T]()` | CONFLIT | utilisé par `stdlib-api.toml`, non analysable par `grammar.ebnf` (lu comme index puis appel) | OD-033 |
| Déclarations `type`, `trait`, `impl`, `class`, `enum`, `module`, `import`, `const` | Hors sous-ensemble K | D01 (type/trait), A01, V1, GM | OD-007, OD-008, OD-014 |
| `type Option[T]:` vs `enum Option[T]:` | CONFLIT | D01 : `type` ; V1, GM, S10 : `enum` | OD-007 |
| Lambdas `fn(x) => e` | CONFLIT avec OD-016 | GM, S10 : `fn` désigne la lambda et le type fonction | OD-016 |
| Pipeline `\|>`, intervalles `..` `..=`, `is`, `as`, `do:`, `try/catch` | Hors sous-ensemble K | GM, S10, V1, A01 | OD-035, OD-052 |

### 1.3 Expressions et opérateurs

| Règle | Statut | Sources | Décision |
|---|---|---|---|
| Table de priorité à 7 niveaux (`operators.toml`) | PROPOSÉ | K ; cohérente avec `grammar.ebnf` | OD-003 |
| Comparaisons non associatives | PROPOSÉ | K ; A01 interdit d'ajouter des comparaisons chaînées sans sémantique | OD-030 |
| `not` plus prioritaire que `==` (`not a == b` = `(not a) == b`) | PROPOSÉ | K, GM | OD-032 |
| `and`, `or` en mots ; `&&`, `\|\|`, `!` absents | ÉTABLI (de fait) | GM (« inexistant en Tom »), K | — |
| Court-circuit de `and`/`or` | PROPOSÉ | A01, GM | OD-048 |
| Ordre d'évaluation gauche → droite | PROPOSÉ | A01 (recommandation), S10 §12.7 | OD-048 |
| Unaire `~` | **Construction sans sémantique** | K (grammaire + table) ; aucun binaire bit à bit ; OD-004 ouvert | OD-031 |
| Unaire `+` | **Construction sans sémantique** | K | OD-031 |
| Unaire `-` sur `UInt` | OUVERT | — | OD-031 |
| Opérateurs bit à bit `& \| ^ << >>` | CONFLIT | S10 : « définis » ; V1, D01 : à décider ; D02 : fonctions `bit_and…` | OD-004 |
| Dépassement Int/UInt | CONFLIT | S10 : vérifié + **option globale** de compilation wrapping ; D01 : ne pas choisir silencieusement, wrapping explicite par opération ; OD-001 | OD-001, OD-053 |
| Division par zéro = erreur d'exécution définie | PROPOSÉ | D01 | OD-002 |
| Signe de `/` et `%` sur négatifs, `INT_MIN / -1`, décalages | OUVERT | D01 | OD-002 |
| `+` sur `String` | CONFLIT potentiel | GM : « pas de concaténation implicite » ; K muet | OD-050 |
| `==` sur Float (NaN, −0), String, Option | OUVERT | A01 demande documentation | OD-049 |
| Opérateur `?` | PROPOSÉ | STATUS (établi), D01, V1 ; règle Option↔Result non fixée | OD-051 |

### 1.4 Types

| Règle | Statut | Sources | Décision |
|---|---|---|---|
| `Int` i64 complément à deux, `UInt` u64 | ÉTABLI | STATUS, types.toml, D01, D03 | — |
| `Float` IEEE-754 binary64 | ÉTABLI | STATUS, toutes sources | — |
| `String` UTF-8 | ÉTABLI | types.toml ; V1 précise « immuable » | — |
| `Bool`, `Unit` | PROPOSÉ (D01) mais **absents de `types.toml`** alors que la grammaire, les diagnostics et la stdlib les utilisent | D01, D03 | OD-042 |
| `Char` | OUVERT | A01, V1 | OD-022, OD-042 |
| `Option[T]`, `Result[T,E]` | ÉTABLI | STATUS, types.toml | layout : OD-009 |
| `Array`, `Map`, `Instant`, `Duration`, `ParseError`, `IoError` | utilisés par stdlib-api, **non définis** | K | OD-042 |
| `IoError` vs `IOError` | CONFLIT de nommage | K, D02 vs V1, A02 | OD-042 |
| Pas de conversion numérique implicite | PROPOSÉ | types.toml, D03, S10 (`as`) | OD-043 |
| Inférence locale ; signatures publiques explicites | PROPOSÉ | types.toml, D03 | — |
| Typage des littéraux (`let u: UInt = 5`) | OUVERT | conséquence directe de la règle précédente | OD-043 |
| Pas de `null` | ÉTABLI (de fait) | V1, GM | — |
| Conditions strictement `Bool` | PROPOSÉ | D01, GM ; test R002 | — |
| Paramètres immuables | PROPOSÉ | D01 | — |
| Génériques, traits, héritage | OUVERT | OD-007, OD-008 | — |

### 1.5 Sémantique

| Règle | Statut | Sources | Décision |
|---|---|---|---|
| Réaffectation d'un `let` = erreur de compilation | PROPOSÉ (test R001) | D01, GM | — |
| Retour obligatoire sur tous les chemins si non-Unit | PROPOSÉ | D01 §4, A01 | OD-038 |
| Retour implicite de la dernière expression | CONFLIT | GM (`def`) ; **D01 lui-même** (`read_config` se termine par `parse_config(bytes)` sans `return`) | OD-038 |
| Fonctions pures par défaut | PROPOSÉ | D01 §4 | OD-041 (conflit avec E/S) |
| Point d'entrée `main` | CONFLIT | `-> Int` (K, tests) ; `-> Unit` (S10) ; `-> Result[Int, IOError]` (A02) | OD-040 |
| Modèle d'erreur | CONFLIT | Result seul (D01, D03, V1) ; exceptions `throw/catch/finally` (GM, S10 §11) | OD-052 |
| Portées, masquage, références anticipées | OUVERT | A01 (recommandations) | OD-044, OD-045 |
| Statuts de preuve PROVED / RUNTIME_CHECKED / UNKNOWN / FAILED | PROPOSÉ | D03 ; V1 propose P0–P5 | OD-012 |
| `requires/ensures` vs `require/ensure` | CONFLIT | D03 vs A01, V1 | OD-056 |
| GC conservateur au bootstrap, précis ensuite | PROPOSÉ | D03, V1, GM (libgc) | OD-010 |

### 1.6 Compilateur, outillage, conformité

| Règle | Statut | Sources | Décision |
|---|---|---|---|
| Backend C11 puis LLVM | ÉTABLI | STATUS, toutes sources | — |
| Six passes : lexer, parser, resolver, type checker, contract verifier, backend | ÉTABLI-CONTESTÉ | K, D04 ; GM : lexer, parser, resolver, typechecker, **lowering (IR)**, codegen — pas de vérificateur de contrats | OD-055 |
| Langage d'implémentation du bootstrap | OUVERT | D04 : « C11 ou langage hôte documenté » ; GM : compilateur écrit en TOM (`parser.tom`) | OD-055 |
| Diagnostics : code, sévérité, position, message, aide ; JSON et humain d'un même objet | PROPOSÉ | D04, V1 | — |
| Schéma des codes | CONFLIT | `TOM-LEX-001` (K) vs `TOM-E001…E601` (S10) ; `TOM-TYPE-BOOL` hors schéma numérique | OD-054 |
| CLI `check/build/run/test/fmt/lint/explain` | PROPOSÉ | cli.toml, D04 | OD-014 |
| Codes de sortie de `tomc` | OUVERT | D04, S10 (« reflète l'étape ») | OD-014 |
| Modes ACCEPT/REJECT/RUN/DIFF/PROPERTY/PERF ; statut BLOCKED ≠ PASS | PROPOSÉ | D05 | — |
| Identifiants de tests | CONFLIT | K : A001, A002, R001, R002 ; D05 : T001–T003, R001, R002 ; A05 : `INDENT-001`, `INDEX-003`… | OD-059 |

---

## 2. Contradictions et constructions sans sémantique

### 2.1 Contradictions bloquantes pour le lexer et le parser
1. **Mot-clé de fonction** : trois générations (`def` → `function` → `fn`). En plus, `fn` désigne la lambda dans GM et S10 → collision si `fn` est retenu et les lambdas ajoutées plus tard. (OD-016)
2. **Forme mutable** : `mut x = …` contre `let mut x = …`. Le parser ne peut pas accepter les deux sans décision. (OD-036)
3. **Discipline d'indentation** : multiple strict de 4 contre pile de largeurs libres. Change ce que TOM-LEX-002 rejette. (OD-018)
4. **Niveau fichier** : K admet des instructions hors fonction, A01 non. (OD-026)
5. **Commentaires** `/* */` et documentation `##`/`###`. (OD-019)
6. **Schéma de diagnostics** : le lexer émet des codes dès la phase 2. (OD-054)
7. **`f[T](x)`** dans `stdlib-api.toml` est lu par `grammar.ebnf` comme une indexation suivie d'un appel. (OD-033)
8. **Langage du bootstrap** non choisi : impossible d'écrire la première ligne du lexer sans cette décision. (OD-055)

### 2.2 Contradictions bloquantes pour le typage et le backend
9. `return` explicite obligatoire contre retour implicite de la dernière expression — y compris à l'intérieur de D01. (OD-038)
10. Signature de `main` et correspondance `Int` (64 bits) → code de sortie processus (8 bits POSIX). (OD-040)
11. Pureté par défaut sans syntaxe d'effets : aucun programme utilisateur ne peut appeler `stdout_write` sans violer la règle. Un « hello world » qui affiche n'est pas spécifiable aujourd'hui (l'exemple `examples/hello` n'affiche d'ailleurs rien). (OD-041)
12. Dépassement : option globale de compilation (S10) contre choix explicite par opération (D01). (OD-053)
13. Result seul contre exceptions. (OD-052)
14. Six passes : vérificateur de contrats (K) contre lowering/IR (GM). (OD-055)

### 2.3 Constructions présentes sans sémantique
- Unaire `~` (aucune définition, aucun opérateur binaire associé) ; unaire `+` ; `-` sur `UInt`. (OD-031)
- `.` (accès membre) : aucun type à champs ou méthodes n'existe dans le sous-ensemble ; seules des méthodes de types intégrés pourraient l'utiliser, et aucune n'est listée (`is_ok()` est utilisé par D03 sans être déclaré). (OD-042)
- `[]` indexation : type de l'indice et comportement hors bornes non définis. (OD-047)
- `for … in e` : protocole d'itération inexistant dans le sous-ensemble (ni `Array` littéral, ni intervalle). (OD-046)
- `?` : règle de compatibilité Option/Result non écrite. (OD-051)
- Instructions de niveau fichier : moment d'exécution non défini. (OD-026)
- Fonctions imbriquées : captures non définies. (OD-027)
- Passe `contract_verifier` : aucune syntaxe de contrat dans la grammaire 0.1 → passe vide à documenter comme telle. (OD-055)
- Affectation sur `f()`, `x?`, `a.b`, `a[i]` : syntaxiquement admise, sémantique absente. (OD-029)

### 2.4 Incohérences internes au kit
- `types.toml` omet `Bool` et `Unit` ; `stdlib-api.toml` référence 7 types non déclarés.
- `stdlib-api.toml` omet par rapport à D02, sans justification écrite : `stdin_read_line`, `bit_*`, `popcount`, `trailing_zeros` (l'omission de `array_push`/`map_insert` est, elle, justifiée par D02 : modèle d'alias non ratifié).
- `read_file` renvoie `Array[UInt]` : des octets représentés en entiers 64 bits, faute de type octet. (OD-042)
- `to_string(Int)` sans règle de surcharge : impossible d'ajouter `to_string(Float)`. (OD-058)
- La grammaire n'a pas d'`import` alors que la passe resolver doit gérer « modules, imports » et que la stdlib suppose des noms accessibles : prélude non défini. (OD-058)
- `STATUS.md` « À ratifier » cite « codes de diagnostic », alors que les tests R001/R002 en dépendent déjà.
- D06 exige `keywords.txt`, `SPEC_STATUS.md`, `TOM_LANGUAGE_BASELINE.md` : absents.
- D05 T002 utilise un littéral de liste non analysable → doit être marqué BLOCKED ; T003 n'a pas d'équivalent dans le kit.

---

## 3. Plan incrémental proposé

Chaque étape ne démarre qu'après ratification des décisions listées.

| Étape | Contenu | Décisions requises | Critère de sortie |
|---|---|---|---|
| T1 — Baseline | Ratifier les décisions LEX/PARSE ; créer `keywords.txt`, compléter `diagnostics.toml`, `TOM_LANGUAGE_BASELINE.md` | OD-003, 016–037, 054, 055, 061 | Fichiers `spec/` au statut `ratified` pour le sous-ensemble 0.1 |
| T2a — Lexer | UTF-8, NEWLINE/INDENT/DEDENT, commentaires, littéraux, spans (octet + ligne + colonne) | T1 | Corpus `lexer/` 100 % PASS ; sortie tokens en JSON stable (snapshot) |
| T2b — Parser | AST avec spans et identifiants de nœuds, récupération d'erreur, `--dump-ast` | T1 | Corpus `parser/` 100 % PASS ; A001, A002, R001, R002 parsent |
| T3 — Resolver | Portées, masquage, références anticipées | OD-044, 045, 026, 027 | TOM-NAME-* testés |
| T4 — Typage | Primitives, Bool strict, mutabilité, retours | OD-038–043, 047, 049, 050 | R001, R002 PASS (REJECT) |
| T5 — Backend C11 + runtime minimal | `main`, arithmétique, contrôle de flux | OD-001/053, 002, 040, 041, 010 | A001, A002 PASS (RUN) |
| T6 — Conformité CI | Harnais, rapports PASS/FAIL/BLOCKED | OD-059 | CI verte |
| T7+ | Option/Result, stdlib, contrats, LLVM, SYBIL, auto-hébergement | OD-004–015, 051–052, 056 | selon D06 |

---

## 4. Stratégie de tests

**Principe** : un test positif et un test négatif par règle ratifiée ; un test de non-régression par bug ; aucun test ne passe à PASS sans exécution en CI. Les tests dépendant d'une décision ouverte sont créés au statut `BLOCKED` avec la référence OD.

**Format** : conserver la paire `XNNN_nom.tom` + `XNNN.expected.toml` du kit, en ajoutant `rule = "OD-0xx|D01§2"`, `phase`, `spec_version`.

**Corpus lexer (T2a), à créer après ratification** — exemples de familles :
- indentation : 4 espaces ; imbrication ; plusieurs DEDENT d'un coup ; retour à une largeur inconnue (REJECT TOM-LEX-002) ; tabulation en indentation (REJECT) ; tabulation hors indentation ; 2 espaces et 8 espaces (selon OD-018) ; ligne vide avec espaces ; commentaire seul mal indenté ; EOF sans NEWLINE ; DEDENT avant EOF.
- fins de ligne : LF, CRLF, CR seul, BOM (selon OD-024).
- UTF-8 invalide (REJECT), identifiant non ASCII (selon OD-024).
- littéraux : `0`, `9223372036854775807`, `9223372036854775808` (lexé, rejeté au typage), `-9223372036854775808` (selon OD-020), `1_000`, `0xFF` (selon OD-020), flottants (selon OD-021), chaînes avec chaque échappement, échappement inconnu (selon OD-022), chaîne non terminée (REJECT), `"#{x}"` (selon OD-022).
- mots-clés : chaque mot réservé utilisé comme identifiant (REJECT).

**Corpus parser (T2b)** : chaque production de `grammar.ebnf` ; priorité de chaque paire de niveaux adjacents (`1 + 2 * 3`, `not a and b`, `-x.y`, `f(x)?`) ; `a < b < c` (REJECT) ; bloc attendu après `:` (REJECT) ; `if` sans `:` ; `elif` orphelin ; `else` après `else` ; instruction au niveau fichier (selon OD-026) ; `fn` imbriquée (selon OD-027) ; `f[T](x)` (selon OD-033) ; cibles d'affectation invalides (selon OD-029). Vérification par **snapshot d'AST** (format S-expression ou JSON) revu explicitement.

**Propriétés** (dès T2) : idempotence lexer → reconstruction ; le parser ne plante jamais (fuzzing avec graine enregistrée) ; tout diagnostic a un code présent dans `diagnostics.toml`.

---

## 5. Décisions à soumettre maintenant

Pour démarrer T2 (lexer puis parser), il faut ratifier : **OD-055** (langage du bootstrap), **OD-016**, **OD-036**, **OD-018**, **OD-054**, puis les autres décisions LEX/PARSE de `OPEN_DECISIONS.md` (propositions de travail fournies, toutes conservatrices).

Les décisions de typage et de backend peuvent attendre T3–T5 et ne bloquent pas le lexer.
