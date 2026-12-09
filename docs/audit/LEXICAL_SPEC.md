# Audit TOM 0.1 — Spécification lexicale (domaine B)

Audit du 2026-12-09, fait en lecture seule sur tomc 0.1.0.

**Sources de vérité** : `spec/grammar.ebnf`, `spec/keywords.txt`, `spec/operators.toml`, décisions OD-016 à OD-024 et OD-062.

**Implémentation** : `compiler/lexer/lexer.c`.

**Tests** : `tests/lexer/` (35 sources et 47 cas au total), plus `scripts/fuzz_lexer.py` (27 000 entrées sans crash).

Les identifiants de constats sont préfixés `AUD-`, alors que la mission propose `TOM-LEX-001`. La raison : le préfixe `TOM-` est déjà celui des codes de diagnostic stables (OD-054), par exemple `TOM-LEX-001` = tabulation dans le retrait. Le réutiliser créerait une collision de noms.

Légende : **S** spécifié · **I** implémenté · **T** testé · **D** documenté.

## Tableau de la spécification lexicale constatée

| Élément | Règle 0.1 | Preuve | S I T D |
|---|---|---|---|
| Encodage | UTF-8 strict ; BOM initial toléré et ignoré ; octets invalides → TOM-LEX-005 | `lexer.c:529` (BOM), `common/utf8.c` ; L006, L105 | ✔✔✔✔ |
| Fin de ligne | LF ou CRLF ; CR isolé signalé puis traité comme espace | L005 ; `docs/LEXER.md:62` | ✔✔✔✔ |
| Indentation | multiples de 4 espaces ; un niveau à la fois ; tabulation dans le retrait → TOM-LEX-001 ; largeur inconnue → TOM-LEX-002 | `lexer.c:184` `process_indentation` ; L101–L104 | ✔✔✔✔ |
| Lignes vides et commentaires seuls | ignorées par la pile d'indentation | L003, L020 | ✔✔✔✔ |
| Continuation | implicite uniquement entre `()` et `[]` ; pas de `\` | L008, P015 | ✔✔✔✔ |
| Commentaires | `#` jusqu'à la fin de ligne ; `##`/`###` sans sémantique ; `/* */` n'est pas un commentaire | `lexer.c:264` `skip_comment` ; L004, L016 | ✔✔✔✔ |
| Identifiants | ASCII `[A-Za-z_][A-Za-z0-9_]*` ; non-ASCII → TOM-LEX-007 | `lexer.c:469` ; L012, L111 | ✔✔✔✔ |
| Mots-clés | 57 réservés, dont 17 actifs | `spec/keywords.txt` ; L010, L011 ; `scripts/check_keywords.sh` | ✔✔✔✔ |
| Entiers | décimal, `_` entre chiffres ; pas de signe dans le littéral | `lexer.c:368` ; L013, L108 | ✔✔✔✔ |
| Flottants | `chiffres.chiffres` ; pas d'exposant ni de `inf`/`nan` | L014 | ✔✔✔✔ |
| Chaînes | `"…"` sur une ligne ; 5 échappements `\\ \" \n \r \t` ; pas d'interpolation | `lexer.c:279` ; L015, L106, L107 | ✔✔✔✔ |
| Opérateurs | ceux d'`operators.toml` uniquement ; caractères hors liste → TOM-LEX-004 | L009, L110 | ✔✔✔✔ |
| Positions | octets `[start,end)`, ligne, colonne en scalaires Unicode | `diag.h` `TomSpan` ; L112 | ✔✔✔✔ |

## Constats

### AUD-LEX-001 — Indentation significative à 4 espaces
- **Domaine** : B · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : `lexer.c:184` ; tests L101–L104 et P111 ; OD-018.
- **Comportement actuel** : le lexer émet INDENT ou DEDENT ; tabulation, largeur non multiple ou saut de deux niveaux sont rejetés avec un code stable.
- **Problème/risque** : aucun.
- **Ruby/Haskell** : la règle de layout de Haskell est plus permissive (colonne de référence, `{ ; }` explicites possibles), ce qui la rend plus difficile à diagnostiquer. La règle fixe de TOM est plus simple et plus prévisible. Ruby n'a pas de layout.
- **Recommandation** : conserver.
- **Tests à ajouter** : aucun. La couverture est complète : nominal, limite, invalide, imbriqué, commentaires.

### AUD-LEX-002 — Tabulation dans une ligne vide ou un commentaire seul
- **Domaine** : B · **État** : PARTIAL (interprétation documentée) · **Criticité** : LOW
- **Preuve** : `docs/LEXER.md:55`, point d'interprétation n° 1 ratifié par OD-062.
- **Comportement actuel** : non signalée, car ces lignes ne touchent pas la pile d'indentation.
- **Problème/risque** : cosmétique. Le futur formateur devra normaliser ces lignes.
- **Recommandation** : laisser au lexer ; ajouter une règle de lint ou de formatage plus tard (voir AUD-TOOL-001).
- **Tests à ajouter** : un test de formateur quand tomfmt existera.

### AUD-LEX-003 — Commentaires non conservés (pas de trivia)
- **Domaine** : B/K · **État** : MISSING · **Criticité** : HIGH pour l'outillage, sans effet sur la compilation
- **Preuve** : `lexer.c:264`, où `skip_comment` jette le texte ; `TomToken` n'a aucun champ trivia.
- **Comportement actuel** : les commentaires disparaissent dès le lexing.
- **Problème/risque** : un formateur canonique (tomfmt) doit restituer les commentaires. Sans trivia, il faudrait les reprendre dans le texte source par position. C'est faisable, mais fragile.
- **Ruby/Haskell** : les deux écosystèmes ont dû ajouter après coup des API conservant les commentaires (Prism pour Ruby, `ghc-exactprint` pour Haskell). C'est un coût connu quand on s'y prend tard.
- **Options** :
  - A) Ajouter au lexer un mode « conserver les commentaires » : liste séparée de spans, sans effet sur le flux de tokens.
  - B) Laisser tomfmt relire la source brute.
- **Recommandation** : A, dans la même passe 1. Ce n'est pas une nouvelle passe.
- **Tests à ajouter** : idempotence `fmt(fmt(s)) = fmt(s)` ; commentaires conservés à l'identique.

### AUD-LEX-004 — Pas d'exposant dans les flottants
- **Domaine** : B · **État** : DEFINED (refus explicite) · **Criticité** : MEDIUM
- **Preuve** : OD-021 (« Reste ouvert : exposant ») ; L014, L108 ; diagnostic constaté : `1.0e0` → TOM-LEX-006.
- **Comportement actuel** : `1.0e0` est refusé.
- **Problème/risque** : les très grandes ou très petites constantes s'écrivent en entier (`0.000000001`).
- **Ruby/Haskell** : les deux acceptent `1.0e-9`. Haskell exige aussi des chiffres des deux côtés du point, comme TOM.
- **Options** :
  - A) Accepter `chiffres.chiffres(e|E)[+|-]chiffres`.
  - B) Garder le refus en 0.1.
- **Recommandation** : A dans une 0.2. C'est sans ambiguïté, car `e` ne peut pas suivre un littéral autrement.
- **Tests à ajouter** : `1.0e9`, `1.0E-9`, `1e9` (REJECT : partie fractionnaire absente), `1.0e` (REJECT).

### AUD-LEX-005 — Bases `0x`/`0b` et zéros en tête
- **Domaine** : B · **État** : MISSING (ouvert dans OD-020) · **Criticité** : MEDIUM, HIGH pour SYBIL (bitboards)
- **Preuve** : OD-020 (« Restent ouverts : 0x/0b, zéros en tête ») ; L108.
- **Comportement actuel** : `0x10` est refusé (TOM-LEX-006).
- **Problème/risque** : à lier aux opérateurs bit à bit (OD-004). Sans eux, l'intérêt est faible.
- **Ruby/Haskell** : `0x`, `0b` (Ruby), `0o` ; Haskell 2010 : `0x`, `0o`, et `0b` seulement par extension.
- **Recommandation** : décider avec OD-004 (DR-05).
- **Tests à ajouter** : bornes UInt en hexadécimal, `0x` vide (REJECT), `0b2` (REJECT).

### AUD-LEX-006 — Commentaires de documentation
- **Domaine** : B/K · **État** : MISSING (`##`/`###` sans sémantique, OD-019) · **Criticité** : LOW
- **Recommandation** : à trancher avec l'outil de documentation (OD-060 suivant). Ne rien changer en 0.1.

### AUD-LEX-007 — Identifiants ASCII seulement
- **Domaine** : B · **État** : DEFINED · **Criticité** : LOW
- **Preuve** : OD-024 ; L111.
- **Ruby/Haskell** : les deux acceptent des lettres Unicode. Haskell distingue par la casse les constructeurs et les variables. TOM 0.1 ne le fait pas (OD-057 ouvert).
- **Recommandation** : conserver en 0.1. Une ouverture plus tard demandera une normalisation NFC, à décider avant.

### AUD-LEX-008 — Mots-clés actifs sans sémantique (`for`, `in`, `pub`)
- **Domaine** : B/C · **État** : PARTIAL · **Criticité** : LOW
- **Preuve** : `keywords.txt` les marque `active`. `for` est analysé (P009), puis refusé au typage par TOM-TYPE-006 (K012). `pub` est analysé, sans effet (OD-037).
- **Problème/risque** : « actif » signifie « reconnu par la grammaire », pas « utilisable ». C'est une source de confusion pour l'utilisateur.
- **Recommandation** : ajouter dans `keywords.txt` une colonne de statut sémantique : `active`, `parsed-only` ou `reserved`. C'est une précision documentaire, sans changement de comportement.
