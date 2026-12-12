/* TOM — couche TOM Optimizer (1.5, OD-099, spec/optimizer.md).
 * Transformations sur la TOM-IR construite par tom_ir_build, en fin
 * de passe 5, avant sérialisation (« tomc ir ») et consommation par
 * le backend LLVM : pliage de constantes gardé (OPT-F) et
 * élimination de code mort à liste blanche (OPT-D). Aucun
 * diagnostic, aucune sémantique nouvelle : tout cas non couvert par
 * les conditions de sûreté de la spec est laissé strictement intact. */
#ifndef TOM_OPTIMIZER_H
#define TOM_OPTIMIZER_H

#include "ir.h"

/* Applique les passes de spec/optimizer.md au module, en place :
 * par fonction — pliage de constantes (branchements compris),
 * suppression des blocs devenus inaccessibles, puis élimination
 * itérée des instructions à résultat inutilisé de la liste blanche. */
void tom_ir_optimize(TomIrModule *m);

#endif
