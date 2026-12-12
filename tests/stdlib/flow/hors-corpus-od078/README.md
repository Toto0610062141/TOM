# Cas F13 hors corpus double-backend — frontière OD-078 (backend LLVM)

## Le cas

`F13_group_by_user_key.tom` : `group_by` et `count_by` avec un type
clé défini par le programme de test (`CleVille`), dont
l'implémentation `Egalite` fournie par le programme (propriétaire du
type, DR-13) ne compare que le champ `nom` — égalité plus lâche que
l'égalité structurelle. Couverture exigée par le plan de conformité
du cahier 0.2 (§8 point 5) et par la mission de l'étape 0.4.

Résultat vérifié : **backend C11, PASS** — le programme compile,
s'exécute et son stdout égale octet pour octet
`F13_group_by_user_key.out` (calculé à la main). **Backend LLVM :
refus à la compilation**, diagnostic exact :

```
erreur[TOM-BUILD-004]: génération du LLVM IR impossible (forme hors du périmètre OD-078)
```

## Preuve minimale (indépendante de std.flow)

Le blocage n'est ni dans `group_by` ni dans le trait `Egalite` : la
simple construction d'un struct générique local instancié avec un
type struct en argument suffit à le déclencher sur LLVM, alors que
le même programme passe sur C11 et que la même construction avec des
arguments primitifs (`Groupe[String, String]`) passe sur les deux
backends.

```tom
pub struct Paire[K, T]:
    cle: K
    elements: Array[T]

struct Point:
    x: Int
    y: Int

def main() -> Int:
    let g = Paire[String, Point]("p", [Point(1, 2)])
    let _r = stdout_write(concat(g.cle, "\n"))
    return 0
```

- `tomc build --backend c11` : OK, exécution OK (affiche `p`).
- `tomc build --backend llvm` : `erreur[TOM-BUILD-004]` ci-dessus.

Même verdict pour `flow.Groupe[String, Article]` construit
directement, pour `group_by[Article, String]` et pour
`group_by[String, CleVille]` : dès qu'un argument de type de
`Groupe[K, T]` (clé ou élément) est un type struct défini par
l'utilisateur, LLVM refuse ; les arguments primitifs (Int, String)
passent sur les deux backends (cas F10, F11, F12 du corpus).

## Nature du blocage

Frontière **préexistante** du backend LLVM, documentée par le
rapport de jalon 1.5.2 (`docs/milestones/1.5.2.md`, §Limites) :
« Le backend LLVM n'est pas modifié ; sa limitation TOM-BUILD-004
sur les structs génériques imbriquées en argument de type (OD-078)
reste en l'état et n'appartient pas à ce correctif. » Le correctif
1.5.2 visait le backend C11 (TOM-BUILD-001) ; il est effectif : les
signatures figées du cahier 0.2 §5.3 sont livrées sans aucune forme
dégradée et passent les deux backends pour les clés Int et String
fournies par `std.flow`.

Conformément à la consigne de la mission (arrêt sur le point
bloqué, aucune substitution), ce cas est conservé ici, vérifié sur
C11, et rejoindra le corpus `tests/stdlib/flow/` dès qu'un
correctif du compilateur lèvera la frontière OD-078.
