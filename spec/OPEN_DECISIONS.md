# Décisions ouvertes

Mise à jour : 2026-12-09 (audit T0, voir `docs/AUDIT_T0.md`). Les propositions de travail ne sont **pas normatives**. Une décision n'est appliquée qu'après le statut `RATIFIÉ` avec date et auteur.

L'agent peut proposer une décision, mais ne doit pas trancher seul une règle qui modifie le comportement observable.

**Blocage** : `LEX` = bloque le lexer (T2a) · `PARSE` = bloque le parser (T2b) · `NAME` = resolver (T3) · `TYPE` = typage (T4) · `BACK` = backend/runtime (T5) · `LATER` = après T5.

## Ratifications du 2026-12-09

Ratifiées par l'auteur du langage : OD-016 (`def`), OD-036 (`let mut`), OD-055 (bootstrap C11), et en bloc les propositions de travail d'OD-017 à OD-035, OD-037, OD-054, OD-061. Les sous-points marqués « Reste ouvert » dans les fiches ne sont pas ratifiés. OD-003 (table de priorité) ratifiée ensuite le même jour, telle que dans `operators.toml`.

Abréviations des sources : voir `docs/AUDIT_T0.md` §0 (K = kit, D01–D06, A01–A05, V1–V3, GM = Grand Manuel, S10 = spécification 1.0, BC, RT5, ME1).

## Ratifications du 2026-12-09 (DR-01 à DR-12)

**Ratifié par l'humain le 2026-12-09** : toutes les recommandations de `docs/audit/DECISIONS_REQUIRED.md` sont ratifiées, options de `AGENT_MISSION.md` §4. Enregistré par l'agent coordinateur de la mission TOM 0.1 → 1.0 (étape 0).

| DR | Décision ratifiée | Version visée |
|---|---|---|
| DR-01 | Option A : `pure def`, pureté sur option, vérifiée ; classification des builtins ; nouveau code TOM-TYPE-013 | 0.2 |
| (DR-01, précision 2026-12-09) | Classification des builtins : impurs — `stdout_write`, `stdin_read_line`, `random_int` ; purs — tous les autres, y compris `arg`, `arg_count` et `assert` (ni E/S ni hasard, au sens de la recommandation « le reste l'est ») ; une `pure def main` est admise (elle ne peut rien afficher) ; ordre des modificateurs : `[ "pub" ] [ "pure" ] "def"` | 0.2 |
| DR-02 | Option A : `enum` et `struct` en 0.3, traits en 0.5 ; `match` étendu aux variants utilisateur et aux motifs imbriqués | 0.3 / 0.5 |
| DR-03 | Option A : conversions et fonctions de chaînes explicites, vérifiées (`int_to_float`, `float_to_int`, `int_to_uint`, `uint_to_int`, `float_to_string`, `uint_to_string`, `bool_to_string`, `concat`, `byte_len`, `parse_float`) ; `float_to_string` = plus courte représentation qui relit la même valeur | 0.2 |
| DR-04 | Option A : `break` et `continue`, ciblant le `while` qui les contient lexicalement ; nouveau code TOM-PARSE-007 hors boucle ; `while true` avec `break` n'est plus divergent | 0.2 |
| DR-05 | Option B : fonctions bit à bit sur UInt (`bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl`, `shr`) ; littéraux `0x` et `0b` ; décalage ≥ 64 → erreur d'exécution | 0.2 |
| DR-06 | Option A : `Array[T]` par valeur ; bornes vérifiées (TOM-RUN-008) ; comptage de références ; `for x in tableau` en lecture seule | 0.3 |
| DR-07 | Option A : un fichier = un module ; `import` ; `pub` ; noms qualifiés ; pas d'import circulaire | 0.5 |
| DR-08 | Option A : `requires` et `ensures` (au pluriel), `result` disponible dans `ensures` ; vérifiés à l'exécution d'abord ; quatre statuts (PROVED, RUNTIME_CHECKED, UNKNOWN, FAILED) ; jamais de faux PROVED ; Unsafe après la FFI | 0.4 |
| DR-09 | Option B : IR produite en fin de passe 5 ; backend C11 consommant l'IR | 0.6 |
| DR-10 | Option A : tomfmt sans configuration ; `tomc fmt --check` (code 1 si changement) ; `--manifest` | 0.2 |
| DR-11 | Option A : `Result` et erreurs fatales ; pas d'exceptions | 0.3 (formalisation) |
| DR-12 | Les quatre petites décisions telles que proposées : exposant des flottants (`1.0e-9`), nom « TOM », identifiants de tests `<PHASE>-<NNN>` (IDs du kit conservés comme alias), colonne de statut dans `keywords.txt` (`active`, `parsed-only`, `reserved`) | 0.2 |

Fiches OD mises à jour en conséquence : OD-004, OD-005, OD-006/OD-041, OD-007, OD-012/OD-015/OD-056, OD-014, OD-021, OD-052, OD-055, OD-057, OD-059.

## Ratification OD-007 — syntaxe des génériques utilisateur (2026-12-09)

**Ratifié par l'humain le 2026-12-09** (syntaxe demandée par l'agent de
spécification du jalon 0.3, tranchée par l'humain). Enregistré par
l'agent de spécification 0.3.

- Définition : `def identite[T](x: T) -> T:` — crochets après le nom.
- Appel : `identite[Int](42)`, avec arguments de type explicites à
  l'appel. **Pas d'inférence inventée** : un appel sans crochets à une
  fonction générique est rejeté (TOM-TYPE-014), de même qu'un appel avec
  un mauvais nombre d'arguments de type.
- Même règle pour les types : `struct Pile[T]:`, `enum ...[T]:`.
- Paramètres de type : identifiants capitalisés (comme `Int`).
- Aucune contrainte ni borne en 0.3 (les traits arrivent en 0.5).
- Implémentation : monomorphisation (une spécialisation C par
  combinaison d'arguments de type utilisée).
- Reste ouvert : la règle d'orphelin des traits (0.5) — une seule
  implémentation par couple (trait, type) est ratifiée, la règle
  d'orphelin ne l'est pas.


## Spécification OD-012 / OD-056 — contrats 0.4 (2026-12-09)

**Ratification déjà acquise** (DR-08, option A, ratifié par l'humain
le 2026-12-09 ; voir section « Ratifications du 2026-12-09 (DR-01 à
DR-12) ») : `requires` / `ensures` (pluriel), `result` disponible dans
`ensures`, vérifiés à l'exécution d'abord, quatre statuts (PROVED,
RUNTIME_CHECKED, UNKNOWN, FAILED), règle invariante « UNKNOWN n'est
jamais PROVED », niveaux P0–P5 pour la présentation seulement, Unsafe
après la FFI. **Cette section ne ratifie rien de nouveau** : elle
consigne la spécification 0.4 (jalon 0.4, étape « spécification »),
écrite par l'agent de spécification le 2026-12-09, en explicitant les
décisions d'interprétation qui ne figuraient pas dans les textes
ratifiés. Ces décisions d'interprétation sont des choix de
spécification, pas des ratifications : si l'humain les infirme, la
spec sera amendée avant l'implémentation.

- **Syntaxe** (`spec/grammar.ebnf`, révision 0.4) : clauses en tête du
  corps de la fonction, une par ligne, zéro, une ou plusieurs de
  chaque sorte, dans n'importe quel ordre ; clause mal placée :
  TOM-PARSE-009. Les clauses ne modifient pas la ligne de signature
  (`[pub] [pure] def …:`) et ne forment pas de section séparée.
- **Expressions** : expression ordinaire du langage ; clause de type
  non Bool : TOM-TYPE-016 (code non alloué en 0.3, alloué ici) ;
  `?` interdit dans une clause : TOM-TYPE-018 ; `result` seulement
  dans `ensures` : TOM-TYPE-017 dans `requires`, identifiant ordinaire
  dans le corps ; une clause voit les paramètres et les fonctions du
  fichier, jamais les `let` du corps (TOM-NAME-001).
- **Évaluation** : `requires` à l'entrée avant le corps, `ensures` à
  chaque sortie (y compris retour anticipé par `?` et fin implicite
  `Unit`), `result` lié à la valeur rendue ; chaque clause évaluée
  exactement une fois par appel ; chaque activation récursive vérifie
  ses propres contrats ; une erreur d'exécution levée pendant
  l'évaluation d'une clause est levée avec son propre code.
- **Violation** : code dédié **TOM-RUN-011** (TOM-RUN-003, « assert
  faux », n'est PAS réutilisé, OD-054 ; DR-08 laissait le choix entre
  TOM-RUN-003 et un code dédié, le code dédié est retenu pour que la
  distinction assert/contrat soit lisible). Message : `contrat
  « requires » violé dans « <fonction> » : <texte de la clause>`
  (ou `« ensures »`), position = mot-clé de la clause, code 101.
- **Pureté** : clauses soumises à TOM-TYPE-013 dans une `pure def` ;
  appels admis dans les clauses (y compris impurs dans une fonction
  non pure, y compris récursifs).
- **Génériques** : clauses vérifiées une fois, paramètres de type
  abstraits, comme le corps (`result: T`).
- **Obligations et rapport** : une obligation par clause ; PROVED,
  RUNTIME_CHECKED (défaut en 0.4), FAILED, UNKNOWN (non produit en
  0.4) ; niveaux P0 FAILED, P1 UNKNOWN, P2 RUNTIME_CHECKED requires,
  P3 RUNTIME_CHECKED ensures, P4 PROVED requires, P5 PROVED ensures
  (présentation seulement) ; FAILED = avertissement TOM-VERIFY-002
  non bloquant ; PROVED ne supprime pas le contrôle à l'exécution en
  0.4 ; rapport `tomc check --contracts` (humain et JSON normatif),
  `--contracts` refusé avec les autres commandes (code 2).
- **Prouveur** : R1 évaluation constante (littéraux Int/UInt/Bool
  seulement ; débordement ou division par zéro en constante : ni
  PROVED ni FAILED), R2 intervalles sur Int (expressions linéaires
  seulement ; pas d'UInt, pas de multiplication/division ; faits
  contradictoires = sortie inatteignable = PROVED par vacuité,
  explicite dans le rapport), R3 conditions d'un `if` englobant (par
  sortie, sans réaffectation entre la condition et la sortie ; ni
  `while` ni `match`) ; composition `and` / `or` / `not` ; ne prouve
  JAMAIS : flottants/NaN, chaînes, tableaux, appels de fonctions,
  effets de bord, aliasing/mutation, `while`, `match`, type `T`
  abstrait, sortie par `?` mentionnant `result`.
- **Spécification** : `spec/contracts.toml` (source de vérité),
  `spec/types.toml` [contracts], `spec/error-model.md` §5,
  `spec/cli.toml` ([commands.check] --contracts),
  `spec/diagnostics.toml` (TOM-PARSE-009, TOM-TYPE-016/017/018,
  TOM-RUN-011, TOM-VERIFY-002, statut `proposed`).
- **Tests** : `docs/milestones/0.4-plan-tests.md` (corpus de pièges,
  protocole de mutation).
- **Reste ouvert** (questions à l'humain, plan §9) : FAILED doit-il
  bloquer la compilation ? Supprimer le contrôle à l'exécution quand
  PROVED ? `result` doit-il devenir un mot réservé ? Égalité
  structurelle dans les clauses sur `Array` / struct ?


## Registre initial (inchangé)

| ID | Sujet | Proposition de travail | Impact | Blocage | Statut |
|---|---|---|---|---|---|
| OD-001 | Overflow Int/UInt | Safe vérifié ; wrapping explicite | Sémantique | BACK | **RATIFIÉ 2026-12-09** (partie vérifiée) — dépassement = erreur d'exécution TOM-RUN-001, code 101 ; syntaxe du wrapping explicite : OUVERT |
| OD-002 | Division et shifts | Définir zéro, signes et plages | Portabilité | BACK | **RATIFIÉ 2026-12-09** (division) — `/` et `%` tronqués vers zéro, reste du signe du dividende ; division entière par zéro TOM-RUN-002 ; `INT_MIN / -1` TOM-RUN-001 ; Float IEEE. Décalages : OD-004 |
| OD-003 | Priorités | Table complète et associativité | Parser | **PARSE** | **RATIFIÉ 2026-12-09** — `operators.toml` tel quel pour le sous-ensemble 0.1 (bit à bit et décalages : OD-004) |
| OD-004 | Bitwise | Fonctions bit à bit sur UInt + littéraux `0x`/`0b` | SYBIL | LATER | **RATIFIÉ 2026-12-09** (DR-05, option B, ratifié par l'humain) — fonctions `bit_and`, `bit_or`, `bit_xor`, `bit_not`, `shl`, `shr` sur UInt ; littéraux `0x` et `0b` ; décalage ≥ 64 → erreur d'exécution ; opérateurs `& \| ^ ~ << >>` reportés (décision future si SYBIL montre que la lisibilité en souffre) |
| OD-005 | Mutabilité/alias | Sémantique de valeur pour `Array[T]` (copie à l'affectation, comptage de références, copie à l'écriture) ; pas de cycles possibles avec des valeurs | Sûreté | TYPE | **RATIFIÉ 2026-12-09** (DR-06, option A, ratifié par l'humain) — `Array[T]` par valeur ; `for x in tableau` en lecture seule ; accès hors bornes TOM-RUN-008 |
| OD-006 | Effets | `pure def` sur option, pureté vérifiée transitivement en passe 4 ; builtins classés (E/S et `random_int` non purs) | Pureté/E/S | TYPE | **RATIFIÉ 2026-12-09** (DR-01, option A, ratifié par l'humain) — nouveau code TOM-TYPE-013 ; voir OD-041 |
| OD-007 | Génériques/traits | `enum` pour les sommes, `struct` pour les produits ; traits en 0.5 (une seule implémentation par couple trait/type) ; syntaxe des génériques utilisateur : **ratifiée le 2026-12-09** (voir section « Ratification OD-007 » ci-dessous) | Typage | LATER | **RATIFIÉ 2026-12-09** (DR-02, option A, ratifié par l'humain) — conflit tranché : `enum`/`struct`, pas `type` ; monomorphisation pour les génériques utilisateur (0.3) ; **syntaxe ratifiée 2026-12-09, ratifié par l'humain** : crochets après le nom — `def identite[T](x: T) -> T:`, appel `identite[Int](42)` avec arguments de type explicites, `struct Pile[T]:`, `enum ...[T]:` ; paramètres de type capitalisés ; aucune borne en 0.3 ; règle d'orphelin des traits (0.5) : OUVERTE |
| OD-008 | Héritage | Confirmer besoin et dispatch | ABI | LATER | OUVERT — GM : `class … extends`, simple ; V1 : privilégier traits |
| OD-009 | Option/Result | Layout et conversions d'erreurs | ABI | BACK | OUVERT |
| OD-010 | GC | Bootstrap conservateur puis précis envisagé | Runtime | BACK | **RATIFIÉ 2026-12-09** pour 0.1 — pas de GC : la mémoire est rendue à la fin du processus (limite annoncée) ; GC : OUVERT pour la suite |
| OD-011 | ABI/FFI | Appels, layout, symboles | Interop | LATER | OUVERT |
| OD-012 | Contrats | `requires`/`ensures`, vérifiés à l'exécution d'abord ; quatre statuts (PROVED, RUNTIME_CHECKED, UNKNOWN, FAILED) ; niveaux P0–P5 pour la présentation seulement | Vérificateur | LATER | **RATIFIÉ 2026-12-09** (DR-08, option A, ratifié par l'humain) — règle invariante : UNKNOWN n'est jamais PROVED ; **spécifié au jalon 0.4 le 2026-12-09** (voir section « Spécification OD-012 / OD-056 — contrats 0.4 ») : `spec/contracts.toml`, TOM-RUN-011, TOM-PARSE-009, TOM-TYPE-016/017/018, TOM-VERIFY-002 |
| OD-013 | Concurrence | Modèle mémoire et data races | Sûreté | LATER | OUVERT |
| OD-014 | Modules/CLI | Un fichier = un module ; `import chemin.module` ; seuls les noms `pub` sont visibles ; pas d'import circulaire ; noms qualifiés `module.nom` | Outils | NAME | **RATIFIÉ 2026-12-09** (codes de sortie, déjà ratifié ; imports ratifiés DR-07, option A, ratifié par l'humain) — 0 succès, 1 erreurs de compilation, 2 usage ou lecture, 3 échec du compilateur C ; `tomc run` rend le code du programme |
| OD-015 | Safe/Unsafe | Rien avant la FFI ; le moment venu, `unsafe:` en bloc, autorisé seulement dans un module déclaré non sûr | Garanties | LATER | **RATIFIÉ 2026-12-09** (DR-08, partie Safe/Unsafe, ratifié par l'humain) |

## Décisions ajoutées par l'audit T0

| ID | Sujet | Blocage | Type |
|---|---|---|---|
| OD-016 | Mot-clé de déclaration de fonction | **LEX** | Conflit — **RATIFIÉ** |
| OD-017 | Liste des mots-clés réservés (`keywords.txt`) | **LEX** | Manquant — **RATIFIÉ** |
| OD-018 | Discipline d'indentation | **LEX** | Conflit — **RATIFIÉ** |
| OD-019 | Commentaires `/* */`, `##`, `###` | **LEX** | Conflit — **RATIFIÉ** |
| OD-020 | Littéraux entiers (bases, `_`, INT_MIN) | **LEX** | Manquant — **RATIFIÉ** |
| OD-021 | Littéraux flottants | **LEX** | Manquant — **RATIFIÉ** (exposant ratifié 2026-12-09, DR-12 : `1.0e-9` accepté, ratifié par l'humain) |
| OD-022 | Chaînes : échappements, interpolation, Char | **LEX** | Conflit — **RATIFIÉ** |
| OD-023 | Continuation de ligne | **LEX** | Proposé non repris — **RATIFIÉ** |
| OD-024 | Fichier source : BOM, CR, EOF, Unicode des identifiants | **LEX** | Manquant — **RATIFIÉ** |
| OD-025 | Terminaison d'instruction | **PARSE** | Manquant — **RATIFIÉ** |
| OD-026 | Instructions au niveau fichier | **PARSE** | Conflit — **RATIFIÉ** |
| OD-027 | Fonctions imbriquées | **PARSE** | Sans sémantique — **RATIFIÉ** (sous-point tranché par OD-063) |
| OD-028 | Bloc vide / `pass` | **PARSE** | Manquant — **RATIFIÉ** |
| OD-029 | Cibles d'affectation, `%=` | **PARSE** | Sans sémantique — **RATIFIÉ** |
| OD-030 | Comparaisons chaînées | **PARSE** | Confirmation — **RATIFIÉ** |
| OD-031 | Unaires `~`, `+`, `-` sur UInt | **PARSE** | Sans sémantique — **RATIFIÉ** |
| OD-032 | Priorité de `not` | **PARSE** | Confirmation — **RATIFIÉ** |
| OD-033 | Appel générique `f[T]()` | **PARSE** | Ambiguïté — **RATIFIÉ** |
| OD-034 | Littéraux de liste | **PARSE** | Manquant — **RATIFIÉ** |
| OD-035 | `break`, `continue`, `match` hors sous-ensemble | **PARSE** | Confirmation — **RATIFIÉ** |
| OD-036 | `mut x` contre `let mut x` | **PARSE** | Conflit — **RATIFIÉ** |
| OD-037 | `pub` contre `public/private/module` | **PARSE** | Conflit — **RATIFIÉ** |
| OD-038 | `return` explicite contre dernière expression | TYPE | Conflit — **RATIFIÉ** |
| OD-039 | Type de retour omis | TYPE | Manquant — **RATIFIÉ** |
| OD-040 | Signature de `main` et code de sortie | BACK | Conflit — **RATIFIÉ** |
| OD-041 | Pureté par défaut contre E/S | TYPE | Conflit — **RATIFIÉ** (0.1 : non vérifiée) ; **complété 2026-12-09** (DR-01, option A, ratifié par l'humain) : `pure def` sur option, vérifié, TOM-TYPE-013 |
| OD-042 | Types non déclarés (Bool, Unit, Array…) ; IoError/IOError | TYPE | Manquant — **RATIFIÉ** |
| OD-043 | Typage des littéraux numériques | TYPE | Manquant — **RATIFIÉ** |
| OD-044 | Masquage et redéclaration | NAME | Manquant — **RATIFIÉ** |
| OD-045 | Références anticipées, récursion mutuelle | NAME | Manquant — **RATIFIÉ** |
| OD-046 | Sémantique de `for … in` | TYPE | Sans sémantique — **RATIFIÉ** |
| OD-047 | Indexation : type d'indice, hors bornes | TYPE | Sans sémantique — **RATIFIÉ** |
| OD-048 | Ordre d'évaluation, court-circuit | BACK | Proposé non ratifié — **RATIFIÉ** |
| OD-049 | Égalité et ordre (Float, String, Option) | TYPE | Manquant — **RATIFIÉ** |
| OD-050 | `+` sur String | TYPE | Conflit potentiel — **RATIFIÉ** |
| OD-051 | Règles de `?` | TYPE | Sans sémantique — **RATIFIÉ** |
| OD-052 | Result seul contre exceptions | LATER | Conflit majeur — **RATIFIÉ 2026-12-09** (DR-11, option A, ratifié par l'humain) : Result et erreurs fatales, pas d'exceptions |
| OD-053 | Dépassement : option globale contre choix par opération | BACK | Conflit — **RATIFIÉ** |
| OD-054 | Schéma des codes de diagnostic | **LEX** | Conflit — **RATIFIÉ** |
| OD-055 | Passes et langage du bootstrap | **LEX** | Conflit + manquant — **RATIFIÉ** ; **complété 2026-12-09** (DR-09, option B, ratifié par l'humain) : IR produite en fin de passe 5, backend C11 consommant l'IR |
| OD-056 | `requires/ensures` contre `require/ensure` | LATER | Conflit — **RATIFIÉ 2026-12-09** (DR-08, option A, ratifié par l'humain) : `requires`/`ensures` (pluriel) ; `result` disponible dans `ensures` ; **spécifié au jalon 0.4 le 2026-12-09** (voir section « Spécification OD-012 / OD-056 — contrats 0.4 ») : `require` / `ensure` (singulier) restent réservés et ne sont pas des mots-clés |
| OD-057 | Nom « TOM » ou « Tom » | LATER | Ouvert (V1) — **RATIFIÉ 2026-12-09** (DR-12, ratifié par l'humain) : « TOM » partout |
| OD-058 | Stdlib : prélude, surcharge, omissions | NAME | Manquant — **RATIFIÉ** |
| OD-059 | Identifiants et statuts des tests | BACK | Conflit — **RATIFIÉ 2026-12-09** (DR-12, ratifié par l'humain) : schéma `<PHASE>-<NNN>`, IDs du kit conservés comme alias |
| OD-060 | PDF corrompus à régénérer | LATER | Documentation — **RATIFIÉ** (résolu le 2026-12-09 : 7 documents régénérés, éditions antérieures archivées) |
| OD-061 | Préséance des sources | **LEX** | Manquant — **RATIFIÉ** |
| OD-062 | Points d'interprétation du lexer | LEX | **RATIFIÉ** |
| OD-063 | Points d'interprétation du parser | PARSE | **RATIFIÉ** |
| OD-064 | Syntaxe de match | PARSE | **RATIFIÉ** |
| OD-065 | Option et Result manipulables, opérateur ? | TYPE | **RATIFIÉ** |
| OD-066 | Prélude étendu (entrées, arguments, hasard, min/max) | NAME | **RATIFIÉ** |
| OD-067 | Source du hasard | BACK | **RATIFIÉ** |

---

## Ratifications du 2026-12-09 (typage et exécution)

Adoptées en bloc : OD-001 (partie vérifiée), OD-002 (division), OD-010 (0.1), OD-014 (codes de sortie), OD-038 à OD-043, OD-046 à OD-051, OD-053, OD-058. Erreur d'exécution : message avec position sur la sortie d'erreur, code de sortie **101**. `Result` ignoré : **avertissement**.

## Fiches détaillées

Chaque fiche : constat (sources), options, proposition de travail (non normative), tests à créer, décision.

### OD-016 — Mot-clé de déclaration de fonction · LEX
- **Constat** : `fn` (K `grammar.ebnf`, D01–D05, tests) ; `function` (A01–A05, V1–V3, RT5, BC) ; `def` (GM, S10, ME1). Dans GM et S10, `fn` sert aux lambdas (`fn(x: Int) => x * k`) et aux types fonction (`fn(Int) -> Bool`).
- **Options** : A) `fn` ; B) `function` ; C) `def`.
- **Proposition de travail** : A, seul choix présent dans les fichiers machine `spec/` et les tests existants. Conséquence à acter : la syntaxe future des lambdas ne pourra pas réutiliser `fn` sans règle de désambiguïsation (OD-007).
- **Tests** : `LEX-KW-*` ; `fn` accepté ; `def`/`function` traités selon OD-017.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — option C : `def`. `fn` et `function` deviennent des mots réservés (OD-017).

### OD-017 — Mots-clés réservés · LEX
- **Constat** : D06 exige `spec/keywords.txt` ; absent. Les mots utilisés par la grammaire 0.1 sont : `fn pub let mut return if elif else while for in and or not true false`. Les autres documents utilisent en plus : `type trait impl enum struct class interface module import export const pure unsafe match case break continue do try catch finally throw is as extends override final abstract sealed private public protected require ensure requires ensures self Self def function`.
- **Options** : A) réserver seulement les 16 mots du sous-ensemble ; B) réserver aussi les mots futurs (rejet avec un diagnostic « mot réservé pour une version future »).
- **Proposition de travail** : B, pour éviter de casser des programmes lors des ajouts. La liste exacte des mots futurs est à valider.
- **Tests** : un REJECT par mot réservé utilisé comme identifiant.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — option B (liste dans `spec/keywords.txt`, révisable).

### OD-018 — Discipline d'indentation · LEX
- **Constat** : D01 « un niveau vaut quatre espaces » ; A01 « pile d'entiers », toute largeur supérieure émet INDENT ; V1 « largeur recommandée ».
- **Options** : A) strict : largeur multiple de 4 et augmentation d'un seul niveau à la fois ; B) pile libre (Python) et 4 espaces imposés par `tomc fmt` seulement ; C) multiple de 4 mais sauts de plusieurs niveaux admis.
- **Proposition de travail** : A, rejet par TOM-LEX-002 avec message distinct pour « tabulation », « largeur non multiple de 4 », « saut de plus d'un niveau », « retour à une largeur inconnue ».
- **Tests** : 2, 4, 6, 8 espaces ; DEDENT multiple ; dédent inconnu ; tabulation.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — option A (strict).

### OD-019 — Commentaires · LEX
- **Constat** : `#` partout. `/* … */` : GM, S10 (V1 : « à confirmer »). Documentation : `###` (GM, V1) ou `##` (A01).
- **Proposition de travail** : 0.1 = `#` uniquement. `##`/`###` sont de simples commentaires pour le lexer (aucune sémantique) en attendant l'outil de documentation. `/*` n'est pas un commentaire (produit les tokens `/` et `*`, donc une erreur de syntaxe).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-020 — Littéraux entiers · LEX
- **Constat** : `grammar.ebnf` ne définit pas `integer_literal`. D01 : décimal, moins unaire, hors plage rejeté au typage. A01 : `_` entre chiffres ; suffixes dans une « table fermée » non fournie. Bitboards SYBIL : l'hexadécimal et le binaire sont pratiquement indispensables. **Problème** : avec un moins unaire, `-9223372036854775808` contient le littéral `9223372036854775808` hors plage de `Int`.
- **Options INT_MIN** : A) le typage traite `-` suivi d'un littéral comme un littéral négatif ; B) INT_MIN uniquement via une constante de bibliothèque ; C) littéral non typé jusqu'à l'application du moins.
- **Proposition de travail** : 0.1 = décimal, `_` entre chiffres, pas de suffixes ; `0x`/`0b` à ratifier séparément ; INT_MIN : option A.
- **Tests** : bornes, `_` en tête/fin (REJECT), `00` (zéros en tête : à décider).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail. **Restent ouverts** : `0x`/`0b`, zéros en tête.

### OD-021 — Littéraux flottants · LEX
- **Constat** : aucune grammaire. Exemples : `0.125`, `0.5`, `2.0`.
- **Proposition de travail** : 0.1 = `chiffres "." chiffres` obligatoirement des deux côtés ; exposant à décider ; pas de littéraux `inf`/`nan`.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail. **Reste ouvert** : exposant (refusé en 0.1 tant que non décidé).

### OD-022 — Chaînes, interpolation, Char · LEX
- **Constat** : D01 : échappements `\\ \" \n \r \t`. GM et S10 utilisent l'interpolation `"#{x}"`. `Char` et `'…'` : OUVERT (A01, V1).
- **Proposition de travail** : 0.1 = cinq échappements seulement ; tout autre `\x` = erreur lexicale ; pas de chaîne multiligne (NEWLINE dans une chaîne = erreur) ; `#{` est du texte littéral (pas d'interpolation) ; pas de littéral Char.
- **Risque** : si l'interpolation est adoptée plus tard, `"#{"` changera de sens → à décider maintenant si possible.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-023 — Continuation de ligne · LEX
- **Constat** : A01 et V1 proposent : pas de NEWLINE/INDENT/DEDENT entre `(` `)` et `[` `]` ; pas de `\`. K muet.
- **Proposition de travail** : adopter telle quelle.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-024 — Fichier source et identifiants · LEX
- **Constat** : CRLF/LF admis (D01). Rien sur BOM, CR seul, absence de NEWLINE final, espaces de fin, lignes blanches avec espaces, caractères de contrôle. Identifiants Unicode : OUVERT (A01 recommande NFC).
- **Proposition de travail** : BOM initial ignoré ; CR seul = erreur ; NEWLINE implicite à EOF ; espaces de fin ignorés ; ligne ne contenant que des espaces = ligne vide ; caractères de contrôle hors `\t` `\n` `\r` = erreur ; **0.1 = identifiants ASCII seulement**, Unicode reporté (ajout sans rupture possible plus tard).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-025 — Terminaison d'instruction · PARSE
- **Constat** : `grammar.ebnf` ne place NEWLINE qu'avant INDENT ; A01 termine chaque instruction par NEWLINE.
- **Proposition de travail** : chaque instruction simple se termine par NEWLINE ; une instruction par ligne ; pas de `;`.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-026 — Instructions au niveau fichier · PARSE
- **Constat** : K `program = { declaration | statement }` ; A01 `file = { newline | declaration }`. Moment d'exécution des instructions de niveau fichier non défini.
- **Proposition de travail** : 0.1 = déclarations seulement ; une instruction au niveau fichier produit TOM-PARSE-001 (aide : « placer le code dans main »).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-027 — Fonctions imbriquées · PARSE
- **Constat** : `block` admet `declaration`. Captures et closures non ratifiées (D01 §3).
- **Proposition de travail** : 0.1 = interdites (diagnostic dédié), ou analysées puis rejetées par le resolver. À choisir.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — interdites en 0.1. **Reste ouvert** : phase du rejet ; par défaut le parser émet TOM-PARSE-004.

### OD-028 — Bloc vide · PARSE
- **Constat** : un bloc exige au moins une ligne indentée ; aucun `pass`.
- **Proposition de travail** : pas de bloc vide en 0.1 ; un corps Unit s'écrit `return`.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-029 — Cibles d'affectation · PARSE
- **Constat** : `assign_stmt = postfix_expression …` admet `f() = 1`, `x? = 1`, `a.b = 1`, `a[i] = 1`. `%=` absent alors que `%` existe.
- **Proposition de travail** : 0.1 = seul un identifiant est une cible valide (nouveau code, ex. TOM-PARSE-002 « cible d'affectation invalide ») ; champs et index attendent OD-005 ; ajout de `%=` à décider.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail. **Reste ouvert** : `%=` (absent en 0.1).

### OD-030 — Comparaisons chaînées · PARSE
- **Constat** : non associatives dans `operators.toml` ; A01 interdit de leur donner une sémantique sans décision.
- **Proposition de travail** : `a < b < c` rejeté avec un diagnostic dédié suggérant `a < b and b < c`.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-031 — Unaires sans sémantique · PARSE
- **Constat** : `~` et `+` unaires présents dans la grammaire et la table, sans aucune sémantique ; `-` sur UInt non défini.
- **Options** : A) retirer `~` et `+` unaire du sous-ensemble 0.1 ; B) les analyser et les rejeter au typage (« non supporté en 0.1 »).
- **Proposition de travail** : A pour `~` (dépend d'OD-004), B pour `+`. `-` sur UInt : rejet au typage jusqu'à OD-001.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-032 — Priorité de `not` · PARSE
- **Constat** : `not` est au niveau unaire (60), au-dessus de `==` (30) : `not a == b` vaut `(not a) == b`, contrairement à Python. GM a la même priorité.
- **Proposition de travail** : confirmer, avec un avertissement de lint sur `not x == y`.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-033 — Appel générique `f[T](x)` · PARSE
- **Constat** : `stdlib-api.toml` utilise `array_new[T]()` ; la grammaire lit `f[T]` comme une indexation.
- **Proposition de travail** : exclu de 0.1 ; les signatures génériques de la stdlib restent documentaires jusqu'à OD-007.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.
- **Complété 2026-12-09 (0.3, OD-007 ratifié par l'humain)** : l'appel générique `f[T](x)` est admis, crochets après le nom, arguments de type explicites obligatoires (TOM-TYPE-014 sinon) ; l'ambiguïté avec l'indexation est tranchée par anticipation sur le segment entre crochets (voir `spec/grammar.ebnf`).

### OD-034 — Littéraux de liste · PARSE
- **Constat** : `[1, 2, 3]` utilisé par D05 T002 et V1 ; absent de `primary`.
- **Proposition de travail** : exclu de 0.1 ; T002 marqué BLOCKED.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.
- **Complété 2026-12-09 (0.3, DR-06)** : le littéral de tableau `[1, 2, 3]` est admis (éléments de même type ; `[]` vide exige un type attendu, sinon TOM-TYPE-009).

### OD-035 — Constructions hors sous-ensemble · PARSE
- **Constat** : `break`, `continue`, `match`, `|>`, `..`, `is`, `as`, `do:` sont décrits ailleurs.
- **Proposition de travail** : confirmer leur absence en 0.1 ; mots réservés selon OD-017 ; diagnostic « construction non supportée en 0.1 » plutôt qu'une erreur de syntaxe générique.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail.

### OD-036 — Forme de la liaison mutable · PARSE
- **Constat** : `mut x = e` (K, D01, D05, V1) ; `let mut x = e` (GM, S10, ME1, BC). STATUS dit « `mut` réassignable » sans préciser la forme.
- **Options** : A) `mut x = e` ; B) `let mut x = e` ; C) les deux (déconseillé : deux formes pour une règle).
- **Proposition de travail** : A, forme du kit et des tests.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — option B : `let mut x = e`.

### OD-037 — Visibilité · PARSE
- **Constat** : `pub` (K, D01) ; `public`, `private`, `module`, `protected` (GM, S10, V1).
- **Proposition de travail** : 0.1 = `pub` analysé ; sa sémantique attend les modules (OD-014). Visibilité par défaut à décider.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — `pub`. **Reste ouvert** : visibilité par défaut (NAME).

### OD-038 — Valeur de retour · TYPE
- **Constat** : D01 §4 et A01 : `return`, retour obligatoire sur tous les chemins. GM : la dernière expression est la valeur de retour. **D01 §6 se contredit** : `read_config` se termine par `parse_config(bytes)` sans `return`.
- **Proposition de travail** : `return` explicite seul en 0.1 ; corriger l'exemple de D01 ; nouveau code « chemin sans retour ».
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `return` explicite seul ; l'exemple de TOM_01 §6 est à corriger (`docs/ERRATA_PDF.md`).

### OD-039 — Type de retour omis · TYPE
- **Proposition de travail** : `-> T` omis signifie `Unit`. Pas d'inférence du type de retour.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `-> T` omis signifie `Unit` ; pas d'inférence du type de retour.

### OD-040 — Point d'entrée · BACK
- **Constat** : `main() -> Int` (K) ; `-> Unit` (S10) ; `-> Result[Int, IOError]` (A02). Correspondance Int 64 bits → code de sortie non définie.
- **Proposition de travail** : 0.1 = `def main() -> Int` seul ; valeur hors 0–255 : comportement à décider (erreur d'exécution, troncature ou valeur fixe) ; `main` absent → diagnostic.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `def main() -> Int`, sans paramètre ; la valeur rendue devient le code de sortie ; hors 0–255 : erreur d'exécution TOM-RUN-004 (code 101) ; `main` absent : TOM-NAME-004 ; signature différente : TOM-TYPE-008.

### OD-041 — Pureté et E/S · TYPE
- **Constat** : D01 : fonctions pures par défaut, effets déclarés « dans une future syntaxe ». `stdout_write` existe. Aucun programme utilisateur ne peut donc légalement écrire sur la sortie.
- **Options** : A) 0.1 ne vérifie pas la pureté (documenté) ; B) `main` seul a le droit d'appeler des fonctions d'E/S ; C) attendre OD-006.
- **Proposition de travail** : A, en l'annonçant comme limite ; aucun test ne revendique la pureté.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — option A : la pureté n'est pas vérifiée en 0.1 ; limite annoncée dans la documentation.

### OD-042 — Types non déclarés · TYPE
- **Constat** : `types.toml` omet Bool et Unit. `stdlib-api.toml` utilise Array, Map, Instant, Duration, ParseError, IoError sans les déclarer. `IoError` (K, D02) contre `IOError` (V1, A02). `read_file` renvoie `Array[UInt]` (octets en u64). Méthodes de types intégrés (`is_ok()`, D03) non listées.
- **Proposition de travail** : ajouter Bool et Unit ; garder `IoError` ; type octet à décider avec OD-004.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `Bool` et `Unit` ajoutés ; `IoError` retenu ; les autres types déclarés seulement sont refusés en 0.1 (TOM-TYPE-006).

### OD-043 — Typage des littéraux · TYPE
- **Constat** : pas de conversion implicite ; `let u: UInt = 5` non statué.
- **Proposition de travail** : un littéral entier prend le type attendu (Int ou UInt) s'il est dans la plage, Int sinon ; jamais Float.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — un littéral entier prend le type attendu (Int ou UInt) s'il est dans la plage, Int par défaut ; un littéral flottant qui dépasse Float est hors plage (TOM-TYPE-003).

### OD-044 — Masquage · NAME
- **Constat** : A01 recommande d'autoriser avec avertissement configurable.
- **Proposition de travail** : redéclaration dans la même portée = erreur ; masquage d'une portée englobante = avertissement.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, sur recommandation de l'agent) :
  - redéclaration d'un nom dans la **même portée** = erreur TOM-NAME-002 (deux `let x` dans le même bloc, deux fonctions de même nom, deux paramètres de même nom) ;
  - les paramètres et le corps de la fonction forment **une seule portée** : `let x` qui reprend un paramètre `x` = erreur TOM-NAME-002 ;
  - masquage d'un nom d'une **portée englobante** (bloc `if`/`while`/`for`, ou fonction de niveau fichier) = avertissement TOM-NAME-003, non bloquant ;
  - la variable de `for` appartient à la portée du corps de la boucle.

### OD-045 — Références anticipées · NAME
- **Proposition de travail** : les fonctions de niveau fichier sont visibles dans tout le fichier (récursion mutuelle) ; les liaisons locales à partir de leur déclaration.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, sur recommandation de l'agent) :
  - les fonctions de niveau fichier sont visibles dans **tout le fichier**, avant comme après leur déclaration (récursion et récursion mutuelle permises) ;
  - une liaison locale est visible **à partir de l'instruction suivant** sa déclaration : dans `let x = x + 1`, le `x` de droite désigne le `x` englobant (sinon TOM-NAME-001) ;
  - un nom inconnu = TOM-NAME-001.

### OD-046 — `for … in` · TYPE
- **Constat** : protocole d'itération (Iterable chez GM/S10) absent du sous-ensemble ; aucune expression itérable n'existe en 0.1.
- **Proposition de travail** : analysé mais rejeté au typage en 0.1 (« aucun type itérable »), ou retiré.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `for` analysé mais refusé au typage en 0.1 (TOM-TYPE-006).
- **Complété 2026-12-09 (0.3, DR-06)** : `for x in tableau` accepté sur `Array[T]` ; `x` liaison immuable, tableau et longueur figés à l'entrée ; `for` sur un autre type : TOM-TYPE-001.

### OD-047 — Indexation · TYPE
- **Constat** : `array_get` prend un `UInt` ; type de `a[i]` et comportement hors bornes (S10 : erreur E502) non fixés.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — indexation refusée au typage en 0.1 (TOM-TYPE-006), comme l'accès membre.
- **Complété 2026-12-09 (0.3, DR-06, DR-02)** : indexation `a[i]` acceptée (i: Int, hors bornes TOM-RUN-008), accès membre `p.nom` accepté ; cibles d'affectation étendues à `a[i]` et `p.nom` (TOM-PARSE-002 sinon).

### OD-048 — Ordre d'évaluation · BACK
- **Proposition de travail** : ratifier gauche → droite et court-circuit (A01, S10, GM concordent).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — évaluation de gauche à droite (arguments et opérandes), `and`/`or` en court-circuit.

### OD-049 — Égalité et ordre · TYPE
- Float : NaN, −0. String : comparaison par points de code ou octets. `==` sur Option/Result.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `==` et `!=` sur Int, UInt, Float, Bool, String (même type des deux côtés) ; `< <= > >=` sur Int, UInt, Float ; Float suit IEEE-754 (NaN ≠ NaN, −0 = 0) ; String comparé octet par octet.

### OD-050 — `+` sur String · TYPE
- **Constat** : GM : pas de concaténation implicite. K muet.
- **Proposition de travail** : `+` réservé aux nombres en 0.1.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `+` réservé aux nombres en 0.1.

### OD-051 — Opérateur `?` · TYPE
- Option dans une fonction Option ; Result[_, E] dans une fonction Result[_, E] de même E ; tout le reste rejeté, conversions explicites (D01). À confirmer.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — `?` refusé au typage en 0.1 (TOM-TYPE-006) tant que Option/Result ne sont pas manipulables.

### OD-052 — Modèle d'erreur · LATER
- **Constat** : D01, D03, V1 : Result seul. GM et S10 §11 : exceptions `throw/catch/finally` en plus de Result (« invariant violé ou panne : exception »).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (ratifié par l'humain, DR-11 option A) — formaliser l'existant : erreurs prévisibles par `Result` et `Option`, violations d'invariants par une erreur d'exécution fatale (code 101). Pas d'exceptions.
- **Complété 2026-12-09 (0.3)** : formalisation écrite dans `spec/error-model.md` (source de vérité ; table TOM-RUN-001 à TOM-RUN-010 ; contrats hors 0.3, renvoi au jalon 0.4).

### OD-053 — Dépassement : granularité · BACK
- **Constat** : S10 : arithmétique vérifiée, ArithmeticError, sauf **option globale** de compilation wrapping. D01 : le compilateur ne doit pas choisir silencieusement entre trap et wrap ; wrapping explicite par opération. Une option globale change la sémantique observable selon la ligne de commande.
- **Proposition de travail** : vérifié toujours ; wrapping uniquement par opération explicite (syntaxe : OD-001).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — arithmétique entière toujours vérifiée, aucune option globale ; dépassement : erreur d'exécution TOM-RUN-001, code 101. Le wrapping explicite par opération reste à définir (OD-001).

### OD-054 — Schéma de diagnostics · LEX
- **Constat** : K : `TOM-<PHASE>-<NNN>`, mais `TOM-TYPE-BOOL` n'est pas numérique. S10 : `TOM-E001…E601` (E306 = mutation immuable, équivalent de TOM-MUT-001). Codes manquants pour le sous-ensemble : chaîne non terminée, échappement invalide, UTF-8 invalide (à distinguer de LEX-001 ?), littéral hors plage, mot réservé, comparaison chaînée, cible d'affectation invalide, bloc attendu, chemin sans retour, arité, type inconnu, redéclaration, `?` incompatible, `main` absent.
- **Proposition de travail** : garder le schéma K ; renommer `TOM-TYPE-BOOL` en code numérique avec alias de compatibilité ; abandonner `TOM-E…` ; compléter le registre avant T2a.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail ; nouveaux codes dans `diagnostics.toml` (statut `proposed`).

### OD-055 — Passes et langage du bootstrap · LEX
- **Constat** : K, D04 : lexer, parser, resolver, type checker, contract verifier, backend. GM : lexer, parser, resolver, typechecker, lowering (IR), codegen. L'IR typée (D04 §3) n'a pas de passe dédiée dans K. Langage d'implémentation : D04 « C11 ou langage hôte documenté » ; GM : compilateur en TOM.
- **Proposition de travail** : garder les six passes de K ; le lowering vers l'IR est la première étape du backend ; en 0.1 le contract verifier est une passe identité documentée. **Le langage hôte doit être choisi par l'humain.**
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — bootstrap en **C11** ; six passes de K, lowering vers l'IR en tête du backend, contract verifier = passe identité en 0.1.

### OD-056 — Mots-clés de contrats · LATER
- `requires/ensures` (D03) contre `require/ensure` (A01, V1) ; variable `result` réservée dans les postconditions.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (ratifié par l'humain, DR-08 option A) — `requires`/`ensures` (pluriel) ; `result` disponible dans `ensures`.

### OD-057 — Nom et casse · LATER
- « TOM » ou « Tom » (V1 §13).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (ratifié par l'humain, DR-12) — « TOM » partout.

### OD-058 — Bibliothèque standard · NAME
- **Constat** : pas d'`import` dans la grammaire → prélude implicite non défini ; `to_string(Int)` sans règle de surcharge ; omissions non justifiées par rapport à D02 : `stdin_read_line`, `bit_*`, `popcount`, `trailing_zeros` ; `abs(Int)` sur INT_MIN.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, recommandations de l'agent adoptées) — prélude 0.1 sans `import` : `to_string`, `assert`, `stdout_write`, `abs`, `sqrt`, `sin`, `cos`, `log`, `pow` ; un nom utilisateur qui en reprend un le masque (avertissement TOM-NAME-003) ; pas de surcharge en 0.1. Un `Result` ignoré dans une instruction-expression : avertissement TOM-TYPE-007.

### OD-059 — Tests · BACK
- **Constat** : A001/A002 (K) contre T001–T003 (D05) contre `INDENT-001`… (A05). T002 non analysable (OD-034). T003 absent du kit.
- **Proposition de travail** : schéma `<PHASE>-<NNN>` aligné sur les diagnostics ; garder les IDs du kit comme alias ; ajouter T003 ; T002 BLOCKED.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (ratifié par l'humain, DR-12) — schéma `<PHASE>-<NNN>` ; IDs du kit conservés comme alias.
- **Mise en œuvre (0.2)** : champ `alias = "<PHASE>-<NNN>"` dans chaque `[[case]]` des `manifest.toml` (lexer, parser, compilateur ; 149 alias) ; mapping L→LEX, P→PARSE, X→RUN, K→TYPE, LINT→LINT, numéro conservé (ex. L024 → LEX-024, X034 → RUN-034). Les IDs du kit restent l'`id` et le `file` (les scripts globent `L*`, `P*`, `[XK]*` et l'`awk` exige la ligne `mode` juste après la ligne `file`).

### OD-060 — Documentation · LATER
- A01, A05, RT5 et d'autres PDF contiennent des objets ReportLab bruts ; la liste « Artefacts normatifs » d'A01 §6 est perdue. Régénérer.

- **Décision** : ✅ RATIFIÉ 2026-12-09 — option « jeu cohérent » : TOM_01 à TOM_06 et le guide du kit sont réécrits depuis `docs/pdf_src/` (exemples vérifiés par tomc, tableaux extraits de `spec/`) ; les 14 autres PDF sont archivés dans `PDF/historique/`.
### OD-061 — Préséance des sources · LEX
- **Constat** : V1 définit ÉTABLI comme « présent dans le Grand Manuel », mais GM contredit le kit sur `def`, `let mut`, `public`, retour implicite, exceptions. Aucune règle écrite de préséance.
- **Proposition de travail** : `spec/` (une fois ratifié) > D01–D06 > annexes et volumes 1.1 > S10/ME1/BC > GM (historique). À écrire dans `STATUS.md`.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage) — proposition de travail. Une ratification explicite prime sur cet ordre (ex. OD-016, OD-036 tirés de GM).

### OD-062 — Points d'interprétation du lexer · LEX
- **Constat** : dix cas non tranchés par la spécification ratifiée, rencontrés pendant l'implémentation du lexer (T2a). Liste détaillée dans `docs/LEXER.md` § « Points d'interprétation ».
- **Proposition de travail** : conserver les choix implémentés. Les plus visibles pour un programmeur : tabulation brute interdite dans une chaîne (point 2), contrôles C1 interdits partout (point 3), flottant trop grand non signalé par le lexer (point 9).
- **Tests** : couverts par `tests/lexer/` (L003, L014, L023, L105, L109) ; à modifier si un choix est infirmé.
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, sur recommandation de l'agent) — les dix choix de `docs/LEXER.md` sont conservés tels qu'implémentés.

### OD-063 — Points d'interprétation du parser · PARSE
- **Constat** : dix cas non tranchés ou conséquences de la grammaire ratifiée, rencontrés pendant l'implémentation du parser (T2b). Liste détaillée dans `docs/PARSER.md` § « Conséquences et choix à confirmer ».
- **Proposition de travail** : conserver les choix implémentés. Les plus visibles : le parser ne s'exécute pas après une erreur lexicale (point 1) ; une limite d'implémentation de 1 000 niveaux d'imbrication avec le nouveau code TOM-PARSE-006 (point 2) ; les fonctions imbriquées rejetées dès le parser, ce qui tranche le sous-point ouvert d'OD-027 (point 6).
- **Tests** : `tests/parser/` (P016, P102, P104, P110, P116, P117, P122).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (auteur du langage, sur recommandation de l'agent) — les dix choix de `docs/PARSER.md` sont conservés tels qu'implémentés ; le sous-point ouvert d'OD-027 est tranché (rejet par le parser, TOM-PARSE-004) ; TOM-PARSE-006 passe au statut `registered`.

## Ratifications du 2026-12-09 (exercice « jeu des allumettes »)

### OD-064 — Syntaxe de match · PARSE
- **Constat** : V1 écrit les branches sans mot-clé (`Ok(value):`) ; GM les préfixe par `case`. Préséance OD-061 : V1 l'emporte.
- **Décision** : ✅ RATIFIÉ 2026-12-09 — forme sans `case` :
  `match expression:` puis, indentées, des branches `motif:` suivies d'un bloc. Motifs 0.1 : `Some(x)`, `None`, `Ok(x)`, `Err(e)`, `_` ; `_` à la place du nom ignore la valeur (`Err(_)`). `match` devient un mot-clé actif ; `case` reste réservé. `match` est une instruction (pas une expression).

### OD-065 — Option et Result manipulables · TYPE
- **Décision** : ✅ RATIFIÉ 2026-12-09 (en bloc) :
  - types `Option[T]` et `Result[T, E]` dans les annotations, avec T et E parmi les types de base, `IoError`, `ParseError`, et des Option/Result imbriqués ;
  - constructeurs `Some(x)`, `None`, `Ok(x)`, `Err(e)` ; `None`, `Ok` et `Err` exigent un type attendu par le contexte (sinon TOM-TYPE-009) ;
  - `match` exhaustif (TOM-TYPE-011) ; branche inaccessible ou motif invalide : TOM-TYPE-012 ;
  - opérateur `?` (TOM_01 §6) : sur `Option[T]` dans une fonction qui rend un `Option`, sur `Result[T, E]` dans une fonction qui rend un `Result[_, E]` de même E ; sinon TOM-TYPE-010 ;
  - `==` reste refusé sur Option et Result en 0.1.

### OD-066 — Prélude étendu · NAME
- **Décision** : ✅ RATIFIÉ 2026-12-09 — ajout de `stdin_read_line() -> Result[String, IoError]`, `parse_int(String) -> Result[Int, ParseError]`, `arg_count() -> Int`, `arg(Int) -> Option[String]`, `random_int(Int, Int) -> Int`, `min(Int, Int) -> Int`, `max(Int, Int) -> Int`. Comportements aux limites : voir `spec/stdlib-api.toml` [prelude_0_1] (points d'implémentation à confirmer).

### OD-067 — Source du hasard · BACK
- **Décision** : ✅ RATIFIÉ 2026-12-09 — graine tirée de l'horloge au démarrage ; la variable d'environnement `TOM_SEED` (entier) la fixe pour rejouer une partie ou tester.

### OD-007 — Génériques utilisateur : syntaxe (fiche détaillée, 0.3) · TYPE
- **Constat** : DR-02 option A (ratifiée) prévoit `enum`/`struct` en 0.3 et la monomorphisation des génériques utilisateur, mais la syntaxe des génériques restait à demander à l'humain (OD-007, 0.3).
- **Décision** : ✅ RATIFIÉ 2026-12-09 (ratifié par l'humain) — crochets après le nom. Définition : `def identite[T](x: T) -> T:` ; appel : `identite[Int](42)` avec arguments de type explicites à l'appel (pas d'inférence inventée : un appel sans crochets à une fonction générique est rejeté, TOM-TYPE-014) ; même règle pour les types : `struct Pile[T]:`, `enum ...[T]:`. Paramètres de type : identifiants capitalisés (comme `Int`). Aucune contrainte/borne en 0.3 (traits en 0.5). Monomorphisation : une spécialisation C par combinaison d'arguments de type utilisée.
- **Amendement 2026-12-09 (ratifié par l'humain, appliqué au jalon 0.4)** : les crochets sont EXIGÉS PARTOUT pour les constructeurs génériques, même quand le type attendu est connu — `Pile([1])` est rejeté, même avec `let p: Pile[Int] = Pile([1])` ; il faut écrire `Pile[Int](...)`. Diagnostic : **TOM-TYPE-014** (déjà enregistré pour « constructeur générique sans arguments de type », `spec/diagnostics.toml` — aucun nouveau code). La règle vaut pour les constructeurs de struct et les variants d'enum avec charges (appels) ; elle ne vaut pas pour les variants nus d'un enum générique (aucune syntaxe d'appel, donc aucun emplacement pour les crochets : le type reste déduit du type attendu, sinon TOM-TYPE-009) ni pour les motifs de `match` (aucune syntaxe de crochets en motif : type déduit du type examiné). Tests : K061 (TOM-TYPE-009 → TOM-TYPE-014), K069 (struct sans crochets avec type attendu → TOM-TYPE-014), K070 (variant d'enum générique sans crochets avec type attendu → TOM-TYPE-014), X070 (variant nu générique déduit du type attendu, accepté), K068 corrigé (`Pile[Int]([3, 4])`).
- **Spécification** : `spec/grammar.ebnf` (révision 0.3), `spec/types.toml` ([generics], [user_types]), `spec/diagnostics.toml` (TOM-TYPE-014, TOM-NAME-005).
- **Tests** : `docs/milestones/0.3-plan-tests.md` §6 (GEN-*).
- **Reste ouvert** : la règle d'orphelin des traits (0.5).

---

## Ratifications et décisions du 2026-12-09 — démarrage du jalon 0.5

### OD-068 — DR-13, monades : option B · TYPE
- **Décision** : ✅ RATIFIÉ 2026-12-09 (ratifié par l'humain) — **option B** de `docs/proposals/DR-13-monades.md` (texte complet, qui fait foi) : traits et opérations monadiques concrètes par type, **sans HKT** ; pas de trait `Monad` artificiellement générique ; génériques de premier ordre préservés ; compatibilité avec `Option[T]`, `Result[T, E]` et `?` ; traits conçus pour permettre une évolution future vers les HKT ; aucune régression ; indentation significative préservée.
- **Nommage ratifié** : `map`, `flat_map`, `filter`, `map_error`, `unwrap_or` (`flat_map` plutôt que `bind`/`and_then`). Opérations par type : Option (`map`, `flat_map`, `filter`, `unwrap_or`), Result (`map`, `flat_map`, `map_error`, `unwrap_or`), Array (`map`, `flat_map`, `filter`) — **implémentation au jalon 0.6** (hors périmètre 0.5).
- **Lambdas ratifiées** : syntaxe `x => expression` et `(x, y) => expression` ; utilisables comme arguments et comme valeurs ; captures lexicales, **immuables par défaut**, pas de mutation implicite des variables capturées ; toute capture mutable doit être explicitement autorisée par le système de types. Implémentation au jalon 0.5 (voir OD-071).
- **Traits ratifiés** : déclaration de comportements abstraits, implémentations pour types concrets et implémentations génériques sur types paramétrés, résolution déterministe, détection des conflits. **Règle d'orphelin (tranche le point ouvert d'OD-007)** : une implémentation d'un trait doit être définie dans le module qui possède le trait ou dans celui qui possède le type ; une seule implémentation applicable par couple (trait, type) ; pas de résolution ambiguë.
- **Tests des lois** (0.6, avec les opérations) : identité à gauche, identité à droite, associativité, par tests de propriétés automatisés ; plus None, erreurs Result, tableaux vides, propagation `?`, compositions, typage des lambdas, captures, génériques, non-régression.
- **Feuille de route DR-13** : 0.5 traits + fonctions comme valeurs + lambdas + captures ; 0.6 opérations fonctionnelles ; 0.7+ étude HKT. Le conflit 0.6 (opérations fonctionnelles contre IR/LLVM de la mission) sera arbitré par Thomas au démarrage du 0.6.
- **Spécification** : `docs/proposals/DR-13-monades.md` ; fiches OD-070 à OD-073 ci-dessous pour les formes de détail décidées au démarrage de la 0.5.

### OD-069 — Contrats : les six questions du jalon 0.4 · LATER
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, **sur délégation de Thomas** (les six questions lui avaient été présentées ; il a délégué le choix) :
  1. **FAILED non bloquant** : une obligation FAILED reste un avertissement TOM-VERIFY-002 ; `tomc check --contracts` rend 0 si le programme compile (un faux FAILED est connu, R1(a) — bloquer rejetterait des programmes valides).
  2. **Contrôle à l'exécution conservé même quand PROVED** : la preuve ne supprime pas le contrôle runtime en 0.5 (prouveur jeune et limité ; sécurité d'abord ; la suppression pourra être une optimisation mesurée ultérieure, jamais le défaut silencieux).
  3. **`result` non réservé globalement** : liaison contextuelle dans `ensures` seulement ; dans le corps et ailleurs, `result` est un identifiant ordinaire.
  4. **Égalité structurelle `==`/`!=` introduite partout en 0.5** : définie récursivement sur `enum`, `struct`, `Array`, `Option`, `Result` (voir OD-073), y compris dans les clauses de contrats — pas une égalité réservée aux clauses.
  5. **Ordre P0–P5 conservé** : P0 FAILED, P1 UNKNOWN, P2 RUNTIME_CHECKED `requires`, P3 RUNTIME_CHECKED `ensures`, P4 PROVED `requires`, P5 PROVED `ensures` (présentation seulement).
  6. **Pas de clauses sur le prélude** : les fonctions du prélude n'ont pas de clauses `requires`/`ensures` ; leurs préconditions restent spécifiées dans `spec/stdlib-api.toml` et signalées par leurs codes dédiés (TOM-RUN-009 conversions, TOM-RUN-010 décalages), plus informatifs que TOM-RUN-011.
- **Spécification** : `spec/contracts.toml` (section décisions 0.5), `spec/types.toml` ([contracts]).

### OD-070 — Modules : forme de détail (DR-07) · NAME
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) — DR-07 option A ratifiée (un fichier = un module, `import`, `pub`) ; formes de détail : les `import` se placent en tête de fichier, avant toute autre déclaration (`TOM-PARSE-010` sinon) ; `import a.b.c` charge le fichier `a/b/c.tom` relatif au répertoire du fichier important ; `import std.<nom>` charge un module de la bibliothèque standard embarqué dans tomc ; l'alias local d'un module est son dernier segment (`c`) ; les noms étrangers s'utilisent **qualifiés** (`c.fonction(...)`, `c.Type`) — aucun nom étranger n'est importé sans qualification ; seuls les noms `pub` sont accessibles (accès à un nom non `pub` : **TOM-NAME-006**) ; module introuvable : **TOM-NAME-007** ; cycle d'imports : **TOM-NAME-008** ; alias déjà pris par un autre import ou une déclaration du fichier : **TOM-NAME-009** ; importer deux fois le même module est admis, sans effet. Un type `pub` expose son constructeur et ses champs/variants (la visibilité suit la déclaration du type). `main` doit être dans le fichier d'entrée et n'est jamais importé.
- **Fichier projet `tom.toml`** (AUD-ID-001) : cherché dans le répertoire du fichier d'entrée (pour `build`/`run`/`check`) et à la racine du projet pour `tomc test` ; champs reconnus : `name`, `version`, `entry` (chaînes) ; fichier mal formé ou champ inconnu : TOM-BUILD-003 ; il est facultatif.
- **Justification** : la qualification systématique garde la résolution des noms déterministe et sans ambiguïté, dans l'esprit de DR-07 option A ; la recherche relative au fichier important rend les projets déplaçables sans configuration.

### OD-071 — Lambdas, types fonction, captures (DR-13, part 0.5) · TYPE
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) :
  - **Syntaxe** : `x => expression`, `(x, y) => expression`, `() => expression` ; paramètres nommés, avec annotation de type facultative (`(x: Int) => ...`) ; sans annotation, les types des paramètres sont **inférés du type fonction attendu** par le contexte (argument, annotation de `let`, type de retour) ; sans type attendu : **TOM-TYPE-020**. Le corps est une expression unique.
  - **Type fonction** : notation `fn(P1, P2) -> R` (`fn` devient un mot-clé actif en position de type, comme le proposaient les sources historiques) ; `fn() -> R` pour zéro paramètre. Une valeur de type fonction n'est pas comparable (`==` : TOM-TYPE-001).
  - **Référence de fonction nommée** : un nom de fonction utilisé comme valeur (sans appel) dénote la fonction ; une fonction générique ne peut pas être référencée sans spécialisation — l'écrire dans une lambda (`x => f[T](x)`) ; une référence avec crochets `f[T]` comme valeur n'est pas admise en 0.5 (limite documentée).
  - **Captures** : lexicales, **par valeur** (copie/figement à la création de la lambda) ; les valeurs capturées de type `Array[T]`/`String` sont retenues (compteur +1, jamais relâché — limite mémoire documentée, comme les temporaires) ; à l'intérieur d'une lambda, un nom capturé est **immuable** : l'affecter est TOM-MUT-001 ; capturer une variable `let mut` est admis (figement de sa valeur au moment de la création). **Aucune forme de capture mutable en 0.5** : DR-13 exige une autorisation explicite par le système de types ; la forme la plus simple et sûre est le refus, ajoutable plus tard sans casser l'existant.
  - **Pureté** : le corps d'une lambda est vérifié comme le corps de la fonction englobante au point de définition ; dans une `pure def`, une lambda ne peut appeler que des fonctions pures ; **appeler une valeur fonction** (paramètre, variable) dans une `pure def` est refusé (TOM-TYPE-013), sauf si la valeur est une lambda littérale ou une fonction nommée pure — la pureté d'une valeur fonction reçue en paramètre n'est pas connue statiquement.
- **Justification** : `fn(...) -> ...` réutilise le mot réservé prévu par les sources historiques et reste cohérent avec `x => ...` (qui évite le conflit `fn` lambda signalé par DR-13) ; l'inférence depuis le type attendu évite d'inventer une inférence générale que TOM n'a pas.

### OD-072 — Traits : forme de détail (DR-02 partie 2, DR-13) · TYPE
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) :
  - **Déclaration** : `[pub] trait Nom:` puis, indentées, des signatures `def nom(params) -> Type` **sans corps ni `:` final** (forme signature) ; `pure def` est admis en signature. Dans une signature, le type du receveur s'écrit `Self` (mot réservé existant, actif dans ce seul contexte) ; `Self` hors signature/implémentation : TOM-NAME-001 (type inconnu).
  - **Implémentation** : `[pub] impl[T, ...] Nom for Type:` puis, indentées, les définitions complètes des méthodes de la signature (mêmes noms, mêmes types après substitution de `Self` et des paramètres de l'impl) ; une méthode manquante ou en trop : **TOM-TYPE-019** ; deux implémentations du même couple (trait, type) : **TOM-NAME-010** ; implémentation orpheline (ni le module du trait, ni celui du type — les types primitifs et `Option`/`Result`/`Array` appartiennent au module racine `std`, donc à la bibliothèque standard) : **TOM-NAME-011**.
  - **Appel** : les méthodes de trait s'appellent comme des **fonctions ordinaires** (`affiche(x, ...)`) — pas de syntaxe de méthode en 0.5 (la question méthodes/fonctions de DR-13 §10 est ainsi tranchée pour les traits : fonctions, cohérent avec le reste de TOM qui n'a pas de méthodes). La résolution est statique et déterministe : par le type du **premier argument** ; si aucun trait applicable ou ambiguïté (deux traits déclarent le même nom de méthode, tous deux implémentés pour ce type) : TOM-TYPE-019.
  - **Bornes génériques** : un paramètre de type peut porter une borne `def f[T: Nom](...)` (les traits arrivent en 0.5, comme l'anticipait « aucune borne en 0.3 (traits en 0.5) ») ; dans le corps, appeler une méthode du trait borne sur une valeur de type `T` est admis ; à la spécialisation, l'implémentation doit exister pour le type concret, sinon TOM-TYPE-019 au point d'appel.
  - **Affichage générique** : le trait `Affichable` de la bibliothèque standard (`std.text`, méthode `affiche(x: Self) -> String`, implémentations pour `Int`, `UInt`, `Float`, `Bool`, `String`) et la fonction générique `vers_chaine[T: Affichable](x: T) -> String` réalisent l'« affichage générique » de la mission. **L'interpolation de chaînes n'est pas introduite** : OD-022 (ratifié) fait de `#{` du texte littéral ; divergence documentée — les traits apportent l'affichage générique, pas l'interpolation.
- **Justification** : l'appel-fonction évite d'inventer une syntaxe de méthode que TOM n'a nulle part ailleurs et garde une seule forme d'appel dans tout le langage ; `Self` donne aux signatures leur type de receveur sans nouveau mot-clé.

### OD-073 — Égalité structurelle : forme de détail (OD-069 n°4) · TYPE
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (décision contrats n°4) : `==` et `!=` sont définis sur `enum`, `struct`, `Array[T]`, `Option[T]`, `Result[T, E]` **si et seulement si** tous leurs composants sont comparables ; comparables : `Int`, `UInt`, `Float` (IEEE-754 : NaN ≠ NaN, −0 = 0), `Bool`, `String`, et récursivement les cinq composites ci-dessus ; **non comparables** : `Unit` (inchangé, TOM-TYPE-006), les types fonction (TOM-TYPE-001), `IoError` et `ParseError` (opaques — un `Result[T, IoError]` n'est donc pas comparable), et un paramètre de type abstrait `T` (TOM-TYPE-001, comme toute opération sur `T`, sauf borne de trait le permettant — aucune borne d'égalité n'est définie en 0.5). Sémantique : `enum` — même variant et charges égales ; `struct` — champs égaux dans l'ordre ; `Array` — même longueur et éléments égaux dans l'ordre ; `Option`/`Result` — même constructeur et charge égale. L'ordre (`<` etc.) reste refusé sur les composites. Dans les clauses de contrats, l'égalité suit les mêmes règles ; le prouveur ne prouve aucune obligation dont la clause contient une égalité composite (statut RUNTIME_CHECKED au mieux).
- **Justification** : la récursion sur les composants est la seule définition qui rende les lois des monades (DR-13 §6) testables sans exception ad hoc, et l'exclusion des opaques évite d'inventer une valeur pour des types qui n'en ont pas.

### OD-074 — `std.text.slice` et l'UTF-8 : repli documenté · STDLIB
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : la sémantique de `slice(s, debut, longueur)` est amendée — les bornes restent des octets ramenés dans la chaîne, mais le résultat ne peut pas contenir les octets d'un caractère UTF-8 coupé : `string_from_bytes` refuse toute suite d'octets invalide et le prélude n'offre aucune primitive pour construire une chaîne d'octets arbitraires, donc un résultat « coupant un caractère » est impossible à produire en 0.5. Le repli implémenté dans `stdlib/text.tom` : reconstruction par `string_from_bytes` ; sur `Err`, reconstruction octet par octet, les octets qui ne forment pas à eux seuls un caractère valide (ceux d'un caractère coupé) étant **omis**. `spec/stdlib-api.toml` est amendé en conséquence.
- **Justification** : produire la chaîne invalide exigerait une primitive runtime nouvelle hors du périmètre 0.5 ; le repli est déterministe, documenté dans `stdlib/text.tom` et couvert par les tests du projet (`tests/projet`).

### OD-075 — Résolution des imports : secours par la racine du projet · NAME
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : le pilote résout un import d'abord **relativement au fichier important**, puis, à défaut, **relativement à la racine du projet** (le répertoire du `tom.toml` pris en compte pour la commande, à défaut celui du fichier d'entrée). L'ordre est fixe et déterministe ; un module trouvé par le secours a le même nom pointé que s'il avait été trouvé relativement.
- **Justification** : sans ce secours, les fichiers de `tests/` d'un projet ne peuvent pas importer les modules de la racine (`import util` depuis `tests/tests_util.tom`), ce que `tomc test` exige ; le secours ne change rien aux programmes qui résolvent déjà relativement.

### OD-076 — Jalon 0.6 : arbitrage de feuille de route et forme des opérations fonctionnelles (DR-13) · TYPE
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) :
  1. **Arbitrage du conflit signalé par DR-13 §8** : le jalon 0.6 livre **les deux** contenus — d'abord les opérations fonctionnelles (DR-13), puis l'IR et le backend LLVM (mission §5, 0.6) — dans cet ordre ; ni les opérations ni l'IR/LLVM ne glissent en 0.7.
  2. **Forme des opérations** : des **fonctions génériques du prélude**, nommées par opération et par type : `map_option`, `flat_map_option`, `filter_option`, `unwrap_or_option` (sur `Option[T]`) ; `map_result`, `flat_map_result`, `map_error_result`, `unwrap_or_result` (sur `Result[T, E]`) ; `map_array`, `flat_map_array`, `filter_array` (sur `Array[T]`). Les noms d'opérations de DR-13 (`map`, `flat_map`, `filter`, `map_error`, `unwrap_or`) sont conservés comme préfixes ; le suffixe de type est l'adaptation que DR-13 §4 prévoyait explicitement (« pourra devenir une fonction `map_option[T, U](o, f)` »). Les arguments de type sont explicites à l'appel (OD-007 : crochets exigés partout), ex. `map_option[Int, String](o, x => to_string(x))`.
  3. **Signatures** (source de vérité : `spec/stdlib-api.toml`, section `[functional_ops_0_6]`) :
     - `map_option[T, U](o: Option[T], f: fn(T) -> U) -> Option[U]`
     - `flat_map_option[T, U](o: Option[T], f: fn(T) -> Option[U]) -> Option[U]`
     - `filter_option[T](o: Option[T], p: fn(T) -> Bool) -> Option[T]`
     - `unwrap_or_option[T](o: Option[T], defaut: T) -> T`
     - `map_result[T, U, E](r: Result[T, E], f: fn(T) -> U) -> Result[U, E]`
     - `flat_map_result[T, U, E](r: Result[T, E], f: fn(T) -> Result[U, E]) -> Result[U, E]`
     - `map_error_result[T, E, F](r: Result[T, E], f: fn(E) -> F) -> Result[T, F]`
     - `unwrap_or_result[T, E](r: Result[T, E], defaut: T) -> T`
     - `map_array[T, U](a: Array[T], f: fn(T) -> U) -> Array[U]`
     - `flat_map_array[T, U](a: Array[T], f: fn(T) -> Array[U]) -> Array[U]`
     - `filter_array[T](a: Array[T], p: fn(T) -> Bool) -> Array[T]`
  4. **Pureté** : les opérations qui prennent une valeur fonction ne sont **pas** pures (elles appellent une valeur reçue, dont la pureté est inconnue — même règle qu'OD-071 et que `std.collections.fold`) ; `unwrap_or_option` et `unwrap_or_result` ne prennent pas de fonction : elles sont pures.
  5. **Lois** (DR-13 §6) : identité gauche, identité droite et associativité de `flat_map` sont vérifiées par des tests de propriétés sur des jeux de valeurs représentatifs pour `Option`, `Result` et `Array`, avec l'égalité structurelle d'OD-073 ; `pure(x)` désigne `Some(x)`, `Ok(x)` ou le singleton `[x]` selon le type.
  6. **Règle d'orphelin** : les opérations sont des fonctions du prélude, donc du module racine `std`, qui possède `Option`, `Result` et `Array` (OD-072) — la règle de DR-13 §5 est respectée sans implémentation de trait.
- **Justification** : TOM n'a ni surcharge ni syntaxe de méthode (OD-072) et un trait ne peut pas exprimer le changement de paramètre de type `T -> U` sans HKT, exclus par DR-13 ; des fonctions du prélude nommées par type sont la seule forme qui respecte simultanément DR-13, OD-007 et OD-072, et elles rendent les opérations disponibles sans import, comme `array_push`.

### OD-077 — TOM-IR : format et émission (DR-09) · BACK
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : DR-09 option B est appliquée ainsi :
  1. **Émission en fin de passe 5** : après le vérificateur de contrats, la passe 5 produit la TOM-IR du programme entier (tous les modules, spécialisations génériques monomorphisées comme le fait le backend C11). L'émission est rattachée à la passe 5 (pas de septième passe ; la table de `docs/audit/COMPILER_PIPELINE.md` est mise à jour : passe 5 « vérification et production de l'IR »).
  2. **Format textuel** : spécifié dans `spec/ir.md` (source de vérité) — blocs de base, valeurs SSA pour les expressions, variables locales mutables par emplacements mémoire (`alloc`/`load`/`store`, aucun nœud phi), instructions typées, positions `@ligne:colonne` sur toute instruction qui peut échouer à l'exécution. Le format est **stable** : même programme, même IR, octet pour octet (ordre déterministe des déclarations et des spécialisations).
  3. **Consommation** : le backend LLVM (OD-078) consomme l'IR. Le backend C11 continue de consommer l'AST typée en 0.6 — divergence assumée et documentée par rapport au texte du jalon 0.6 de la mission (« le backend C11 consomme l'IR ») : la parité exigée est comportementale (test différentiel C11 contre LLVM), pas structurelle ; faire consommer l'IR par le backend C11 reste un objectif de la 1.0. Le prouveur de contrats continue de raisonner sur l'AST ; l'IR porte les contrôles de contrats comme des instructions explicites (`check.contract`), donc aucun contrôle n'est perdu pour le backend LLVM.
  4. **Accès** : `tomc ir <source.tom>` écrit l'IR du programme sur la sortie standard (voir `spec/cli.toml`) ; c'est la surface utilisée par les tests de conformité du format.
- **Justification** : un format textuel stable et inspectable rend l'IR testable par snapshots et donne au backend LLVM une entrée unique, sans coupler les deux backends à l'AST ; les emplacements mémoire pour les variables mutables évitent les nœuds phi et gardent l'abaissement des boucles et des `match` mécanique dans les deux sens.

### OD-078 — Backend LLVM : périmètre et ABI · BACK
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) :
  1. **Activation** : `tomc build <source.tom> --backend llvm` (et `tomc run --backend llvm`) produit un binaire natif ; le backend C11 reste le défaut. Chaîne d'outils : l'émetteur produit du LLVM IR textuel (`.ll`), assemblé et lié par `clang-18` et `llvm-link-18` (LLVM 18.1.3) ; tout échec ou absence de l'outillage est **TOM-BUILD-004**. `--emit-llvm <fichier.ll>` conserve le LLVM IR produit (analogue de `--emit-c`).
  2. **Runtime** : le runtime C existant (`runtime/tom_runtime.h`) est compilé en bitcode par `clang-18 -emit-llvm` et lié au module du programme par `llvm-link-18` ; aucune sémantique n'est réimplémentée côté LLVM pour les fonctions du runtime (arithmétique vérifiée, chaînes, tableaux, E/S, garde de pile TOM-RUN-007 incluse). Les aides générées par programme (égalité profonde, retain/release par type) sont régénérées en LLVM IR à partir des déclarations de types de l'IR, selon les mêmes règles que le backend C11.
  3. **ABI** (sur la plateforme cible, Linux x86-64) : `Int`/`UInt` → `i64`, `Float` → `double`, `Bool`/`Unit` → `i8`, `String`/`Array[T]` → pointeur opaque, `IoError`/`ParseError` → `i32`. Les types composés sont des structures par valeur, champs dans l'ordre de déclaration, alignement naturel : `Option[T]` = `{ i8, T }`, `Result[T, E]` = `{ i8, T, E }` — disposition identique aux `typedef` du runtime pour les instanciations qui traversent la frontière du prélude (`Option[String]`, `Result[…, IoError]`, `Result[…, ParseError]`), ce qui rend l'appel des fonctions du runtime correct. Fermeture = `{ pointeur de fonction, pointeur d'environnement }`.
  4. **Parité** : un corpus de programmes (les `examples/`, le programme multi-modules du 0.5 et des programmes couvrant chaque construction du langage) est compilé par les deux backends ; sorties standard et codes de sortie doivent être identiques. Tout écart est un défaut bloquant, corrigé ou consigné comme limite au périmètre exact dans le rapport de jalon.
- **Justification** : réutiliser le runtime C en bitcode garantit que les deux backends partagent la même sémantique d'exécution (y compris les messages d'erreur et leurs positions) au lieu de la dupliquer ; l'ABI calquée sur les dispositions du runtime est la condition minimale pour appeler le prélude depuis le code LLVM.

### OD-079 — FFI C et Safe/Unsafe : socle 0.6 (DR-08 partie B, mission 0.6) · TYPE
- **Décision** : ✅ DÉCIDÉ 2026-12-09 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) :
  1. **Module non sûr** : un fichier peut commencer par la ligne `unsafe module`, avant tout `import` et toute déclaration ; c'est la seule place admise (ailleurs : **TOM-PARSE-011**). Seul un module déclaré non sûr peut contenir des déclarations `extern` et des blocs `unsafe:`.
  2. **Déclaration externe** : `extern def nom(p: T, ...) -> R` — sans corps ni `:` final (forme signature, comme les traits) ; le symbole C appelé est le nom TOM. Types admis dans une signature `extern` : `Int`, `UInt`, `Float`, `Bool`, `Unit` seulement (types à représentation C directe) ; tout autre type : **TOM-TYPE-023**. Une déclaration `extern` dans un module non déclaré non sûr : **TOM-TYPE-022**. Les fonctions `extern` sont impures.
  3. **Bloc `unsafe:`** : instruction-bloc `unsafe:` suivie d'un bloc indenté. À l'intérieur seulement, l'appel d'une fonction `extern` est admis ; appeler une fonction `extern` hors d'un bloc `unsafe:` : **TOM-TYPE-021**. Un bloc `unsafe:` dans un module non déclaré non sûr : **TOM-TYPE-022**. Un bloc `unsafe:` dans une `pure def` est refusé par la règle de pureté existante (les appels externes sont impurs, TOM-TYPE-013 s'applique au corps du bloc).
  4. **Vérification statique** : les trois contrôles ci-dessus sont faits au typage ; après typage, les blocs `unsafe:` sont transparents (aucune trace dans l'IR ni dans le code produit, hors les appels externes eux-mêmes).
  5. **Liaison** : `tomc build --link <fichier>` (répétable) ajoute des fichiers sources C ou objets à la commande de compilation/édition de liens, pour les deux backends ; sans `--link`, un programme qui appelle un `extern` échoue à l'édition de liens (TOM-BUILD-001 côté C11, TOM-BUILD-004 côté LLVM).
  6. **Périmètre du socle** : la FFI 0.6 ne couvre ni les chaînes ni les types composés en frontière C, ni les callbacks (une fonction TOM passée en C), ni l'accès à des variables C ; ces extensions demanderaient une décision d'ABI dédiée (OD-009, OD-011 restent ouverts sur le détail).
- **Justification** : le socle scalaire couvre le cas d'usage de la mission (appeler une bibliothèque C depuis un module explicitement non sûr) avec une ABI triviale à vérifier sur les deux backends, et les trois diagnostics nouveaux gardent la frontière Safe/Unsafe entièrement statique, comme l'exige DR-08 partie B.

### OD-080 — Auto-hébergement 1.0 : périmètre TOM-SH, chaîne d'amorçage, critère de preuve · BACK
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : le jalon 1.0 livre un compilateur écrit en TOM, **tomc-sh** (`selfhost/`), couvrant les six passes et le backend C11 sur le sous-ensemble **TOM-SH 1.0** défini dans `spec/selfhost.md` §2 (modules relatifs, struct/enum non génériques, Option/Result/Array, match, contrats vérifiés à l'exécution, prélude 0.1+0.3+0.5 ; hors sous-ensemble : génériques utilisateur, traits, lambdas et opérations fonctionnelles, FFI/unsafe, imports `std.*`, backend LLVM — refusés par le nouveau diagnostic **TOM-BUILD-005**).
  1. **Chaîne d'amorçage** : stage0 (bootstrap C11) compile tomc-sh → stage1 ; stage1 compile tomc-sh → stage2 ; stage2 compile tomc-sh → stage3 (`scripts/bootstrap_selfhost.sh`).
  2. **Critère de preuve** : identité octet pour octet des C produits par stage1 et stage2 sur leurs propres sources (point fixe : `stage2.c` ≡ `stage3.c`) et sur tout le corpus `tests/selfhost/`, plus parité comportementale (stdout, stderr, code) des programmes du corpus avec le bootstrap. C'est le critère d'identité des **sorties** stage1/stage2.
  3. **Écart assumé avec la mission §1.2** : l'identité des **binaires** stage1/stage2 n'est pas retenue — stage1.c vient du bootstrap C et stage2.c de tomc-sh, deux émetteurs distincts ; en revanche les binaires stage2 et stage3, issus du même émetteur et du même `cc`, sont identiques dès que le C l'est. Le point fixe du point 2 est la propriété d'auto-hébergement vérifiable ; l'écart et sa justification sont consignés dans `spec/selfhost.md` §6.
  4. **Représentations internes** : AST en `struct Node` à étiquette chaîne et types internés (choix d'implémentation de tomc-sh, sans effet sur le langage) ; état des passes **transmis** de fonction en fonction (la sémantique de valeur de TOM interdit l'état mutable partagé : paramètres immuables, copie à l'écriture).
  5. **Discipline mémoire du backend de tomc-sh** : retenue à chaque stockage, aucune libération ; la sémantique de valeur est préservée (la copie à l'écriture du runtime se déclenche dès le partage), la mémoire des programmes produits n'est pas récupérée — limite documentée, sans différence sémantique observable.
  6. **Contrats** : tomc-sh instrumente `requires`/`ensures` à l'exécution et attribue le statut `RUNTIME_CHECKED` à toute obligation ; le prouveur du bootstrap n'est pas porté et aucun statut `PROVED` n'est émis par tomc-sh.
- **Justification** : un sous-ensemble explicite, spécifié avant le code et refusant proprement ce qu'il ne couvre pas, rend l'auto-hébergement prouvable dès la 1.0 (point fixe mesurable) sans mettre en risque le bootstrap, qui reste le compilateur de référence du langage complet.

### OD-081 — Divergence OD-077 en 1.0 : le backend C11 continue de consommer l'AST · BACK
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : en 1.0, le backend C11 du bootstrap **continue de consommer l'AST typée** ; la divergence OD-077 point 3 **demeure**, et le backend C11 de tomc-sh consomme également l'AST typée. L'IR reste produite en fin de passe 5 et consommée par le seul backend LLVM.
- **Justification** : la parité exigée entre backends est comportementale et elle est prouvée par le différentiel C11/LLVM (25 programmes de parité + 119 programmes RUN identiques en 0.6) ; réécrire l'émetteur C11 du bootstrap (3 400 lignes) pour consommer l'IR n'apporterait aucun gain observable et mettrait en risque la stabilité du compilateur de référence au jalon même où il sert d'amorçage — le coût est certain, le bénéfice nul, le risque maximal.

## Jalon ZÊTA — décisions D-01 à D-12 de l'audit de phase 1

Les douze décisions ci-dessous tranchent les décisions D-01 à D-12 du
rapport d'audit ZÊTA phase 1 (`docs/proposals/ZETA-audit-phase1.md`),
chacune en suivant la recommandation de l'audit. Spécification
formelle résultante : `spec/zeta.md`.

### OD-082 — ZÊTA D-01 : retour des corps de zêtas par `return` · LANG
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : les corps de zêtas se terminent par `return`, comme les fonctions ; le mot `yield` du cahier des charges est écarté et les exemples sont réécrits.
- **Justification** : OD-038 ratifié impose déjà `return` explicite seul dans tout le langage, et `yield` évoquerait à tort des générateurs que TOM n'a pas.

### OD-083 — ZÊTA D-02 : exécution par la fonction-forme `run`, pas de méthodes · LANG
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : TOM n'introduit pas de méthodes ; l'exécution d'une chaîne s'écrit `run(chaine, entrée, nom = valeur...)`, forme spéciale du langage, et les exemples du cahier des charges sont réécrits en fonctions (`byte_len`, `trim_ascii`…).
- **Justification** : TOM n'a aucune méthode et `a.b` n'accède qu'aux champs de struct ; introduire les méthodes serait un chantier de langage distinct, étranger à ZÊTA.

### OD-084 — ZÊTA D-03 : mot-clé `zeta` actif, symbole `ζ` refusé · LEX
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : `zeta` devient un mot-clé actif (avec `context`, `effects` et `chain`, formes du système) ; la notation `ζ` est refusée comme tout caractère non ASCII hors chaînes et commentaires (TOM-LEX-001).
- **Justification** : OD-024 ratifié limite les identifiants à l'ASCII ; la forme portable `zeta nom` suffit et ne crée aucune exception dans le lexer ni dans tomfmt.

### OD-085 — ZÊTA D-04 : `>>` et `>>?`, jetons uniques, précédence 25, associativité gauche · PARSE
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : `>>` et `>>?` sont des jetons uniques du lexer (plus long préfixe, avant `>` et `>=`), à un nouveau niveau de précédence 25 (entre `and` 20 et les comparaisons 30), associatifs à gauche.
- **Justification** : la composition doit lier moins fort que les comparaisons et les appels tout en chaînant de gauche à droite ; le niveau 30 est non associatif et interdirait `a >> b >> c` par contamination (TOM-PARSE-003).

### OD-086 — ZÊTA D-05 : clauses `context` en tête de corps, injection nommée à `run` · LANG
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : la clause `context nom: Type` est une instruction de tête de corps de zêta, alignée sur les clauses de contrats (TOM-PARSE-009 ; forme fautive : TOM-PARSE-012) ; la signature garde son `:` comme `def` ; l'injection se fait par arguments nommés de `run` (`run(c, x, db = v)`), sans littéral à accolades.
- **Justification** : le cahier des charges se contredit sur la forme (§6 contre §11/§12) et TOM délimite ses blocs par l'indentation ; l'uniformité avec les contrats 0.4 donne une seule grammaire de clauses à apprendre, analyser et prouver.

### OD-087 — ZÊTA D-06 : clause `effects` en tête de corps · LANG
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : les effets se déclarent par une clause de tête de corps `effects IO, State` ; sans clause, une zêta est `Pure` ; la vérification se fait par inclusion d'ensembles (spec/zeta.md §7).
- **Justification** : même régime de clauses que les contrats et les contextes (D-05) ; un suffixe de signature créerait un second régime et contredirait l'uniformité retenue.

### OD-088 — ZÊTA D-07 : type Zeta hybride — sorte dédiée au typage, abaissement statique · TYPE/BACK
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : le type d'une chaîne est une sorte de type dédiée (entrée, sortie, signature de contexte internée en forme normale triée, masque d'effets) ; les valeurs Zeta n'ont aucune représentation runtime — chaque `run` s'abaisse statiquement en une fonction auxiliaire d'appels directs, et les descripteurs n'existent que dans les rapports (graphe, trace à la compilation).
- **Justification** : DR-13 interdit les HKT et deux des quatre paramètres du modèle conceptuel ne sont pas des types ; la sorte dédiée rend la composition vérifiable statiquement tout en restant fidèle au principe du cahier des charges « génération de code statique, descriptions éliminées après compilation » et à la facultativité (aucun runtime Zêta obligatoire).

### OD-089 — ZÊTA D-08 : déclaration de chaîne de niveau fichier `chain` · PARSE
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : ZÊTA introduit un `top_decl` dédié, `chain nom = <composition>` (mot-clé actif `chain`, `pub` admis), seul moyen de nommer une composition au niveau fichier ; les `let` restent interdits au niveau fichier (OD-026 inchangé).
- **Justification** : les exemples du cahier des charges nomment leurs chaînes au niveau fichier et Zeta Graph a besoin de chaînes nommées ; une déclaration dédiée donne de meilleurs diagnostics qu'un `let` de niveau fichier à usage restreint.

### OD-090 — ZÊTA D-09 : effets en ensemble fermé déclaratif · TYPE
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : les catégories d'effets forment l'ensemble fermé `Pure, IO, State, Database, Network, Unsafe`, vérifié par inclusion d'ensembles et propagé par union lors des compositions ; `State`, `Database` et `Network`, sans référent dans le langage en v1, sont déclaratives (déclarées et propagées, jamais exigées par un corps).
- **Justification** : le cahier des charges autorise explicitement un système déclaratif borné pour la première implémentation, et un ensemble fermé garde la propagation décidable sans lier ZÊTA à une stdlib de domaine inexistante.

### OD-091 — ZÊTA D-10 : pas de zêtas génériques en v1 · TYPE
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : une déclaration `zeta f[T](...)` est rejetée proprement (TOM-TYPE-028) ; les zêtas génériques sont reportés après retour d'usage.
- **Justification** : la monomorphisation du codegen ne spécialise que les fonctions ; étendre la spécialisation aux chaînes dès la v1 ajouterait un chantier entier pour un besoin non démontré.

### OD-092 — ZÊTA D-11 : trace opt-in à la compilation, stderr, format TOM · OUTIL
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : la trace s'active par `tomc run --zeta-trace` / `tomc build --zeta-trace` ; l'instrumentation n'est émise que dans ce mode (coût nul sinon) ; les lignes vont sur stderr au format `zeta-trace: début|fin <étape> ...` ; aucune valeur du programme n'est tracée.
- **Justification** : une instrumentation toujours compilée contredirait l'objectif « zéro surcharge pour une composition simple » du cahier des charges, et stderr au format des diagnostics existants évite un second format à versionner (le JSON versionné est réservé au graphe).

### OD-093 — ZÊTA D-12 : placement après le 1.0, touche finale · ORG
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : ZÊTA est implémenté après le jalon 1.0, comme touche finale, dans le bootstrap C (compilateur de référence du langage complet) ; le sous-ensemble TOM-SH de tomc-sh ne couvre pas ZÊTA en v1, au même titre que les traits, les lambdas et la FFI.
- **Justification** : instruction de Thomas (« ZÊTA sera la touche finale ») et économie d'implémentation — toute fonctionnalité ajoutée avant l'auto-hébergement aurait dû être écrite deux fois ; la chaîne d'amorçage reste verte sans modification, les sources de tomc-sh n'utilisant pas ZÊTA.

### OD-094 — 1.1.1 : instruction IR `detach` et ordre du chemin d'écriture · IR
- **Décision** : ✅ DÉCIDÉ 2026-12-10 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : le format TOM-IR gagne une instruction `detach %s : Array[T]` (détachement du tableau d'un emplacement, copie à l'écriture), émise par le chemin d'écriture avant chaque projection d'index intermédiaire ; la libération de l'ancienne valeur d'une affectation est émise après l'écriture. Version corrective 1.1.1 (pas de changement de langage source).
- **Justification** : le défaut SYBIL (IR invalide puis corruption de tas sous backend LLVM) naissait dans l'émetteur IR, dont le chemin d'écriture ne reproduisait pas la cascade de détachements du backend C11 (détacher le contenant avant de projeter, libérer l'ancienne valeur après les détachements qui la retiennent) ; l'instruction explicite rend la cascade visible dans le format et vérifiable par snapshots, plutôt que de la noyer dans la sémantique de `get.index`.

### OD-095 — 1.1.2 : convention d'opérateur du graphe zêta (§10.2) · OUTILLAGE
- **Décision** : ✅ DÉCIDÉ 2026-12-11 par Muse, sur délégation de Thomas (autonomie complète accordée le 2026-12-09) : dans le graphe zêta (spec/zeta.md §10.2), l'opérateur porté par une étape d'une chaîne est l'opérateur **sortant** (celui qui la relie à l'étape suivante) ; la dernière étape porte `"op": null`. Aucun changement de langage source ; précision de format d'outillage, dans le périmètre de la 1.1.2 « Consolidation » (audit TOM Laboratory, point 1).
- **Justification** : §10.2 demandait des étapes en objets `{"zeta", "op"}` sans dire si `op` est l'opérateur entrant ou sortant ; la lecture sortante est la plus naturelle (l'opérateur appartient au lien que l'étape ouvre) et rend le `null` terminal sans ambiguïté. La convention est écrite dans §10.2 et verrouillée par le schéma de conformité (`scripts/run_conformance.sh`).

### OD-096 — 1.2 : Proof-Guided Optimization (PGO) — allègement prouvé de l'arithmétique entière · PERF
- **Décision** : ✅ DÉCIDÉ 2026-12-11 par Muse, sur délégation de Thomas (gestion déléguée jusqu'à la 1.5, 2026-12-11 ; feuille de route TOM 1.2 « Performance », arrêtée par Thomas le 2026-12-11). Texte normatif : `spec/pgo.md` ; amendements liés : `spec/contracts.toml` §6 (R2 étendue, règle R4), `spec/ir.md` §4 (formes natives), `spec/cli.toml` (`--no-pgo`).
  1. **Principe.** La passe 5 calcule, pour chaque opération arithmétique entière du corps des fonctions, une *preuve d'absence de débordement* propre à cette opération (analyse d'intervalles saine, `spec/pgo.md`). Quand la preuve existe, les deux backends PEUVENT émettre l'opération native du langage cible (C11 : opérateur C ; LLVM : instruction native) au lieu de l'aide vérifiée du runtime (`tom_add_i64`, etc.). Quand elle n'existe pas — ou quand l'analyse est désactivée — l'émission est **exactement** celle de la 1.1.2. Un doute = émission vérifiée, jamais l'inverse.
  2. **Portée exacte.** `Int` : `+`, `-`, `*`, moins unaire ; `/` et `%` seulement si, en outre, le diviseur est prouvé non nul et le cas `INT64_MIN / -1` (resp. `%`) est prouvé impossible. `UInt` : `+`, `-`, `*` ; `/` et `%` si le diviseur est prouvé non nul. Affectations composées (`+=`, `-=`, `*=`, `/=`, `%=`) : mêmes règles, l'opération portée par le nœud d'affectation. **Exclus** : décalages (leur contrôle TOM-RUN-010 est une garantie distincte), flottants (déjà natifs), toute opération sur un type abstrait `T`.
  3. **Rapport à OD-069.** OD-069 point 2 reste **inchangé pour les contrats** : les contrôles `requires`/`ensures` (TOM-RUN-011) sont émis et exécutés pour toutes les clauses, prouvées ou non — le PGO ne supprime aucun contrôle de contrat. L'évolution ne porte que sur les vérifications *arithmétiques internes* (TOM-RUN-001/002 portées par les aides du runtime) lorsqu'elles sont redondantes avec une preuve formelle portant sur l'opération exacte. Ce n'est pas une suppression silencieuse : c'est une substitution de garantie, documentée, désactivable (point 4) et couverte par un corpus différentiel dédié.
  4. **Désactivable.** `--no-pgo` (`build`, `run`, `ir`) rétablit l'émission intégralement vérifiée de la 1.1.2. Le défaut est : PGO actif. Aucun autre comportement du langage ne dépend de l'option (sémantique, diagnostics, ordre d'évaluation inchangés).
  5. **IR.** Le format TOM-IR gagne les formes natives `iaddn/isubn/imuln/idivn/imodn`, `uaddn/usubn/umuln/udivn/umodn`, `inegn` (`spec/ir.md` §4) : même forme que les formes vérifiées, suffixe `n`. L'émetteur IR ne les produit que pour une opération prouvée (et si le PGO est actif) ; le backend LLVM les abaisse en instructions natives.
  6. **Prouveur de clauses (temps 1).** R2 admet la multiplication par une constante non nulle dans les formes linéaires ; nouvelle règle **R4** (intervalles compositionnels) : une comparaison du fragment peut être décidée par l'intervalle, calculé compositionnellement (`+`, `-`, `*`, `/`, `%`, moins unaire), de ses deux membres à partir des intervalles des variables. Les statuts et la discipline d'OD-069 sont inchangés ; UNKNOWN n'est toujours jamais PROVED.
  7. **Auto-hébergement.** Le PGO est une fonctionnalité du compilateur de référence (bootstrap C). Le sous-ensemble TOM-SH de tomc-sh ne l'implémente pas (précédent OD-093 pour ZÊTA) : la parité d'auto-hébergement est comportementale (corpus exécuté), et le point fixe stage2.c ≡ stage3.c est insensible à l'émission du bootstrap. La sémantique des programmes compilés est identique avec et sans PGO, par construction et par le corpus différentiel.
- **Justification** : la phase 3 NNUE de SYBIL a mesuré le coût des aides vérifiées (une division de contrôle par multiplication ; l'inférence quantifiée entière pas plus rapide que la flottante). La feuille de route 1.2 fait du prouveur une source d'optimisation — « la sûreté exprimée, vérifiée et exploitée par le compilateur » — à condition de ne jamais sacrifier silencieusement une garantie : chaque allègement est prouvé opération par opération, désactivable globalement, et réfutable par le corpus différentiel PGO et le protocole de mutation du prouveur.


### OD-097 — 1.3 : FFI complète — ABI versionnée, Byte, opaques, extern struct, modes de propriété, callbacks, exports · TYPE/FFI
- **Décision** : ✅ DÉCIDÉ 2026-12-11 par Muse, sur délégation de Thomas (gestion déléguée jusqu'à la 1.5, 2026-12-11 ; feuille de route TOM 1.3 « FFI », arrêtée par Thomas le 2026-12-11). Texte normatif : `spec/ffi.md` (règles FFI-A-01 à FFI-K-02). OD-097 étend le socle OD-079 (0.6) sans le contredire ; seul le résumé de TOM-TYPE-023 est mis à jour (point 3 et spec/ffi.md FFI-C-02).
  1. **ABI FFI versionnée = version 1.** (a) L'en-tête C généré pour les exports porte `#define TOM_FFI_ABI_VERSION 1` et une garde contre l'inclusion mixte de versions majeures différentes ; (b) le runtime expose `int64_t tom_ffi_abi_version(void)` ; (c) les règles de prototypes dérivés (point 4) font partie de l'ABI : tout changement incompatible incrémente la version majeure. La « négociation » = le code C hôte vérifie la version en début d'exécution (patron d'exemple dans spec/ffi.md §2, FFI-B-05). Plateforme de référence de l'ABI v1 : Linux x86-64 (System V) ; les autres plateformes sont hors garantie documentée.
  2. **Nouveau type scalaire `Byte`** (infrastructure FFI) : entier non signé 8 bits. Opérations : égalité et comparaisons seulement (pas d'arithmétique) ; aucun littéral propre — les valeurs viennent des conversions du prélude `int_to_byte(Int) -> Byte` (vérifiée : hors [0, 255] ⇒ nouvel échec runtime **TOM-RUN-012**) et `byte_to_int(Byte) -> Int`, des lectures de tableaux/champs et des appels extern. Admis partout où un scalaire l'est (variables, champs de struct TOM, `Array[Byte]` à éléments d'un octet). Correspondance C : `uint8_t` ; LLVM : `i8`. Hors sous-ensemble TOM-SH (tomc-sh le refuse comme la FFI, précédent OD-093/OD-096).
  3. **Types opaques** : déclaration `extern type Nom` dans un module unsafe. Valeur = pointeur C opaque. Représentation générée C11 : `typedef struct tom_opaque_Nom *Nom` (sûreté de typage du C produit ; au niveau ABI c'est un pointeur). Admis : paramètres et retours extern, variables, champs de struct TOM (sans gestion de durée de vie par TOM), `Option[Nom]` en signature extern (NULL ↔ None dans les deux sens). Seule opération TOM : égalité `==`/`!=` (comparaison de pointeurs) et passage en argument. Création uniquement via extern (retour ou paramètre `out`). Toute autre déclaration `extern type` hors module unsafe : **TOM-TYPE-022** (existant, étendu).
  4. **Structures extern** : `extern struct Nom:` suivi de champs indentés `nom: Type` où Type ∈ {Int, UInt, Float, Bool, Byte, type opaque, extern struct (imbrication par valeur)}. Champs de type fonction, tableaux et chaînes interdits comme champs (**TOM-TYPE-030**, nouveau). Représentation TOM : boîte sur le tas (en-tête à compteur de références géré par le runtime, aides publiques `tom_ffi_alloc`/`tom_ffi_free` déclarées dans l'en-tête généré) ; la copie d'une variable extern struct PARTAGE le stockage (sémantique de référence, écart documenté, confiné au monde unsafe). Construction positionnelle comme les struct TOM : `Nom()` (boîte zéro) ou `Nom(v1, ..., vn)` (tous les champs, dans l'ordre) — aucun littéral à accolades, TOM n'en a aucun (forme arrêtée à la revue de spécification du 2026-12-11). Accès aux champs (lecture/écriture) uniquement dans un bloc `unsafe:` (**TOM-TYPE-021**, étendu). Dans une signature extern, un extern struct passe PAR POINTEUR (la fonction C reçoit `Nom*`) ; retour par valeur interdit (utiliser `out`). Layout : règles C de la plateforme ; le backend C11 déclare la même struct en C ; le backend LLVM déclare un type struct miroir et s'appuie sur le layout de la cible ; champs de bits et packed exclus.
  5. **Prototypes dérivés (règle d'ABI centrale)** : la signature C d'une déclaration extern/export se déduit mécaniquement — Int→int64_t, UInt→uint64_t, Float→double, Bool→bool, Byte→uint8_t, Unit→void ; paramètre `Array[T]` (T ∈ {Int, UInt, Float, Bool, Byte}) → DEUX paramètres C `T *ptr, int64_t len` (données contiguës, sans copie), `const` selon le mode (point 6), retour Array interdit ; paramètre `String` → `const char *ptr, int64_t len` (octets ; le runtime garantit un NUL après le dernier octet ; NULs internes possibles ⇒ C doit utiliser len) ; type `CString` (nouveau type FFI) → `const char *` unique, terminé par NUL, emprunté, retour admis (ex. zlibVersion), conversions du prélude `cstr_to_string(CString) -> String` (copie jusqu'au NUL) et `str_as_cstr(String) -> CString` (pointeur emprunté, valide tant que la chaîne vit), fonctions FFI appelables uniquement dans un bloc `unsafe:` (même régime que les appels extern, TOM-TYPE-021) ; paramètre C `int` (32 bits) : TOM n'a pas de type 32 bits — on déclare `Int` côté TOM, la valeur transite dans le registre 64 bits dont l'appelé lit la partie basse (convention documentée de l'ABI v1, Linux x86-64) ; retour `String` interdit, retour extern struct par valeur interdit, retour Array interdit.
  6. **Modes de propriété (niveau B)** : préfixe de paramètre dans les déclarations extern/export seulement : (défaut) emprunt lecture — pour Array/String le pointeur C est `const`, durée = l'appel, aucune copie, adresse stable garantie (pas de GC déplaçant) ; `mut` : emprunt mutable durée d'appel (pointeur non const) ; `owned` : transfert de propriété à C — admis sur types opaques (annotation sans effet de code, la durée de vie était déjà à la charge du programmeur) et extern struct (le code produit ne relâche pas la boîte après l'appel ; C la libère via tom_ffi_free ou la rend à TOM) ; INTERDIT sur Array et String (leur tampon vit dans l'allocation TOM à en-tête, non libérable par C) ; `out` : paramètre écrit par C — admis sur scalaires (C reçoit `T*`), opaques (C reçoit `T**`, patron sqlite3_open), extern struct (boîte fraîche allouée avant l'appel). À l'appel, l'argument d'un paramètre `out` doit être le nom d'une variable locale `let mut` (vérifié par le typechecker, **TOM-TYPE-032**). Pinning : la validité des pointeurs prêtés est bornée à la durée de l'appel ; muter un tableau prêté depuis un callback pendant l'appel, ou conserver un pointeur prêté après le retour, est une obligation du programmeur documentée, jamais une garantie de TOM. Matrice mode × type vérifiée statiquement (**TOM-TYPE-031** pour un mode incompatible).
  7. **Callbacks (niveau C)** : un paramètre extern de type `fn(P, ...) -> R` (P, R ∈ scalaires, Byte, opaques) est un pointeur de fonction C. À l'appel, l'argument doit être le nom d'une `def` de niveau fichier de signature correspondante, ou une lambda SANS capture ; une lambda avec captures est refusée (**TOM-TYPE-033**). Règles documentées : le callback peut être invoqué pendant l'appel qui l'enregistre ou plus tard tant que le programme TOM vit ; jamais après la fin de main ; le runtime TOM n'est pas sûr face à des rappels depuis des fils d'exécution étrangers sans synchronisation externe (compteurs de références non atomiques) — obligation du programmeur ; une erreur runtime TOM levée dans un callback appelé depuis C arrête le processus (pas de traversée de frontière par les erreurs TOM).
  8. **Export (niveau C)** : `export def nom(...)` — une def TOM dont la signature suit les mêmes règles FFI (prototypes dérivés, modes admis) ; le programme produit expose le symbole C de nom exact `nom`. Admis uniquement dans le module principal du programme construit (**TOM-TYPE-034** sinon, ou si la signature d'export est non conforme). Nouvelles options CLI : `tomc build --header <chemin>` (écrit l'en-tête C des exports : prototypes dérivés, garde et macro TOM_FFI_ABI_VERSION, déclarations des aides tom_ffi_*) et `tomc build --shared` (produit une bibliothèque partagée sans main, runtime inclus, exports visibles ; deux backends). L'en-tête est aussi le support de la négociation de version (point 1).
  9. **Diagnostics alloués** : TOM-RUN-012, TOM-TYPE-030 (type non admis dans les contextes FFI autres que la signature extern : champs extern struct, signatures de callback — TOM-TYPE-023 reste émis pour les signatures extern, résumé mis à jour avec la liste 1.3, voir spec/ffi.md FFI-C-02), TOM-TYPE-031, TOM-TYPE-032, TOM-TYPE-033, TOM-TYPE-034, TOM-PARSE-013 (formes syntaxiques fautives des nouvelles déclarations). Enregistrés dans `spec/diagnostics.toml`.
- **Justification** : le socle 0.6 (OD-079) ne laissait passer que des scalaires, ce qui excluait les usages réels visés par la feuille de route — bibliothèques C à handles (sqlite), tampons binaires, tables de finales Syzygy via Fathom, et plus tard le pont Rust de TOM UI. La 1.3 rend la frontière expressive (opaques, structures, tableaux, chaînes) tout en gardant son confinement : module et blocs unsafe inchangés, propriété déclarée et vérifiée statiquement par les modes, ABI versionnée dès le premier élargissement pour que le code C hôte puisse refuser une version incompatible au lieu de la subir. Les obligations que le compilateur ne peut pas vérifier sont écrites comme telles (spec/ffi.md §8.3), jamais présentées comme des garanties.

### OD-098 — 1.4 : bibliothèque standard — std.json (représentation JsonValue, nombres, erreurs positionnées), std.path (POSIX lexical), std.fs et primitives du prélude · STDLIB
- **Décision** : ✅ DÉCIDÉ 2026-12-12 par Muse, sur délégation de Thomas (gestion déléguée jusqu'à la 1.5, 2026-12-11 ; feuille de route TOM 1.4 « Bibliothèque standard », arrêtée par Thomas le 2026-12-11). Texte normatif : `spec/stdlib-api.toml`, sections `[prelude_1_4]` et `[stdlib_1_4]`. Aucun nouveau code de diagnostic : les erreurs JSON sont des valeurs (`JsonError`), les erreurs de fichiers restent des valeurs `IoError`.
  1. **Représentation des objets JSON : liste ordonnée de paires.** `std.json` déclare :
     ```
     pub enum JsonValue:
         Null
         Boolean(Bool)
         Integer(Int)
         Floating(Float)
         Text(String)
         List(Array[JsonValue])
         Object(Array[JsonEntry])
     pub struct JsonEntry:
         key: String
         value: JsonValue
     ```
     Un objet est un `Array[JsonEntry]` : l'ordre d'insertion du texte source est préservé, les clés dupliquées sont conservées (le texte les porte), et `stringify` réémet les paires dans l'ordre. La recherche (`get`, `has`) rend la **première** occurrence de la clé (documenté). L'alternative « structure associative » est écartée pour deux raisons : le type `Map[K, V]` du langage n'a volontairement aucune opération d'accès ni d'insertion (omissions justifiées d'OD-005, modèle d'alias), donc aucun module TOM ne peut s'en servir ; et une table associative ne préserverait ni l'ordre ni les doublons, ce qui casserait l'aller-retour fidèle. Coût assumé et documenté : recherche linéaire en la taille de l'objet.
  2. **Nombres JSON : deux variants, pas de perte silencieuse.** Un littéral JSON de forme entière (ni fraction ni exposant) qui tient dans `Int` devient `Integer(Int)` ; un littéral de forme entière hors plage de `Int` devient `Floating(Float)` par conversion (approximation documentée, jamais d'échec) ; un littéral avec fraction ou exposant devient `Floating(Float)` ; un littéral dont la magnitude dépasse `Float` (débordement vers l'infini à la conversion) est une **erreur de parse**. `stringify` émet `Integer` en décimal exact et `Floating` par `float_to_string` (plus courte représentation qui se relit à l'identique) ; un `Floating` non fini (NaN, ±infini — constructible à la main, jamais produit par `parse`) est émis `null`, comme JavaScript, JSON n'ayant aucun littéral pour ces valeurs (documenté). Propriété d'aller-retour exigée et testée : pour toute valeur `v` produite par `parse`, `parse(stringify(v)) == v` (égalité structurelle), et `stringify(parse(stringify(parse(x)))) == stringify(parse(x))` sur le corpus.
  3. **Erreurs de parse positionnées, en valeur.** `parse(texte: String) -> Result[JsonValue, JsonError]` où `pub struct JsonError: offset: Int, message: String` — `offset` est l'indice d'octet (base 0) dans le texte source où l'erreur est détectée, `message` un texte français stable par catégorie d'erreur. Le type opaque `ParseError` du prélude est écarté : il ne porte ni position ni message, et la feuille de route exige des « diagnostics précis ». Aucune entrée malformée ne provoque ni crash ni erreur d'exécution TOM : tout échec est un `Err(JsonError)`.
  4. **Grammaire JSON stricte (RFC 8259) et profondeur bornée.** Espaces admis : espace, tabulation, LF, CR. Chaînes : caractères de contrôle < 0x20 non échappés interdits ; échappements `\" \\ \/ \b \f \n \r \t \uXXXX` ; les paires de surrégats sont combinées en un point de code ; un surrégat isolé est une erreur (une `String` TOM est de l'UTF-8 valide, il n'y a rien pour le représenter). Nombres : grammaire JSON (pas de zéro initial superflu, pas de `+`, fraction et exposant exigent au moins un chiffre). Tout contenu après la valeur de tête est une erreur ; l'entrée vide est une erreur. Profondeur d'imbrication (tableaux et objets) bornée à **128** niveaux ; au-delà : `Err(JsonError)` (constante documentée, protège la pile du parseur récursif).
  5. **Accesseurs.** `get(v, cle) -> Option[JsonValue]` (objet seulement, première occurrence ; `None` sinon ou si absent), `has(v, cle) -> Bool`, `as_int` (`Integer` : toujours ; `Floating` : `Some` si et seulement si la valeur est exactement entière et dans la plage de `Int`, sinon `None`), `as_float` (`Integer` converti, `Floating` tel quel, sinon `None`), `as_string` (`Text` seulement), `as_bool` (`Boolean` seulement). `pretty(v) -> String` : indentation de deux espaces, clés dans l'ordre de la représentation, conteneurs vides émis `[]` / `{}` sans retour à la ligne intérieur ; le format exact est figé par les exemples de la spécification.
  6. **std.path : POSIX purement lexical, séparé de std.fs.** Fonctions pures sur les chaînes, aucun accès au système de fichiers : `join`, `normalize` (résolution lexicale de `.` et `..`, sans toucher le disque), `filename`, `dirname`, `extension`, `stem`. Séparateur `/` ; sémantique POSIX documentée par tables d'exemples dans la spécification. La feuille de route mentionnait des tests de chemins Windows : **écart assumé** — la plateforme de référence de TOM est Linux (cf. ABI 1.3) et aucune sémantique Windows n'a jamais été testée sur cette machine ; `\` est un caractère ordinaire, `C:\x` un nom relatif ordinaire. Promettre une sémantique Windows non testée contredirait la règle d'honnêteté du projet ; le sujet est reporté, pas tranché.
  7. **std.fs : couche TOM au-dessus de six primitives du prélude.** Nouvelles primitives (section `[prelude_1_4]`, toutes impures, couche runtime minimale en C comme en 0.5) : `path_exists(String) -> Bool`, `path_is_dir(String) -> Bool`, `list_dir(String) -> Result[Array[String], IoError]`, `create_dir(String) -> Result[Unit, IoError]`, `remove_file(String) -> Result[Unit, IoError]`, `remove_dir(String) -> Result[Unit, IoError]`. Délimitation : le runtime C ne connaît que ces appels POSIX élémentaires (stat, opendir/readdir, mkdir, unlink, rmdir) ; tout le reste (module `std.fs`, conventions, composition) est du TOM. `std.fs` expose `exists`, `is_dir`, `read_text`, `write_text`, `read_bytes`, `write_bytes` (mêmes sémantiques que `std.io`, qui reste inchangé pour compatibilité), `list_dir`, `create_dir`, `remove_file`, `remove_dir`. Choix figés : `list_dir` rend les **noms seuls** (sans préfixe de chemin), `.` et `..` exclus, **triés par ordre d'octets** (déterminisme identique sur les deux backends) ; `create_dir` crée **un seul niveau** (Err si la cible existe ou si le parent manque — pas de création récursive en 1.4, limite documentée) ; `remove_dir` ne supprime qu'un répertoire vide ; `exists`/`is_dir` rendent `false` sur toute erreur de stat (absence ou accès refusé indistinguables, documenté). Aucune fonction ne crashe sur fichier absent : les échecs sont des `Err(IoError)`.
  8. **Auto-hébergement (TOM-SH).** Les modules `std.json`, `std.path`, `std.fs` n'entrent **pas** dans le sous-ensemble TOM-SH : tomc-sh refuse déjà tout `import std.*` (TOM-BUILD-005), comme pour `std.text`, `std.collections`, `std.io`, `std.time` — inchangé. En revanche les six primitives du prélude du point 7 **entrent** dans TOM-SH (identifiants 43 à 48 de la numérotation propre à tomc-sh), au précédent de 0.5 : `read_file` et consorts y sont, et ces primitives sont des fonctions ordinaires impures du prélude, sans rapport avec les exclusions documentées de TOM-SH (FFI, ZÊTA, PGO, traits). Le point fixe stage2.c ≡ stage3.c doit être maintenu.
  9. **Amendement du 2026-12-12 (collision de noms std.fs).** Constat d'implémentation, vérifié empiriquement sur les deux backends : une fonction de module masque la fonction du prélude de même nom dans tout le module (avertissement TOM-NAME-003) ; une enveloppe `std.fs` nommée comme sa primitive (`list_dir`, `create_dir`, `remove_file`, `remove_dir`) s'appelle donc elle-même — récursion infinie, TOM-RUN-007 — et TOM n'offre aucune syntaxe de qualification du prélude pour y échapper. Plutôt qu'une règle spéciale du resolver (changement de langage à risque de régression, cas particulier à apprendre), la 1.4 suit le précédent de 0.5 (`std.io` : `read_text` enveloppe `read_file_text`, noms distincts) : les quatre enveloppes sont renommées — `read_dir` (primitive `list_dir`), `make_dir` (primitive `create_dir`), `delete_file` (primitive `remove_file`), `delete_dir` (primitive `remove_dir`). Les noms des primitives du point 7 sont inchangés ; `spec/stdlib-api.toml [stdlib_1_4]` est amendé en conséquence. Les noms de module retenus forment un jeu cohérent (read/make/delete) et restent ceux que le livre documentera.
- **Justification** : la feuille de route 1.4 demandait que la représentation des objets JSON soit définie **avant** implémentation : la liste ordonnée de paires est la seule représentation constructible avec les types actuels du langage (l'omission délibérée des accès `Map` en OD-005 laissait le champ libre, à condition de l'assumer), et c'est aussi la plus fidèle au texte source. La distinction Integer/Floating applique au format JSON l'identité du langage — la sûreté exprimée plutôt que subie : un identifiant de 64 bits lu en `Float` perdrait silencieusement sa précision au-delà de 2^53. Les erreurs en valeur positionnées suivent le modèle d'erreur du langage (DR-11 : Result, pas d'exceptions) tout en donnant le diagnostic précis exigé. Pour std.path/std.fs, la séparation pur/impur suit la ligne déjà tracée en 0.5 entre primitives runtime minimales et modules TOM, et la pureté vérifiée de TOM rend la frontière contrôlable par le typechecker (TOM-TYPE-013) plutôt que par convention.

### OD-099 — 1.5 : couche TOM Optimizer — architecture IR → Optimizer → backends, pliage de constantes gardé, élimination de code mort à liste blanche, option --no-opt · PERF/IR
- **Décision** : ✅ DÉCIDÉ 2026-12-12 par Muse, sur délégation de Thomas (gestion déléguée jusqu'à la 1.5, 2026-12-11 ; feuille de route TOM 1.5 « Écosystème », arrêtée par Thomas le 2026-12-11 ; règle permanente : aucune optimisation ne sacrifie silencieusement une garantie). Texte normatif : `spec/optimizer.md` (règles OPT-F-01 à OPT-F-06, OPT-D-01 à OPT-D-04, OPT-C-01/02).
  1. **Forme du document.** L'architecture est spécifiée dans un fichier dédié, `spec/optimizer.md`, et non comme section de `spec/ir.md` : `spec/ir.md` reste la source de vérité du **format** de l'IR (ce que les instructions signifient), tandis que l'Optimizer est un ensemble de **transformations** du format, au même titre que le PGO a son propre `spec/pgo.md`. `spec/ir.md` reçoit un renvoi vers `spec/optimizer.md`.
  2. **Architecture.** La couche TOM Optimizer est l'ensemble des transformations et analyses qui opèrent sur la TOM-IR ou l'alimentent une seule fois, en fin de passe 5, en amont des backends : émetteur IR → Optimizer → backend LLVM et sérialisation `tomc ir`. Le backend C11 continue de consommer l'AST typée (OD-077 point 3 inchangé) ; la parité est comportementale et vérifiée par le corpus différentiel. Aucune passe nouvelle : l'Optimizer est rattaché à la passe 5, comme le PGO.
  3. **Le PGO (1.2) est situé, pas modifié.** L'analyse d'intervalles et l'émission des formes natives (OD-096) sont la première analyse de la couche. Ni son comportement, ni ses règles, ni `--no-pgo` ne changent ; l'Optimizer opère après l'émission et traite les formes `n` comme non fautives par construction.
  4. **Pliage de constantes (OPT-F).** Deux opérandes `const` ⇒ instruction remplacée par la constante résultat (`cmp`/`eq`/`not` compris ; `cbr` sur condition constante ⇒ `br`). Pour l'arithmétique entière **vérifiée**, pliage seulement si l'opération ne peut pas échouer, jugé en arithmétique élargie exacte (débordement, diviseur nul, `INT64_MIN / -1`, négation de `INT64_MIN` exclus) ; sinon instruction intacte et erreur TOM-RUN-001/002 levée à l'exécution comme avant. Formes natives et flottants (IEEE-754, `fdiv` par zéro ⇒ inf/NaN) : pliage libre ; la constante Float pliée est réémise en `%a`, format de l'IR, qui se relit à l'identique.
  5. **Élimination de code mort (OPT-D).** (a) Blocs inaccessibles depuis `entry` après pliage des branchements : supprimés (sûrs par construction, pièges compris). (b) Instructions à résultat inutilisé : suppression uniquement pour la liste blanche sans effet de bord et non fautive — `const`, `load`, arithmétique native, arithmétique flottante, `cmp`/`eq`/`not`, `get.tag`/`get.field`. Exclus, avec raisons dans `spec/optimizer.md` §3 : arithmétique vérifiée (TOM-RUN-001/002), `get.index` (TOM-RUN-008), appels, `retain`/`release`, `make.*`, `store`/`set.*`/`detach`, `check.contract` (OD-069), `alloc`. Aucune élimination de `store` mort.
  6. **Désactivation (OPT-C).** `--no-opt` sur `build`, `run`, `ir` (défaut : Optimizer actif) rend l'IR strictement identique à celle de la 1.4.0, à PGO égal ; refusée (code 2) avec les autres commandes ; combinaison libre avec `--no-pgo`. Documentée dans `spec/cli.toml`.
  7. **Auto-hébergement.** tomc-sh n'implémente pas l'Optimizer (précédents OD-093 et OD-096 point 7) : parité comportementale, point fixe stage2.c ≡ stage3.c insensible ; consigné dans `spec/selfhost.md` §6.
  8. **Validation.** Corpus différentiel dédié `tests/optimizer/` + `scripts/run_optimizer_tests.sh` (C11, LLVM optimisé, LLVM `--no-opt`, et LLVM `--no-opt --no-pgo` pour les cas PGO) : sorties, codes de sortie et codes d'erreur identiques, sortie épinglée ; motifs d'IR épinglés par cas. Harnais branché dans `make test` et section 8 de `scripts/run_conformance.sh`. Critère de sortie de la feuille de route : résultats différentiels identiques.
- **Justification** : la feuille de route 1.5 demande une couche d'optimisation intermédiaire mature pour ne pas réimplémenter chaque optimisation deux fois, sans réécrire TOM-IR. Le pliage gardé et la liste blanche DCE appliquent la règle permanente de Thomas : le gain (constantes pliées, code mort retiré, une seule fois pour les consommateurs de l'IR) n'est pris que là où la sûreté est démontrable localement — arithmétique élargie pour les pièges, non-fautivité par construction pour les formes natives, inaccessibilité pour les blocs. Tout le reste — appels, mémoire, contrats, comptage de références — est laissé intact, et `--no-opt` offre le retour exact à l'IR de la 1.4.0.

### OD-100 — 1.5 : extensions de la bibliothèque standard — std.math (nouveau), std.time (horloge murale et formatage), std.encoding (nouveau), mise au niveau de std.collections ; reports de std.regex, std.process et std.env · STDLIB
- **Décision** : ✅ DÉCIDÉ 2026-12-12 par Muse, sur délégation de Thomas (gestion déléguée jusqu'à la 1.5, 2026-12-11 ; feuille de route TOM 1.5 « Écosystème », arrêtée par Thomas le 2026-12-11). Texte normatif : `spec/stdlib-api.toml`, sections `[prelude_1_5]` et `[stdlib_1_5]`. Aucun nouveau code de diagnostic : les échecs prévisibles des nouveaux modules sont des valeurs (`Option`), comme les erreurs de `std.json` en 1.4.
  1. **Primitives mathématiques [prelude_1_5] plutôt que dérivations en TOM pur, quand la dérivation perdrait en précision ou en domaine.** Nouvelles primitives du prélude, pures, sémantique IEEE-754/libm de la plateforme (même régime que `sqrt`/`sin`/`cos`/`log`/`pow` de [prelude_0_1]) : `exp`, `tan`, `asin`, `acos`, `atan` (un argument), `atan2`, `hypot` (deux arguments), `floor`, `ceil`, `trunc`, `round` (un argument, `Float -> Float`). Justification par fonction : `exp(x)` dérivé en `pow(e, x)` hérite de l'erreur d'arrondi de la constante `e` et de `pow` (perte mesurable, domaine dégradé pour les grandes valeurs) ; `tan` dérivé en `sin/cos` perd en précision près des pôles ; `asin`/`acos`/`atan`/`atan2` n'ont pas de dérivation élémentaire défendable ; `floor`/`ceil`/`trunc`/`round` ne se dérivent pas proprement (la conversion `float_to_int` lève TOM-RUN-009 hors plage de `Int` et sur NaN, alors que la sémantique IEEE exige un résultat pour tout `Float`, infinis et NaN compris) ; `hypot` en `sqrt(x*x + y*y)` déborde pour de grandes valeurs finies là où libm rend un résultat fini. En revanche `log10` et `log2` SONT dérivés en TOM pur dans `std.math` (`log(x)/log(10.0)`, `log(x)/log(2.0)`) : `log` libm est correctement arrondi sur la plateforme de référence et la division est l'opération IEEE exacte au plus proche — perte bornée et documentée au catalogue.
  2. **Primitive d'horloge temps réel [prelude_1_5].** `realtime_ns() -> Int`, impure (DR-01) : nanosecondes depuis l'époque Unix (1970-01-01T00:00:00Z), `CLOCK_REALTIME` — au précédent exact de `monotonic_ns` (0.5, `CLOCK_MONOTONIC`). C'est la seule primitive impure du volet.
  3. **Auto-hébergement (TOM-SH).** Les douze primitives des points 1 et 2 **entrent** dans TOM-SH (identifiants 49 à 60 de la numérotation propre à tomc-sh), au précédent de 1.4 (identifiants 43 à 48 pour [prelude_1_4], OD-098 point 8) : ce sont des fonctions ordinaires du prélude, sans rapport avec les exclusions documentées de TOM-SH (FFI, ZÊTA, PGO, Optimizer). Le point fixe stage2.c ≡ stage3.c doit être maintenu. Les modules `std.math`, `std.encoding` et les ajouts de `std.time` restent, eux, hors TOM-SH : tomc-sh refuse tout `import std.*` (TOM-BUILD-005), inchangé.
  4. **std.math (nouveau module, fonctions pures).** Constantes rendues par des fonctions — TOM n'a pas de constantes de module — : `pi()`, `e()`, `tau()` (valeurs `Float` les plus proches des constantes mathématiques). Fonctions dérivées en TOM pur au-dessus du socle : `log10`, `log2`, `abs_float`, `min_float`, `max_float` (NaN propagé : si un opérande est NaN, le résultat est NaN — choix documenté, distinct du `min` entier), `clamp` (défini comme `min_float(max_float(x, lo), hi)` ; si `lo > hi`, le résultat est `hi`, documenté), `to_radians`, `to_degrees`, `is_nan` (`x != x`, IEEE-754), `is_inf` (comparaison aux infinis obtenus par `pow(10.0, 400.0)`, débordement IEEE vers ±infini), `is_finite`. Côté entiers : `gcd` (Euclide sur les valeurs absolues ; `gcd(0, 0) = 0` ; résultat toujours ≥ 0 ; `abs(INT_MIN)` lève TOM-RUN-001, comportement hérité et documenté) et `lcm` (`lcm(0, b) = lcm(a, 0) = 0` ; sinon `abs(a)/gcd(a,b)*abs(b)`, division AVANT multiplication pour reculer le débordement ; un résultat hors plage de `Int` lève TOM-RUN-001 — arithmétique vérifiée de TOM, jamais de débordement silencieux). Les fonctions libm du point 1 sont utilisées via le prélude, NON ré-enveloppées sous le même nom dans le module : une fonction de module masque la fonction du prélude de même nom (TOM-NAME-003) et s'appellerait elle-même — précédent OD-098 point 9. Le catalogue documente donc `exp`, `tan`, etc. comme fonctions du prélude [prelude_1_5], et `std.math` ne définit que ce qui n'existe pas déjà.
  5. **std.time (extension, API 0.5 inchangée).** Nouveau type `pub struct WallTime (ns: Int)` — distinct de `Instant` (horloge monotone) pour que les deux familles d'instants ne se mélangent pas par accident dans `between`. Fonctions : `wall_now() -> WallTime` (impure, enveloppe de `realtime_ns`), `wall_ns(WallTime) -> Int`, `to_civil(WallTime) -> Civil`, `from_civil(Civil) -> WallTime`, `format_iso(WallTime) -> String`, `format_duration(Duration) -> String`. Nouveau type `pub struct Civil (year: Int, month: Int, day: Int, hour: Int, minute: Int, second: Int, ns: Int)` : date/heure civile **UTC seulement** — les fuseaux horaires sont HORS périmètre, dits explicitement au catalogue. La conversion jours ↔ (année, mois, jour) est implémentée en TOM pur (algorithme civil de H. Hinnant, divisions plancher explicites) et admet les dates avant l'époque (ns négatifs) ; `from_civil` suppose une date valide (aucune validation : un mois hors [1, 12] produit un résultat arithmétique sans signification, documenté). Formats figés au catalogue par des exemples : ISO 8601 `AAAA-MM-JJTHH:MM:SSZ` (année complétée à 4 chiffres sur [0, 9999], en décimal simple sinon ; pas de fraction de seconde) et durée lisible (`0s`, `5s`, `2m 5s`, `1h 2m 3s`, `2d 1h 0m 0s`, signe `-` en tête, millisecondes tronquées en `.mmm` quand le reste sous la seconde est non nul).
  6. **std.encoding (nouveau module, fonctions pures, TOM pur).** Représentation des octets : `Array[UInt]`, la représentation déjà utilisée par `string_bytes`/`read_file` (chaque élément est pris modulo 256 à l'encodage, précédent `write_file` ; le décodage ne produit que des valeurs dans [0, 255]). Une `String` TOM est de l'UTF-8 valide : elle ne peut pas porter des octets arbitraires, d'où le choix du tableau pour le cœur, avec des enveloppes `*_string` qui passent par `string_bytes`/`string_from_bytes`. Fonctions : `hex_encode`, `hex_decode`, `base64_encode` (RFC 4648, alphabet standard, avec padding), `base64_decode`, et les quatre enveloppes `hex_encode_string`, `hex_decode_string`, `base64_encode_string`, `base64_decode_string`. Erreurs en valeur, au précédent de `std.json` : tout décodage invalide rend `None` (longueur impaire ou caractère hors alphabet en hexadécimal ; caractère hors alphabet, longueur ou padding incorrect en base64 ; octets décodés non UTF-8 pour les enveloppes `*_string`) — jamais de crash, jamais d'erreur d'exécution TOM. Hexadécimal émis en minuscules ; décodage acceptant majuscules et minuscules.
  7. **std.collections : mise au niveau par le corpus, sans changement d'API.** Le module 0.5 n'était couvert par AUCUN cas de `tests/stdlib` (constat déjà consigné dans l'en-tête de `scripts/run_conformance.sh`). Le volet ajoute le corpus `tests/stdlib/collections` au même niveau que les modules 1.4 (chaque fonction, cas limites : tableau vide, singleton, bornes de `slice_array`). Si l'audit révèle un défaut, il est corrigé avec un cas de régression ; sinon le module est consigné sain dans le rapport du volet.
  8. **std.regex : REPORT.** Aucune primitive ni aucun moteur d'expressions régulières n'existe dans TOM ; en écrire un (syntaxe du langage de motifs, sémantique de correspondance, garanties de terminaison/complexité, erreurs de motif en valeur) est un chantier de conception à part entière, pas une extension de bibliothèque. Un sous-ensemble bâclé (p. ex. recherche littérale déguisée) créerait une API à jeter. Reporté à une décision dédiée.
  9. **std.process : REPORT.** Lancer un processus touche une surface impure non spécifiée : modèle d'exécution (shell ou exec direct — le projet interdit déjà l'exécution via shell dans ses propres harnais), capture des flux, code de sortie, erreurs de lancement en valeur, et isolement système (le pilote isole déjà POSIX/Win32 pour lui-même, AUD-BACK-002, sans l'exposer au langage). Aucune primitive [prelude] de processus n'existe ; en ajouter exige une décision de modèle d'erreur et de sécurité propre. Reporté.
  10. **std.env : REPORT.** Lire l'environnement suppose une primitive d'accès (aucune n'existe ; `arg`/`arg_count` ne couvrent que les arguments) et un modèle à trancher : lecture seule ou écriture, absence (Option) contre erreur, et cohérence avec la pureté vérifiée (une lecture d'environnement est impure et non reproductible — elle dégraderait la déterminabilité des programmes qui l'utilisent, y compris l'amorçage). Le besoin n'est pas démontré par un usage du kit ; reporté plutôt que figé à la hâte.
  11. **Conformité.** `scripts/run_stdlib_tests.sh` est étendu aux modules `math`, `time`, `encoding`, `collections` (le harnais reste le même : deux backends, répertoire vierge) et `scripts/run_conformance.sh` reçoit une section 9 « Stdlib 1.5 » relançant le corpus des modules touchés en contrôle croisé ; son en-tête est mis à jour (std.collections et std.time cessent d'être nommés non couverts ; std.text et std.io le restent, honnêtement).
- **Justification** : le volet applique la ligne tracée en 0.5 et en 1.4 : primitives minimales dans le runtime seulement là où le TOM pur perdrait quelque chose de démontrable (précision libm, horloge système), tout le reste en TOM au-dessus, erreurs prévisibles en valeur, et aucun module promis au-delà de ce qui est spécifié, implémenté et testé sur les deux backends. Les trois reports sont des décisions explicites et motivées, pas des oublis : mieux vaut un catalogue qui dit « reporté, voici pourquoi » qu'un module regex/process/env bâclé qu'il faudrait casser à la version suivante.

### OD-101 — 1.5.1 : arbitrage EC-2 — le marquage « débordement possible » du §6.3 est absolu, l'annulation symbolique de R2 est refusée · CONTRATS/PROUVEUR
- **Décision** : ✅ RATIFIÉ 2026-12-12 par Thomas (arbitrage rendu par Thomas lui-même sur présentation des deux lectures — ce n'est PAS une décision déléguée). Texte normatif : `spec/contracts.toml` §6.3 (paragraphe « Débordement », clarification rédactionnelle ajoutée en 1.5.1 sans changement de fond).
  1. **Lecture A retenue : la spec gagne.** Quand une borne d'intervalle d'une (sous-)expression sort de [INT64_MIN, INT64_MAX], la (sous-)expression est marquée « débordement possible » et **aucune preuve R2 ne peut l'utiliser — y compris par annulation symbolique de termes identiques** dans une différence de formes linéaires. Le cas tranché : `requires x <= INT64_MAX` + `ensures result + 1 > result` n'est **pas** PROVED ; l'obligation retombe en RUNTIME_CHECKED (vérifiée à l'exécution, où un débordement éventuel lève TOM-RUN-001 comme toute arithmétique vérifiée).
  2. **Lecture B écartée.** L'annulation symbolique (`result + 1 > result` décidé en simplifiant `result` des deux côtés) est un raisonnement exact sur la forme, mais elle contourne le marquage du §6.3 ; l'amender dans la spec aurait créé une exception permanente pour un gain marginal (une classe de clauses tautologiques). Si un besoin réel d'annulation se présente un jour, il fera l'objet d'une décision dédiée, plaidée pour elle-même.
  3. **Périmètre.** L'arbitrage lie R2 (§6.3). R4 (§6.8) garde son régime propre d'intervalles compositionnels exacts, inchangé : quand R2 s'abstient sur une sous-expression marquée, R4 peut encore décider la comparaison si ses intervalles exacts y suffisent (conséquence observée en 1.5.1 : le cas C031 passe d'un crédit R2 à un crédit R4, statut PROVED inchangé). Les contrôles à l'exécution ne changent dans aucun cas (OD-069) et le PGO ne peut pas utiliser une telle obligation pour alléger l'opération concernée, qui n'est pas prouvée sans débordement (OD-096).
- **Justification** : règle permanente de Thomas — aucune optimisation ni commodité de preuve ne sacrifie silencieusement une garantie du langage. Le prouveur garde une règle unique et auditable : les intervalles des membres décident, et un membre marqué interdit la preuve R2. Conséquence assumée : des clauses algébriquement évidentes restent non prouvées par R2 quand une de leurs sous-expressions peut déborder.

### OD-102 — Backend LLVM sur macOS ARM64 · BACK/PLATEFORME
- **Décision** : ✅ RATIFIÉ 2026-12-27 par Thomas (choix explicite du chantier « LLVM 18 d’abord » dans la session de portage macOS). Cette décision étend OD-078 sans changer le langage TOM 1.6, la TOM-IR ni le backend C11.
  1. **Cible ajoutée.** Le backend `--backend llvm` doit produire des exécutables macOS ARM64 avec LLVM 18.1.8. La cible Linux x86-64 existante et le backend `--backend native`, toujours limité à Linux x86-64, sont inchangés.
  2. **Détection des outils.** Le pilote cherche d’abord `clang-18` et `llvm-link-18` dans `PATH`. Sous macOS seulement, à défaut, il essaie les préfixes versionnés Homebrew `/opt/homebrew/opt/llvm@18/bin` et `/usr/local/opt/llvm@18/bin` ; le nom non suffixé `llvm-link` n’y est accepté que parce que le préfixe garantit la version 18. Tout échec reste TOM-BUILD-004, code 3.
  3. **Cible du LLVM IR.** Sous macOS, l’émetteur n’impose plus le triple et le data layout Linux x86-64 : Clang choisit la cible native pour le runtime, le programme et l’édition de liens. Seul l’avertissement `override-module` lié à la normalisation des triples Darwin/macOS peut être désactivé sur cette plateforme ; aucun autre avertissement n’est masqué par ce changement.
  4. **ABI AAPCS64.** Sous macOS ARM64, les déclarations et les appels des fonctions du runtime qui rendent une structure par pointeur caché portent l’attribut `sret` (`stdin_read_line`, `parse_int`, `parse_float`, `read_file`, `read_file_text`, `string_from_bytes`, `list_dir`) ; `Option[String]` rendu par `tom_b_arg` est déclaré et appelé comme `[2 x i64]`, puis rechargé dans la valeur TOM. Ces signatures suivent l’oracle clang 18.1.8 (`-O2 -emit-llvm -S -Dstatic= -Dinline=`), et non une convention déduite de clang 21. Un test IR verrouille la déclaration et l’appel.
  5. **Portes de validation.** Le support ne sera déclaré implémenté dans `spec/STATUS.md` qu’après exécution sur macOS ARM64 des exemples, du corpus stdlib sur les deux backends, des tests de parité, FFI, Optimizer/PGO, des contrôles de reproductibilité Mach-O et des régressions C11/auto-hébergement. Les limites restantes devront être consignées plutôt que masquées.
- **Justification** : LLVM assure la sélection des instructions ARM64, ce qui évite d’écrire un nouvel émetteur natif. L’ABI a été relevée avec l’oracle clang 18.1.8, puis verrouillée par un test IR ; le data layout de clang 21 n’est pas imposé. La validation finale sur macOS 27.2 ARM64 passe `make test`, PGO 22/22, zlib 2/2 et le test macOS dédié 13/13, sans régression C11 ni auto-hébergement.
