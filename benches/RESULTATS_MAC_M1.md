# Référence Mac M1 — tomc 2.0.0 (C11 et LLVM 18 arm64, sans LTO)

Mesures du 2026-12-27 sur la branche `vibe/llvm18-consolidation`. Le
compilateur mesuré est celui de `fd3aba5` (`Compilateur : consolider LLVM 18
sur macOS arm64`). La tête au moment des mesures est `265b89b`, qui reprend
le commit ChatIA `affe0c4` dans `chatia/` sans modifier le compilateur,
ZeroKit ni les benchmarks.

Cette baseline remplace celle de `c5ea107`, établie avec Apple clang 21 et
`-flto`. Elle est la référence locale pour les prochains jalons arm64 ; ses
chiffres ne sont pas directement comparables aux mesures Windows ou Linux.

## Machine et outils

- Mac mini Apple M1, `arm64`, macOS 27.2 (build 26B123).
- `tomc 2.0.0 (TOM 1.6, backends C11, LLVM et natif)`.
- Backend C11 : Apple clang 21.0.0 (`clang-2100.3.34.2`) via `cc`, cible
  `arm64-apple-darwin27.2.0`.
- Backend LLVM : Homebrew LLVM 18.1.8, `clang-18` et `llvm-link` de
  `/opt/homebrew/opt/llvm@18/bin`, cible `arm64-apple-darwin27.2.0`.
  Les bitcodes sont liés par `llvm-link`, sans `-flto`.
- hyperfine 2.0.0.

## Validation de correction

`make test` termine avec le code 0. Les validations séparées du test macOS,
de PGO et de zlib sont également vertes.

| Suite | Résultat |
|---|---:|
| lexer / parser / compilateur | 67 / 125 / 337 PASS |
| modules / stdlib C11-LLVM | 13 / 98 PASS |
| macOS LLVM dédié | 13 PASS |
| `tomc test` / contrats / IR / Optimizer | 3 / 61 / 39 / 13 PASS |
| parité C11-LLVM / ZÊTA | 42 / 19 PASS |
| FFI / exports FFI / zlib C11-LLVM | 36 / 8 / 2 PASS |
| lint / format / outillage / manifeste | 17 / 58 / 370 / 15 PASS |
| auto-hébergement | 41 PASS |
| PGO séparé | 22 PASS |
| zlib séparé | 2 PASS |
| ZeroKit, sept harnais × C11/LLVM | 14 PASS |

Le point fixe de l'auto-hébergement est vérifié (`stage2.c` ≡ `stage3.c`,
SHA-256 `316e8d22ea9ff4718bb71c19738bf1bf072bcdbf90cce574e34f9b557497a756`).
Le détail de l'implémentation et de ces validations figure dans
`docs/milestones/macos-llvm-arm64.md`.

Les 11 benchmarks ont été reconstruits avec ce `tomc` pour chacun des deux
backends : les 22 exécutables sont des Mach-O 64 bits arm64 et s'exécutent
avec le code de sortie 0. Les sorties des neuf micro-benchmarks sont
identiques octet pour octet entre C11 et LLVM. `perf_tampon` et
`perf_virtuel` affichent leurs propres durées : après normalisation des seuls
champs `<nombre> ms`, leurs sorties sont également identiques.

## Protocole de mesure

- Temps mur du processus complet, stdout redirigé vers `/dev/null`.
- Micro-benchmarks : 3 passes hyperfine, chacune avec 1 warmup puis 5 runs.
- ZeroKit : 3 passes, chacune avec 1 warmup puis 3 runs.
- À chaque passe paire, l'ordre des benchmarks et celui des backends sont
  inversés ; à la passe impaire suivante, l'ordre initial est rétabli.
- Valeur retenue : médiane des moyennes `time_wall_clock` des 3 passes.
- Forme de commande :

```sh
hyperfine --warmup 1 --runs 5 --command-name c11 '<bin-c11> >/dev/null' \
  --command-name llvm '<bin-llvm> >/dev/null'
```

Les 33 passes JSON ont été relues : nombre de mesures conforme et aucun code
de sortie non nul. Les artefacts de cette exécution locale sont dans
`/tmp/tom-benches-m1-llvm18/`.

## Micro-benchmarks du dépôt

Médianes en millisecondes ; ratio = LLVM / C11. Pour les temps, un ratio
inférieur à 1 signifie que LLVM est plus rapide.

| Bench | C11 (ms) | LLVM 18 (ms) | LLVM/C11 |
|---|---:|---:|---:|
| a_push | 5,533 | 6,748 | 1,22× |
| b_cow | 3,064 | 3,063 | 1,00× |
| c1_concat_court | 4,368 | 7,321 | 1,68× |
| c2_concat_long | 28,728 | 31,235 | 1,09× |
| d_struct | 1,615 | 1,684 | 1,04× |
| e_appels | 13,262 | 10,229 | 0,77× |
| f_zeta | 69,661 | 73,770 | 1,06× |
| g_dense | 17,025 | 17,048 | 1,00× |
| detach_repro | 1,602 | 1,662 | 1,04× |

LLVM 18 réduit le temps de `e_appels` d'environ 23 %. Il est en parité
apparente sur `b_cow` et `g_dense`, mais plus lent sur `c1_concat_court`
(environ +68 %) et `a_push` (environ +22 %). Ces écarts décrivent cette
toolchain sans LTO ; ils ne constituent pas un gain général du backend LLVM.

## ZeroKit

| Bench | C11 | LLVM 18 | LLVM/C11 |
|---|---:|---:|---:|
| perf_tampon | 1 163,669 ms | 1 175,748 ms | 1,01× |
| perf_virtuel | 6,897 ms | 7,036 ms | 1,02× |

Moyennes des trois passes, dans l'ordre chronologique :

| Bench | C11 (ms) | LLVM 18 (ms) |
|---|---|---|
| perf_tampon | 1 163,661 / 1 163,669 / 1 166,843 | 1 165,051 / 1 175,748 / 1 180,431 |
| perf_virtuel | 6,762 / 6,945 / 6,897 | 7,030 / 7,122 / 7,036 |

Les moyennes LLVM de `perf_tampon` s'étagent sur environ 15 ms. Les ratios
proches de 1 sont donc à lire comme une parité approximative, pas comme une
différence établie.

## Limite du jalon

J1 est validé : C11 et LLVM 18 produisent et exécutent de l'arm64 natif sur
M1. J2 sous Rosetta a été sauté. Au moment de ces mesures, le backend
`--backend native` était le générateur x86-64 historique et
`nativegen_arm64.c` n'existait pas encore. Le socle J3 ajouté ultérieurement
n'entre pas dans ces mesures.
