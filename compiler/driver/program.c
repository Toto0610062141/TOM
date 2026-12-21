/* TOM — pilote : chargement d'un programme multi-modules (0.5, DR-07).
 * Voir program.h pour le contrat. POSIX : realpath pour la déduplication. */
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700 /* realpath */
#include "program.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../lexer/lexer.h"
#include "../parser/parser.h"
#include "../typecheck/typecheck.h"
#include "../verifier/verifier.h"
#include "embedded.h"

/* ---- Portage Windows (construction mingw-w64) ----
 * realpath n'existe pas sous Windows : _fullpath donne le chemin absolu
 * mais ne signale pas un fichier absent, alors que les appelants s'en
 * servent comme test d'existence (repli sur la racine du projet). On
 * vérifie donc l'existence d'abord. Les séparateurs '\\' sont acceptés
 * en plus de '/' dans la recherche du répertoire d'un chemin. */
#ifdef _WIN32
#include <io.h>
static char *tom_win_realpath(const char *path, char *buf) {
    if (_access(path, 0) != 0) return NULL;
    return _fullpath(buf, path, PATH_MAX);
}
#define realpath tom_win_realpath
#endif

static const char *tom_last_sep(const char *p) {
    const char *s = strrchr(p, '/');
#ifdef _WIN32
    const char *b = strrchr(p, '\\');
    if (b && (!s || b > s)) s = b;
#endif
    return s;
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) exit(70);
    return p;
}

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n ? n : 1);
    if (!q) exit(70);
    return q;
}

static char *xstrndup(const char *s, size_t n) {
    char *p = xmalloc(n + 1);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }

static unsigned char *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, n = 0;
    unsigned char *buf = xmalloc(cap);
    for (;;) {
        size_t r = fread(buf + n, 1, cap - n, f);
        n += r;
        if (r == 0) break;
        if (n == cap) {
            cap *= 2;
            buf = xrealloc(buf, cap);
        }
    }
    int err = ferror(f);
    fclose(f);
    if (err) {
        free(buf);
        return NULL;
    }
    *len = n;
    return buf;
}

/* ------------------------------------------------------------------ */
/* Registre des fichiers chargés (déduplication par chemin canonique) */

typedef struct {
    char *canon;  /* realpath, ou nom pointé pour std.* */
    TomModule *mod;
    int state;    /* 1 = en cours de chargement, 2 = chargé */
} LoadedFile;

typedef struct {
    TomProgramLoad *pl;
    LoadedFile *files;
    size_t nfiles, capfiles;
    char *root;       /* racine du projet (secours de résolution) */
    bool io_failed;   /* un fichier demandé est illisible */
} Loader;

static TomModule *new_module(Loader *ld, const char *name, const char *path) {
    TomModule *m = xmalloc(sizeof *m);
    memset(m, 0, sizeof *m);
    m->name = xstrdup(name);
    m->name_len = (uint32_t)strlen(name);
    m->path = xstrdup(path);
    tom_diag_init(&m->diags, m->path);
    TomProgram *prog = &ld->pl->prog;
    if (prog->nmodules == prog->capmodules) {
        prog->capmodules = prog->capmodules ? prog->capmodules * 2 : 16;
        prog->modules = xrealloc(prog->modules, prog->capmodules * sizeof *prog->modules);
    }
    prog->modules[prog->nmodules++] = m;
    return m;
}

static LoadedFile *find_loaded(Loader *ld, const char *canon) {
    for (size_t i = 0; i < ld->nfiles; i++)
        if (!strcmp(ld->files[i].canon, canon)) return &ld->files[i];
    return NULL;
}

static void register_loaded(Loader *ld, const char *canon, TomModule *m, int state) {
    LoadedFile *f = find_loaded(ld, canon);
    if (f) {
        f->mod = m;
        f->state = state;
        return;
    }
    if (ld->nfiles == ld->capfiles) {
        ld->capfiles = ld->capfiles ? ld->capfiles * 2 : 16;
        ld->files = xrealloc(ld->files, ld->capfiles * sizeof *ld->files);
    }
    ld->files[ld->nfiles].canon = xstrdup(canon);
    ld->files[ld->nfiles].mod = m;
    ld->files[ld->nfiles].state = state;
    ld->nfiles++;
}

/* Chemin pointé -> chemin de fichier relatif : « a.b.c » -> « a/b/c.tom ». */
static void dotted_to_rel(const char *dotted, char *buf, size_t cap) {
    size_t k = 0;
    for (const char *p = dotted; *p && k + 2 < cap; p++)
        buf[k++] = *p == '.' ? '/' : *p;
    if (k + 5 <= cap) memcpy(buf + k, ".tom", 5);
    else buf[k] = '\0';
}

static void dir_of(const char *path, char *buf, size_t cap) {
    const char *s = tom_last_sep(path);
    if (!s) {
        snprintf(buf, cap, ".");
        return;
    }
    size_t n = (size_t)(s - path);
    if (n == 0) n = 1;
    if (n >= cap) n = cap - 1;
    memcpy(buf, path, n);
    buf[n] = '\0';
}

static TomModule *load_module(Loader *ld, const char *dotted, const char *display_path,
                              const unsigned char *src, size_t len, bool owned, bool is_std);

/* Résout et charge la cible d'un import ; en cas d'échec, ajoute le
 * diagnostic dans l'unité importatrice et renvoie NULL. */
static TomModule *load_import(Loader *ld, TomModule *importer, const TomNode *inode) {
    const char *dotted = inode->name; /* chemin pointé complet (parser) */
    size_t dlen = inode->name_len;
    char dbuf[1024];
    if (dlen >= sizeof dbuf) dlen = sizeof dbuf - 1;
    memcpy(dbuf, dotted, dlen);
    dbuf[dlen] = '\0';
    if (dlen > 4 && !memcmp(dbuf, "std.", 4)) {
        const char *text = NULL;
        size_t tlen = 0;
        if (!strcmp(dbuf, "std.text")) {
            text = (const char *)tom_embedded_std_text_bytes;
            tlen = (size_t)tom_embedded_std_text_len;
        } else if (!strcmp(dbuf, "std.collections")) {
            text = (const char *)tom_embedded_std_collections_bytes;
            tlen = (size_t)tom_embedded_std_collections_len;
        } else if (!strcmp(dbuf, "std.io")) {
            text = (const char *)tom_embedded_std_io_bytes;
            tlen = (size_t)tom_embedded_std_io_len;
        } else if (!strcmp(dbuf, "std.time")) {
            text = (const char *)tom_embedded_std_time_bytes;
            tlen = (size_t)tom_embedded_std_time_len;
        } else if (!strcmp(dbuf, "std.json")) {
            text = (const char *)tom_embedded_std_json_bytes;
            tlen = (size_t)tom_embedded_std_json_len;
        } else if (!strcmp(dbuf, "std.path")) {
            text = (const char *)tom_embedded_std_path_bytes;
            tlen = (size_t)tom_embedded_std_path_len;
        } else if (!strcmp(dbuf, "std.fs")) {
            text = (const char *)tom_embedded_std_fs_bytes;
            tlen = (size_t)tom_embedded_std_fs_len;
        } else if (!strcmp(dbuf, "std.math")) {
            text = (const char *)tom_embedded_std_math_bytes;
            tlen = (size_t)tom_embedded_std_math_len;
        } else if (!strcmp(dbuf, "std.encoding")) {
            text = (const char *)tom_embedded_std_encoding_bytes;
            tlen = (size_t)tom_embedded_std_encoding_len;
        } else if (!strcmp(dbuf, "std.flow")) {
            text = (const char *)tom_embedded_std_flow_bytes;
            tlen = (size_t)tom_embedded_std_flow_len;
        }
        if (!text) {
            tom_diag_add(&importer->diags, "TOM-NAME-007", TOM_SEV_ERROR, inode->span, NULL,
                         "module « %s » introuvable", dbuf);
            ld->pl->load_failed = true;
            return NULL;
        }
        char disp[1024];
        char rel[1024];
        dotted_to_rel(dbuf, rel, sizeof rel);
        snprintf(disp, sizeof disp, "std/%s", rel + 4);
        return load_module(ld, dbuf, disp, (const unsigned char *)text, tlen, false, true);
    }
    char rel[1024];
    dotted_to_rel(dbuf, rel, sizeof rel);
    char cand[PATH_MAX];
    char dir[PATH_MAX];
    dir_of(importer->path, dir, sizeof dir);
    snprintf(cand, sizeof cand, "%.*s/%.*s", (int)sizeof cand - 1032, dir, 1024, rel);
    char canon[PATH_MAX];
    if (!realpath(cand, canon)) {
        /* Secours : racine du projet. */
        snprintf(cand, sizeof cand, "%.*s/%.*s", (int)sizeof cand - 1032, ld->root, 1024, rel);
        if (!realpath(cand, canon)) {
            tom_diag_add(&importer->diags, "TOM-NAME-007", TOM_SEV_ERROR, inode->span, NULL,
                         "module « %s » introuvable", dbuf);
            ld->pl->load_failed = true;
            return NULL;
        }
    }
    LoadedFile *lf = find_loaded(ld, canon);
    if (lf && lf->state == 1) {
        tom_diag_add(&importer->diags, "TOM-NAME-008", TOM_SEV_ERROR, inode->span, NULL,
                     "cycle d'imports : « %s » est déjà en cours de chargement", dbuf);
        ld->pl->load_failed = true;
        return NULL;
    }
    if (lf) return lf->mod;
    size_t flen = 0;
    unsigned char *fsrc = read_file(cand, &flen);
    if (!fsrc) {
        fprintf(stderr, "tomc: lecture impossible : %s\n", cand);
        ld->io_failed = true;
        return NULL;
    }
    return load_module(ld, dbuf, cand, fsrc, flen, true, false);
}

static TomModule *load_module(Loader *ld, const char *dotted, const char *display_path,
                              const unsigned char *src, size_t len, bool owned, bool is_std) {
    char canon[PATH_MAX];
    const char *key;
    if (is_std) {
        key = dotted;
    } else if (realpath(display_path, canon)) {
        key = canon;
    } else {
        key = display_path;
    }
    LoadedFile *lf = find_loaded(ld, key);
    if (lf) return lf->mod;
    TomModule *m = new_module(ld, dotted, display_path);
    m->is_std = is_std;
    m->src = (unsigned char *)src;
    m->len = len;
    if (!owned) {
        m->src = xmalloc(len + 1);
        memcpy(m->src, src, len);
        m->src[len] = '\0';
    }
    register_loaded(ld, key, m, 1);
    bool ok = tom_lex(m->src, m->len, &m->toks, &m->diags) &&
              tom_parse(&m->toks, &m->ast, &m->diags);
    if (!ok) {
        ld->pl->load_failed = true;
        register_loaded(ld, key, m, 2);
        return m;
    }
    /* Câblage des imports, dans l'ordre des nœuds TOM_N_IMPORT. */
    size_t nimp = 0;
    const TomNodeList *items = &m->ast.root->list;
    for (size_t i = 0; i < items->count; i++)
        if (items->items[i]->kind == TOM_N_IMPORT) nimp++;
    m->imports = xmalloc((nimp ? nimp : 1) * sizeof *m->imports);
    m->nimports = nimp;
    size_t k = 0;
    for (size_t i = 0; i < items->count; i++)
        if (items->items[i]->kind == TOM_N_IMPORT)
            m->imports[k++] = load_import(ld, m, items->items[i]);
    register_loaded(ld, key, m, 2);
    return m;
}

/* Réordonne les modules en post-ordre DFS (dépendances d'abord). */
static void order_modules(TomProgramLoad *pl) {
    size_t n = pl->prog.nmodules;
    TomModule **ord = xmalloc((n ? n : 1) * sizeof *ord);
    bool *seen = xmalloc((n ? n : 1));
    memset(seen, 0, n ? n : 1);
    size_t no = 0;
    /* DFS itérative simple : n est petit (fichiers d'un projet). */
    for (size_t s = 0; s < n; s++) {
        if (seen[s]) continue;
        /* Pile de (module, prochain import à visiter). */
        size_t stack[256], top = 0, itstack[256];
        stack[top] = s;
        itstack[top] = 0;
        top++;
        while (top > 0) {
            size_t mi = stack[top - 1];
            TomModule *m = pl->prog.modules[mi];
            size_t *it = &itstack[top - 1];
            bool descended = false;
            while (*it < m->nimports) {
                TomModule *dep = m->imports[*it];
                (*it)++;
                if (!dep) continue;
                size_t di = 0;
                while (di < n && pl->prog.modules[di] != dep) di++;
                if (di < n && !seen[di]) {
                    if (top < 256) {
                        stack[top] = di;
                        itstack[top] = 0;
                        top++;
                        descended = true;
                    }
                    break;
                }
            }
            if (!descended && *it >= m->nimports) {
                top--;
                if (!seen[mi]) {
                    seen[mi] = true;
                    ord[no++] = m;
                }
            }
        }
    }
    /* L'entrée doit être la dernière unité. */
    TomModule *entry = pl->prog.entry;
    size_t ei = 0;
    while (ei < no && ord[ei] != entry) ei++;
    if (ei < no && ei + 1 != no) {
        memmove(ord + ei, ord + ei + 1, (no - ei - 1) * sizeof *ord);
        ord[no - 1] = entry;
    }
    memcpy(pl->prog.modules, ord, no * sizeof *ord);
    free(ord);
    free(seen);
}

bool tom_program_load(TomProgramLoad *pl, const char *entry_path, const char *project_root) {
    memset(pl, 0, sizeof *pl);
    Loader ld;
    memset(&ld, 0, sizeof ld);
    ld.pl = pl;
    char rootbuf[PATH_MAX];
    if (project_root) {
        snprintf(rootbuf, sizeof rootbuf, "%s", project_root);
    } else {
        dir_of(entry_path, rootbuf, sizeof rootbuf);
    }
    ld.root = rootbuf;
    /* Nom de l'entrée : nom de fichier sans répertoire ni « .tom ». */
    const char *base = tom_last_sep(entry_path);
    base = base ? base + 1 : entry_path;
    char ename[1024];
    snprintf(ename, sizeof ename, "%s", base);
    size_t en = strlen(ename);
    if (en > 4 && !strcmp(ename + en - 4, ".tom")) ename[en - 4] = '\0';
    size_t len = 0;
    unsigned char *src = read_file(entry_path, &len);
    if (!src) {
        fprintf(stderr, "tomc: lecture impossible : %s\n", entry_path);
        free(ld.files);
        return false;
    }
    TomModule *entry = load_module(&ld, ename, entry_path, src, len, true, false);
    pl->prog.entry = entry;
    pl->prog.require_main = true;
    order_modules(pl);
    for (size_t i = 0; i < ld.nfiles; i++) free(ld.files[i].canon);
    free(ld.files);
    return !ld.io_failed;
}

TomModule *tom_program_add_source(TomProgramLoad *pl, const char *name, const char *path,
                                  const char *src, size_t len) {
    Loader ld;
    memset(&ld, 0, sizeof ld);
    ld.pl = pl;
    ld.root = (char *)".";
    TomModule *m = new_module(&ld, name, path);
    m->src = xmalloc(len + 1);
    memcpy(m->src, src, len);
    m->src[len] = '\0';
    m->len = len;
    bool ok = tom_lex(m->src, m->len, &m->toks, &m->diags) &&
              tom_parse(&m->toks, &m->ast, &m->diags);
    if (!ok) pl->load_failed = true;
    return m;
}

bool tom_program_compile(TomProgramLoad *pl) {
    if (pl->load_failed) return false;
    bool ok = tom_resolve_program(&pl->prog);
    if (ok) ok = tom_typecheck_program(&pl->prog);
    if (ok) {
        for (size_t i = 0; i < pl->prog.nmodules; i++) {
            TomModule *m = pl->prog.modules[i];
            m->ver = xmalloc(sizeof *m->ver);
            memset(m->ver, 0, sizeof *m->ver);
            if (!tom_verify(&m->ast, &m->res, m->types, m->src, m->len, m->path, m->ver,
                            &m->diags))
                ok = false;
        }
    }
    return ok;
}

void tom_program_print_diags(const TomProgramLoad *pl, bool json) {
    if (json) {
        const TomDiagList **lists = xmalloc((pl->prog.nmodules ? pl->prog.nmodules : 1) *
                                            sizeof *lists);
        for (size_t i = 0; i < pl->prog.nmodules; i++) lists[i] = &pl->prog.modules[i]->diags;
        tom_diag_print_json_multi(stdout, lists, pl->prog.nmodules);
        fputc('\n', stdout);
        free(lists);
        return;
    }
    for (size_t i = 0; i < pl->prog.nmodules; i++)
        tom_diag_print_human(stderr, &pl->prog.modules[i]->diags);
}

void tom_program_free(TomProgramLoad *pl) {
    for (size_t i = 0; i < pl->prog.nmodules; i++) {
        TomModule *m = pl->prog.modules[i];
        if (m->ver) {
            tom_verification_free(m->ver);
            free(m->ver);
        }
        if (m->types) {
            tom_types_free(m->types);
            free(m->types);
        }
        tom_resolution_free(&m->res);
        tom_ast_free(&m->ast);
        tom_token_list_free(&m->toks);
        tom_diag_free(&m->diags);
        free(m->imports);
        free(m->src);
        free(m->name);
        free(m->path);
        free(m);
    }
    free(pl->prog.modules);
    free(pl->prog.impls);
    memset(pl, 0, sizeof *pl);
}

/* ------------------------------------------------------------------ */
/* tom.toml (AUD-ID-001)                                               */

static const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

int tom_read_manifest(const char *root, char *entry_out, size_t entry_cap, TomDiagList *diags) {
    snprintf(entry_out, entry_cap, "main.tom");
    char path[PATH_MAX];
    snprintf(path, sizeof path, "%s/tom.toml", root);
    size_t len = 0;
    unsigned char *raw = read_file(path, &len);
    if (!raw) return 0; /* absent : valeurs par défaut */
    char *text = xmalloc(len + 1);
    memcpy(text, raw, len);
    text[len] = '\0';
    free(raw);
    TomSpan span = {0, 0, 1, 1};
    bool bad = false;
    char *line = text;
    while (line && *line) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        const char *p = skip_ws(line);
        if (*p && *p != '#') {
            /* Forme attendue : clé = "valeur". */
            const char *eq = strchr(p, '=');
            bool okline = false;
            if (eq) {
                char key[64];
                size_t kn = (size_t)(eq - p);
                while (kn > 0 && (p[kn - 1] == ' ' || p[kn - 1] == '\t')) kn--;
                if (kn < sizeof key) {
                    memcpy(key, p, kn);
                    key[kn] = '\0';
                    const char *v = skip_ws(eq + 1);
                    if (*v == '"') {
                        const char *end = strchr(v + 1, '"');
                        if (end && !*skip_ws(end + 1)) {
                            okline = true;
                            if (!strcmp(key, "entry")) {
                                size_t vn = (size_t)(end - (v + 1));
                                if (vn >= entry_cap) vn = entry_cap - 1;
                                memcpy(entry_out, v + 1, vn);
                                entry_out[vn] = '\0';
                            } else if (strcmp(key, "name") && strcmp(key, "version")) {
                                okline = false; /* champ inconnu */
                            }
                        }
                    }
                }
            }
            if (!okline) bad = true;
        }
        line = nl ? nl + 1 : NULL;
    }
    free(text);
    if (bad) {
        tom_diag_add(diags, "TOM-BUILD-003", TOM_SEV_ERROR, span, NULL,
                     "fichier tom.toml mal formé : %s", path);
        return -1;
    }
    return 0;
}
