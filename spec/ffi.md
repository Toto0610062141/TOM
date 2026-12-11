# TOM — FFI C : spécification de référence, 1.3 (OD-097)

**Statut :** spécification du chantier 1.3 « FFI » de la feuille de
route TOM (gestion déléguée jusqu'à la 1.5, Thomas, 2026-12-11).
Décision : **OD-097** (`spec/OPEN_DECISIONS.md`). Texte normatif de
la FFI 1.3 ; il étend le socle 0.6 (OD-079) sans le contredire :
tout ce que la 0.6 admettait reste admis, avec les mêmes
diagnostics, sauf le résumé de TOM-TYPE-023, mis à jour (§3.1).
**État d'implémentation** (voir `spec/STATUS.md`) : spécifié
avant tomc 1.2.0 ; le type `Byte`, le niveau A (§5), le niveau B
(§6, modes de propriété) et le niveau C (§7, callbacks, exports,
`--header`, `--shared`) sont implémentés dans **tomc 1.3.0** —
la FFI 1.3 est complète.

**Principe directeur.** La frontière C reste entièrement contenue
dans le monde `unsafe` (module déclaré, blocs `unsafe:`). La 1.3
n'ajoute aucune construction au langage sûr : elle élargit ce qui
peut traverser la frontière (types), la façon dont la propriété des
valeurs prêtées ou transférées se déclare (modes), et les deux sens
de traversée (callbacks, exports). Chaque règle est numérotée
(préfixe `FFI`) pour que les tests de conformité s'y réfèrent, selon
la règle « un test par règle » d'`AGENT_MISSION.md`.

Conventions de lecture : « vérifié statiquement » = refusé à la
compilation par le diagnostic indiqué ; « obligation du
programmeur » = condition de correction que le compilateur ne
vérifie pas, dont la violation est un comportement indéfini au sens
du §8.3, jamais une erreur TOM rattrapable.

---

## 1. Cadre et monde unsafe

### 1.1 Héritage du socle 0.6 (OD-079, inchangé)

- **FFI-A-01.** Un fichier ne peut contenir de déclarations FFI
  (`extern def`, `extern type`, `extern struct`, §5) ni de blocs
  `unsafe:` que s'il est déclaré non sûr par la ligne
  `unsafe module`, en première ligne significative, avant tout
  `import` (ailleurs ou en double : TOM-PARSE-011). Une déclaration
  FFI ou un bloc `unsafe:` dans un module non déclaré non sûr est
  **TOM-TYPE-022** — la 1.3 étend TOM-TYPE-022 aux nouvelles
  déclarations (`extern type`, `extern struct`), sans nouveau code.
- **FFI-A-02.** Un appel à une fonction `extern`, l'accès (lecture
  ou écriture) à un champ d'`extern struct` (§5.2) et l'appel aux
  fonctions FFI du prélude (§4.4) ne sont admis qu'à l'intérieur
  d'un bloc `unsafe:`. Hors d'un tel bloc : **TOM-TYPE-021**. La
  1.3 étend donc le champ de TOM-TYPE-021, dont le résumé est mis
  à jour en conséquence dans `spec/diagnostics.toml` (le code et le
  régime — même bloc, même module — sont inchangés).
- **FFI-A-03.** Les fonctions `extern` et les fonctions `export`
  sont impures. Un bloc `unsafe:` dans une `pure def` reste refusé
  par la règle de pureté (TOM-TYPE-013, OD-079 point 3).
- **FFI-A-04.** Après typage, les blocs `unsafe:` restent
  transparents : aucune trace dans l'IR ni dans le code produit,
  hors les appels et accès eux-mêmes (OD-079 point 4, inchangé).
- **FFI-A-05.** Liaison : `tomc build --link <fichier>` (répétable,
  OD-079 point 5) reste le moyen de fournir les symboles des
  fonctions `extern`, pour les deux backends. La 1.3 y ajoute
  `--header` et `--shared` (§7.3, §7.4), qui ne remplacent pas
  `--link`.

### 1.2 Ce que la 1.3 ajoute, par niveau

- **FFI-A-06.** Niveau A (§5) : types opaques, structures extern,
  tableaux et chaînes en paramètres, type `CString`, type
  scalaire `Byte`.
- **FFI-A-07.** Niveau B (§6) : modes de propriété des paramètres —
  emprunt (défaut), `mut`, `owned`, `out` — vérifiés statiquement
  par une matrice mode × type.
- **FFI-A-08.** Niveau C (§7) : callbacks TOM appelables depuis C,
  exports `export def`, en-tête C généré (`--header`) et
  bibliothèques partagées (`--shared`).
- **FFI-A-09.** Hors sous-ensemble TOM-SH : tomc-sh refuse la FFI
  1.3 comme il refuse la FFI 0.6 (TOM-BUILD-005 ; précédents
  OD-093, OD-096). Le type `Byte` est refusé par tomc-sh au même
  titre (§3.2). Le point fixe d'auto-hébergement est insensible à
  la présente spécification : les sources de tomc-sh n'utilisent
  aucune construction FFI.

---

## 2. ABI FFI versionnée — version 1

- **FFI-B-01.** L'ABI FFI a une version majeure : **1** pour la
  1.3. Elle couvre : les correspondances de types (§3), les règles
  de prototypes dérivés (§4), les modes (§6), la disposition des
  `extern struct` (§5.2) et les aides publiques du runtime
  (`tom_ffi_*`, §5.2 et §7.3).
- **FFI-B-02.** Tout changement **incompatible** de l'un de ces
  éléments incrémente la version majeure de l'ABI. Un changement
  compatible (ajout d'un type échangeable, d'une aide, d'un mode)
  ne l'incrémente pas. La version de l'ABI est indépendante de la
  version de tomc : tomc 1.3.0 émet l'ABI 1.
- **FFI-B-03.** L'en-tête C généré (§7.3) porte, avant tout
  prototype :

  ```c
  #define TOM_FFI_ABI_VERSION 1
  ```

  et une garde contre l'inclusion mixte de versions majeures
  différentes, de la forme :

  ```c
  #if defined(TOM_FFI_ABI_VERSION_SEEN) && \
      (TOM_FFI_ABI_VERSION_SEEN != TOM_FFI_ABI_VERSION)
  #error "versions majeures de l'ABI FFI TOM incompatibles"
  #endif
  ```

  (la macro témoin exacte est fixée par l'implémentation et figée
  par les tests de l'en-tête ; la propriété normative est : inclure
  dans une même unité de traduction deux en-têtes générés de
  versions majeures différentes est une erreur de compilation C.)
- **FFI-B-04.** Le runtime expose :

  ```c
  int64_t tom_ffi_abi_version(void);
  ```

  qui rend la version majeure de l'ABI avec laquelle le programme
  ou la bibliothèque a été produit (1 pour la 1.3).
- **FFI-B-05.** La « négociation » de version est un patron
  d'exécution, pas un protocole : le code C hôte vérifie la version
  en début d'exécution, avant tout autre appel FFI :

  ```c
  #include "programme.h" /* en-tête généré, §7.3 */
  if (tom_ffi_abi_version() != TOM_FFI_ABI_VERSION) {
      /* refuser de continuer : ABI incompatible */
  }
  ```

  Un échec de cette vérification est une erreur du programme hôte,
  traitée par lui ; TOM ne définit ni diagnostic ni code de sortie
  pour ce cas.
- **FFI-B-06.** Plateforme de référence de l'ABI v1 : **Linux
  x86-64 (System V AMD64)**. Les correspondances du §3, la
  convention du paramètre C `int` 32 bits (§4.5) et le layout des
  `extern struct` (§5.2) ne sont garantis que sur cette plateforme.
  Les autres plateformes sont **hors garantie documentée** : un
  programme FFI peut y compiler, aucun comportement n'y est promis.

---

## 3. Types échangeables et correspondances TOM ↔ C

### 3.1 Ensemble admis, et diagnostics

- **FFI-C-01.** L'ensemble des types admis dans un contexte FFI en
  1.3 est, selon le contexte :

  | Contexte | Types admis |
  |---|---|
  | Paramètre `extern`/`export` (sans mode) | scalaires (§3.2), `Byte`, opaque, `extern struct`, `Array[T]` (T scalaire admis, §4.2), `String`, `CString`, `Option[opaque]`, `fn(...) -> ...` (callback, §7.1) |
  | Retour `extern`/`export` | scalaires, `Byte`, opaque, `CString`, `Option[opaque]`, `Unit` ; jamais `Array`, `String`, `extern struct` (§4.6) |
  | Champ d'`extern struct` | `Int`, `UInt`, `Float`, `Bool`, `Byte`, opaque, `extern struct` (§5.2) |
  | Paramètre / retour de callback | scalaires, `Byte`, opaques (§7.1) |

- **FFI-C-02. — Choix de diagnostic (tranché par la présente
  spécification).** TOM-TYPE-023 **reste le diagnostic émis** pour
  un type non admis dans une signature `extern def`, avec son
  résumé mis à jour pour lister l'ensemble admis 1.3 (le code, la
  phase et la référence historique OD-079 sont conservés ; aucun
  programme refusé en 0.6 pour un type qui reste non admis ne
  change de code). Le nouveau **TOM-TYPE-030** couvre les autres
  contextes FFI : champ d'`extern struct` de type non admis et
  type de paramètre ou de retour de callback non admis. Une
  signature d'`export def` non conforme relève de TOM-TYPE-034
  (§7.2), qui prime sur TOM-TYPE-023 et TOM-TYPE-030 pour les
  exports. Justification : réutiliser 023 là où il était déjà émis
  préserve les snapshots et `tomc explain` des programmes 0.6 ;
  allouer 030 évite de faire porter à 023 des contextes (champs,
  callbacks) qu'il n'a jamais désignés.

### 3.2 Le type scalaire `Byte`

- **FFI-C-03.** `Byte` est un nouveau type scalaire du langage :
  entier **non signé de 8 bits** (plage 0 à 255). C'est une
  infrastructure FFI : il n'existe que pour échanger des octets
  avec C et manipuler des données binaires élément par élément.
- **FFI-C-04.** Opérations admises sur `Byte` : égalité (`==`,
  `!=`) et comparaisons d'ordre (`<`, `<=`, `>`, `>=`),
  l'affectation, le passage en argument et le retour. **Aucune
  arithmétique** : `+`, `-`, `*`, `/`, `%`, décalages et moins
  unaire sur un `Byte` sont refusés (TOM-TYPE-001, types
  incompatibles — aucun nouveau code : c'est le régime ordinaire
  d'une opération non définie sur un type). Aucune conversion
  implicite entre `Byte` et un autre type (règle générale
  d'absence de conversions implicites, inchangée).
- **FFI-C-05.** `Byte` n'a **aucun littéral propre** : un littéral
  entier ne prend jamais le type `Byte` par le contexte. Les
  valeurs de type `Byte` proviennent uniquement : des conversions
  du prélude (FFI-C-06), de la lecture d'un élément de
  `Array[Byte]` ou d'un champ de type `Byte`, et des retours et
  paramètres `out` d'appels `extern`.
- **FFI-C-06.** Conversions du prélude (fonctions ordinaires du
  prélude, pures, disponibles sans import, appelables partout — ce
  ne sont **pas** des fonctions FFI au sens de FFI-A-02) :

  ```tom
  int_to_byte(Int) -> Byte
  byte_to_int(Byte) -> Int
  ```

  `byte_to_int` est totale (tout `Byte` est dans la plage de
  `Int`). `int_to_byte` est **vérifiée** : un argument hors de
  [0, 255] lève l'erreur d'exécution **TOM-RUN-012** (nouveau code,
  code de sortie 101, régime ordinaire des erreurs d'exécution).
- **FFI-C-07.** `Byte` est admis partout où un scalaire l'est :
  variables (`let`, `let mut`), paramètres et retours de fonctions
  TOM ordinaires, champs de `struct` TOM, éléments de tableau
  (`Array[Byte]`, dont chaque élément occupe **un octet** dans le
  stockage du tableau — c'est ce qui rend `Array[Byte]` directement
  prêtable à C, §4.2), arguments de `Option[Byte]` et
  `Result[Byte, E]` selon les règles ordinaires de ces types.
- **FFI-C-08.** Correspondances : C11 — `uint8_t` (`<stdint.h>`) ;
  LLVM — `i8`. Dans un `extern struct`, un champ `Byte` suit les
  règles d'alignement C de `uint8_t` (alignement 1).
- **FFI-C-09.** Hors sous-ensemble TOM-SH (FFI-A-09) : tomc-sh
  refuse `Byte` (TOM-BUILD-005), comme la FFI.

### 3.3 Table de correspondance normative

- **FFI-C-10.** Sur la plateforme de référence (FFI-B-06), les
  correspondances suivantes font partie de l'ABI v1. Elles valent
  pour les deux backends ; le backend LLVM utilise les types LLVM
  indiqués et la même disposition mémoire que le backend C11.

  | TOM | C11 | LLVM | Remarque |
  |---|---|---|---|
  | `Int` | `int64_t` | `i64` | §4.5 pour le cas C `int` 32 bits |
  | `UInt` | `uint64_t` | `i64` (bits) | même représentation que `Int` |
  | `Float` | `double` | `double` | IEEE-754 binary64 |
  | `Bool` | `bool` (`<stdbool.h>`) | `i8` (0/1) | valeurs autres que 0/1 : obligation du programmeur côté C |
  | `Byte` | `uint8_t` | `i8` | FFI-C-08 |
  | `Unit` | `void` | `void` | en retour seulement ; un paramètre `Unit` est non admis (TOM-TYPE-023) |
  | type opaque `Nom` | `Nom` (pointeur typedef, §5.1) | `ptr` | au niveau ABI : un pointeur |
  | `Option[Nom]` (opaque) | `Nom` | `ptr` | `NULL` ↔ `None` (§5.1) |
  | `extern struct Nom` | `Nom *` en signature ; `struct` C miroir (§5.2) | `ptr` en signature ; type struct miroir | passage par pointeur (§5.2) |
  | `CString` | `const char *` | `ptr` | §5.4 |
  | `String` (paramètre) | `const char *, int64_t` | `ptr, i64` | prototype dérivé, §4.3 |
  | `Array[T]` (paramètre) | `T *, int64_t` | `ptr, i64` | prototype dérivé, §4.2 |
  | callback `fn(P…) -> R` | pointeur de fonction `R (*)(P…)` | `ptr` | §7.1 |

---

## 4. Prototypes dérivés

La signature C d'une déclaration `extern` ou `export` n'est jamais
écrite à la main : elle se **déduit mécaniquement** de la signature
TOM par les règles de cette section. Ces règles font partie de
l'ABI (FFI-B-01) : les changer de façon incompatible incrémente la
version majeure.

- **FFI-D-01.** Scalaires : `Int` → `int64_t`, `UInt` → `uint64_t`,
  `Float` → `double`, `Bool` → `bool`, `Byte` → `uint8_t`,
  `Unit` → `void` (retour). Le nom du symbole C est le nom TOM,
  exactement (OD-079 point 2, inchangé, étendu aux exports §7.2).
- **FFI-D-02.** Paramètre `Array[T]`, avec `T` ∈ {`Int`, `UInt`,
  `Float`, `Bool`, `Byte`} : **deux** paramètres C, dans l'ordre,
  à la place du paramètre TOM : `<T C> *<nom>`, puis
  `int64_t <nom>_len`. Le pointeur désigne les données contiguës
  du tableau, dans l'ordre des indices ; `<nom>_len` est le nombre
  d'éléments. Aucune copie n'est faite. Un tableau vide donne
  `<nom>_len == 0` ; le pointeur reste valide (non `NULL`) mais ne
  doit pas être déréférencé. `Array[T]` pour tout autre `T`, et
  `Array` en retour, sont non admis (TOM-TYPE-023 en signature
  `extern`).
- **FFI-D-03.** Paramètre `String` : **deux** paramètres C :
  `const char *<nom>`, puis `int64_t <nom>_len` (longueur en
  **octets**). Le pointeur désigne les octets UTF-8 de la chaîne,
  sans copie. Le runtime garantit qu'un octet NUL suit le dernier
  octet de la chaîne ; des octets NUL **internes** sont possibles :
  le code C doit utiliser `<nom>_len`, jamais la seule terminaison,
  pour connaître la longueur (obligation du programmeur, §8).
  `String` en retour est interdit (FFI-D-06).
- **FFI-D-04.** Type `CString` : un seul paramètre C
  `const char *` (ou, en retour, un `const char *` rendu). Chaîne
  terminée par NUL, **empruntée** : voir §5.4 pour les durées et les
  conversions du prélude.
- **FFI-D-05.** Paramètre C `int` (32 bits) : TOM n'a pas de type
  entier 32 bits et la 1.3 n'en introduit pas. Pour appeler une
  fonction C dont le prototype réel attend un `int`, on déclare
  `Int` côté TOM ; à l'appel, la valeur transite dans le registre
  64 bits de l'ABI System V dont l'appelé lit la partie basse
  (32 bits de poids faible). C'est une **convention documentée de
  l'ABI v1**, valable sur la seule plateforme de référence
  (FFI-B-06). Il appartient au programmeur de garantir que la
  valeur tient dans un `int` C et que la fonction appelée a bien
  ce prototype réel ; le compilateur ne peut pas le vérifier
  (obligation du programmeur, §8). Même convention, symétrique,
  pour un retour C `int` lu dans la partie basse du registre de
  retour (les bits de poids fort ne sont pas garantis).
  **Précision constatée à la validation zlib (1.3, 2026-12-11) :**
  sur la plateforme de référence, l'appelé C écrit son résultat
  `int` dans `eax`, ce qui met à zéro les bits de poids fort du
  registre de retour — un retour C `int` lu comme `Int` TOM est
  donc, en pratique, **étendu à zéro** : un code d'erreur négatif
  (par exemple -1 ou -5) y apparaît comme un grand positif
  (2³² + valeur, soit 4294967291 pour -5, vérifié sur les deux
  backends). Conséquence normative pour les programmes : le signe
  d'un tel retour n'est **pas** observable côté TOM ; un programme
  ne doit tester que les chemins de succès de ces retours (valeur
  positive attendue, ou 0 quand le C rend 0 en cas de succès,
  comme `gzclose` de zlib). Détecter une erreur C négative exige
  une fonction dont le prototype réel rend un type 64 bits, ou un
  paramètre `out` — pas un retour `int` déclaré `Int`.
- **FFI-D-06.** Retours interdits en signature `extern`/`export` :
  `String`, `Array[T]` (tout `T`), `extern struct` par valeur.
  Diagnostic : TOM-TYPE-023 (signature `extern`) ou TOM-TYPE-034
  (signature `export`, FFI-C-02). Pour rendre une `extern struct`,
  utiliser un paramètre `out` (§6.4) ; pour rendre du texte,
  `CString` si la durée de vie le permet (§5.4), sinon remplir un
  tampon prêté en mode `mut` (§6.2).
- **FFI-D-07.** L'ordre des paramètres C est l'ordre des paramètres
  TOM, chaque paramètre TOM contribuant un ou deux paramètres C
  selon les règles ci-dessus, à sa place. Les modes (§6) modifient
  le type C du ou des paramètres contribués selon la matrice du
  §6.5, jamais leur nombre, sauf `out` sur un scalaire ou un opaque
  qui ajoute un niveau de pointeur (§6.4).

---

## 5. Niveau A — opaques, extern struct, tableaux, chaînes, CString

### 5.1 Types opaques

```tom
unsafe module

extern type sqlite3
extern def sqlite3_libversion() -> CString
```

- **FFI-E-01.** Déclaration : `extern type Nom`, au niveau fichier,
  dans un module `unsafe module` seulement (sinon TOM-TYPE-022,
  FFI-A-01). `Nom` est un nom de type capitalisé, unique dans le
  fichier selon les règles ordinaires des noms de types
  (TOM-NAME-005 en cas de redéfinition). Forme mal formée :
  TOM-PARSE-013 (§9).
- **FFI-E-02.** Une valeur de type opaque est un **pointeur C
  opaque** : TOM ne connaît ni sa taille, ni sa disposition, ni
  son contenu, et ne le déréférence jamais. Représentation générée
  C11 : `typedef struct tom_opaque_Nom *Nom ;` — un pointeur vers
  une structure incomplète distincte par type opaque, ce qui donne
  la sûreté de typage du C produit (deux types opaques distincts
  sont incompatibles en C). Au niveau ABI, c'est un pointeur
  (LLVM : `ptr`).
- **FFI-E-03.** Usages admis d'une valeur opaque : paramètre et
  retour de fonctions `extern`/`export`, variable (`let`,
  `let mut`), champ de `struct` TOM, passage en argument,
  affectation. TOM ne gère **aucune durée de vie** pour les valeurs
  opaques : ni création, ni destruction, ni comptage de
  références ; un champ opaque d'un `struct` TOM est copié comme
  le pointeur qu'il est, sans retenue.
- **FFI-E-04.** Seule opération TOM sur un opaque : l'égalité
  `==` / `!=`, définie comme la comparaison des pointeurs. Toute
  autre opération (arithmétique, ordre, affichage, conversion) est
  refusée (TOM-TYPE-001). En particulier, un type opaque n'est pas
  comparable au sens de l'égalité structurelle de la 0.5 : seule
  l'identité du pointeur est comparée.
- **FFI-E-05.** `Option[Nom]` est admis en signature `extern` /
  `export` (paramètre et retour) pour un type opaque `Nom` :
  correspondance C = le pointeur seul (FFI-C-10) ; `NULL` ↔ `None`
  et pointeur non nul ↔ `Some(valeur)`, dans les deux sens, à
  l'appel comme au retour. `Option[T]` pour tout autre `T` reste
  non admis en signature FFI (TOM-TYPE-023 / TOM-TYPE-034).
  Hors signature FFI, `Option[Nom]` suit les règles ordinaires des
  `Option` (construction, `match`), la valeur portée étant
  l'opaque lui-même.
- **FFI-E-06.** Création : une valeur opaque ne peut naître que
  d'un appel `extern` — comme valeur de retour, ou par un
  paramètre `out` (§6.4, patron `sqlite3_open`). Aucun littéral,
  aucun constructeur TOM. Une variable opaque non initialisée par
  un tel appel ne peut pas exister : les règles ordinaires
  d'initialisation des `let` s'appliquent.

### 5.2 Structures extern

```tom
unsafe module

extern struct PointC:
    x: Float
    y: Float

extern def point_norme(p: PointC) -> Float
```

- **FFI-E-07.** Déclaration : `extern struct Nom:` suivi de champs
  indentés `nom: Type`, un par ligne, au moins un champ (forme mal
  formée ou sans champ : TOM-PARSE-013). Module `unsafe module`
  seulement (sinon TOM-TYPE-022). `Nom` suit les règles ordinaires
  des noms de types (TOM-NAME-005).
- **FFI-E-08.** Types de champs admis : `Int`, `UInt`, `Float`,
  `Bool`, `Byte`, un type opaque, un `extern struct` (imbrication
  **par valeur**). Sont interdits comme champs : les types fonction
  (`fn(...) -> ...`), `Array[T]`, `String`, `CString`, `Option`,
  `Result`, les `struct`/`enum` TOM ordinaires et tout autre type :
  **TOM-TYPE-030**.
- **FFI-E-09.** Représentation TOM : une **boîte sur le tas**. Le
  stockage comprend un en-tête à compteur de références géré par
  le runtime, suivi des champs dans la disposition C (§FFI-E-12).
  Les aides publiques, déclarées dans l'en-tête généré (§7.3),
  sont :

  ```c
  void *tom_ffi_alloc(int64_t size);   /* allocation zéro-initialisée */
  void  tom_ffi_free(void *ptr);       /* libération d'une boîte */
  ```

  **Signatures figées par l'implémentation (niveau A, 2026-12-11)**
  — exactement celles ci-dessus, réalisées dans
  `runtime/tom_runtime.h` : `tom_ffi_alloc(size)` rend le pointeur
  sur les **données** (l'en-tête, un `tom_ffi_hdr` — compteur
  `size_t` uni à un `max_align_t`, donc données à alignement
  maximal — le précède immédiatement), zéro-initialisées, compteur
  à 1 ; échec d'allocation = TOM-RUN (OOM du runtime), jamais NULL.
  `tom_ffi_free(ptr)` prend le même pointeur de données, décrémente
  le compteur et libère à zéro ; NULL est un no-op. Aide associée :
  `void *tom_ffi_retain(void *ptr)` (incrémente, rend `ptr`). Ces
  trois aides sont publiques et stables dans l'ABI v1 ; l'en-tête
  généré du niveau C les reprendra telles quelles.
- **FFI-E-10.** Copie : affecter, passer ou rendre une valeur
  d'`extern struct` entre variables TOM **partage le stockage**
  (sémantique de référence) : les deux noms désignent la même
  boîte, et une écriture par l'un est visible par l'autre. C'est
  un **écart documenté** avec la sémantique de valeur des `struct`
  TOM, confiné au monde `unsafe` : un `extern struct` ne peut
  apparaître que dans un module non sûr, et l'écart ne traverse
  pas la frontière du module sûr autrement que par les valeurs
  scalaires qu'on en extrait. Le compteur de références de
  l'en-tête gouverne la libération du stockage côté TOM ; le mode
  `owned` (§6.3) peut transférer cette charge à C.
- **FFI-E-11.** Construction : forme **positionnelle**, identique à
  celle des `struct` TOM — `Nom()` alloue une boîte **zéro** (tous
  les champs à 0, 0.0, `false`, pointeur nul pour un opaque, boîte
  zéro pour un `extern struct` imbriqué), et `Nom(v1, ..., vn)`
  fournit **tous** les champs dans l'ordre de déclaration (aucune
  fourniture partielle : un nombre d'arguments fautif ou une
  expression d'un type différent du champ déclaré relève du régime
  ordinaire des constructions de struct). TOM n'a aucun littéral à
  accolades et la FFI n'en introduit pas (forme arrêtée à la revue
  de spécification du chantier, 2026-12-11). La construction alloue
  une boîte fraîche (FFI-E-09). C'est une expression ordinaire du
  module non sûr ; elle n'exige pas un bloc `unsafe:` (aucun accès
  C n'a encore lieu) — seuls les **accès aux champs** l'exigent
  (FFI-E-12).
- **FFI-E-12.** Accès aux champs : la lecture `p.champ` et
  l'écriture `p.champ = expr` (et les affectations composées sur un
  champ scalaire) ne sont admises qu'à l'intérieur d'un bloc
  `unsafe:` (sinon TOM-TYPE-021, FFI-A-02). Disposition mémoire :
  **règles C de la plateforme** (ordre de déclaration, alignement
  naturel, remplissage) ; le backend C11 déclare la même structure
  en C ; le backend LLVM déclare un type struct miroir et s'appuie
  sur le layout de la cible. Les champs de bits et les structures
  `packed` sont **exclus** : aucune syntaxe ne les exprime, et une
  structure C réelle qui en dépend ne correspond pas à la
  déclaration TOM (obligation du programmeur, §8).
- **FFI-E-13.** En signature `extern`/`export`, un `extern struct`
  passe **par pointeur** : la fonction C reçoit `Nom *` (le
  pointeur de la boîte, en-tête exclu : le pointeur désigne le
  premier champ). Le retour par valeur est interdit (FFI-D-06) ;
  utiliser `out` (§6.4) ou un paramètre en mode `mut`.

### 5.3 Tableaux et chaînes en paramètres

- **FFI-E-14.** Les règles de prototypes dérivés FFI-D-02
  (`Array[T]`) et FFI-D-03 (`String`) définissent entièrement le
  passage : pointeur sur les données contiguës + longueur, sans
  copie, adresse stable pendant l'appel (pas de GC déplaçant :
  le runtime TOM ne déplace jamais les allocations ; FFI-F-05).
- **FFI-E-15.** Un `Array[Byte]` prêté donne au code C un accès
  direct, octet par octet, au contenu binaire du tableau ; c'est
  le canal prévu pour les tampons (images, flux, paquets). La
  longueur prêtée est le nombre d'éléments, donc le nombre
  d'octets pour `Array[Byte]`.

### 5.4 `CString`

- **FFI-E-16.** `CString` est un nouveau type FFI : la vue d'une
  chaîne C terminée par NUL. Correspondance : `const char *`
  unique (FFI-D-04). Il n'est admis qu'en signature `extern` /
  `export` (paramètre et retour) et comme opérande des conversions
  de FFI-E-17 ; comme type d'une variable, d'un champ ou d'un
  élément de tableau, il est non admis (TOM-TYPE-030 hors
  signature, TOM-TYPE-023 en signature `extern` selon le contexte —
  en pratique : `CString` n'apparaît dans un programme que dans
  les signatures et dans les expressions des blocs `unsafe:` qui
  consomment immédiatement la valeur rendue ou produite).
- **FFI-E-17.** Conversions du prélude, **fonctions FFI** —
  appelables uniquement dans un bloc `unsafe:` (même régime que
  les appels `extern` : TOM-TYPE-021 hors bloc, FFI-A-02) :

  ```tom
  cstr_to_string(CString) -> String
  str_as_cstr(String) -> CString
  ```

  `cstr_to_string` **copie** les octets jusqu'au premier NUL dans
  une `String` TOM (la valeur rendue est une chaîne TOM ordinaire,
  à durée de vie propre). `str_as_cstr` rend un pointeur
  **emprunté** sur les octets de la chaîne TOM, terminé par le NUL
  que le runtime garantit après le dernier octet (FFI-D-03) ;
  valide **tant que la chaîne vit** et qu'elle n'est pas modifiée ;
  des NUL internes à la chaîne TOM deviennent, vus comme `CString`,
  une terminaison anticipée (le code C ne verra que le préfixe) —
  obligation du programmeur.
- **FFI-E-18.** Un `CString` **rendu** par une fonction `extern`
  (ex. `zlibVersion`) est emprunté à C : sa durée de vie est celle
  que la bibliothèque C garantit (souvent statique) ; TOM ne le
  libère jamais et ne le copie pas implicitement. Le convertir
  immédiatement par `cstr_to_string` est le patron recommandé dès
  que la valeur doit survivre à l'appel.

---

## 6. Niveau B — modes de propriété

Les modes sont des **préfixes de paramètre**, écrits dans les
déclarations `extern` et `export` seulement :

```tom
extern def traite(mut buf: Array[Byte], owned h: Handle, out n: Int) -> Int
```

- **FFI-F-01.** Un mode est l'un des mots contextuels `mut`,
  `owned`, `out`, placé immédiatement avant le nom du paramètre,
  dans une déclaration `extern def` ou `export def` seulement.
  Partout ailleurs (paramètre de `def` ordinaire, de trait, de
  zêta), `owned` et `out` sont des identifiants ordinaires et `mut`
  garde son rôle existant (`let mut`) ; un préfixe `owned`/`out`
  dans une signature ordinaire n'a aucun sens spécial et n'est pas
  analysé comme un mode. La liste des paramètres d'une déclaration
  FFI mélange librement paramètres sans mode et paramètres avec
  mode.
- **FFI-F-02. Défaut — emprunt lecture.** Sans mode, un paramètre
  est un emprunt en lecture pour la durée de l'appel : pour
  `Array[T]` et `String`, le pointeur C est `const` ; pour un
  `extern struct`, le pointeur est `const Nom *` ; pour les
  scalaires et opaques, passage par valeur ordinaire. Aucune
  copie ; l'adresse prêtée est stable pendant l'appel (FFI-F-05) ;
  le code produit relâche la référence du temporaire d'argument
  après l'appel (l'appelé C ne relâche aucun paramètre TOM —
  discipline précisée à la validation zlib 1.3, 2026-12-11, après
  un constat LSan de fuite par appel sur les emprunts à compteur) ;
  C ne doit ni écrire par ce pointeur, ni le conserver après le
  retour, ni le libérer (obligations du programmeur, §8).
  *Note d'implémentation (niveau A, 2026-12-11) : au niveau A — où
  les modes n'existent pas encore — le prototype dérivé d'un
  paramètre `extern struct` est le pointeur **non const** sur la
  struct miroir : FFI-E-13 et le remplissage d'une boîte par le C
  (construction `Nom()` puis écriture des champs par le callee)
  l'exigent. La constance du pointeur relève du niveau B : elle
  arrivera avec les modes, qui distingueront l'emprunt lecture de
  l'emprunt mutable ; au niveau A, la discipline « ne pas écrire
  hors intention » est une obligation documentée du programmeur
  (§8), pas une propriété du prototype.*
  **Résolue au niveau B (2026-12-11)** : les modes sont implémentés ;
  l'emprunt lecture d'un `extern struct` donne désormais le
  prototype `const Nom *` sur le backend C11 (le backend LLVM, à
  pointeurs opaques, ne distingue pas la constance), et l'écriture
  des champs par le callee passe par un paramètre déclaré `mut`
  (le test niveau A `struct_remplie` a été adapté en ce sens ; les
  aides en lecture seule de `struct_construite` sont devenues
  `const` côté C). Sur le backend C11, un paramètre `Array[T]` prêté
  en `mut` est détaché (copie à l'écriture, `tom_arr_detach`) avant
  l'appel quand son tampon est partagé : la mutation de C n'est
  visible que par la référence passée à l'appel. Aucun détachement
  n'existe pour `String` en `mut` (le runtime n'a pas d'équivalent
  pour les chaînes) : la validité des octets écrits reste une
  obligation du programmeur (FFI-F-03, §8.3).
- **FFI-F-03. `mut` — emprunt mutable.** Durée = l'appel, comme
  l'emprunt lecture, mais le pointeur C n'est pas `const` : C peut
  écrire dans les données prêtées (`Array[T]`, `String` — les
  octets, jamais la longueur ; `extern struct` — les champs).
  Écrire dans les octets d'une `String` prêtée en `mut` peut y
  introduire des octets non UTF-8 ou des NUL : la chaîne TOM reste
  une suite d'octets de même longueur, sa validité UTF-8 après
  l'appel est une obligation du programmeur. Admis sur : `Array[T]`,
  `String`, `extern struct`. Sur un scalaire ou un opaque, `mut`
  est sans effet distinct du passage par valeur et est refusé
  (TOM-TYPE-031 : le mode serait mensonger).
- **FFI-F-04. `owned` — transfert de propriété à C.** Admis sur :
  types opaques et `extern struct`. Sur un opaque, c'est une
  **annotation sans effet de code** : la durée de vie était déjà à
  la charge du programmeur (FFI-E-03) ; `owned` la documente dans
  la signature — après l'appel, TOM ne doit plus utiliser la
  valeur. Sur un `extern struct`, le code produit **ne relâche pas
  la boîte** après l'appel : C en devient propriétaire et la libère
  par `tom_ffi_free`, ou la rend à TOM par un appel ultérieur.
  **Interdit sur `Array` et `String`** (TOM-TYPE-031) : leur tampon
  vit dans une allocation TOM à en-tête (compteur, longueur,
  capacité) que C ne peut pas libérer correctement. Interdit aussi
  sur les scalaires, `CString` et `Option[opaque]` (TOM-TYPE-031).
- **FFI-F-05. Pinning et durée des emprunts.** La validité de tout
  pointeur prêté (emprunt lecture, `mut`, `str_as_cstr`) est
  **bornée à la durée de l'appel** qui le prête. Le runtime ne
  déplace jamais les allocations (pas de GC déplaçant) : l'adresse
  est stable pendant l'appel. En revanche : muter un tableau prêté
  depuis un callback invoqué pendant l'appel, ou conserver un
  pointeur prêté après le retour de l'appel, sont des obligations
  du programmeur (§8) — jamais des garanties de TOM. Le compilateur
  ne suit pas les pointeurs une fois la frontière franchie.
- **FFI-F-06. `out` — paramètre écrit par C.** C reçoit un pointeur
  vers l'emplacement à écrire : scalaire `T` → `T *` ; opaque
  `Nom` → `Nom *` au niveau du typedef, c'est-à-dire un pointeur
  vers le pointeur opaque (`T **` au niveau ABI, patron
  `sqlite3_open`) ; `extern struct` → `Nom **`, et une **boîte
  fraîche** (zéro-initialisée, FFI-E-09) est allouée avant l'appel
  et son adresse passée à C, qui peut écrire les champs par le
  pointeur ou remplacer la boîte. Admis sur : scalaires (dont
  `Byte`), opaques, `extern struct`, `Option[opaque]` (C écrit
  `NULL` ou un pointeur). Interdit sur `Array`, `String`,
  `CString`, callbacks (TOM-TYPE-031).
- **FFI-F-07. Argument d'un paramètre `out` à l'appel.** L'argument
  doit être **le nom d'une variable locale `let mut`** — ni un
  littéral, ni une expression, ni un champ, ni un élément de
  tableau, ni une variable immuable (`let`). Vérifié par le
  typechecker ; toute autre forme : **TOM-TYPE-032**. Après
  l'appel, la variable contient la valeur écrite par C (pour un
  `extern struct` : la boîte fraîche, éventuellement remplacée par
  C). Le type de la variable doit être exactement le type déclaré
  du paramètre (règles ordinaires, TOM-TYPE-001 sinon).

### 6.5 Matrice mode × type (vérification statique)

- **FFI-F-08.** La matrice suivante est normative. « ✓ » = admis,
  « — » = refusé par **TOM-TYPE-031** (mode incompatible avec le
  type), dans une déclaration `extern` comme `export`.

  | Type du paramètre | (défaut) | `mut` | `owned` | `out` |
  |---|---|---|---|---|
  | `Int`, `UInt`, `Float`, `Bool`, `Byte` | ✓ | — | — | ✓ |
  | type opaque | ✓ | — | ✓ | ✓ |
  | `Option[opaque]` | ✓ | — | — | ✓ |
  | `extern struct` | ✓ | ✓ | ✓ | ✓ |
  | `Array[T]` (T admis, FFI-D-02) | ✓ | ✓ | — | — |
  | `String` | ✓ | ✓ | — | — |
  | `CString` | ✓ | — | — | — |
  | callback `fn(...) -> ...` | ✓ | — | — | — |
  | `Unit` (paramètre) | — (TOM-TYPE-023) | — | — | — |

- **FFI-F-09.** Les modes ne s'appliquent ni au type de retour, ni
  aux champs d'`extern struct`, ni aux types de callback : un mode
  écrit à l'une de ces places est une forme fautive
  (TOM-PARSE-013 si la forme n'est pas analysable, TOM-TYPE-031 si
  elle l'est mais désigne un emplacement sans mode).

---

## 7. Niveau C — callbacks, exports, en-tête, bibliothèques partagées

### 7.1 Callbacks

```tom
unsafe module

extern def trie(tab: Array[Int], cmp: fn(Int, Int) -> Int) -> Unit

def compare(a: Int, b: Int) -> Int:
    if a < b:
        return -1
    if a > b:
        return 1
    return 0
```

- **FFI-G-01.** Un paramètre `extern` de type `fn(P, ...) -> R`,
  avec `P` et `R` ∈ {scalaires, `Byte`, types opaques}, est un
  **pointeur de fonction C** : `R (*)(P, ...)` selon les
  correspondances du §3. Tout autre type dans la signature du
  callback (`Array`, `String`, `CString`, `extern struct`,
  `Option`, fonction imbriquée) : **TOM-TYPE-030**.
- **FFI-G-02.** À l'appel, l'argument d'un paramètre callback doit
  être : le **nom d'une `def` de niveau fichier** de signature
  correspondante (types égaux après correspondance du §3), ou une
  **lambda sans capture**. Une lambda **avec captures** est
  refusée : **TOM-TYPE-033** (un pointeur de fonction C ne peut pas
  porter l'environnement d'une fermeture TOM). Une `def` de
  signature incompatible, une valeur fonction quelconque (variable
  de type `fn`, fonction de trait) ou toute autre expression :
  TOM-TYPE-033 également.
- **FFI-G-03.** Durée d'invocation : le callback peut être invoqué
  pendant l'appel qui l'enregistre, ou plus tard, **tant que le
  programme TOM vit** ; jamais après la fin de `main` (le code C
  qui conserverait le pointeur au-delà viole une obligation du
  programmeur, §8). Le pointeur transmis pour une `def` nommée est
  l'adresse d'un point d'entrée généré stable pendant toute
  l'exécution ; pour une lambda sans capture, de même.
- **FFI-G-04.** Fils d'exécution : le runtime TOM n'est **pas** sûr
  face à des rappels depuis des fils d'exécution étrangers sans
  synchronisation externe (les compteurs de références ne sont pas
  atomiques). Invoquer un callback TOM depuis un fil créé par C
  sans synchronisation externe est une obligation du programmeur
  (§8), jamais une garantie.
- **FFI-G-05.** Erreurs : une erreur d'exécution TOM levée dans un
  callback appelé depuis C (débordement, contrat violé, accès hors
  bornes…) **arrête le processus** avec le régime ordinaire
  (message, code de sortie 101) : les erreurs TOM ne traversent pas
  la frontière — aucun `Result` n'est fabriqué pour C, aucune
  reprise n'est tentée après le retour en C.

### 7.2 Exports

```tom
export def carre(x: Int) -> Int:
    return x * x
```

- **FFI-G-06.** `export def nom(...)` déclare une fonction TOM dont
  la signature suit **les mêmes règles FFI** que les signatures
  `extern` : types admis (§3.1), prototypes dérivés (§4), modes
  admis (§6, matrice FFI-F-08). Le programme produit expose le
  **symbole C de nom exact `nom`**, appelable par du code C lié ou
  chargé, avec le prototype dérivé de la signature.
- **FFI-G-07.** Un `export def` n'est admis que dans le **module
  principal** du programme construit (le fichier d'entrée de
  `tomc build` / `tomc run`). Dans tout autre module du programme :
  **TOM-TYPE-034**. Une signature d'export non conforme (type non
  admis, retour interdit, mode incompatible — ce dernier cas reste
  TOM-TYPE-031) : TOM-TYPE-034. Le corps d'un `export def` est un
  corps TOM ordinaire (contrats admis, règles ordinaires) ; la
  fonction reste appelable depuis TOM par son nom, comme une `def`.
- **FFI-G-08.** Un module contenant un `export def` n'a pas à être
  `unsafe module` : exporter n'expose le programme à aucun code C
  entrant autre que les appels eux-mêmes, dont les arguments sont
  reçus selon les règles du §6 (les obligations du §8 s'appliquent
  aux valeurs reçues de C : un pointeur reçu n'est jamais
  déréférencé par TOM hors des règles des types opaques et des
  `extern struct`). En revanche, un `export def` dont le corps
  appelle des fonctions `extern` suit le régime ordinaire
  (FFI-A-01, FFI-A-02).

### 7.3 En-tête généré : `--header`

- **FFI-G-09.** `tomc build --header <chemin>` écrit, en plus du
  produit ordinaire, un **en-tête C** des exports du programme :
  la garde et la macro de version (FFI-B-03), les typedefs des
  types opaques et les déclarations des `extern struct` exportés
  ou traversant une signature d'export, les **prototypes dérivés**
  (§4) de chaque `export def`, et les déclarations des aides
  publiques `tom_ffi_abi_version`, `tom_ffi_alloc`, `tom_ffi_free`.
  L'en-tête est autonome : il inclut `<stdint.h>`, `<stdbool.h>` et
  ne suppose rien d'autre. Il est déterministe (même programme,
  même en-tête, octet pour octet).
- **FFI-G-10.** `--header` sans aucun `export def` dans le module
  principal produit un en-tête réduit à la garde, à la macro de
  version et aux aides publiques — ce n'est pas une erreur.
  `--header` est accepté par `build` seulement ; avec toute autre
  commande : refus d'usage (code de sortie 2, régime ordinaire des
  options, comme `--no-pgo` hors de ses commandes).

### 7.4 Bibliothèques partagées : `--shared`

- **FFI-G-11.** `tomc build --shared` produit une **bibliothèque
  partagée** (`.so` sur la plateforme de référence) au lieu d'un
  exécutable : **sans `main`**, runtime inclus, seuls les symboles
  des `export def` (et les aides `tom_ffi_*`) sont visibles ; tout
  autre symbole TOM est local à la bibliothèque. Les deux backends
  supportent `--shared` (C11 : compilation en objet partagé par
  TOM_CC ; LLVM : même chaîne que `build --backend llvm`, produit
  partagé). Tout échec d'outillage suit le régime ordinaire
  (TOM-BUILD-001 côté C11, TOM-BUILD-004 côté LLVM).
- **FFI-G-12.** En mode `--shared`, la présence d'un `main` n'est
  **pas exigée** (dérogation à TOM-NAME-004, propre à ce mode) ;
  si le module principal définit un `main`, il n'est ni requis ni
  exporté comme point d'entrée de la bibliothèque (il reste une
  fonction interne, sauf s'il est lui-même déclaré `export`, ce
  que sa signature `def main() -> Int` ne permet pas : TOM-TYPE-034
  si tenté). `--shared` se combine avec `--header` (patron
  recommandé : livrer la bibliothèque et son en-tête) et avec
  `--link`. Avec `run`, `check`, `ir`, `test`, `fmt`, `lint` :
  refus d'usage (code 2).

---

## 8. Règles de sûreté

### 8.1 Ce qui reste unsafe

- **FFI-H-01.** Tout ce que la FFI touche reste dans le monde
  `unsafe` : le compilateur ne prouve rien sur le code C appelé,
  sur les pointeurs reçus, ni sur le respect des durées déclarées.
  La frontière est **déclarative** : signatures, modes et types
  disent ce que TOM attend ; C peut toujours mentir.

### 8.2 Ce qui est vérifié par le compilateur

- **FFI-H-02.** Sont vérifiés statiquement, avec diagnostics
  stables : le confinement au module `unsafe module` et aux blocs
  `unsafe:` (TOM-TYPE-021, TOM-TYPE-022, TOM-PARSE-011) ; les types
  admis par contexte (TOM-TYPE-023, TOM-TYPE-030, TOM-TYPE-034) ;
  la matrice mode × type (TOM-TYPE-031) ; la forme des arguments
  `out` (TOM-TYPE-032) ; la conformité des callbacks
  (TOM-TYPE-033) ; la place des exports (TOM-TYPE-034) ; les formes
  syntaxiques nouvelles (TOM-PARSE-013). À l'exécution, seul
  `int_to_byte` ajoute un contrôle (TOM-RUN-012).

### 8.3 Ce qui est obligation documentée du programmeur

- **FFI-H-03.** La violation de chacune des obligations suivantes
  est un comportement indéfini du programme entier (corruption
  mémoire possible), sans diagnostic TOM exigible : ne pas écrire
  par un pointeur d'emprunt lecture ; ne pas conserver ni libérer
  un pointeur prêté après le retour de l'appel (FFI-F-05) ; ne pas
  muter un tableau prêté depuis un callback pendant l'appel qui le
  prête ; utiliser `<nom>_len` pour les `String` prêtées
  (FFI-D-03) ; garantir la plage d'un paramètre C `int` 32 bits
  (FFI-D-05) ; libérer exactement une fois, par `tom_ffi_free`,
  une boîte reçue en `owned`, ou la rendre à TOM ; ne pas invoquer
  un callback après la fin de `main` (FFI-G-03) ni depuis un fil
  étranger sans synchronisation (FFI-G-04) ; garantir la validité
  UTF-8 d'une `String` après écriture en mode `mut` (FFI-F-03) ;
  faire correspondre la structure C réelle à la déclaration
  `extern struct` (pas de champs de bits ni `packed`, FFI-E-12) ;
  respecter la durée de vie des `CString` empruntés (FFI-E-18).

---

## 9. Diagnostics de la 1.3 (récapitulatif)

- **FFI-I-01.** Nouveaux codes alloués (enregistrés dans
  `spec/diagnostics.toml`, jamais réutilisés ensuite) :

  | Code | Objet | Section |
  |---|---|---|
  | TOM-RUN-012 | `int_to_byte` hors de [0, 255] | FFI-C-06 |
  | TOM-TYPE-030 | type non admis : champ d'`extern struct`, signature de callback | FFI-C-02 |
  | TOM-TYPE-031 | mode de propriété incompatible avec le type | FFI-F-08 |
  | TOM-TYPE-032 | argument d'un paramètre `out` non conforme | FFI-F-07 |
  | TOM-TYPE-033 | callback non conforme (captures, signature, forme) | FFI-G-02 |
  | TOM-TYPE-034 | `export` hors module principal ou signature d'export non conforme | FFI-G-07 |
  | TOM-PARSE-013 | forme syntaxique fautive d'une déclaration FFI 1.3 | FFI-I-02 |

- **FFI-I-02.** TOM-PARSE-013 est alloué (et non réutilisé un code
  existant) parce qu'aucun code PARSE existant ne désigne les
  formes nouvelles : TOM-PARSE-008 vise les `enum`/`struct` TOM
  ordinaires, TOM-PARSE-011 la seule ligne `unsafe module`.
  TOM-PARSE-013 couvre : `extern type` sans nom ou avec un corps,
  `extern struct` sans champ ou champ mal formé, `export` non suivi
  de `def`, mode écrit à une place non analysable comme paramètre
  FFI. Toute forme **analysable** mais sémantiquement
  fautive relève des codes TYPE du tableau FFI-I-01, pas de
  TOM-PARSE-013.
- **FFI-I-03.** Codes existants dont le résumé est mis à jour sans
  changement de code ni de régime : TOM-TYPE-021 (étendu aux accès
  aux champs d'`extern struct` et aux fonctions FFI du prélude),
  TOM-TYPE-022 (étendu à `extern type` et `extern struct`),
  TOM-TYPE-023 (liste des types admis portée à l'ensemble 1.3,
  FFI-C-02).

---

## 10. Matrice de parité C11 / LLVM

- **FFI-J-01.** Chaque règle de la présente spécification vaut pour
  les deux backends. En particulier : correspondances du §3
  (types LLVM de FFI-C-10), prototypes dérivés du §4, disposition
  des `extern struct` (FFI-E-12 : struct C déclarée / type struct
  miroir LLVM appuyé sur le layout de la cible), modes (§6 : les
  modes ne changent pas le code émis autrement que par le prototype
  et, pour `owned` sur `extern struct`, la suppression de la
  relâche après l'appel — identique dans les deux backends),
  callbacks (§7.1 : points d'entrée générés dans les deux
  backends), exports, `--header` (en-tête unique, indépendant du
  backend) et `--shared` (FFI-G-11).
- **FFI-J-02.** Critère de conformité : le corpus FFI de
  l'implémentation devra compiler et exécuter chaque programme de
  test avec les deux backends, avec sorties, codes de sortie et
  codes d'erreur identiques — le régime de parité ordinaire
  (OD-078 point 4), étendu aux programmes FFI liés par `--link`.

---

## 11. Limites et horizons

- **FFI-K-01.** Ne font **pas** partie de la 1.3 : l'accès aux
  variables globales C ; les unions C ; les champs de bits et le
  `packed` (FFI-E-12) ; les fonctions C variadiques ; les callbacks
  avec captures (refusés, FFI-G-02) ; la FFI depuis un module sûr ;
  toute plateforme autre que Linux x86-64 (FFI-B-06) ; un type
  entier 32 bits (contourné par FFI-D-05).
- **FFI-K-02.** Horizons nommés, **pas des livrables** de la 1.3 :
  la liaison des tables de finales **Syzygy via Fathom** pour
  SYBIL-TOM (consommatrice attendue des types opaques, des
  `Array[Byte]` prêtés et des callbacks) et le **pont Rust de
  TOM UI** (mission TOM UI & SENTINEL GPX : le moteur Rust/wgpu
  sera appelé depuis TOM par cette FFI ; les types opaques y
  porteront les handles graphiques et les callbacks y porteront
  les événements). Ces horizons justifient des choix de la présente
  spécification (opaques d'abord, callbacks sans captures) sans
  rien y ajouter : aucune règle ci-dessus ne dépend d'eux.
