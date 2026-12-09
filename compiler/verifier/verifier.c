#include "verifier.h"

int tom_verify(const TomAst *ast, const TomTypes *types, TomVerification *out, TomDiagList *diags) {
    (void)ast;
    (void)types;
    (void)diags;
    out->obligations = 0;
    return 1;
}
