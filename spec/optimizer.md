# TOM Optimizer — couche d'optimisation intermédiaire (1.5)

Source de vérité de la couche **TOM Optimizer** (OD-099). Cette
couche est l'ensemble des transformations et analyses qui opèrent
sur la TOM-IR (`spec/ir.md`) ou l'alimentent **une seule fois**, en
amont des backends, pour ne pas réimplémenter chaque optimisation
dans chaque backend. Elle vit en fin de passe 5 : l'IR est produite
par l'émetteur (`compiler/ir/ir.c`), puis transformée par
l'Optimizer (`compiler/ir/optimizer.c`) avant d'être sérialisée
(`tomc ir`) ou consommée par le backend LLVM.

```text
AST typée ──► passe 5 (vérificateur + analyse PGO) ──► émetteur IR
        ──► TOM Optimizer (analyses et transformations sur l'IR)
        ──► backend LLVM
        ──► sérialisation « tomc ir »
```

Le backend C11 consomme l'AST typée (OD-077 point 3, inchangé) : il
ne voit pas l'Optimizer. La parité entre backends reste
**comportementale**, vérifiée par le corpus différentiel (§6) : un
programme optimisé et le même programme non optimisé produisent des
sorties, des codes de sortie et des codes d'erreur d'exécution
identiques, sur les deux backends.

**Règle permanente (Thomas, feuille de route)** : aucune
optimisation de cette couche ne sacrifie silencieusement une
garantie du langage. Chaque passe définit donc ses conditions de
sûreté ci-dessous ; tout cas non couvert par une condition est
laissé **strictement intact**.

## 1. Périmètre de la couche

Font partie de la couche TOM Optimizer :

- **le PGO (1.2, OD-096, `spec/pgo.md`)** : analyse d'intervalles de
  la passe 5 et émission des formes natives suffixées `n`. Le PGO
  est la première analyse de la couche ; la 1.5 le **situe** dans
  l'architecture sans changer ni son comportement, ni ses règles,
  ni son option `--no-pgo`. L'Optimizer de la 1.5 opère **après**
  l'émission : il voit donc les formes natives comme des
  instructions ordinaires de l'IR, non fautives par construction
  (règle OPT-F-03) ;
- **le pliage de constantes** (§2, règles OPT-F) ;
- **l'élimination de code mort** (§3, règles OPT-D).

Toute transformation future sur l'IR (simplifications,
optimisations mémoire de la feuille de route 1.5) devra être
spécifiée dans ce fichier, avec ses conditions de sûreté, avant
d'être implémentée.

L'Optimizer ne produit **aucun diagnostic**, ne modifie **aucun**
statut d'obligation de contrat, et ne change ni l'ordre
d'évaluation, ni les positions portées par les instructions qu'il
laisse intactes. Les instructions qu'il remplace sont des
constantes, qui ne peuvent pas échouer : la position disparaît
avec l'opération, comme pour les formes natives du PGO.

## 2. Pliage de constantes (OPT-F)

- **OPT-F-01 (forme).** Quand les deux opérandes (ou l'opérande
  unique) d'une instruction sont des temporaires définis par des
  instructions `const` de la même fonction, l'instruction est
  remplacée par `%t = const <résultat> : <type du résultat>`.
  Opérations binaires pliables : `iadd isub imul idiv imod`,
  `uadd usub umul udiv umod`, `fadd fsub fmul fdiv`, leurs formes
  natives suffixées `n`, `cmp`, `eq`. Opérations unaires pliables :
  `ineg`, `inegn`, `fneg`, `not`. Un `cbr` dont la condition est
  une constante `Bool` devient un `br` vers la branche prise
  (OPT-D-01 élimine ensuite les blocs devenus inaccessibles).
- **OPT-F-02 (arithmétique entière vérifiée : pliage gardé).** Pour
  les formes vérifiées (`iadd isub imul idiv imod ineg` et formes
  `UInt` non suffixées), le pliage n'a lieu que si l'opération ne
  peut pas échouer, jugé en arithmétique élargie exacte dans le
  compilateur : pas de débordement hors de la plage du type
  (`[INT64_MIN, INT64_MAX]` pour `Int`, `[0, UINT64_MAX]` pour
  `UInt` — soustraction `UInt` comprise), diviseur non nul pour
  `idiv imod udiv umod`, pas de cas `INT64_MIN / -1` ni
  `INT64_MIN % -1`, pas de négation de `INT64_MIN`. Dans tous les
  autres cas, l'instruction est laissée intacte : l'erreur
  TOM-RUN-001 / TOM-RUN-002 est levée à l'exécution, à la même
  position, exactement comme sans Optimizer.
- **OPT-F-03 (formes natives : pliage libre).** Les formes
  suffixées `n` sont non fautives par construction (preuve PGO,
  OD-096) : elles se plient sans garde supplémentaire, par
  l'arithmétique du type (le résultat est celui que l'opération
  native aurait produit).
- **OPT-F-04 (flottants : pliage libre, aller-retour exact).**
  `fadd fsub fmul fdiv fneg` suivent IEEE-754 et ne peuvent pas
  échouer ; la division par zéro donne ±infini ou NaN, pliables
  comme les autres résultats. La constante résultat est réémise
  dans le format texte des constantes `Float` de l'IR (`%a`,
  hexadécimal exact) : elle se relit à l'identique (le backend LLVM
  la décode par `strtod` en bits exacts). Un NaN plié est réémis
  sous la forme canonique `nan` de `%a`.
- **OPT-F-05 (comparaisons et logique).** `cmp` et `eq` sur
  constantes se plient en constante `Bool`, avec la sémantique du
  langage (OD-049 : Float suit IEEE-754 — NaN ≠ NaN, −0 = 0 ; les
  comparaisons avec NaN sont fausses ; égalité des chaînes par
  valeur, la forme échappée de l'IR étant canonique). `not` sur
  constante `Bool` se plie de même. Types scalaires concernés :
  `Int`, `UInt`, `Float`, `Bool`, et `String` pour `eq` seulement.
- **OPT-F-06 (hors périmètre).** Ne sont jamais pliés : les appels
  (`call`, `call.closure`, `call @builtin.*` — y compris les
  builtins purs : leur évaluation reste à l'exécution), `get.index`
  (peut échouer, TOM-RUN-008), `get.tag` / `get.field` (leurs
  opérandes ne sont pas des `const` scalaires), les constructions
  `make.*`, `closure`, et toute instruction dont un opérande n'est
  pas une constante connue.

## 3. Élimination de code mort (OPT-D)

- **OPT-D-01 (blocs inaccessibles).** Après le pliage des
  branchements (OPT-F-01), tout bloc non atteignable depuis le bloc
  `entry` par les terminateurs `br` / `cbr` est supprimé, avec ses
  instructions. Sûreté par construction : ces instructions ne
  s'exécutent jamais, pièges compris — aucune erreur d'exécution
  possible n'est retirée d'un chemin réel.
- **OPT-D-02 (instructions à résultat inutilisé : liste blanche).**
  Une instruction dont le temporaire résultat n'est utilisé par
  aucune autre instruction de la fonction est supprimée si, et
  seulement si, son opération est dans la liste blanche suivante —
  opérations **sans effet de bord et non fautives** :
  `const`, `load`, arithmétique native (formes suffixées `n`),
  arithmétique flottante (`fadd fsub fmul fdiv fneg`), `cmp`, `eq`,
  `not`, `get.tag`, `get.field`. L'élimination est itérée jusqu'à
  point fixe (la suppression d'une instruction peut rendre son
  opérande inutilisé).
- **OPT-D-03 (exclusions, et pourquoi).** Ne sont **jamais**
  supprimées par OPT-D-02, même à résultat inutilisé :
  - l'arithmétique entière **vérifiée** (`iadd isub imul idiv imod
    ineg`, formes `UInt`) : elle peut lever TOM-RUN-001 /
    TOM-RUN-002 — la supprimer changerait le comportement (un
    débordement dans une expression inutilisée doit toujours
    lever son erreur) ;
  - `get.index` : bornes vérifiées, TOM-RUN-008 ;
  - `call`, `call.closure`, `call @builtin.*` : effets inconnus ou
    observables ;
  - `retain` / `release` : discipline de comptage de références —
    ne jamais déséquilibrer une paire ;
  - `make.*` et `store`, `set.*`, `detach` : propriété et effets
    mémoire ;
  - `check.contract` : OD-069 — un contrôle de contrat est toujours
    exécuté, PROVED ou non ;
  - `alloc` : emplacements du bloc `entry`, structure de la
    fonction (les `load` / `store` qui s'y rapportent restent
    cohérents sans lui être subordonnés par cette passe).
  Aucune élimination de `store` mort n'est faite dans ce chantier.
- **OPT-D-04 (terminateurs).** `br`, `cbr`, `ret` et `unreachable`
  ne sont jamais supprimés par OPT-D-02 ; un `cbr` n'est transformé
  que par OPT-F-01.

## 4. Option `--no-opt` (OPT-C)

- **OPT-C-01.** `tomc build`, `tomc run` et `tomc ir` acceptent
  `--no-opt` (au précédent de `--no-pgo`, OD-096) : l'Optimizer est
  désactivé et l'IR produite est **strictement identique** à celle
  de la 1.4.0 pour tout programme (à PGO égal). Le défaut est
  l'activation de l'Optimizer. L'option est refusée (code 2, usage)
  avec les autres commandes. `--no-opt` et `--no-pgo` se combinent
  librement.
- **OPT-C-02.** Le backend C11, qui ne consomme pas l'IR, est
  insensible à `--no-opt` : l'option n'y change ni le code produit
  ni le comportement (parité comportementale, §1).

## 5. Auto-hébergement

tomc-sh n'implémente pas l'Optimizer (précédent OD-093 pour ZÊTA et
OD-096 point 7 pour le PGO) : la parité d'auto-hébergement est
comportementale, et le point fixe stage2.c ≡ stage3.c est insensible
à l'Optimizer, qui n'agit que sur l'IR du bootstrap C (consigné
dans `spec/selfhost.md` §6).

## 6. Validation exigée

- Corpus différentiel dédié (`tests/optimizer/`, harnais
  `scripts/run_optimizer_tests.sh`) : chaque programme est compilé
  et exécuté en trois configurations — C11, LLVM optimisé, LLVM
  `--no-opt` (plus LLVM `--no-opt --no-pgo` pour les cas
  d'interaction avec le PGO) ; sorties, codes de sortie et codes
  d'erreur doivent être identiques, et la sortie est épinglée par
  un fichier `.expected`. Le corpus couvre : pliages entiers sûrs,
  pièges **non pliés** (débordement constant, division par zéro
  constante, `INT64_MIN / -1`, négation de `INT64_MIN` — même
  erreur à l'exécution dans toutes les configurations), pliages
  flottants (dont infini et NaN), pliage de branchement et blocs
  morts, instructions mortes éliminables et non éliminables (un
  débordement inutilisé lève toujours TOM-RUN-001), interactions
  avec le PGO (formes natives pliées).
- Motifs d'IR épinglés par cas (`.expect_opt` / `.expect_kept`) :
  l'IR optimisée doit contenir les constantes pliées attendues et
  ne plus contenir les instructions éliminées ; l'IR `--no-opt`
  doit contenir les formes d'origine.
- Les instantanés `tests/ir` ne changent que par un pliage ou une
  élimination conforme à ce document ; chaque changement est relu
  contre cette spécification.
- Corpus PGO préexistant (`tests/pgo/`) : ses motifs d'émission
  (`expect_ir` / `expect_checked`) portent sur l'émission de la
  passe 5, donc ils sont vérifiés sur l'IR `--no-opt` depuis la
  1.5 ; ses quatre configurations d'exécution restent inchangées
  et couvrent l'IR optimisée (amendement documentaire de
  `spec/pgo.md` §6, sans changement de comportement du PGO).
