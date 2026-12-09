# Audit TOM 0.1 — Index des écarts de spécification

Ce fichier recense tous les constats de l'audit. Le détail de chaque constat se trouve dans le rapport de son domaine. Les domaines A (identité et version) et K (outillage) n'ont pas de rapport propre : leurs constats sont détaillés plus bas, dans ce fichier.

**Pourquoi le préfixe `AUD-` ?** La mission proposait des identifiants comme `TOM-LEX-001`. Or ces codes existent déjà : ce sont les diagnostics stables du compilateur (OD-054). Les constats d'audit utilisent donc le préfixe `AUD-` pour éviter toute collision.

**Légende.**
- **S, I, T, D** : spécifié, implémenté, testé, documenté.
- **État** : DEFINED, PARTIAL, MISSING, CONFLICTING, UNTESTED ou OUT_OF_SCOPE.

| ID | Domaine | Sujet | État | Criticité | S I T D | Rapport | Suite |
|---|---|---|---|---|---|---|---|
| AUD-ID-001 | A | Identité, version, casse du nom | PARTIAL | LOW | ✔✔✔✔ | ci-dessous | DR-12 |
| AUD-ID-002 | A | Fichier source `.tom` en UTF-8 | DEFINED | LOW | ✔✔✔✔ | ci-dessous | — |
| AUD-LEX-001 | B | Indentation à 4 espaces | DEFINED | LOW | ✔✔✔✔ | LEXICAL_SPEC | — |
| AUD-LEX-002 | B | Tabulation sur une ligne vide ou un commentaire | PARTIAL | LOW | ✔✔✔✔ | LEXICAL_SPEC | tomfmt |
| AUD-LEX-003 | B/K | Commentaires non conservés | MISSING | HIGH (outils) | ✘✘✘✘ | LEXICAL_SPEC | DR-10 |
| AUD-LEX-004 | B | Pas d'exposant flottant | DEFINED | MEDIUM | ✔✔✔✔ | LEXICAL_SPEC | DR-12 |
| AUD-LEX-005 | B | Bases `0x` et `0b` | MISSING | MEDIUM | ✘✘✔✔ | LEXICAL_SPEC | DR-05 |
| AUD-LEX-006 | B | Commentaires de documentation | MISSING | LOW | ✘✘✘✔ | LEXICAL_SPEC | plus tard |
| AUD-LEX-007 | B | Identifiants ASCII seulement | DEFINED | LOW | ✔✔✔✔ | LEXICAL_SPEC | — |
| AUD-LEX-008 | B/C | Mots-clés actifs sans sémantique | PARTIAL | LOW | ✔✔✔– | LEXICAL_SPEC | DR-12 |
| AUD-GRAM-001 | C | Conformité du parser à l'EBNF | DEFINED | LOW | ✔✔✔✔ | GRAMMAR_REVIEW | test croisé |
| AUD-GRAM-002 | C | Blocs `:` sans bloc sur une ligne | DEFINED | LOW | ✔✔✔✔ | GRAMMAR_REVIEW | — |
| AUD-GRAM-003 | C | Motifs de `match` minimaux | PARTIAL | MEDIUM | ✔✔✔✔ | GRAMMAR_REVIEW | DR-02 |
| AUD-GRAM-004 | C/E | Pas de types algébriques ni de traits | MISSING | HIGH | ✘✘✘✔ | GRAMMAR_REVIEW | DR-02 |
| AUD-GRAM-005 | C | `break` et `continue` | MISSING | MEDIUM | ✘✘✔✔ | GRAMMAR_REVIEW | DR-04 |
| AUD-GRAM-006 | C | `if` et `match` sont des instructions | DEFINED | LOW | ✔✔✔✔ | GRAMMAR_REVIEW | — |
| AUD-GRAM-007 | C | Récupération d'erreurs, profondeur | DEFINED | LOW | ✔✔✔✔ | GRAMMAR_REVIEW | — |
| AUD-GRAM-008 | C | `let mut` : conforme à la mission | DEFINED | LOW | ✔✔✔✔ | GRAMMAR_REVIEW | — |
| AUD-GRAM-009 | C/H | Pas de modules | MISSING | HIGH | ✘✘✘✔ | GRAMMAR_REVIEW | DR-07 |
| AUD-AST-001 | D | AST, identifiants, golden | DEFINED | LOW | ✔✔✔✔ | TYPE_SYSTEM_REVIEW | — |
| AUD-AST-002 | D | Masquage signalé par un avertissement | DEFINED | LOW | ✔✔✔✔ | TYPE_SYSTEM_REVIEW | — |
| AUD-TYPE-001 | E | Littéraux bidirectionnels | DEFINED | LOW | ✔✔✔✔ | TYPE_SYSTEM_REVIEW | — |
| AUD-TYPE-002 | E/H | Aucune conversion numérique | MISSING | HIGH | ✘✘✘– | TYPE_SYSTEM_REVIEW | DR-03 |
| AUD-TYPE-003 | E | Pas de génériques utilisateur | MISSING | MEDIUM | ✘✘✘✔ | TYPE_SYSTEM_REVIEW | DR-02 |
| AUD-TYPE-004 | E | Égalité et ordre | DEFINED | LOW | ✔✔✔✔ | TYPE_SYSTEM_REVIEW | — |
| AUD-TYPE-005 | E | Chemins de retour | DEFINED | LOW | ✔✔✔✔ | TYPE_SYSTEM_REVIEW | DR-04 |
| AUD-TYPE-006 | E | Signatures obligatoires | DEFINED | LOW | ✔✔✔✔ | TYPE_SYSTEM_REVIEW | — |
| AUD-TYPE-007 | E/K | Aide de TOM-TYPE-007 périmée | CONFLICTING | MEDIUM | ✔✘–✔ | TYPE_SYSTEM_REVIEW | **corrigé (P1)** |
| AUD-TYPE-008 | E/F | Mutabilité et alias | DEFINED | LOW | ✔✔✔✔ | TYPE_SYSTEM_REVIEW | DR-06 |
| AUD-SEM-001 | F | Épuisement de pile = SIGSEGV | CONFLICTING | HIGH | ✔✘✘– | SEMANTICS_REVIEW | **corrigé (P1)** |
| AUD-SEM-002 | F | Pureté non vérifiée | DEFINED (limite) | MEDIUM | ✔✘✘✔ | SEMANTICS_REVIEW | DR-01 |
| AUD-SEM-003 | F | Pas de GC | DEFINED (limite) | MEDIUM | ✔✔–✔ | SEMANTICS_REVIEW | DR-06 |
| AUD-SEM-004 | F | Cas limites Float (couverts par X013 ; statut initial corrigé) | DEFINED | LOW | ✔✔✔✔ | SEMANTICS_REVIEW | — |
| AUD-CTR-001 | G | Contrats absents | MISSING | HIGH | ✘✘✘✔ | SEMANTICS_REVIEW | DR-08 |
| AUD-CTR-002 | G | Safe/Unsafe | OUT_OF_SCOPE | LOW | ✘✘✘✔ | SEMANTICS_REVIEW | DR-08 |
| AUD-STD-001 | H | Prélude fermé | DEFINED | LOW | ✔✔✔✔ | STDLIB_REVIEW | — |
| AUD-STD-002 | H | Conversions et affichage (= AUD-TYPE-002) | MISSING | HIGH | ✘✘✘– | STDLIB_REVIEW | DR-03 |
| AUD-STD-003 | H | Pas d'opérations sur String | MISSING | MEDIUM | ✘✘✘✔ | STDLIB_REVIEW | DR-03 |
| AUD-STD-004 | H | Types déclarés inutilisables | PARTIAL | LOW | ✔✘✔✔ | STDLIB_REVIEW | DR-06 |
| AUD-STD-005 | H | Pas de modules (= AUD-GRAM-009) | MISSING | HIGH | ✘✘✘✔ | STDLIB_REVIEW | DR-07 |
| AUD-STD-006 | H | Hasard reproductible | DEFINED | LOW | ✔✔✔✔ | STDLIB_REVIEW | — |
| AUD-PASS-001 | I | Enchaînement des passes | DEFINED | LOW | ✔✔✔✔ | COMPILER_PIPELINE | — |
| AUD-PASS-007 | I/J | Pas d'IR explicite | PARTIAL | MEDIUM | ✘✘✘✔ | COMPILER_PIPELINE | DR-09 |
| AUD-BACK-001 | J | Backend C11 | DEFINED | LOW | ✔✔✔✔ | COMPILER_PIPELINE | — |
| AUD-BACK-002 | J | Pilote POSIX seulement | PARTIAL | MEDIUM | ✔✔–✔ | COMPILER_PIPELINE | plus tard |
| AUD-BACK-003 | J | `system()` et shell | PARTIAL | MEDIUM | –✔✘– | COMPILER_PIPELINE | **corrigé (P1)** |
| AUD-BACK-004 | J | Reproductibilité, manifeste | PARTIAL | MEDIUM | ✘✔✘– | COMPILER_PIPELINE | **tests (P1)**, DR-10 |
| AUD-BACK-005 | J | C produit compilé avec `-w` | PARTIAL | LOW | –✔✘– | COMPILER_PIPELINE | **test (P1)** |
| AUD-BACK-006 | J | ABI, FFI, LLVM, auto-hébergement | OUT_OF_SCOPE | LOW | ✘✘✘✔ | COMPILER_PIPELINE | plus tard |
| AUD-TOOL-001 | K | tomfmt absent | MISSING | HIGH | ✘✘✘✔ | ci-dessous | DR-10 |
| AUD-TOOL-002 | K | tomlint absent (lint d'OD-032 ratifié, non fait) | CONFLICTING | MEDIUM | ✔✘✘✔ | ci-dessous | **implémenté (P1)** |
| AUD-TOOL-003 | K | Labels secondaires JSON toujours vides | PARTIAL | LOW | ✔✘✘✔ | ci-dessous | **implémenté (P1)** |
| AUD-TOOL-004 | K | `tomc test` absent | MISSING | LOW | ✘✘✘✔ | ci-dessous | DR-12 |
| AUD-TOOL-005 | K | `tomc explain` | DEFINED | LOW | ✔✔✔✔ | ci-dessous | — |
| AUD-TOOL-006 | K | Artefact `scripts/__pycache__` | PARTIAL | LOW | — | ci-dessous | **supprimé (P1)** |

Bilan : 55 constats.

| Criticité | Nombre | Dont |
|---|---|---|
| BLOCKER | 0 | — |
| HIGH | 9 | AUD-SEM-001 (corrigé), AUD-LEX-003, AUD-GRAM-004, AUD-GRAM-009, AUD-TYPE-002, AUD-CTR-001, AUD-TOOL-001, et les doublons AUD-STD-002 et AUD-STD-005 |

Aucun constat n'est bloquant, au sens où rien n'empêche le sous-ensemble 0.1 de fonctionner tel qu'il est spécifié.

---

## Domaine A — Identité et version

### AUD-ID-001 — Version, nom et casse
- **Domaine** : A · **État** : PARTIAL · **Criticité** : LOW
- **Preuve** :
  - `tomc --version` affiche « tomc 0.1.0 (TOM sous-ensemble 0.1, backend C11) » ;
  - `manifest.json` porte la version du kit ;
  - OD-057 (« TOM » ou « Tom ») est ouvert.
- **Comportement actuel** : le dépôt écrit « TOM » partout. Aucun mécanisme ne déclare la version du langage visée par un fichier source.
- **Ruby/Haskell** : Haskell déclare le langage dans le paquet ou le fichier (`default-language: Haskell2010`, pragmas `LANGUAGE`). Ruby fixe la version de l'interpréteur et ne déclare rien dans le fichier. La pratique de Haskell rend les sources pérennes d'une édition à l'autre.
- **Options** :
  - A) Pas de déclaration de version dans le source tant qu'une seule édition existe.
  - B) Fichier projet `tom.toml` qui porte l'édition, à créer avec les modules.
- **Recommandation** : A maintenant, B avec DR-07 ; ratifier « TOM » (DR-12).
- **Tests** : aucun.

### AUD-ID-002 — Fichier source
- **État** : DEFINED · **Criticité** : LOW
- **Preuve** : extension `.tom`, UTF-8 strict, BOM toléré (OD-024, L006, L105).

## Domaine K — Outillage

### AUD-TOOL-001 — tomfmt absent
- **Domaine** : K · **État** : MISSING · **Criticité** : HIGH par rapport aux objectifs de la mission
- **Preuve** : `tomc.c:328` (`fmt` → « non implémenté »).
- **Problème/risque** : l'outil a pour préalables les commentaires conservés (AUD-LEX-003) et un style canonique ratifié (DR-10).
- **Ruby/Haskell** : RuboCop est très configurable, au prix de débats de style sans fin. Ormolu et Fourmolu pour Haskell, comme gofmt pour Go, n'imposent qu'un style sans réglages. Le référentiel exige l'idempotence et la conservation de la structure (§5.3).
- **Recommandation** : DR-10, option A. **Non implémenté** dans cet audit, faute de style ratifié.

### AUD-TOOL-002 — tomlint absent alors qu'un lint est ratifié
- **Domaine** : K · **État** : CONFLICTING · **Criticité** : MEDIUM
- **Preuve** :
  - OD-032 ratifie « un avertissement de lint sur `not x == y` » ;
  - `tomc.c:328` répond `lint` → non implémenté ;
  - sonde : une variable inutilisée, un `let mut` jamais réaffecté et du code après `return` ne produisent aucun diagnostic.
- **Recommandation** : implémenter `tomc lint` avec des règles **purement consultatives** :
  - avertissements uniquement ;
  - n'affectent ni `check` ni `build` ;
  - ne modifient pas la sémantique.

  Les règles proposées :
  - TOM-LINT-001 : variable locale jamais lue ;
  - TOM-LINT-002 : `let mut` jamais réaffecté ;
  - TOM-LINT-003 : instruction inaccessible après `return` ;
  - TOM-LINT-004 : `not a == b`, qui se lit `(not a) == b`.

  Ces règles se justifient par OD-032 et par le contexte de la mission (tomlint). **Implémenté en phase 5 (P1).**
- **Tests** : un cas positif et un cas négatif par règle, plus un programme propre qui ne produit aucun avertissement.

### AUD-TOOL-003 — Labels secondaires
- **Domaine** : K · **État** : PARTIAL · **Criticité** : LOW
- **Preuve** : `diag.c:130`, où la sortie JSON écrit toujours `"labels":[]`.
- **Problème/risque** : pour TOM-NAME-002 (redéclaration) et TOM-NAME-003 (masquage), la position de la première déclaration est utile. Le référentiel (§4.3) la demande sous le nom de « labels secondaires ».
- **Recommandation** : ajouter au plus un label secondaire par diagnostic :
  - en JSON, sous la forme `{"span":…, "message":…}` ;
  - en sortie humaine, sur une ligne `note :`.

  Le schéma JSON reste compatible, puisque le champ existait déjà. **Implémenté en phase 5 (P1).**

### AUD-TOOL-004 — `tomc test` absent
- **État** : MISSING · **Criticité** : LOW
- **Preuve** : `tomc.c:328`. Les tests passent par les scripts `scripts/run_*_tests.sh`. OD-059 (identifiants des tests) est ouvert.
- **Recommandation** : attendre DR-12, point 3.

### AUD-TOOL-005 — `tomc explain`
- **État** : DEFINED · **Criticité** : LOW
- **Preuve** : la commande renvoie, pour chaque code de `spec/diagnostics.toml`, sa description en français.

### AUD-TOOL-006 — Artefact versionné
- **État** : PARTIAL · **Criticité** : LOW
- **Preuve** : `scripts/__pycache__/` est livré dans le kit.
- **Recommandation** : le supprimer. **Fait en P1.**
