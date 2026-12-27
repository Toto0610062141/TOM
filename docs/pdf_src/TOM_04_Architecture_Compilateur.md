title: tomc 0.6 — Architecture du compilateur
subtitle: Les six passes telles qu'implémentées en C11, le backend, le runtime, la ligne de commande et le registre des diagnostics.
short: Architecture du compilateur
status: **Statut.** tomc 0.5 compile le sous-ensemble 0.5 complet vers un exécutable natif, en passant par du C11. Ce document décrit le code livré dans compiler/, runtime/ et tools/. Les contrats sont implémentés au jalon 0.4 (`spec/contracts.toml`) ; les modules, la bibliothèque standard en TOM, les traits et les fermetures au jalon 0.5 (pilote `compiler/driver/program.c`, génération multi-unités) ; le backend LLVM et l'auto-hébergement restent à venir.

# 1. Vue d'ensemble

```text
source.tom
  1. Lexer          compiler/lexer/       UTF-8, indentation, tokens
  2. Parser         compiler/parser/      AST avec positions et identifiants de nœuds
  3. Resolver       compiler/resolver/    portées, symboles, prélude, main
  4. Type checker   compiler/typecheck/   types, mutabilité, chemins de retour
  5. Verifier       compiler/verifier/    contrats (R1-R4 ; check --contracts ; PGO 1.2)
  6. Backend C11    compiler/backend_c11/ lowering + C11 + runtime intégré
        -> compilateur C (TOM_CC ou cc, -std=c11 -O2 -lm) -> exécutable
```

Le langage d'implémentation du bootstrap est C11 (OD-055). Le compilateur se construit avec la seule bibliothèque C standard ; le pilote utilise en plus quelques fonctions POSIX (`mkdtemp`, `system`, `sys/wait.h`).

# 2. Contrats des passes

| Passe | Entrée → sortie | Invariants |
|---|---|---|
| Lexer | octets → tokens | se termine par un unique EOF ; INDENT et DEDENT équilibrés ; positions en octets et en colonnes Unicode |
| Parser | tokens → AST | un nœud = un identifiant unique et une étendue source ; parenthèses conservées ; au plus une erreur par instruction |
| Resolver | AST → table des symboles et table nœud → symbole | n'écrit pas dans l'AST |
| Type checker | AST + symboles → table nœud → type | n'écrit pas dans l'AST |
| Verifier | — → obligations | contrats implémentés au jalon 0.4 (`spec/contracts.toml`) : une obligation par clause, statuts PROVED / RUNTIME_CHECKED / FAILED (UNKNOWN non produit en 0.4), rapport `tomc check --contracts` |
| Backend | AST + tables → C11 | ordre d'évaluation de gauche à droite garanti ; arithmétique entière vérifiée |

Chaque passe est déterministe. Une passe ne s'exécute que si les précédentes n'ont émis aucune erreur, ce qui évite les erreurs en cascade (OD-063) ; les avertissements n'interrompent pas la chaîne.

# 3. Lexer et parser

Le lexer suit `spec/grammar.ebnf` (section Lexique) et `spec/keywords.txt`, dont la table interne est vérifiée par `scripts/check_keywords.sh`. Les séquences invalides produisent un token ERROR, ce qui permet au parser de reprendre l'analyse sans signaler de nouvelle erreur.

Le parser est une descente récursive : une fonction par production et par niveau de priorité. La reprise après erreur saute jusqu'à la fin de la ligne logique, puis le bloc ouvert par cette ligne. L'imbrication est limitée à 1 000 niveaux (TOM-PARSE-006), ce qui protège la pile du compilateur.

# 4. Analyse sémantique

Le resolver gère une table de hachage des noms, avec une pile de liaisons par nom. Les portées sont empilées : prélude, fichier, fonction (paramètres et corps), puis blocs. Toutes les fonctions sont déclarées avant l'analyse des corps, ce qui autorise les références anticipées (OD-045).

Le type checker propage le type attendu vers les littéraux (OD-043), contrôle les opérateurs, les appels, la mutabilité et les chemins de retour, et refuse explicitement les constructions qui ne sont pas encore ratifiées. Il vérifie aussi la pureté des fonctions `pure def` (TOM-TYPE-013, 0.2) et les génériques utilisateur par monomorphisation (0.3).

# 5. Backend C11 et runtime

## 5.1 Lowering

Chaque sous-expression est calculée dans un temporaire, dans l'ordre du source. Le langage C ne fixant pas l'ordre d'évaluation des arguments, c'est ce découpage qui garantit la règle de TOM (OD-048). `and` et `or` deviennent des branchements, `while` une boucle `for (;;)` dont la condition est réévaluée à chaque tour. Les variables reçoivent un nom unique (`v_nom_id`), ce qui reproduit fidèlement le masquage. Chaque `Option[T]` ou `Result[T, E]` utilisé devient une structure C (`some`/`ok`, `value`, `error`) ; `match` devient une suite de tests sur ces champs, et `e?` un test suivi d'un `return` anticipé qui propage `None` ou l'erreur. Les types sont internés : deux types égaux ont le même identifiant. Chaque instruction est précédée d'un commentaire indiquant sa position dans le source TOM.

```text
/* 3:5 */
int64_t t1 = INT64_C(1);
v_x_10 = tom_sub_i64(v_x_10, t1, 3, 5);
```

## 5.2 Runtime

`runtime/tom_runtime.h` est intégré à tomc lors de la construction (`tools/embed.c`) puis recopié en tête de chaque programme produit : un exécutable ne dépend que de la bibliothèque C et de libm. Il contient :

- l'arithmétique vérifiée en C11 pur, sans extension de compilateur ;
- la lecture de lignes, les arguments et le générateur aléatoire (`TOM_SEED`) ;
- les erreurs d'exécution, avec position et code 101 ;
- la garde de pile : une récursion trop profonde produit TOM-RUN-007, et non un plantage (gestionnaire de signal sur pile alternative, POSIX) ;
- les chaînes et le prélude ;
- la conversion de la valeur de `main` en code de sortie.

Les programmes produits ont été compilés sous UBSan et ASan par le test différentiel : ni le C produit ni le runtime n'ont présenté de comportement indéfini.

# 6. Ligne de commande (spec/cli.toml)

| Commande | Effet |
|---|---|
| `tomc check f.tom [--format human\|json]` | analyse complète sans produire de code ; `--contracts` affiche le rapport des obligations de contrats (jalon 0.4, implémenté) |
| `tomc build f.tom [-o exe] [--emit-c f.c]` | produit un exécutable ; `--emit-c` conserve le C |
| `tomc run f.tom [-- args…]` | compile dans un répertoire temporaire, exécute avec les arguments donnés après `--`, rend le code du programme |
| `tomc lint f.tom [--format human\|json]` | avertissements consultatifs TOM-LINT-001 à 005 ; code 0, ou 1 si le programme ne compile pas |
| `tomc explain CODE` | affiche la fiche du diagnostic, tirée du registre intégré |
| `tomc fmt [--check] f.tom…` | formatage canonique sans configuration (DR-10, 0.2) |
| `tomc test` | non implémenté en 0.3 (jalon 0.5) |

| Code de sortie (OD-014) | Sens |
|---|---|
| 0 | succès, avertissements éventuels |
| 1 | erreurs de compilation |
| 2 | usage incorrect ou lecture impossible |
| 3 | échec du compilateur C (TOM-BUILD-001) |
| code du programme | avec `tomc run` ; 101 = erreur d'exécution ; 128+N = signal N |

`--backend llvm` est refusé (TOM-BUILD-002).

Le compilateur C et le programme lancé par `tomc run` sont exécutés sans shell (`fork` et `execvp`). `TOM_CC` est découpé sur les blancs. Le C est compilé sous un nom fixe : un même source donne le même binaire.

# 7. Diagnostics

Un diagnostic porte un code stable, une sévérité, une position (offsets, ligne, colonne), un message, une aide facultative et au plus un label secondaire (`note :`), par exemple la déclaration masquée. Les sorties humaine et JSON sont produites à partir du même objet :

```text
f.tom:3:5: erreur[TOM-MUT-001]: réaffectation impossible : « v » est une liaison immuable
  aide : déclarer avec « let mut » (OD-036)
```

Registre complet, extrait de `spec/diagnostics.toml` :

{{DIAGNOSTICS}}

# 8. Construire tomc

```text
make            # build/tomc, build/tomlex, build/tomparse
make test       # 765 tests, 10 suites (voir TOM_05)
make sanitize   # mêmes tests sous ASan/UBSan
make fuzz       # fuzzing lexer/parser + test différentiel du compilateur
```

Le code compile sans avertissement avec gcc 13 et clang 18, en `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror`, de -O0 à -O3. `tomlex` et `tomparse` sont des outils de développement qui affichent les tokens et l'AST.

# 9. Suite prévue

| Étape | Condition |
|---|---|
| Option/Result manipulables (`match`, `?`) | fait (OD-064, OD-065) |
| tomlint, garde de pile, pilote sans shell | fait (audit du 2026-12-09) |
| Décisions de l'audit (pureté, types algébriques, conversions, `break`…) | `docs/audit/DECISIONS_REQUIRED.md` — DR-01 à DR-06, DR-10, DR-12 faits (0.2) ; DR-02 partie 1 et DR-06 faits (0.3) |
| tomfmt | fait (DR-10, 0.2) |
| Tableaux et `for` | fait (OD-005, OD-046, OD-047, 0.3) |
| Bit à bit (SYBIL) | fonctions `bit_*` faites (DR-05, 0.2) ; opérateurs reportés (OD-004) |
| Contrats | fait (DR-08, 0.4 : `spec/contracts.toml`, prouveur R1/R2/R3) |
| Modules et `import` | fait (DR-07, 0.5) |
| Backend LLVM | fait (DR-09, OD-077, OD-078, 0.6 ; voir §10) |
| Auto-hébergement | compilateur réécrit en TOM, reconstruction reproductible |

# 10. IR et backend LLVM (0.6, DR-09, OD-077, OD-078)

Depuis la 0.6, la passe 5 produit aussi la TOM-IR du programme
entier (blocs de base, variables locales par emplacements,
expressions en SSA ; format : `spec/ir.md`, commande `tomc ir`).
Le backend C11 continue de consommer l'AST typée ; le backend LLVM
(`tomc build --backend llvm`) traduit l'IR en LLVM IR et le lie au
runtime C compilé en bitcode (`clang-18`, `llvm-link-18`), ce qui
garantit la même sémantique d'exécution des deux côtés. Sous macOS
ARM64 (OD-102), les outils Homebrew `llvm@18` sont détectés
automatiquement, Clang choisit la cible native et l'ABI AAPCS64 est
respectée (`sret`, `Option[String]` rendu en `[2 x i64]`). La parité
est vérifiée par un test différentiel C11 contre LLVM sur un corpus
de programmes (sorties et codes comparés octet pour octet).

# 11. Couche TOM Optimizer (1.5, OD-099)

Depuis la 1.5, l'architecture est documentée comme une couche
d'optimisation intermédiaire — TOM-IR → TOM Optimizer → backends
(`spec/optimizer.md`) — qui regroupe les analyses et transformations
opérant une seule fois sur l'IR ou l'alimentant, au lieu d'être
réimplémentées par backend. Deux familles y vivent :

- les **analyses de la passe 5** : le prouveur de contrats et le
  PGO (1.2, OD-096, `spec/pgo.md`), qui annotent l'émission sans
  changer de comportement ;
- les **passes sur l'IR** (`compiler/ir/optimizer.c`, fin de
  passe 5) : pliage de constantes **gardé** (une opération entière
  vérifiée n'est pliée que si elle ne peut pas échouer — débordement,
  diviseur nul et cas `INT64_MIN / -1` jugés en arithmétique exacte ;
  sinon l'instruction reste et lève TOM-RUN-001/002 à l'exécution)
  et élimination de code mort **à liste blanche** (blocs
  inaccessibles ; instructions inutilisées non fautives et sans
  effet de bord seulement — les opérations vérifiées, les appels,
  `retain`/`release` et `check.contract` ne sont jamais éliminés).

L'Optimizer est actif par défaut et désactivable par `--no-opt`
(IR alors strictement identique à celle de la 1.4.0). Chaque passe
est validée différentiellement (corpus `tests/optimizer/` : C11,
LLVM optimisé, LLVM `--no-opt` — sorties, codes de sortie et codes
d'erreur identiques). Règle permanente : aucune optimisation ne
sacrifie silencieusement une garantie du langage ; les contrôles de
contrats et l'arithmétique vérifiée restent régis par OD-069 et
OD-096, hors de portée de l'Optimizer.
