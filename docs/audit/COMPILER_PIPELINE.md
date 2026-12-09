# Audit TOM 0.1 — Les six passes, backend, ABI, bootstrap (domaines I et J)

Ce rapport garde le découpage historique en six passes (OD-055, `docs/ARCHITECTURE.md:5`). Il ne crée **aucune passe supplémentaire** : les responsabilités du référentiel (§4.2) sont rattachées aux passes existantes par une table de correspondance.

## Table de correspondance

| Référentiel §4.2 | Passe TOM | Fichiers |
|---|---|---|
| 1. Lexing | **1. Lexer et indentation** | `compiler/lexer/` |
| 2. Parsing | **2. Parser et AST** | `compiler/parser/` |
| 3. Résolution | **3. Resolver** | `compiler/resolver/` |
| 4. Typage et contrats (typage) | **4. Type checker** | `compiler/typecheck/` |
| 4. Typage et contrats (obligations) ; 5. IR et vérification (vérification) | **5. Contract verifier** | `compiler/verifier/` |
| 5. IR et vérification (IR) ; 6. Backend | **6. Backend** (lowering interne, puis C11, puis runtime) | `compiler/backend_c11/`, `runtime/` |

**Écart.** Le référentiel place l'IR en passe 5. Dans TOM, il n'y a pas d'IR séparée : le lowering est interne à la passe 6 (`codegen.c`). Ce constat est développé dans AUD-PASS-007.

## Fiches des passes

Les fiches suivent toutes le même plan : responsabilités, entrée, sortie, invariants, erreurs, tests, dépendances.

### Passe 1 — Lexer
- **Responsabilités** :
  - décoder l'UTF-8 ;
  - gérer la pile d'indentation (INDENT et DEDENT) ;
  - produire les tokens et leurs positions (spans) ;
  - retirer les commentaires.
- **Entrée** : octets du fichier source.
- **Sortie** : tableau de `TomToken` (kind, span, lexème brut ; valeur décodée pour les chaînes et les nombres) terminé par `EOF`.
- **Invariants** :
  - les INDENT et DEDENT sont équilibrés ;
  - un NEWLINE précède chaque DEDENT ;
  - les spans sont croissants.
- **Erreurs** : TOM-LEX-001 à TOM-LEX-007.
- **Tests** : `tests/lexer` (47 cas) et `fuzz_lexer.py`.
- **Dépendances** : `common/utf8`, `diag`.

### Passe 2 — Parser
- **Responsabilités** : construire l'AST, appliquer la précédence, récupérer après une erreur, limiter la profondeur.
- **Entrée** : les tokens, seulement si la passe 1 n'a produit aucune erreur. Le test P117 le vérifie.
- **Sortie** : un AST de `TomNode` (id unique, kind, span, enfants).
- **Invariants** : chaque nœud porte un span inclus dans celui de son parent, et ses identifiants sont denses.
- **Erreurs** : TOM-PARSE-001 à TOM-PARSE-006.
- **Tests** : `tests/parser` (55 cas, dont des golden d'AST sous forme de S-expressions) et `fuzz_parser.py`.
- **Dépendances** : passe 1.

### Passe 3 — Resolver
- **Responsabilités** : portées, liaison de chaque identifiant à un symbole, masquage, détection de `main`.
- **Entrée** : l'AST.
- **Sortie** : une table auxiliaire `node id → symbole`. L'AST n'est pas modifié.
- **Invariants** : chaque `TOM_N_NAME` est lié, sauf s'il a fait l'objet d'un diagnostic.
- **Erreurs** : TOM-NAME-001 à TOM-NAME-004.
- **Tests** : K001 à K007, X003.
- **Dépendances** : passe 2 et le prélude (`common/prelude`).

### Passe 4 — Type checker
- **Responsabilités** :
  - types des expressions, annotations et littéraux ;
  - mutabilité ;
  - retours sur tous les chemins ;
  - exhaustivité de `match` ;
  - règles de `?` ;
  - refus des constructions hors du sous-ensemble.
- **Entrée** : l'AST et la table de liaisons.
- **Sortie** : une table auxiliaire `node id → TomType` (type interné).
- **Invariants** : toute expression atteignable a un type différent de « erreur » quand la passe ne signale rien.
- **Erreurs** : TOM-TYPE-001 à TOM-TYPE-012 et TOM-MUT-001.
- **Tests** : K008 à K023, plus le test différentiel.
- **Dépendances** : passe 3.

### Passe 5 — Contract verifier
- **Responsabilités** : en 0.1, aucune (passe identité, `verifier.c:3`). Elle est prévue pour les obligations de contrats et leurs statuts.
- **Entrée et sortie** : l'AST typé, et une liste d'obligations vide.
- **Invariants** : aucune obligation n'est jamais déclarée PROVED.
- **Erreurs** : TOM-VERIFY-001 est réservé.
- **Tests** : aucun test propre, car il n'y a rien à tester (voir AUD-CTR-001).
- **Dépendances** : passe 4.
- **Mise à jour 0.4** : la passe produit les obligations de contrats et leurs statuts (prouveur R1/R2/R3, `spec/contracts.toml`).
- **Mise à jour 0.6 (DR-09 option B, OD-077)** : la passe 5 devient « vérification et production de l'IR » — après le vérificateur, elle émet la TOM-IR du programme entier (`spec/ir.md`, module `compiler/ir/`), consommée par le backend LLVM (passe 6 bis, même passe logique 6 « backend »). Le prouveur de contrats continue de raisonner sur l'AST ; l'IR porte les contrôles de contrats comme instructions `check.contract`. Pas de septième passe.

### Passe 6 — Backend C11
- **Responsabilités** :
  - lowering en temporaires, dans l'ordre gauche-droite ;
  - mangling des types Option et Result ;
  - émission du C11 ;
  - inclusion du runtime ;
  - appel du compilateur C.
- **Entrée** : l'AST et les tables des passes 3 et 4.
- **Sortie** : un fichier `.c` autonome, puis l'exécutable.
- **Invariants** :
  - le C produit est déterministe (vérifié le 2026-12-09) ;
  - aucune opération arithmétique n'est émise sans vérification.
- **Erreurs** : TOM-BUILD-001 (échec du compilateur C, code de sortie 3), TOM-BUILD-002 (backend non disponible).
- **Tests** : X001 à X024, les exemples et le test différentiel.
- **Dépendances** : passes 3 et 4, `runtime/tom_runtime.h` (embarqué par `tools/embed.c`).

## Constats

### AUD-PASS-001 — Règle d'enchaînement des passes
- **État** : DEFINED · **Criticité** : LOW
- **Preuve** : `tomc.c`. Une passe ne s'exécute que si les précédentes n'ont pas produit d'erreur, ce que le test P117 vérifie.
- **Recommandation** : conserver.

### AUD-PASS-007 — Pas d'IR explicite
- **Domaine** : I/J · **État** : PARTIAL · **Criticité** : MEDIUM, HIGH avant LLVM
- **Preuve** : `codegen.c`, où le lowering et l'émission du C sont entremêlés (par exemple `match`, ligne 356).
- **Problème/risque** : un backend LLVM devrait refaire tout le lowering. Le référentiel recommande une IR à blocs de base avec terminators et correspondance vers le source.
- **Ruby/Haskell** :
  - GHC enchaîne Core, STG, Cmm, puis LLVM ou le générateur natif ;
  - CRuby (YARV) passe de l'AST au bytecode ;
  - dans les deux cas, l'IR rend la vérification et les backends multiples possibles.
- **Options** :
  - A) IR « TIR » produite au début de la passe 6 ; C11 et LLVM la consomment.
  - B) IR produite en fin de passe 5 : le vérificateur raisonne alors sur l'IR, comme dans le référentiel.
- **Recommandation** : B à terme, puisque les obligations de contrats se vérifient mieux sur l'IR. Ce changement ne crée pas de septième passe : la passe 5 devient « lowering et vérification ». C'est une décision d'architecture (DR-09), à prendre avant LLVM et pas en 0.1.

### AUD-BACK-001 — Backend C11
- **État** : DEFINED · **Criticité** : LOW
- **Preuve** : tous les tests réussissent avec gcc, clang et ASan/UBSan.

### AUD-BACK-002 — Pilote POSIX uniquement
- **Domaine** : J · **État** : PARTIAL (limite annoncée) · **Criticité** : MEDIUM
- **Preuve** :
  - `tomc.c:203` (`mkdtemp`), `tomc.c:159` et `tomc.c:254` (`system`) ;
  - `TOM_Developer_Kit_0.1.0_Guide.md:113` : « plateforme POSIX uniquement ».
- **Problème/risque** : il n'y a pas de cible Windows native. Le C produit et le runtime sont du C11 pur : seul le pilote et `sys/wait.h` posent problème.
- **Recommandation** : isoler les appels au système dans le pilote (`driver/os_*.c`). Le portage Windows sera une décision de version, pas un travail à faire en 0.1.

### AUD-BACK-003 — Appel du compilateur C par `system()`
- **Domaine** : J · **État** : PARTIAL · **Criticité** : MEDIUM, pour la sécurité et la robustesse
- **Preuve** : `tomc.c:159` et `tomc.c:254`, qui construisent une ligne de commande shell avec des chemins échappés.
- **Problème/risque** :
  - un chemin contenant des caractères inattendus dépend de la qualité de l'échappement ;
  - `TOM_CC` est interprété par le shell ;
  - le code de retour combine celui du shell et celui du compilateur.
- **Ruby/Haskell** : Cabal et Bundler lancent leurs sous-processus avec un vecteur d'arguments, sans shell.
- **Recommandation** : `fork` et `execvp` avec un tableau d'arguments. `TOM_CC` peut contenir des options et est découpé sur les espaces, sans interprétation par le shell.
  - Aucun changement observable pour des chemins ordinaires.
  - **Implémenté en phase 5 (P1.3)** : `spawn_wait` dans `tomc.c`, utilisé pour le compilateur C et pour `tomc run`.
- **Tests ajoutés** : `scripts/check_tooling.sh` §3.

### AUD-BACK-004 — Reproductibilité et manifeste de build
- **Domaine** : J · **État** : PARTIAL · **Criticité** : MEDIUM
- **Preuve** :
  - sonde : deux `tomc build` successifs du même source donnent des binaires identiques (SHA-256 égaux) ;
  - le C émis est identique octet pour octet ;
  - le binaire dépend toutefois du nom du fichier C (le symbole `FILE` du `.symtab` diffère si `--emit-c` change le nom) ;
  - aucun manifeste de build n'est produit.
- **Problème/risque** : la reproductibilité n'est **pas testée**. Le référentiel (§4.3) demande un manifeste : version, cible, options, empreinte des entrées.
- **Recommandation** :
  - test de reproductibilité : générer le C deux fois et comparer, puis construire deux fois et comparer les binaires (**implémenté en phase 5**, `scripts/check_tooling.sh` §2) ;
  - compiler toujours un fichier C de nom fixe (`programme.c`) dans le répertoire temporaire, pour que le binaire ne dépende plus du nom passé à `--emit-c` (**implémenté** ; `--emit-c` reçoit une copie) ;
  - manifeste `--manifest <fichier.json>` : c'est une nouvelle option de ligne de commande. Une petite décision d'outillage est nécessaire (DR-10, recommandation : oui).

### AUD-BACK-005 — Le C produit est compilé avec `-w`
- **Domaine** : J · **État** : PARTIAL · **Criticité** : LOW
- **Preuve** : `tomc.c:158`.
- **Problème/risque** : un avertissement de gcc ou clang sur le C produit, qui peut signaler un bug du backend, est masqué.
- **Recommandation** : garder `-w` pour l'utilisateur, mais ajouter un test qui compile tout le corpus produit avec `-Wall -Wextra -Werror` (**implémenté en phase 5**).

### AUD-BACK-006 — ABI, FFI, LLVM et auto-hébergement
- **État** : OUT_OF_SCOPE en 0.1 · **Criticité** : LOW aujourd'hui
- **Preuve** :
  - OD-009 et OD-011 sont ouverts ;
  - `--backend llvm` produit TOM-BUILD-002 ;
  - l'auto-hébergement est impossible sans modules, tableaux et structures.
- **Recommandation** : ordre conseillé : IR (DR-09), puis ABI et layout (OD-009, OD-011), puis LLVM. L'auto-hébergement viendra après les modules (DR-07) et les collections (DR-06).
