# Matrice de conformité — contrats et zêtas (TOM 1.5, volet Conformance)

Inventaire des règles normatives testables de `spec/contracts.toml`
(contrats `requires`/`ensures` et prouveur) et de `spec/zeta.md`
(zêtas), avec, pour chacune, les cas qui la couvrent et son statut.
Cette matrice est contrôlée mécaniquement par
`scripts/check_matrice_conformance.py`, lancé par la section 10 de
`scripts/run_conformance.sh` : un cas référencé qui disparaît, une
règle qui perd sa couverture déclarée ou un cas des corpus visés non
référencé font échouer la conformité. Les trous se nomment, ils ne
se masquent pas (AGENT_MISSION.md).

## Convention d'identifiants

- `CT-<section>-<nn>` : règle de `spec/contracts.toml` ; `<section>`
  est le numéro de section de la spec (`1`, `2`, …, `6.3`, `6.7`,
  `10` pour les décisions OD-069 consignées au §10 de la spec).
- `ZT-<section>-<nn>` : règle de `spec/zeta.md` (même principe).
- `ZT-D-<nn>` : décision D-01 à D-12 de l'audit ZÊTA
  (`spec/OPEN_DECISIONS.md`, OD-082 à OD-093), dans ce qu'elle a de
  testable ; la ligne renvoie aux cas de la règle `ZT-*`
  correspondante quand elle existe.

## Statuts

- **COUVERT** : au moins un cas existant vérifie la règle (accepté,
  rejeté avec le diagnostic exact, ou exécution/rapport au statut
  attendu).
- **PARTIEL** : la règle est couverte indirectement ou pour une
  partie seulement de ses variantes ; la colonne « Énoncé » ou les
  notes de fin de section disent précisément ce qui manque.
- **TROU** : aucune couverture, avec la raison nommée (non testable
  automatiquement, écart spec/compilateur en attente d'arbitrage,
  comportement volontairement non figé…). La colonne « Cas » vaut
  alors « — ».

## Contrats (spec/contracts.toml)

| Id | Énoncé | Cas | Type | Statut |
|---|---|---|---|---|
| CT-1-01 | Clause après une instruction du corps : TOM-PARSE-009 | `tests/parser/P145_clause_apres_instruction.tom` | rejeté (diagnostic) | COUVERT |
| CT-1-02 | Clause hors d'un corps de fonction (niveau fichier, bloc `if`, bras de `match`) : TOM-PARSE-009 | `tests/parser/P146_clause_dans_if.tom` `tests/parser/P147_clause_niveau_fichier.tom` `tests/parser/P148_clause_dans_match.tom` | rejeté (diagnostic) | COUVERT |
| CT-1-03 | Plusieurs clauses de chaque sorte, dans n'importe quel ordre ; l'ordre du source est l'ordre d'évaluation | `tests/parser/P144_contrats_multiples.tom` `tests/compiler/X104_requires_multiples_ordres.tom` `tests/compiler/X085_ordre_requires.tom` `tests/compiler/X086_ordre_ensures.tom` | accepté + exécution | COUVERT |
| CT-1-04 | Un corps qui ne contient que des clauses est non vide (OD-028) ; une fonction non `Unit` sans retour reste refusée (TOM-TYPE-004) | `tests/parser/P143_contrats_simples.tom` | accepté | PARTIEL |
| CT-1-05 | `tomc fmt` formate les clauses comme les autres instructions et ne les réordonne jamais | `tests/fmt/FMT009_contrats.tom` | formatage | COUVERT |
| CT-2-01 | Clause de type non `Bool` : TOM-TYPE-016 | `tests/compiler/K071_clause_non_bool_requires.tom` `tests/compiler/K072_clause_non_bool_ensures.tom` | rejeté (diagnostic) | COUVERT |
| CT-2-02 | Opérateur `?` interdit dans une clause : TOM-TYPE-018 | `tests/compiler/K075_question_dans_clause.tom` | rejeté (diagnostic) | COUVERT |
| CT-2-03 | `result` réservé à `ensures` : TOM-TYPE-017 dans `requires` ; identifiant ordinaire (TOM-NAME-001) dans le corps | `tests/compiler/K073_result_dans_requires.tom` `tests/compiler/K074_result_dans_corps.tom` | rejeté (diagnostic) | COUVERT |
| CT-2-04 | Une clause ne peut pas nommer un `let` du corps : TOM-NAME-001 | `tests/compiler/K076_clause_let_corps.tom` | rejeté (diagnostic) | COUVERT |
| CT-2-05 | Affectation, `return`, `break`, `continue`, `match`, `for` exclus des clauses (ce sont des instructions, pas des expressions) | `tests/parser/P151_clause_sans_expression.tom` | rejeté (grammaire) | PARTIEL |
| CT-2-06 | Comparaisons chaînées interdites dans une clause, comme partout (TOM-PARSE-003) | `tests/parser/P149_contrats_commentaires.tom` | accepté | PARTIEL |
| CT-3-01 | `result` a le type de retour déclaré ; sur `Unit`, toute opération sur `result` est refusée, `ensures true` reste la forme utile | `tests/compiler/K085_ensures_unit_result.tom` `tests/compiler/K086_ensures_unit_vrai.tom` | rejeté + accepté | COUVERT |
| CT-3-02 | Égalité dans les clauses : mêmes règles que le corps — refus historique TOM-TYPE-001/006, puis égalité structurelle OD-073 (voir CT-10-04) | `tests/compiler/K080_generique_result_egalite.tom` `tests/compiler/K082_ensures_option_egalite.tom` | rejeté + accepté | COUVERT |
| CT-3-03 | Appel inexistant ou de mauvaise arité dans une clause : TOM-NAME-001 / TOM-TYPE-005 | `tests/compiler/K083_clause_fonction_inconnue.tom` `tests/compiler/K084_clause_arite.tom` | rejeté (diagnostic) | COUVERT |
| CT-3-04 | Fonction générique : clauses vérifiées une fois, paramètres de type abstraits ; aucune opération sur `T` | `tests/compiler/K080_generique_result_egalite.tom` `tests/compiler/K081_generique_result_passe.tom` | rejeté + accepté | COUVERT |
| CT-3-05 | Pureté : dans une `pure def`, une clause ne peut appeler que des fonctions pures (TOM-TYPE-013) ; appels impurs admis dans une fonction non pure | `tests/compiler/K077_pure_clause_impure.tom` `tests/compiler/K078_pure_clause_pure.tom` `tests/compiler/K079_clause_impure_non_pure.tom` | rejeté + accepté | COUVERT |
| CT-4-01 | `requires` évaluées à l'entrée, dans l'ordre du source, avant le corps ; clause fausse : le corps n'est pas exécuté | `tests/compiler/X079_requires_faux.tom` `tests/compiler/X083_requires_avant_corps.tom` `tests/compiler/X085_ordre_requires.tom` | exécution | COUVERT |
| CT-4-02 | Une erreur d'exécution levée pendant l'évaluation d'une clause est levée avec son propre code (la clause n'est pas « violée ») | `tests/compiler/X087_clause_erreur_propre.tom` `tests/compiler/X088_ensures_div_zero.tom` | exécution | COUVERT |
| CT-4-03 | `ensures` évaluées à chaque sortie : `return expr`, `return` sans valeur, fin implicite d'une fonction `Unit`, retour anticipé par `?` | `tests/compiler/X080_ensures_vrai.tom` `tests/compiler/X081_ensures_faux.tom` `tests/compiler/X082_ensures_apres_question.tom` `tests/compiler/X091_ensures_unit_fin_implicite.tom` | exécution | COUVERT |
| CT-4-04 | Chaque clause est évaluée exactement une fois par appel | `tests/compiler/X084_clauses_une_fois.tom` | exécution | COUVERT |
| CT-4-05 | Chaque activation récursive vérifie ses propres contrats ; récursion autorisée dans une clause | `tests/compiler/X089_contrats_recursion.tom` `tests/compiler/K089_clause_appel_recursif.tom` | exécution + accepté | COUVERT |
| CT-4-06 | Les contrats de `main` sont vérifiés comme ceux de toute fonction | `tests/compiler/X090_contrats_main.tom` `tests/parser/P152_contrats_sur_main.tom` | exécution + accepté | COUVERT |
| CT-4-07 | Clause fausse : erreur fatale, code de sortie 101, sortie standard vidée, jamais un `Result` rattrapable | `tests/compiler/X093_run011_stdout_vide.tom` | exécution | COUVERT |
| CT-4-08 | Une clause n'est ni un invariant de boucle ni une assertion du corps ; `assert` garde son rôle (TOM-RUN-003 distinct) | `tests/compiler/X100_contrats_commentaires.tom` | exécution | PARTIEL |
| CT-4-09 | `result` est une valeur, pas une variable : non réaffectable, sans adresse | — | — | TROU |
| CT-5-01 | Une obligation par clause et par fonction ; une fonction générique produit une obligation par clause, sur sa définition (pas une par spécialisation) | `tests/contracts/C024_generique_rapport.tom` `tests/contracts/C030_json_schema.tom` | rapport --contracts | COUVERT |
| CT-5-02 | Statuts : PROVED ne supprime pas le contrôle à l'exécution ; FAILED le conserve aussi (voir CT-10-02 pour la face non testable) | `tests/contracts/C001_constante_vraie.tom` `tests/contracts/C002_constante_fausse.tom` | rapport --contracts | COUVERT |
| CT-5-03 | UNKNOWN n'est produit par aucune règle en 0.4 ; TOM-VERIFY-001 n'est émis pour aucune obligation | `scripts/check_matrice_conformance.py` | contrôle mécanique (section 10 de la conformité : aucun instantané du corpus ne contient UNKNOWN ni TOM-VERIFY-001) | COUVERT |
| CT-5-04 | FAILED est signalé par l'avertissement TOM-VERIFY-002, non bloquant | `tests/contracts/C002_constante_fausse.tom` `tests/contracts/C042_r4_refute.tom` `tests/contracts/C048_refutee_une_sortie.tom` `tests/contracts/C050_et_appel_hors_fragment.tom` | rapport --contracts + stderr | COUVERT |
| CT-5-05 | Niveaux P0 à P5 : ordre d'affichage du rapport, du plus urgent au moins urgent, sans aucune sémantique | `tests/contracts/C026_niveaux_ordre.tom` | rapport --contracts (humain) | COUVERT |
| CT-6.1-01 | Fragment prouvable (F) : littéraux Int/UInt/Bool, variables Int, opérateurs du fragment ; tout le reste (Float, String, Array, membre, index, appels, Option/Result/enum/struct) ne prouve rien | `tests/contracts/C008_nan.tom` `tests/contracts/C012_tableau_longueur.tom` `tests/contracts/C013_appel_impur.tom` `tests/compiler/X094_contrat_flottant.tom` `tests/compiler/X095_contrat_chaine.tom` `tests/compiler/X096_contrat_tableau.tom` `tests/compiler/X099_contrat_enum.tom` | rapport --contracts + exécution | COUVERT |
| CT-6.2-01 | R1 : évaluation constante vraie → PROVED | `tests/contracts/C001_constante_vraie.tom` | rapport --contracts | COUVERT |
| CT-6.2-02 | R1 : évaluation constante fausse → FAILED | `tests/contracts/C002_constante_fausse.tom` | rapport --contracts | COUVERT |
| CT-6.2-03 | R1 : évaluation constante qui lèverait une erreur (débordement, division par zéro) → ni PROVED ni FAILED | `tests/contracts/C009_debordement_constant.tom` `tests/contracts/C010_div_zero_constante.tom` | rapport --contracts | COUVERT |
| CT-6.2-04 | R1 ne touche jamais aux flottants, aux chaînes, aux tableaux ni aux appels, même constants | `tests/contracts/C007_flottant_constant.tom` `tests/contracts/C011_chaine_constante.tom` | rapport --contracts | COUVERT |
| CT-6.3-01 | R2 : extraction d'intervalles des faits (`==`, `<=`, `<`, `>=`, `>` sur littéral Int) et décision par intervalles | `tests/contracts/C014_intervalles.tom` `tests/contracts/C003_preuve_combinee.tom` | rapport --contracts | COUVERT |
| CT-6.3-02 | R2 : `not (comparaison)` retourne l'opérateur du fait extrait | `tests/contracts/C043_fait_not.tom` | rapport --contracts | COUVERT |
| CT-6.3-03 | R2 : une conjonction de faits fournit chaque fait ; une disjonction ne fournit aucun intervalle | `tests/contracts/C044_disjonction_sans_fait.tom` | rapport --contracts | COUVERT |
| CT-6.3-04 | R2 : une comparaison entre deux expressions linéaires dont l'une a un intervalle connu borne l'autre par décalage | `tests/contracts/C045_decalage_lineaire.tom` | rapport --contracts | COUVERT |
| CT-6.3-05 | R2 : décision dans le sens vrai (PROVED), dans le sens faux (FAILED), ou intervalles qui se chevauchent (ni l'un ni l'autre) | `tests/contracts/C014_intervalles.tom` `tests/contracts/C015_intervalles_refutation.tom` `tests/contracts/C053_faits_requires_successifs.tom` | rapport --contracts | COUVERT |
| CT-6.3-06 | R2 (1.2, OD-096) : la multiplication par une constante non nulle est admise dans les formes linéaires ; la division et le reste en restent exclus (voir CT-6.8-02) | `tests/contracts/C031_multiplication_non_lineaire.tom` `tests/contracts/C038_r2_constante.tom` `tests/contracts/C039_r2_constante_negative.tom` | rapport --contracts | COUVERT |
| CT-6.3-07 | R2 : bornes calculées en entiers exacts ; une borne qui sort de la plage Int est ramenée et la sous-expression est marquée « débordement possible » — aucune preuve R2 ne peut l'utiliser (voir l'écart EC-2 dans le rapport de volet) | `tests/contracts/C033_uint_fausse_vacuite.tom` `tests/contracts/C051_borne_sans_debordement.tom` | rapport --contracts | PARTIEL |
| CT-6.3-08 | R2 : faits contradictoires → intervalle vide → sortie inatteignable, obligation PROVED par vacuité, raison explicite au rapport | `tests/contracts/C016_faits_contradictoires.tom` | rapport --contracts | COUVERT |
| CT-6.3-09 | R2 ne touche jamais aux UInt, flottants, chaînes, tableaux ni appels | `tests/contracts/C017_uint_non_prouve.tom` `tests/contracts/C033_uint_fausse_vacuite.tom` | rapport --contracts | COUVERT |
| CT-6.4-01 | R3 : la branche `if c:` fournit le fait `c` pour les sorties situées dans la branche | `tests/contracts/C004_if_sans_requires.tom` `tests/contracts/C003_preuve_combinee.tom` | rapport --contracts | COUVERT |
| CT-6.4-02 | R3 : la branche `elif c:` fournit les négations des conditions précédentes et `c` ; la branche `else:` fournit les négations de toutes les conditions de la chaîne | `tests/contracts/C049_faits_elif_else.tom` | rapport --contracts | COUVERT |
| CT-6.4-03 | R3 condition (b) : aucune variable du fait réaffectée entre la condition et la sortie ; un `let` qui masque le nom désigne une autre liaison et ne reçoit pas le fait | `tests/contracts/C006_reaffectation_apres_if.tom` `tests/contracts/C025_masquage_if.tom` | rapport --contracts | COUVERT |
| CT-6.4-04 | R3 condition (c) : les faits d'un `if` ne valent que pour les sorties situées dans sa branche | `tests/contracts/C005_if_non_englobant.tom` | rapport --contracts | COUVERT |
| CT-6.4-05 | R3 condition (a) : une condition hors fragment ne fournit aucun fait, sans empêcher les autres faits | `tests/contracts/C013_appel_impur.tom` | rapport --contracts | PARTIEL |
| CT-6.4-06 | Ne fournissent jamais de fait : une condition de `while`, un motif de `match` | `tests/contracts/C018_while_sans_fait.tom` `tests/contracts/C019_match_sans_fait.tom` | rapport --contracts | COUVERT |
| CT-6.5-01 | Faits d'une obligation `requires` n° i : les clauses `requires` 1 à i-1, supposées vraies ; aucun fait de `if`, aucune clause `ensures` | `tests/contracts/C053_faits_requires_successifs.tom` | rapport --contracts | COUVERT |
| CT-6.5-02 | Faits d'une obligation `ensures` : toutes les clauses `requires` de la fonction (même écrites après l'`ensures`) + les faits R3 propres à chaque sortie | `tests/contracts/C047_ensures_avant_requires.tom` | rapport --contracts | COUVERT |
| CT-6.5-03 | Sortie par `?` : `result` n'y a pas de forme prouvable ; la clause n'y est prouvable que si elle ne mentionne pas `result` et suit des faits, ou si elle est constante | `tests/contracts/C022_question_constante.tom` `tests/contracts/C023_question_constante_fausse.tom` | rapport --contracts | PARTIEL |
| CT-6.6-01 | Composition `and` : PROVED si les deux côtés sont PROVED ; FAILED si un côté est FAILED | `tests/contracts/C021_et_constant_faux.tom` | rapport --contracts | COUVERT |
| CT-6.6-02 | Composition `or` : PROVED si un côté est PROVED ; FAILED si les deux côtés sont FAILED ; sinon RUNTIME_CHECKED | `tests/contracts/C020_ou_constant.tom` `tests/contracts/C032_ou_faux.tom` | rapport --contracts | COUVERT |
| CT-6.6-03 | Composition `not` : PROVED si le sous-terme est FAILED, FAILED s'il est PROVED | `tests/contracts/C046_not_constante.tom` | rapport --contracts | COUVERT |
| CT-6.6-04 | Une clause est PROVED seulement si elle l'est pour chaque sortie concernée ; FAILED si elle est FAILED pour au moins une sortie atteignable | `tests/contracts/C048_refutee_une_sortie.tom` | rapport --contracts | COUVERT |
| CT-6.6-05 | Une sous-expression hors fragment ne peut pas rendre la clause PROVED, mais n'empêche pas un FAILED par une autre partie | `tests/contracts/C050_et_appel_hors_fragment.tom` | rapport --contracts | COUVERT |
| CT-6.7-01 | Jamais prouvé : ce qui touche aux flottants ou à NaN, même une égalité constante | `tests/contracts/C007_flottant_constant.tom` `tests/contracts/C008_nan.tom` | rapport --contracts | COUVERT |
| CT-6.7-02 | Jamais prouvé : ce qui touche aux chaînes, même une égalité constante | `tests/contracts/C011_chaine_constante.tom` | rapport --contracts | COUVERT |
| CT-6.7-03 | Jamais prouvé : ce qui touche aux tableaux (littéral, indexation, longueur) | `tests/contracts/C012_tableau_longueur.tom` | rapport --contracts | COUVERT |
| CT-6.7-04 | Jamais prouvé : ce qui touche à un appel de fonction, même pur, même constant | `tests/contracts/C013_appel_impur.tom` `tests/compiler/X097_contrat_appel_imbrique.tom` `tests/compiler/X101_contrat_imbrique_appels.tom` | rapport --contracts + exécution | COUVERT |
| CT-6.7-05 | Jamais prouvé : ce qui dépend d'un effet de bord, d'une E/S ou du hasard | `tests/contracts/C013_appel_impur.tom` | rapport --contracts | COUVERT |
| CT-6.7-06 | Jamais prouvé : ce qui dépend d'une mutation entre la condition et la sortie | `tests/contracts/C006_reaffectation_apres_if.tom` `tests/contracts/C025_masquage_if.tom` | rapport --contracts | COUVERT |
| CT-6.7-07 | Jamais prouvé : ce qui dépend d'une condition de `while` ou d'un motif de `match` | `tests/contracts/C018_while_sans_fait.tom` `tests/contracts/C019_match_sans_fait.tom` | rapport --contracts | COUVERT |
| CT-6.7-08 | Jamais prouvé : ce qui porte sur une valeur de type `T` abstrait (fonction générique), hors passage tel quel | `tests/contracts/C024_generique_rapport.tom` | rapport --contracts | COUVERT |
| CT-6.7-09 | Jamais prouvé : ce qui dépend d'une sortie par `?` mentionnant `result` | `tests/contracts/C022_question_constante.tom` | rapport --contracts | PARTIEL |
| CT-6.8-01 | R4 : arithmétique d'intervalles compositionnelle sur les expressions arithmétiques Int quelconques (`+`, `-`, `*`) ; décision comme R2 | `tests/contracts/C040_r4_prouve.tom` `tests/contracts/C041_r4_non_prouve.tom` `tests/contracts/C042_r4_refute.tom` | rapport --contracts | COUVERT |
| CT-6.8-02 | R4 : intervalle d'une division et d'un modulo à diviseur sans zéro (enveloppe des quotients des bornes ; modulo borné par le module maximal du diviseur et le signe du dividende) — ÉCART EC-1 : le compilateur rend l'intervalle plein, la spec décide (voir le rapport de volet) | — | — | TROU |
| CT-6.8-03 | R4 : si l'intervalle du diviseur contient 0, la division et le modulo reçoivent l'intervalle plein, qui ne décide rien | `tests/contracts/C052_r4_diviseur_zero.tom` | rapport --contracts | COUVERT |
| CT-6.8-04 | R4 : Int seulement, mêmes faits que R2, aucune analyse du corps (l'analyse de spec/pgo.md est un mécanisme distinct, sans effet sur les statuts) | `tests/contracts/C017_uint_non_prouve.tom` `scripts/run_conformance.sh` | rapport --contracts + conformité (section 5, PGO) | COUVERT |
| CT-7-01 | Violation : TOM-RUN-011, code dédié (TOM-RUN-003 non réutilisé) ; position du mot-clé de la clause ; message avec le texte de la clause tel qu'écrit | `tests/compiler/X079_requires_faux.tom` `tests/compiler/X081_ensures_faux.tom` | exécution (stderr exacte) | COUVERT |
| CT-7-02 | Violation : code de sortie 101 et sortie standard vidée avant le message | `tests/compiler/X093_run011_stdout_vide.tom` | exécution | COUVERT |
| CT-8-01 | Diagnostic TOM-PARSE-009 (clause mal placée) | `tests/parser/P145_clause_apres_instruction.tom` | rejeté (diagnostic) | COUVERT |
| CT-8-02 | Diagnostic TOM-TYPE-016 (clause non Bool) | `tests/compiler/K071_clause_non_bool_requires.tom` | rejeté (diagnostic) | COUVERT |
| CT-8-03 | Diagnostic TOM-TYPE-017 (`result` hors `ensures`) | `tests/compiler/K073_result_dans_requires.tom` | rejeté (diagnostic) | COUVERT |
| CT-8-04 | Diagnostic TOM-TYPE-018 (`?` dans une clause) | `tests/compiler/K075_question_dans_clause.tom` | rejeté (diagnostic) | COUVERT |
| CT-8-05 | TOM-VERIFY-002 : avertissement non bloquant, émis que `check` soit appelé avec ou sans `--contracts` | `tests/contracts/C002_constante_fausse.tom` `tests/contracts/C028_sans_flag.tom` | rapport --contracts + check simple | COUVERT |
| CT-8-06 | TOM-VERIFY-001 n'est émis pour aucune obligation en 0.4 | `scripts/check_matrice_conformance.py` | contrôle mécanique (section 10 de la conformité) | COUVERT |
| CT-9-01 | `--contracts` avec une autre commande que `check` : refusé, code 2 (usage) | `tests/contracts/C029_flag_mauvaise_commande.tom` | usage | COUVERT |
| CT-9-02 | Si la compilation échoue (code 1), aucun rapport n'est produit | `tests/contracts/C027_erreur_compile.tom` | rapport --contracts | COUVERT |
| CT-9-03 | `check` sans `--contracts` n'affiche pas le rapport, mais les avertissements TOM-VERIFY-002 restent émis | `tests/contracts/C028_sans_flag.tom` | check simple | COUVERT |
| CT-9-04 | Rapport trié par position dans le source (fichier, ligne, colonne) | `tests/contracts/C026_niveaux_ordre.tom` `tests/contracts/C047_ensures_avant_requires.tom` | rapport --contracts | COUVERT |
| CT-9-05 | Format JSON normatif : clés function, kind, clause, position{file, line, column}, status, level, rules, reason, dans cet ordre | `tests/contracts/C030_json_schema.tom` | rapport --contracts | COUVERT |
| CT-9-06 | Format humain : une ligne par obligation, mêmes champs, même ordre | `tests/contracts/C002_constante_fausse.tom` `tests/contracts/C026_niveaux_ordre.tom` | rapport --contracts (humain) | COUVERT |
| CT-9-07 | Codes de sortie du rapport : 0 si le programme compile (FAILED = avertissement), 1 si erreurs de compilation, 2 si usage | `tests/contracts/C002_constante_fausse.tom` `tests/contracts/C027_erreur_compile.tom` `tests/contracts/C029_flag_mauvaise_commande.tom` | rapport --contracts | COUVERT |
| CT-10-01 | OD-069 pt 1 : FAILED reste non bloquant en 0.5 | `tests/contracts/C028_sans_flag.tom` | check simple | COUVERT |
| CT-10-02 | OD-069 pt 2 : le contrôle à l'exécution est conservé même pour une obligation PROVED | — | — | TROU |
| CT-10-03 | OD-069 pt 3 : `result` n'est pas un mot réservé, c'est une liaison contextuelle des clauses `ensures` | `tests/compiler/K073_result_dans_requires.tom` `tests/compiler/K074_result_dans_corps.tom` `tests/compiler/K088_clause_parametre_masque.tom` | rejeté + accepté | COUVERT |
| CT-10-04 | OD-069 pt 4 : l'égalité structurelle (OD-073) s'applique dans les clauses ; le prouveur ne prouve aucune égalité composite | `tests/contracts/C034_egalite_option_jamais_prouvee.tom` `tests/contracts/C035_egalite_struct_jamais_prouvee.tom` `tests/contracts/C036_requires_tableau.tom` | rapport --contracts | COUVERT |
| CT-10-05 | OD-069 pt 5 : l'ordre des niveaux P0 à P5 est conservé | `tests/contracts/C026_niveaux_ordre.tom` | rapport --contracts (humain) | COUVERT |
| CT-10-06 | OD-069 pt 6 : le prélude n'a pas de clauses ; ses préconditions sont dans spec/stdlib-api.toml avec leurs codes dédiés | — | — | TROU |

Notes contrats :

- CT-1-04 (PARTIEL) : le cas cité vérifie qu'un corps à clauses
  compile ; la variante « fonction non `Unit` ne contenant que des
  clauses, refusée par TOM-TYPE-004 » n'est pas isolée par un cas
  dédié (le refus TOM-TYPE-004 est couvert par le corpus général des
  chemins sans retour, sans clause).
- CT-2-05 (PARTIEL) : l'exclusion est grammaticale (une clause est
  une expression) ; il n'existe pas de diagnostic dédié par forme
  exclue à snapshoter — le cas cité couvre la clause sans expression.
- CT-2-06 (PARTIEL) : l'interdiction des comparaisons chaînées est
  couverte pour le langage en général par le corpus parser
  (TOM-PARSE-003) ; aucun cas ne l'isole à l'intérieur d'une clause.
- CT-4-08 (PARTIEL) : propriété négative (ce que les clauses ne
  font pas) ; la face testable — `assert` et contrats coexistent
  sans interférer — est couverte par le corpus d'exécution général.
- CT-4-09 (TROU) : propriété structurelle — `result` est une
  liaison, pas une l-value ; l'affectation est exclue par la
  grammaire des expressions (voir CT-2-05), aucun diagnostic dédié
  n'existe à vérifier.
- CT-6.3-07 (PARTIEL) : le cas C051 couvre la borne sûre
  (INT64_MAX − 1, preuve légitime) et C033 le piège de la fausse
  vacuité UInt ; la branche « borne ramenée puis marquage » n'est
  pas démontrée conforme dans le cas limite `x <= INT64_MAX` —
  écart EC-2, en attente d'arbitrage (voir le rapport de volet).
- CT-6.4-05 (PARTIEL) : la condition (a) est structurelle — un fait
  hors fragment ne peut pas entrer dans les intervalles ; aucun cas
  ne l'isole dans une condition de `if` (le cas cité la couvre dans
  une clause).
- CT-6.5-03 / CT-6.7-09 (PARTIEL) : la branche « constante » sur
  sortie par `?` est couverte (C022, C023) ; la branche « suit des
  faits R2/R3 sans mentionner `result` » sur une sortie par `?`
  n'est pas isolée par un cas dédié.
- CT-6.8-02 (TROU, écart EC-1) : la spec (§6.8) définit
  l'intervalle d'une division et d'un modulo à diviseur sans zéro ;
  le compilateur 1.4.0 rend l'intervalle plein (RUNTIME_CHECKED là
  où la spec décide PROVED). Aucun cas ne fige ce comportement :
  reproduction minimale dans le rapport de volet
  `docs/milestones/1.5-conformance-travail.md`.
- CT-10-02 (TROU) : non testable par un cas d'exécution — une
  clause PROVED ne peut pas être fausse à l'exécution si le
  prouveur est sain ; la conservation du contrôle ne s'observe que
  par inspection du code émis, ce qu'aucun harnais ne fait.
- CT-10-06 (TROU) : propriété du catalogue du prélude, vérifiable
  par inspection de `spec/stdlib-api.toml` seulement ; aucun
  comportement de programme ne la distingue.

## Zêtas (spec/zeta.md)

| Id | Énoncé | Cas | Type | Statut |
|---|---|---|---|---|
| ZT-1-01 | Déclaration `zeta` de niveau fichier ; signature comme une fonction ; `pub` admis (zêta publique d'un module importé) | `tests/parser/P173_zeta_decl.tom` `tests/zeta/graph_lib.tom` | accepté | COUVERT |
| ZT-1-02 | Le retour se fait par `return` (D-01) ; il n'existe pas de `yield` | `tests/compiler/X125_zeta_simple.tom` `spec/grammar.ebnf` | exécution + revue de grammaire | PARTIEL |
| ZT-1-03 | Exactement un paramètre d'entrée en v1 : zéro ou plusieurs paramètres rejetés (TOM-TYPE-028) | `tests/compiler/K133_zeta_deux_parametres.tom` `tests/compiler/K160_zeta_zero_parametre.tom` | rejeté (diagnostic) | COUVERT |
| ZT-1-04 | Les clauses `requires`/`ensures` s'appliquent aux zêtas sans changement (voir aussi ZT-8-01) | `tests/contracts/C037_zeta_contrats.tom` `tests/compiler/X130_zeta_contrats.tom` | rapport --contracts + exécution | COUVERT |
| ZT-1-05 | Pas de zêtas génériques en v1 (D-10) : `zeta f[T](...)` rejetée (TOM-TYPE-028) | `tests/compiler/K134_zeta_generique.tom` | rejeté (diagnostic) | COUVERT |
| ZT-1-06 | Une zêta n'est pas une fonction : appel direct interdit (TOM-TYPE-028) ; exécution uniquement par `run` | `tests/compiler/K123_zeta_appel_direct.tom` | rejeté (diagnostic) | COUVERT |
| ZT-2-01 | Clauses `context`/`effects` : tête de corps de zêta seulement, avant toute instruction, sinon TOM-PARSE-012 (hors zêta ou après une instruction) | `tests/compiler/K129_zeta_clause_mal_placee.tom` `tests/compiler/K163_zeta_effects_dans_def.tom` `tests/parser/P174_zeta_clause_malplacee.tom` | rejeté (diagnostic) | COUVERT |
| ZT-2-02 | Clause `context` : la ressource est un nom immuable en portée, de type déclaré, au même titre qu'un paramètre (réaffectation : TOM-MUT-001) | `tests/compiler/K164_zeta_ressource_immuable.tom` `tests/compiler/X129_zeta_contexte.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-2-03 | Un nom de ressource en collision avec un paramètre ou une autre ressource suit les règles ordinaires de redéclaration (TOM-NAME-002) | `tests/compiler/K161_zeta_contexte_collision.tom` `tests/compiler/K165_zeta_ressource_dupliquee.tom` | rejeté (diagnostic) | COUVERT |
| ZT-2-04 | Signature de contexte : forme normale triée par nom ; deux signatures égales par contenu sont le même objet, quel que soit l'ordre de déclaration | `tests/compiler/X139_zeta_contexte_ordre.tom` | exécution | COUVERT |
| ZT-2-05 | Clause `context` à plusieurs ressources séparées par des virgules | `tests/compiler/X139_zeta_contexte_ordre.tom` `tests/parser/P173_zeta_decl.tom` | exécution + accepté | COUVERT |
| ZT-2-06 | `effects` : ensemble fermé `Pure, IO, State, Database, Network, Unsafe` ; catégorie inconnue : TOM-TYPE-029 | `tests/compiler/K127_zeta_effet_inconnu.tom` | rejeté (diagnostic) | COUVERT |
| ZT-2-07 | `Pure` ne se combine à aucune autre catégorie (TOM-TYPE-029) | `tests/compiler/K128_zeta_pure_avec_effet.tom` | rejeté (diagnostic) | COUVERT |
| ZT-2-08 | Plusieurs clauses `effects` sont admises ; leurs ensembles s'unissent | `tests/compiler/X141_zeta_effets_union_clauses.tom` | exécution | COUVERT |
| ZT-2-09 | Sans clause `effects`, la zêta est `Pure` (défaut le plus strict) | `tests/compiler/K126_zeta_effet_non_declare.tom` | rejeté (diagnostic) | COUVERT |
| ZT-3-01 | `zeta nom` désigne la zêta sans l'exécuter ; forme qualifiée `zeta alias.nom` pour une zêta publique importée | `tests/zeta/graph_import.tom` `tests/compiler/X125_zeta_simple.tom` | exécution | COUVERT |
| ZT-3-02 | `zeta <nom>` ne désignant pas une déclaration de zêta : TOM-NAME-012 | `tests/compiler/K130_zeta_reference_inconnue.tom` | rejeté (diagnostic) | COUVERT |
| ZT-3-03 | Type d'une référence : `Zeta[Input, Output]` (nom affiché), signature de contexte et effets attachés | `tests/compiler/K125_zeta_let_mut.tom` | rejeté (diagnostic, message nommant le type) | COUVERT |
| ZT-3-04 | Usages légaux d'une valeur Zeta : opérande de composition, premier argument de `run`, `let` immuable ensuite ainsi utilisé, membre droit d'une `chain` | `tests/compiler/X125_zeta_simple.tom` `tests/compiler/X132_zeta_chaine_let.tom` | exécution | COUVERT |
| ZT-3-05 | Tout autre usage est TOM-TYPE-028 : `let mut`, retour de fonction, membre droit de `chain` non Zeta, nom seul ; les variantes paramètre de fonction, élément de tableau, champ de struct et affectation ne sont pas isolées (voir la note) | `tests/compiler/K125_zeta_let_mut.tom` `tests/compiler/K159_zeta_retour_zeta.tom` `tests/compiler/K124_zeta_nom_seul.tom` | rejeté (diagnostic) | PARTIEL |
| ZT-3-06 | Aucune représentation runtime des valeurs Zeta : objets de compilation éliminés par l'abaissement statique (D-07) | `scripts/run_zeta_tests.sh` | harnais (section 3, facultativité des symboles) | PARTIEL |
| ZT-4-01 | `>>` exige `O1 == I2` exactement (aucune conversion implicite), sinon TOM-TYPE-025 ; le résultat est `Zeta[I1, O2]` | `tests/compiler/K117_zeta_composition_incompatible.tom` `tests/compiler/X126_zeta_composition.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-4-02 | `>>` : contexte du résultat = fusion des contextes, effets = union des effets | `tests/compiler/X129_zeta_contexte.tom` `tests/zeta/graph.tom` | exécution + graphe | COUVERT |
| ZT-4-03 | `>>` et `>>?` : jetons uniques du lexer (plus long préfixe), précédence 25, associatifs à gauche (D-04) | `tests/parser/P173_zeta_decl.tom` `tests/compiler/X126_zeta_composition.tom` | accepté + exécution | PARTIEL |
| ZT-4-04 | `>>?` exige une sortie `Option[T]` ou `Result[T, E]` à gauche et une entrée exactement `T` à droite, sinon TOM-TYPE-025 | `tests/compiler/K118_zeta_chainq_non_option.tom` `tests/compiler/X127_zeta_option.tom` `tests/compiler/X128_zeta_result.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-4-05 | `>>?` suit la règle du `flat_map` (DR-13) : une étape qui rend déjà un `Option`/`Result` de même erreur s'enchaîne sans imbrication ; l'erreur `E` est conservée telle quelle | `tests/compiler/X135_zeta_flatmap.tom` | exécution | COUVERT |
| ZT-4-06 | `>>?` : si la gauche produit `None` ou `Err(e)`, la droite n'est pas exécutée et la valeur d'arrêt devient le résultat de la chaîne | `tests/compiler/X127_zeta_option.tom` `tests/compiler/X128_zeta_result.tom` `tests/zeta/trace_court_circuit.tom` | exécution | COUVERT |
| ZT-4-07 | `>>` et `>>?` se mélangent librement dans une chaîne ; chaque opérateur est vérifié avec sa propre règle | `tests/compiler/X133_zeta_mixte.tom` | exécution | COUVERT |
| ZT-4-08 | Déclaration `chain` au niveau fichier (D-08) : mot-clé actif, `top_decl`, `pub` admis ; une chaîne déclarée n'exécute rien | `tests/compiler/X132_zeta_chaine_let.tom` `tests/zeta/graph.tom` | exécution + graphe (check seul, sans exécution) | COUVERT |
| ZT-4-09 | Le membre droit d'une `chain` doit être de type Zeta (TOM-TYPE-028 sinon) | `tests/compiler/K158_zeta_chain_non_zeta.tom` | rejeté (diagnostic) | COUVERT |
| ZT-4-10 | Le nom d'une chaîne est utilisable partout où une valeur Zeta est légale, y compris qualifié (`alias.nom`) si la déclaration est `pub` | `tests/zeta/chain_import.tom` `tests/zeta/chain_lib.tom` | exécution (harnais zêta, section 9) | COUVERT |
| ZT-4-11 | Une chaîne qui se référence elle-même, directement ou par un cycle de chaînes : TOM-TYPE-025 | `tests/compiler/K131_zeta_cycle.tom` | rejeté (diagnostic) | COUVERT |
| ZT-5-01 | `run` : le premier argument doit être de type Zeta (TOM-TYPE-027 sinon) | `tests/compiler/K122_zeta_run_pas_une_chaine.tom` | rejeté (diagnostic) | COUVERT |
| ZT-5-02 | `run` : le second argument doit avoir exactement le type d'entrée de la chaîne (TOM-TYPE-027 sinon) ; le type du résultat est déterminé statiquement | `tests/compiler/K156_zeta_run_entree_type.tom` | rejeté (diagnostic) | COUVERT |
| ZT-5-03 | Injection de contexte : l'ensemble des noms fournis doit être exactement la signature fusionnée — ressource manquante, nom inconnu ou type incompatible : TOM-TYPE-027 nommant la ressource | `tests/compiler/K120_zeta_run_sans_contexte.tom` `tests/compiler/K121_zeta_run_injection_inconnue.tom` `tests/compiler/K157_zeta_run_injection_type.tom` | rejeté (diagnostic) | COUVERT |
| ZT-5-04 | Contexte vide : aucun argument nommé n'est admis à `run` | `tests/compiler/K121_zeta_run_injection_inconnue.tom` | rejeté (diagnostic) | COUVERT |
| ZT-5-05 | `run` dans un `pure def` : la chaîne exécutée doit être d'effets `Pure` (TOM-TYPE-013 sinon) | `tests/compiler/K132_zeta_pure_def_effets.tom` | rejeté (diagnostic) | COUVERT |
| ZT-5-06 | `run` dans un corps de zêta : les effets de la chaîne doivent être inclus dans les effets déclarés de la zêta englobante | `tests/compiler/K162_zeta_run_effets_englobante.tom` `tests/compiler/X134_zeta_run_imbrique.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-5-07 | `run` est une forme du langage, pas une fonction du prélude ; une fonction utilisateur nommée `run` la masque (déconseillé, documenté) | — | — | TROU |
| ZT-6-01 | Fusion des contextes : même nom, même type → une seule ressource | `tests/compiler/X139_zeta_contexte_ordre.tom` `tests/zeta/ctx-array.tom` | exécution | COUVERT |
| ZT-6-02 | Fusion des contextes : même nom, types différents → TOM-TYPE-026 | `tests/compiler/K119_zeta_contexte_conflit.tom` | rejeté (diagnostic) | COUVERT |
| ZT-6-03 | Ni contexte implicite, ni ressource optionnelle, ni héritage de contexte : ce qui n'est pas déclaré n'existe pas | `tests/compiler/K120_zeta_run_sans_contexte.tom` | rejeté (diagnostic) | COUVERT |
| ZT-7-01 | Effet utilisé `IO` : appel d'une fonction ou d'un builtin impur (classification DR-01) | `tests/compiler/K126_zeta_effet_non_declare.tom` `tests/compiler/X131_zeta_effets.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-7-02 | Effet utilisé `Unsafe` : présence d'un bloc `unsafe:` dans le corps d'une zêta | — | — | TROU |
| ZT-7-03 | Effets utilisés d'un `run` dans le corps : les effets de la chaîne exécutée | `tests/compiler/K162_zeta_run_effets_englobante.tom` | rejeté (diagnostic) | COUVERT |
| ZT-7-04 | `State`, `Database`, `Network` sont déclaratives en v1 : déclarées, propagées par composition et présentes au graphe, sans être exigées par un corps (D-09) | `tests/compiler/X140_zeta_effet_declare_inutilise.tom` `tests/parser/P173_zeta_decl.tom` | exécution + accepté | COUVERT |
| ZT-7-05 | Vérification : les effets utilisés doivent être inclus dans les effets déclarés, sinon TOM-TYPE-024 nommant l'effet manquant | `tests/compiler/K126_zeta_effet_non_declare.tom` `tests/compiler/K162_zeta_run_effets_englobante.tom` | rejeté (diagnostic) | COUVERT |
| ZT-7-06 | Un effet déclaré n'a pas à être utilisé (aucun diagnostic en v1) | `tests/compiler/X140_zeta_effet_declare_inutilise.tom` | exécution | COUVERT |
| ZT-7-07 | Les effets d'une composition sont l'union des effets des étapes ; un effet `Unsafe` ne disparaît jamais par composition | `tests/zeta/graph.tom` | graphe | PARTIEL |
| ZT-8-01 | Contrats sur les zêtas : exactement le système des fonctions (statuts, prouveur, contrôle conservé, rapport `--contracts` sous le nom de la zêta) | `tests/contracts/C037_zeta_contrats.tom` | rapport --contracts | COUVERT |
| ZT-8-02 | Violation d'un contrat dans une étape exécutée : TOM-RUN-011, code 101 ; sous trace, ligne « début » sans ligne « fin » | `tests/zeta/contrat.tom` `scripts/run_zeta_tests.sh` | exécution (harnais zêta, section 4) | COUVERT |
| ZT-8-03 | Postconditions sur `Option`/`Result` : égalité structurelle admise dans l'expression, jamais prouvée par le prouveur | `tests/contracts/C054_zeta_egalite_option.tom` | rapport --contracts | COUVERT |
| ZT-9-01 | Abaissement : chaque zêta devient une fonction du backend, ressources de contexte en paramètres dans l'ordre de la forme normale (tri par nom) | `tests/compiler/X139_zeta_contexte_ordre.tom` | exécution | PARTIEL |
| ZT-9-02 | Chaque site `run` s'abaisse en une fonction auxiliaire statique : appels dans l'ordre, court-circuit sur `None`/`Err` aux étapes `>>?` ; aucun interpréteur de graphe ni descripteur runtime par défaut | `tests/compiler/X127_zeta_option.tom` `tests/compiler/X128_zeta_result.tom` | exécution | COUVERT |
| ZT-9-03 | Parité comportementale des deux backends (C11 et LLVM) pour les constructions ZÊTA | `tests/parity/P18_zeta.tom` `tests/zeta/ctx-array.tom` | parité + conformité (section 2, ASan LLVM) | COUVERT |
| ZT-9-04 | ZÊTA est hors périmètre de TOM-SH en v1 (D-12) ; la chaîne d'amorçage stage2.c ≡ stage3.c n'est pas affectée | `scripts/run_selfhost_tests.sh` | auto-hébergement (make test) | COUVERT |
| ZT-10-01 | Trace : instrumentation émise seulement quand `--zeta-trace` est présent ; sans le drapeau, aucune ligne de trace | `tests/zeta/trace.tom` `scripts/run_zeta_tests.sh` | exécution (harnais zêta, sections 1 et 1b) | COUVERT |
| ZT-10-02 | Trace : deux lignes par étape exécutée, sur stderr — « début <nom> » puis « fin <nom> statut=ok duree_ns=<entier> », durée mesurée par l'horloge monotone | `tests/zeta/trace.tom` `scripts/run_zeta_tests.sh` | exécution (harnais zêta, section 1) | COUVERT |
| ZT-10-03 | Trace : une étape court-circuitée par `>>?` ne produit aucune ligne | `tests/zeta/trace_court_circuit.tom` `scripts/run_zeta_tests.sh` | exécution (harnais zêta, section 6) | COUVERT |
| ZT-10-04 | Trace : aucune valeur du programme n'est jamais tracée (noms d'étapes, statuts et durées seulement) | `scripts/run_zeta_tests.sh` | harnais (format des lignes contraint par expressions régulières strictes, section 1) | PARTIEL |
| ZT-10-05 | `--zeta-trace` refusé avec les commandes autres que `run` et `build` (code 2, usage) | `scripts/run_zeta_tests.sh` | usage (harnais zêta, section 7 : `check`) | PARTIEL |
| ZT-10-06 | Graphe : nœuds = zêtas (nom, entrée, sortie, contexte, effets) et chaînes ; arêtes = étapes dans l'ordre, étiquetées par l'opérateur sortant, `op: null` sur la dernière étape | `tests/zeta/graph.tom` `tests/zeta/graph_import.tom` `scripts/run_conformance.sh` | graphe figé + conformité (section 1, schéma §10.2) | COUVERT |
| ZT-10-07 | Graphe : JSON versionné (version 1) et déterministe ; ordre d'émission = ordre des modules puis ordre du source ; même programme, même graphe, octet pour octet (DOT équivalent) | `scripts/run_zeta_tests.sh` | harnais (section 8, double émission comparée) | COUVERT |
| ZT-10-08 | Graphe : émis par `check` et par `build`, sur stdout, après une compilation réussie ; c'est un rapport — il ne modifie ni le binaire ni le résultat | `tests/zeta/graph.tom` | graphe (check) | PARTIEL |
| ZT-11-01 | Facultativité : un programme sans construction ZÊTA compile comme avant ; le C produit ne contient aucun symbole `tom_zeta` ni auxiliaire de chaîne, et aucun drapeau n'est requis | `tests/zeta/classique.tom` `scripts/run_zeta_tests.sh` | harnais (section 3) | COUVERT |
| ZT-12-01 | Lint TOM-LINT-006 : zêta privée déclarée dans un fichier et jamais référencée dans ce fichier (avertissement) | `tests/lint/LINT008_zeta_inutilisee.tom` | lint | COUVERT |
| ZT-12-02 | Lint TOM-LINT-007 : ressource de contexte déclarée et jamais utilisée dans le corps de sa zêta (avertissement) | `tests/lint/LINT009_zeta_ressource_inutilisee.tom` | lint | COUVERT |
| ZT-12-03 | Les deux avertissements zêta sont consultatifs, jamais des erreurs ; une zêta utilisée et une ressource lue ne produisent aucun avertissement | `tests/lint/LINT010_zeta_ok.tom` | lint | PARTIEL |
| ZT-13-01 | Récapitulatif des diagnostics ZÊTA (§13) : les dix codes existent et correspondent aux règles ci-dessus (PARSE-012, NAME-012, TYPE-024 à 029, LINT-006, LINT-007) | `spec/diagnostics.toml` | revue du registre + cas des règles ZT-2-01 à ZT-12-02 | PARTIEL |
| ZT-15-01 | Hors périmètre v1 (§15) : pas de HKT, de runtime d'orchestration, d'exécution parallèle, de cache, de variables globales implicites, de conversions arbitraires, de mutation des captures ni d'interpréteur permanent de graphes | — | — | TROU |
| ZT-D-01 | D-01 (OD-082) : retour des corps de zêtas par `return`, `yield` écarté | `tests/compiler/X125_zeta_simple.tom` | exécution | PARTIEL |
| ZT-D-02 | D-02 (OD-083) : exécution par la forme `run`, pas de méthodes | `tests/compiler/X125_zeta_simple.tom` `tests/compiler/X126_zeta_composition.tom` | exécution | COUVERT |
| ZT-D-03 | D-03 (OD-084) : mot-clé `zeta` actif (avec `context`, `effects`, `chain`) ; le symbole `ζ` est refusé comme tout caractère non ASCII (TOM-LEX-001) | `tests/parser/P173_zeta_decl.tom` `tests/lexer/L111_non_ascii_identifier.tom` | accepté + rejeté (lexer) | COUVERT |
| ZT-D-04 | D-04 (OD-085) : `>>` et `>>?` jetons uniques, précédence 25, associativité gauche | `tests/parser/P173_zeta_decl.tom` `tests/compiler/X126_zeta_composition.tom` | accepté + exécution | PARTIEL |
| ZT-D-05 | D-05 (OD-086) : clauses `context` en tête de corps et injection nommée à `run` ; pas de forme à accolades | `tests/compiler/K129_zeta_clause_mal_placee.tom` `tests/compiler/X129_zeta_contexte.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-D-06 | D-06 (OD-087) : clause `effects` en tête de corps ; sans clause, `Pure` ; vérification par inclusion d'ensembles | `tests/compiler/K126_zeta_effet_non_declare.tom` | rejeté (diagnostic) | COUVERT |
| ZT-D-07 | D-07 (OD-088) : type Zeta hybride — sorte dédiée au typage, abaissement statique, aucune représentation runtime | `scripts/run_zeta_tests.sh` | harnais (section 3, facultativité des symboles) | PARTIEL |
| ZT-D-08 | D-08 (OD-089) : `chain` est le seul moyen de nommer une composition au niveau fichier ; les `let` restent interdits au niveau fichier | `tests/compiler/K158_zeta_chain_non_zeta.tom` `tests/compiler/X132_zeta_chaine_let.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-D-09 | D-09 (OD-090) : effets en ensemble fermé déclaratif, vérifié par inclusion et propagé par union | `tests/compiler/K127_zeta_effet_inconnu.tom` `tests/compiler/X140_zeta_effet_declare_inutilise.tom` | rejeté (diagnostic) + exécution | COUVERT |
| ZT-D-10 | D-10 (OD-091) : pas de zêtas génériques en v1 (TOM-TYPE-028) | `tests/compiler/K134_zeta_generique.tom` | rejeté (diagnostic) | COUVERT |
| ZT-D-11 | D-11 (OD-092) : trace opt-in à la compilation, sur stderr, au format TOM ; aucune valeur tracée | `tests/zeta/trace.tom` `scripts/run_zeta_tests.sh` | exécution (harnais zêta, section 1) | COUVERT |
| ZT-D-12 | D-12 (OD-093) : ZÊTA après la 1.0, dans le bootstrap C ; TOM-SH ne couvre pas ZÊTA en v1 | `scripts/run_selfhost_tests.sh` | auto-hébergement (make test) | COUVERT |

Notes zêtas :

- ZT-1-02 / ZT-D-01 (PARTIEL) : la face positive (retour par
  `return`) est couverte partout ; l'absence de `yield` est une
  propriété de la grammaire (aucun mot-clé ni opérateur `yield`
  dans `spec/grammar.ebnf`), pas un comportement qu'un cas
  d'exécution distinguerait.
- ZT-3-05 (PARTIEL) : couvertes — `let mut`, retour de fonction,
  nom seul. Non isolées : paramètre de fonction (le compilateur y
  répond par le diagnostic ordinaire d'incompatibilité de types
  TOM-TYPE-001 plutôt que TOM-TYPE-028 — divergence mineure de
  code de diagnostic, voir l'écart EC-3 du rapport de volet),
  élément de tableau, champ de struct, affectation.
- ZT-3-06 / ZT-D-07 (PARTIEL) : la face observable — aucun symbole
  runtime Zêta dans le C d'un programme classique, auxiliaires
  statiques dans celui d'un programme Zêta — est couverte par le
  harnais ; l'élimination complète des descripteurs est une
  propriété d'implémentation, pas un comportement distinct.
- ZT-4-03 / ZT-D-04 (PARTIEL) : l'associativité gauche et le
  chaînage sont couverts (X126) ; la précédence 25 relative aux
  comparaisons (30) et à `and` (20) n'est pas isolée par un cas
  d'exécution dédié la distinguant d'une autre précédence.
- ZT-5-07 (TROU) : le masquage de `run` par une fonction
  utilisateur est documenté comme déconseillé ; le figer par un
  cas reviendrait à spécifier un comportement que la spec ne
  garantit pas.
- ZT-7-02 (TROU) : aucun corpus ne couvre l'interaction
  FFI × ZÊTA (bloc `unsafe:` dans un corps de zêta) ; à traiter
  avec le périmètre FFI (spec/ffi.md), pas dans ce volet.
- ZT-7-07 (PARTIEL) : l'union des effets est visible au graphe
  pour les effets déclarés des étapes ; la conservation d'`Unsafe`
  par composition dépend de ZT-7-02 (TROU).
- ZT-9-01 (PARTIEL) : l'ordre d'abaissement des paramètres de
  contexte est vérifié comportementalement (injections par nom,
  X139) ; aucun instantané d'émission ne le fige directement.
- ZT-10-04 (PARTIEL) : le format des lignes de trace est contraint
  par les expressions régulières du harnais, qui n'admettent que
  nom, statut et durée ; une valeur de programme dans la trace
  ferait échouer ces expressions — couverture réelle mais
  indirecte.
- ZT-10-05 (PARTIEL) : le refus est vérifié pour `check`
  (harnais, section 7) ; les commandes `lint` et `fmt` ne sont pas
  isolées (même chemin d'usage, code 2).
- ZT-10-08 (PARTIEL) : l'émission par `check` est figée par
  instantanés ; l'émission par `build --zeta-graph` (même code)
  n'a pas d'instantané dédié, et la non-modification du binaire
  n'est pas comparée octet pour octet.
- ZT-12-03 (PARTIEL) : le cas négatif (aucun avertissement) est
  couvert pour une zêta utilisée et une ressource lue ; la
  variante « zêta `pub` inutilisée » (pas d'avertissement non
  plus, TOM-LINT-006 ne visant que les zêtas privées) n'est pas
  isolée.
- ZT-13-01 (PARTIEL) : chaque code du tableau §13 est exercé par
  les cas des règles correspondantes ; la cohérence du tableau
  avec `spec/diagnostics.toml` est une revue, pas un contrôle
  mécanique.
- ZT-15-01 (TROU) : propriétés d'absence (ce que la v1 ne fait
  pas) ; les deux points de la liste qui ont une face testable —
  zêtas génériques (D-10) et valeurs Zeta de première classe au
  runtime (D-07) — sont couverts par ZT-1-05 et ZT-3-05/ZT-3-06.
