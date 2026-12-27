/* tomc 0.5 — compilateur de référence TOM (bootstrap C11).
 * Commandes (spec/cli.toml) : check, build, run, lint, fmt, explain, test.
 * Codes de sortie (OD-014) : 0 succès, 1 erreurs de compilation, 2 usage ou
 * lecture, 3 échec du compilateur C. « tomc run » rend le code du programme.
 * Plateforme : POSIX (mkdtemp, mkstemp, fork/execvp, sys/wait.h) ; aucun shell. */
/* Sous macOS, le mode POSIX strict masque mkdtemp sans cette macro. */
#if defined(__APPLE__) && defined(__MACH__)
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifndef _WIN32
#include <sys/wait.h>
#endif
#include <unistd.h>

#include "../backend_c11/codegen.h"
#include "../backend_llvm/llvmgen.h"
#include "../backend_native/nativegen.h"
#if defined(__APPLE__) && defined(__MACH__) && \
    (defined(__aarch64__) || defined(__arm64__))
#include "../backend_native/nativegen_arm64.h"
#define TOM_NATMAC_ARM64 1
#endif
#include "../diag/diag.h"
#include "../fmt/fmt.h"
#include "../ir/ir.h"
#include "../lexer/lexer.h"
#include "../lint/lint.h"
#include "../parser/parser.h"
#include "../resolver/resolver.h"
#include "../typecheck/typecheck.h"
#include "../verifier/verifier.h"
#include "embedded.h"
#include "manifest.h"
#include "program.h"

#define TOMC_VERSION "2.0.0"

enum { EXIT_OK = 0, EXIT_COMPILE = 1, EXIT_USAGE = 2, EXIT_CC = 3 };

/* ---- Portage Windows du pilote (construction mingw-w64) ----
 * Le pilote est POSIX par conception (en-tête du fichier). Ce bloc ne
 * change aucune sémantique du compilateur ; il remplace, sous _WIN32
 * seulement : le lancement de processus (fork/execvp/waitpid ->
 * _spawnvp, statut recodé au format waitpid), les noms temporaires
 * uniques (mkdtemp/mkstemp), le répertoire temporaire par défaut
 * (TEMP au lieu de /tmp) et la recherche du séparateur de chemin
 * ('\\' accepté en plus de '/'). */
static const char *tom_last_sep(const char *p) {
    const char *s = strrchr(p, '/');
#ifdef _WIN32
    const char *b = strrchr(p, '\\');
    if (b && (!s || b > s)) s = b;
#endif
    return s;
}

static const char *tom_tmp_base(void) {
    const char *t = getenv("TMPDIR");
    if (t && *t) return t;
#ifdef _WIN32
    t = getenv("TEMP");
    if (t && *t) return t;
    t = getenv("TMP");
    if (t && *t) return t;
    return ".";
#else
    return "/tmp";
#endif
}

#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <time.h>
#define WIFEXITED(st) (((st) & 0x7f) == 0)
#define WEXITSTATUS(st) (((st) >> 8) & 0xff)
#define WIFSIGNALED(st) (0)
#define WTERMSIG(st) (0)
static unsigned tom_tmp_seed = 0;
static void tom_tmp_fill(char *p) { /* p : les 6 derniers caractères */
    static const char cs[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    unsigned x = (unsigned)time(NULL) * 2654435761u + (++tom_tmp_seed) * 97u +
                 (unsigned)(uintptr_t)p;
    for (int i = 0; i < 6; i++) { p[i] = cs[x % 36]; x = x / 36 + 11; }
}
static char *tom_mkdtemp(char *tmpl) {
    size_t n = strlen(tmpl);
    if (n < 6) return NULL;
    for (int i = 0; i < 100; i++) {
        tom_tmp_fill(tmpl + n - 6);
        if (_mkdir(tmpl) == 0) return tmpl;
        if (errno != EEXIST) return NULL;
    }
    return NULL;
}
#define mkdtemp tom_mkdtemp
static int tom_mkstemp(char *tmpl) {
    size_t n = strlen(tmpl);
    if (n < 6 || n + 5 >= 4200) return -1;
    for (int i = 0; i < 100; i++) {
        char path[4200];
        tom_tmp_fill(tmpl + n - 6);
        /* Un exécutable Windows doit porter « .exe » pour être lancé. */
        snprintf(path, sizeof path, "%s.exe", tmpl);
        int fd = _open(path, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY,
                       _S_IREAD | _S_IWRITE);
        if (fd >= 0) { strcpy(tmpl, path); return fd; }
        if (errno != EEXIST) return -1;
    }
    return -1;
}
#define mkstemp tom_mkstemp
#endif

static void usage(void) {
    fputs("tomc " TOMC_VERSION " — compilateur TOM\n\n"
          "usage :\n"
          "  tomc check <source.tom> [--format human|json] [--contracts]\n"
          "             [--zeta-graph dot|json]\n"
          "  tomc build <source.tom> [-o <exécutable>] [--emit-c <fichier.c>]\n"
          "             [--emit-llvm <fichier.ll>] [--emit-asm <fichier.s>]\n"
          "             [--backend c11|llvm|native] [--target native]\n"
          "             [--format human|json] [--manifest <fichier.json>]\n"
          "             [--link <fichier>]... [--header <fichier.h>] [--shared]\n"
          "             [--zeta-trace] [--zeta-graph dot|json] [--no-pgo] [--no-opt]\n"
          "  tomc run <source.tom> [--backend c11|llvm|native] [--link <fichier>]...\n"
          "             [--zeta-trace] [--no-pgo] [--no-opt] [-- arguments du programme...]\n"
          "  tomc lint <source.tom> [--format human|json]\n"
          "  tomc ir <source.tom> [--no-pgo] [--no-opt]\n"
          "  tomc test [racine-du-projet]\n"
          "  tomc fmt [--check] <fichier.tom>...\n"
          "  tomc explain <code-de-diagnostic>\n"
          "  tomc --version\n"
          "  tomc --help\n\n"
          "--link est répétable (build et run) ; --emit-c exige le backend\n"
          "c11, --emit-llvm le backend llvm et --emit-asm le backend\n"
          "natif (2.0 : assembleur x86-64 ou arm64 émis depuis la TOM-IR,\n"
          "assemblé et lié par les outils système ; macOS arm64 : socle J3 Int).\n"
          "--no-pgo (build, run, ir) désactive le Proof-Guided Optimization\n"
          "(1.2, OD-096) : émission intégralement vérifiée, comme en 1.1.2.\n"
          "--no-opt (build, run, ir) désactive la couche TOM Optimizer\n"
          "(1.5, OD-099) : IR strictement identique à celle de la 1.4.0.\n"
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

/* 0.5 : chargement d'un programme (un fichier = un module, imports
 * suivis par le pilote). Si path désigne un répertoire, le fichier
 * d'entrée est celui du champ entry de son tom.toml. Si path est un
 * fichier et qu'un tom.toml existe dans son répertoire, il est validé
 * (TOM-BUILD-003 s'il est mal formé). Renvoie un code de sortie. */
static int load_prog(TomProgramLoad *pl, const char *path, bool *compiled, bool no_main) {
    char root[PATH_MAX];
    char entry_path[PATH_MAX];
    struct stat st;
    TomDiagList diags;
    tom_diag_init(&diags, "tom.toml");
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
        char entry[256];
        if (tom_read_manifest(path, entry, sizeof entry, &diags) != 0) {
            tom_diag_print_human(stderr, &diags);
            tom_diag_free(&diags);
            return EXIT_USAGE;
        }
        snprintf(root, sizeof root, "%s", path);
        snprintf(entry_path, sizeof entry_path, "%s/%s", path, entry);
    } else {
        const char *slash = tom_last_sep(path);
        if (slash) {
            size_t n = (size_t)(slash - path);
            if (n == 0) n = 1;
            if (n >= sizeof root) n = sizeof root - 1;
            memcpy(root, path, n);
            root[n] = '\0';
        } else {
            snprintf(root, sizeof root, ".");
        }
        char entry[256];
        if (tom_read_manifest(root, entry, sizeof entry, &diags) != 0) {
            tom_diag_print_human(stderr, &diags);
            tom_diag_free(&diags);
            return EXIT_USAGE;
        }
        snprintf(entry_path, sizeof entry_path, "%s", path);
    }
    tom_diag_free(&diags);
    if (!tom_program_load(pl, entry_path, root)) return EXIT_USAGE;
    /* 1.3 niveau C (FFI-G-12) : en mode --shared, « main » n'est ni
     * exigé ni exporté — l'exigence est levée avant compilation. */
    if (no_main) pl->prog.require_main = false;
    *compiled = tom_program_compile(pl);
    return EXIT_OK;
}

static void print_diags(const TomProgramLoad *pl, bool json) {
    tom_program_print_diags(pl, json);
}

/* Lance argv[0] (recherché dans PATH) sans passer par un shell et attend
 * sa fin (AUD-BACK-003). Renvoie le statut de waitpid, ou -1. */
static int spawn_wait(char *const *argv) {
#ifdef _WIN32
    fflush(stdout);
    fflush(stderr);
    intptr_t rc = _spawnvp(_P_WAIT, argv[0], (const char *const *)argv);
    if (rc < 0) return -1;
    return (int)(rc << 8); /* recodé au format des statuts waitpid */
#else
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
#endif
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

#if defined(__APPLE__) && defined(__MACH__)
/* Copie un Mach-O en conservant son droit d'exécution. */
static bool copy_executable(const char *from, const char *to) {
    struct stat st;
    if (stat(from, &st) != 0 || !copy_file(from, to)) return false;
    return chmod(to, (mode_t)(st.st_mode & 0777)) == 0;
}
#endif

static const char *base_name(const char *p) {
    const char *s = tom_last_sep(p);
    return s ? s + 1 : p;
}

static void build_diag(TomDiagList *diags, const char *code, const char *msg,
                       const char *detail) {
    TomSpan none = {0, 0, 1, 1};
    tom_diag_add(diags, code, TOM_SEV_ERROR, none, detail, "%s", msg);
}

/* Écrit le C du programme puis appelle le compilateur C. */
static int emit_and_cc(TomProgramLoad *pl, const char *c_path, const char *exe_path, bool json,
                       const char **links, int nlinks, bool zeta_trace, bool pgo, bool shared) {
    TomDiagList *diags = &pl->prog.entry->diags;
    FILE *f = fopen(c_path, "wb");
    if (!f) {
        build_diag(diags, "TOM-BUILD-001", "écriture du fichier C impossible", c_path);
        print_diags(pl, json);
        return EXIT_CC;
    }
    tom_codegen_program(f, &pl->prog, tom_embedded_runtime, zeta_trace, pgo, shared);
    if (fclose(f) != 0) {
        build_diag(diags, "TOM-BUILD-001", "écriture du fichier C impossible", c_path);
        print_diags(pl, json);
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
    char *fixed[] = {"-std=c11", "-O2", "-w", "-o", (char *)exe_path, (char *)c_path};
    /* 1.3 niveau C (FFI-G-11) : --shared — objet partagé, code
     * produit compilé en position indépendante (-fPIC). */
    if (shared) {
        argv[na++] = "-shared";
        argv[na++] = "-fPIC";
    }
    for (size_t i = 0; i < sizeof fixed / sizeof *fixed; i++) argv[na++] = fixed[i];
    for (int i = 0; i < nlinks && na < 76; i++) argv[na++] = (char *)links[i];
    argv[na++] = "-lm";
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
        build_diag(diags, "TOM-BUILD-001", "le compilateur C a échoué", cmd);
        print_diags(pl, json);
        return EXIT_CC;
    }
    return EXIT_OK;
}


static bool cmd_append(char *cmd, size_t cap, size_t *k, const char *s);

/* ---- Backend LLVM (0.6, OD-078) ----
 * Chaîne : IR TOM -> .ll (backend_llvm/llvmgen.c) ; runtime C compilé
 * en bitcode par clang-18 (parade vérifiée : -Dstatic= -Dinline= pour
 * que les fonctions du runtime, statiques dans l'en-tête, deviennent
 * des symboles externes liables par llvm-link-18) ; assemblage du .ll
 * en bitcode ; llvm-link-18 ; clang-18 -O2 + -lm (+ fichiers --link).
 * Tout échec ou absence d'outil est TOM-BUILD-004, code de sortie 3. */
static int llvm_step(TomProgramLoad *pl, char *const *argv, bool json) {
    int st = spawn_wait(argv);
    if (st == -1 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        char cmd[4096];
        size_t k = 0;
        cmd[0] = '\0';
        for (int i = 0; argv[i] && k + 2 < sizeof cmd; i++) {
            int w = snprintf(cmd + k, sizeof cmd - k, i ? " %s" : "%s", argv[i]);
            if (w < 0) break;
            k += (size_t)w;
        }
        build_diag(&pl->prog.entry->diags, "TOM-BUILD-004", "l'outillage LLVM a échoué", cmd);
        print_diags(pl, json);
        return EXIT_CC;
    }
    return EXIT_OK;
}

typedef struct {
    const char *clang;
    const char *link;
    char clang_path[PATH_MAX];
    char link_path[PATH_MAX];
} TomLlvmTools;

#if defined(__APPLE__) && defined(__MACH__)
static bool llvm_executable_in_path(const char *name, char *out, size_t cap) {
    const char *path = getenv("PATH");
    if (!path) return false;
    const char *p = path;
    for (;;) {
        const char *colon = strchr(p, ':');
        size_t n = colon ? (size_t)(colon - p) : strlen(p);
        int w;
        if (n == 0) w = snprintf(out, cap, "./%s", name);
        else {
            if (n > (size_t)INT_MAX) return false;
            w = snprintf(out, cap, "%.*s/%s", (int)n, p, name);
        }
        if (w > 0 && (size_t)w < cap && access(out, X_OK) == 0) return true;
        if (!colon) return false;
        p = colon + 1;
    }
}

static bool llvm_executable_at_homebrew(const char *name, const char *alternate,
                                        char *out, size_t cap) {
    static const char *prefixes[] = {
        "/opt/homebrew/opt/llvm@18/bin", "/usr/local/opt/llvm@18/bin"
    };
    for (size_t i = 0; i < sizeof prefixes / sizeof *prefixes; i++) {
        const char *names[] = {name, alternate};
        for (size_t j = 0; j < 2; j++) {
            if (!names[j]) continue;
            int w = snprintf(out, cap, "%s/%s", prefixes[i], names[j]);
            if (w > 0 && (size_t)w < cap && access(out, X_OK) == 0) return true;
        }
    }
    return false;
}
#endif

static void llvm_tools_init(TomLlvmTools *tools) {
    tools->clang = "clang-18";
    tools->link = "llvm-link-18";
#if defined(__APPLE__) && defined(__MACH__)
    if (llvm_executable_in_path("clang-18", tools->clang_path, sizeof tools->clang_path) ||
        llvm_executable_at_homebrew("clang-18", NULL, tools->clang_path,
                                    sizeof tools->clang_path))
        tools->clang = tools->clang_path;
    if (llvm_executable_in_path("llvm-link-18", tools->link_path, sizeof tools->link_path) ||
        llvm_executable_at_homebrew("llvm-link-18", "llvm-link", tools->link_path,
                                    sizeof tools->link_path))
        tools->link = tools->link_path;
#endif
}

static int emit_and_llvm(TomProgramLoad *pl, const char *tmpdir, const char *exe_path,
                         const char **links, int nlinks, bool json, bool pgo, bool opt, bool shared) {
    TomDiagList *diags = &pl->prog.entry->diags;
    char llpath[8192], rtbc[8192], prbc[8192], lkbc[8192], rtc[8192], rth[8192];
    snprintf(llpath, sizeof llpath, "%s/programme.ll", tmpdir);
    snprintf(rtbc, sizeof rtbc, "%s/runtime.bc", tmpdir);
    snprintf(prbc, sizeof prbc, "%s/programme.bc", tmpdir);
    snprintf(lkbc, sizeof lkbc, "%s/programme-lie.bc", tmpdir);
    snprintf(rtc, sizeof rtc, "%s/runtime.c", tmpdir);
    snprintf(rth, sizeof rth, "%s/tom_runtime.h", tmpdir);
    /* 1. LLVM IR depuis la TOM-IR (consommation du format, spec/ir.md). */
    TomIrModule *irm = tom_ir_build(&pl->prog, base_name(pl->prog.entry->path), pgo, opt);
    FILE *f = fopen(llpath, "wb");
    if (!f || !irm) {
        if (f) fclose(f);
        if (irm) tom_ir_free(irm);
        build_diag(diags, "TOM-BUILD-004", "écriture du fichier LLVM IR impossible", llpath);
        print_diags(pl, json);
        return EXIT_CC;
    }
    const TomNode *main_fn = pl->prog.entry->res.main_fn;
    int mline = main_fn ? (int)main_fn->span.line : 1;
    int mcol = main_fn ? (int)main_fn->span.column : 1;
    bool gen_ok = tom_llvmgen(f, irm, pl->prog.entry->path, mline, mcol, shared);
    tom_ir_free(irm);
    if (fclose(f) != 0) gen_ok = false;
    if (!gen_ok) {
        build_diag(diags, "TOM-BUILD-004",
                   "génération du LLVM IR impossible (forme hors du périmètre OD-078)", llpath);
        print_diags(pl, json);
        return EXIT_CC;
    }
    /* 2. Runtime : en-tête embarqué + fichier d'inclusion. */
    FILE *h = fopen(rth, "wb");
    if (!h) {
        build_diag(diags, "TOM-BUILD-004", "écriture du runtime impossible", rth);
        print_diags(pl, json);
        return EXIT_CC;
    }
    bool hok = fwrite(tom_embedded_runtime, 1, strlen(tom_embedded_runtime), h) ==
               strlen(tom_embedded_runtime);
    if (fclose(h) != 0) hok = false;
    FILE *c = fopen(rtc, "wb");
    if (!c || !hok) {
        if (c) fclose(c);
        build_diag(diags, "TOM-BUILD-004", "écriture du runtime impossible", rtc);
        print_diags(pl, json);
        return EXIT_CC;
    }
    fputs("#include \"tom_runtime.h\"\n", c);
    if (fclose(c) != 0) {
        build_diag(diags, "TOM-BUILD-004", "écriture du runtime impossible", rtc);
        print_diags(pl, json);
        return EXIT_CC;
    }
    /* 3. Chaîne d'outils. */
    {
        /* 1.2 (audit, point 6b) : runtime compilé en -O2 (et non plus
         * -O0) : -O0 marquait chaque aide « optnone », ce qui
         * interdisait leur inlining même après llvm-link, d'où l'écart
         * ×4–×7 du backend LLVM sur les boucles chaudes. -Dstatic= et
         * -Dinline= sont conservés (symboles externes liables). */
        /* 1.3 niveau C (FFI-G-11) : en mode --shared, le bitcode du
         * runtime et du programme est produit en position
         * indépendante (-fPIC), faute de quoi l'assemblage final en
         * objet partagé échoue sur les relocations. */
        TomLlvmTools tools;
        llvm_tools_init(&tools);
        const char *link_exe = exe_path;
#if defined(__APPLE__) && defined(__MACH__)
        /* ld64 utilise le nom de sortie dans l'UUID et la signature ad hoc.
         * Une bibliothèque partagée garde son chemin final comme install name. */
        char fixed_exe[8192];
        if (!shared) {
            if ((size_t)snprintf(fixed_exe, sizeof fixed_exe, "%s/programme", tmpdir) >=
                sizeof fixed_exe) {
                build_diag(diags, "TOM-BUILD-004", "chemin temporaire trop long", tmpdir);
                print_diags(pl, json);
                return EXIT_CC;
            }
            link_exe = fixed_exe;
        }
#endif
        char *a1[16];
        int n1 = 0;
        a1[n1++] = (char *)tools.clang;
        a1[n1++] = "-O2";
        if (shared) a1[n1++] = "-fPIC";
        a1[n1++] = "-emit-llvm";
        a1[n1++] = "-c";
        a1[n1++] = "-Dstatic=";
        a1[n1++] = "-Dinline=";
        a1[n1++] = "-w";
        a1[n1++] = rtc;
        a1[n1++] = "-o";
        a1[n1++] = rtbc;
        a1[n1] = NULL;
        if (llvm_step(pl, a1, json) != EXIT_OK) return EXIT_CC;
        char *a2[12];
        int n2 = 0;
        a2[n2++] = (char *)tools.clang;
#if defined(__APPLE__) && defined(__MACH__)
        a2[n2++] = "-Wno-override-module";
#endif
        if (shared) a2[n2++] = "-fPIC";
        a2[n2++] = "-emit-llvm";
        a2[n2++] = "-c";
        a2[n2++] = llpath;
        a2[n2++] = "-o";
        a2[n2++] = prbc;
        a2[n2] = NULL;
        if (llvm_step(pl, a2, json) != EXIT_OK) return EXIT_CC;
        char *a3[] = {(char *)tools.link, rtbc, prbc, "-o", lkbc, NULL};
        if (llvm_step(pl, a3, json) != EXIT_OK) return EXIT_CC;
        char *a4[48];
        int na = 0;
        a4[na++] = (char *)tools.clang;
#if defined(__APPLE__) && defined(__MACH__)
        a4[na++] = "-Wno-override-module";
#endif
        a4[na++] = "-O2";
        /* 1.3 niveau C (FFI-G-11) : --shared — le bitcode lié (produit
         * en -fPIC ci-dessus) est assemblé en objet partagé par
         * « clang-18 -shared », même maillon final que l'exécutable. */
        if (shared) a4[na++] = "-shared";
        a4[na++] = "-o";
        a4[na++] = (char *)link_exe;
        a4[na++] = lkbc;
        a4[na++] = "-lm";
        for (int i = 0; i < nlinks && na < 46; i++) a4[na++] = (char *)links[i];
        a4[na] = NULL;
        if (llvm_step(pl, a4, json) != EXIT_OK) return EXIT_CC;
#if defined(__APPLE__) && defined(__MACH__)
        if (!shared) {
            if (!copy_executable(link_exe, exe_path)) {
                build_diag(diags, "TOM-BUILD-004", "écriture de l'exécutable impossible", exe_path);
                print_diags(pl, json);
                remove(link_exe);
                remove(exe_path);
                return EXIT_CC;
            }
            remove(link_exe);
        }
#endif
    }
    return EXIT_OK;
}

/* Commande LLVM normalisée pour le manifeste (aucun chemin
 * temporaire ; fichiers fixes « programme.ll », « runtime.c »…). */
static void build_llvm_command(char *cmd, size_t cap, const char *exe, const char **links,
                               int nlinks) {
    size_t k = 0;
    cmd[0] = '\0';
    cmd_append(cmd, cap, &k,
               "clang-18 -O2 -emit-llvm -c -Dstatic= -Dinline= -w runtime.c -o runtime.bc ; "
               "clang-18 -emit-llvm -c programme.ll -o programme.bc ; "
               "llvm-link-18 runtime.bc programme.bc -o programme-lie.bc ; "
               "clang-18 -O2 -o ");
    cmd_append(cmd, cap, &k, exe);
    cmd_append(cmd, cap, &k, " programme-lie.bc -lm");
    for (int i = 0; i < nlinks; i++) {
        cmd_append(cmd, cap, &k, " ");
        cmd_append(cmd, cap, &k, links[i]);
    }
}

/* ---- Backend natif x86-64 (TOM 2.0, étape 1) ----
 * Chaîne : IR TOM -> .s (backend_native/nativegen.c, après la couche
 * d'optimisation existante) ; runtime C compilé en objet par le
 * compilateur C système avec la même parade que le backend LLVM
 * (-Dstatic= -Dinline= : symboles externes liables) ; assemblage et
 * édition de liens par les outils système (cc pilote as/ld).
 * Tout échec ou refus de forme est TOM-BUILD-006, code de sortie 3. */
static int native_step(TomProgramLoad *pl, char *const *argv, bool json) {
    int st = spawn_wait(argv);
    if (st == -1 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        char cmd[4096];
        size_t k = 0;
        cmd[0] = '\0';
        for (int i = 0; argv[i] && k + 2 < sizeof cmd; i++) {
            int w = snprintf(cmd + k, sizeof cmd - k, i ? " %s" : "%s", argv[i]);
            if (w < 0) break;
            k += (size_t)w;
        }
        build_diag(&pl->prog.entry->diags, "TOM-BUILD-006", "l'outillage natif a échoué", cmd);
        print_diags(pl, json);
        return EXIT_CC;
    }
    return EXIT_OK;
}

/* Préfixe de commande C depuis TOM_CC (même découpage que le backend
 * C11 : blancs, sans shell). Rend le nombre d'arguments écrits. */
static int cc_prefix(char **argv, int cap, char *buf, size_t bufsz) {
    const char *cc_env = getenv("TOM_CC");
    if (!cc_env || !*cc_env) cc_env = "cc";
    snprintf(buf, bufsz, "%s", cc_env);
    int na = 0;
    for (char *t = strtok(buf, " \t"); t && na < cap; t = strtok(NULL, " \t")) argv[na++] = t;
    if (na == 0) argv[na++] = "cc";
    return na;
}

static int emit_and_native(TomProgramLoad *pl, const char *tmpdir, const char *exe_path,
                           const char **links, int nlinks, bool json, bool pgo, bool opt) {
    TomDiagList *diags = &pl->prog.entry->diags;
    char spath[8192], rtc[8192], rth[8192], rto[8192];
    snprintf(spath, sizeof spath, "%s/programme.s", tmpdir);
    snprintf(rtc, sizeof rtc, "%s/runtime.c", tmpdir);
    snprintf(rth, sizeof rth, "%s/tom_runtime.h", tmpdir);
    snprintf(rto, sizeof rto, "%s/runtime.o", tmpdir);
    /* 1. Assembleur depuis la TOM-IR (même module que le backend
     * LLVM : tom_ir_build après PGO et Optimizer). */
    TomIrModule *irm = tom_ir_build(&pl->prog, base_name(pl->prog.entry->path), pgo, opt);
    FILE *f = fopen(spath, "wb");
    if (!f || !irm) {
        if (f) fclose(f);
        if (irm) tom_ir_free(irm);
        build_diag(diags, "TOM-BUILD-006", "écriture du fichier assembleur impossible", spath);
        print_diags(pl, json);
        return EXIT_CC;
    }
    const TomNode *main_fn = pl->prog.entry->res.main_fn;
    int mline = main_fn ? (int)main_fn->span.line : 1;
    int mcol = main_fn ? (int)main_fn->span.column : 1;
#ifdef TOM_NATMAC_ARM64
    bool gen_ok = tom_nativegen_arm64(f, irm, pl->prog.entry->path, mline, mcol);
#else
    bool gen_ok = tom_nativegen(f, irm, pl->prog.entry->path, mline, mcol);
#endif
    tom_ir_free(irm);
    if (fclose(f) != 0) gen_ok = false;
    if (!gen_ok) {
        build_diag(diags, "TOM-BUILD-006",
                   "génération de l'assembleur impossible (forme hors du périmètre "
                   "du backend natif)",
                   spath);
        print_diags(pl, json);
        return EXIT_CC;
    }
    /* 2. Runtime : en-tête embarqué + fichier d'inclusion. */
    FILE *h = fopen(rth, "wb");
    if (!h) {
        build_diag(diags, "TOM-BUILD-006", "écriture du runtime impossible", rth);
        print_diags(pl, json);
        return EXIT_CC;
    }
    bool hok = fwrite(tom_embedded_runtime, 1, strlen(tom_embedded_runtime), h) ==
               strlen(tom_embedded_runtime);
    if (fclose(h) != 0) hok = false;
    FILE *c = fopen(rtc, "wb");
    if (!c || !hok) {
        if (c) fclose(c);
        build_diag(diags, "TOM-BUILD-006", "écriture du runtime impossible", rtc);
        print_diags(pl, json);
        return EXIT_CC;
    }
    fputs("#include \"tom_runtime.h\"\n", c);
    if (fclose(c) != 0) {
        build_diag(diags, "TOM-BUILD-006", "écriture du runtime impossible", rtc);
        print_diags(pl, json);
        return EXIT_CC;
    }
    /* 3. Chaîne d'outils système : runtime en objet, puis assemblage
     * et liens du .s produit. */
    {
        const char *link_exe = exe_path;
#ifdef TOM_NATMAC_ARM64
        /* Comme pour LLVM et C11 sous Darwin, ld64 fait dépendre l'UUID
         * et la signature ad hoc du nom de sortie : lier sous un nom fixe. */
        char fixed_exe[8192];
        if ((size_t)snprintf(fixed_exe, sizeof fixed_exe, "%s/programme", tmpdir) >=
            sizeof fixed_exe) {
            build_diag(diags, "TOM-BUILD-006", "chemin temporaire trop long", tmpdir);
            print_diags(pl, json);
            return EXIT_CC;
        }
        link_exe = fixed_exe;
#endif
        char ccbuf[1024];
        char *a1[24];
        int n1 = cc_prefix(a1, 12, ccbuf, sizeof ccbuf);
        a1[n1++] = "-O2";
#ifdef TOM_NATMAC_ARM64
        /* Les globales autrefois « static » du runtime ne doivent pas
         * devenir des communs suralignés dans __DATA,__common (ld Darwin). */
        a1[n1++] = "-fno-common";
#endif
        a1[n1++] = "-c";
        a1[n1++] = "-Dstatic=";
        a1[n1++] = "-Dinline=";
        a1[n1++] = "-w";
        a1[n1++] = rtc;
        a1[n1++] = "-o";
        a1[n1++] = rto;
        a1[n1] = NULL;
        if (native_step(pl, a1, json) != EXIT_OK) return EXIT_CC;
        char ccbuf2[1024];
        char *a2[56];
        int n2 = cc_prefix(a2, 12, ccbuf2, sizeof ccbuf2);
        a2[n2++] = "-O2";
        a2[n2++] = "-o";
        a2[n2++] = (char *)link_exe;
        a2[n2++] = spath;
        a2[n2++] = rto;
        for (int i = 0; i < nlinks && n2 < 52; i++) a2[n2++] = (char *)links[i];
        a2[n2++] = "-lm";
        a2[n2] = NULL;
        if (native_step(pl, a2, json) != EXIT_OK) return EXIT_CC;
#ifdef TOM_NATMAC_ARM64
        if (!copy_executable(link_exe, exe_path)) {
            build_diag(diags, "TOM-BUILD-006", "écriture de l'exécutable impossible", exe_path);
            print_diags(pl, json);
            remove(link_exe);
            remove(exe_path);
            return EXIT_CC;
        }
        remove(link_exe);
#endif
    }
    return EXIT_OK;
}

/* Commande native normalisée pour le manifeste (aucun chemin
 * temporaire ; fichiers fixes « programme.s », « runtime.c »…). */
static void build_native_command(char *cmd, size_t cap, const char *exe, const char **links,
                                 int nlinks) {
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
    cmd_append(cmd, cap, &k, " -O2 ");
#ifdef TOM_NATMAC_ARM64
    cmd_append(cmd, cap, &k, "-fno-common ");
#endif
    cmd_append(cmd, cap, &k, "-c -Dstatic= -Dinline= -w runtime.c -o runtime.o ; ");
    {
        char ccbuf2[1024];
        snprintf(ccbuf2, sizeof ccbuf2, "%s", cc_env);
        bool first = true;
        for (char *t = strtok(ccbuf2, " \t"); t; t = strtok(NULL, " \t")) {
            if (!first && !cmd_append(cmd, cap, &k, " ")) break;
            first = false;
            if (!cmd_append(cmd, cap, &k, t)) break;
        }
    }
    cmd_append(cmd, cap, &k, " -O2 -o ");
    cmd_append(cmd, cap, &k, exe);
    cmd_append(cmd, cap, &k, " programme.s runtime.o");
    for (int i = 0; i < nlinks; i++) {
        cmd_append(cmd, cap, &k, " ");
        cmd_append(cmd, cap, &k, links[i]);
    }
    cmd_append(cmd, cap, &k, " -lm");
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
static void print_report_human(const TomProgramLoad *pl) {
    for (size_t u = 0; u < pl->prog.nmodules; u++) {
        const TomModule *m = pl->prog.modules[u];
        if (!m->ver) continue;
        for (size_t i = 0; i < m->ver->count; i++) {
            const TomObligation *ob = &m->ver->items[i];
            TomSpan span = ob->clause->token ? ob->clause->token->span : ob->clause->span;
            fprintf(stdout, "%.*s %s \"%s\" %s:%u:%u %s %s [%s]%s%s\n",
                    (int)ob->fn->name_len, ob->fn->name, ob->is_requires ? "requires" : "ensures",
                    ob->clause_text, m->path, (unsigned)span.line, (unsigned)span.column,
                    proof_status_name(ob->status), ob->level, ob->rules,
                    ob->reason[0] ? " " : "", ob->reason);
        }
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

static void print_report_json(const TomProgramLoad *pl) {
    fputs("{\"contracts\":{\"obligations\":[", stdout);
    bool first_ob = true;
    for (size_t u = 0; u < pl->prog.nmodules; u++) {
        const TomModule *m = pl->prog.modules[u];
        if (!m->ver) continue;
        for (size_t i = 0; i < m->ver->count; i++) {
            const TomObligation *ob = &m->ver->items[i];
            TomSpan span = ob->clause->token ? ob->clause->token->span : ob->clause->span;
            if (!first_ob) fputc(',', stdout);
            first_ob = false;
            fputs("{\"function\":", stdout);
            char fn[640];
            snprintf(fn, sizeof fn, "%.*s", (int)ob->fn->name_len, ob->fn->name);
            json_string(stdout, fn);
            fputs(",\"kind\":", stdout);
            json_string(stdout, ob->is_requires ? "requires" : "ensures");
            fputs(",\"clause\":", stdout);
            json_string(stdout, ob->clause_text);
            fprintf(stdout, ",\"position\":{\"file\":");
            json_string(stdout, m->path);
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
    }
    fputs("]}}\n", stdout);
}

/* ZÊTA : graphe des zêtas et des chaînes (spec/zeta.md §10.2), émis
 * sur la sortie standard par « check » et « build » avec --zeta-graph.
 * Formes figées : JSON versionné, DOT déterministe.
 * L'opérateur de composition est porté par les nœuds TOM_N_BINARY de
 * la composition : leur champ « op » vaut TOM_TK_CHAIN pour « >> » et
 * TOM_TK_CHAINQ pour la composition fallible « >>? » (même distinction
 * que le typage, typecheck.c, et le codegen C11). Le collecteur
 * ci-dessous aplatit l'arbre de composition (associatif à gauche) en
 * une suite d'étapes et une suite d'opérateurs : ops[k] est
 * l'opérateur qui relie l'étape k à l'étape k + 1. En JSON, chaque
 * étape est un objet {"zeta": ..., "op": ...} où « op » est
 * l'opérateur sortant de l'étape (null pour la dernière, qui n'a pas
 * d'opérateur sortant) ; en DOT, le même opérateur étiquette l'arête
 * entre les deux étapes. */
typedef struct {
    const char *names[256];
    uint32_t lens[256];
    const char *ops[256]; /* ops[k] relie l'étape k à l'étape k + 1 */
    size_t nsteps;
    size_t nops;
} ZetaGraphSteps;

static void zeta_graph_collect(const TomModule *m, const TomNode *e,
                               ZetaGraphSteps *c) {
    if (e->kind == TOM_N_BINARY &&
        (e->op == TOM_TK_CHAIN || e->op == TOM_TK_CHAINQ)) {
        zeta_graph_collect(m, e->a, c);
        if (c->nops < 256)
            c->ops[c->nops++] = e->op == TOM_TK_CHAINQ ? ">>?" : ">>";
        zeta_graph_collect(m, e->b, c);
        return;
    }
    const char *nm = NULL;
    uint32_t nl = 0;
    if (e->kind == TOM_N_ZETA_REF) {
        /* Référence locale ou qualifiée (« zeta alias.nom ») : le
         * symbole propriétaire peut vivre dans un autre module, d'où
         * tom_symbol_of_x (tom_symbol_of lirait la mauvaise table
         * pour une zêta importée). */
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(&m->res, e, &fm);
        if (s) {
            nm = s->name;
            nl = s->name_len;
        } else {
            nm = e->name;
            nl = e->name_len;
        }
    } else if (e->kind == TOM_N_IDENT || e->kind == TOM_N_MEMBER) {
        nm = e->name;
        nl = e->name_len;
    }
    if (!nm || c->nsteps >= 256) return;
    c->names[c->nsteps] = nm;
    c->lens[c->nsteps] = nl;
    c->nsteps++;
}

static void print_zeta_graph(TomProgramLoad *pl, const char *fmt) {
    bool json = fmt && strcmp(fmt, "json") == 0;
    TomProgram *prog = &pl->prog;
    if (json) {
        fputs("{\"version\": 1, \"zetas\": [", stdout);
        bool first = true;
        for (size_t u = 0; u < prog->nmodules; u++) {
            const TomModule *m = prog->modules[u];
            const TomNodeList *ds = &m->ast.root->list;
            for (size_t i = 0; i < ds->count; i++) {
                const TomNode *d = ds->items[i];
                if (d->kind != TOM_N_ZETA_DECL) continue;
                TomType zt = m->types->zeta_type[d->id];
                TomCtxId ctx = tom_type_zeta_ctx(zt);
                uint32_t eff = tom_type_zeta_effects(zt);
                fprintf(stdout, "%s{\"name\": \"%.*s\", \"module\": \"%.*s\", "
                                "\"input\": \"%s\", \"output\": "
                                "\"%s\", \"context\": [",
                        first ? "" : ", ", (int)d->name_len, d->name,
                        (int)m->name_len, m->name,
                        tom_type_name(tom_type_arg(zt, 0)),
                        tom_type_name(tom_type_arg(zt, 1)));
                first = false;
                for (size_t k = 0; k < tom_ctx_count(ctx); k++) {
                    uint32_t nl = 0;
                    const char *nm = tom_ctx_name(ctx, k, &nl);
                    fprintf(stdout, "%s{\"name\": \"%.*s\", \"type\": \"%s\"}",
                            k ? ", " : "", (int)nl, nm,
                            tom_type_name(tom_ctx_type(ctx, k)));
                }
                fputs("], \"effects\": [", stdout);
                if (eff == 0) fputs("\"Pure\"", stdout);
                bool ef = true;
                for (uint32_t b = 1; b <= TOM_EFF_UNSAFE; b <<= 1) {
                    if (!(eff & b)) continue;
                    fprintf(stdout, "%s\"%s\"", ef ? "" : ", ", tom_effect_name(b));
                    ef = false;
                }
                fputs("]}", stdout);
            }
        }
        fputs("], \"chains\": [", stdout);
        first = true;
        for (size_t u = 0; u < prog->nmodules; u++) {
            const TomModule *m = prog->modules[u];
            const TomNodeList *ds = &m->ast.root->list;
            for (size_t i = 0; i < ds->count; i++) {
                const TomNode *d = ds->items[i];
                if (d->kind != TOM_N_CHAIN_DECL) continue;
                fprintf(stdout, "%s{\"name\": \"%.*s\", \"module\": \"%.*s\", "
                                "\"steps\": [",
                        first ? "" : ", ", (int)d->name_len, d->name,
                        (int)m->name_len, m->name);
                first = false;
                ZetaGraphSteps steps;
                memset(&steps, 0, sizeof steps);
                zeta_graph_collect(m, d->a, &steps);
                for (size_t k = 0; k < steps.nsteps; k++) {
                    fprintf(stdout, "%s{\"zeta\": \"%.*s\", \"op\": ",
                            k ? ", " : "", (int)steps.lens[k], steps.names[k]);
                    if (k + 1 < steps.nsteps && k < steps.nops)
                        fprintf(stdout, "\"%s\"}", steps.ops[k]);
                    else
                        fputs("null}", stdout);
                }
                fputs("]}", stdout);
            }
        }
        fputs("]}\n", stdout);
        return;
    }
    fputs("digraph zeta {\n", stdout);
    for (size_t u = 0; u < prog->nmodules; u++) {
        const TomModule *m = prog->modules[u];
        const TomNodeList *ds = &m->ast.root->list;
        for (size_t i = 0; i < ds->count; i++) {
            const TomNode *d = ds->items[i];
            if (d->kind == TOM_N_ZETA_DECL)
                fprintf(stdout, "  \"%.*s\" [shape=box];\n", (int)d->name_len, d->name);
        }
    }
    for (size_t u = 0; u < prog->nmodules; u++) {
        const TomModule *m = prog->modules[u];
        const TomNodeList *ds = &m->ast.root->list;
        for (size_t i = 0; i < ds->count; i++) {
            const TomNode *d = ds->items[i];
            if (d->kind != TOM_N_CHAIN_DECL) continue;
            /* Étapes aplaties par le collecteur commun ; arêtes entre
             * étapes consécutives étiquetées par l'opérateur qui les
             * relie (§10.2). L'arête depuis le nœud de la chaîne vers
             * la première étape n'est pas une composition : sans
             * étiquette. */
            ZetaGraphSteps steps;
            memset(&steps, 0, sizeof steps);
            zeta_graph_collect(m, d->a, &steps);
            fprintf(stdout, "  \"chain:%.*s\" [shape=ellipse];\n", (int)d->name_len,
                    d->name);
            if (steps.nsteps) {
                fprintf(stdout, "  \"chain:%.*s\" -> \"%.*s\";\n", (int)d->name_len,
                        d->name, (int)steps.lens[0], steps.names[0]);
                for (size_t k = 1; k < steps.nsteps; k++)
                    fprintf(stdout, "  \"%.*s\" -> \"%.*s\" [label=\"%s\"];\n",
                            (int)steps.lens[k - 1], steps.names[k - 1],
                            (int)steps.lens[k], steps.names[k],
                            k - 1 < steps.nops ? steps.ops[k - 1] : ">>");
            }
        }
    }
    fputs("}\n", stdout);
}

static int cmd_check(const char *path, bool json, bool contracts, const char *zeta_graph) {
    TomProgramLoad pl;
    bool ok = false;
    int rc = load_prog(&pl, path, &ok, false);
    if (rc) return rc;
    if (zeta_graph && ok) {
        print_zeta_graph(&pl, zeta_graph);
        rc = EXIT_OK;
        tom_program_free(&pl);
        return rc;
    }
    if (contracts) {
        tom_program_print_diags(&pl, false);
        if (ok) {
            if (json) print_report_json(&pl);
            else print_report_human(&pl);
        }
    } else {
        print_diags(&pl, json);
    }
    rc = ok ? EXIT_OK : EXIT_COMPILE;
    tom_program_free(&pl);
    return rc;
}

/* « tomc ir » (0.6, OD-077, spec/ir.md) : écrit la TOM-IR du
 * programme entier sur la sortie standard. Codes de sortie comme
 * check : 0 si le programme compile (les avertissements éventuels
 * vont sur la sortie d'erreur), 1 si erreurs de compilation,
 * 2 si usage ou lecture impossible. */
static int cmd_ir(const char *path, bool pgo, bool opt) {
    TomProgramLoad pl;
    bool ok = false;
    int rc = load_prog(&pl, path, &ok, false);
    if (rc) return rc;
    print_diags(&pl, false);
    if (ok) tom_ir_program(stdout, &pl.prog, base_name(pl.prog.entry->path), pgo, opt);
    rc = ok ? EXIT_OK : EXIT_COMPILE;
    tom_program_free(&pl);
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
    TomProgramLoad pl;
    bool ok = false;
    int rc = load_prog(&pl, path, &ok, false);
    if (rc) return rc;
    if (ok) {
        for (size_t u = 0; u < pl.prog.nmodules; u++) {
            TomModule *m = pl.prog.modules[u];
            size_t before = m->diags.count;
            tom_lint(&m->ast, &m->res, &m->diags);
            if (m->diags.count - before > 1)
                qsort(m->diags.items + before, m->diags.count - before,
                      sizeof *m->diags.items, by_position);
        }
    }
    print_diags(&pl, json);
    rc = ok ? EXIT_OK : EXIT_COMPILE;
    tom_program_free(&pl);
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

/* ------------------------------------------------------------------ */
/* 1.3 niveau C (FFI-G-08 à G-10) : en-tête C généré par --header.   */
/* L'en-tête est autonome (C11, stdint/stdbool/stddef seuls) : garde */
/* d'inclusion dérivée du nom de fichier, version d'ABI et sa garde */
/* de compatibilité, typedefs des types opaques et des structures   */
/* miroirs référencés par les signatures, prototypes dérivés des    */
/* exports du module principal et déclarations des aides publiques  */
/* du runtime. Les correspondances de types sont celles du §3 de     */
/* spec/ffi.md — mêmes règles que le backend C11.                    */

static const TomTypeInfo *hdr_decl_of(const TomProgramLoad *pl, TomType t) {
    size_t mlen = 0, nlen = 0;
    const char *mod = tom_type_user_module(t, &mlen);
    const char *name = tom_type_user_name(t, &nlen);
    if (!name) return NULL;
    return tom_type_decl_of_mod(&pl->prog, mod, (uint32_t)mlen, name, (uint32_t)nlen);
}

/* Type C d'un type TOM dans l'en-tête (position valeur ; is_ret pour
 * Unit → « void » et Option[opaque] → pointeur). */
static void hdr_ctype(const TomProgramLoad *pl, TomType t, bool is_ret, char *buf,
                      size_t cap) {
    switch (t) {
    case TOM_TY_INT: snprintf(buf, cap, "int64_t"); return;
    case TOM_TY_UINT: snprintf(buf, cap, "uint64_t"); return;
    case TOM_TY_FLOAT: snprintf(buf, cap, "double"); return;
    case TOM_TY_BOOL: snprintf(buf, cap, "bool"); return;
    case TOM_TY_BYTE: snprintf(buf, cap, "uint8_t"); return;
    case TOM_TY_UNIT: snprintf(buf, cap, "%s", is_ret ? "void" : "uint8_t"); return;
    case TOM_TY_CSTRING: snprintf(buf, cap, "const char *"); return;
    default: break;
    }
    if (tom_type_kind(t) == TOM_TYK_OPTION) {
        hdr_ctype(pl, tom_type_arg(t, 0), false, buf, cap);
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_USER) {
        const TomTypeInfo *info = hdr_decl_of(pl, t);
        if (info && info->is_opaque) {
            snprintf(buf, cap, "%.*s", (int)info->name_len, info->name);
            return;
        }
        if (info && info->is_extern_struct) {
            snprintf(buf, cap, "tom_mirror_%s *", tom_type_mangle(t));
            return;
        }
    }
    snprintf(buf, cap, "tom_%s", tom_type_mangle(t));
}

/* Collecte, dans l'ordre de première rencontre, les types opaques et
 * « extern struct » référencés par un type (signature d'export, puis
 * champs des structures miroirs, récursivement). */
typedef struct {
    TomType items[128];
    size_t n;
} HdrTypes;

static void hdr_collect(const TomProgramLoad *pl, TomType t, HdrTypes *c) {
    if (tom_type_kind(t) == TOM_TYK_OPTION || tom_type_kind(t) == TOM_TYK_ARRAY) {
        hdr_collect(pl, tom_type_arg(t, 0), c);
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_FUNC) {
        for (size_t i = 0; i < tom_type_nparams(t); i++)
            hdr_collect(pl, tom_type_arg(t, (int)i), c);
        hdr_collect(pl, tom_type_func_ret(t), c);
        return;
    }
    if (tom_type_kind(t) != TOM_TYK_USER) return;
    const TomTypeInfo *info = hdr_decl_of(pl, t);
    if (!info || (!info->is_opaque && !info->is_extern_struct)) return;
    for (size_t i = 0; i < c->n; i++)
        if (c->items[i] == t) return;
    if (c->n < 128) c->items[c->n++] = t;
    if (info->is_extern_struct && info->module) {
        const TomNode *d = info->decl;
        for (size_t i = 0; i < d->list.count; i++)
            hdr_collect(pl, info->module->types->node_type[d->list.items[i]->a->id], c);
    }
}

/* Paramètre dérivé nommé « p<i> » d'un prototype d'export (§4, §6). */
static void hdr_param(FILE *out, const TomProgramLoad *pl, TomType t, int mode, size_t idx) {
    char b[512];
    if (tom_type_kind(t) == TOM_TYK_FUNC) {
        hdr_ctype(pl, tom_type_func_ret(t), true, b, sizeof b);
        fprintf(out, "%s (*p%zu)( ", b, idx);
        size_t np = tom_type_nparams(t);
        if (np == 0) fputs("void", out);
        for (size_t i = 0; i < np; i++) {
            hdr_ctype(pl, tom_type_arg(t, (int)i), false, b, sizeof b);
            fprintf(out, "%s%s", i ? ", " : "", b);
        }
        fputs(" )", out);
        return;
    }
    if (mode == TOM_FFI_OUT) {
        if (tom_type_kind(t) == TOM_TYK_OPTION)
            hdr_ctype(pl, tom_type_arg(t, 0), false, b, sizeof b);
        else
            hdr_ctype(pl, t, false, b, sizeof b);
        fprintf(out, "%s *p%zu", b, idx);
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_ARRAY) {
        hdr_ctype(pl, tom_type_arg(t, 0), false, b, sizeof b);
        fprintf(out, "%s%s *p%zu, int64_t p%zu_len", mode == TOM_FFI_MUT ? "" : "const ",
                b, idx, idx);
        return;
    }
    if (t == TOM_TY_STRING) {
        fprintf(out, "%schar *p%zu, int64_t p%zu_len", mode == TOM_FFI_MUT ? "" : "const ",
                idx, idx);
        return;
    }
    hdr_ctype(pl, t, false, b, sizeof b);
    if (mode == TOM_FFI_BORROW && tom_type_kind(t) == TOM_TYK_USER) {
        const TomTypeInfo *info = hdr_decl_of(pl, t);
        if (info && info->is_extern_struct) {
            fprintf(out, "const %s p%zu", b, idx);
            return;
        }
    }
    fprintf(out, "%s p%zu", b, idx);
}

static bool tom_write_header(const TomProgramLoad *pl, const char *path) {
    FILE *out = fopen(path, "wb");
    if (!out) return false;
    /* Garde d'inclusion : nom de base du fichier, en capitales,
     * tout caractère non alphanumérique devenant « _ ». */
    char guard[512];
    const char *base = base_name(path);
    size_t gi = 0;
    for (const char *p = base; *p && gi + 8 < sizeof guard; p++) {
        unsigned char c = (unsigned char)*p;
        guard[gi++] = (char)(isalnum(c) ? toupper(c) : '_');
    }
    if (gi == 0 || isdigit((unsigned char)guard[0])) {
        memmove(guard + 1, guard, gi);
        guard[0] = '_';
        gi++;
    }
    guard[gi] = '\0';
    const TomModule *entry = pl->prog.entry;
    fprintf(out,
            "/* En-tête généré par tomc --header (1.3, FFI-G-08) — ne pas éditer. */\n"
            "#ifndef TOM_GEN_%s\n"
            "#define TOM_GEN_%s\n\n"
            "#include <stdbool.h>\n"
            "#include <stddef.h>\n"
            "#include <stdint.h>\n\n",
            guard, guard);
    fputs("/* Version de l'ABI FFI (FFI-B-01, FFI-G-09) : une version\n"
          " * majeure différente déjà définie est une erreur. */\n"
          "#ifdef TOM_FFI_ABI_VERSION\n"
          "#if TOM_FFI_ABI_VERSION != 1\n"
          "#error \"TOM_FFI_ABI_VERSION incompatible : ABI FFI TOM version 1 requise\"\n"
          "#endif\n"
          "#else\n"
          "#define TOM_FFI_ABI_VERSION 1\n"
          "#endif\n\n",
          out);
    fputs("#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n", out);
    /* Typedefs des types référencés par les signatures d'export. */
    HdrTypes coll;
    coll.n = 0;
    const TomNodeList *decls = &entry->ast.root->list;
    for (size_t i = 0; i < decls->count; i++) {
        const TomNode *f = decls->items[i];
        if (f->kind != TOM_N_FUNC || !f->is_export) continue;
        for (size_t j = 0; j < f->list.count; j++)
            hdr_collect(pl, entry->types->node_type[f->list.items[j]->id], &coll);
        hdr_collect(pl, entry->types->fn_ret[f->id], &coll);
    }
    for (size_t i = 0; i < coll.n; i++) {
        TomType t = coll.items[i];
        const TomTypeInfo *info = hdr_decl_of(pl, t);
        if (!info) continue;
        if (info->is_opaque) {
            fprintf(out, "typedef struct tom_opaque_%.*s *%.*s;\n",
                    (int)info->name_len, info->name, (int)info->name_len, info->name);
        } else {
            const TomNode *d = info->decl;
            fprintf(out, "typedef struct { ");
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *fld = d->list.items[j];
                TomType ft = info->module->types->node_type[fld->a->id];
                const TomTypeInfo *fi = hdr_decl_of(pl, ft);
                if (fi && fi->is_extern_struct)
                    fprintf(out, "tom_mirror_%s %.*s; ", tom_type_mangle(ft),
                            (int)fld->name_len, fld->name);
                else {
                    char b[512];
                    hdr_ctype(pl, ft, false, b, sizeof b);
                    fprintf(out, "%s %.*s; ", b, (int)fld->name_len, fld->name);
                }
            }
            fprintf(out, "} tom_mirror_%s;\n", tom_type_mangle(t));
        }
    }
    if (coll.n) fputc('\n', out);
    fputs("/* Aides publiques du runtime (FFI-B-05). */\n"
          "void *tom_ffi_alloc(int64_t size);\n"
          "void tom_ffi_free(void *p);\n"
          "void *tom_ffi_retain(void *p);\n"
          "int64_t tom_ffi_abi_version(void);\n\n",
          out);
    fputs("/* Exports du module principal (prototypes dérivés, §4). */\n", out);
    for (size_t i = 0; i < decls->count; i++) {
        const TomNode *f = decls->items[i];
        if (f->kind != TOM_N_FUNC || !f->is_export) continue;
        char rb[512];
        hdr_ctype(pl, entry->types->fn_ret[f->id], true, rb, sizeof rb);
        fprintf(out, "%s %.*s(", rb, (int)f->name_len, f->name);
        if (f->list.count == 0) fputs("void", out);
        for (size_t j = 0; j < f->list.count; j++) {
            if (j) fputs(", ", out);
            hdr_param(out, pl, entry->types->node_type[f->list.items[j]->id],
                      f->list.items[j]->ffi_mode, j);
        }
        fputs(");\n", out);
    }
    fprintf(out, "\n#ifdef __cplusplus\n}\n#endif\n\n#endif /* TOM_GEN_%s */\n", guard);
    bool ok = fclose(out) == 0;
    return ok;
}

enum { BACKEND_C11 = 0, BACKEND_LLVM = 1, BACKEND_NATIVE = 2 };

static int cmd_build(const char *path, const char *out, const char *emit_c, const char *emit_llvm,
                     const char *emit_asm, const char *manifest, bool json, int backend,
                     const char **links, int nlinks, bool zeta_trace, const char *zeta_graph,
                     bool pgo, bool opt, const char *header, bool shared) {
    TomProgramLoad pl;
    bool ok = false;
    int rc = load_prog(&pl, path, &ok, shared);
    if (rc) return rc;
    if (!ok) {
        print_diags(&pl, json);
        tom_program_free(&pl);
        return EXIT_COMPILE;
    }
    /* ZÊTA : --zeta-graph sur build émet le graphe puis construit. */
    if (zeta_graph) print_zeta_graph(&pl, zeta_graph);
    /* 1.3 niveau C (FFI-G-08) : l'en-tête des exports est écrit dès
     * que le programme compile (comme --emit-c, il survit à un échec
     * ultérieur de l'édition de liens). */
    if (header && !tom_write_header(&pl, header)) {
        TomDiagList *hdiags = &pl.prog.entry->diags;
        build_diag(hdiags, "TOM-BUILD-001", "écriture de l'en-tête impossible", header);
        print_diags(&pl, json);
        tom_program_free(&pl);
        return EXIT_CC;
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
    snprintf(tmpdir, sizeof tmpdir, "%s/tomc-XXXXXX", tom_tmp_base());
    TomDiagList *ediags = &pl.prog.entry->diags;
    if (!mkdtemp(tmpdir)) {
        build_diag(ediags, "TOM-BUILD-001", "création d'un répertoire temporaire impossible", tmpdir);
        print_diags(&pl, json);
        tom_program_free(&pl);
        return EXIT_CC;
    }
    if ((size_t)snprintf(cpath, sizeof cpath, "%s/programme.c", tmpdir) >= sizeof cpath) {
        rmdir(tmpdir);
        build_diag(ediags, "TOM-BUILD-001", "chemin temporaire trop long", tmpdir);
        print_diags(&pl, json);
        tom_program_free(&pl);
        return EXIT_CC;
    }
    if (backend == BACKEND_LLVM) {
        char llpath[8192];
        snprintf(llpath, sizeof llpath, "%s/programme.ll", tmpdir);
        rc = emit_and_llvm(&pl, tmpdir, exe, links, nlinks, json, pgo, opt, shared);
        if (emit_llvm && (rc == EXIT_OK || rc == EXIT_CC) &&
            !copy_file(llpath, emit_llvm)) {
            build_diag(ediags, "TOM-BUILD-004", "écriture du fichier LLVM IR impossible",
                       emit_llvm);
            print_diags(&pl, json);
            rc = EXIT_CC;
        }
        /* Manifeste : c_sha256 devient l'empreinte du .ll produit. */
        if (manifest && rc == EXIT_OK) {
            size_t clen = 0, elen = 0;
            unsigned char *ll_src = read_file(llpath, &clen);
            unsigned char *exe_bin = read_file(exe, &elen);
            if (!ll_src || !exe_bin) {
                build_diag(ediags, "TOM-BUILD-004",
                           "lecture du LLVM IR produit ou du binaire impossible", manifest);
                print_diags(&pl, json);
                rc = EXIT_CC;
            } else {
                char cmd[8192];
                build_llvm_command(cmd, sizeof cmd, exe, links, nlinks);
                const TomModule *entry = pl.prog.entry;
                if (tom_write_manifest(manifest, TOMC_VERSION, "native", cmd, base_name(path),
                                       entry->src, entry->len, ll_src, clen, exe_bin, elen) != 0) {
                    build_diag(ediags, "TOM-BUILD-004", "écriture du manifeste impossible",
                               manifest);
                    print_diags(&pl, json);
                    rc = EXIT_CC;
                }
            }
            free(ll_src);
            free(exe_bin);
        }
        remove(llpath);
        {
            char p2[8192];
            const char *names[] = {"runtime.c", "tom_runtime.h", "runtime.bc", "programme.bc",
                                   "programme-lie.bc", "programme", NULL};
            for (int i = 0; names[i]; i++) {
                snprintf(p2, sizeof p2, "%s/%s", tmpdir, names[i]);
                remove(p2);
            }
        }
        rmdir(tmpdir);
        if (rc == EXIT_OK) print_diags(&pl, json);
        tom_program_free(&pl);
        return rc;
    }
    if (backend == BACKEND_NATIVE) {
        char spath[8192];
        snprintf(spath, sizeof spath, "%s/programme.s", tmpdir);
        rc = emit_and_native(&pl, tmpdir, exe, links, nlinks, json, pgo, opt);
        if (emit_asm && (rc == EXIT_OK || rc == EXIT_CC) && !copy_file(spath, emit_asm)) {
            build_diag(ediags, "TOM-BUILD-006", "écriture du fichier assembleur impossible",
                       emit_asm);
            print_diags(&pl, json);
            rc = EXIT_CC;
        }
        /* Manifeste : c_sha256 devient l'empreinte du .s produit. */
        if (manifest && rc == EXIT_OK) {
            size_t clen = 0, elen = 0;
            unsigned char *s_src = read_file(spath, &clen);
            unsigned char *exe_bin = read_file(exe, &elen);
            if (!s_src || !exe_bin) {
                build_diag(ediags, "TOM-BUILD-006",
                           "lecture de l'assembleur produit ou du binaire impossible", manifest);
                print_diags(&pl, json);
                rc = EXIT_CC;
            } else {
                char cmd[8192];
                build_native_command(cmd, sizeof cmd, exe, links, nlinks);
                const TomModule *entry = pl.prog.entry;
                if (tom_write_manifest(manifest, TOMC_VERSION, "native", cmd, base_name(path),
                                       entry->src, entry->len, s_src, clen, exe_bin, elen) != 0) {
                    build_diag(ediags, "TOM-BUILD-006", "écriture du manifeste impossible",
                               manifest);
                    print_diags(&pl, json);
                    rc = EXIT_CC;
                }
            }
            free(s_src);
            free(exe_bin);
        }
        {
            char p2[8192];
            const char *names[] = {"programme.s", "runtime.c", "tom_runtime.h", "runtime.o",
                                   "programme", NULL};
            for (int i = 0; names[i]; i++) {
                snprintf(p2, sizeof p2, "%s/%s", tmpdir, names[i]);
                remove(p2);
            }
        }
        rmdir(tmpdir);
        if (rc == EXIT_OK) print_diags(&pl, json);
        tom_program_free(&pl);
        return rc;
    }
    const char *link_exe = exe;
#if defined(__APPLE__) && defined(__MACH__)
    /* ld64 fait dépendre l'UUID et la signature ad hoc du nom de sortie.
     * Lier sous un nom fixe puis copier rend les exécutables reproductibles ;
     * une bibliothèque partagée garde son chemin final comme install name. */
    char fixed_exe[4096 + 64];
    if (!shared) {
        if ((size_t)snprintf(fixed_exe, sizeof fixed_exe, "%s/programme", tmpdir) >=
            sizeof fixed_exe) {
            build_diag(ediags, "TOM-BUILD-001", "chemin temporaire trop long", tmpdir);
            print_diags(&pl, json);
            remove(cpath);
            rmdir(tmpdir);
            tom_program_free(&pl);
            return EXIT_CC;
        }
        link_exe = fixed_exe;
    }
#endif
    rc = emit_and_cc(&pl, cpath, link_exe, json, links, nlinks, zeta_trace, pgo, shared);
#if defined(__APPLE__) && defined(__MACH__)
    if (!shared) {
        if (rc == EXIT_OK && !copy_executable(link_exe, exe)) {
            build_diag(ediags, "TOM-BUILD-001", "écriture de l'exécutable impossible", exe);
            print_diags(&pl, json);
            remove(exe);
            rc = EXIT_CC;
        }
        remove(link_exe);
    }
#endif
    if (emit_c && (rc == EXIT_OK || rc == EXIT_CC) && !copy_file(cpath, emit_c)) {
        build_diag(ediags, "TOM-BUILD-001", "écriture du fichier C impossible", emit_c);
        print_diags(&pl, json);
        rc = EXIT_CC;
    }
    /* Manifeste (DR-10) : seulement après un build réussi. */
    if (manifest && rc == EXIT_OK) {
        size_t clen = 0, elen = 0;
        unsigned char *c_src = read_file(cpath, &clen);
        unsigned char *exe_bin = read_file(exe, &elen);
        if (!c_src || !exe_bin) {
            build_diag(ediags, "TOM-BUILD-001", "lecture du C produit ou du binaire impossible",
                       manifest);
            print_diags(&pl, json);
            rc = EXIT_CC;
        } else {
            char cmd[8192];
            build_cc_command(cmd, sizeof cmd, exe);
            const TomModule *entry = pl.prog.entry;
            if (tom_write_manifest(manifest, TOMC_VERSION, "native", cmd, base_name(path),
                                   entry->src, entry->len, c_src, clen, exe_bin, elen) != 0) {
                build_diag(ediags, "TOM-BUILD-001", "écriture du manifeste impossible", manifest);
                print_diags(&pl, json);
                rc = EXIT_CC;
            }
        }
        free(c_src);
        free(exe_bin);
    }
    remove(cpath);
    rmdir(tmpdir);
    if (rc == EXIT_OK) print_diags(&pl, json); /* avertissements éventuels */
    tom_program_free(&pl);
    return rc;
}

static int cmd_run(const char *path, int nargs, char **args, int backend,
                   const char **links, int nlinks, bool zeta_trace, bool pgo, bool opt) {
    char exe[4096];
    snprintf(exe, sizeof exe, "%s/tomc-run-XXXXXX", tom_tmp_base());
    int fd = mkstemp(exe);
    if (fd < 0) {
        fprintf(stderr, "tomc: création d'un fichier temporaire impossible\n");
        return EXIT_USAGE;
    }
    close(fd);
    int rc = cmd_build(path, exe, NULL, NULL, NULL, NULL, false, backend, links, nlinks,
                       zeta_trace, NULL, pgo, opt, NULL, false);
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


/* « tomc test » (0.5, spec/cli.toml) : exécute les fonctions
 * « pub def test_<nom>() -> Bool » (true = succès) ou « -> Unit »
 * (succès sans erreur) des fichiers du répertoire « tests » sous la racine du
 * projet. Chaque fonction tourne dans son propre processus, via un
 * harnais généré qui l'appelle depuis un main synthétique. */
static int cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int cmd_test(const char *root_arg) {
    char root[PATH_MAX];
    char single[PATH_MAX]; /* fichier de test unique (mode fichier) */
    single[0] = '\0';
    if (root_arg) {
        struct stat st;
        if (stat(root_arg, &st) == 0 && S_ISREG(st.st_mode)) {
            /* Fichier donné directement : la racine est le parent du
             * répertoire « tests » qui le contient (ou son répertoire). */
            snprintf(single, sizeof single, "%s", root_arg);
            char dirbuf[PATH_MAX];
            const char *slash = tom_last_sep(root_arg);
            if (slash) {
                size_t n = (size_t)(slash - root_arg);
                if (n == 0) n = 1;
                if (n >= sizeof dirbuf) n = sizeof dirbuf - 1;
                memcpy(dirbuf, root_arg, n);
                dirbuf[n] = '\0';
            } else snprintf(dirbuf, sizeof dirbuf, ".");
            const char *dslash = tom_last_sep(dirbuf);
            const char *dbase = dslash ? dslash + 1 : dirbuf;
            if (!strcmp(dbase, "tests") && dslash) {
                size_t n = (size_t)(dslash - dirbuf);
                if (n == 0) n = 1;
                if (n >= sizeof root) n = sizeof root - 1;
                memcpy(root, dirbuf, n);
                root[n] = '\0';
            } else {
                snprintf(root, sizeof root, "%s", dirbuf);
            }
        } else {
            snprintf(root, sizeof root, "%s", root_arg);
        }
    } else {
        snprintf(root, sizeof root, ".");
    }
    TomDiagList diags;
    tom_diag_init(&diags, "tom.toml");
    char entry[256];
    if (tom_read_manifest(root, entry, sizeof entry, &diags) != 0) {
        tom_diag_print_human(stderr, &diags);
        tom_diag_free(&diags);
        return EXIT_USAGE;
    }
    tom_diag_free(&diags);
    char tdir[PATH_MAX];
    if (single[0]) {
        const char *slash = tom_last_sep(single);
        if (slash) {
            size_t n = (size_t)(slash - single);
            if (n == 0) n = 1;
            if (n >= sizeof tdir) n = sizeof tdir - 1;
            memcpy(tdir, single, n);
            tdir[n] = '\0';
        } else snprintf(tdir, sizeof tdir, ".");
    } else {
        snprintf(tdir, sizeof tdir, "%.*s/tests", (int)sizeof tdir - 8, root);
    }
    DIR *d = opendir(tdir);
    if (!d) {
        fprintf(stderr, "tomc: répertoire de tests introuvable : %s\n", tdir);
        return EXIT_USAGE;
    }
    char **files = NULL;
    size_t nfiles = 0, capfiles = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        size_t n = strlen(de->d_name);
        if (single[0]) {
            const char *sb = tom_last_sep(single);
            sb = sb ? sb + 1 : single;
            if (strcmp(de->d_name, sb)) continue;
        }
        if (n > 4 && !strcmp(de->d_name + n - 4, ".tom")) {
            if (nfiles == capfiles) {
                capfiles = capfiles ? capfiles * 2 : 16;
                files = realloc(files, capfiles * sizeof *files);
                if (!files) exit(70);
            }
            files[nfiles] = strdup(de->d_name);
            if (!files[nfiles]) exit(70);
            nfiles++;
        }
    }
    closedir(d);
    qsort(files, nfiles, sizeof *files, cmp_str);
    int npass = 0, nfail = 0;
    for (size_t fi = 0; fi < nfiles; fi++) {
        char base[512];
        snprintf(base, sizeof base, "%s", files[fi]);
        base[strlen(base) - 4] = '\0';
        char fpath[PATH_MAX];
        snprintf(fpath, sizeof fpath, "%.*s/%.*s", (int)sizeof fpath - 520, tdir, 512, files[fi]);
        TomProgramLoad pl;
        if (!tom_program_load(&pl, fpath, root)) {
            for (size_t q = 0; q < nfiles; q++) free(files[q]);
            free(files);
            return EXIT_USAGE;
        }
        /* Fonctions de test déclarées dans le fichier (AST). */
        const TomNode *tfns[256];
        size_t ntf = 0;
        const TomNodeList *items = &pl.prog.entry->ast.root->list;
        for (size_t i = 0; i < items->count && ntf < 256; i++) {
            const TomNode *f = items->items[i];
            if (f->kind == TOM_N_FUNC && f->is_pub && f->list3.count == 0 &&
                f->name_len > 5 && !memcmp(f->name, "test_", 5))
                tfns[ntf++] = f;
        }
        pl.prog.require_main = false; /* pas de main exigé dans un test */
        bool ok = tom_program_compile(&pl);
        if (!ok) {
            tom_program_print_diags(&pl, false);
            for (size_t t = 0; t < ntf; t++) {
                printf("FAIL %s::%.*s\n", base, (int)tfns[t]->name_len, tfns[t]->name);
                nfail++;
            }
            tom_program_free(&pl);
            continue;
        }
        for (size_t t = 0; t < ntf; t++) {
            const TomNode *f = tfns[t];
            TomType rt = pl.prog.entry->types->fn_ret[f->id];
            bool valid = f->list.count == 0 && (rt == TOM_TY_BOOL || rt == TOM_TY_UNIT);
            bool passed = false;
            if (!valid) {
                TomSpan none = {0, 0, 1, 1};
                tom_diag_add(&pl.prog.entry->diags, "TOM-BUILD-003", TOM_SEV_ERROR, none,
                             NULL,
                             "fonction de test mal formée « %.*s » : signature attendue "
                             "test_<nom>() -> Bool ou -> Unit",
                             (int)f->name_len, f->name);
                tom_program_print_diags(&pl, false);
            } else {
                /* Harnais : un programme frais par fonction. */
                TomProgramLoad hp;
                if (tom_program_load(&hp, fpath, root)) {
                    char hsrc[4096];
                    if (rt == TOM_TY_BOOL)
                        snprintf(hsrc, sizeof hsrc,
                                 "import tests.%s\n\ndef main() -> Int:\n"
                                 "    if %s.%.*s():\n        return 0\n    return 1\n",
                                 base, base, (int)f->name_len, f->name);
                    else
                        snprintf(hsrc, sizeof hsrc,
                                 "import tests.%s\n\ndef main() -> Int:\n"
                                 "    %s.%.*s()\n    return 0\n",
                                 base, base, (int)f->name_len, f->name);
                    TomModule *h = tom_program_add_source(&hp, "harnais", "<harnais>", hsrc,
                                                          strlen(hsrc));
                    if (h && !hp.load_failed) {
                        h->imports = malloc(sizeof *h->imports);
                        if (!h->imports) exit(70);
                        h->imports[0] = hp.prog.entry;
                        h->nimports = 1;
                        hp.prog.entry = h;
                        if (tom_program_compile(&hp)) {
                            char exe[PATH_MAX];
                            snprintf(exe, sizeof exe, "%s/tomc-test-XXXXXX",
                                     tom_tmp_base());
                            int fd = mkstemp(exe);
                            if (fd >= 0) {
                                close(fd);
                                char cpath[PATH_MAX];
                                snprintf(cpath, sizeof cpath, "%.*s.c", (int)sizeof cpath - 3, exe);
                                if (emit_and_cc(&hp, cpath, exe, false, NULL, 0, false, true, false) == EXIT_OK) {
                                    char *pargv[] = {exe, NULL};
                                    int st = spawn_wait(pargv);
                                    passed = st != -1 && WIFEXITED(st) &&
                                             WEXITSTATUS(st) == 0;
                                }
                                remove(cpath);
                                remove(exe);
                            }
                        } else {
                            tom_program_print_diags(&hp, false);
                        }
                    }
                    tom_program_free(&hp);
                }
            }
            if (passed) {
                printf("PASS %s::%.*s\n", base, (int)f->name_len, f->name);
                npass++;
            } else {
                printf("FAIL %s::%.*s\n", base, (int)f->name_len, f->name);
                nfail++;
            }
            fflush(stdout);
        }
        tom_program_free(&pl);
    }
    for (size_t q = 0; q < nfiles; q++) free(files[q]);
    free(files);
    printf("tests : %d PASS, %d FAIL\n", npass, nfail);
    return nfail ? EXIT_COMPILE : EXIT_OK;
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
            tom_diag_print_human(stderr, &diags);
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
        puts("tomc " TOMC_VERSION " (TOM 1.6, backends C11, LLVM et natif)");
        return EXIT_OK;
    }
    if (!strcmp(cmd, "--help") || !strcmp(cmd, "help")) {
        usage();
        return EXIT_OK;
    }
    if (!strcmp(cmd, "test")) {
        if (argc > 3) { usage(); return EXIT_USAGE; }
        return cmd_test(argc == 3 ? argv[2] : NULL);
    }
    if (!strcmp(cmd, "ir")) {
        /* « tomc ir <source.tom> [--no-pgo] » (1.2, OD-096). */
        const char *ipath = NULL;
        bool ipgo = true;
        bool iopt = true;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--no-pgo")) ipgo = false;
            else if (!strcmp(argv[i], "--no-opt")) iopt = false;
            else if (!ipath) ipath = argv[i];
            else { usage(); return EXIT_USAGE; }
        }
        if (!ipath) { usage(); return EXIT_USAGE; }
        return cmd_ir(ipath, ipgo, iopt);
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
    const char *emit_llvm = NULL;
    const char *emit_asm = NULL;
    const char *header = NULL;
    bool shared = false;
    const char *zeta_graph = NULL;
    const char *links[32];
    int nlinks = 0;
    int backend = BACKEND_C11;
    bool json = false, contracts = false, zeta_trace = false;
    bool pgo = true; /* 1.2 (OD-096) : PGO actif par défaut, --no-pgo le désactive */
    bool opt = true; /* 1.5 (OD-099) : Optimizer actif par défaut, --no-opt le désactive */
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
        else if (!strcmp(a, "--emit-llvm") && v && !strcmp(cmd, "build")) { emit_llvm = v; i++; }
        else if (!strcmp(a, "--emit-asm") && v && !strcmp(cmd, "build")) { emit_asm = v; i++; }
        else if (!strcmp(a, "--link") && v) {
            if (nlinks < 32) links[nlinks++] = v;
            i++;
        }
        else if (!strcmp(a, "--manifest") && v && !strcmp(cmd, "build")) { manifest = v; i++; }
        else if (!strcmp(a, "--header") && v) {
            /* 1.3 niveau C (spec/cli.toml) : --header n'est admis que
             * pour build ; sur une autre commande, erreur d'usage. */
            if (strcmp(cmd, "build")) { usage(); return EXIT_USAGE; }
            header = v;
            i++;
        }
        else if (!strcmp(a, "--shared")) {
            /* 1.3 niveau C (spec/cli.toml) : --shared n'est admis que
             * pour build (avec run, erreur d'usage, code 2). */
            if (strcmp(cmd, "build")) { usage(); return EXIT_USAGE; }
            shared = true;
        }
        else if (!strcmp(a, "--contracts")) {
            /* --contracts n'est admis que pour check (spec/cli.toml) ;
             * sur une autre commande, c'est une erreur d'usage (code 2). */
            if (strcmp(cmd, "check")) {
                usage();
                return EXIT_USAGE;
            }
            contracts = true;
        } else if (!strcmp(a, "--no-pgo")) {
            /* PGO (1.2, OD-096, spec/cli.toml) : --no-pgo n'est admis
             * que pour build et run (et ir, traité plus haut) ; sur
             * une autre commande, c'est une erreur d'usage (code 2). */
            if (strcmp(cmd, "build") && strcmp(cmd, "run")) {
                usage();
                return EXIT_USAGE;
            }
            pgo = false;
        } else if (!strcmp(a, "--no-opt")) {
            /* Optimizer (1.5, OD-099, spec/cli.toml) : --no-opt n'est
             * admis que pour build et run (et ir, traité plus haut) ;
             * sur une autre commande, erreur d'usage (code 2). */
            if (strcmp(cmd, "build") && strcmp(cmd, "run")) {
                usage();
                return EXIT_USAGE;
            }
            opt = false;
        } else if (!strcmp(a, "--zeta-trace")) {
            /* ZÊTA : --zeta-trace n'est admis que pour build et run,
             * backend C11 (spec/cli.toml, spec/zeta.md §8). */
            if (strcmp(cmd, "build") && strcmp(cmd, "run")) {
                usage();
                return EXIT_USAGE;
            }
            zeta_trace = true;
        } else if (!strcmp(a, "--zeta-graph") && v) {
            /* ZÊTA : --zeta-graph dot|json, pour check et build. */
            if (strcmp(cmd, "check") && strcmp(cmd, "build")) {
                usage();
                return EXIT_USAGE;
            }
            if (strcmp(v, "dot") && strcmp(v, "json")) {
                usage();
                return EXIT_USAGE;
            }
            zeta_graph = v;
            i++;
        } else if (!strcmp(a, "--format") && v) {
            if (!strcmp(v, "json")) json = true;
            else if (strcmp(v, "human")) { usage(); return EXIT_USAGE; }
            i++;
        } else if (!strcmp(a, "--backend") && v) {
            if (!strcmp(v, "llvm")) backend = BACKEND_LLVM;
            else if (!strcmp(v, "native")) backend = BACKEND_NATIVE;
            else if (strcmp(v, "c11")) { usage(); return EXIT_USAGE; }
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
    if (!strcmp(cmd, "check")) return cmd_check(path, json, contracts, zeta_graph);
    if (!strcmp(cmd, "lint")) return cmd_lint(path, json);
    if (emit_c && backend != BACKEND_C11) { usage(); return EXIT_USAGE; }
    if (emit_llvm && backend != BACKEND_LLVM) { usage(); return EXIT_USAGE; }
    if (emit_asm && backend != BACKEND_NATIVE) { usage(); return EXIT_USAGE; }
    if (zeta_trace && backend != BACKEND_C11) {
        /* ZÊTA : la trace n'est instrumentée que par le backend C11 ;
         * refus explicite plutôt qu'une option silencieusement ignorée. */
        fprintf(stderr, "tomc: --zeta-trace exige le backend C11\n");
        return EXIT_USAGE;
    }
    if (shared && backend == BACKEND_NATIVE) {
        /* TOM 2.0 : le backend natif ne produit que des
         * exécutables ; refus explicite plutôt qu'option ignorée. */
        fprintf(stderr, "tomc: --shared n'est pas pris en charge par le backend natif\n");
        return EXIT_USAGE;
    }
    if (shared && manifest) {
        /* 1.3 niveau C : le manifeste décrit un exécutable lié ; il
         * est incompatible avec une bibliothèque partagée. */
        fprintf(stderr, "tomc: --shared est incompatible avec --manifest\n");
        return EXIT_USAGE;
    }
    if (!strcmp(cmd, "build"))
        return cmd_build(path, out, emit_c, emit_llvm, emit_asm, manifest, json, backend, links,
                         nlinks, zeta_trace, zeta_graph, pgo, opt, header, shared);
    return cmd_run(path, prog_argc, prog_argv, backend, links, nlinks, zeta_trace, pgo, opt);
}
