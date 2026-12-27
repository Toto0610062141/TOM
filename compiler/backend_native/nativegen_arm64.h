/* TOM 2.0 — backend natif arm64 macOS, jalon J3 : socle scalaire.
 *
 * Consomme le même module TOM-IR que nativegen.c et llvmgen.c, mais émet
 * uniquement le socle AArch64 validé par le jalon J3 : fonctions Int,
 * constantes et emplacements Int/Bool, appels directs, arithmétique Int,
 * cmp ordonné sur Int, eq sur Int/Bool, branchements et point d'entrée C
 * Mach-O.
 *
 * Limites assumées du socle : 256 emplacements et huit paramètres par
 * fonction, nom de cible de 127 caractères maximum. Les branchements
 * conditionnels passent par des trampolines locaux ; les blocs sont atteints
 * par b (portée ±128 Mio).
 *
 * Ce générateur est volontairement distinct du générateur x86-64. Toute
 * forme hors de ce périmètre (agrégats, chaînes, flottants, FFI, fermetures,
 * comptage de références, etc.) rend false : le pilote rapporte alors
 * TOM-BUILD-006, sans repli silencieux vers un autre backend. */
#ifndef TOM_NATIVEGEN_ARM64_H
#define TOM_NATIVEGEN_ARM64_H

#include <stdbool.h>
#include <stdio.h>

#include "../ir/ir.h"

bool tom_nativegen_arm64(FILE *out, const TomIrModule *m, const char *source_path,
                         int main_line, int main_col);

#endif
