# Projet « perf du backend natif tomc » — prompt complet et autonome

Tu es lancé depuis n'importe quel dossier sur le PC. Mission en deux temps :
(1) trouver ou créer le dépôt local du compilateur TOM et préparer un worktree dédié,
(2) mener le projet d'amélioration des performances du backend natif.

## Étape 1 — Localiser (ou créer) le dépôt, puis préparer le worktree
1. Localise le clone local de https://github.com/Toto0610062141/TOM : cherche dans
   %USERPROFILE% (et C:\) un dossier contenant à la fois manifest.json, compiler/
   et .git. Exemple PowerShell :
   Get-ChildItem -Path $env:USERPROFILE -Recurse -Filter manifest.json -ErrorAction SilentlyContinue | Where-Object { Test-Path (Join-Path $_.DirectoryName 'compiler') }
   Si plusieurs candidats, choisis celui dont `git remote get-url origin` contient
   Toto0610062141/TOM.
   SI AUCUN CLONE N'EXISTE : crée-le toi-même, par exemple
   git clone https://github.com/Toto0610062141/TOM %USERPROFILE%\TOM
   (ou C:\dev\TOM si le dossier C:\dev existe), puis utilise ce dossier.
   Si le clone est impossible (pas de réseau, pas de git), demande le chemin à l'utilisateur.
2. Dans ce dépôt : `git fetch origin`, puis `git worktree add ..\tomc-perf perf/backend-natif`.
   Si le worktree existe déjà : `git -C ..\tomc-perf fetch origin` puis `git -C ..\tomc-perf status`.
3. Vérifie que ..\tomc-perf contient prompt.md, AGENTS.md et .vibe\config.toml.
   La session reste attachée à son dossier de départ : travaille dans le worktree
   via des commandes explicites (`cd ..\tomc-perf && ...` ou `git -C ..\tomc-perf ...`).

## Étape 2 — Le projet : rendre le backend natif de tomc rapide
Contexte : TOM 1.6, compilateur tomc 2.0.0. Backends : c11, llvm, native (x86-64).
Objectif : atteindre le niveau d'un bon compilateur pour que les programmes compilés
soient rapides (le moteur d'échecs Candide en bénéficiera directement : bitboards,
génération de coups, recherche alpha-bêta).

Règles :
- Suis AGENTS.md du worktree : code lisible, documenté en français, efficace,
  idiomatique TOM (tirer parti des avantages propres au langage, pas copier ailleurs).
- Correction intouchable : tomc test vert à chaque étape, contrats (requires/ensures)
  et diagnostics inchangés, aucun changement sémantique du langage.

Méthode :
1. Mesure : banc de benchmarks (dossier benches/ du dépôt + programmes représentatifs :
   boucles, bitboards UInt, tableaux, chaînes, récursion, I/O). Perfs de référence du
   backend native actuel : tomc build --backend native, exécution avec hyperfine,
   perf stat, taille du binaire. Références : --backend llvm et --backend c11.
   PGO disponible (flag --no-pgo pour le couper).
2. Profile : temps de compilation par phase, qualité du code généré via tomc ir.
3. Itère par petits changements mesurables (inlining, allocation de registres,
   vectorisation, optimisations de boucles, qualité de l'IR native) : un commit par
   optimisation, message de commit en français, gain chiffré avant/après dans le message.
4. À chaque étape : tomc check, tomc test, rebuild des benchmarks, comparaison avant/après.
   Rollback immédiat en cas de régression.

Livrables à la fin :
- Commits sur perf/backend-natif, chacun avec son gain chiffré.
- Rapport court en français : optimisations réalisées, chiffres avant/après, pistes restantes.

Sécurité :
- Shell : uniquement l'allowlist de .vibe/config.toml (tomc, git status/diff/log/fetch/pull/
  clone/add/commit/branch/checkout -b/stash/worktree, cc/gcc/clang, make, perf stat, hyperfine,
  ./bench).
- Jamais de push. Travail uniquement dans le worktree ..\tomc-perf.