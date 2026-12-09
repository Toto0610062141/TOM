/* TOM — diagnostics structurés (D04 §4, OD-054).
 * Un diagnostic = code stable, sévérité, position, message, aide.
 * Sorties humaine et JSON produites à partir du même objet. */
#ifndef TOM_DIAG_H
#define TOM_DIAG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum { TOM_SEV_ERROR, TOM_SEV_WARNING } TomSeverity;

/* Position source : offsets en octets [start, end), ligne et colonne
 * (1-based) du début. La colonne compte des scalaires Unicode. */
typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t line;
    uint32_t column;
} TomSpan;

typedef struct {
    const char *code;   /* chaîne statique, ex. "TOM-LEX-002" */
    TomSeverity severity;
    TomSpan span;
    char *message;      /* alloué */
    char *help;         /* alloué, peut être NULL */
    /* Label secondaire facultatif (au plus un) : autre position utile,
     * par exemple la déclaration masquée ou redéclarée. */
    bool has_label;
    TomSpan label_span;
    char *label;        /* alloué si has_label */
} TomDiagnostic;

typedef struct {
    const char *file;   /* nom affiché, non possédé */
    TomDiagnostic *items;
    size_t count;
    size_t cap;
    size_t error_count;
} TomDiagList;

void tom_diag_init(TomDiagList *list, const char *file);
void tom_diag_free(TomDiagList *list);

/* help peut être NULL. message est un format printf. */
void tom_diag_add(TomDiagList *list, const char *code, TomSeverity sev,
                  TomSpan span, const char *help, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 6, 7)))
#endif
    ;

/* Attache un label secondaire au dernier diagnostic ajouté. */
void tom_diag_label(TomDiagList *list, TomSpan span, const char *msg);

void tom_diag_print_human(FILE *out, const TomDiagList *list);
void tom_diag_print_json(FILE *out, const TomDiagList *list);
void tom_diag_print_json_multi(FILE *out, const TomDiagList *const *lists, size_t n);

/* Écrit s en chaîne JSON (avec guillemets). */
void tom_json_string(FILE *out, const char *s, size_t len);

#endif
