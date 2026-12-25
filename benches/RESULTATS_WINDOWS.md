# Benchmarks TOM — backend natif sous Windows (baseline du portage Win64)

Machine : PC Windows 11 x86-64 (session Vibe Desktop). Compilateur :
tomc 2.0.0 reconstruit depuis `perf/backend-natif` après le portage
Win64 du backend natif (`compiler/backend_native/nativegen.c`,
branche `#ifdef TOM_NATWIN` — directives COFF + convention d'appel
Windows x64, règles vérifiées empiriquement contre `zig cc -S`).
Chaîne d'outils : `zig cc` (wrapper `build/bin/cc.exe`). Protocole :
`tomc build <bench>.tom --backend <b> -o <exe>`, 5 exécutions,
médiane du temps mur (processus complet, `time.monotonic`).

## Micro-benchmarks (médiane de 5, secondes)

| Bench | Charge | natif | C11 | natif/C11 | Sortie vérifiée |
|---|---|---|---|---|---|
| a_push | 1 000 000 × array_push owned (Array[Int]) | 0,047 | 0,047 | 1,00× | identique |
| b_cow | 10 000 × (copie tableau 1 000 + mutation) | 0,016 | 0,016 | 1,00× | identique |
| c1_concat_court | 100 000 × concat("abc","defgh") | 0,032 | 0,031 | 1,03× | identique |
| c2_concat_long | 10 000 concaténations croissantes | 0,125 | 0,032 | **3,91×** | identique |
| d_struct | 1 000 000 copies de struct 8 champs | 0,032 | 0,016 | 2,00× | identique |
| e_appels | 10 000 000 appels feuille + fib(28) | 0,187 | 0,031 | **6,03×** | identique |
| f_zeta | 200 000 × chaîne de 4 zêtas | 0,391 | 0,219 | 1,79× | identique |
| g_dense | 20 000 passes × 256 produits-accumulations | 0,187 | 0,047 | **3,98×** | identique |
| detach_repro | détachements de tableaux | 0,016 | 0,016 | 1,00× | identique |

Lecture : le backend natif est fonctionnel sous Windows (sorties
identiques au C11 sur tout le corpus) mais **1× à 6× plus lent**.
Cause structurelle, visible dans l'assembleur produit
(`tomc build --backend native --emit-asm`) : chaque valeur de l'IR
vit dans un slot de pile et chaque opération recharge/stocke par
`%rbp` — **aucune allocation de registres**, calqué sur le modèle
`alloca` du backend LLVM. C'est le chantier d'optimisation prioritaire
(e_appels et g_dense, boucles chaudes, sont les plus pénalisés).

## Corpus de correction (backend natif, Windows)

- `tests/compiler` : 146/146 cas RUN applicables PASS (sorties,
  stderr et codes de sortie identiques aux `.expected`).
- Exceptions préexistantes, **identiques avec le backend C11 sous
  Windows** (donc hors portage) :
  - X110 : chemin `/tmp/...` codé en dur dans le test (inexistant
    sous Windows) ;
  - X025 : le garde-pile du runtime est POSIX-only
    (`__unix__ || __APPLE__` dans `runtime/tom_runtime.h`) — les
    deux backends meurent en 0xC00000FD au lieu de TOM-RUN-007.
- Suite `run_compiler_tests.sh` : 20 PASS / 317 FAIL **avant et après**
  le portage (A/B par stash) — les échecs sont environnementaux
  (fichiers `.expected` en CRLF à la checkout Windows vs sortie LF
  de tomc ; `clang-18` absent pour les configurations LLVM ;
  `select()` de `joueur_allumettes.py` incompatible Windows).

## Pistes d'optimisation (par ordre de gain attendu)

1. **Allocation de registres** dans le codegen natif (les valeurs
   chaudes des boucles resteraient en registres au lieu de slots
   pile) — le plus gros gisement (e_appels 6×, g_dense 4×).
2. Formes natives PGO déjà pliées en instructions directes :
   étendre aux comparaisons de boucle et incrémentations.
3. Réduire les allers-retours pile des temporaires de calcul
   (fusion des séquences `movq slot→reg, op, reg→slot`).

## Optimisations réalisées

### 1. Arithmétique vérifiée inlinée (commit « Backend natif : inline de l'arithmétique vérifiée »)

`emit_checked` (nativegen.c) émettait un `call` vers les helpers
runtime (`tom_add_i64`, `tom_sub_i64`, `tom_mul_i64`, `tom_div_i64`,
`tom_mod_i64`, `tom_neg_i64` et variantes UInt) pour **chaque**
opération arithmétique — alors que le backend C11 obtient le même
inlining gratuitement via `static inline` + `-O2`. Désormais le
chemin chaud est émis en ligne (drapeau matériel de débordement :
`jo` signé / `jc` non signé, `idivq`/`divq` avec gardes explicites
b==0 et INT64_MIN/-1) et la **branche froide** renvoie vers le
helper runtime, atteint uniquement en cas de débordement réel :
le diagnostic (TOM-RUN-001/002, message, position) est strictement
identique.

Mesure A/B entrelacée (ancien/nouveau compilateur alternés, médiane
de 5 runs, 3 répétitions, même session machine) :

| Bench | avant | après | gain |
|---|---|---|---|
| e_appels | 0,120–0,128 s | 0,087–0,099 s | **1,3–1,5×** |
| d_struct | 0,026 s | 0,022 s | 1,2× |
| g_dense | 0,097–0,101 s | 0,091–0,099 s | 1,03–1,10× |
| b_cow | 0,012 s | 0,010 s | 1,16× |
| autres (a_push, c1, c2, f_zeta, detach) | — | — | neutres (± bruit) |

Correction : corpus natif A/B identique avant/après (151 PASS,
3 échecs environnementaux préexistants : X025, X110, M005 — ce
dernier code `/tmp/tom_m005.txt` en dur, échec identique en C11) ;
suite `run_compiler_tests.sh` : 20 PASS / 317 FAIL, baseline
préexistant inchangé ; 9/9 benches, sorties identiques au C11.

### 2. retain/release/at des tableaux et chaînes inlinés (commit « Backend natif : inline des helpers de comptage de références et d'accès tableau »)

Chaque lecture `a[i]` coûtait trois appels runtime (`tom_arr_retain`,
`tom_arr_at`, `tom_arr_release`) et chaque retain/release de String ou
Array un appel — alors que le backend C11 inline ces helpers
(`static inline` + -O2). Désormais :

- `emit_inline_retain` : null ou compteur immortel → rien, sinon
  `ref++` en ligne (champ `ref` à l'offset 0 des deux en-têtes) ;
- `emit_inline_release` : null/immortel → rien, `ref > 1` → `ref--`
  en ligne, `ref == 1` → appel au vrai helper (qui libère) ;
- `emit_inline_arr_at` (`get.index`/`set.index`) : gardes identiques
  (a nul, i < 0, i >= len → branche froide vers le vrai helper qui
  porte TOM-RUN-008), chemin chaud = `data + i*elem_size` dans %rax.

Sémantique identique par construction (mêmes opérations, même ordre,
mêmes conditions) ; seuls les coûts d'appel disparaissent du chemin
chaud. Mesure A/B ciblée (binaires alternés, 15 paires, médiane,
2 répétitions) :

| Bench | avant | après | gain |
|---|---|---|---|
| g_dense | 0,093–0,103 s | 0,069–0,073 s | **1,34–1,42×** |
| f_zeta | 0,307–0,310 s | 0,253–0,257 s | **1,20–1,22×** |
| a_push, b_cow, c2, d_struct, e_appels | — | — | neutres (± 1,5 %) |

Correction : corpus natif 151 PASS / 3 échecs préexistants
identiques ; suite compiler 20/317 inchangée ; sorties des benches
identiques.

### 3. Élimination des copies load/store par redirection de slot (commit « Backend natif : suppression des copies load/store redondantes »)

L'IR est une machine load/store : chaque accès à une variable `%sN`
passe par une copie slot→slot (`%t = load %s` puis `store %s, %t`).
La pré-passe `scan_copy_patterns` (nativegen.c, même indexation
globale que les patrons accumulateur/constructeur) supprime ces
copies par **redirection de slot** (le `Val` du temporaire partage le
`disp` de la variable), avec deux règles de sûreté :

- **Règle A (aliasing de load)** : `%t = load %s` est supprimé quand
  tous les usages de %t sont dans le même bloc, après le load, sans
  `store %s` entre les deux, et %t n'est jamais cible de store.
  Entre le point de load et un usage l'exécution est linéaire dans
  le bloc (terminateurs en fin de bloc) : le slot n'y est pas modifié.
- **Règle B (fusion def + store)** : `%t = <définisseur>` immédiatement
  suivi de `store %s1, %t`, %t sans autre usage : le définisseur écrit
  son résultat directement dans le slot cible, le store est supprimé
  (tout définisseur sauf `alloc` et `make.*`).

Toute instruction déjà marquée par les patrons accumulateur ou
constructeur dans la fenêtre de sûreté fait échouer la candidate.
Mesure A/B ciblée (binaires alternés, 15 paires, médiane, 2 passes) :

| Bench | avant | après | gain |
|---|---|---|---|
| d_struct | 0,040 s | 0,022 s | **1,75–1,82×** |
| e_appels | 0,117–0,256 s | 0,085–0,171 s | **1,38–1,50×** |
| g_dense | 0,086–0,109 s | 0,072–0,088 s | **1,20–1,25×** |
| b_cow | 0,023 s | 0,020 s | 1,17× |
| autres | — | — | neutres (± 2 %) |

Correction : corpus natif 151 PASS / 3 échecs préexistants
identiques ; suite compiler 20/317 inchangée ; sorties identiques.

### État cumulé (natif/C11, médiane de 5, après les 3 optimisations)

a_push 1,23× · b_cow 1,18× · c1 1,59× · c2_concat_long **4,13×** ·
d_struct 1,45× · e_appels 2,67× · f_zeta 1,44× · g_dense 2,31× ·
detach 1,26× (baseline du portage : 1,00 / 1,00 / 1,03 / 3,91 /
2,00 / 6,03 / 1,79 / 3,98 / 1,00). Reste à attaquer :
c2_concat_long (concaténations de chaînes — appels runtime non
inlinés type `tom_b_concat`), puis les constantes matérialisées en
slot dans les boucles (`movabsq` + store à chaque itération).

### 4. Littéraux String en objets statiques immortels (commit « Backend natif : littéraux String en objets statiques immortels (rodata) »)

L'ancien code évaluait chaque littéral par `tom_str_lit` (malloc +
memcpy à chaque évaluation, y compris en boucle) avec un compteur
immortel jamais libéré : **fuite non bornée** (330 Ko/exécution sur
c2). `rodata_str_obj` émet l'objet complet en .rodata (en-tête
ref = -1/len, octets, nul terminal — le contrat de la macro TOM_STR
du C11) et le cas `const` String se réduit à `leaq` + store.

- c1_concat_court : **+77 %** (0,041 → 0,023 s, A/B apparié stable) ;
- c2_concat_long : **parité avec C11** (0,125 vs 0,126 s en entrelacé,
  ratio 0,993) — l'ancien code mesurait parfois 4× plus vite que C11
  après échauffement : investigation par comptage de défauts de page
  (GetProcessMemoryInfo) a montré que cet écart venait de la fuite
  (réchauffement de la réutilisation de pages Windows aux runs
  suivants) ; à froid ancien et nouveau code sont à parité ;
- correction de la fuite : mémoire constante quel que soit le nombre
  d'évaluations du littéral, comme C11.

⚠️ **Leçon de mesure (Windows)** : les défauts de page de ces binaires
sont bimodaux (~1,2K vs ~54K selon l'état de la liste standby), avec
des temps 0,03 s vs 0,13 s qui dérivent entre sessions. Tout ratio
« stable » dans une session peut être un artefact d'état système :
toujours comparer en A/B entrelacé run par run, jamais entre sessions.

### État cumulé final (natif/C11, médiane de 5, machine au repos, 2 passes)

| Bench | baseline portage | après 4 optimisations |
|---|---|---|
| a_push | 1,00× | 1,10–1,24× |
| b_cow | 1,00× | 0,97–1,05× |
| c1_concat_court | 1,03× | 0,97–1,02× |
| c2_concat_long | **3,91×** | **1,00–1,04× (parité)** |
| d_struct | 2,00× | 1,40–1,65× |
| e_appels | **6,03×** | 1,38–2,72× |
| f_zeta | 1,79× | 1,42–1,52× |
| g_dense | **3,98×** | 1,84–2,14× |
| detach_repro | 1,00× | 0,98–1,03× |

Les fourchettes reflètent le caractère bimodal des défauts de page
Windows (voir leçon ci-dessus) ; les sorties restent identiques au C11
sur les 9 benches, corpus natif 151 PASS / 3 échecs préexistants,
suite compiler 20 PASS / 317 FAIL (baseline inchangé).

### 5. Élimination des couples retain/release autour des lectures pures (commit « Backend natif : élimination des retain/release autour des lectures get.index »)

Le IR encadre chaque lecture `a[i]` d'un couple `retain %t` /
`release %t` qui maintient le tableau vivant pendant l'accès. Quand
rien entre les deux ne peut libérer l'objet, ce couple est un **no-op
net** (le compteur est incrémenté puis décrémenté, jamais libéré).
La pré-passe `scan_read_patterns` élimine ces couples sous un motif
strict : `retain %t`, puis uniquement des `load` et des `get.index`
dont %t est l'opérande tableau (pas d'appel, pas de store, pas
d'autre opération de comptage), puis `release %t`. Les marques des
patrons accumulateur/constructeur dans la fenêtre font échouer la
candidate ; celles des copies pures (sans effet sémantique) sont
tolérées (tableau `copy_marks` distinct).

Mesure A/B appariée (15–21 paires alternées, 4–5 passes congruentes) :

| Bench | avant | après | gain |
|---|---|---|---|
| g_dense | 0,051–0,053 s | 0,022–0,025 s | **2,1–2,3×** |
| f_zeta | 0,211–0,219 s | 0,188–0,189 s | 1,13–1,16× |
| autres | — | — | neutres (asm d'e_appels byte-identique, vérifié par diff) |

Le corps de la boucle chaude de g_dense (bb8) passe de 110 à 72
lignes d'assembleur (−35 %). Correction : corpus natif 151 PASS /
3 échecs préexistants ; sorties identiques.

### 6. Propagation des constantes scalaires en immediates (commit « Backend natif : propagation des constantes en immediates »)

Les constantes scalaires (Int/UInt) étaient matérialisées dans un slot
(`movabsq` + store) **à chaque évaluation, y compris dans les boucles**,
puis rechargées par chaque opération. La pré-passe `scan_const_props`
supprime la matérialisation quand **tous** les usages de la constante
sont des opérations arithmétiques ou des comparaisons (les seuls
émetteurs capables de prendre un immediate) : la valeur est enregistrée
dans le `Val` (`is_const`/`cval`) et les émetteurs `emit_checked`,
`emit_native_arith` et `emit_cmp` émettent « $N » au lieu de recharger
le slot (`load_val_rax`, `load_val_reg`, `out_src_operand`).

Gardes : valeur tenant dans un imm32 signé (limite x86) ; pas de
fusion règle B (store immédiat après la définition) ; tout usage hors
de l'ensemble capable (store, appel, retain/release, ret, cbr…) fait
échouer la candidate — sinon le slot serait lu sans jamais être écrit ;
marques des patrons accumulateur/constructeur rédhibitoires. **Le
chemin froid de `emit_checked` passe les opérandes propagés en
immediate (`src_imm`)** — sans cela le diagnostic runtime rechargerait
un slot jamais écrit (bug attrapé par le corpus : X006/X011/X012).

Mesure A/B appariée (15–21 paires, passes congruentes) :

| Bench | gain |
|---|---|
| e_appels | **1,15–1,26×** (la boucle ne matérialise plus `10000000`, `100`, `1` à chaque tour : `cmpq $10000000`, `movq $100,%rcx`, `addq $1`) |
| g_dense | 1,07–1,19× |
| autres | neutres (c2 et detach dans le bruit bimodal) |

Correction : corpus natif 151 PASS / 3 échecs préexistants (dont
X006/X011/X012, diagnostics d'overflow exacts) ; sorties identiques.

### 7. Fusion alloc + store de paramètre (règle C des copies, commit « Backend natif : fusion des copies de paramètres (alloc + store) »)

Le frontal copie chaque paramètre dans une variable locale
(`%d = alloc` puis `store %d, %param`) — 2 instructions par appel.
La règle C de `scan_copy_patterns` aliasé le slot de la source %s vers
celui de %d et supprime le store : le spill du paramètre (désormais
émis **après** les pré-passes, qui n'émettent rien) écrit directement
dans le slot de %d. Ce sens de redirection préserve les alias de la
règle A (qui pointent vers le slot de %d). Gardes : %s n'apparaît
nulle part ailleurs dans la fonction (sinon une mutation de %d serait
visible au travers de %s, ou deux variables partageraient le slot) ;
%d pas déjà redirigé ; type scalaire (paramètres agrégats passés par
référence) ; aucune marque de patron sur les deux instructions.

Mesure A/B appariée (15–21 paires, 4 passes) : e_appels **1,05–1,20×**
(médiane ~1,1× ; la copie disparaît dans feuille et fib, vérifié par
diff d'asm — seul changement) ; autres benches neutres (g_dense n'a
pas de paramètres : variation = bruit).

Correction : corpus natif 151 PASS / 3 échecs préexistants ; sorties
identiques.

### 8. Élision de copie pour source immuable (règle D des copies, commit « Backend natif : élision des copies d'agrégats immuables (règle D) »)

Pour un couple fusionné par la règle B (`%t = load %src` ;
`store %dst, %t`) où ni %src ni %dst n'est écrit après le couple, la
copie est redondante : la règle D redirige **tout le groupe d'alias**
de %src (tous les `Val` partageant son déplacement) vers le slot de
%dst et supprime load et store. Les écritures d'initialisation de
%src écrivent alors directement dans le slot de %dst.

Deux pièges de correction rencontrés et corrigés pendant le
développement (corpus natif comme filet) :

- **Redirection du groupe entier** : les règles A/B/C capturent le
  déplacement par valeur dans d'autres `Val` (ex. temporaire fusionné
  par la règle B dont la cible de store était %src). Rediriger seul
  le `Val` de %src orphelinait ces alias — leurs écritures allaient
  dans l'ancien slot, jamais relu (crash X135 : segfault sur
  `match` de `Result`). La redirection balaie donc tous les `Val`
  dont le déplacement est égal à l'ancien celui de %src.
- **Garde d'écriture élargie** : le recensement des sites d'écriture
  pour la règle D couvre `store`, `set.field` et `set.index` (qui
  mutent le slot cible directement) — une mutation après le point de
  copie rendrait visible à travers l'autre nom ce que la copie
  figeait comme instantané. Les règles A/B/C gardent leur vue
  « store » stricte (comportement inchangé).

Mesure A/B appariée (15–31 paires, 3 passes) : d_struct **1,09–1,18×**
(corps de boucle 46 → 30 instructions, −35 % : la copie de structure
de 16 instructions par itération disparaît, vérifié par diff d'asm) ;
les 8 autres benches ont un asm **strictement identique** (règle D ne
s'y déclenche pas — leurs variations A/B sont du bruit, contrôle
e_appels à 1,01× sur asm identique).

Correction : corpus natif 151 PASS / 3 échecs préexistants (X025,
X110, M005) ; sorties des 9 benches identiques avant/après et
identiques au backend C11 (d_struct : 9000000).

### 9. Zone tampon du cadre réduite au besoin réel (commit « Backend natif : zone tampon du cadre réduite au besoin réel »)

Chaque fonction réservait forfaitairement 1024 octets de zone tampon
(SCRATCH_MIN) dès qu'aucun appel n'en fixait la borne, et
256 + 16*nargs pour **tout** appel — y compris les appels TOM
directs, qui n'y écrivent jamais (`do_call` n'utilise pas la zone
tampon ; seuls les appels `extern` l'utilisent, avec contrôle de
débordement par `scratch_limit`).

- nouveau drapeau `Ctx.no_scratch`, posé par `translate_func` seul
  quand la pré-passe n'a détecté aucun usage : zone tampon de 0 octet
  au lieu de 1024 (les contextes synthétisés gardent la réserve
  forfaitaire) ;
- la borne 256 + 16*nargs n'est réservée que pour les appels extern
  (cible inconnue des fermetures : conservateur) ;
- les instructions dont le type résultat est une struct extern
  réservent 8 octets : `get.field` sur champ extern imbriqué est la
  seule écriture tampon non bornée du chemin `translate_func`.

Gains chiffrés (tailles de cadre, diff d'asm) : feuille **1136 → 112
octets (×10)**, fib 784 → 512, main de e_appels 928 → 640, dive 768 →
496. Profondeur de récursion maximale avant débordement de pile
(sonde `dive`, codes de sortie réels via subprocess Python) :
**~21 000 → ~32 500 appels (+55 %)**. Temps des 9 benches : dans le
bruit de mesure (0,97–1,03×, A/B appariée 15–31 paires, 2 passes) —
la zone réservée n'était jamais écrite, donc jamais touchée ; ce
chantier est un gain de robustesse (récursion profonde : X026,
moteur d'échecs) et d'empreinte pile, pas de vitesse sur les benches
courants. Piste suivante de même famille : la zone sortante
(256 octets forfaitaires par appel) domine désormais les cadres des
fonctions qui appellent.

Correction : corpus natif 151 PASS / 3 échecs préexistants (X025,
X110, M005) ; suite compilateur 20 PASS / 317 FAIL = baseline
Windows ; sorties des 9 benches identiques avant/après.

### 10. Ret fusionné — résultat laissé dans %rax (commit « Backend natif : ret fusionné — résultat laissé dans %rax »)

Nouvelle pré-passe `scan_ret_fusion` : quand un définisseur qui laisse
son résultat dans %rax est immédiatement suivi de `ret %t` (même bloc,
%t sans aucune autre occurrence), le couple store du résultat +
rechargement au ret est mort — le résultat vit dans %rax du
définisseur jusqu'au ret, chemin chaud comme chemin froid.

- `ret_skip[gi+1]` : `emit_return` saute le rechargement
  (`movq D(%rbp), %rax`, scalaire Int/UInt 8 octets non sret) ;
- `ret_fuse_def[gi]` : la boucle d'émission pose `Ctx.suppress_store`
  pendant le définisseur, et `emit_checked` (5 sites),
  `emit_native_arith` (3 sites) et `fetch_result` (Win64 + System V)
  sautent le store mort — y compris sur le chemin froid (appel
  helper). Garde fail-safe : un site oublié laisse un store mort
  inoffensif.
- Définisseurs certifiés (miroir exact de l'aiguillage de
  `translate_instr`) : arithmétique vérifiée add/sub/mul/div et ineg
  (pas mod : résultat dans %rdx), formes « n » natives hors mod,
  appels directs vers une fonction TOM rendant un Int/UInt 8 octets.
  Exclus : loads (règle A déjà optimale), constantes, flottants,
  sret, builtins, externs, fermetures, cmp, get.*.

Gain chiffré (diff d'asm, e_appels) : **6 instructions supprimées** —
feuille et fib perdent chacune le store chaud, le store froid et le
rechargement de leur ret (3 par appel, fonctions appelées des
millions de fois ; vérifié : `addq $1,%rax; jo; jmp` puis `leave; ret`,
résultat pur %rax). Temps : dans le bruit de mesure (A/B appariée
31 paires, 3 passes : 0,98–1,07×, médiane ~1,03 ; contrôle d_struct
à asm identique 0,996) — l'ordonnancement hors ordre masque ces
instructions isolées ; le gain est structurel et se cumulera sur des
charges réelles (moteur d'échecs).

Correction : corpus natif 151 PASS / 3 échecs préexistants (X025,
X110, M005) ; suite compilateur 20 PASS / 317 FAIL = baseline
Windows ; sorties des 9 benches identiques avant/après.

### 11. cbr fusionné — saut direct sur les drapeaux du cmp (commit « Backend natif : cbr fusionné — saut direct sur les drapeaux du cmp »)

Nouvelle pré-passe `scan_cbr_fusion` : quand une comparaison (`cmp lt`,
`eq`…) dont le résultat Bool n'a pour seule occurrence le `cbr` qui
suit immédiatement, la matérialisation du booléen (setcc, movzbq,
store) puis son test (`cmpb $0`) sont mortes — les drapeaux du `cmpq`
suffisent, le `cbr` émet un saut conditionnel direct.

- `cbr_cond[gi+1]` code le saut (jl/jle/jg/jge signés, jb/jbe/ja/jae
  non signés, je pour eq) ; `cbr_fuse_def[gi]` pose `Ctx.defer_cmp`
  pendant le définisseur : `emit_cmp` (branche Int/UInt) et `emit_eq`
  (branche scalaire) sautent setcc/movzbq/store. Les deux instructions
  sont adjacentes dans le même bloc : rien ne touche les drapeaux
  entre le `cmpq` et le saut.
- Définisseurs certifiés (miroir de l'aiguillage) : `cmp` cop
  lt/le/gt/ge avec type opérande Int/UInt ; `eq` Int/UInt. Type
  résultat lu dans l'annotation `-> Bool` (`result_type_of` a un cas
  spécial « cmp » qui rend Int — ne pas l'utiliser). Exclus :
  flottants, Byte/Bool/IOERR, String, types utilisateur (helpers).
- Recensement factorisé dans `census_name`, partagé avec
  `scan_ret_fusion`.

Gain mesuré (A/B appariée entrelacée, 21–31 paires, 6 passes) :
**e_appels 1,04–1,13× (6/6 passes positives, médiane ~1,07)** — la
tête de boucle passe de 7 à 4 instructions ; **g_dense ~1,08–1,12×
(5/6 passes, médiane ~1,10)** ; f_zeta et a_push positifs mais dans le
bruit. La fusion déclenche sur les 9 benches (jusqu'à 6 sites sur
f_zeta). Premier gain nettement mesurable depuis les optimisations
structurelles du début de branche.

Correction : corpus natif 151 PASS / 3 échecs préexistants (X025,
X110, M005) ; suite compilateur 20 PASS / 317 FAIL = baseline
Windows ; sorties des 9 benches identiques avant/après.

### 12. Inlining des fonctions feuilles mono-bloc, v1 (commit « Backend natif : inlining des fonctions feuilles mono-bloc (v1) »)

Passe `inline_leaf_pass` dans `tom_nativegen` (avant la boucle de
traduction) : une fonction feuille mono-bloc de 3 à 24 instructions,
1 à 4 paramètres/retour scalaires Int/UInt, sans appel ni
branchement, allocations scalaires uniquement, sans store sur
paramètre, opérande de `ret` non paramètre, non exportée ni point
d'entrée, et **un seul site d'appel dans tout le module** — son
corps est splicé au site d'appel (temporaires renommés `%x<site>_`,
paramètres remplacés par les arguments, opérande de `ret` remplacé
par le lhs, instruction `ret` supprimée, positions `@ligne:col`
préservées). La fonction appelée reste émise (code mort).

Vérification : `call tom_u0_tom_f_feuille` = 0 occurrence dans
l'asm de e_appels, sortie correcte (1495000000/317811), seul
e_appels affecté parmi les 9 benches (153 lignes de diff asm).

**Gain mesuré : ~1,00× (3 passes : 1,007 / 1,018 / 0,983 ;
témoin d_struct 1,001) — pas de gain.** Raison honnête : le coût
par itération de e_appels est dominé par la chaîne de dépendances
sérielle (idivq → imul → iadd → iadd) et le trafic de slots, pas
par le surcoût d'appel ; le prédicteur de branchement gérait déjà
bien l'appel direct. Commit engagé comme **étape structurelle** :
l'inlining est le prérequis de la piste « forwarding d'opérandes »
(éliminer les copies de paramètres et les store/reload des
temporaires inlinés, visibles dans l'asm : chaîne
`movq %rdx,-120 ; movq -120,%r10 ; movq %r10,-128 ; movq -128,%rax`).

Correction (au moment du commit) : corpus natif 151 PASS / 3
échecs préexistants ; suite compilateur 20 PASS / 317 FAIL =
baseline Windows.

### 13. Division/modulo par constante positive — essayée, validée, **rejetée sur mesure** (non commitée)

Piste tentée sur la branche : remplacer `idivq`/`divq` par la
méthode magique prouvée pour un diviseur constant C > 0
(`magic_u64` : m = ceil(2^(64+s)/d), condition suffisante prouvée
e = m·d − 2^(64+s) < 2^s ; variante directe q = high64(m·x) >> s
et variante « add » q = (hi + ((x−hi)>>1)) >> (s−1) avec
hi = high64(m'·x) ; signé réduit à non signé sur |x| avec
correction de signe ; puissances de 2 par andq/shrq et biais
signé ; repli idivq sinon). Interception dans `emit_native_arith`
(formes n) et `emit_checked`.

**Validation différentielle complète réussie** (harnais
`magic_check.py`, dividende toujours en variable mut car le
frontend constant-fold le littéral/littéral, comptes d'ops IR
vérifiés anti-folding) : 586 asserts de cas limites signés +
586 UInt (INT64_MIN/MAX, multiples extrêmes, constantes : puissances
de 2 / directes / variante add / grandes avec garde imm32 /
≥ 2^63 avec repli), 6 boucles checksum vs sémantique C calculée
en Python (plages denses, grande plage signée [−2^62, 2^62],
frontière 2^63 UInt, pleine plage UInt) — **TOUS OK**. Corpus
151/3, suite 20/317, sorties des 9 benches identiques A/B.

**Mesure A/B (6 passes × 15 paires entrelacées, médiane) :**

| Bench | ratio A/B (A = sans, B = avec) | verdict |
|---|---|---|
| e_appels | **0,830×** (0/6 passes positives, 0,778–0,959) | régression ~17 % |
| g_dense | **0,923×** (0/6, 0,834–0,966) | régression ~8 % |
| d_struct (témoin, sans div) | 1,016× (0,827–1,170) | bruit |
| c2_concat_long (témoin) | 0,998× (0,865–1,099) | bruit |

**Cause :** sur cette machine (i3-1110G4, Tiger Lake), `idivq`
64 bits est rapide et la boucle est **liée à la bande passante
d'émission** (trafic de slots du codegen) plutôt qu'à la latence :
la séquence magique ajoute +18 uops par itération (corps de boucle
~35 → ~53 instructions) pour une latence sérielle (~22 cycles)
comparable à celle d'`idivq`. Gain de latence nul, coût d'émission
réel.

**Décision : rollback immédiat** (`git checkout`, non commité),
conformément à la règle « rollback en cas de régression ». Leçon
pour la suite : sur une boucle liée à l'émission, seules les
transformations **neutres ou réductrices en uops** paient ;
la division magique pourra être réexaminée sur une cible à idiv
lent ou après réduction du trafic de slots (piste forwarding).

### 14. Bug préexistant découvert : segfault sur les très grosses fonctions

En écrivant le harnais de validation, découverte d'un bug du
backend natif **indépendant de la division** : le programme
généré **segfaulte à l'exécution** (0xC0000005) pour une fonction
mono-bloc d'environ 4000+ instructions (seuil entre 360 et 440
asserts dans le reproductible ; cadre ~21–27 Ko). Reproduit avec
le binaire 0e9fe37 (sans division magique) et avec un programme
**sans aucune division** (300 × `assert(xv + 1 == 8)` /
`assert(xv * 2 == 14)` — reproductibles dans %TEMP% :
`repro_nodiv.tom`, `repro_size.tom`). Le compilateur est en outre
superlinéairement lent sur ces fonctions (build d'une fonction de
~6000 instructions : > 10 min). Origine exacte (antérieure ou
introduite par les optimisations de la PR #1) non déterminée ;
tous les programmes du corpus passent sous le seuil. **Piste
corrective prioritaire** (bug de correction, pas de perf).

### 15. Correctif : sondage de pile dans le prologue (commit « Backend natif : sondage de pile pour les grands cadres (fix crash intermittent) »)

**Cause racine** (établie par mini-débogueur ctypes
`WaitForDebugEvent` sur le reproductible) : le prologue émettait
`subq $cadre, %rsp` **sans sonder la pile**. Or Windows n'engage
qu'une page de pile au départ (SizeOfStackCommit = 4096 dans
l'en-tête PE) et la page de garde ne croît que quand on la touche.
Le bas du cadre (ombre d'appel de 32 octets) n'est jamais touché
par l'appelant, et tout `call` empile l'adresse de retour à
`[rsp-8]`, **sous le bas du cadre** : selon l'alignement de pile
(ASLR, qui varie à chaque run), ce push tombait sous la page de
garde → violation d'accès 0xC0000005 **intermittente**, d'autant
plus probable que le cadre est grand. Preuve : adresse fautive =
RSP−8 en écriture, registres = exactement la séquence de
`call tom_b_assert` (rappel : `assert` appelle le runtime à
chaque exécution, chemin chaud compris). C'est le classique
défaut de `__chkstk` ; le « exit 127 » non déterministe documenté
par ailleurs (BUG-NATIF.md du chantier candide-nnue) est très
probablement le même bug.

**Correctif** (`ctx_prologue`, nativegen.c) : au-delà de
**4088 octets** de cadre (4096 − 8 pour le push d'adresse de
retour), le prologue sonde chaque page en descendant sur
cadre+8 octets (touches séquentielles de 4096 en 4096 : la page
de garde ne peut pas être sautée), puis replace %rsp à
RBP−cadre — équivalent en ligne de `__chkstk`, sans dépendance
externe, %rax libre au prologue. En deçà de 4088 octets, code
strictement inchangé.

**Validation** : reproductibles N=205/215/220/300 (asserts
add/mul, sans division) qui plantaient 3/5 à 4/5 runs →
**10/10 runs propres chacun** ; sonde présente dans leur asm,
absente des petits cadres (e_appels inchangé, sortie correcte) ;
corpus natif 151 PASS / 3 échecs préexistants ; suite
compilateur 20 PASS / 317 FAIL = baseline Windows ; sorties des
9 benches identiques avant/après. Impact performance : nul sur
le code normal (sonde absente des petits cadres), quelques
instructions de prologue pour les très grands cadres uniquement.

### 16. Correctif : release post-appel omis pour les ops fonctionnelles qui empruntent une charge (commit « IR : retain transféré au résultat pour les ops 0.6 qui empruntent (fix corruption du tas) »)

**Symptôme** (signalé par le chantier candide-nnue, BUG-NATIF.md) :
toute utilisation native de `decouper` (découpage de chaînes par
`string_from_bytes` + `unwrap_or_result`) provoquait une **corruption
du tas 0xC0000374** — reproductible à 5/5 sur un mini-programme
déterministe, 12/12 sur « decouper ×200 », alors que le backend c11
avec le même tomc et les mêmes sources était stable partout. Le code
natif était fonctionnellement correct quand il survivait (perft 4
exact : 197 281), d'où un bug mémoire intermittent.

**Cause racine** — `compiler/ir/ir.c` (émetteur TOM-IR, commun aux
backends natif et LLVM) : après **tout** appel `@builtin.*`,
l'émetteur libérait tous les arguments (`ir_release_val` en boucle).
Or les helpers d'opérations fonctionnelles 0.6 (`tom_op_*`, abaissés
en BK_OP côté natif) ont une discipline différente, celle du backend
C11 (`builtin_is_op_helper`, codegen.c) : **le retain de l'argument
avant l'appel est transféré au résultat emprunté — aucun release chez
l'appelant** (leurs corps ne retiennent rien : `return v.ok ? v.value
: def;`). L'IR faisant retain **puis** release, le solde était nul :
le résultat d'`unwrap_or_result` n'appartenait à personne, `cur`
pointait vers une chaîne dont le conteneur (%s4) était libéré en fin
d'itération → **pointeur pendouillant** → l'itération suivante
libérait l'ancien `cur` en **écrivant dans du tas libéré** →
0xC0000374. La ladder de minimisation s'explique entièrement : les
contrôles stables utilisaient des littéraux de chaîne **immortels**
(ref = −1, retain/release sans effet) ; seule `string_from_bytes`
crée une chaîne **mortelle** (ref = 1).

**Correctif** (ir.c uniquement, aucun changement de backend) :
`ir_op_borrows_arg0` identifie les ops dont le helper emprunte une
charge de l'argument 0 dans son résultat — `unwrap_or_option`,
`unwrap_or_result` (qui empruntent **aussi** l'argument 1, le défaut),
`filter_option` (branche Some), `map_result`/`flat_map_result`
(branche Err), `map_error_result` (branche Ok) — et la boucle
post-appel **omet leur release**. Les ops à résultat frais
(`map_option`, `flat_map_option`, `map_array`, `flat_map_array`,
`filter_array`) conservent leur release (solde nul, correct).
Omettre un release ne peut qu'**augmenter** un compteur (fuite,
direction sûre) ; l'émettre là où la charge est empruntée provoquait
l'UAF. Sur les branches « fraîches » des ops mixtes (ex. branche Ok de
`map_result`), le retain non libéré fuit une référence — comportement
identique au backend C11 de référence, sans danger.

**Validation** : mini-repro déterministe natif 5/5 crash → **10/10
stable** ; « decouper ×200 » autonome 12/12 crash → **12/12 stable** ;
mix map_array/filter_array/unwrap_or_option stable et correct ;
goldens IR 37 PASS / 2 FAIL **identiques à la baseline** (échecs
environnementaux Windows : format `%a` des flottants MSVCRT, exemple
modules) ; corpus natif 151 PASS / 3 échecs préexistants ; suite
compilateur 20 PASS / 317 FAIL = baseline Windows ; sorties des
9 benches identiques avant/après.

### 17. Substitution du triple paramètre dans l'inlining — forwarding d'opérandes (commit « Backend natif : substitution du triple alloc+store+load de paramètre dans l'inlining »)

**Constat** : dans le corps inliné d'une feuille éligible, le slot du
paramètre (`alloc %sK ; store %sK,%aJ ; %tN = load %sK`) ne fait que
copier l'argument. La chaîne générée coûtait 4 instructions pour amener
l'argument à sa première utilisation (store fusionné par la règle B +
copie du `load` via %r10/%r11 + rechargement de l'opérande).

**Correctif** (`build_inlined_caller`, nativegen.c) : quand le slot %sK
n'a que ces **trois occurrences** dans le corps, on supprime les trois
instructions et on renomme %tN **directement vers l'argument de
l'appelant** (args[J]) dans la table de renommage — l'argument est
désormais utilisé sans copie. Gardes : %tN différent de retname (sinon
le lhs de l'appel ne serait plus défini) et absent de la table ;
occurrence exacte 3 (tout store/load supplémentaire du slot interdit la
substitution) ; les callees éligibles (`leaf_eligible`) n'ont que des
paramètres scalaires Int/UInt sans retain/release ni appels — aucune
discipline de compteur n'est en jeu.

**Mesures** : asm e_appels **264 → 262 instructions** (−2 ; chaîne
paramètre de bb2 : 4 → 2 instrs). A/B entrelacé (passes alternées,
médianes) sur variante 100M itérations, **5 séries indépendantes** :
ratios avant/après **1,030 / 1,083 / 1,032 / 1,030 / 1,074**
(médiane **~+3,4 %**) ; plancher de bruit mesuré par contrôles
même-binaire : 0,979–0,985 (**±2 %**) ; témoins c2_concat_long,
d_struct, g_dense : **asm byte-identique** avant/après. Bench court
(10M itérations) : +1,9 % (dilué par le démarrage de processus). Le
gain est plafonné par le goulot `idivq` de la boucle du bench
(throughput du diviseur) ; sur des boucles d'appels sans division,
le gain relatif serait plus grand.

**Validation** : corpus natif 151 PASS / 3 échecs préexistants ;
suite compilateur 20 PASS / 317 FAIL = baseline Windows ; goldens IR
37/2 identiques à la baseline ; sorties des 9 benches identiques ;
repros stables (mini 10/10, decouper ×200 12/12).

### 18. Garde `TOM_NATWIN` sur le sondage de pile (proposition Muse adoptée) (commit « Backend natif : garde TOM_NATWIN sur le sondage de pile (proposition Muse, chemin ELF inchangé) »)

**Décision** : à la suite de la contre-validation de Muse (reproduction sous
Linux : le bug mono-bloc §14 y est **réfuté** à toutes tailles — jusqu'à
6 000 asserts, cadre de 336 Ko — car la pile Linux s'étend sur faute,
sans page de garde PE), le sondage de pile du correctif §15 est
désormais émis **uniquement dans les builds Windows de tomc**
(`TOM_NATWIN`, défini pour `_WIN32 && __x86_64__` en tête de
nativegen.c). Le chemin ELF redevient strictement celui d'avant le
correctif : `subq $cadre, %rsp` sans sondage.

**Seuil conservé à 4088 octets** (et non 4096 comme proposé initialement)
: le push d'adresse de retour de tout `call` tombe à `[rsp-8]`, **sous**
le bas du cadre — la fenêtre (4088, 4096] garderait un trou
d'alignement ASLR (~0,2 %). Sous Windows, le code émis est
**strictement inchangé** par rapport au correctif §15.

**Validation** : preuve par diff d'asm avant/après sur Windows —
repro à grand cadre (26 784 octets, sonde présente), e_appels et mini :
**byte-identiques** ; repros de pile N=205/215/220 : 10/10 runs propres
chacun ; mini 10/10 et decouper ×200 12/12 stables ; corpus natif
151/3, suite 20/317, goldens IR 37/2 et 9 benches identiques à la
baseline. Seul le chemin ELF (non testable sur cette machine Windows)
perd la sonde — retour au comportement d'origine sous Linux, où le bug
n'a jamais été reproduit.

### 19. Règle E « emprunts » — élision des paires retain/release redondantes autour des accès (get.field / get.index) (commit « Backend natif : règle E — élision des retain/release redondants autour des accès empruntés (gap NNUE ×2-3) »)

**Contexte** : la piste NNUE (gap ~3× natif vs c11 concentré dans
l'évaluation, perft 4 déjà au niveau c11 après la règle du triple
paramètre §17) a été ouverte avec le repro-nnue de candide-nnue
(evaluer ×2000 et acc_apres ×5000 sur le vrai réseau, sommes de
contrôle de parité).

**Cause racine** : l'émetteur IR (ir.c) enveloppe chaque accès
d'un `retain` puis d'un `release` de la valeur conteneur — pour un
champ de struct, du **struct entier** (tous ses champs à compteur,
7 tableaux pour `Reseau`). Ce pair est neutre (retain puis release
de la même valeur) mais coûte ~100 instructions par accès
`r.c1_poids[wo + ii]` — 16 384 accès par eval — là où le backend
C11 (basé AST) lit le champ directement : **zéro**
retain/release de struct dans tout le C généré (vérifié par grep).
Les `array_push` COW étaient innocentés au préalable (le patron
accumulateur owned fire bien côté natif).

**Correctif** (nativegen.c seul, pré-passe `scan_borrow_pairs`) :
marque les paires retain/release redondantes selon le pattern
`load %sK : T` (adjacent) → `retain %tX : T` → usage
`get.field`/`get.index` de source %tX → `release %tX : T`, avec
gardes : %tX à exactement 4 occurrences dans toute la fonction,
fenêtre ]retain, release[ sans jeton %sK ni release ni call.
`translate_instr` saute les instructions marquées (tableau dédié
`borrow_skip`, consulté uniquement à l'émission — les indices
globaux des autres pré-passes sont inchangés). Le release de
sortie de scope du paramètre struct n'est **pas** élidé (vrai
release, pas un pair — vérifié sur evaluer : 6 paires élidées,
1 release de scope conservé). Trajectoire de compteur identique
après la fenêtre : rien n'observe les compteurs dans la fenêtre
(pas d'appel, pas de release).

**Mesures** (repro-nnue, vrai réseau, sommes de contrôle
identiques avant/après/c11 : somme1=-480000, somme2=-500000) :
evaluer ×2000 : 909 → **426 ms (×2,13)** ; acc_apres ×5000 :
595 → **296 ms (×2,01)** ; c11 : 273 / 167 ms. Repro synthétique
evaluer : A/B entrelacé N=8, médianes, **×3,21**. Gap restant vs
c11 (~1,6-1,8×) : structurel — setup d'arguments d'appel via slots
et absence d'allocation de registres (c11/clang passe les args en
registres), hors périmètre de cette itération.

**Validation** : corpus natif 151 PASS / 3 échecs préexistants ;
suite compilateur 20 PASS / 317 FAIL = baseline Windows ; goldens
IR 37/2 identiques à la baseline ; sorties des 9 benches
identiques ; repros stables (mini 10/10, decouper ×200 12/12,
pile N=205/215/220 10/10 chacun).

### 20. Règle E phase 2 — élision des paires retain/release des champs autour de get.index (commit « Backend natif : règle E phase 2 — élision des paires retain/release des champs (acc_apres ×1,28) »)

**Contexte** : après la phase 1 (§19), le gap résiduel était concentré
dans `acc_apres` (2,0× vs c11) — les boucles de deltas
`acc2[persp*256+j] = acc2[...] ± r.ft_poids[base+j]` paient encore la
paire retain/release du **champ** (`%f` défini par `get.field`) autour
de chaque `get.index`, que la phase 1 ne couvrait pas (elle exigait un
`load` en définition).

**Correctif** (extension de `scan_borrow_pairs`) : la définition de %tX
peut désormais être un `get.field %tS, N : T` — on remonte alors %tS
jusqu'à son `load` (5 instructions en arrière max) pour identifier le
slot struct propriétaire %sK utilisé par la garde de fenêtre ; l'usage
doit être un `get.index` de source %tX. Les instructions déjà marquées
(paire struct de la phase 1) sont **transparentes** dans la fenêtre
(éliminées à l'émission, elles n'observent aucun compteur). Gardes
inchangées : occ==4, fenêtre sans jeton %sK ni release ni call. Le
champ reste possédé par le slot struct pendant toute la fenêtre ;
trajectoire de compteur identique après la fenêtre.

**Mesures** (repro-nnue, vrai réseau, sommes de contrôle identiques
partout : -480000 / -500000) : A/B phase 1 vs phase 2, 6 runs
alternés, médianes — evaluer ×2000 : 160,5 → **144 ms (×1,115)** ;
acc_apres ×5000 : 104,5 → **81,5 ms (×1,282)**. Cumulé depuis avant la
règle E : evaluer ~809 → 144 ms (×5,6), acc_apres ~543 → 81 ms (×6,7).
c11 sur la même machine : ~122 / ~45 ms.

**Validation** : corpus natif 151 PASS / 3 échecs préexistants ;
suite compilateur 20 PASS / 317 FAIL = baseline Windows ; goldens IR
37/2 identiques à la baseline ; sorties des 9 benches identiques ;
repros stables (mini 10/10, decouper ×200 12/12, pile N=205/215/220
10/10 chacun).

## Fin de branche perf/appels — phase 2 : écritures indexées (3 commits)

### 21. Détachement COW inline autour des écritures indexées

**Contexte** : chaque `set.index` émettait un `call tom_arr_detach`
inconditionnel — 5,12 M d'appels au banc repro-nnue (2 boucles de 256
écritures par appel d'`acc_apres`, ×5000).

**Correctif** : chemin chaud inline (a nul ou compteur <= 1,
comparaison non signée — les immortels partent en branche froide vers
le vrai helper), patron de `emit_inline_arr_at`. Sémantique
identique : le helper reste l'unique source de la copie COW.

**Mesures** (repro-nnue, médiane de 10 passes entrelacées à 4) :
acc_apres 96 → **74 ms (×1,3)**. Neutre sur les 9 bancs standard.

### 22. get.index morts — contrôle de bornes sans chargement

**Contexte** : la descente de préparation d'une affectation
(`ir.c`, `ir_assign`) émet un `get.index` par étape d'indice du membre
gauche pour vérifier les bornes AVANT l'évaluation de la valeur
(TOM-RUN-008 prime, comme en C11) ; pour un `=`` simple, la valeur
chargée n'est jamais lue.

**Correctif** : pré-passe `scan_dead_gets` (recensement des
occurrences de chaque nom ; marquage des `get.index` à résultat sans
aucune autre occurrence que sa définition). À l'émission, le contrôle
de bornes reste émis — seul le chargement de l'élément est sauté.

**Mesures** : **NEUTRE** sur le banc moteur (74 → 76 ms, dans le
bruit) ; conservé : le travail émis diminue (un chargement mort par
écriture indexée) et la preuve de mortalité textuelle prépare
l'élimination des accès doublés.

### 23. Adresse d'accès indexé à taille d'élément constante

**Contexte** : l'adressage inline rechargeait `elem_size` depuis
l'en-tête (`movq 24(%rcx)`) puis le multipliait (`imulq`) — trois
instructions sur le chemin critique de chaque accès, alors que la
taille d'élément est une constante de compilation (le type du
tableau est connu ; même disposition que le C11, qui passe type_size
à `tom_arr_new`).

**Correctif** : puissance de deux ≤ 8 → adressage à échelle du `leaq`
(une instruction) ; sinon `imulq` immédiat ; chemin générique (taille
dynamique) conservé.

**Mesures** (repro-nnue, médianes entrelacées) : acc_apres 76 →
**64 ms (×1,19)** ; evaluer **-9 à -11 %** (512 lectures par
évaluation). **Cumulé des trois commits : acc_apres 96 → 64 ms
(-33 %)**. Gap résiduel vs c11 : acc_apres **1,84× → 1,27×**,
evaluer **1,08× → 1,06×**. Le résidu restant est l'inlining
interprocédural + l'allocation de registres de clang (acc_apres est
inlinée entière dans main côté C), hors périmètre sans allocateur
de registres.

**Validation de fin de branche** : corpus natif 151 PASS / 3 échecs
préexistants (X025, X110, M005) ; suite compilateur 20 PASS / 317
FAIL = baseline Windows ; goldens IR 37/2 identiques à la baseline ;
sorties des 9 benches identiques ; sommes de contrôle repro-nnue
identiques partout (-480000 / -500000).
