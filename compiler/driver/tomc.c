/* tomc 0.1 — compilateur de référence TOM (bootstrap C11).
 * Commandes (spec/cli.toml) : check, build, run, lint, fmt, explain ;
 * test n'est pas implémenté en 0.1.
 * Codes de sortie (OD-014) : 0 succès, 1 erreurs de compilation, 2 usage ou
 * lecture, 3 échec du compilateur C. « tomc run » rend le code du programme.
 * Plateforme : POSIX (mkdtemp, mkstemp, fork/execvp, sys/wait.h) ; aucun shell. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../backend_c11/codegen.h"
#include "../diag/diag.h"
#include "../fmt/fmt.h"
#include "../lexer/lexer.h"
#include "../lint/lint.h"
#include "../parser/parser.h"
#include "../resolver/resolver.h"
#include "../typecheck/typecheck.h"
#include "../verifier/verifier.h"
#include "embedded.h"
#include "manifest.h"

#define TOMC_VERSION "0.1.0"

enum { EXIT_OK = 0, EXIT_COMPILE = 1, EXIT_USAGE = 2, EXIT_CC = 3 };

static void usage(void) {
    fputs("tomc " TOMC_VERSION " — compilateur TOM (sous-ensemble 0.1)\n\n"
          "usage :\n"
          "  tomc check <source.tom> [--format human|json] [--contracts]\n"
          "  tomc build <source.tom> [-o <exécutable>] [--emit-c <fichier.c>]\n"
          "             [--backend c11] [--target native] [--format human|json]\n"
          "             [--manifest <fichier.json>]\n"
          "  tomc run <source.tom> [-- arguments du programme...]\n"
          "  tomc lint <source.tom> [--format human|json]\n"
          "  tomc fmt [--check] <fichier.tom>...\n"
          "  tomc explain <code-de-diagnostic>\n"
          "  tomc --version\n\n"
          "Compilateur C : variable TOM_CC, sinon cc.\n",
          stderr);
}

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

typedef struct {
    unsigned char *src;
    size_t len;
    const char *path;
    TomTokenList toks;
    TomAst ast;
    TomResolution res;
    TomTypes types;
    TomVerification ver;
    TomDiagList diags;
    bool ok;
} Unit;

static void free_unit(Unit *u) {
    tom_verification_free(&u->ver);
    tom_types_free(&u->types);
    tom_resolution_free(&u->res);
    tom_ast_free(&u->ast);
    tom_token_list_free(&u->toks);
    tom_diag_free(&u->diags);
    free(u->src);
}

static void print_diags(const TomDiagList *d, bool json) {
    if (json) {
        tom_diag_print_json(stdout, d);
        fputc('\n', stdout);
    } else {
        tom_diag_print_human(stderr, d);
    }
}

/* Charge le source et enchaîne les six passes. Chaque passe ne s'exécute que
 * si les précédentes n'ont produit aucune erreur (même politique que OD-063). */
static int load(Unit *u, const char *path) {
    memset(u, 0, sizeof *u);
    u->path = path;
    u->src = read_file(path, &u->len);
    if (!u->src) {
        fprintf(stderr, "tomc: lecture impossible : %s\n", path);
        return EXIT_USAGE;
    }
    tom_diag_init(&u->diags, path);
    u->ok = tom_lex(u->src, u->len, &u->toks, &u->diags) &&
            tom_parse(&u->toks, &u->ast, &u->diags) &&
            tom_resolve(&u->ast, &u->res, &u->diags) &&
            tom_typecheck(&u->ast, &u->res, &u->types, &u->diags);
    if (u->ok) {
        u->ok = tom_verify(&u->ast, &u->res, &u->types, u->src, u->len, path, &u->ver,
                           &u->diags) != 0;
    }
    return EXIT_OK;
}

/* Lance argv[0] (recherché dans PATH) sans passer par un shell et attend
 * sa fin (AUD-BACK-003). Renvoie le statut de waitpid, ou -1. */
static int spawn_wait(char *const *argv) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(argv[0], argv);
        _exit(127);
    }
    int st;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return st;
}

/* Copie un fichier octet par octet ; renvoie false en cas d'échec. */
static bool copy_file(const char *from, const char *to) {
    FILE *in = fopen(from, "rb");
    if (!in) return false;
    FILE *out = fopen(to, "wb");
    if (!out) { fclose(in); return false; }
    char buf[8192];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    if (ferror(in)) ok = false;
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

static const char *base_name(const char *p) {
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

static void build_diag(Unit *u, const char *code, const char *msg, const char *detail) {
    TomSpan none = {0, 0, 1, 1};
    tom_diag_add(&u->diags, code, TOM_SEV_ERROR, none, detail, "%s", msg);
}

/* Écrit le C puis appelle le compilateur C. Renvoie un code de sortie. */
static int emit_and_cc(Unit *u, const char *src_path, const char *c_path, const char *exe_path,
                       bool json) {
    FILE *f = fopen(c_path, "wb");
    if (!f) {
        build_diag(u, "TOM-BUILD-001", "écriture du fichier C impossible", c_path);
        print_diags(&u->diags, json);
        return EXIT_CC;
    }
    tom_codegen_c11(f, &u->ast, &u->res, &u->types, base_name(src_path), tom_embedded_runtime,
                    u->src, u->len);
    if (fclose(f) != 0) {
        build_diag(u, "TOM-BUILD-001", "écriture du fichier C impossible", c_path);
        print_diags(&u->diags, json);
        return EXIT_CC;
    }
    if (!exe_path) return EXIT_OK;
    /* TOM_CC peut contenir des options : découpage sur les blancs, sans shell. */
    const char *cc_env = getenv("TOM_CC");
    if (!cc_env || !*cc_env) cc_env = "cc";
    char ccbuf[1024];
    snprintf(ccbuf, sizeof ccbuf, "%s", cc_env);
    char *argv[80];
    int na = 0;
    for (char *t = strtok(ccbuf, " \t"); t && na < 64; t = strtok(NULL, " \t")) argv[na++] = t;
    if (na == 0) argv[na++] = "cc";
    char *fixed[] = {"-std=c11", "-O2", "-w", "-o", (char *)exe_path, (char *)c_path, "-lm"};
    for (size_t i = 0; i < sizeof fixed / sizeof *fixed; i++) argv[na++] = fixed[i];
    argv[na] = NULL;
    int st = spawn_wait(argv);
    if (st == -1 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        char cmd[4096];
        size_t k = 0;
        cmd[0] = '\0';
        for (int i = 0; i < na && k + 2 < sizeof cmd; i++) {
            int w = snprintf(cmd + k, sizeof cmd - k, i ? " %s" : "%s", argv[i]);
            if (w < 0) break;
            k += (size_t)w;
        }
        build_diag(u, "TOM-BUILD-001", "le compilateur C a échoué", cmd);
        print_diags(&u->diags, json);
        return EXIT_CC;
    }
    return EXIT_OK;
}

static const char *proof_status_name(TomProofStatus s) {
    switch (s) {
    case TOM_PROOF_PROVED: return "PROVED";
    case TOM_PROOF_RUNTIME_CHECKED: return "RUNTIME_CHECKED";
    case TOM_PROOF_UNKNOWN: return "UNKNOWN";
    case TOM_PROOF_FAILED: return "FAILED";
    }
    return "RUNTIME_CHECKED";
}

/* Rapport des obligations (spec/contracts.toml §9, spec/cli.toml) :
 * une ligne par obligation en humain, un objet JSON normatif sinon,
 * dans les deux cas avec les mêmes champs dans le même ordre. */
static void print_report_human(const Unit *u) {
    for (size_t i = 0; i < u->ver.count; i++) {
        const TomObligation *ob = &u->ver.items[i];
        TomSpan span = ob->clause->token ? ob->clause->token->span : ob->clause->span;
        fprintf(stdout, "%.*s %s \"%s\" %s:%u:%u %s %s [%s]%s%s\n",
                (int)ob->fn->name_len, ob->fn->name, ob->is_requires ? "requires" : "ensures",
                ob->clause_text, u->path, (unsigned)span.line, (unsigned)span.column,
                proof_status_name(ob->status), ob->level, ob->rules,
                ob->reason[0] ? " " : "", ob->reason);
    }
}

static void json_string(FILE *out, const char *s) {
    fputc('"', out);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if (c == '"' || c == '\\') fprintf(out, "\\%c", c);
        else if (c == '\n') fputs("\\n", out);
        else if (c == '\r') fputs("\\r", out);
        else if (c == '\t') fputs("\\t", out);
        else if (c < 0x20) fprintf(out, "\\u%04x", c);
        else fputc(c, out);
    }
    fputc('"', out);
}

static void print_report_json(const Unit *u) {
    fputs("{\"contracts\":{\"obligations\":[", stdout);
    for (size_t i = 0; i < u->ver.count; i++) {
        const TomObligation *ob = &u->ver.items[i];
        TomSpan span = ob->clause->token ? ob->clause->token->span : ob->clause->span;
        if (i) fputc(',', stdout);
        fputs("{\"function\":", stdout);
        char fn[640];
        snprintf(fn, sizeof fn, "%.*s", (int)ob->fn->name_len, ob->fn->name);
        json_string(stdout, fn);
        fputs(",\"kind\":", stdout);
        json_string(stdout, ob->is_requires ? "requires" : "ensures");
        fputs(",\"clause\":", stdout);
        json_string(stdout, ob->clause_text);
        fprintf(stdout, ",\"position\":{\"file\":");
        json_string(stdout, u->path);
        fprintf(stdout, ",\"line\":%u,\"column\":%u}", (unsigned)span.line,
                (unsigned)span.column);
        fputs(",\"status\":", stdout);
        json_string(stdout, proof_status_name(ob->status));
        fputs(",\"level\":", stdout);
        json_string(stdout, ob->level);
        fputs(",\"rules\":[", stdout);
        if (ob->rules[0]) {
            char rules[16];
            snprintf(rules, sizeof rules, "%s", ob->rules);
            char *save = NULL;
            char *tok = strtok_r(rules, ",", &save);
            bool first = true;
            while (tok) {
                if (!first) fputc(',', stdout);
                first = false;
                json_string(stdout, tok);
                tok = strtok_r(NULL, ",", &save);
            }
        }
        fputs("],\"reason\":", stdout);
        json_string(stdout, ob->reason);
        fputc('}', stdout);
    }
    fputs("]}}\n", stdout);
}

static int cmd_check(const char *path, bool json, bool contracts) {
    Unit u;
    int rc = load(&u, path);
    if (rc) return rc;
    if (contracts) {
        /* Les diagnostics (dont TOM-VERIFY-002) vont sur stderr, en
         * humain, pour ne pas polluer le rapport sur stdout. */
        tom_diag_print_human(stderr, &u.diags);
        if (u.ok) {
            if (json) print_report_json(&u);
            else print_report_human(&u);
        }
    } else {
        print_diags(&u.diags, json);
    }
    rc = u.ok ? EXIT_OK : EXIT_COMPILE;
    free_unit(&u);
    return rc;
}

/* Ordre d'affichage des avertissements de lint : position dans le source. */
static int by_position(const void *pa, const void *pb) {
    const TomDiagnostic *a = pa, *b = pb;
    if (a->span.start != b->span.start) return a->span.start < b->span.start ? -1 : 1;
    return strcmp(a->code, b->code);
}

/* « tomc lint » : avertissements consultatifs (AUD-TOOL-002). Les erreurs de
 * compilation sont signalées comme par check (code 1) ; sinon le code est 0,
 * avec ou sans avertissement. */
static int cmd_lint(const char *path, bool json) {
    Unit u;
    int rc = load(&u, path);
    if (rc) return rc;
    if (u.ok) {
        size_t before = u.diags.count;
        tom_lint(&u.ast, &u.res, &u.diags);
        if (u.diags.count - before > 1)
            qsort(u.diags.items + before, u.diags.count - before, sizeof *u.diags.items,
                  by_position);
    }
    print_diags(&u.diags, json);
    rc = u.ok ? EXIT_OK : EXIT_COMPILE;
    free_unit(&u);
    return rc;
}

/* Ajoute s à cmd (capacité cap, longueur courante *k) ; false si s ne
 * tient pas (alors cmd est inchangé au-delà de *k). Évite snprintf ici :
 * -Wformat-truncation refuserait le format avec %s non borné. */
static bool cmd_append(char *cmd, size_t cap, size_t *k, const char *s) {
    size_t n = strlen(s);
    if (*k + n >= cap) return false;
    memcpy(cmd + *k, s, n);
    *k += n;
    cmd[*k] = '\0';
    return true;
}

/* Commande C normalisée pour le manifeste (DR-10, 0.2) : TOM_CC découpé
 * sur les blancs, puis les options fixes ; le C produit est nommé
 * « programme.c », jamais par son chemin temporaire. Le tampon (8192)
 * tient toujours le pire cas (TOM_CC ≤ 1023, exe ≤ 4095, fixes ~40). */
static void build_cc_command(char *cmd, size_t cap, const char *exe) {
    const char *cc_env = getenv("TOM_CC");
    if (!cc_env || !*cc_env) cc_env = "cc";
    char ccbuf[1024];
    snprintf(ccbuf, sizeof ccbuf, "%s", cc_env);
    size_t k = 0;
    cmd[0] = '\0';
    for (char *t = strtok(ccbuf, " \t"); t; t = strtok(NULL, " \t")) {
        if (k > 0 && !cmd_append(cmd, cap, &k, " ")) break;
        if (!cmd_append(cmd, cap, &k, t)) break;
    }
    cmd_append(cmd, cap, &k, " -std=c11 -O2 -w -o ");
    cmd_append(cmd, cap, &k, exe);
    cmd_append(cmd, cap, &k, " programme.c -lm");
}

static int cmd_build(const char *path, const char *out, const char *emit_c, const char *manifest,
                     bool json) {
    Unit u;
    int rc = load(&u, path);
    if (rc) return rc;
    if (!u.ok) {
        print_diags(&u.diags, json);
        free_unit(&u);
        return EXIT_COMPILE;
    }
    char exe[4096], cpath[4096 + 64];
    if (out) {
        snprintf(exe, sizeof exe, "%s", out);
    } else {
        snprintf(exe, sizeof exe, "%s", base_name(path));
        size_t n = strlen(exe);
        if (n > 4 && strcmp(exe + n - 4, ".tom") == 0) exe[n - 4] = '\0';
        else snprintf(exe, sizeof exe, "a.out");
    }
    /* Le C est toujours compilé sous un nom fixe dans un répertoire
     * temporaire : le binaire ne dépend pas du nom passé à --emit-c
     * (reproductibilité, AUD-BACK-004). */
    char tmpdir[4096];
    const char *tmp = getenv("TMPDIR");
    snprintf(tmpdir, sizeof tmpdir, "%s/tomc-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(tmpdir)) {
        build_diag(&u, "TOM-BUILD-001", "création d'un répertoire temporaire impossible", tmpdir);
        print_diags(&u.diags, json);
        free_unit(&u);
        return EXIT_CC;
    }
    if ((size_t)snprintf(cpath, sizeof cpath, "%s/programme.c", tmpdir) >= sizeof cpath) {
        rmdir(tmpdir);
        build_diag(&u, "TOM-BUILD-001", "chemin temporaire trop long", tmpdir);
        print_diags(&u.diags, json);
        free_unit(&u);
        return EXIT_CC;
    }
    rc = emit_and_cc(&u, path, cpath, exe, json);
    if (emit_c && (rc == EXIT_OK || rc == EXIT_CC) && !copy_file(cpath, emit_c)) {
        build_diag(&u, "TOM-BUILD-001", "écriture du fichier C impossible", emit_c);
        print_diags(&u.diags, json);
        rc = EXIT_CC;
    }
    /* Manifeste (DR-10) : seulement après un build réussi ; le C produit
     * est lu avant sa suppression, le binaire après le succès du
     * compilateur C. En cas d'échec, aucun manifeste n'est créé et un
     * manifeste préexistant n'est pas supprimé. */
    if (manifest && rc == EXIT_OK) {
        size_t clen = 0, elen = 0;
        unsigned char *c_src = read_file(cpath, &clen);
        unsigned char *exe_bin = read_file(exe, &elen);
        if (!c_src || !exe_bin) {
            build_diag(&u, "TOM-BUILD-001", "lecture du C produit ou du binaire impossible",
                       manifest);
            print_diags(&u.diags, json);
            rc = EXIT_CC;
        } else {
            char cmd[8192];
            build_cc_command(cmd, sizeof cmd, exe);
            if (tom_write_manifest(manifest, TOMC_VERSION, "native", cmd, base_name(path),
                                   u.src, u.len, c_src, clen, exe_bin, elen) != 0) {
                build_diag(&u, "TOM-BUILD-001", "écriture du manifeste impossible", manifest);
                print_diags(&u.diags, json);
                rc = EXIT_CC;
            }
        }
        free(c_src);
        free(exe_bin);
    }
    remove(cpath);
    rmdir(tmpdir);
    if (rc == EXIT_OK) print_diags(&u.diags, json); /* avertissements éventuels */
    free_unit(&u);
    return rc;
}

static int cmd_run(const char *path, int nargs, char **args) {
    const char *tmp = getenv("TMPDIR");
    char exe[4096];
    snprintf(exe, sizeof exe, "%s/tomc-run-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    int fd = mkstemp(exe);
    if (fd < 0) {
        fprintf(stderr, "tomc: création d'un fichier temporaire impossible\n");
        return EXIT_USAGE;
    }
    close(fd);
    int rc = cmd_build(path, exe, NULL, NULL, false);
    if (rc != EXIT_OK) {
        remove(exe);
        return rc;
    }
    /* Exécution directe, sans shell : exécutable puis arguments. */
    char **pargv = malloc(((size_t)nargs + 2) * sizeof *pargv);
    if (!pargv) { remove(exe); return EXIT_USAGE; }
    pargv[0] = exe;
    for (int i = 0; i < nargs; i++) pargv[i + 1] = args[i];
    pargv[nargs + 1] = NULL;
    int st = spawn_wait(pargv);
    free(pargv);
    remove(exe);
    if (st == -1) return EXIT_USAGE;
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    if (WIFSIGNALED(st)) {
        fprintf(stderr, "tomc: programme interrompu par le signal %d\n", WTERMSIG(st));
        return 128 + WTERMSIG(st);
    }
    return EXIT_USAGE;
}

/* « tomc fmt » (DR-10, 0.2) : reformate chaque fichier sur place, sauf
 * avec --check (aucune réécriture, code 1 si un fichier changerait).
 * Un fichier non analysable affiche ses diagnostics et vaut 1 ; un
 * fichier illisible ou non inscriptible vaut 2 ; chaque fichier est
 * traité indépendamment (le premier code d'erreur rencontré est rendu). */
static int cmd_fmt(int argc, char **argv) {
    bool check = false;
    int nfiles = 0;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--check")) check = true;
        else if (a[0] == '-') {
            fprintf(stderr, "tomc: option inconnue : %s\n", a);
            usage();
            return EXIT_USAGE;
        } else nfiles++;
    }
    if (nfiles == 0) {
        usage();
        return EXIT_USAGE;
    }
    int rc = EXIT_OK;
    for (int i = 2; i < argc; i++) {
        const char *path = argv[i];
        if (!strcmp(path, "--check")) continue;
        size_t len = 0;
        unsigned char *src = read_file(path, &len);
        if (!src) {
            fprintf(stderr, "tomc: lecture impossible : %s\n", path);
            if (rc == EXIT_OK) rc = EXIT_USAGE;
            continue;
        }
        TomDiagList diags;
        tom_diag_init(&diags, path);
        char *formatted = NULL;
        bool ok = tom_fmt(src, len, &formatted, &diags);
        if (!ok) {
            print_diags(&diags, false);
            tom_diag_free(&diags);
            free(src);
            if (rc == EXIT_OK) rc = EXIT_COMPILE;
            continue;
        }
        tom_diag_free(&diags);
        size_t flen = strlen(formatted);
        if (check) {
            if (flen != len || (len > 0 && memcmp(src, formatted, len) != 0)) {
                fprintf(stderr, "tomc: %s : le formatage modifierait le fichier\n", path);
                if (rc == EXIT_OK) rc = EXIT_COMPILE;
            }
        } else {
            FILE *f = fopen(path, "wb");
            bool wok = false;
            if (f) {
                wok = fwrite(formatted, 1, flen, f) == flen;
                if (fclose(f) != 0) wok = false;
            }
            if (!wok) {
                fprintf(stderr, "tomc: écriture impossible : %s\n", path);
                if (rc == EXIT_OK) rc = EXIT_USAGE;
            }
        }
        free(formatted);
        free(src);
    }
    return rc;
}

/* Lit le registre intégré (spec/diagnostics.toml) : bloc du code demandé. */
static int cmd_explain(const char *code) {
    const char *reg = tom_embedded_diagnostics;
    char key[128];
    snprintf(key, sizeof key, "code = \"%s\"", code);
    const char *p = strstr(reg, key);
    if (!p) {
        fprintf(stderr, "tomc: code de diagnostic inconnu : %s\n", code);
        return EXIT_USAGE;
    }
    printf("%s\n", code);
    const char *end = strstr(p, "[[diagnostic]]");
    const char *sec = strstr(p, "\n# ---");
    if (!end || (sec && sec < end)) end = sec;
    if (!end) end = reg + strlen(reg);
    const char *line_start = strchr(p, '\n');
    while (line_start && line_start < end) {
        line_start++;
        const char *nl = strchr(line_start, '\n');
        if (!nl || nl > end) nl = end;
        const char *eq = strstr(line_start, " = ");
        if (eq && eq < nl) {
            const char *v = eq + 3;
            int vl = (int)(nl - v);
            if (vl >= 2 && v[0] == '"') { v++; vl -= 2; }
            const char *k = line_start;
            int kl = (int)(eq - line_start);
            const char *label = kl == 8 && !strncmp(k, "severity", 8) ? "sévérité"
                                : kl == 7 && !strncmp(k, "summary", 7) ? "description"
                                : kl == 4 && !strncmp(k, "help", 4)    ? "aide"
                                : kl == 6 && !strncmp(k, "status", 6)  ? "statut"
                                : kl == 7 && !strncmp(k, "aliases", 7) ? "alias" : NULL;
            if (label) {
                const char *tr = NULL;
                if (vl == 5 && !strncmp(v, "error", 5)) tr = "erreur";
                else if (vl == 7 && !strncmp(v, "warning", 7)) tr = "avertissement";
                else if (vl == 10 && !strncmp(v, "registered", 10)) tr = "enregistré";
                else if (vl == 8 && !strncmp(v, "proposed", 8)) tr = "proposé";
                else if (vl == 16 && !strncmp(v, "initial-registry", 16)) tr = "enregistré";
                if (tr) printf("  %s : %s\n", label, tr);
                else printf("  %s : %.*s\n", label, vl, v);
            }
        }
        line_start = nl < end ? nl : NULL;
    }
    return EXIT_OK;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        usage();
        return EXIT_USAGE;
    }
    const char *cmd = argv[1];
    if (!strcmp(cmd, "--version")) {
        puts("tomc " TOMC_VERSION " (TOM sous-ensemble 0.1, backend C11)");
        return EXIT_OK;
    }
    if (!strcmp(cmd, "--help") || !strcmp(cmd, "help")) {
        usage();
        return EXIT_OK;
    }
    if (!strcmp(cmd, "test")) {
        fprintf(stderr, "tomc: « %s » n'est pas implémenté en 0.1 (spec/cli.toml)\n", cmd);
        return EXIT_USAGE;
    }
    if (!strcmp(cmd, "fmt")) return cmd_fmt(argc, argv);
    if (!strcmp(cmd, "explain")) {
        if (argc != 3) { usage(); return EXIT_USAGE; }
        return cmd_explain(argv[2]);
    }
    if (strcmp(cmd, "check") && strcmp(cmd, "build") && strcmp(cmd, "run") && strcmp(cmd, "lint")) {
        fprintf(stderr, "tomc: commande inconnue : %s\n", cmd);
        usage();
        return EXIT_USAGE;
    }
    const char *path = NULL, *out = NULL, *emit_c = NULL, *manifest = NULL;
    bool json = false, contracts = false;
    int prog_argc = 0;
    char **prog_argv = NULL;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--")) {
            if (strcmp(cmd, "run")) { usage(); return EXIT_USAGE; }
            prog_argc = argc - i - 1;
            prog_argv = argv + i + 1;
            break;
        }
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "-o") && v) { out = v; i++; }
        else if (!strcmp(a, "--emit-c") && v) { emit_c = v; i++; }
        else if (!strcmp(a, "--manifest") && v && !strcmp(cmd, "build")) { manifest = v; i++; }
        else if (!strcmp(a, "--contracts")) {
            /* --contracts n'est admis que pour check (spec/cli.toml) ;
             * sur une autre commande, c'est une erreur d'usage (code 2). */
            if (strcmp(cmd, "check")) {
                usage();
                return EXIT_USAGE;
            }
            contracts = true;
        } else if (!strcmp(a, "--format") && v) {
            if (!strcmp(v, "json")) json = true;
            else if (strcmp(v, "human")) { usage(); return EXIT_USAGE; }
            i++;
        } else if (!strcmp(a, "--backend") && v) {
            if (!strcmp(v, "llvm")) {
                fputs("tomc: erreur[TOM-BUILD-002]: backend LLVM non disponible en 0.1\n", stderr);
                return EXIT_USAGE;
            }
            if (strcmp(v, "c11")) { usage(); return EXIT_USAGE; }
            i++;
        } else if (!strcmp(a, "--target") && v) {
            if (strcmp(v, "native")) { usage(); return EXIT_USAGE; }
            i++;
        } else if (a[0] == '-') {
            fprintf(stderr, "tomc: option inconnue : %s\n", a);
            return EXIT_USAGE;
        } else if (!path) {
            path = a;
        } else {
            usage();
            return EXIT_USAGE;
        }
    }
    if (!path) { usage(); return EXIT_USAGE; }
    if (!strcmp(cmd, "check")) return cmd_check(path, json, contracts);
    if (!strcmp(cmd, "lint")) return cmd_lint(path, json);
    if (!strcmp(cmd, "build")) return cmd_build(path, out, emit_c, manifest, json);
    return cmd_run(path, prog_argc, prog_argv);
}
