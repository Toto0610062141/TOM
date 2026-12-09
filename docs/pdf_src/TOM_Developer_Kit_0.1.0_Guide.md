title: TOM Developer Kit 0.1.0 — Prise en main
subtitle: Construire tomc, écrire et exécuter un premier programme, s'orienter dans le kit.
short: Guide du Developer Kit
status: **Statut.** Le kit contient un compilateur complet du sous-ensemble 0.3 de TOM (tomc, bootstrap C11), 536 tests exécutés et la spécification ratifiée. Le langage complet n'est pas encore gelé : seules les règles ratifiées sont normatives.

# 1. Prérequis

- Un système POSIX (Linux ou macOS).
- Un compilateur C11 : gcc ou clang.
- `make`.
- Python 3.11 ou plus, seulement pour le fuzzing et la génération des PDF (avec reportlab).

# 2. Construire et tester

```text
make              # construit build/tomc, build/tomlex, build/tomparse
make test         # 536 tests : lexer, parser, compilateur, lint, fmt, outillage, manifeste
make sanitize     # mêmes tests sous AddressSanitizer et UBSan
```

# 3. Premier programme

Fichier `bonjour.tom` :

```tom
# Mon premier programme TOM
def carre(x: Int) -> Int:
    return x * x

def main() -> Int:
    let mut i = 1
    while i <= 5:
        stdout_write(to_string(carre(i)))
        stdout_write(" ")
        i += 1
    stdout_write("\n")
    return 0
```

```text
build/tomc run bonjour.tom              # affiche : 1 4 9 16 25
build/tomc build bonjour.tom -o bonjour # produit l'exécutable ./bonjour
build/tomc check bonjour.tom            # analyse seule
```

Chaque `stdout_write` produit l'avertissement TOM-TYPE-007 (Result ignoré) : c'est attendu, et la compilation réussit.

# 4. L'essentiel du langage 0.3

| Élément | Forme |
|---|---|
| Fonction | `def nom(a: Int, b: Float) -> Bool:` (type de retour omis = `Unit`) ; `pure def` (pureté vérifiée, 0.2) |
| Variables | `let x = 1` (immuable), `let mut y = 2` (modifiable), `let z: UInt = 3` |
| Affectation | `y = 5`, `y += 1`, `-=`, `*=`, `/=`, `%=` ; aussi `p.x = 5` et `a[i] = 1` (0.3) |
| Conditions | `if` / `elif` / `else`, condition de type `Bool` |
| Boucle | `while condition:` ; `for x in tableau:` (0.3) ; `break`, `continue` (0.2) |
| Absence, erreur | `Option[T]` (`Some(x)`, `None`), `Result[T, E]` (`Ok(x)`, `Err(e)`), `match`, `?` |
| Types | `Int`, `UInt`, `Float`, `Bool`, `String`, `Unit`, `Array[T]`, `enum`, `struct` (0.3) |
| Génériques | `def identite[T](x: T) -> T:`, appel `identite[Int](42)` (0.3) |
| Logique | `and`, `or`, `not` |
| Commentaire | `# …` |
| Bibliothèque | `to_string`, `assert`, `stdout_write`, `stdin_read_line`, `parse_int`, `arg_count`, `arg`, `random_int`, `min`, `max`, `abs`, `sqrt`, `sin`, `cos`, `log`, `pow`, conversions `int_to_float`…, `bit_and`…, `array_new`, `array_len`, `array_push` |
| Point d'entrée | `def main() -> Int:` ; la valeur rendue est le code de sortie |

Indentation de quatre espaces, sans tabulation ; pas d'accolades ni de `;`. Un dépassement d'entier, une division par zéro ou un accès hors bornes arrête le programme avec un message et le code 101.

# 5. Lire un diagnostic

```text
p.tom:3:5: erreur[TOM-MUT-001]: réaffectation impossible : « x » est une liaison immuable
  aide : déclarer avec « let mut » (OD-036)
```

`build/tomc explain TOM-MUT-001` affiche la fiche du code. `--format json` produit les mêmes diagnostics en JSON, pour les éditeurs et les agents.

`build/tomc lint p.tom` ajoute des avertissements de style, sans effet sur la compilation : variable jamais lue, `let mut` jamais réaffectée, code inaccessible, `not a == b`.

# 6. Exemples fournis

| Exemple | Montre |
|---|---|
| `examples/hello` | affichage |
| `examples/fizzbuzz` | `if/elif/else`, `%`, fonctions qui rendent `String` |
| `examples/primes` | boucles imbriquées, `assert`, récursion mutuelle |
| `examples/collatz` | `UInt`, `Float`, `sqrt` |
| `examples/allumettes` | jeu interactif : arguments, lecture au clavier, hasard, `Option`, `match`, `?` |
| `examples/interpreteur` | petit interpréteur d'expressions : `enum`, `struct`, `match` imbriqué, fonction générique (0.3) |

# 7. Jouer au jeu des allumettes

Exercice classique : un tas de 20 à N allumettes, chacun retire 1, 2 ou 3 allumettes, celui qui prend la dernière a perdu.

```text
build/tomc run examples/allumettes/main.tom -- 30 humain
#   30 : nombre maximal d'allumettes (au moins 20, 50 par défaut)
#   humain | ordinateur : qui commence (tiré au sort s'il est omis)
TOM_SEED=42 build/tomc run examples/allumettes/main.tom -- 30   # partie rejouable
```

Le programme suit l'énoncé : une boucle principale sur un tas entier, `joueur_humain(tas)` qui lit la saisie, `joueur_ordinateur(tas)` qui tire un nombre entre 1 et min(3, tas), la validation de chaque coup, l'affichage du tas et du vainqueur. `joueur_humain` rend un `Option[Int]` : `None` signale la fermeture de l'entrée sans réserver de valeur entière particulière.

# 8. Où trouver quoi

| Besoin | Document |
|---|---|
| Règles du langage | TOM_01 Grammaire et sémantique ; TOM_03 Types |
| Bibliothèque | TOM_02 |
| Fonctionnement de tomc | TOM_04 ; `docs/COMPILER.md` |
| Tests | TOM_05 ; `tests/*/manifest.toml` |
| Faire évoluer TOM | TOM_06 ; `spec/OPEN_DECISIONS.md` |
| Historique de conception | `PDF/historique/` (éditions antérieures, non normatives) |

# 9. Limites de la 0.3

- Pas encore de modules ni de contrats : les contrats `requires` / `ensures` sont spécifiés au jalon 0.4 (`spec/contracts.toml`) mais non implémentés ; `tomc check --contracts` n'existe pas encore.
- Pas de ramasse-miettes : les temporaires ne sont jamais libérés, la mémoire est rendue à la fin du programme.
- Pas de backend LLVM ; plateforme POSIX uniquement.
- Pas encore de `tomc test` (jalon 0.5). L'audit du 2026-12-09 (`docs/audit/`) liste les décisions à prendre pour la suite.
