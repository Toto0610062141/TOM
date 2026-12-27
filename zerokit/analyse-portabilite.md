# Analyse de portabilité ZeroKit → TOM

_Date : session tomc-perf / préparation chantier Mac. Clone de référence :
`%TEMP%/zerokit/ZeroKit` (OskarGroth/ZeroKit), 96 fichiers Swift, ~103 000 lignes._

## 1. Verdict global

ZeroKit se découpe en trois couches de portabilité très inégales :

1. **ZeroKitCore « headless »** (~15 000 lignes de primitives pures) : **port TOM pur,
   testable dès maintenant sur Windows avec tomc** — aucun appel Apple requis.
2. **Shaders MSL** (~7 700 lignes mais essentiellement des chaînes embarquées) :
   **des données, pas du code** — à copier comme `String` TOM, inchangés.
3. **Hôtes NSView/UIView + Metal/CoreText** (ZeroKitMac, ZeroKitIOS, Compositor,
   RenderContext) : **FFI C de TOM** via `unsafe module` + `--link shim.c` —
   nécessite le backend macOS de tomc (Mach-O), à implémenter sur le Mac.

## 2. Carte par module

| Module (ZeroKitCore) | Lignes | Stratégie | Commentaire |
|---|---|---|---|
| Physics/SpringPhysics.swift | 926 | **TOM pur** | Fait — PoC `spring_1d.tom` validé (3 tests, physique exacte). Reste : Spring2D, ZeroKitMorph (matrices de morphing), ScrollAxisLock. |
| Layout/FlexLayout.swift | 1101 | **TOM pur** | Algorithme flexbox déterministe (mesures + résolution en 2 passes), zéro dépendance Apple. Port direct. |
| Layout/MasonryLayout | ~600 | **TOM pur** | Idem, placement en colonnes. |
| Layout/VirtualListLayout | ~400 | **TOM pur** | Fenêtre virtuelle + indices visibles : entiers purs. |
| Layout/SnapEngine | ~500 | **TOM pur** | Magnétisme de scroll : appelle Spring1D, déjà porté. |
| Layout/SplitLayout, CanvasCamera | ~800 | **TOM pur** | Géométrie/transformations 2D : Doubles purs. |
| Typography/TextBuffer.swift | ~700 | **TOM pur** | Piece-table (éditeur de texte) : structures de données pures, excellent candidat TOM. |
| Typography/GlyphAtlas.swift | 1192 | mixte | Atlas logique = TOM pur ; remplissage CGGlyph/CoreText = FFI Mac. |
| Compositor/Compositor.swift | 2595 | différé | File de rendu : logique portable mais entrelacée avec MTLCommandBuffer. Extraire le noyau de tri/batching en TOM, garder les appels Metal en FFI. |
| Compositor/RenderContext.swift | 4510 | différé | Encodage GPU direct. Plus gros chantier FFI, à faire sur le Mac. |
| Shaders/ZeroKitCompiledShaders.swift | 4842 | **données** | Chaînes `.msl` embarquées : copier en `String` TOM (attention aux `\n`/échappements — générer par script). |
| Shaders/ZeroKitShaders.swift | 2793 | données | Sources MSL haute niveau : idem. |
| Media/TexturePool.swift | 1147 | différé | Gestion MTLTexture : FFI. Politique d'éviction séparable en TOM pur. |
| Input/* (TextEditorState, ShortcutRouter, SelectionModel) | ~2000 | **TOM pur** | Machines à états clavier/sélection : entiers et chaînes, parfait pour TOM. |
| OKLab, WCAG contrast, mesure de texte | ~600 | **TOM pur** | Maths pures Float64. |
| ZeroKitTestKit (harness) | 954 | TOM pur | À réécrire comme tests tomc natifs. |

Hors Core : ZeroKitMac (4 100 l. : NSView, accessibility, context menu, text
field controller) et ZeroKitIOS (836 l.) = **100 % FFI Mac**, dernier étage,
après que le backend Mach-O produit des fenêtres. ZeroKitShowcase/Recipes
(~35 000 l.) = apps de démo : non portées dans un premier temps, mais utiles
comme corpus de tests d'intégration.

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

1. **(fait)** Spring1D — validé, sert de gabarit de style.
2. FlexLayout + MasonryLayout + VirtualListLayout (~2 100 l.) — cœur utile,
   testable par oracle numérique (géométrie attendue) sur Windows.
3. TextBuffer (piece-table) + SelectionModel + ShortcutRouter (~1 500 l.) —
   testable par differential testing vs le source Swift.
4. OKLab/WCAG/mesures (~600 l.) — rapide.
5. Génération TOM des shaders MSL (script Python : Swift `String` → TOM).
6. Sur le Mac : backend Mach-O de tomc (voir `plan-macos-tomc.md`), puis shim
   FFI Metal (MTLDevice/MTLCommandQueue en C), puis Compositor, puis l'hôte
   NSView. Les couches 1-5 déjà validées sur Windows s'y branchent telles quelles.

## 5. Risques

- **Compositor/RenderContext (7 100 l.)** : le plus gros bloc non-pur. Stratégie
  d'atténuation : ne porter que la logique de tri/batching/invalidation en TOM,
  l'encodage GPU reste du C dans le shim lié par `--link`.
- **Compteurs de références ARC vs RC TOM** : sémantique proche mais pas
  identique ; valider les cycles (TexturePool en gardien) par des tests de
  charge sur le Mac.
- **Contrats `requires/ensures`** : les invariants géométriques (largeurs
  non négatives, indices dans les bornes) doivent être exprimés en contrats
  TOM dès le port — c'est un gain net par rapport au Swift.
