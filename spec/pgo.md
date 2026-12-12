# TOM — Proof-Guided Optimization (PGO), 1.2

Source de vérité du PGO (OD-096). Le PGO est une optimisation de la
passe 5 et des deux backends : la passe 5 prouve, **opération par
opération**, l'absence de débordement d'opérations arithmétiques
entières du corps des fonctions ; les backends émettent alors
l'opération native au lieu de l'aide vérifiée du runtime. Tout ce
qui n'est pas prouvé est émis exactement comme en 1.1.2. Le PGO ne
change ni la sémantique du langage, ni les diagnostics, ni l'ordre
d'évaluation ; il ne supprime **aucun** contrôle de contrat
(`requires`/`ensures`, TOM-RUN-011 — OD-069 inchangé sur ce point).

## 1. Opérations concernées

Sont candidates, dans le corps des fonctions, des zêtas et des
lambdas :

- les nœuds binaires `+`, `-`, `*`, `/`, `%` dont le type est `Int`
  ou `UInt` ;
- le moins unaire sur `Int` ;
- les affectations composées `+=`, `-=`, `*=`, `/=`, `%=` sur `Int`
  ou `UInt` (l'opération est portée par le nœud d'affectation).

Sont **exclus** : les décalages (contrôle TOM-RUN-010 distinct), les
flottants (déjà natifs), les opérations dont un opérande est de type
abstrait `T`, les opérations des clauses de contrats (évaluées par
les aides vérifiées, comme tout le reste du fragment de preuve), et
toute opération dans un programme compilé avec `--no-pgo`.

## 2. Condition de preuve (par opération)

Une opération est dite **prouvée** quand l'analyse (§3) établit, au
point du programme où elle s'évalue, un intervalle pour chaque
opérande tel que :

- `+`, `-`, `*` : l'intervalle du résultat mathématique exact est
  inclus dans la plage du type (`[INT64_MIN, INT64_MAX]` pour `Int`,
  `[0, UINT64_MAX]` pour `UInt`) ;
- moins unaire : l'intervalle de l'opérande ne contient pas
  `INT64_MIN` ;
- `/`, `%` : en outre, l'intervalle du diviseur ne contient pas 0 ;
  et pour `Int`, le couple (dividende = `INT64_MIN`, diviseur = `-1`)
  est impossible (les deux intervalles ne contiennent pas
  simultanément ces valeurs).

Les intervalles sont calculés en entiers mathématiques exacts
(128 bits dans l'implémentation) : aucune hypothèse de dépassement
silencieux n'est jamais faite (OD-053).

## 3. L'analyse d'intervalles du corps

L'analyse est une interprétation abstraite **saine** et
**conservatrice**, exécutée par la passe 5 pour chaque fonction
(y compris les fonctions sans clause de contrat), chaque zêta et
chaque lambda. À chaque point du corps, elle associe à chaque
liaison locale de type `Int` ou `UInt` un intervalle (éventuellement
plein : la plage du type) qui **contient toutes les valeurs que la
liaison peut prendre à ce point, sur toutes les exécutions** qui
atteignent ce point en ayant satisfait les `requires` de la fonction
(lesquels sont vérifiés à l'entrée : si l'un échoue, le corps ne
s'exécute pas).

### 3.1 Amorçage

- Paramètres et liaisons non initialisées : intervalle plein, puis
  resserrement par les faits des clauses `requires` de la fonction
  (comparaisons du fragment de `spec/contracts.toml` §6.1,
  décomposées en faits linéaires et propagées comme en R2/R3).
- Les captures d'une lambda sont évaluées avec les intervalles du
  point de définition ; ses paramètres partent de l'intervalle plein
  (les `requires` n'existent pas pour les lambdas).

### 3.2 Intervalle d'une expression

Calculé compositionnellement :

- littéral : intervalle singleton (un littéral `Int` dont la valeur
  brute dépasse `INT64_MAX` donne l'intervalle plein) ;
- couple (moins unaire, littéral) annoté `neg_literal` (OD-020) :
  ce n'est pas une opération — les backends émettent une constante —
  et son intervalle est le singleton exact de l'opposé de la valeur
  brute ; en particulier `-9223372036854775808` vaut exactement
  `[INT64_MIN, INT64_MIN]`. Cette règle est **obligatoire** :
  composer l'intervalle plein du littéral brut par la négation
  donnerait `[-INT64_MAX, 2^63]`, qui ne contient pas la valeur
  réelle `INT64_MIN` et rendrait l'analyse non sûre (faux prouvé
  détecté par le fuzzing différentiel de la 1.2) ;
- liaison : son intervalle courant ;
- `-e` : négation de l'intervalle de `e`, resserrée à la plage du
  type de l'expression (toute valeur produite par un `Int` y tient ;
  une erreur éventuelle est levée avant la production) ;
- `e1 + e2`, `e1 - e2` : somme / différence d'intervalles ;
- `e1 * e2` : enveloppe des quatre produits des bornes ;
- `e1 / e2` : si l'intervalle de `e2` contient 0, intervalle plein ;
  sinon enveloppe des quatre quotients des bornes (division entière
  tronquée vers zéro, comme le langage) ;
- `e1 % e2` : si l'intervalle de `e2` contient 0, intervalle plein ;
  sinon borne par le module maximal du diviseur et le signe du
  dividende (le reste a le signe du dividende et un module
  strictement inférieur à celui du diviseur) ;
- `array_len(x)`, `byte_len(s)` : `[0, INT64_MAX]` ;
- `abs(e)` (`Int`) : enveloppe des valeurs absolues des bornes,
  plancher 0 ;
- tout le reste (appel, indexation, accès membre, conversion,
  littéral de tableau, valeur composite, décalage, comparaison…) :
  intervalle plein du type de l'expression. En particulier, la
  valeur d'un élément de tableau ou d'un champ est **pleine** :
  aucune hypothèse n'est faite sur le contenu des conteneurs.

Les sous-expressions sont toujours parcourues : une opération
imbriquée peut être prouvée même si l'opération englobante ne
l'est pas.

### 3.3 Instructions

- `let x = e` / `x = e` : l'intervalle de `x` devient celui de `e`
  (pour une cible membre ou indexée : aucun intervalle de liaison
  n'est mis à jour, les conteneurs restent opaques) ;
- affectation composée : l'opération est jugée (§2) avec, pour la
  cible, son intervalle courant (liaison) ou l'intervalle plein
  (membre/index) ; la liaison reçoit ensuite l'intervalle du
  résultat ;
- `if` : chaque branche est analysée dans l'environnement resserré
  par les faits de sa condition (et des négations des conditions
  précédentes de la chaîne `elif`, comme R3) ; l'environnement de
  sortie est l'**enveloppe** (borne à borne) des environnements de
  sortie des branches — et de l'environnement d'entrée s'il n'y a
  pas de `else` ;
- `while` / `for` : point fixe sur l'environnement de tête de
  boucle, amorcé par l'environnement d'entrée et nourri de
  l'enveloppe avec l'environnement de fin de corps, le corps étant
  resserré par les faits de la condition à chaque passage ; les
  bornes qui ne se stabilisent pas sont **élargies** à la plage du
  type. Le marquage des opérations du corps n'a lieu que sur le
  passage final, avec l'environnement de tête convergé : aucun
  marquage ne peut provenir d'un environnement intermédiaire.
  La variable d'un `for` reçoit l'intervalle plein du type des
  éléments. Après la boucle, l'environnement est l'environnement de
  tête convergé (sur-approximation de toutes les sorties, `break`
  compris) ;
- `match` : chaque bras est analysé dans une copie de
  l'environnement (les liaisons de motif reçoivent l'intervalle
  plein) ; sortie = enveloppe des bras ;
- `return`, expressions-instructions, blocs `unsafe:` (transparents)
  : parcours ordinaire ;
- une expression `if` ou `match` en position d'expression : son
  intervalle est l'enveloppe des intervalles de ses branches/bras,
  chacune resserrée comme ci-dessus.

### 3.4 Sûreté

L'analyse est saine par construction : chaque règle ci-dessus
sur-approxime l'ensemble des valeurs possibles. Les cas douteux —
liaison inconnue, fonction à trop de liaisons pour les tables,
forme non couverte — donnent l'intervalle plein, donc aucune
preuve. L'analyse ne produit **aucun** diagnostic et ne modifie
**aucun** statut d'obligation : ses résultats ne servent qu'à
l'émission (§4). En particulier, un échec d'analyse n'est jamais
visible pour l'utilisateur autrement que par l'absence d'allègement.

## 4. Émission

- Backend C11 : pour une opération prouvée, émission de l'opérateur
  C natif parenthésé (`(a + b)`, `(a / b)`, `(a % b)`, `(-a)`) ;
  sinon, l'aide vérifiée habituelle, à la même position.
- TOM-IR : l'émetteur produit la forme native suffixée `n`
  (`iaddn`, `isubn`, `imuln`, `idivn`, `imodn`, `uaddn`, `usubn`,
  `umuln`, `udivn`, `umodn`, `inegn` — `spec/ir.md` §4) pour une
  opération prouvée, la forme vérifiée sinon. Le backend LLVM
  abaisse les formes `n` en instructions natives (`add`, `sub`,
  `mul`, `sdiv`, `srem`, `udiv`, `urem` ; `inegn` en `sub 0, a`) et
  les formes ordinaires en appels aux aides, comme en 1.1.2.
- Les positions portées par les instructions et les aides sont
  inchangées ; une opération prouvée ne peut pas échouer, donc
  l'absence d'appel à l'aide ne retire aucun message possible.

## 5. Option `--no-pgo`

`tomc build`, `tomc run` et `tomc ir` acceptent `--no-pgo` :
l'analyse n'est pas utilisée et l'émission est intégralement celle
de la 1.1.2 (aides vérifiées partout, formes IR sans suffixe). Le
défaut est l'activation du PGO. L'option ne change rien d'autre.

## 6. Validation exigée

- Corpus différentiel dédié (`tests/pgo/`) : chaque programme est
  compilé et exécuté en quatre configurations (C11/LLVM ×
  PGO/`--no-pgo`) ; sorties, codes de sortie et codes d'erreur
  d'exécution doivent être **identiques**. Le corpus comprend des
  programmes qui débordent effectivement à l'exécution (le
  TOM-RUN-001/002 doit se produire, identique, dans les quatre
  configurations) et des programmes où la preuve ne doit surtout
  pas réussir (paramètre non borné, croissance en boucle, diviseur
  pouvant être nul, cas `INT64_MIN / -1` atteignable).
- Protocole de mutation du prouveur et de l'analyse : chaque
  mutation injectée dans les règles d'intervalle ou dans la
  condition de preuve doit être détectée par le corpus ou par les
  tests de contrats.
- Parité des backends : le corpus de parité existant reste vert ;
  les instantanés IR ne changent que là où une opération est
  prouvée (forme `n`), et chaque changement est relu contre cette
  spécification.
- 1.5 (OD-099, `spec/optimizer.md`) : l'IR par défaut étant
  désormais optimisée, les motifs d'émission du corpus
  (`expect_ir` / `expect_checked`) sont vérifiés sur l'IR
  `--no-opt`, qui est l'émission brute de la passe 5 ; une forme
  native sur constantes peut être pliée en constante dans l'IR
  optimisée sans que la preuve soit en cause. Le comportement
  différentiel des quatre configurations, lui, est inchangé et
  couvre aussi l'IR optimisée.
