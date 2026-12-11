# Benchmarks TOM 1.2 — audit de performance du runtime (copie d'audit)

Machine : VM Linux x86_64, AMD EPYC 9D25 (4 vCPU partagés, charge
concurrente d'autres chantiers pendant les mesures — chiffres bruités,
à lire en ordres de grandeur). Compilateur : tomc 1.1.2 de la copie
(`make -s` ; le binaire figé `/tmp/tomc-1.1.2` annoncé n'existait pas
sur la machine, la copie reconstruite est la baseline, version
vérifiée « tomc 1.1.2 (TOM 1.1, backends C11 et LLVM) »).
Protocole : `sh benches/run_benches.sh [c11|llvm]` — chaque bench est
compilé par `tomc build <bench>.tom --backend <b> -o <bin>`, exécuté
5 fois (temps mur `time.monotonic`, processus complet), médiane
retenue. Backend C11 : gcc -O2 (chaîne du pilote). Backend LLVM :
clang-18, runtime compilé en bitcode -O0 avec `-Dstatic= -Dinline=`
(les aides du runtime ne sont donc PAS inlinées côté LLVM, contrairement
au C11 où l'en-tête est inclus dans l'unité -O2).

## Micro-benchmarks (médiane de 5, secondes)

| Bench | Charge | C11 | LLVM | Sortie vérifiée |
|---|---|---|---|---|
| a_push | 1 000 000 × array_push owned (Array[Int]) | 0,079 | **échec** (voir §3) | 999999 |
| b_cow | 10 000 × (copie d'un tableau de 1 000 + mutation d'1 élément) | 0,0065 | 0,228 | 9990000 |
| c1_concat_court | 100 000 × concat("abc","defgh") | 0,015 | 0,072 | 800000 |
| c2_concat_long | 10 000 concaténations croissantes (chaîne finale 160 000 o) | 0,481 | 2,606 | 160000 |
| d_struct | 1 000 000 copies d'un struct à 8 champs Int | 0,0022 | 0,080 | 9000000 |
| e_appels | 10 000 000 appels feuille + fib(28) | 0,077 | 0,403 | 1495000000 / 317811 |
| f_zeta | 200 000 × chaîne de 4 zêtas sur Array[Int] de 8 éléments | 0,288 | 1,191 | 1400000 |
| g_dense | 20 000 passes × 256 produits-accumulations bornés par array_len | 0,091 | 0,392 | 80000 |

Lecture : le rapport LLVM/C11 vaut ~×4–×5 sur les boucles chaudes
(e_appels, g_dense, f_zeta) et ~×35 sur b_cow. L'écart n'est pas dans
le runtime (même code C des deux côtés) mais dans sa compilation :
bitcode runtime à -O0 et sans inlining côté LLVM (aides
`tom_add_i64`/`tom_mul_i64`/`tom_arr_at` appelées pour de vrai),
temporaires `alloca` émis dans les blocs de boucle côté llvmgen.
Voir les propositions hors périmètre dans le rapport d'audit.

## Macro-benchmark : SYBIL (~/workspace/sybil-tom, backend C11)

Compilation par le tomc de la copie : ~47 s (machine chargée).
- `sybil-tom perft 5` = 4 865 609 (exact) — temps interne du moteur :
  6 410 / 6 690 / 8 162 ms (3 runs).
- `sybil-tom perft 4` = 197 281 (exact) — 316 / 402 ms.
- UCI `go depth 6` (position initiale) : 17 547 nœuds, 383 ms
  internes, bestmove g1f3 — identique au moteur de référence.
- Backend LLVM : `perft 4` = 197 281 (exact) en 2 398 ms internes,
  soit ~×7 plus lent que le C11 — cohérent avec les micro-benches.

## §3 — Échec a_push côté LLVM (préexistant, hors runtime)

À 1 000 000 de poussées, le binaire LLVM sort en code 101 avec
TOM-RUN-007 (« pile épuisée ») ; le seuil est entre 500 000 (OK) et
700 000 (échec) poussées. Recompilé en ASan avec le garde-pile
désactivé (`-DTOM_RT_NO_STACK_GUARD` sur le runtime) :
`stack-overflow` dans `memcpy` appelé par `tom_arr_push_owned`.
Cause : llvmgen émet l'`alloca` du temporaire d'élément
(`%x3 = alloca i64`) DANS le bloc de boucle ; en LLVM, un alloca
exécuté en boucle consomme de la pile à chaque itération sans jamais
la rendre avant le retour de fonction (~16 o/itération → > 8 Mio à
~600 000 itérations). Le backend C11 déclare ses temporaires au niveau
fonction. Correctif proposé (codegen, hors périmètre de cet audit) :
hoister tous les alloca de temporaires dans le bloc d'entrée chez
llvmgen. Non corrigé ici.

## Mesures d'intégration 1.2.0 (coordinateur, 2026-12-11)

Avant = tomc 1.1.2 reconstruit depuis le commit 4793edb ; après =
tomc 1.2.0 de l'arbre (PGO actif, runtime LLVM en -O2, correctifs
detach/ir_call/llvmgen intégrés). Même protocole (médiane de 5) ;
machine toujours bruitée (runs bimodaux sous throttling), lire en
ordres de grandeur.

| Bench | C11 1.1.2 | C11 1.2.0 | LLVM 1.1.2 | LLVM 1.2.0 |
|---|---|---|---|---|
| a_push | 0,035 | 0,056 (bruit) | **échec TOM-RUN-007** | 0,062 |
| b_cow | 0,0042 | 0,0052 | 0,199 | 0,192 |
| c1_concat_court | 0,019 | 0,018 | 0,043 | 0,018 |
| c2_concat_long | 0,442 | 0,464 | 2,310 | 0,415 |
| d_struct | 0,0017 | 0,0017 | 0,0123 | 0,0023 |
| e_appels | 0,0325 | 0,0305 | 0,361 | 0,0237 |
| f_zeta | 0,160 | 0,157 | 0,678 | 0,437 |
| g_dense | 0,0551 | **0,0306** | 0,202 | 0,0415 |
| detach_repro | **SIGABRT (corruption malloc)** | 0,0016 | **SIGABRT** | 0,0019 |

Lecture : côté C11, le gain PGO se concentre sur la boucle dense
arithmétique (g_dense ×1,8) ; le reste est inchangé (sémantique
runtime identique). Côté LLVM, les gains (×2,4 à ×15) viennent du
runtime compilé en -O2 avec inlining, du patron accumulateur restauré
et du hoisting des alloca — l'écart structurel avec le C11 est
largement résorbé. detach_repro confirme le défaut de
`tom_arr_detach` en 1.1.2 (corruption de tas fatale) et sa correction.

Macro SYBIL (backend C11, sources inchangées, bench3 profondeur 6,
meilleur nps de 3) : perft 5 identique (4 865 609) en ~2 811 ms →
~2 603 ms (médianes) ; nps classique +4 % à +13 % selon la position
(startpos +53 % hors tendance, bruit) ; nps NNUE −2 % à +20 %
(kiwipete +6 %, milieu +3 %, finale +20 %, startpos plat). Nombre de
nœuds identique partout. Le gain PGO sur le moteur réel reste modeste :
la boucle chaude NNUE multiplie des éléments de tableaux, opaques
pour le prouveur (intervalles pleins, spec/pgo.md §3.2) — seuls
l'arithmétique d'indices et les accumulations bornées sont allégées.

## Fuites mémoire (mission 3)

Voir `benches/leak/` (témoins w0–w9) et le rapport d'audit : tableau
LSan C11/LLVM avant/après le correctif IR proposé, causes racines et
diffs. Reproduction : `build --emit-c` + gcc ASan pour le C11 ;
`build --backend llvm --emit-llvm` + chaîne clang-18/llvm-link-18 de
`scripts/run_conformance.sh` pour le LLVM, `ASAN_OPTIONS=detect_leaks=1`.
