/* TOM — passe 5 : vérificateur de contrats.
 * En 0.1, la grammaire n'a pas de syntaxe de contrat (requires/ensures :
 * OD-012, OD-056) : la passe ne produit aucune obligation. Elle existe pour
 * fixer la place de la passe dans la chaîne (OD-055). Les contrôles faits à
 * l'exécution (dépassement, division par zéro) relèvent du backend et ne sont
 * pas présentés comme des preuves (UNKNOWN n'est jamais PROVED). */
#ifndef TOM_VERIFIER_H
#define TOM_VERIFIER_H

#include <stddef.h>

#include "../typecheck/typecheck.h"

typedef enum { TOM_PROOF_PROVED, TOM_PROOF_RUNTIME_CHECKED, TOM_PROOF_UNKNOWN, TOM_PROOF_FAILED } TomProofStatus;

typedef struct {
    size_t obligations; /* 0 en 0.1 */
} TomVerification;

/* Passe identité en 0.1 : renvoie toujours true. */
int tom_verify(const TomAst *ast, const TomTypes *types, TomVerification *out, TomDiagList *diags);

#endif
