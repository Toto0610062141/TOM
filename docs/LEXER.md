# Lexer TOM 0.3 — implémentation C11

Jalon T2a, étendu au jalon 0.3 (`enum`, `struct`, `for` actifs ; `%=`).
Référence : `spec/grammar.ebnf` (Lexique, Règles de mise en page), `spec/keywords.txt`, `spec/diagnostics.toml`.

## Construire et tester

```
make              # build/tomlex (C11 strict, -Werror)
make test         # synchronisation des mots-clés + corpus lexer + corpus du kit
make sanitize     # mêmes tests sous ASan/UBSan
make fuzz         # fuzzing à graine fixe sous sanitizers (python3)
build/tomlex --format human|json|test fichier.tom
```

`tomlex` est un outil de développement, pas une commande de `tomc` : la CLI et ses codes de sortie restent ouverts (OD-014).

## Fichiers

| Fichier | Rôle |
|---|---|
| `compiler/common/utf8.{h,c}` | Décodage UTF-8 strict (surlongueurs, substituts, > U+10FFFF rejetés) |
| `compiler/diag/diag.{h,c}` | Diagnostics : code, sévérité, position (offsets, ligne, colonne), message, aide ; sorties humaine et JSON à partir du même objet |
| `compiler/lexer/lexer.{h,c}` | Lexer ; table des mots-clés |
| `tools/tomlex.c` | Affichage des tokens et diagnostics |
| `tests/lexer/` | 37 cas (25 ACCEPT, 12 REJECT) avec `manifest.toml` (règle source de chaque cas) |
| `scripts/` | Harnais, vérification des mots-clés, fuzzing |

## Mots-clés 0.3

`enum`, `struct` et `for` sont des mots-clés actifs (tokens `KW_ENUM`,
`KW_STRUCT`, `KW_FOR`) depuis la 0.3 ; `scripts/check_keywords.sh` ne
compte plus aucun mot `parsed-only`. L'opérateur `%=` est un token à
part entière (`PERCENT_ASSIGN`).

## Nouveautés 0.5

- `import`, `trait`, `impl`, `fn` et `Self` deviennent des mots-clés
  actifs (tokens `KW_IMPORT`, `KW_TRAIT`, `KW_IMPL`, `KW_FN`,
  `KW_SELF`) ; `function`, `type`, `class`, `interface`, `module`,
  `export`, `const`, `unsafe`, `case`, `do`, `try`, `catch`, `finally`,
  `throw`, `is`, `as`, `extends`, `override`, `final`, `abstract`,
  `sealed`, `private`, `public`, `protected`, `require`, `ensure` et
  `self` restent `RESERVED`. La table compte toujours 56 entrées
  (`scripts/check_keywords.sh`).
- `=>` est un token unique `FATARROW`, distinct de `=` suivi de `>` :
  dans `a = > b` (espaces entre les deux caractères), le lexer émet
  `ASSIGN` puis `GT` — ce n'est pas une lambda (cas L115).

## Contrat de sortie

- Les tokens se terminent toujours par un unique `EOF` ; les INDENT et DEDENT s'équilibrent.
- Les positions sont des offsets en octets `[début, fin)`, plus la ligne et la colonne du début, comptées en scalaires Unicode à partir de 1. Le BOM et le CR d'un CRLF n'occupent pas de colonne.
- Les séquences invalides dans le code produisent un token `ERROR`, ce qui permet au parser de reprendre l'analyse. Un caractère de contrôle produit un diagnostic sans token.
- Les mots réservés produisent un token `RESERVED` ; leur rejet (TOM-PARSE-004) relève du parser.
- `INT` porte la valeur sur 64 bits non signés ou un indicateur de dépassement : la plage du type cible est vérifiée au typage (TOM-TYPE-003, OD-020 option A pour INT_MIN).
- Le lexer n'interprète aucun type (D04 §2).

## Vérifications effectuées

| Vérification | Résultat |
|---|---|
| gcc 13 et clang 18, `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror` | aucun avertissement |
| Corpus lexer + kit (A001–A003, R001–R002, exemples) | 50 PASS, 0 FAIL |
| Même corpus sous ASan/UBSan (gcc) | 43 PASS |
| Fuzzing sous sanitizers, propriétés P1–P6 (voir `scripts/fuzz_lexer.py`) | graines 20261209 (3 000 entrées) et 7 (20 000 entrées) : 0 échec |
| Harnais vérifié par mutation (sortie attendue et code de sortie altérés) | échecs bien détectés |
| Fichier de 9,7 Mo | 3,5 millions de tokens en 0,66 s |
| Imbrication de 5 000 niveaux | correcte |

Les sorties attendues ont été générées par l'outil puis **relues une à une** contre la spécification avant d'être figées.

## Points d'interprétation (OD-062, à confirmer)

La spécification ratifiée ne tranche pas ces cas ; le lexer applique le choix indiqué :

1. **Tabulation dans le retrait d'une ligne vide ou de commentaire seul** : non signalée, car ces lignes n'affectent pas la pile (règle de mise en page).
2. **Tabulation brute dans une chaîne** : TOM-LEX-007, car `string_char` exclut les contrôles. Il faut écrire `\t`.
3. **Contrôles Unicode** : C0 (hors TAB, LF, CR), DEL et C1 (U+0080–U+009F) sont interdits partout, y compris dans les chaînes et les commentaires (catégorie Unicode Cc).
4. **UTF-8 invalide** : un diagnostic par sous-partie maximale invalide (pratique Unicode du caractère de remplacement).
5. **Reprise après une erreur d'indentation** : la ligne est traitée au niveau courant (ni INDENT ni DEDENT), ce qui limite les erreurs en cascade.
6. **`2.` et `1.x`** : `INT` puis `DOT`, conséquence directe de la grammaire (un flottant exige des chiffres après le point).
7. **Parenthèse non fermée à EOF** : un NEWLINE implicite est émis ; l'erreur sera signalée par le parser.
8. **CR isolé** : signalé, puis traité comme un espace, pas comme une fin de ligne.
9. **Flottant trop grand** (par exemple 400 chiffres) : valeur `inf` sans diagnostic lexical. La règle relève du typage et n'est pas spécifiée.
10. **Zéros en tête** (`007`) : acceptés, car la grammaire ratifiée les admet ; le sous-point reste ouvert dans OD-020.
