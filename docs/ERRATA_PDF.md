# Errata des PDF TOM

> **Mise à jour du 2026-12-09.** Les sept documents de référence ont été réécrits à partir de `docs/pdf_src/` (voir `docs/pdf/`). Cette liste ne concerne plus que les éditions antérieures, archivées dans `PDF/historique/` et non normatives.

Révision 2026-12-09. Les PDF ne sont pas régénérés ; ce fichier liste les corrections à leur appliquer. En cas de conflit, `spec/` et `spec/OPEN_DECISIONS.md` font foi (préséance : `spec/STATUS.md`).

## Syntaxe ratifiée qui remplace celle des PDF
| Sujet | Décision | PDF concernés |
|---|---|---|
| Déclaration de fonction | `def` (OD-016) | `fn` : TOM_01 à TOM_05, Guide du kit ; `function` : Annexes 01–05, Volumes I–III, Référence technique 5 dossiers, Bibliothèque consolidée |
| Liaison mutable | `let mut x = e` (OD-036) | `mut x = e` : TOM_01, TOM_05, Volume I, Volume II |
| Lambdas | `fn` n'est plus disponible comme mot-clé de lambda sans nouvelle décision | Grand Manuel, spécification 1.0 |
| Visibilité | `pub` seul en 0.1 (OD-037) | `public/private/module/protected` : Grand Manuel, 1.0, Volume I |
| Commentaires | `#` seul ; `/* */` n'est pas un commentaire (OD-019) | Grand Manuel, 1.0, Volume I |
| Diagnostics | schéma `TOM-<PHASE>-<NNN>` (OD-054) ; `TOM-E001…E601` abandonné ; `TOM-TYPE-BOOL` devient alias de `TOM-TYPE-002` | spécification 1.0, Bibliothèque consolidée, TOM_05, Guide du kit |
| Langage du bootstrap | C11 (OD-055) | Grand Manuel (compilateur `*.tom`), TOM_04 (« C11 ou langage hôte ») |
| Passes | six passes du kit ; le lowering IR fait partie du backend | Grand Manuel (lowering + codegen, sans vérificateur) |

## Erreurs internes à corriger
- **TOM_01 §6** : `read_config` se termine par `parse_config(bytes)` sans `return`, alors que §4 exige un `return` (OD-038). Écrire `return parse_config(bytes)`.
- **TOM_05 T002** : utilise un littéral de liste absent de la grammaire → cas B001, supprimé en 0.4 (double emploi avec X058 ; le littéral de tableau et le `for` sur `Array` sont acceptés depuis la 0.3).
- **TOM_02** : nomme `IoError` ; Volume I et Annexe 02 écrivent `IOError`. Nom retenu : `IoError`.
- **Volume I** définit ÉTABLI comme « présent dans le Grand Manuel », ce qui contredit la préséance ratifiée (OD-061).
- **Spécification 1.0** : dépassement géré par une option globale de compilation, contraire à TOM_01 (OD-053, ouvert).
- **Spécification 1.0 et Grand Manuel** : exceptions `throw/catch`, contre « Result seul » dans TOM_01/03 (OD-052, ouvert).
- **Points d'entrée** : `main() -> Int` (kit), `-> Unit` (1.0), `-> Result[Int, IOError]` (Annexe 02) (OD-040, ouvert).

## Défauts de rendu
Annexes 01 et 05, Référence technique 5 dossiers et d'autres PDF affichent des objets ReportLab bruts (`Paragraph(… ParaFrag …)`) à la place des blocs de code. La liste « Artefacts normatifs » d'Annexe 01 §6 est perdue (`ListFlowable object`). Régénérer ces PDF depuis leur source (OD-060).
