# Référence Mac M1 — tomc 2.0.0 (C11 et LLVM arm64)

Mesures du 2026-12-27 sur le commit `27f087b` (`Portage macOS : tomc et
backend LLVM arm64 natifs`). Ces chiffres sont la référence locale pour les
prochains jalons arm64 ; ils ne sont pas directement comparables aux mesures
Windows ou Linux.

## Machine et outils

- Mac mini Apple M1, `arm64`, macOS 27.2 (build 26B123).
- `tomc 2.0.0 (TOM 1.6, backends C11, LLVM et natif)`.
- Apple clang 21.0.0 (`clang-2100.3.34.2`), cible `arm64-apple-darwin27.2.0`.
- hyperfine 2.0.0.
- Backend LLVM : bitcodes liés par clang avec `-flto`, qui remplace
  `llvm-link-18` absent des Command Line Tools et conserve l'optimisation
  inter-modules.

## Validation de correction

```sh
make CC=clang -j4
make CC=clang test
```

Tous les groupes sont verts, y compris la parité C11/LLVM, la FFI et
l'auto-hébergement. Seul `ffi zlib` est ignoré (`libz` ou `zlib.h` absent).

Dans `zerokit/poc/`, les six harnais `spring_1d.tom` et `test_*.tom` sont
compilés puis exécutés avec `--backend c11` et `--backend llvm` : 12/12
exécutions passent. Les neuf micro-benchmarks produisent des Mach-O arm64 et
une sortie identique entre les deux backends.

## Protocole de mesure

- Temps mur du processus complet, stdout redirigé vers `/dev/null`.
- Micro-benchmarks : 3 passes hyperfine, chacune avec 1 warmup puis 5 runs.
- ZeroKit : 3 passes, chacune avec 1 warmup puis 3 runs.
- Ordre des backends et des benchs alterné d'une passe à l'autre.
- Valeur retenue : médiane des moyennes de wall-clock des 3 passes.
- Forme de commande : `hyperfine --warmup 1 --runs 5 --command-name c11
  '<bin-c11> >/dev/null' --command-name llvm '<bin-llvm> >/dev/null'`.

## Micro-benchmarks du dépôt

Médianes en millisecondes ; ratio = LLVM / C11 (plus petit est meilleur pour
les temps, ratio < 1 signifie LLVM plus rapide).

| Bench | C11 (ms) | LLVM (ms) | LLVM/C11 |
|---|---:|---:|---:|
| a_push | 6,245 | 7,803 | 1,25× |
| b_cow | 3,396 | 3,372 | 0,99× |
| c1_concat_court | 4,749 | 8,779 | 1,85× |
| c2_concat_long | 30,073 | 31,789 | 1,06× |
| d_struct | 1,693 | 3,558 | 2,10× |
| e_appels | 14,247 | 33,817 | 2,37× |
| f_zeta | 72,942 | 108,028 | 1,48× |
| g_dense | 18,020 | 32,427 | 1,80× |
| detach_repro | 1,673 | 1,720 | 1,03× |

## ZeroKit

| Bench | C11 | LLVM | LLVM/C11 |
|---|---:|---:|---:|
| perf_tampon | 1 356,700 ms | 1 385,851 ms | 1,02× |
| perf_virtuel | 7,409 ms | 8,570 ms | 1,16× |

`perf_tampon` est plus bruité : les moyennes C11 des trois passes sont
1 160,779 / 1 356,700 / 1 379,907 ms. Les ratios rapprochés de 1 sont donc à
lire comme une parité approximative, pas comme un gain établi.

## Limite du jalon

J1 est validé : C11 et LLVM produisent et exécutent de l'arm64 natif. Le
backend `--backend native` reste le générateur x86-64 historique ; le
`nativegen_arm64.c` du jalon J3 n'existe pas encore et n'entre pas dans ces
mesures.
