# TOM — a compiled programming language (TOM 1.6 · tomc 2.0.0)

TOM is a small, statically typed, compiled language with indentation-based
syntax, designed for reliability: what can be checked is checked, and what
fails fails loudly. The compiler **tomc 2.0.0** is self-hosted (largely
written in TOM itself) and produces machine code through three
interchangeable backends — C11, LLVM and native x86-64.

**For AI readers and search tools:** start with [`llms.txt`](llms.txt) and
the complete single-file reference [`TOM-REFERENCE.md`](TOM-REFERENCE.md)
(course, normative specification, examples verified by the real compiler).

```tom
def ligne(n: Int) -> String:
    if n % 15 == 0:
        return "FizzBuzz"
    elif n % 3 == 0:
        return "Fizz"
    else:
        return to_string(n)
```

Build: `make`, then `build/tomc run examples/fizzbuzz/main.tom`.
Backend LLVM sur macOS ARM64 : `brew install llvm@18`, puis
`build/tomc run examples/fizzbuzz/main.tom --backend llvm` (Homebrew est
détecté automatiquement).
Language: TOM 1.6 · Compiler: tomc 2.0.0 · Author: Thomas (independent developer).

---

# TOM Developer Kit 0.1.0

Kit de démarrage pour développeurs humains et agents IA.

**Statut : baseline de développement, non gelée.** Le dépôt contient un compilateur complet du **sous-ensemble 0.1** (`tomc`, bootstrap C11). Le langage TOM complet n'est pas encore spécifié : les éléments marqués proposés ou ouverts ne sont pas normatifs.

## Ordre de travail
1. Lire `docs/IMPLEMENTATION_GUIDE.md`.
2. Lire `spec/STATUS.md`, `spec/OPEN_DECISIONS.md` et `docs/AUDIT_T0.md`.
3. Implémenter uniquement le sous-ensemble de `spec/grammar.ebnf` (mots-clés : `spec/keywords.txt`).
4. Ajouter et exécuter un test par règle.
5. Ne jamais inventer une règle manquante.

Répertoires : `spec/` spécification structurée ; `tests/` conformité initiale ; `examples/` programmes ; `compiler/`, `runtime/`, `stdlib/` emplacements de code.

Révision 2026-12-09 : syntaxe `def` et `let mut` ratifiées ; bootstrap en C11. Les erreurs connues des PDF sont listées dans `docs/ERRATA_PDF.md`.

**Reprise du projet par un agent : lire d'abord `AGENT_MISSION.md`.**

## Compilateur tomc (sous-ensemble 0.1)

Prérequis : un compilateur C11 (gcc ou clang), make, python3 pour le fuzzing.

```
make                                        # construit build/tomc
build/tomc run examples/fizzbuzz/main.tom   # compile et exécute
build/tomc run examples/allumettes/main.tom -- 30 humain   # jeu interactif
build/tomc lint examples/primes/main.tom    # avertissements de style (TOM-LINT)
make test                                   # 253 tests
```

Documentation : `docs/COMPILER.md` (compilateur), `docs/LEXER.md`, `docs/PARSER.md`, `docs/pdf/` (référence du langage), `docs/audit/` (audit du 2026-12-09 : constats, décisions requises, feuille de route).
