/* TOM — passe 5 (fin) : émetteur TOM-IR (0.6, DR-09 option B, OD-077).
 * Source de vérité du format : spec/ir.md. L'IR est construite en
 * mémoire pour le programme entier (tous les modules chargés,
 * spécialisations génériques monomorphisées selon les mêmes règles et
 * le même plafond que le backend C11), puis sérialisée en texte stable
 * (même programme, même IR, octet pour octet) par tom_ir_write.
 *
 * L'émetteur est l'équivalent, instruction par instruction, de
 * l'abaissement du backend C11 (compiler/backend_c11/codegen.c) : même
 * collecte des spécialisations, mêmes noms manglés, même discipline de
 * propriété (retain/release exactement aux mêmes endroits), même
 * instrumentation des contrats. Il ne produit aucune sémantique
 * nouvelle et n'abandonne aucune construction du langage.
 *
 * Interface pour le backend LLVM (partie C, OD-078) : tom_ir_build
 * renvoie un TomIrModule possédé par l'appelant — déclarations de
 * types (texte canonique de la déclaration), nom de la fonction
 * d'entrée, et fonctions ; chaque fonction porte son en-tête « def »
 * canonique et ses blocs de base étiquetés (« entry », « bb1 », …),
 * chaque bloc portant ses instructions sous leur forme textuelle
 * canonique de spec/ir.md §4 (une chaîne par instruction, sans
 * indentation). Le backend LLVM consomme donc la même forme stable
 * que celle que « tomc ir » écrit, sans repasser par l'AST.
 * tom_ir_program combine construction et sérialisation (pilote). */
#ifndef TOM_IR_H
#define TOM_IR_H

#include <stdio.h>

#include "../resolver/resolver.h" /* TomProgram, TomModule */

/* Une instruction : sa forme textuelle canonique (spec/ir.md §4),
 * sans indentation ni retour à la ligne. */
typedef struct {
    char *text;
} TomIrInstr;

/* Un bloc de base : étiquette (« entry », « bb1 », …) et instructions ;
 * la dernière instruction est toujours un terminateur (br, cbr, ret,
 * unreachable). */
typedef struct {
    char *label;
    TomIrInstr *instrs;
    size_t count, cap;
} TomIrBlock;

/* Une fonction : nom manglé (sans le « @ »), en-tête « def » canonique
 * complet, blocs dans l'ordre de création (bloc « entry » d'abord). */
typedef struct {
    char *name;
    char *header;
    TomIrBlock *blocks;
    size_t nblocks, capblocks;
} TomIrFunc;

/* Une déclaration de type utilisateur spécialisé : nom manglé (sans le
 * « @ ») et ligne de déclaration canonique complète. */
typedef struct {
    char *name;
    char *text;
} TomIrTypeDecl;

/* Le module IR d'un programme entier. */
typedef struct {
    char *source_name; /* nom de base du fichier d'entrée */
    char *entry;       /* nom manglé de la fonction main, ou NULL */
    char **externs; /* 0.6 (OD-079) : lignes « extern def @nom(...) »
                       * dans l'ordre des modules puis des déclarations */
    size_t nexterns;
    char **exports; /* 1.3 niveau C (OD-097, FFI-G-06) : lignes
                       * « export def @nom = @interne(...) » du module
                       * principal, dans l'ordre des déclarations */
    size_t nexports;
    TomIrTypeDecl *types; /* triées par nom manglé */
    size_t ntypes;
    TomIrFunc *funcs; /* fonction d'entrée d'abord, puis ordre
                         d'émission de la monomorphisation */
    size_t nfuncs;
} TomIrModule;

/* Construit l'IR en mémoire. Précondition : programme chargé et
 * compilé sans erreur (tom_program_compile). source_name : nom de
 * base du fichier d'entrée (en-tête seulement, aucun chemin).
 * PGO (1.2, OD-096, spec/pgo.md §4) : pgo autorise les formes natives
 * suffixées « n » pour les opérations prouvées ; pgo == false n'émet
 * aucune forme « n » (IR intégralement vérifiée, comme en 1.1.2).
 * Optimizer (1.5, OD-099, spec/optimizer.md) : opt applique la
 * couche TOM Optimizer au module construit (pliage de constantes,
 * code mort) ; opt == false rend le module strictement identique à
 * celui de la 1.4.0, à PGO égal. */
TomIrModule *tom_ir_build(const TomProgram *prog, const char *source_name, bool pgo, bool opt);

/* Sérialise le module IR sur out, exactement selon spec/ir.md §1. */
void tom_ir_write(FILE *out, const TomIrModule *m);

/* Libère un module construit par tom_ir_build. */
void tom_ir_free(TomIrModule *m);

/* Raccourci du pilote : construit puis écrit l'IR du programme. */
void tom_ir_program(FILE *out, const TomProgram *prog, const char *source_name, bool pgo, bool opt);

#endif
