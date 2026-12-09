# Audit TOM 0.1 — Plan de tests de conformité

## 1. Existant (constaté le 2026-12-09)

| Suite | Emplacement | Cas | Oracle | Validé par mutation |
|---|---|---|---|---|
| Lexer | `tests/lexer/` | 47 | snapshot de tokens + diagnostics | oui |
| Parser / AST golden | `tests/parser/` | 55 | S-expression + diagnostics | oui |
| Résolution / typage négatif | `tests/compiler/K*` | 23 | diagnostics attendus | oui |
| Runtime | `tests/compiler/X*` | 24 (+ accept/reject kit) | stdout, stderr, code de sortie | oui |
| Fuzz lexer | `scripts/fuzz_lexer.py` | 27 000 | pas de crash, invariants | oui |
| Fuzz parser | `scripts/fuzz_parser.py` | 5 000 + 1 000 | terminaison + oracle de précédence | oui |
| Différentiel | `scripts/fuzz_compiler.py` | 2 360 programmes | interpréteur Python indépendant | oui |
| Sanitizers | `make sanitize` | tout le corpus | ASan/UBSan | — |

Couverture par catégorie du référentiel (§5.1) :

- présentes : lexer, parser, AST golden, résolution, typage positif et négatif, runtime, backend (C11) ;
- absentes : formatter (pas d'outil) et bootstrap (hors périmètre).

## 2. Ajouts réalisés pendant l'audit (phase 5, P1)

| ID | Fichier | Vérifie | Constat |
|---|---|---|---|
| X025 | `tests/compiler/X025_stack_exhaustion` | récursion non bornée → TOM-RUN-007, code 101 | AUD-SEM-001 |
| X026 | `tests/compiler/X026_deep_recursion_ok` | profondeur 10 000 → succès (pas de faux positif) | AUD-SEM-001 |
| snapshots | K002–K004, X003 ; X001, X004, X005, X014, X015, X018, X020–X024 | label secondaire `note :` de TOM-NAME-002/003 ; nouvelle aide de TOM-TYPE-007 | AUD-TOOL-003, AUD-TYPE-007 |
| LINT001–LINT004, LINT100 | `tests/lint/` (`scripts/run_lint_tests.sh`) | 4 règles × (positif, négatif) + erreur de compilation (code 1) + label secondaire en JSON | AUD-TOOL-002, AUD-TOOL-003 |
| STRICT | `scripts/check_tooling.sh` §1 | tout C produit (X*, exemples, kit) compile avec gcc et clang en `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror` | AUD-BACK-005 |
| REPRO | `scripts/check_tooling.sh` §2 | C émis identique ; binaire identique, avec ou sans `--emit-c`, quel que soit son nom | AUD-BACK-004 |
| NOSHELL | `scripts/check_tooling.sh` §3 | chemins avec espace et apostrophe ; `TOM_CC` avec options ; argument `x'y; echo pirate` transmis tel quel ; compilateur C absent → code 3 | AUD-BACK-003 |

Les cas limites Float (NaN, −0, infini) étaient déjà couverts par X013 : aucun test supplémentaire n'a été nécessaire (AUD-SEM-004).

Vérifications complémentaires faites pendant l'audit, sans test permanent :
- `tomc lint` sous ASan/UBSan sur les 148 fichiers `.tom` du dépôt et sur 400 programmes générés : aucun problème ; JSON toujours valide ;
- X025 avec gcc -O0, gcc -O2, clang et gcc avec ASan/UBSan : TOM-RUN-007 et code 101 dans tous les cas.

## 3. Matrice de frontière (référentiel §5.2) pour chaque construction 0.1

Six colonnes : nominal (N), limite (L), invalide (I), imbriqué (M), avec commentaires et espaces (C), combiné à une autre construction (X).

| Construction | N | L | I | M | C | X |
|---|---|---|---|---|---|---|
| Indentation | L001 | L104 | L101–L103 | L002 | L003 | P015 |
| `let` / `let mut` | P006 | K009 | P114, K014 | X003 | P006 | X019 |
| `if/elif/else` | P008 | X016 | P110 | P008 | L003 | X005 |
| `while` | P009 | X016 | K017 | X014 | — **à ajouter** | X022 |
| `match` | P020 | K020 | P123 | X020 | — **à ajouter** | X021 |
| `?` | X020 | K022 | K022 | X021 | — | X022 |
| Arithmétique | P001 | X006, X012 | K015 | P005 | — | X004 |
| Appels | P012 | K011 | K011 | P004 | P015 | X004 |

Cas « à ajouter » (sans nouvelle sémantique, à faire avec la prochaine série de tests) :

- `while` et `match` dont les bras contiennent des commentaires et des lignes vides ;
- `match` imbriqué dans un bras de `match`.

## 4. Tests à écrire après décision (non réalisés)

| Décision | Tests |
|---|---|
| DR-01 pureté | `pure` appelle une E/S → REJECT ; `pure` appelle `pure` → ACCEPT ; non transitif implicite → REJECT |
| DR-02 types algébriques | déclaration de variants, constructeurs, `match` exhaustif / non exhaustif / redondant, motifs imbriqués, variant inconnu, récursion de type (`List`) |
| DR-03 conversions | bornes, NaN, aller-retour `float_to_string` → `parse_float` |
| DR-04 break/continue | hors boucle, imbriqué, `while true` + `break` + retour manquant |
| DR-05 bit à bit | décalage ≥ 64, `~0`, littéraux `0x`/`0b` invalides |
| DR-06 tableaux | hors bornes → TOM-RUN-008 ; copie à l'affectation ; `for` sur tableau vide |
| DR-08 contrats | `requires` violé → code 101 ; `ensures` avec `result` ; rapport d'obligations sans PROVED |
| DR-10 tomfmt | idempotence `fmt(fmt(s)) = fmt(s)` sur tout le corpus ; AST identique avant et après ; commentaires conservés ; propriété vérifiée par fuzzing |

## 5. Propriétés à garder dans le fuzzing

- Aucune entrée ne provoque de crash, de boucle infinie ou de dépassement de mémoire tampon (lexer et parser), sous ASan.
- Différentiel : tomc et l'interpréteur de référence donnent la même sortie et le même code sur des programmes générés.
- Mutation : chaque oracle est revalidé en injectant un bug dans une copie du compilateur.
- Régression : toute correction de bug ajoute un test permanent. C'est déjà la pratique du dépôt.
