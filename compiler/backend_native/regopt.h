/* TOM — optimiseur de code machine du backend natif (System V).
 *
 * nativegen.c émet un assembleur direct où chaque valeur vit dans une
 * case de pile. Ce module relit ce texte fonction par fonction, élève
 * les cases en registres virtuels, simplifie, intègre les petites
 * fonctions à leur site d'appel, puis alloue les registres machine
 * par coloriage. Aucune vérification du langage n'est retirée sans
 * preuve locale : bornes, débordements et contrats gardent leur
 * branche d'erreur, avec le même message et la même position.
 *
 * Principe de prudence : une fonction contenant une forme inconnue de
 * l'analyseur est rendue telle quelle, à l'octet près. La sortie ne
 * dépend que de l'entrée (génération déterministe). */
#ifndef TOM_REGOPT_H
#define TOM_REGOPT_H

#include <stdbool.h>
#include <stddef.h>

/* Zone de pile d'une valeur : [disp, disp + size[ depuis %rbp. */
typedef struct {
    long disp;
    long size; /* taille réelle du type, en octets */
} TomRegZone;

typedef struct {
    const char *name;
    size_t beg, end;   /* tranche de texte, de l'étiquette au dernier ret */
    TomRegZone *zones; /* valeurs de la fonction (libérées par l'appelant) */
    size_t nzones;
    long framesize;    /* cadre d'origine : %rsp = %rbp - framesize */
    long outbytes;     /* zone des arguments sortants, en bas du cadre */
    int retregs;       /* registres entiers portant le résultat (0..2) */
} TomRegFunc;

/* Rend le texte complet avec les fonctions décrites optimisées ; le
 * reste est recopié. Les tranches sont disjointes et croissantes. */
char *tom_regopt(const char *text, size_t len, const TomRegFunc *funcs, size_t nfuncs);

#endif
