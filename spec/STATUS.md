# État de la spécification TOM

Révision 2026-12-09 (audit T0 et ratifications, voir `OPEN_DECISIONS.md`).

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

## Implémentation

Compilateur complet du sous-ensemble 0.1 : `tomc` (voir `docs/COMPILER.md`).

Audit du 2026-12-09 (`docs/audit/`) : 55 constats, 12 décisions proposées (DR-01 à DR-12, **non ratifiées**). Corrections faites sans nouvelle sémantique : garde de pile (TOM-RUN-007), `tomc lint` (TOM-LINT-001 à 004, dont le lint d'OD-032), labels secondaires, pilote sans shell et builds reproductibles.

## À ratifier
Opérateurs bit à bit et décalages, wrapping explicite, Option/Result manipulables (`match`, `?`), tableaux et `for`, génériques/traits/héritage, effets, aliasing, modèle d'erreur (Result seul ou exceptions), modules, ABI, GC, contrats.
