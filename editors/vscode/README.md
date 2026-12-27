# Extension VSCode « TOM » (TOM 1.6 / tomc 2.0)

Support du langage TOM dans Visual Studio Code :

- **coloration syntaxique** (grammaire TextMate : mots-clés actifs, mots
  réservés signalés, chaînes, littéraux, types, appels génériques `f[Int](x)`) ;
- **autocomplétion** : mots-clés, fonctions du prélude, modules `std.*`
  (complétion après `import ` et après un préfixe `text.`, `collections.`…),
  fonctions du fichier courant et des modules locaux, avec extrait de code
  (`array_push[T](a, x)` et placeholders) ;
- **survol** des fonctions du prélude, de `std.*` et des définitions locales ;
- **plan du document** (`def`, `struct`, `enum`, `trait`) ;
- **diagnostics** : à l'ouverture et à l'enregistrement, l'extension lance
  `tomc check <fichier> --format json` et affiche erreurs et avertissements
  (avec l'aide du diagnostic) soulignés dans l'éditeur et dans le panneau
  « Problèmes » ;
- **compilation et exécution** : commandes et tâches `tomc build`, `tomc run`,
  `tomc check`, `tomc fmt` et `tomc explain`.

## Commandes

| Commande | Action |
|---|---|
| `TOM : compiler le fichier courant` | `tomc build <fichier> --backend <config>` (tâche avec problem matcher) |
| `TOM : exécuter le fichier courant` | `tomc run <fichier> --backend <config> -- <args>` dans le terminal intégré |
| `TOM : vérifier le fichier courant` | `tomc check <fichier>` (tâche) |
| `TOM : formater le fichier courant` | `tomc fmt <fichier>` puis rechargement du document |
| `TOM : expliquer un diagnostic` | `tomc explain TOM-XXX-NNN` dans un canal de sortie |

## Configuration

| Clé | Défaut | Rôle |
|---|---|---|
| `tom.tomcPath` | `"tomc"` | Chemin de l'exécutable `tomc` |
| `tom.backend` | `"c11"` | Backend pour build/run : `c11`, `llvm` ou `native` |
| `tom.checkOnSave` | `true` | Diagnostics par `tomc check --format json` à l'enregistrement |
| `tom.buildArgs` | `[]` | Arguments supplémentaires pour `tomc build` |
| `tom.runArgs` | `[]` | Arguments supplémentaires pour `tomc run` |

Note : le problem matcher des tâches lit la sortie humaine de tomc, dont les
sévérités sont en français (« erreur », « avertissement ») ; VSCode ne les
distingue pas, donc tout y apparaît en erreur. Les sévérités exactes sont
données par le serveur de langage (format JSON), à l'enregistrement.

## Tâches

L'extension fournit des tâches de type `tomc` (auto-détectées : build, check,
run, test) et accepte des tâches manuelles dans `.vscode/tasks.json` :

```json
{
    "tasks": [
        {
            "type": "tomc",
            "fichier": "main.tom",
            "args": ["build", "main.tom", "--backend", "native"]
        }
    ]
}
```

## Construire et installer

Prérequis : Node.js ≥ 18 et une version récente de VSCode.

```
cd editors/vscode
npm install          # dépendances (vscode-languageclient/server, typescript…)
npm run compile      # tsc → out/ (ou npm run watch en développement)
```

Pour tester en développement : ouvrir `editors/vscode` dans VSCode et lancer
**F5** (Extension Development Host).

Pour produire un `.vsix` installable :

```
npm run package      # → tom-lang-0.1.0.vsix
code --install-extension tom-lang-0.1.0.vsix
```

## Sources des données

`src/tom-data.ts` est maintenu à la main à partir de `spec/keywords.txt` et de
`spec/stdlib-api.toml` (préludes 0.1 → 1.5, opérations fonctionnelles 0.6,
modules `std.*`). Mettre à jour ce fichier quand la spécification évolue.
