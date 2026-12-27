# Socle du backend natif macOS ARM64 — J3

Date de validation : 2026-12-27.

## Périmètre

J3 ajoute `compiler/backend_native/nativegen_arm64.c`, un générateur distinct
du `nativegen.c` x86-64. Il consomme le même `TomIrModule`, après PGO et TOM
Optimizer, et émet de l'assembleur AArch64 pour macOS. Le pilote choisit ce
générateur uniquement sous macOS arm64 (`__aarch64__` ou `__arm64__`) ; les
autres plateformes conservent le générateur historique.

Le socle couvre :

- les fonctions qui prennent zéro à huit paramètres `Int` et rendent `Int` ;
- les constantes `Int`/`Bool`, emplacements, copies, chargements et stores ;
- les appels TOM directs, y compris récursifs, avec arguments dans x0–x7 ;
- `iadd`, `isub`, `imul`, `idiv`, `imod`, `ineg` via les aides du runtime ;
- les formes `n` prouvées par PGO, émises par les instructions AArch64 ;
- `cmp` ordonné sur `Int`, `eq` sur `Int`/`Bool`, `not` sur `Bool`, `br`,
  `cbr`, `ret` et `unreachable` ;
- le point d'entrée C `_main`, `tom_rt_init` et `tom_rt_exit_code`.

Toute autre forme est refusée par **TOM-BUILD-006**, code 3. Il n'y a aucun
repli silencieux vers C11 ou LLVM.

## Implémentation

1. **Cadre simple et borné.** Chaque nom IR reçoit un emplacement de huit
   octets, dans l'ordre stable de première rencontre. Une fonction est limitée
   à 256 emplacements, soit 2 048 octets de variables locales au maximum.
   Le prologue utilise `stp x29, x30, [sp, #-16]!`, puis aligne la zone
   locale sur 16 octets ; l'épilogue restaure `sp` depuis `x29` avant
   `ldp x29, x30, [sp], #16`.
2. **AAPCS64 socle.** Les paramètres et arguments utilisent x0–x7. L'arité et
   la signature Int de chaque cible sont revérifiées avant l'appel. Les
   opérations rechargent leurs opérandes depuis la pile et rangent leur
   résultat ; J3 ne tente ni forwarding ni classification d'agrégats. Les
   constantes Int64 sont construites par `movz`/`movk`, y compris les valeurs
   négatives et `INT64_MIN`.
3. **Sémantique du runtime.** L'arithmétique ordinaire appelle les mêmes
   `tom_*_i64` que C11/LLVM avec la position source, préservant les diagnostics
   TOM-RUN-001/002. Seules les formes `n` déjà prouvées par PGO sont émises
   directement (`add`, `sub`, `mul`, `sdiv`, `msub`, `neg`).
4. **Mach-O Darwin.** Les symboles sont préfixés par `_`, les sections sont
   `__TEXT,__text,regular,pure_instructions` et `__TEXT,__const`. Les labels
   de branches utilisent la forme assembleur-locale `L…` exigée par `cbz`.
   Chaque `cbz` ne vise qu'un trampoline local `Ltom_j3_skip_…` ; les blocs
   sont ensuite atteints par `b`, sans porter la limite d'environ 1 Mio de
   l'instruction conditionnelle. Le chemin source est émis en octets puis
   adressé par `adrp`/`add @PAGEOFF`.
   Les directives ELF `.type` et `.note.GNU-stack` ne sont pas émises.
   Pour que l'UUID et la signature ad hoc ne dépendent pas du nom demandé,
   l'exécutable est lié sous le nom temporaire fixe `programme`, puis copié
   vers sa destination en conservant son mode exécutable.
5. **Runtime sans communs suralignés.** Sous macOS arm64 seulement, sa
   compilation ajoute `-fno-common` : les globales exposées par `-Dstatic=`
   ne provoquent plus l'avertissement Darwin sur `__DATA,__common`. La
   commande normalisée du manifeste contient le même drapeau.
6. **Déterminisme.** L'ordre des fonctions, blocs, slots et octets ne dépend
   que de l'IR et du chemin source. Deux builds sous des noms de sortie
   différents produisent le même assembleur et le même binaire Mach-O.

## Validation

Build avec les avertissements du projet traités comme erreurs :

```sh
make CC=clang -j4
```

Harnais dédié :

```sh
sh scripts/run_macos_native_arm64_tests.sh build/tomc
```

Résultat : **13 PASS, 0 FAIL**. Il est branché dans `make test` et affiche
`SKIP` hors macOS arm64 ou si LLVM 18 Homebrew, requis pour l'oracle LLVM,
est absent.

La validation complète `make CC=clang test` termine avec **exit 0**, y compris
contrats 61/61, parité 42/42, lint 17/17, outillage 370/370 et
auto-hébergement 41/41. Le point fixe reste `stage2.c` ≡ `stage3.c`, SHA-256
`316e8d22ea9ff4718bb71c19738bf1bf072bcdbf90cce574e34f9b557497a756`.
Le journal de la version avec correctifs de revue est
`/tmp/j3-review-make-test.log`. Les validations séparées sur le binaire final
sont également vertes : **PGO 22/22, zlib 2/2 et ZeroKit 14/14**.

| Vérification | Oracle |
|---|---:|
| retour de constante | 42 |
| huit paramètres | 36 |
| boucle et branchements | 6 |
| opérations, `eq`/`!=` Bool, `not`, formes PGO | 10 |
| division et modulo négatifs | 8 |
| récursion `fib(10)` | 55 |
| débordement `INT64_MAX + 1` | 101, TOM-RUN-001 |
| `INT64_MIN / -1` | 101, TOM-RUN-001 |
| `INT64_MIN % -1` | 0 |
| `main` rend `-1` | 101, TOM-RUN-004 |
| chaîne hors socle | TOM-BUILD-006 |
| déterminisme et patrons AArch64/Mach-O | assembleur et binaire identiques |
| gardes IR : valide, virgule finale, mauvaise arité | 3/3 |

Pour chacun des dix programmes exécutables, le harnais compare C11, LLVM,
natif par défaut et natif `--no-pgo --no-opt` : code de sortie, stdout et
stderr doivent être identiques. Il vérifie aussi que chaque binaire natif est
un `Mach-O 64-bit executable arm64` et que le lieur n'émet aucun avertissement.
Le harnais C `tests/native_arm64/gardes.c` appelle directement le générateur
pour vérifier l'acceptation d'un module valide et le refus d'une virgule
finale ou d'une arité invalide, formes qu'une source TOM valide ne produit pas.

Une matrice différentielle complémentaire de 12 programmes × 2 modes × 3
backends a également terminé sans divergence, ainsi que les contrôles de
refus hors socle et de déterminisme. Ses artefacts locaux sont dans
`/tmp/tom-j3-probes/matrix/`.

## Limites

- J4 reste à faire pour les structs, Option/Result, tableaux et la
  classification AAPCS64 des agrégats ; J5 pour les flottants, fermetures,
  égalité profonde et aides par type.
- Les chaînes, UInt/Float, types utilisateur, FFI, exports, fermetures et
  retain/release sont refusés en J3.
- Huit paramètres, 256 emplacements et 127 caractères pour un nom de cible
  sont des bornes assumées du socle, pas des limites définitives du backend.
  Les `cbz` passent par des trampolines locaux ; les sauts `b` vers les blocs
  conservent leur portée architecturale de ±128 Mio.
- Validation sur macOS arm64 uniquement. Aucune parité de performance du
  backend natif arm64 n'est revendiquée à ce jalon ; la baseline C11/LLVM
  reste `benches/RESULTATS_MAC_M1.md` (`8f623de`).

## Fichiers ajoutés ou modifiés

- `compiler/backend_native/nativegen_arm64.c`, `.h` : générateur J3.
- `compiler/driver/tomc.c` : sélection d'architecture, liaison reproductible,
  `-fno-common`, aide CLI.
- `Makefile` : source, dépendance et harnais J3.
- `scripts/run_macos_native_arm64_tests.sh` et `tests/native_arm64/` :
  non-régression différentielle.
- `spec/STATUS.md`, `spec/cli.toml`, `TOM-REFERENCE.md`, `docs/COMPILER.md`,
  `docs/BOOTSTRAP.md` : périmètre courant et limites.
