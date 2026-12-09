/* TOM — tomlint (commande « tomc lint »), AUD-TOOL-002.
 * Règles consultatives : uniquement des avertissements, sans effet sur
 * check, build ou run. Entrée : AST et résolution d'un programme qui a
 * franchi les passes 1 à 5 sans erreur.
 *   TOM-LINT-001  variable locale jamais lue
 *   TOM-LINT-002  « let mut » jamais réaffectée
 *   TOM-LINT-003  instruction inaccessible
 *   TOM-LINT-004  « not a == b » se lit « (not a) == b » (OD-032)
 * Un nom commençant par « _ » est exempté des règles 001 et 002. */
#ifndef TOM_LINT_H
#define TOM_LINT_H

#include "../diag/diag.h"
#include "../parser/parser.h"
#include "../resolver/resolver.h"

/* Ajoute les avertissements à diags ; renvoie leur nombre. */
size_t tom_lint(const TomAst *ast, const TomResolution *res, TomDiagList *diags);

#endif
