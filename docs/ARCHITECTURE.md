# Architecture cible de tomc

Révision 2026-12-09 (OD-055 ratifié).

TOM source → Lexer/indentation → Parser/AST → Resolver/symboles → Type checker → Contract verifier → Backend (lowering vers l'IR typée, puis C11 ou LLVM) → Runtime et bibliothèque.

- **Langage du compilateur de bootstrap : C11.** L'auto-hébergement (compilateur écrit en TOM) vient en dernier.
- Le lowering vers l'IR typée est la première étape de la passe backend : il n'y a pas de septième passe.
- En 0.1, le contract verifier est une passe identité documentée : la grammaire 0.1 n'a pas de syntaxe de contrat.
- C11 est le backend de bootstrap. LLVM vient après stabilisation de l'IR et de l'ABI.
- Chaque passe est déterministe, ne modifie pas les structures des passes précédentes et produit des diagnostics structurés (code, sévérité, position, message, aide), en sortie humaine et JSON à partir du même objet.

## État au 2026-12-09

Les six passes sont implémentées en C11 (`compiler/`), avec le pilote `compiler/driver/tomc.c` et le runtime `runtime/tom_runtime.h`, intégré au C produit. Détails : `docs/COMPILER.md`.
