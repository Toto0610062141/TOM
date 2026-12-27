# Portage macOS ARM64 du backend LLVM (OD-102)

Date de validation : 2026-12-27.

## Périmètre

OD-102 ajoute au backend `--backend llvm` une cible macOS ARM64 avec
LLVM 18.1.8. Le langage TOM 1.6, la TOM-IR et le backend C11 restent
inchangés ; le backend C11 demeure le défaut. OD-102 ne modifie pas le
backend `--backend native` ; son socle macOS arm64 ultérieur (J3) est décrit
dans `docs/milestones/native-arm64-j3.md`.

La cible Linux x86-64 du backend LLVM conserve son triple, son data
layout et sa chaîne `llvm-link-18` historiques.

## Environnement validé

- macOS 27.2 sur Apple Silicon (`arm64`) ;
- compilateur C du bootstrap : Apple clang 21.0.0 ;
- LLVM 18.1.8 Homebrew (`clang-18`, `llvm-link`) ;
- Homebrew 7.0.22 après mise à jour depuis 5.1.5, qui ne reconnaissait
  pas macOS 27. L'installation a aussi mis à jour `lz4`, `xz` et
  `zstd`, puis exécuté le nettoyage automatique de Homebrew.

## Implémentation

1. **Détection des outils.** Le pilote cherche `clang-18` et
   `llvm-link-18` dans `PATH`. Sous macOS seulement, il essaie ensuite
   `/opt/homebrew/opt/llvm@18/bin` et
   `/usr/local/opt/llvm@18/bin`. Le `llvm-link` non suffixé n'est
   accepté que dans ces préfixes versionnés. Tout échec reste
   TOM-BUILD-004, code de sortie 3.
2. **Cible native.** Sous macOS, l'émetteur n'impose plus le triple ni
   le data layout Linux x86-64. Clang 18 choisit la cible et le data
   layout natifs pour le runtime, le programme et la liaison. Seul
   l'avertissement de normalisation `override-module` est désactivé.
3. **ABI AAPCS64.** L'oracle
   `clang-18 -O2 -emit-llvm -S -Dstatic= -Dinline= -w` sur
   `runtime/tom_runtime.h` établit les signatures suivantes :
   - `stdin_read_line`, `parse_int`, `parse_float`, `read_file`,
     `read_file_text`, `string_from_bytes` et `list_dir` rendent leur
     résultat de 24 octets par pointeur caché, avec `sret` à la
     déclaration et à l'appel ;
   - `tom_b_arg` rend `[2 x i64]` pour `Option[String]`, puis la valeur
     TOM est rechargée depuis ce type coercé.
4. **Mach-O reproductible.** Pour un exécutable, la liaison utilise un
   nom temporaire fixe puis installe le résultat sous le nom demandé :
   l'UUID et la signature ad hoc ne dépendent plus du nom de sortie.
   Une bibliothèque `--shared` est liée directement sous son nom final,
   afin que son `install name` ne pointe pas vers le fichier temporaire.
5. **Tests macOS.** `scripts/run_macos_llvm_tests.sh` vérifie la
   détection Homebrew hors `PATH`, l'absence de cible Linux imposée,
   l'absence d'avertissement de triple, l'architecture Mach-O ARM64,
   l'exécution, la reproductibilité sous deux noms de sortie, les
   signatures `sret`/`[2 x i64]` dans l'IR et l'exécution d'une sonde
   ABI utilisant `arg` et `parse_int`.
6. **zlib sur macOS.** Le harnais utilise désormais `libz.tbd` et
   `zlib.h` du SDK obtenu par `xcrun --show-sdk-path`, au lieu des
   chemins Linux codés en dur.

## Résultats

`make test` : exit 0.

| Suite | Résultat |
|---|---:|
| lexer | 67 PASS |
| parser | 125 PASS |
| compilateur | 337 PASS |
| modules | 13 PASS |
| stdlib C11/LLVM | 98 PASS |
| macOS LLVM dédié | 13 PASS |
| `tomc test` | 3 PASS |
| contrats | 61 PASS |
| IR | 39 PASS |
| Optimizer | 13 PASS |
| parité C11/LLVM | 42 PASS |
| ZÊTA | 19 PASS |
| FFI | 36 PASS |
| exports FFI | 8 PASS |
| zlib C11/LLVM | 2 PASS |
| lint | 17 PASS |
| format | 58 PASS |
| outillage | 370 PASS |
| manifeste | 15 PASS |
| auto-hébergement | 41 PASS |

Validations séparées :

- PGO : 22 PASS, 0 FAIL ;
- zlib : 2 PASS, 0 FAIL ;
- test macOS dédié : 13 PASS, 0 FAIL ;
- ZeroKit : 14 PASS, 0 FAIL — les sept harnais `spring_1d.tom` et
  `test_*.tom` de `zerokit/poc/`, compilés puis exécutés avec chacun des
  backends C11 et LLVM, y compris `test_text_selection.tom` ;
- point fixe de l'auto-hébergement :
  `stage2.c` ≡ `stage3.c`, SHA-256
  `316e8d22ea9ff4718bb71c19738bf1bf072bcdbf90cce574e34f9b557497a756`.

## Limites

- Validation sur macOS ARM64 uniquement ; macOS Intel n'est pas validé.
- Le backend natif `--backend native` n'est pas modifié par OD-102 ; le
  socle J3 ajouté séparément ne fait pas partie de ce jalon.
- Les benchmarks `benches/RESULTATS_MAC_M1.md` ne font pas partie de ce
  correctif ; la baseline a été réactualisée séparément sur LLVM 18 sans
  LTO (`8f623de`). Une comparaison LTO ultérieure reste une expérience
  séparée.
- Les sources Markdown de documentation sont mises à jour, mais les PDF
  n'ont pas été régénérés : `reportlab` n'est pas installé sur cette
  machine.

## Fichiers modifiés

- `compiler/backend_llvm/llvmgen.c` : cible macOS, ABI AAPCS64 et
  signatures `sret`/`[2 x i64]`.
- `compiler/driver/tomc.c` : détection Homebrew, chaîne LLVM 18,
  reproductibilité Mach-O et `install name` partagé.
- `Makefile` : test macOS dans `make test`.
- `scripts/run_macos_llvm_tests.sh` : nouveau test de régression.
- `scripts/run_ffi_zlib_tests.sh` : SDK macOS.
- `scripts/check_keywords.sh`, `scripts/run_lexer_tests.sh` : portabilité
  Bash 3.2 et `mktemp` BSD.
- `spec/OPEN_DECISIONS.md` : OD-102.
- `spec/STATUS.md`, `spec/cli.toml`, `spec/diagnostics.toml`,
  `docs/COMPILER.md`, `docs/BOOTSTRAP.md`, `README.md`,
  `docs/pdf_src/TOM_04_Architecture_Compilateur.md` et
  `TOM-REFERENCE.md` : documentation et spécification.
