Tu travailles en local sur le compilateur TOM 1.6 (tomc 2.0.0), dans ce dépôt.
Objectif : améliorer les performances du backend natif x86-64
(tomc build --backend native) pour atteindre le niveau d'un bon compilateur,
afin que les programmes compilés soient rapides.

Règles :
- Suis les conventions du AGENTS.md à la racine du dépôt (code lisible, documenté
  en français, efficace, idiomatique TOM : tirer parti des avantages propres au
  langage, pas copier d'autres langages). Respecte-les strictement.
- Ne casse jamais la correction : tomc test doit rester vert, les contrats
  (requires/ensures) et le comportement des diagnostics restent inchangés.

Méthode :
1. Crée une branche dédiée et un worktree ; ne travaille jamais sur la branche
   principale. Ne fais aucun push.
2. Mesure d'abord : construis un banc de benchmarks représentatifs (boucles,
   bitboards UInt, tableaux, chaînes, récursion, I/O) et enregistre les perfs
   de référence du backend native actuel (temps d'exécution avec hyperfine,
   perf stat, taille du binaire). Compare avec --backend llvm et --backend c11
   comme points de référence. Le PGO existe (flag --no-pgo pour le couper).
3. Profile : temps de compilation par phase du compilateur, et qualité du code
   généré via tomc ir sur les benchmarks.
4. Itère par petits changements mesurables : inlining, allocation de registres,
   vectorisation, optimisations de boucles, qualité de l'IR native. Un commit par
   amélioration, message de commit en français, avec le gain mesuré dans le
   message (avant/après, exécution et compilation).
5. À chaque étape : tomc check, tomc test, rebuild des benchmarks, comparaison
   avant/après. Si un changement régresse quoi que ce soit, reviens en arrière.

Livrables attendus à mon retour :
- Les commits sur la branche dédiée, chacun avec son gain chiffré.
- Un rapport court en français : optimisations réalisées, chiffres avant/après,
  pistes restantes.
- Aucun changement sémantique du langage.

Sécurité : n'exécute que les commandes de l'allowlist (.vibe/config.toml :
tomc, git status/diff/add/commit/branch/checkout -b/stash/worktree,
cc/gcc/clang, make, perf stat, hyperfine, ./bench). Reste dans le worktree.