
# AGENTS.md — préférences de neonissart pour Vibe Code

Ce fichier est lu automatiquement par la Vibe CLI à chaque session :
- niveau utilisateur : `~/.vibe/AGENTS.md` (toutes les sessions)
- niveau projet : `AGENTS.md` à la racine du dépôt (prioritaire sur le niveau utilisateur)

## Conventions générales

- Code lisible avant tout : noms explicites, fonctions courtes, structure claire.
- Commentaires et documentation rédigés en français.
- Style efficace, inspiré d'OCaml / Haskell : immuabilité par défaut (`let`), `mut` seulement quand c'est justifié, annotations de types explicites quand elles aident la lecture, fonctions pures quand c'est possible.
- Tirer parti des avantages propres au langage plutôt que de tenter de copier la concurrence.

## Règles TOM 1.6 (tomc 2.0.0) à respecter

- Indentation 4 espaces, jamais de tabulation ; pas d'accolades, pas de `;`.
- Point d'entrée obligatoire : `def main() -> Int` (0 = succès, 0..255 = code de sortie).
- Un fichier = un module : imports en tête, puis déclarations uniquement.
- Génériques : crochets à chaque appel, `f[Int](x)`, jamais `f::<Int>(x)`.
- Deux familles d'erreurs, pas d'exceptions : `Option[T]` / `Result[T, E]` traités par `match` ou propagés avec `?` ; les invariants violés sont fatals (code 101, jamais rattrapables). `try`/`catch` sont des mots réservés.
- `Result` ignoré = avertissement `TOM-TYPE-007` : écrire `let _r = ...` ou faire un `match`.
- `match` exhaustif obligatoire ; comparaisons non associatives (`a < b < c` refusé).
- `array_push[T](a, x)` rend un NOUVEAU tableau : réaffecter (`a = array_push[Int](a, x)`).
- `for` ne parcourt que les `Array` ; boucle par indice = `while` + compteur `let mut`.
- Indices et longueurs de chaînes en OCTETS (`byte_len`, `byte_at`).
- Littéraux flottants : partie fractionnaire obligatoire (`1.0` ok, `1e3` refusé).
- Pas de débordement silencieux (arrêt `TOM-RUN-001`) : manipuler les bits avec `UInt` (`bit_and`, `bit_or`, `shl`, `shr`).
- Contrats `requires` / `ensures` UNIQUEMENT en tête du corps ; `result` seulement dans `ensures`.
- Lambdas : captures figées. Pas de `def` imbriquée, pas de surcharge.
- FFI C : module `unsafe module`, `extern def` sans corps, appels externes UNIQUEMENT dans un bloc `unsafe:` — ne pas improviser dans cette zone.
- Zêtas : déclarer les effets (`Pure`, `IO`, `State`, `Database`, `Network`, `Unsafe`), composer avec `chain` et `>>` / `>>?`.

## Commandes CLI utiles

- `tomc check f.tom [--contracts] [--zeta-graph dot|json]` — vérifier le programme.
- `tomc explain TOM-XXX-NNN` — explication détaillée d'un diagnostic.
- `tomc build f.tom [-o exe] [--backend c11|llvm|native] [--link fichier.c]` ; `tomc run f.tom -- args`.
- `tomc test`, `tomc fmt --check f.tom`, `tomc lint f.tom`.
- Codes de sortie : 0 = ok, 1 = programme refusé, 2 = erreur d'usage, 101 = erreur fatale à l'exécution.

## Référence complète

La fiche de référence détaillée du langage (syntaxe, types, prélude, stdlib, zêtas, FFI, pièges) est conservée dans les Apprentissages de Vibe Work, sujet « Langage TOM (TOM 1.6 / tomc 2.0.0) ».
