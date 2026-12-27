# Plan de portage macOS (Mach-O) du backend natif de tomc

_Écrit sur Windows (worktree tomc-perf, perf/appels @ 1fc14ab). L'implémentation
et la validation se feront sur le Mac — rien ici ne peut être testé depuis
Windows. Ce document cite les spots exacts du code._

**NOTE (après réponse de Thomas) : son Mac est un M1 (Apple Silicon).** Le
stratégique est dans `plan-arm64-tomc.md` (backend natif arm64). Le présent
document reste la référence pour tout ce qui est Mach-O commun aux deux
architectures : préfixe `_` (§2.1), sections (§2.2), driver (§2.6), runtime
(§2.4) — et §2.3 (sondage) s'applique aussi à l'arm64. Le §2.5 (Rosetta)
correspond au jalon optionnel J2 du plan arm64.

## 0. État des lieux

Le backend natif (`compiler/backend_native/nativegen.c`, ~8 100 lignes) cible
aujourd'hui deux chemins :

- **System V ELF (Linux)** : chemin `#else` — arguments rdi/rsi/rdx/rcx,
  pas d'ombre, sret %rdi, directives ELF (`.type name, @function`,
  `.section .rodata`, `.note.GNU-stack`).
- **Win64 COFF (Windows)** : chemin `TOM_NATWIN`, défini en
  `nativegen.c:53-55` (`_WIN32 && __x86_64__`) — ombre 32 o, sret %rcx,
  directives COFF (`.def/.scl/.type 32/.endef`, `.section .rdata,"dr"`),
  sondage de pile pour cadres > 4088 o (garde Muse, `nativegen.c:1913-1939`).

Tous les `#ifdef TOM_NATWIN` (23 occurrences) sont listés par
`grep -n "TOM_NATWIN" compiler/backend_native/nativegen.c`.

**Le driver** (`compiler/driver/tomc.c`, `build_native_command` ~l. 623 et la
séquence `native_step` ~l. 595-620) fait : `cc -O2 -c -Dstatic= -Dinline= -w
runtime.c -o runtime.o` puis `cc -O2 -o exe programme.s runtime.o [links] -lm`,
avec `cc` surchargeable par `TOM_CC`. **Sur Mac (CLT installés), `cc` est clang
et sait assembler Mach-O** : le driver est quasi utilisable tel quel
(vérifier : `-lm` est un no-op accepté sur Darwin ; `-Dstatic= -Dinline=`
inoffensifs).

## 1. Ce qui est identique entre System V ELF et Mach-O x86-64

L'ABI d'appel est la même (System V AMD64) : registres d'arguments
rdi/rsi/rdx/rcx/r8/r9 + xmm, sret via %rdi caché, alignement 16 octets,
registres volatils. **Tout le code d'instructions de nativegen.c (calcul,
appels, sret, flottants) est réutilisable tel quel.** C'est la grande nouvelle :
le port est un chantier de *dialecte d'assembleur et de liaisons*, pas d'ABI.

## 2. Ce qui diffère — les 6 chantiers

### 2.1 Préfixe `_` des symboles (le piège n°1)

En Mach-O, les symboles C sont préfixés par `_` : le runtime s'appelle
`_tom_rt_init`, l'entrée C est `_main`. Dans le source assembleur, **toutes
les références externes doivent donc porter le préfixe** : `call _tom_rt_init`,
`.globl _main`, `call _printf`… Les symboles locaux (labels `.L…` et fonctions
TOM non exportées) ne changent pas, mais les fonctions TOM exportées appelées
entre modules aussi (`call _tom__module__fonction` — vérifier la convention
exacte de nommage actuelle dans `gen_export_wrapper`).

**Spot** : introduire une macro `SYM(nom)` (ou `EXT_PREFIX ""`) dans nativegen.c
utilisée à chaque émission d'étiquette globale/d'appel externe. Points durs
repérés : émission de `main` (l. 8049-8072), appels runtime
(`tom_rt_init`, `tom_rt_exit_code`, aides `extern` du prologue/épilogue —
grep `call tom_`).

### 2.2 Directives de section et de type

- `.type main, @function` : non portable cctools — sur Mach-O, se contenter de
  `.globl _main` (le type est optionnel).
- `.section .rodata` → `.section __TEXT,__rodata` (ou `__DATA,__const` ;
  clang accepte aussi `.const_data`).
- `.section .rdata,"dr"` (Win) : non concerné.
- `.note.GNU-stack` (l. ~8103, déjà `#ifndef TOM_NATWIN`) : **à exclure aussi
  sur Mach-O** — c'est la seule raison pour laquelle un simple `#else` ne
  suffit pas et qu'il faut une 3e branche.
- Chaînes rodata : `.byte` et équivalents marchent tels quels.

**Spot** : lignes ~8077-8105 de nativegen.c (bloc d'émission finale).

### 2.3 Sondage de pile

La règle actuelle : sondage page par page (patron `__chkstk`) émis si
`TOM_NATWIN` et cadre > 4088 o ; chemin ELF sans sondage (le noyau Linux étend
la pile sur faute). **Sur macOS le fil principal a aussi une page de garde** :
un `subq` unique de plusieurs pages peut la sauter → SIGSEGV, exactement le
bug Windows corrigé par `5cd1523`. Le sondage Mach-O est donc requis, même
patron.

**À vérifier sur le Mac** (impossible depuis Windows) : clang émet-il
`___chkstk_darwin` ? Depuis quelle taille de cadre ? Reproduire la méthodologie
du portage Win64 : compiler un `.c` à grand cadre avec `clang -S` et recopier
le patron exact.

**Spot** : `nativegen.c:1913-1939` (garde actuelle). Plan : remplacer
`#ifdef TOM_NATWIN` par `#if defined(TOM_NATWIN) || defined(TOM_NATMAC)` avec
`TOM_NATMAC` = `defined(__APPLE__) && defined(__x86_64__)` (l. 53), et valider
le repro `repro_r205.tom` (cadre ~21 Ko, crash attendu sans sonde) sur Mac.

### 2.4 Runtime C

`runtime.c` est compilé par `cc` sur la cible : rien à changer a priori.
Vérifier sur Mac : symboles utilisés (`monotonic_ns` → `clock_gettime` OK
sur Darwin, `stdout_write` → fwrite OK), et le `-lm` résiduel.

### 2.5 Architectures

Le Mac de Thomas : vérifier `uname -m`. Si **Apple Silicon (arm64)**, le
backend natif x86-64 ne produira que des binaires x86-64 sous Rosetta 2 —
le vrai backend arm64 est un autre chantier (registre d'état de tout le
codegen, équivalent du travail fait pour Win64). Le plan ci-dessus vaut pour
un Mac Intel, ou pour générer du x86-64 sous Rosetta sur Apple Silicon (au
prix d'une émulation lente, inutile pour la perf mais utile pour la
correction). **Décision à prendre avec Thomas selon sa machine.**

### 2.6 Assembleur et liaison

Le driver passe `programme.s` à `cc` : sur Mac, clang intégrera l'assembleur
cctools. Deux vérifications : (a) clang accepte notre syntaxe AT&T sans
`.type` ; (b) le lien `programme.s runtime.o` produit un exécutable Mach-O
sans flags supplémentaires. Si besoin : `-Wl,-e,_main` ou `-Wl,-no_pie`.

## 3. Plan d'exécution sur le Mac (proposé)

1. Installer les CLT (`xcode-select --install`), cloner TOM, `sh build/rebuild.sh`
   (zig cc absent → utiliser `clang`, vérifier `build/rebuild.sh`).
2. **Mesure de référence** : `tomc test` + `--backend c11` et `--backend llvm`
   sur les benches (le c11/LLVM doit marcher quasi tel quel sur Mac — c'est la
   référence de correction ET de perf pour le natif).
3. Brancher `TOM_NATMAC` (macro + préfixe `_` + sections + sondage), un commit
   par sous-chantier, message de commit en français avec le chiffrage.
4. Validation : corpus natif (151 attendus), repro grand cadre
   (`repro_r205.tom`), `repro-nnue.tom` côté moteur, benchs hyperfine natif vs
   c11 vs llvm.
5. Puis seulement : FFI `--link shim.c` (Metal), chantier ZeroKit couche 3.

## 4. Estimation honnête

Le 2.1-2.2 (préfixe + sections) est mécanique : quelques heures de travail
sur le Mac, guidé par `clang -S` comme oracle. Le 2.3 (sondage) est déjà
câblé, il reste à le brancher et le valider. L'inconnu principal est le
2.5 (architecture de la machine) — c'est la première question à trancher.
