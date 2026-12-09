/* tomlex — outil de développement : affiche les tokens et diagnostics du
 * lexer TOM. Ce n'est pas une commande de tomc (cli.toml, OD-014).
 *
 * Usage : tomlex [--format human|json|test] <fichier.tom>
 *   human (défaut) : tokens sur stdout, diagnostics sur stderr
 *   json           : {"tokens":[...],"diagnostics":[...]} sur stdout
 *   test           : tokens puis diagnostics sur stdout (snapshots)
 * Codes de sortie de l'outil : 0 sans erreur, 1 erreurs lexicales,
 * 2 usage ou lecture impossible. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../compiler/common/utf8.h"
#include "../compiler/diag/diag.h"
#include "../compiler/lexer/lexer.h"

static unsigned char *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, n = 0;
    unsigned char *buf = malloc(cap);
    if (!buf) { fclose(f); return NULL; }
    for (;;) {
        size_t r = fread(buf + n, 1, cap - n, f);
        n += r;
        if (r == 0) break;
        if (n == cap) {
            if (cap > (size_t)UINT32_MAX / 2) { free(buf); fclose(f); return NULL; }
            cap *= 2;
            unsigned char *nb = realloc(buf, cap);
            if (!nb) { free(buf); fclose(f); return NULL; }
            buf = nb;
        }
    }
    int err = ferror(f);
    fclose(f);
    if (err) { free(buf); return NULL; }
    *len = n;
    return buf;
}

static void print_escaped(FILE *out, const char *s, size_t n) {
    fputc('"', out);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') fputs("\\\"", out);
        else if (c == '\\') fputs("\\\\", out);
        else if (c == '\n') fputs("\\n", out);
        else if (c == '\r') fputs("\\r", out);
        else if (c == '\t') fputs("\\t", out);
        else if (c < 0x20 || c == 0x7F) fprintf(out, "\\x%02X", c);
        else if (c >= 0x80) {
            uint32_t cp;
            int k = tom_utf8_decode((const unsigned char *)s + i, n - i, &cp);
            if (k == 0) fprintf(out, "\\x%02X", c); /* octet invalide */
            else { fwrite(s + i, 1, (size_t)k, out); i += (size_t)k - 1; }
        } else fputc(c, out);
    }
    fputc('"', out);
}

static void print_token_line(FILE *out, const TomToken *t) {
    fprintf(out, "%u:%u %s", (unsigned)t->span.line, (unsigned)t->span.column,
            tom_token_kind_name(t->kind));
    switch (t->kind) {
    case TOM_TK_IDENT:
    case TOM_TK_RESERVED:
    case TOM_TK_ERROR:
        fputc(' ', out);
        print_escaped(out, t->text, t->text_len);
        break;
    case TOM_TK_INT:
        fprintf(out, " %.*s", (int)t->text_len, t->text);
        if (t->int_overflow) fputs(" =dépasse-u64", out);
        else fprintf(out, " =%llu", (unsigned long long)t->int_value);
        break;
    case TOM_TK_FLOAT:
        fprintf(out, " %.*s =%.17g", (int)t->text_len, t->text, t->float_value);
        break;
    case TOM_TK_STRING:
        fputc(' ', out);
        print_escaped(out, t->str_value, t->str_len);
        break;
    default:
        break;
    }
    fputc('\n', out);
}

static void print_tokens_json(FILE *out, const TomTokenList *toks) {
    fputc('[', out);
    for (size_t i = 0; i < toks->count; i++) {
        const TomToken *t = &toks->items[i];
        if (i) fputc(',', out);
        fprintf(out, "{\"kind\":\"%s\",\"line\":%u,\"column\":%u,\"offset\":%u,\"end\":%u,\"text\":",
                tom_token_kind_name(t->kind), (unsigned)t->span.line,
                (unsigned)t->span.column, (unsigned)t->span.start, (unsigned)t->span.end);
        tom_json_string(out, t->text, t->text_len);
        if (t->kind == TOM_TK_STRING) {
            fputs(",\"value\":", out);
            tom_json_string(out, t->str_value, t->str_len);
        } else if (t->kind == TOM_TK_INT) {
            if (t->int_overflow) fputs(",\"overflow_u64\":true", out);
            else fprintf(out, ",\"value\":%llu", (unsigned long long)t->int_value);
        } else if (t->kind == TOM_TK_FLOAT) {
            /* JSON n'a pas de littéral infini ou NaN : un flottant non fini
             * (ex. 1.0e999, débordement de strtod) est émis comme chaîne,
             * sinon %.17g ne serait pas du JSON valide (fuzz_lexer P2). */
            if (isnan(t->float_value)) fputs(",\"value\":\"nan\"", out);
            else if (isinf(t->float_value))
                fputs(t->float_value < 0 ? ",\"value\":\"-inf\"" : ",\"value\":\"inf\"", out);
            else fprintf(out, ",\"value\":%.17g", t->float_value);
        }
        fputc('}', out);
    }
    fputc(']', out);
}

int main(int argc, char **argv) {
    const char *format = "human";
    const char *path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--format") == 0 && i + 1 < argc) format = argv[++i];
        else if (argv[i][0] == '-' && argv[i][1] == '-') path = NULL, i = argc;
        else path = argv[i];
    }
    if (!path || (strcmp(format, "human") && strcmp(format, "json") && strcmp(format, "test"))) {
        fputs("usage : tomlex [--format human|json|test] <fichier.tom>\n", stderr);
        return 2;
    }
    size_t len = 0;
    unsigned char *src = read_file(path, &len);
    if (!src) {
        fprintf(stderr, "tomlex: lecture impossible : %s\n", path);
        return 2;
    }

    TomDiagList diags;
    tom_diag_init(&diags, path);
    TomTokenList toks = {0};
    bool ok = tom_lex(src, len, &toks, &diags);

    if (strcmp(format, "json") == 0) {
        fputs("{\"tokens\":", stdout);
        print_tokens_json(stdout, &toks);
        fputs(",\"diagnostics\":", stdout);
        tom_diag_print_json(stdout, &diags);
        fputs("}\n", stdout);
    } else {
        for (size_t i = 0; i < toks.count; i++) print_token_line(stdout, &toks.items[i]);
        if (strcmp(format, "test") == 0) {
            if (diags.count) {
                fputs("--- diagnostics\n", stdout);
                tom_diag_print_human(stdout, &diags);
            }
        } else {
            tom_diag_print_human(stderr, &diags);
        }
    }

    tom_token_list_free(&toks);
    tom_diag_free(&diags);
    free(src);
    return ok ? 0 : 1;
}
