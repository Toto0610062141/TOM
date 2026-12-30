# ChatIA en TOM — portage de l'application Android

ChatIA 2.0 est une application Android écrite en Java (`fr.tom.nvchat`,
3 500 lignes, sans Gradle ni bibliothèque externe) : conversations
multi-fournisseurs au format OpenAI, clés gratuites, réponses en flux,
Markdown, rôles, export.

Ce dossier est son portage en **TOM 1.6** (compilateur `tomc 2.0.0` du
dépôt), interface comprise, avec **ZeroKit** pour l'interface et **du C**
pour réseau et terminal — les deux seules choses que TOM 1.6 ne sait pas
encore faire.

```tom
# main.tom, l'essentiel de la boucle
while vivant:
    let rendu = ecran.peindre(e)          # interface en TOM pur
    terminal.effacer()
    ecrire_tout(rendu)
    let touche = terminal.lire()          # C : clavier du terminal
    e = traiter(e, touche).ecran
    if e.en_cours:
        e = apres_flux(avancer_flux(e), n)  # C : libcurl, flux SSE
```

## Construire et lancer

```sh
# 1. le compilateur (à la racine du dépôt)
make

# 2. l'application : deux fichiers C à lier (réseau, terminal)
cd chatia
../build/tomc build main.tom \
    --link natif/chatia_reseau.c \
    --link natif/chatia_terminal.c \
    -o /tmp/chatia
/tmp/chatia                       # conversations dans ~/.chatia
/tmp/chatia --dossier /tmp/essai   # autre dossier de données
```

Prérequis : le C du dépôt compile avec clang (macOS ou Linux) ; libcurl est
chargée à l'exécution (`dlopen`), donc **aucune option de liaison
supplémentaire** n'est nécessaire.

## La fenêtre (rendu graphique)

ChatIA a deux écrans pour le même état : le terminal (par défaut) et une
fenêtre Cocoa dessinée avec CoreText et Core Graphics.

![Aperçu de la fenêtre](apercu-fenetre.png)

```sh
# la fenêtre : Objective-C de l'hôte + Cocoa
TOM_CC="clang -framework Cocoa" ../build/tomc build main.tom \
    --link natif/chatia_reseau.c --link natif/chatia_terminal.c \
    --link natif/chatia_fenetre.m -o /tmp/chatia-fen
/tmp/chatia-fen --fenetre
```

L'architecture tient en trois marches, et c'est ce qui rend le rendu
portable :

1. **l'état** (`affichage/ecran.tom`) est commun, géométrie comprise : les
   bandes (en-tête, fil, saisie, statut) viennent de ZeroKit `flex_layout`
   via `ecran.bandes_pour(largeur, hauteur)` — le terminal et la fenêtre
   calculent donc la même mise en page ;
2. **la liste d'ordres** (`affichage/ordre.tom`, remplie par
   `affichage/peintre.tom`) est pure : rectangles, arrondis, textes stylés,
   curseur, en unités de cellule. Elle se teste hors écran ;
3. **l'hôte** (`natif/chatia_fenetre.m`) exécute ces ordres. Un hôte Windows
   (Win32/GDI) peindrait la même liste à l'identique : le rendu ne dépend
   plus de la plateforme, seulement du peintre.

L'hôte mesure une police **à chasse fixe** (13 pt, `monospacedSystemFont`) :
une cellule = une avance de caractère, donc la géométrie en colonnes de
ZeroKit tombe exactement, sans mesure de texte à chaque image. Il fournit
aussi le clavier (mêmes codes que `affichage/terminal.tom`, si bien que
`main.tom` traite les deux écrans avec le même code), la molette, le
redimensionnement, ⌘V, ⌘Q, et un curseur qui clignote.

Deux chemins de vérification, sans écran et sans permission de capture :

```sh
/tmp/chatia-fen --dossier /tmp/x --image ecran.png      # ordres -> PNG
/tmp/chatia-fen --dossier /tmp/x --fenetre --capture f.png   # la vraie vue
/tmp/chatia-fen --dossier /tmp/x --essai-fenetre        # 9 correspondances
```

`--image` accepte `--panneau c|m|s|?`, `--brouillon "texte"`, `--colonnes`,
`--lignes` : c'est ainsi que les captures du `LISEZMOI` ont été faites.

Limites de la première version : pas d'IME (les langues à composition ne
sont pas saisissables), sélection de texte et copie non implémentées, pas
de thème clair, et le texte est à chasse fixe (le Markdown gras/italique
change de graisse, pas de famille).

## Faire un DMG tout prêt

```sh
cd chatia
./empaqueter.sh            # → dist/ChatIA-3.0-universal.dmg (532 Ko)
./empaqueter.sh 3.1        # autre numéro de version
```

Le script compile le binaire deux fois (`TOM_CC="clang -arch …"`) puis le
réunit en binaire universel arm64 + x86_64 avec `lipo`, assemble
`ChatIA.app` (lanceur qui ouvre une fenêtre Terminal, `Info.plist`, icône
dessinée par `outils/icone.py`), signe en ad hoc et fabrique le DMG avec
`hdiutil`. Le DMG contient `ChatIA.app`, un lien vers `Applications` et un
`Lisez-moi.txt`.

ChatIA est un programme en mode texte : l'application macOS n'est qu'un
lanceur, l'écran reste le Terminal. `LSUIElement` est vrai, donc pas
d'icône dans le Dock.

Deux limites, assumées : la signature est ad hoc sans notarisation, donc au
premier lancement d'un DMG téléchargé macOS demande une confirmation (clic
droit → Ouvrir, ou `xattr -dr com.apple.quarantine /Applications/ChatIA.app`) ;
et l'application n'est pas encore un binaire signé d'un compte développeur
Apple, ce qui interdit une diffusion publique sans notarisation.

## Vérifier

```sh
# unités du noyau (16 cas) : tomc test, sans réseau
cd chatia && ../build/tomc test .

# bout en bout (121 contrôles) : noyau, disque, réglages, puis réseau réel
python3 tests/serveur_essai.py 8765 &     # faux serveur OpenAI, sans clé
../build/tomc build verif.tom --link natif/chatia_reseau.c -o /tmp/chatia-verif
/tmp/chatia-verif --port 8765              # 0 échec attendu (ou « chatia-verif 8765 »)
```

`verif.tom` éprouve aussi le vrai service sans clé (fournisseur
« Découverte ») : `printf 'Bonjour\n' | /tmp/chatia` suffit pour une
réponse en flux réelle.

## Où est quoi

| Fichier | Rôle | Original Java |
|---|---|---|
| `empaqueter.sh` · `outils/icone.py` | DMG installable : binaire universel, `ChatIA.app`, icône | (absent de l'original) |
| `affichage/ordre.tom` · `affichage/palette.tom` · `affichage/peintre.tom` | liste d'ordres de peinture, couleurs, peinture de l'écran | `VueMessage.java`, `RenduMarkdown.java`, `Ui.java` |
| `affichage/fenetre.tom` · `natif/chatia_fenetre.m` | hôte Cocoa : fenêtre, CoreText, clavier, molette, capture | `MainActivity.java` (vue) |
| `noyau/arguments.tom` | lecture des `--drapeaux` de la ligne de commande | (lecture d'`argv` dans `MainActivity`) |
| `noyau/chaines.tom` | lignes, remplacement, coupes UTF-8 sûres | (outils dispersés) |
| `noyau/fournisseurs.tom` | catalogue des IA gratuites, filtres, noms courts | `Fournisseur.java` |
| `noyau/roles.tom` | rôles et consignes prêtes | `Roles.java` |
| `noyau/sse.tom` | lecture des événements OpenAI, réflexion séparée | `SseParse.java` |
| `noyau/erreurs.tom` | refus des serveurs traduits en phrases et en actions | `Erreurs.java` |
| `noyau/conversation.tom` | conversation, messages, JSON, export Markdown | `Conversation.java` |
| `noyau/magasin.tom` | conversations sur disque, tri, images | `Magasin.java` |
| `noyau/reglages.tom` | préférences, clés, budgets, températures | `Reglages.java` |
| `noyau/markdown.tom` | découpage en blocs et styles en ligne | `Markdown.java` |
| `noyau/client.tom` | corps de requête, budget de contexte, suivi du flux | `ClientIA.java` |
| `noyau/reseau.tom` | accès typé au C (poignée opaque, tirage) | — |
| `affichage/rendu.tom` | blocs Markdown → lignes et fragments ANSI | `RenduMarkdown.java` |
| `affichage/ecran.tom` | état de l'écran, bandes, fil, panneaux, peinture | `MainActivity`, `Panneaux`, `VueMessage` |
| `affichage/terminal.tom` | accès typé au C (clavier, taille, écriture) | `Ui.java` (partie Android) |
| `natif/chatia_reseau.c` | HTTP(S) + flux SSE : libcurl en `dlopen`, un fil par transfert | `HttpURLConnection` |
| `natif/chatia_terminal.c` | taille de fenêtre, mode brut, touches, curseur | `Ui.java` (partie Android) |
| `verif.tom` | vérification de bout en bout (121 contrôles) | `TestCoeur.java` |
| `tests/serveur_essai.py` | faux serveur OpenAI (flux, `[DONE]`, erreurs, coupure) | — |
| `tests/tests_noyau.tom` | 13 cas unitaires pour `tomc test` | `TestCoeur.java` |

Le dossier `zerokit` est un lien vers `../zerokit` (le framework du dépôt) :
`import zerokit.poc.flex_layout` etc. `tomc` résout les imports depuis la
racine du projet (`tom.toml`), d'où ce lien.

## Comment l'interface utilise ZeroKit

Le terminal n'affiche qu'une grille de caractères, mais la structure de
l'écran est celle du framework, pas un `printf` :

- **`flex_layout`** découpe l'écran en bandes (en-tête 10 pt, fil
  élastique, bas 30 pt) et rend des `Rect` en points ; la peinture divise
  par 10 pour obtenir des colonnes. Le jour où un rendu natif existe, la
  même boîte sert sans retouche.
- **`liste_virtuelle`** calcule la hauteur de chaque message et la fenêtre
  visible : le fil se déplace comme une liste recyclée, sans reconstruire
  ce qui est hors écran.
- **`tampon_texte`** tient la saisie : insertion, effacement, annuler
  (⌃Z), lignes. Le curseur est un décalage UTF-16, comme dans ZeroKit.
- **`markdown` + `rendu`** gardent les styles en ligne (gras, italique,
  code, barré) par fragments, et non par ligne : un paragraphe mélange
  plusieurs styles sans les perdre.

Ce que le terminal ne peut pas rendre et qui reste pour la version
fenêtrée : images jointes, sélection de texte à la souris (`selection.tom`,
`text_selection.tom`), animations, tableaux à défilement horizontal.

## Écarts avec ChatIA 2.0 (documentés, pas dissimulés)

1. **Réseau et terminal en C.** TOM 1.6 n'a ni zêta `Network` ni accès au
   terminal. Deux fichiers C les fournissent ; tout le reste est en TOM
   pur. C'est la réponse à « TOM n'a pas encore le réseau » : le C tient
   le transport, TOM garde la logique (SSE, erreurs, budget, Markdown).
2. **Clés API en clair** dans `reglages.json`, lisible du seul compte qui
   exécute l'application (aucune permission particulière n'est posée) : le
   Keystore Android n'a pas d'équivalent dans le prélude TOM. À remplacer
   par le trousseau du système quand TOM exposera le chiffrement.
   `Coffre.java` n'est donc pas porté.
3. **Pas d'images** : ni redimensionnement ni base64 dans le prélude. Un
   message qui porte une image part en texte seul, avec la mention
   « [Une image était jointe] ». Les modèles à vision restent utilisables.
4. **Pas de pièces jointes fichier** : le chargeur de fichiers Android
   (SAF) n'existe pas ; `Message.fichier_nom`/`fichier_texte` sont lus et
   écrits (compatibilité des fichiers JSON) mais rien ne les remplit.
5. **Écriture disque** : TOM n'expose pas `rename`, donc l'enregistrement
   n'est pas atomique comme en Java (écriture d'un fichier voisin, puis
   copie, puis effacement). Une coupure pendant l'enregistrement peut
   laisser un `.tmp` : il est ignoré à la lecture.
6. **Feuilles Android → panneaux clavier** : toutes les feuilles de
   l'original existent (conversations, choix de l'IA, clé, réglages, aide)
   mais se parcourent aux flèches, avec `Entrée` pour valider. La feuille
   « Joindre » n'existe pas (voir 4), pas plus que le partage, la dictée,
   la synthèse vocale et les notifications.
7. **Rendu Markdown** : écrit en scanners explicites (TOM n'a pas
   d'expressions régulières), avec les mêmes blocs et les mêmes styles ;
   la coloration syntaxique du Java n'est pas reprise (le code est rendu
   en cyan, sans coloration par langage).
8. **Recherche insensible à la casse** : pliage ASCII + Latin-1, comme
   pour ZeroKit `TextSelection` ; au-delà (grec, cyrillique), la recherche
   de conversations ne trouve pas. La recherche dans le volet n'est pas
   encore branchée sur la saisie (le filtre existe dans
   `conversation.contient`).
9. **Édition d'un message** : la troncature et le renvoi sont en place
   (`conversation.tronquer_depuis`), mais aucune touche ne les déclenche
   encore dans le panneau des actions de message.
10. **Thème et taille de texte** sont mémorisés et pris en compte par le
    modèle d'écran ; le rendu terminal n'a pas de thème clair/sombre.

## Ce qui a été vérifié

- `tomc test .` : 16 cas unitaires verts (chaînes, SSE, Markdown,
  conversations, erreurs, fournisseurs, arguments de la ligne de commande).
- `verif.tom` : 121 contrôles, dont un flux SSE complet et une liste de
  modèles contre le serveur d'essai local ; relancé une dizaine de fois
  sans échec.
- Application réelle : message envoyé au service public « Découverte »
  (sans clé), réponse reçue en flux, conversation écrite sur disque puis
  relue.
- Serveur d'essai, ses quatre modes : réponse normale, flux interrompu
  (message marqué `coupe`, texte déjà reçu conservé), limite atteinte,
  jetons lents.
- Le même binaire se pilote sans écran (`printf 'Bonjour\n' | chatia`) :
  la boucle, la saisie, l'envoi et l'enregistrement passent par le même
  code que la version interactive.

## Règles suivies

`AGENTS.md` du dépôt : 4 espaces, pas d'accolades, `def main() -> Int`,
pas d'exceptions (`Option`/`Result`), `array_push` réaffecté, commentaires
et noms en français, identifiants ASCII. Un commit par brique, aucun push.
