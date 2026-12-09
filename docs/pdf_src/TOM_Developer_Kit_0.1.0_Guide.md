title: TOM Developer Kit 0.1.0 — Prise en main
subtitle: Construire tomc, écrire et exécuter un premier programme, s'orienter dans le kit.
short: Guide du Developer Kit
status: **Statut.** Le kit contient un compilateur complet du sous-ensemble 0.1 de TOM (tomc, bootstrap C11), 253 tests exécutés et la spécification ratifiée. Le langage complet n'est pas encore gelé : seules les règles ratifiées sont normatives.

# 1. Prérequis

- Un système POSIX (Linux ou macOS).
- Un compilateur C11 : gcc ou clang.
- `make`.
- Python 3.11 ou plus, seulement pour le fuzzing et la génération des PDF (avec reportlab).

# 2. Construire et tester

```text
make              # construit build/tomc, build/tomlex, build/tomparse
make test         # 253 tests : lexer, parser, compilateur, lint, outillage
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

Chaque `stdout_write` produit l'avertissement TOM-TYPE-007 (Result ignoré) : c'est attendu en 0.1, et la compilation réussit.

# 4. L'essentiel du langage 0.1

| Élément | Forme |
|---|---|
| Fonction | `def nom(a: Int, b: Float) -> Bool:` (type de retour omis = `Unit`) |
| Variables | `let x = 1` (immuable), `let mut y = 2` (modifiable), `let z: UInt = 3` |
| Affectation | `y = 5`, `y += 1`, `-=`, `*=`, `/=` |
| Conditions | `if` / `elif` / `else`, condition de type `Bool` |
| Boucle | `while condition:` |
| Absence, erreur | `Option[T]` (`Some(x)`, `None`), `Result[T, E]` (`Ok(x)`, `Err(e)`), `match`, `?` |
| Types | `Int`, `UInt`, `Float`, `Bool`, `String`, `Unit` |
| Logique | `and`, `or`, `not` |
| Commentaire | `# …` |
| Bibliothèque | `to_string`, `assert`, `stdout_write`, `stdin_read_line`, `parse_int`, `arg_count`, `arg`, `random_int`, `min`, `max`, `abs`, `sqrt`, `sin`, `cos`, `log`, `pow` |
| Point d'entrée | `def main() -> Int:` ; la valeur rendue est le code de sortie |

Indentation de quatre espaces, sans tabulation ; pas d'accolades ni de `;`. Un dépassement d'entier ou une division par zéro arrête le programme avec un message et le code 101.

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

# 9. Limites de la 0.1

- Pas encore de tableaux, de `for`, de modules, d'opérations bit à bit ni de contrats.
- Pas de ramasse-miettes : la mémoire est rendue à la fin du programme.
- Pas de backend LLVM ; plateforme POSIX uniquement.
- Pas encore de tomfmt. L'audit du 2026-12-09 (`docs/audit/`) liste les décisions à prendre pour la suite.
