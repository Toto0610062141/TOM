# Modèle d'erreur de TOM (DR-11, option A)

Révision 2026-12-09 — jalon 0.4 (contrats : §5 réécrit, TOM-RUN-011).
Source de vérité pour le modèle d'erreur ; référencé par `spec/STATUS.md`.
Aucune règle nouvelle n'est introduite ici : ce document formalise ce qui
est déjà ratifié et implémenté en 0.1–0.2, puis spécifié en 0.4 pour les
contrats (DR-08, `spec/contracts.toml`).

## 1. Principe : deux familles, pas d'exceptions

TOM n'a pas d'exceptions (`throw` / `catch` / `finally` restent des mots
réservés, TOM-PARSE-004). Toute erreur appartient à exactement une des
deux familles suivantes, qui ne se mélangent pas :

1. **Erreurs prévisibles** : représentées par des valeurs, dans le type
   de retour, au moyen de `Result[T, E]` et `Option[T]`. Le programme les
   traite explicitement (`match`, opérateur `?`).
2. **Erreurs d'exécution fatales** : violations d'invariants ou pannes
   que le programme ne peut pas traiter. Elles arrêtent le programme
   immédiatement, avec un message sur la sortie d'erreur et le code de
   sortie **101**.

Règle invariante : **une erreur d'exécution ne peut pas être rattrapée**.
Il n'existe aucun mécanisme pour reprendre après une erreur d'exécution,
et aucun `Result` ne la représente. Un programme qui veut traiter un cas
d'échec doit le modéliser comme un `Result` avant qu'il ne devienne une
violation d'invariant.

## 2. Erreurs prévisibles : Result et Option

- `Result[T, E]` : `Ok(valeur)` en cas de succès, `Err(erreur)` en cas
  d'échec prévisible. `E` est en 0.3 `IoError`, `ParseError`, ou un type
  utilisateur (enum/struct) le cas échéant.
- `Option[T]` : `Some(valeur)` ou `None`, quand l'absence de valeur est
  un cas normal (ex. `arg(i)` hors plage).
- Un `Result` ignoré dans une instruction-expression produit
  l'avertissement TOM-TYPE-007 (non bloquant) ; un `match` sur ce
  `Result` le fait disparaître.
- Opérateur `?` (OD-065) : sur `Option[T]` dans une fonction qui rend
  un `Option`, sur `Result[T, E]` dans une fonction qui rend un
  `Result[_, E]` de même `E` ; sinon TOM-TYPE-010. `?` propage l'erreur
  comme valeur de retour de la fonction appelante ; il ne transforme
  jamais une erreur prévisible en erreur d'exécution.
- `None`, `Ok` et `Err` exigent un type attendu par le contexte, sinon
  TOM-TYPE-009. `==` reste refusé sur `Option` et `Result` en 0.3
  (comme sur les enum, struct et `Array` — voir `spec/types.toml`).

Exemples de cas prévisibles (donc `Result`, jamais fatals) : fin de
fichier ou ligne non UTF-8 dans `stdin_read_line`, texte non convertible
dans `parse_int` / `parse_float`, `arg(i)` hors plage (`None`).

## 3. Erreurs d'exécution fatales

Format du message (OD-001, OD-002, OD-040) :

    fichier.tom:ligne:colonne: erreur d'exécution[TOM-RUN-00N]: …

après vidage de la sortie standard. Code de sortie du programme : 101.
Le code 3 reste réservé à l'échec du compilateur C ; aucun autre code de
sortie d'erreur d'exécution n'est introduit sans décision.

Table des codes (registre : `spec/diagnostics.toml`) :

| Code | Cas | Source |
|---|---|---|
| TOM-RUN-001 | Dépassement arithmétique (Int ou UInt, y compris `INT_MIN / -1`, `-INT_MIN`, `abs(INT_MIN)`, `0 - 1` sur UInt) | OD-001, OD-053 |
| TOM-RUN-002 | Division ou reste entier par zéro | OD-002 |
| TOM-RUN-003 | `assert` faux (message affiché) | prélude 0.1 |
| TOM-RUN-004 | `main` rend une valeur hors de 0..255 | OD-040 |
| TOM-RUN-005 | Erreur interne du runtime (état jugé inatteignable par le compilateur : fin de fonction atteinte sans `return`, accès mémoire invalide) | — |
| TOM-RUN-006 | `random_int(a, b)` avec a > b | OD-067 |
| TOM-RUN-007 | Pile d'appels épuisée (récursion trop profonde) ; message sans position ; POSIX uniquement. Détecté par un gestionnaire de signal : seules `write` et `_exit` y sont permises ; la base de la pile est `argv` | AUD-SEM-001 |
| TOM-RUN-008 | Accès à un tableau hors bornes (`i < 0` ou `i >= longueur`, indice `Int`) | DR-06, 0.3 |
| TOM-RUN-009 | Conversion hors plage ou valeur non convertible (`float_to_int` sur NaN, infini ou valeur hors de Int ; `int_to_uint` sur un Int négatif ; `uint_to_int` sur un UInt supérieur à INT64_MAX) | DR-03, 0.2 |
| TOM-RUN-010 | Décalage bit à bit supérieur ou égal à 64 (`shl`, `shr`) | DR-05, 0.2 |
| TOM-RUN-011 | Clause de contrat `requires` ou `ensures` fausse à l'exécution (code dédié, 0.4 ; TOM-RUN-003 n'est pas réutilisé) | DR-08, 0.4 |

Règles qui décident de la famille :

- Un dépassement arithmétique est fatal (TOM-RUN-001) : l'arithmétique
  entière est toujours vérifiée, sans option globale (OD-053). Le
  wrapping explicite par opération reste à définir (OD-001, ouvert) ;
  en attendant, il n'existe aucun moyen d'obtenir un dépassement
  silencieux.
- Une conversion qui peut échouer de façon prévisible est une fonction
  qui rend un `Result` (`parse_int`, `parse_float`) ; une conversion
  dont l'échec est une violation de l'hypothèse du programmeur est
  fatale (`float_to_int` sur NaN : TOM-RUN-009).
- Une violation de contrat (`requires` / `ensures`) est fatale :
  erreur d'exécution TOM-RUN-011, code dédié alloué en 0.4 (voir §5) ;
  elle ne sera jamais un `Result`.

## 4. Ce qui n'existe pas en 0.4

- Pas d'exceptions, pas de `try` / `catch` / `finally`, pas de `throw`.
- Pas de reprise après une erreur d'exécution, pas de gestionnaire
  d'erreur utilisateur.
- Pas de code d'erreur d'exécution au-delà de TOM-RUN-011 : tout
  nouveau cas fatal exige un nouveau code dans `spec/diagnostics.toml`
  (statut `proposed` puis `registered`), jamais la réutilisation d'un
  code existant (OD-054).
- Les erreurs de compilation (TOM-LEX-*, TOM-PARSE-*, TOM-NAME-*,
  TOM-TYPE-*, TOM-MUT-*, TOM-VERIFY-*, TOM-BUILD-*) ne sont pas des
  erreurs d'exécution : elles empêchent la production d'un binaire
  (code de sortie de tomc : 1) et ne concernent pas ce document, sauf
  pour rappeler qu'une passe ne s'exécute que si les précédentes n'ont
  produit aucune erreur.

## 5. Contrats : spécifiés en 0.4, erreur fatale TOM-RUN-011

Les obligations de contrats (`requires` / `ensures`, DR-08, OD-012,
OD-056) sont spécifiées au jalon 0.4 dans `spec/contracts.toml`
(source de vérité : syntaxe, typage, évaluation, prouveur, rapport).
La passe 5 (vérificateur) produit une obligation par clause, avec un
des quatre statuts (PROVED, RUNTIME_CHECKED, UNKNOWN, FAILED) ; en
0.4, UNKNOWN n'est produit par aucune règle (toutes les obligations
sont vérifiées à l'exécution) et la règle invariante « UNKNOWN n'est
jamais PROVED » tient par construction.

Ce qui est figé en 0.4 :

- quatre statuts d'obligation : PROVED, RUNTIME_CHECKED, UNKNOWN,
  FAILED ; niveaux P0 à P5 = présentation seulement ;
- vérification à l'exécution d'abord : une obligation violée à
  l'exécution est une erreur fatale **TOM-RUN-011** (code dédié —
  TOM-RUN-003, « assert faux », n'est pas réutilisé, OD-054) ;
  message : `contrat « requires » violé dans « <fonction> » :
  <texte de la clause>` (ou `« ensures »`), position = mot-clé
  `requires` / `ensures` de la clause violée, code de sortie 101 ;
- `result` disponible dans `ensures` (type = type de retour déclaré) ;
- une erreur d'exécution levée pendant l'évaluation d'une clause
  (dépassement, division par zéro, hors bornes, ...) est levée avec
  son propre code : la clause n'est pas « violée » ;
- le rapport `tomc check --contracts` et le prouveur sûr et limité
  (R1 évaluation constante, R2 intervalles sur Int, R3 conditions
  d'un `if` englobant) sont ceux du jalon 0.4
  (`spec/contracts.toml` §6 et §9, `spec/cli.toml`).

Distinction `assert` / contrat : `assert` (prélude, TOM-RUN-003) est
une vérification ponctuelle écrite dans le corps, à un endroit choisi
par le programmeur ; un contrat est une obligation attachée à la
fonction, vérifiée à son entrée (`requires`) et à chacune de ses
sorties (`ensures`), y compris les retours anticipés par `?`. Les
deux codes restent distincts dans les journaux et dans les tests.
