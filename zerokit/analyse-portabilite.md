# Analyse de portabilité ZeroKit → TOM

_Première analyse : session tomc-perf / préparation chantier Mac, clone
`%TEMP%/zerokit/ZeroKit` (OskarGroth/ZeroKit), 96 fichiers Swift, ~103 000 lignes.
Mise à jour Mac M1 : référence épinglée `/tmp/ZeroKit-reference`, commit
`d1960d9f5560425f554ef22cd322b2258c946773` ; les volumes de la carte et l'état
des briques ci-dessous sont revérifiés sur cette référence._

## 1. Verdict global

ZeroKit se découpe en trois couches de portabilité très inégales :

1. **ZeroKitCore « headless »** (~15 000 lignes de primitives pures) : **port TOM pur,
   testable avec tomc sans appel Apple** — plusieurs briques sont déjà validées
   sur Mac M1, voir la section 6.
2. **Shaders MSL** (3 092 lignes de sources + 5 644 lignes de compiled dans la
   référence épinglée) : **des données générées, pas du code TOM** — sources
   dans `msl_source.tom`, trois payloads binaires `.metallib` en Base64 dans
   `msl_payloads.tom`, à décoder en `Array[UInt]`.
3. **Hôtes NSView/UIView + Metal/CoreText** (ZeroKitMac, ZeroKitIOS, Compositor,
   RenderContext) : **FFI C de TOM** via `unsafe module` + `--link shim.c` —
   le backend LLVM arm64/Mach-O est validé sur une branche séparée ; le shim
   Metal et les hôtes restent à implémenter.

## 2. Carte par module

| Module (ZeroKitCore) | Lignes | Stratégie | Commentaire |
|---|---|---|---|
| Physics/SpringPhysics.swift | 959 | **TOM pur** | Spring1D fait — `spring_1d.tom` (3 tests historiques) et helpers de référence utilisés par OverlayManager. Reste : Spring2D, ZeroKitMorph, ScrollAxisLock. |
| Input/ZeroKitOverlayManager.swift | 442 | **TOM pur** | Fait — `overlay_manager.tom` + `test_overlay.tom` (11 groupes) : pile/Z-order, focus, ressorts et placement ancré ; écarts v1 documentés. |
| Layout/FlexLayout.swift | 1104 | **TOM pur** | Fait — `flex_layout.tom` + `test_flex.tom` (11/11), grille auto et RTL compris. Le fichier contient aussi les deux layouts ci-dessous. |
| Layout/FlexLayout.swift — MasonryLayout (l. 968-1104) | 137 | **TOM pur** | Fait — `maconnerie.tom`, placement en colonnes et tri fusion. |
| Layout/FlexLayout.swift — VirtualListLayout (l. 884-967) | 84 | **TOM pur** | Fait — `liste_virtuelle.tom` + `test_virtuel.tom` (13/13), culling O(log N). |
| Layout/ZeroKitSnapEngine.swift | 205 | **TOM pur** | Fait — `snap_engine.tom` + `test_snap.tom` (10 groupes, 24 scénarios et 201 valeurs d’oracle) : snapMove sur deux axes, grille, guides et snapEdge ; écarts v1 documentés. |
| Layout/ZeroKitSplitLayout.swift | 182 | **TOM pur** | Fait — `split_layout.tom` + `test_split.tom` (12 groupes) : resolve, drag/double-clic, collapse animé et caches de hit-test, avec oracles Swift ; écarts v1 documentés. |
| Layout/ZeroKitCanvasCamera.swift | 335 | **TOM pur** | Géométrie/transformations 2D : module non commencé. |
| Typography/ZeroKitTextBuffer.swift | 627 | **TOM pur** | Fait — `tampon_texte.tom` (piece-table UTF-16, codecs et undo/redo) + `etat_editeur.tom` ; `test_tampon.tom` 15 groupes et `test_editeur.tom` 13 groupes. |
| Typography/GlyphAtlas.swift | 1616 | mixte | Atlas logique = TOM pur ; remplissage CGGlyph/CoreText = FFI Mac ; module non commencé. |
| Compositor/Compositor.swift | 1947 | différé | File de rendu : logique portable mais entrelacée avec MTLCommandBuffer. Extraire le noyau de tri/batching en TOM, garder les appels Metal en FFI. |
| Compositor/RenderContext.swift | 3060 | différé | Encodage GPU direct. Plus gros chantier FFI, à faire sur le Mac. |
| Shaders/ZeroKitCompiledShaders.swift | 5644 | **données générées** | Fait — `generer_msl.py` → `msl_payloads.tom` : trois `.metallib` binaires en Base64 canonique (macOS, iOS Simulator, iOS), décodage strict en `Array[UInt]`, jamais en `String` binaire. |
| Shaders/ZeroKitShaders.swift | 3092 | **données générées** | Fait — `generer_msl.py` → `msl_source.tom` : quatre blocs extraits octet par octet ; source composé de 154 150 octets, 5 vertex + 11 fragment. |
| Media/TexturePool.swift | 1147 | différé | Gestion MTLTexture : FFI. Politique d'éviction séparable en TOM pur. |
| Input/* — TextEditorState, TextSelection, ShortcutRouter, SelectionModel, UndoStack | 1846 | **TOM pur** | Portés — `etat_editeur.tom`, `text_selection.tom`, `routeur.tom`, `selection.tom`, `pile_undo.tom`, avec écarts v1 documentés en tête. Les autres contrôleurs Input ne sont pas portés. |
| Compositor/ZeroKitTheme.swift — OKLab, WCAG, rayons | 751 (v1 : l. 1-180) | **TOM pur** | Fait partiellement — `oklab.tom` + `test_oklab.tom` (12 groupes, 138 assertions) : OKLab, WCAG et rayons ; palettes/presets Theme non portés. |
| ZeroKitTestKit (harness) | 1506 | TOM pur | Non porté comme module ; les harnais TOM des briques livrées sont listés en section 6. |

Hors Core, dans la référence épinglée : ZeroKitMac (10 342 lignes Swift :
NSView, accessibility, context menu, text field controller) et ZeroKitIOS
(1 846 l.) = **FFI Mac**, dernier étage. ZeroKitShowcase/Recipes (55 774 l.)
= apps de démo : non portées dans un premier temps, mais utiles comme corpus de
tests d'intégration.

## 3. Correspondances de langage Swift → TOM

| Swift | TOM 1.6 | Piège |
|---|---|---|
| `struct` + `mutating func` | `struct` + fonction rendant un nouveau struct (PoC : `ress_step(s) -> Ressort`) | TOM n'a pas de mutation sur paramètre — style fonctionnel pur, naturel ici. |
| `Double` | `Float` (binary64, vérifié dans le runtime) | Correspondance exacte, zéro perte. |
| `Float` (Swift, 32 bits) | à éviter | Si un champ Swift est `Float`, le porter en `Float` TOM (64 bits) est un sur-coût négligeable mais un changement de sémantique — documenter. |
| `1e-6` | `0.000001` | Littéral flottant : partie fractionnaire obligatoire, `1e-6` refusé. |
| Protocoles (`Equatable`, etc.) | fonctions libres `eq_x(...)` | Pas de protocoles en TOM. |
| Closures avec capture | lambdas TOM à captures **figées** | Les callbacks UIKit-style deviennent des tableaux d'états + dispatch explicite. |
| `guard`/`if let` | `match` sur `Option[T]` | Exhaustivité vérifiée par le compilateur : plus sûr. |
| `enum` associés | `struct` + champ discriminant | Verbeux mais simple. |

## 4. Ordre de bataille proposé

1. **(fait)** Spring1D, puis OverlayManager et son ressort fidèle.
2. **(fait)** FlexLayout + MasonryLayout + VirtualListLayout, avec oracles
   numériques de géométrie.
3. **(portés)** TextBuffer + SelectionModel + ShortcutRouter + TextEditorState +
   TextSelection, avec tests différentiels et écarts v1 documentés.
4. **(fait partiellement)** OKLab/WCAG/rayons Theme ; palettes, presets et
   mesures typographiques générales restent à choisir comme briques suivantes.
5. **(fait)** Génération déterministe des sources MSL et des trois payloads
   `.metallib`, avec oracle Python indépendant et tests TOM C11/LLVM.
6. **Backend Mac** : LLVM arm64 natif validé sur la branche séparée
   `vibe/llvm18-consolidation`. Restent le shim FFI Metal
   (MTLDevice/MTLCommandQueue), le Compositor et les hôtes NSView/UIView.
7. **Extension du catalogue** : SnapEngine et SplitLayout sont désormais portés
   (section 6). Spring2D, ZeroKitMorph, CanvasCamera, GlyphAtlas, etc. ne sont pas
   commencés ; leur ordre est à arbitrer explicitement avant d'élargir le périmètre.

## 5. Risques

- **Compositor/RenderContext (~7 150 l. avec RenderContext+Vectors et
  RenderContextTypes)** : le plus gros bloc non-pur. Stratégie
  d'atténuation : ne porter que la logique de tri/batching/invalidation en TOM,
  l'encodage GPU reste du C dans le shim lié par `--link`.
- **Compteurs de références ARC vs RC TOM** : sémantique proche mais pas
  identique ; valider les cycles (TexturePool en gardien) par des tests de
  charge sur le Mac.
- **Contrats `requires/ensures`** : les invariants géométriques (largeurs
  non négatives, indices dans les bornes) doivent être exprimés en contrats
  TOM dès le port — c'est un gain net par rapport au Swift.

## 6. Validation Mac M1 des briques livrées

Validation avec tomc 2.0.0 (consolidation LLVM 18), sur les backends **C11**
et **LLVM arm64 natif** :

| Harnais | Résultat sur chacun des deux backends |
|---|---|
| `spring_1d.tom` | 3 tests OK |
| `test_editeur.tom` | 13 groupes OK |
| `test_flex.tom` | 11/11 OK |
| `test_input.tom` | 8 groupes OK |
| `test_tampon.tom` | 15 groupes OK |
| `test_text_selection.tom` | 10 groupes OK |
| `test_virtuel.tom` | 13/13 OK |
| `test_overlay.tom` | 11 groupes OK |
| `test_oklab.tom` | 12 groupes, 138 assertions OK |
| `test_msl.tom` | 5 groupes OK |
| `test_split.tom` | 12 groupes OK |
| `test_snap.tom` | 10 groupes, 24 scénarios et 201 valeurs d’oracle OK |

**Total : 24/24 exécutions vertes.** Les sorties C11 et LLVM sont identiques
pour onze harnais ; pour `test_msl.tom`, seules les mesures de temps affichées
diffèrent, les longueurs, hashs et contrôles sont identiques.

Contrôles MSL supplémentaires :

- `generer_msl.py --check` : les trois modules régénérés sont identiques ;
- `test_msl_generation.py` : HEAD Git épinglé vérifié fail-closed, extraction
  Python indépendante, comparaison octet par octet, SHA-256 figés, métadonnées,
  déterminisme, hygiène et gardes de cas limites, tout vert ;
- source composé : **154 150 octets**, 154 142 caractères, FNV-1a
  `0x1bcb7617074a86e8`, SHA-256
  `30f5032a726573891209482ab633c38cf96cd8f663d254afa1e8634b520f405b` ;
- payloads décodés :

| Plateforme | Octets | FNV-1a 64 |
|---|---:|---|
| macOS | 164 890 | `0x8c9a2c617ff9ff24` |
| iOS Simulator | 170 122 | `0x6d174555a29a581d` |
| iOS | 169 706 | `0xa25b3301f087fed4` |

Cette brique vérifie les sources et payloads comme **données** ; elle ne
recompile pas Metal et ne valide pas leur exécution sur GPU.
