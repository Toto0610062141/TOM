# Guide d'implémentation pour humain et IA

> État au 2026-12-09 : audit T0 terminé (`docs/AUDIT_T0.md`), décisions lexicales et syntaxiques ratifiées (`spec/OPEN_DECISIONS.md`). Compilateur complet du sous-ensemble 0.1 livré (`docs/COMPILER.md`) : jalons T0 à T6 atteints. Prochaines étapes possibles : Option/Result manipulables (`match`, `?`), tableaux et `for`, bit à bit (SYBIL), modules, LLVM.

## Première mission : audit, pas de code
1. Lire tous les fichiers de `spec/`.
2. Construire une matrice établi/proposé/ouvert.
3. Détecter contradictions et constructions sans sémantique.
4. Enrichir `OPEN_DECISIONS.md`.
5. Soumettre les décisions bloquantes à validation humaine.

## Ordre d'implémentation
Lexer UTF-8/indentation → parser/AST → resolver → typage → backend C11/runtime → conformité → LLVM → contrats avancés et auto-hébergement.

## Architecture six passes
Lexer, Parser, Resolver, Type checker, Contract verifier, Backend. Compilateur de bootstrap écrit en C11 (OD-055).

## Règles
- Ne pas inventer de syntaxe ni de sémantique.
- Si deux sources se contredisent, appliquer `spec/STATUS.md` (préséance) ou consigner le conflit dans `OPEN_DECISIONS.md`.
- Un test par règle et une non-régression par bug.
- Diagnostics stables : code, sévérité, position, message, aide.
- UNKNOWN n'est jamais PROVED.
- Compiler ne signifie pas prouver l'absence de tout bug.
- Pas de promesse de performance/Elo sans mesure reproductible.

## Prompt initial pour l'agent
Tu es l'ingénieur principal du compilateur TOM. Analyse tout le dépôt. Avant de coder, établis une matrice des règles établies/proposées/ouvertes, détecte les incohérences, propose un plan incrémental et une stratégie de tests. N'invente aucune règle manquante. Soumets à validation humaine toute décision qui change la sémantique observable. Après validation, implémente uniquement le lexer puis le parser du sous-ensemble défini.
