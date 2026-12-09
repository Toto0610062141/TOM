title: TOM — Guide d'implémentation pour humains et agents IA
subtitle: Gouvernance du langage, méthode de travail, règles de conduite et état d'avancement.
short: Guide d'implémentation
status: **Statut.** Les jalons T0 à T6 et T7a sont atteints : audit, baseline ratifiée, compilateur complet du sous-ensemble 0.1, puis Option/Result et entrées-sorties interactives, puis les jalons 0.2 (langage utilisable) et 0.3 (données : enum/struct, tableaux, génériques). Le jalon 0.4 (contrats) est spécifié (`spec/contracts.toml`) et implémenté. Le jalon 0.5 (modules, bibliothèque standard en TOM, traits, lambdas, égalité structurelle) est implémenté ; `tomc test` exécute la suite d'un projet. Ce guide décrit comment faire évoluer le langage et le compilateur sans perdre la cohérence obtenue.

# 1. Gouvernance

## 1.1 Qui décide

L'auteur du langage ratifie les décisions. Un agent IA ou un développeur peut **proposer** une règle, jamais la trancher seul lorsqu'elle change le comportement observable. Toute décision vit dans `spec/OPEN_DECISIONS.md` sous forme de fiche :

```text
### OD-0nn — Sujet · Blocage (LEX, PARSE, NAME, TYPE, BACK, LATER)
- Constat : sources et contradictions éventuelles
- Options
- Proposition de travail (non normative)
- Tests à créer
- Décision : [ ]   puis   [x] RATIFIÉ date — choix retenu
```

## 1.2 Préséance des sources (OD-061)

1. Décision ratifiée dans `spec/OPEN_DECISIONS.md`.
2. Fichiers de `spec/` : `grammar.ebnf`, `keywords.txt`, `operators.toml`, `types.toml`, `diagnostics.toml`, `stdlib-api.toml`, `cli.toml`.
3. Documents TOM_01 à TOM_06, générés depuis `docs/pdf_src/`.
4. Éditions antérieures, archivées dans `PDF/historique/`.

Les fichiers machine de `spec/` sont la source de vérité. Les PDF en sont la présentation humaine ; leurs tableaux (grammaire, mots-clés, priorités, diagnostics, décisions) sont extraits de `spec/` à chaque génération.

## 1.3 État des décisions

Ratifiées :

{{RATIFIED}}

Ouvertes :

{{OPEN}}

# 2. Méthode pour faire évoluer le langage

1. **Audit** : relever ce que disent les sources, leurs contradictions, et ce qui manque.
2. **Décision** : ouvrir une fiche OD avec des options et une proposition ; attendre la ratification.
3. **Spécification** : mettre à jour `spec/` (grammaire, mots-clés, types, diagnostics).
4. **Tests d'abord** : cas ACCEPT, REJECT et RUN dans le corpus concerné ; mise à jour de l'interpréteur de `scripts/fuzz_compiler.py`.
5. **Implémentation** : passe par passe, sans modifier l'AST après le parser.
6. **Vérification** : `make test`, `make sanitize`, `make fuzz`, puis contrôle des oracles par mutation si une règle d'évaluation change.
7. **Documentation** : `docs/*.md`, sources des PDF, puis `python3 scripts/build_pdfs.py build/tomc`.

# 3. Règles de conduite

- Ne jamais inventer de syntaxe ni de sémantique : une règle absente est signalée, pas devinée.
- Si deux sources se contredisent, consigner le conflit et demander un arbitrage.
- Refuser explicitement toute construction non supportée, avec un diagnostic qui le dit, plutôt que de l'interpréter approximativement.
- Diagnostics stables : un code ne change pas de sens ; le texte peut s'améliorer.
- Un test par règle, un test de non-régression par bug ; les fichiers attendus sont relus avant d'être figés.
- UNKNOWN n'est jamais PROVED. Compiler ne signifie pas « sans bug ».
- Aucune annonce de performance ou de force de jeu (Elo) sans mesure reproductible.
- Un exemple de documentation est soit compilé (vérifié par le générateur de PDF), soit marqué comme extrait.

# 4. Arborescence

```text
TOM_Developer_Kit_0.1.0/
  spec/          source de vérité (grammaire, mots-clés, opérateurs, types,
                 diagnostics, bibliothèque, CLI, décisions, statut)
  compiler/      common/ diag/ lexer/ parser/ resolver/ typecheck/
                 verifier/ backend_c11/ lint/ driver/
  runtime/       tom_runtime.h, intégré à chaque programme produit
  tools/         tomlex, tomparse, embed
  tests/         lexer/ parser/ compiler/ lint/ fmt/ accept/ reject/ blocked/
  examples/      hello, fizzbuzz, primes, collatz, allumettes, interpreteur, sybil-kernel
  scripts/       harnais, fuzzing, test différentiel, génération des PDF
  docs/          AUDIT_T0, LEXER, PARSER, COMPILER, ERRATA_PDF, milestones/,
                 pdf_src/ (sources), pdf/ (documents générés)
```

# 5. Jalons

| Jalon | Contenu | État |
|---|---|---|
| T0 | Audit : matrice des règles, contradictions | atteint |
| T1 | Baseline lexicale et syntaxique ratifiée | atteint |
| T2 | Lexer et parser, diagnostics stables | atteint |
| T3 | Resolver | atteint |
| T4 | Typage et mutabilité | atteint |
| T5 | Backend C11 et runtime | atteint |
| T6 | Conformité automatisée, fuzzing, test différentiel | atteint |
| T7a | Option/Result, `match`, `?`, entrées, arguments, hasard (jeu des allumettes) | atteint |
| 0.2 | Langage utilisable : `break`/`continue`, conversions, `pure def`, bit à bit, `tomc fmt`, manifeste | atteint |
| 0.3 | Données : `enum`/`struct`, `Array[T]`, `for`, génériques, modèle d'erreur | atteint |
| 0.4 | Contrats : `requires`/`ensures`, vérification à l'exécution, rapport `tomc check --contracts`, prouveur sûr et limité | spécifié, à implémenter |
| 0.5 | Modules, bibliothèque standard, traits | à venir |
| 0.6 | IR, LLVM, plateformes | après stabilisation de l'IR et de l'ABI |
| T7b | Tableaux et `for`, bit à bit, modules | tableaux, `for` et bit à bit faits (0.2–0.3) ; modules au jalon 0.5 |
| T8 | Backend LLVM | après stabilisation de l'IR et de l'ABI |
| T9 | Portage de SYBIL et mesures reproductibles | à venir |
| T10 | Auto-hébergement reproductible | à venir |

# 6. Prompt pour un agent de développement

```text
Tu es l'ingénieur principal du compilateur TOM. Lis spec/STATUS.md,
spec/OPEN_DECISIONS.md, docs/COMPILER.md et le présent guide.
Pour la fonctionnalité demandée : liste les décisions qu'elle exige et
celles qui sont encore ouvertes ; propose des options sans trancher ;
attends la ratification. Ensuite seulement : spec, tests, implémentation,
vérification (make test, sanitize, fuzz), documentation.
N'invente aucune règle manquante.
```

# 7. Rôle de l'humain

L'humain arbitre les compromis de langage, juge l'ergonomie, fixe les garanties attendues et vérifie que l'implémentation correspond à l'intention. L'agent rend ces choix explicites, traçables et testés.
