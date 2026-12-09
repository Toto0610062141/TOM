/* tomparse — outil de développement : lexer puis parser, affiche l'AST
 * (S-expression) et les diagnostics. Ce n'est pas une commande de tomc.
 *
 * Usage : tomparse [--format human|json|test] <fichier.tom>
 *   human (défaut) : AST sur stdout, diagnostics sur stderr
 *   json           : {"ok":bool,"diagnostics":[...]} sur stdout
 *   test           : AST puis diagnostics sur stdout (snapshots)
 * Politique : le parser n'est lancé que si le lexer n'a émis aucune
 * erreur, pour éviter les erreurs en cascade (OD-063).
 * Codes de sortie : 0 sans erreur, 1 erreurs, 2 usage ou lecture. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../compiler/diag/diag.h"
#include "../compiler/lexer/lexer.h"
#include "../compiler/parser/parser.h"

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

int main(int argc, char **argv) {
    const char *format = "human";
    const char *path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--format") == 0 && i + 1 < argc) format = argv[++i];
        else path = argv[i];
    }
    if (!path || (strcmp(format, "human") && strcmp(format, "json") && strcmp(format, "test"))) {
        fputs("usage : tomparse [--format human|json|test] <fichier.tom>\n", stderr);
        return 2;
    }
    size_t len = 0;
    unsigned char *src = read_file(path, &len);
    if (!src) {
        fprintf(stderr, "tomparse: lecture impossible : %s\n", path);
        return 2;
    }
    TomDiagList diags;
    tom_diag_init(&diags, path);
    TomTokenList toks = {0};
    TomAst ast;
    memset(&ast, 0, sizeof ast);
    bool ok = tom_lex(src, len, &toks, &diags);
    bool parsed = false;
    if (ok) {
        ok = tom_parse(&toks, &ast, &diags);
        parsed = true;
    }

    if (strcmp(format, "json") == 0) {
        printf("{\"ok\":%s,\"parsed\":%s,\"nodes\":%zu,\"diagnostics\":", ok ? "true" : "false",
               parsed ? "true" : "false", ast.count);
        tom_diag_print_json(stdout, &diags);
        fputs("}\n", stdout);
    } else {
        if (parsed) tom_ast_dump(stdout, ast.root); /* partiel en cas d'erreur */
        if (strcmp(format, "test") == 0) {
            if (diags.count) {
                fputs("--- diagnostics\n", stdout);
                tom_diag_print_human(stdout, &diags);
            }
        } else {
            tom_diag_print_human(stderr, &diags);
        }
    }
    tom_ast_free(&ast);
    tom_token_list_free(&toks);
    tom_diag_free(&diags);
    free(src);
    return ok ? 0 : 1;
}
