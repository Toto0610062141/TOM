#include "diag.h"

#include "../common/utf8.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n);
    if (!q) {
        fputs("tomc: mémoire insuffisante\n", stderr);
        exit(70);
    }
    return q;
}

static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = xrealloc(NULL, n);
    memcpy(d, s, n);
    return d;
}

void tom_diag_init(TomDiagList *list, const char *file) {
    memset(list, 0, sizeof *list);
    list->file = file;
}

void tom_diag_free(TomDiagList *list) {
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].message);
        free(list->items[i].help);
        free(list->items[i].label);
    }
    free(list->items);
    memset(list, 0, sizeof *list);
}

void tom_diag_add(TomDiagList *list, const char *code, TomSeverity sev,
                  TomSpan span, const char *help, const char *fmt, ...) {
    if (list->count == list->cap) {
        list->cap = list->cap ? list->cap * 2 : 8;
        list->items = xrealloc(list->items, list->cap * sizeof *list->items);
    }
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) n = 0;
    char *msg = xrealloc(NULL, (size_t)n + 1);
    vsnprintf(msg, (size_t)n + 1, fmt, ap2);
    va_end(ap2);

    TomDiagnostic *d = &list->items[list->count++];
    d->code = code;
    d->severity = sev;
    d->span = span;
    d->message = msg;
    d->help = help ? xstrdup(help) : NULL;
    d->has_label = false;
    d->label = NULL;
    if (sev == TOM_SEV_ERROR) list->error_count++;
}

void tom_diag_label(TomDiagList *list, TomSpan span, const char *msg) {
    if (list->count == 0) return;
    TomDiagnostic *d = &list->items[list->count - 1];
    free(d->label);
    d->has_label = true;
    d->label_span = span;
    d->label = xstrdup(msg);
}

static const char *sev_fr(TomSeverity s) {
    return s == TOM_SEV_ERROR ? "erreur" : "avertissement";
}

static const char *sev_json(TomSeverity s) {
    return s == TOM_SEV_ERROR ? "error" : "warning";
}

void tom_diag_print_human(FILE *out, const TomDiagList *list) {
    for (size_t i = 0; i < list->count; i++) {
        const TomDiagnostic *d = &list->items[i];
        fprintf(out, "%s:%u:%u: %s[%s]: %s\n", list->file ? list->file : "<entrée>",
                (unsigned)d->span.line, (unsigned)d->span.column, sev_fr(d->severity),
                d->code, d->message);
        if (d->has_label)
            fprintf(out, "  note : %s:%u:%u: %s\n", list->file ? list->file : "<entrée>",
                    (unsigned)d->label_span.line, (unsigned)d->label_span.column, d->label);
        if (d->help) fprintf(out, "  aide : %s\n", d->help);
    }
}

void tom_json_string(FILE *out, const char *s, size_t len) {
    fputc('"', out);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"': fputs("\\\"", out); break;
        case '\\': fputs("\\\\", out); break;
        case '\n': fputs("\\n", out); break;
        case '\r': fputs("\\r", out); break;
        case '\t': fputs("\\t", out); break;
        default:
            if (c < 0x20 || c == 0x7F) {
                fprintf(out, "\\u%04x", c);
            } else if (c >= 0x80) {
                uint32_t cp;
                int n = tom_utf8_decode((const unsigned char *)s + i, len - i, &cp);
                if (n == 0) {
                    fputs("\\ufffd", out); /* octet invalide : JSON reste valide */
                } else {
                    fwrite(s + i, 1, (size_t)n, out);
                    i += (size_t)n - 1;
                }
            } else {
                fputc(c, out);
            }
        }
    }
    fputc('"', out);
}

static void diag_print_one_json(FILE *out, const TomDiagnostic *d, const char *file) {
    fputs("{\"tool\":\"tomc\",\"severity\":", out);
    tom_json_string(out, sev_json(d->severity), strlen(sev_json(d->severity)));
    fputs(",\"code\":", out);
    tom_json_string(out, d->code, strlen(d->code));
    fputs(",\"message\":", out);
    tom_json_string(out, d->message, strlen(d->message));
    fputs(",\"primary\":{\"file\":", out);
    tom_json_string(out, file, strlen(file));
    fprintf(out, ",\"line\":%u,\"column\":%u,\"offset\":%u,\"end\":%u}",
            (unsigned)d->span.line, (unsigned)d->span.column,
            (unsigned)d->span.start, (unsigned)d->span.end);
    fputs(",\"labels\":[", out);
    if (d->has_label) {
        fputs("{\"file\":", out);
        tom_json_string(out, file, strlen(file));
        fprintf(out, ",\"line\":%u,\"column\":%u,\"offset\":%u,\"end\":%u,\"message\":",
                (unsigned)d->label_span.line, (unsigned)d->label_span.column,
                (unsigned)d->label_span.start, (unsigned)d->label_span.end);
        tom_json_string(out, d->label, strlen(d->label));
        fputc('}', out);
    }
    fputc(']', out);
    if (d->help) {
        fputs(",\"help\":", out);
        tom_json_string(out, d->help, strlen(d->help));
    }
    fputc('}', out);
}

/* 0.5 : un seul tableau JSON pour plusieurs listes (une par unité),
 * chaque diagnostic portant le fichier de sa propre liste. */
void tom_diag_print_json_multi(FILE *out, const TomDiagList *const *lists, size_t n) {
    fputc('[', out);
    bool first = true;
    for (size_t i = 0; i < n; i++) {
        const TomDiagList *list = lists[i];
        const char *file = list->file ? list->file : "<entrée>";
        for (size_t j = 0; j < list->count; j++) {
            if (!first) fputc(',', out);
            first = false;
            diag_print_one_json(out, &list->items[j], file);
        }
    }
    fputc(']', out);
}

void tom_diag_print_json(FILE *out, const TomDiagList *list) {
    const char *file = list->file ? list->file : "<entrée>";
    fputc('[', out);
    for (size_t i = 0; i < list->count; i++) {
        const TomDiagnostic *d = &list->items[i];
        if (i) fputc(',', out);
        fputs("{\"tool\":\"tomc\",\"severity\":", out);
        tom_json_string(out, sev_json(d->severity), strlen(sev_json(d->severity)));
        fputs(",\"code\":", out);
        tom_json_string(out, d->code, strlen(d->code));
        fputs(",\"message\":", out);
        tom_json_string(out, d->message, strlen(d->message));
        fputs(",\"primary\":{\"file\":", out);
        tom_json_string(out, file, strlen(file));
        fprintf(out, ",\"line\":%u,\"column\":%u,\"offset\":%u,\"end\":%u}",
                (unsigned)d->span.line, (unsigned)d->span.column,
                (unsigned)d->span.start, (unsigned)d->span.end);
        fputs(",\"labels\":[", out);
        if (d->has_label) {
            fputs("{\"file\":", out);
            tom_json_string(out, file, strlen(file));
            fprintf(out, ",\"line\":%u,\"column\":%u,\"offset\":%u,\"end\":%u,\"message\":",
                    (unsigned)d->label_span.line, (unsigned)d->label_span.column,
                    (unsigned)d->label_span.start, (unsigned)d->label_span.end);
            tom_json_string(out, d->label, strlen(d->label));
            fputc('}', out);
        }
        fputc(']', out);
        if (d->help) {
            fputs(",\"help\":", out);
            tom_json_string(out, d->help, strlen(d->help));
        }
        fputc('}', out);
    }
    fputc(']', out);
}
