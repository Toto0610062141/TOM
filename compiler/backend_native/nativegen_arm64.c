/* TOM 2.0 — backend natif arm64 macOS, jalon J3 : socle scalaire.
 *
 * Modèle volontairement simple : chaque nom IR reçoit un emplacement de
 * huit octets dans le cadre, y compris les Bool (0 ou 1). Les opérations
 * rechargent leurs opérandes et rangent leur résultat ; aucune optimisation
 * de forwarding n'est tentée à ce jalon. Les arithmétiques vérifiées appellent
 * les mêmes aides C que les backends C11/LLVM. Les formes « n » ne sont
 * émises que parce que PGO a déjà prouvé leur sécurité (OD-096).
 *
 * Le périmètre est celui de nativegen_arm64.h. Tout parsing inattendu ou
 * toute forme hors socle marque un échec : jamais d'instruction approchée.
 * La sortie est déterministe — ordre de l'IR, indices de blocs et slots.
 */
#include "nativegen_arm64.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define J3_MAX_SLOTS 256
#define J3_MAX_PARAMS 8
#define J3_NAME_CAP 64
#define J3_TARGET_CAP 128

typedef struct {
    char name[J3_NAME_CAP];
    size_t offset;
} J3Slot;

typedef struct {
    FILE *out;
    const TomIrModule *module;
    const TomIrFunc *func;
    const char *entry;
    const char *current;
    const char *bad;
    size_t func_index;
    J3Slot slots[J3_MAX_SLOTS];
    size_t nslots;
    char params[J3_MAX_PARAMS][J3_NAME_CAP];
    size_t nparams;
    size_t locals;
    size_t cbr_index;
} J3Func;

static void j3_fail(J3Func *f, const char *text) {
    if (!f->bad) f->bad = text;
}

static void skip_ws(const char **p) {
    while (**p == ' ' || **p == '\t') (*p)++;
}

static bool name_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static bool at_end(const char *p) {
    skip_ws(&p);
    return *p == '\0';
}

static J3Slot *find_slot(J3Func *f, const char *name) {
    for (size_t i = 0; i < f->nslots; i++)
        if (strcmp(f->slots[i].name, name) == 0) return &f->slots[i];
    return NULL;
}

static void add_slot(J3Func *f, const char *start, size_t len) {
    if (len == 0 || len >= J3_NAME_CAP) {
        j3_fail(f, f->current);
        return;
    }
    char name[J3_NAME_CAP];
    memcpy(name, start, len);
    name[len] = '\0';
    if (find_slot(f, name)) return;
    if (f->nslots >= J3_MAX_SLOTS) {
        j3_fail(f, "plus de 256 emplacements IR dans une fonction");
        return;
    }
    J3Slot *s = &f->slots[f->nslots];
    memcpy(s->name, name, len + 1);
    s->offset = f->nslots * 8;
    f->nslots++;
}

/* Pré-affectation des cadres : les noms sont rencontrés dans l'ordre stable
 * du header puis des blocs/instructions. Les pourcentages dans une forme
 * hors socle peuvent créer des slots inutilisés, sans effet sémantique. */
static void scan_names(J3Func *f, const char *text) {
    f->current = text;
    const char *p = text;
    while (*p && !f->bad) {
        if (*p == '%' && name_char(p[1])) {
            const char *start = p++;
            while (name_char(*p)) p++;
            add_slot(f, start, (size_t)(p - start));
        } else {
            p++;
        }
    }
}

static bool parse_name(const char **p, char out[J3_NAME_CAP]) {
    const char *s = *p;
    if (*s != '%' || !name_char(s[1])) return false;
    const char *start = s++;
    while (name_char(*s)) s++;
    size_t len = (size_t)(s - start);
    if (len >= J3_NAME_CAP) return false;
    memcpy(out, start, len);
    out[len] = '\0';
    *p = s;
    return true;
}

static bool parse_label(const char **p, char out[J3_NAME_CAP]) {
    const char *s = *p;
    if (!name_char(*s)) return false;
    const char *start = s++;
    while (name_char(*s)) s++;
    size_t len = (size_t)(s - start);
    if (len >= J3_NAME_CAP) return false;
    memcpy(out, start, len);
    out[len] = '\0';
    *p = s;
    return true;
}

static bool parse_word(const char **p, const char *word) {
    skip_ws(p);
    size_t n = strlen(word);
    if (strncmp(*p, word, n) != 0 || name_char((*p)[n])) return false;
    *p += n;
    return true;
}

static bool parse_colon_type(const char **p, const char *type) {
    skip_ws(p);
    if (**p != ':') return false;
    (*p)++;
    return parse_word(p, type);
}

static bool parse_position(const char **p, long *line, long *col, bool required) {
    skip_ws(p);
    if (**p == '\0') {
        *line = 0;
        *col = 0;
        return !required;
    }
    if (**p != '@') return false;
    const char *s = *p + 1;
    char *end = NULL;
    errno = 0;
    long l = strtol(s, &end, 10);
    if (errno || end == s || *end != ':' || l < 0) return false;
    s = end + 1;
    errno = 0;
    long c = strtol(s, &end, 10);
    if (errno || end == s || *end != '\0' || c < 0) return false;
    *line = l;
    *col = c;
    *p = end;
    return true;
}

static void load_slot(J3Func *f, const char *name, const char *reg) {
    J3Slot *s = find_slot(f, name);
    if (!s) {
        j3_fail(f, f->current);
        return;
    }
    fprintf(f->out, "\tldr %s, [sp, #%zu]\n", reg, s->offset);
}

static void store_slot(J3Func *f, const char *name, const char *reg) {
    J3Slot *s = find_slot(f, name);
    if (!s) {
        j3_fail(f, f->current);
        return;
    }
    fprintf(f->out, "\tstr %s, [sp, #%zu]\n", reg, s->offset);
}

/* movz/movk par chunks de seize bits : toutes les constantes Int64, y
 * compris INT64_MIN, sans immediate assembleur hors domaine. */
static void emit_mov_imm(FILE *out, const char *reg, uint64_t value, unsigned bits) {
    bool started = false;
    for (unsigned i = 0; i < bits / 16; i++) {
        unsigned shift = i * 16;
        unsigned chunk = (unsigned)((value >> shift) & UINT64_C(0xffff));
        if (chunk == 0) continue;
        fprintf(out, "\t%s %s, #%u", started ? "movk" : "movz", reg, chunk);
        if (shift) fprintf(out, ", lsl #%u", shift);
        fputc('\n', out);
        started = true;
    }
    if (!started) fprintf(out, "\tmovz %s, #0\n", reg);
}

static void frame_prologue(FILE *out, size_t locals) {
    fputs("\tstp x29, x30, [sp, #-16]!\n\tmov x29, sp\n", out);
    if (locals) fprintf(out, "\tsub sp, sp, #%zu\n", locals);
}

static void frame_epilogue(FILE *out, size_t locals) {
    if (locals) fputs("\tmov sp, x29\n", out);
    fputs("\tldp x29, x30, [sp], #16\n\tret\n", out);
}

static void block_label(FILE *out, size_t func_index, size_t block_index) {
    fprintf(out, "Ltom_j3_f%zu_b%zu", func_index, block_index);
}

static void emit_branch(FILE *out, const char *opcode, size_t func_index, size_t block_index) {
    fprintf(out, "\t%s ", opcode);
    block_label(out, func_index, block_index);
    fputc('\n', out);
}

static bool block_index_of(J3Func *f, const char *label, size_t *index) {
    for (size_t i = 0; i < f->func->nblocks; i++) {
        if (strcmp(f->func->blocks[i].label, label) == 0) {
            *index = i;
            return true;
        }
    }
    return false;
}

static bool parse_header(J3Func *f) {
    const char *header = f->func->header;
    f->current = header;
    const char *lp = strchr(header, '(');
    const char *rp = strrchr(header, ')');
    if (!lp || !rp || rp < lp) {
        j3_fail(f, header);
        return false;
    }
    const char *p = lp + 1;
    skip_ws(&p);
    while (p < rp && !f->bad) {
        if (f->nparams >= J3_MAX_PARAMS) {
            j3_fail(f, "plus de huit paramètres Int au jalon J3");
            return false;
        }
        char name[J3_NAME_CAP];
        if (!parse_name(&p, name) || !parse_colon_type(&p, "Int")) {
            j3_fail(f, header);
            return false;
        }
        memcpy(f->params[f->nparams], name, strlen(name) + 1);
        f->nparams++;
        skip_ws(&p);
        if (p < rp && *p == ',') {
            p++;
            skip_ws(&p);
            if (p == rp) {
                j3_fail(f, header);
                return false;
            }
        } else if (p != rp) {
            j3_fail(f, header);
            return false;
        }
    }
    p = rp + 1;
    skip_ws(&p);
    if (strncmp(p, "->", 2) != 0) {
        j3_fail(f, header);
        return false;
    }
    p += 2;
    if (!parse_word(&p, "Int")) {
        j3_fail(f, "seul un retour Int est couvert au jalon J3");
        return false;
    }
    skip_ws(&p);
    if (*p == ':') p++;
    if (!at_end(p)) {
        j3_fail(f, header);
        return false;
    }
    if (strcmp(f->func->name, f->entry) == 0 && f->nparams != 0) {
        j3_fail(f, "le point d'entrée TOM ne doit avoir aucun paramètre");
        return false;
    }
    return true;
}

static void emit_prologue_and_params(J3Func *f) {
    size_t bytes = f->nslots * 8;
    f->locals = (bytes + 15) & ~(size_t)15;
    fprintf(f->out, "\n\t.globl _%s\n\t.p2align 2\n_%s:\n", f->func->name, f->func->name);
    frame_prologue(f->out, f->locals);
    static const char *const arg_regs[J3_MAX_PARAMS] = {
        "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7"
    };
    for (size_t i = 0; i < f->nparams; i++) {
        J3Slot *s = find_slot(f, f->params[i]);
        if (!s) {
            j3_fail(f, f->func->header);
            return;
        }
        fprintf(f->out, "\tstr %s, [sp, #%zu]\n", arg_regs[i], s->offset);
    }
}

static bool parse_two_int_operands(const char *p, char a[J3_NAME_CAP],
                                   char b[J3_NAME_CAP], long *line, long *col) {
    if (!parse_name(&p, a)) return false;
    skip_ws(&p);
    if (*p != ',') return false;
    p++;
    skip_ws(&p);
    if (!parse_name(&p, b) || !parse_colon_type(&p, "Int")) return false;
    return parse_position(&p, line, col, true);
}

static void emit_arithmetic(J3Func *f, const char *lhs, const char *rhs, size_t op_len) {
    char op[16];
    if (op_len == 0 || op_len >= sizeof op) {
        j3_fail(f, f->current);
        return;
    }
    memcpy(op, rhs, op_len);
    op[op_len] = '\0';
    const char *p = rhs + op_len;
    skip_ws(&p);
    char a[J3_NAME_CAP], b[J3_NAME_CAP];
    long line = 0, col = 0;
    bool unary = strcmp(op, "ineg") == 0 || strcmp(op, "inegn") == 0;
    if (unary) {
        if (!parse_name(&p, a) || !parse_colon_type(&p, "Int") ||
            !parse_position(&p, &line, &col, true)) {
            j3_fail(f, f->current);
            return;
        }
    } else if (!parse_two_int_operands(p, a, b, &line, &col)) {
        j3_fail(f, f->current);
        return;
    }

    const char *runtime = NULL;
    if (strcmp(op, "iadd") == 0) runtime = "tom_add_i64";
    else if (strcmp(op, "isub") == 0) runtime = "tom_sub_i64";
    else if (strcmp(op, "imul") == 0) runtime = "tom_mul_i64";
    else if (strcmp(op, "idiv") == 0) runtime = "tom_div_i64";
    else if (strcmp(op, "imod") == 0) runtime = "tom_mod_i64";
    else if (strcmp(op, "ineg") == 0) runtime = "tom_neg_i64";

    if (runtime) {
        load_slot(f, a, "x0");
        if (unary) {
            emit_mov_imm(f->out, "w1", (uint64_t)(uint32_t)line, 32);
            emit_mov_imm(f->out, "w2", (uint64_t)(uint32_t)col, 32);
        } else {
            load_slot(f, b, "x1");
            emit_mov_imm(f->out, "w2", (uint64_t)(uint32_t)line, 32);
            emit_mov_imm(f->out, "w3", (uint64_t)(uint32_t)col, 32);
        }
        fprintf(f->out, "\tbl _%s\n", runtime);
        store_slot(f, lhs, "x0");
        return;
    }

    bool native = strcmp(op, "iaddn") == 0 || strcmp(op, "isubn") == 0 ||
                  strcmp(op, "imuln") == 0 || strcmp(op, "idivn") == 0 ||
                  strcmp(op, "imodn") == 0 || strcmp(op, "inegn") == 0;
    if (!native) {
        j3_fail(f, f->current);
        return;
    }
    load_slot(f, a, "x0");
    if (unary) {
        fputs("\tneg x0, x0\n", f->out);
    } else {
        load_slot(f, b, "x1");
        if (strcmp(op, "iaddn") == 0) fputs("\tadd x0, x0, x1\n", f->out);
        else if (strcmp(op, "isubn") == 0) fputs("\tsub x0, x0, x1\n", f->out);
        else if (strcmp(op, "imuln") == 0) fputs("\tmul x0, x0, x1\n", f->out);
        else if (strcmp(op, "idivn") == 0) fputs("\tsdiv x0, x0, x1\n", f->out);
        else {
            fputs("\tsdiv x2, x0, x1\n\tmsub x0, x2, x1, x0\n", f->out);
        }
    }
    store_slot(f, lhs, "x0");
}

static const TomIrFunc *find_function(J3Func *f, const char *target) {
    for (size_t i = 0; i < f->module->nfuncs; i++)
        if (strcmp(f->module->funcs[i].name, target) == 0) return &f->module->funcs[i];
    return NULL;
}

static bool call_signature_matches(const TomIrFunc *target, size_t nargs) {
    J3Func signature;
    memset(&signature, 0, sizeof signature);
    signature.func = target;
    signature.entry = "";
    signature.current = target->header;
    if (!parse_header(&signature)) return false;
    return signature.nparams == nargs;
}

static void emit_call(J3Func *f, const char *lhs, const char *rhs) {
    const char *p = rhs + 5; /* « call » */
    skip_ws(&p);
    if (*p != '@') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    const char *start = p;
    while (name_char(*p)) p++;
    size_t target_len = (size_t)(p - start);
    if (target_len == 0 || target_len >= J3_TARGET_CAP || *p != '(') {
        j3_fail(f, f->current);
        return;
    }
    char target[J3_TARGET_CAP];
    memcpy(target, start, target_len);
    target[target_len] = '\0';
    const TomIrFunc *target_func = find_function(f, target);
    if (!target_func) {
        j3_fail(f, "appel direct hors des fonctions TOM du socle J3");
        return;
    }
    p++;
    skip_ws(&p);
    char args[J3_MAX_PARAMS][J3_NAME_CAP];
    size_t nargs = 0;
    if (*p != ')') {
        while (!f->bad) {
            if (nargs >= J3_MAX_PARAMS) {
                j3_fail(f, "plus de huit arguments dans un appel J3");
                return;
            }
            if (!parse_name(&p, args[nargs])) {
                j3_fail(f, f->current);
                return;
            }
            nargs++;
            skip_ws(&p);
            if (*p == ',') {
                p++;
                skip_ws(&p);
                continue;
            }
            if (*p == ')') break;
            j3_fail(f, f->current);
            return;
        }
    }
    if (*p != ')') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    long line = 0, col = 0;
    if (!parse_colon_type(&p, "Int") || !parse_position(&p, &line, &col, true)) {
        j3_fail(f, f->current);
        return;
    }
    if (!call_signature_matches(target_func, nargs)) {
        j3_fail(f, "arité ou signature Int invalide dans un appel J3");
        return;
    }
    static const char *const arg_regs[J3_MAX_PARAMS] = {
        "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7"
    };
    for (size_t i = 0; i < nargs; i++) load_slot(f, args[i], arg_regs[i]);
    fprintf(f->out, "\tbl _%s\n", target);
    store_slot(f, lhs, "x0");
}

static bool parse_bool_result(const char **p) {
    skip_ws(p);
    if (strncmp(*p, "->", 2) != 0) return false;
    *p += 2;
    if (!parse_word(p, "Bool")) return false;
    return at_end(*p);
}

static void emit_comparison(J3Func *f, const char *lhs, const char *rhs, bool equality) {
    const char *p = rhs + (equality ? 2 : 3);
    skip_ws(&p);
    char cop[3] = "eq";
    if (!equality) {
        const char *start = p;
        while (*p == 'l' || *p == 't' || *p == 'e' || *p == 'g') p++;
        size_t n = (size_t)(p - start);
        if (n != 2) {
            j3_fail(f, f->current);
            return;
        }
        memcpy(cop, start, 2);
        cop[2] = '\0';
        if (strcmp(cop, "lt") && strcmp(cop, "le") && strcmp(cop, "gt") && strcmp(cop, "ge")) {
            j3_fail(f, f->current);
            return;
        }
        skip_ws(&p);
    }
    char a[J3_NAME_CAP], b[J3_NAME_CAP];
    if (!parse_name(&p, a)) {
        j3_fail(f, f->current);
        return;
    }
    skip_ws(&p);
    if (*p != ',') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    skip_ws(&p);
    if (!parse_name(&p, b)) {
        j3_fail(f, f->current);
        return;
    }
    skip_ws(&p);
    if (*p != ':') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    bool bool_operands = false;
    if (parse_word(&p, "Int")) bool_operands = false;
    else if (parse_word(&p, "Bool")) bool_operands = true;
    else {
        j3_fail(f, "comparaison J3 limitée à Int et Bool");
        return;
    }
    if (!parse_bool_result(&p) || (!equality && bool_operands)) {
        j3_fail(f, "cmp ordonné limité à Int ; eq accepte Int et Bool");
        return;
    }
    load_slot(f, a, "x0");
    load_slot(f, b, "x1");
    fprintf(f->out, "\tcmp x0, x1\n\tcset x0, %s\n", cop);
    store_slot(f, lhs, "x0");
}

static void emit_not(J3Func *f, const char *lhs, const char *rhs) {
    const char *p = rhs + 3;
    skip_ws(&p);
    char a[J3_NAME_CAP];
    if (!parse_name(&p, a) || !parse_colon_type(&p, "Bool") || !at_end(p)) {
        j3_fail(f, f->current);
        return;
    }
    load_slot(f, a, "x0");
    fputs("\tcmp x0, #0\n\tcset x0, eq\n", f->out);
    store_slot(f, lhs, "x0");
}

static void emit_const(J3Func *f, const char *lhs, const char *rhs) {
    const char *p = rhs + 6;
    skip_ws(&p);
    const char *start = p;
    while (*p && *p != ' ' && *p != '\t') p++;
    size_t n = (size_t)(p - start);
    if (n == 0 || n >= J3_NAME_CAP) {
        j3_fail(f, f->current);
        return;
    }
    char token[J3_NAME_CAP];
    memcpy(token, start, n);
    token[n] = '\0';
    skip_ws(&p);
    if (*p != ':') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    skip_ws(&p);
    uint64_t value = 0;
    if (strncmp(p, "Int", 3) == 0 && !name_char(p[3])) {
        char *end = NULL;
        errno = 0;
        long long parsed = strtoll(token, &end, 10);
        if (errno || end == token || *end != '\0') {
            j3_fail(f, f->current);
            return;
        }
        value = (uint64_t)(int64_t)parsed;
        p += 3;
    } else if (strncmp(p, "Bool", 4) == 0 && !name_char(p[4])) {
        if (strcmp(token, "true") == 0) value = 1;
        else if (strcmp(token, "false") == 0) value = 0;
        else {
            j3_fail(f, f->current);
            return;
        }
        p += 4;
    } else {
        j3_fail(f, "constante J3 limitée à Int et Bool");
        return;
    }
    if (!at_end(p)) {
        j3_fail(f, f->current);
        return;
    }
    emit_mov_imm(f->out, "x0", value, 64);
    store_slot(f, lhs, "x0");
}

static void emit_load(J3Func *f, const char *lhs, const char *rhs) {
    const char *p = rhs + 4;
    skip_ws(&p);
    char src[J3_NAME_CAP];
    if (!parse_name(&p, src)) {
        j3_fail(f, f->current);
        return;
    }
    skip_ws(&p);
    if (*p != ':') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    skip_ws(&p);
    if (strncmp(p, "Int", 3) == 0 && !name_char(p[3])) p += 3;
    else if (strncmp(p, "Bool", 4) == 0 && !name_char(p[4])) p += 4;
    else {
        j3_fail(f, "load J3 limité à Int et Bool");
        return;
    }
    if (!at_end(p)) {
        j3_fail(f, f->current);
        return;
    }
    load_slot(f, src, "x0");
    store_slot(f, lhs, "x0");
}

static void emit_store(J3Func *f, const char *rhs) {
    const char *p = rhs + 5;
    skip_ws(&p);
    char dst[J3_NAME_CAP], src[J3_NAME_CAP];
    if (!parse_name(&p, dst)) {
        j3_fail(f, f->current);
        return;
    }
    skip_ws(&p);
    if (*p != ',') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    skip_ws(&p);
    if (!parse_name(&p, src) || !at_end(p)) {
        j3_fail(f, f->current);
        return;
    }
    load_slot(f, src, "x0");
    store_slot(f, dst, "x0");
}

static void emit_br(J3Func *f, const char *rhs) {
    const char *p = rhs + 2;
    skip_ws(&p);
    if (strncmp(p, "->", 2) != 0) {
        j3_fail(f, f->current);
        return;
    }
    p += 2;
    skip_ws(&p);
    char label[J3_NAME_CAP];
    size_t target = 0;
    if (!parse_label(&p, label) || !at_end(p) || !block_index_of(f, label, &target)) {
        j3_fail(f, f->current);
        return;
    }
    emit_branch(f->out, "b", f->func_index, target);
}

static void emit_cbr(J3Func *f, const char *rhs) {
    const char *p = rhs + 3;
    skip_ws(&p);
    char cond[J3_NAME_CAP], yes[J3_NAME_CAP], no[J3_NAME_CAP];
    if (!parse_name(&p, cond)) {
        j3_fail(f, f->current);
        return;
    }
    skip_ws(&p);
    if (strncmp(p, "->", 2) != 0) {
        j3_fail(f, f->current);
        return;
    }
    p += 2;
    skip_ws(&p);
    if (!parse_label(&p, yes)) {
        j3_fail(f, f->current);
        return;
    }
    skip_ws(&p);
    if (*p != ',') {
        j3_fail(f, f->current);
        return;
    }
    p++;
    skip_ws(&p);
    size_t yes_index = 0, no_index = 0;
    if (!parse_label(&p, no) || !at_end(p) || !block_index_of(f, yes, &yes_index) ||
        !block_index_of(f, no, &no_index)) {
        j3_fail(f, f->current);
        return;
    }
    load_slot(f, cond, "x0");
    /* cbz a une portée d'environ 1 Mio : il ne vise que ce trampoline
     * local. Les blocs lointains sont atteints par b (portée ±128 Mio). */
    size_t skip = f->cbr_index++;
    fprintf(f->out, "\tcbz x0, Ltom_j3_skip_f%zu_c%zu\n", f->func_index, skip);
    emit_branch(f->out, "b", f->func_index, yes_index);
    fprintf(f->out, "Ltom_j3_skip_f%zu_c%zu:\n", f->func_index, skip);
    emit_branch(f->out, "b", f->func_index, no_index);
}

static void emit_return(J3Func *f, const char *rhs) {
    const char *p = rhs + 3;
    skip_ws(&p);
    char value[J3_NAME_CAP];
    if (!parse_name(&p, value) || !at_end(p)) {
        j3_fail(f, "ret J3 limité à une valeur Int");
        return;
    }
    load_slot(f, value, "x0");
    frame_epilogue(f->out, f->locals);
}

static void emit_unreachable(J3Func *f, const char *rhs) {
    const char *p = rhs + 11;
    long line = 0, col = 0;
    if (!parse_position(&p, &line, &col, true)) {
        j3_fail(f, f->current);
        return;
    }
    emit_mov_imm(f->out, "w0", (uint64_t)(uint32_t)line, 32);
    emit_mov_imm(f->out, "w1", (uint64_t)(uint32_t)col, 32);
    fputs("\tbl _tom_rt_unreachable\n\tbrk #0\n", f->out);
}

static bool arithmetic_op(const char *rhs, size_t len) {
    static const char *const ops[] = {
        "iadd", "isub", "imul", "idiv", "imod", "ineg",
        "iaddn", "isubn", "imuln", "idivn", "imodn", "inegn"
    };
    for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
        if (strlen(ops[i]) == len && strncmp(rhs, ops[i], len) == 0) return true;
    return false;
}

static void emit_instr(J3Func *f, const char *text) {
    f->current = text;
    const char *eq = strstr(text, " = ");
    const char *rhs = text;
    char lhs[J3_NAME_CAP] = "";
    if (eq && text[0] == '%') {
        size_t n = (size_t)(eq - text);
        if (n >= sizeof lhs) {
            j3_fail(f, text);
            return;
        }
        memcpy(lhs, text, n);
        lhs[n] = '\0';
        rhs = eq + 3;
    }

    if (strncmp(rhs, "alloc ", 6) == 0) {
        if (!lhs[0] || (strcmp(rhs, "alloc : Int") != 0 &&
                        strcmp(rhs, "alloc : Bool") != 0)) j3_fail(f, text);
        return;
    }
    if (strncmp(rhs, "store ", 6) == 0) {
        if (lhs[0]) j3_fail(f, text);
        else emit_store(f, rhs);
        return;
    }
    if (strncmp(rhs, "load ", 5) == 0) {
        if (!lhs[0]) j3_fail(f, text);
        else emit_load(f, lhs, rhs);
        return;
    }
    if (strncmp(rhs, "const ", 6) == 0) {
        if (!lhs[0]) j3_fail(f, text);
        else emit_const(f, lhs, rhs);
        return;
    }
    if (strncmp(rhs, "call ", 5) == 0) {
        if (!lhs[0]) j3_fail(f, text);
        else emit_call(f, lhs, rhs);
        return;
    }
    if (strncmp(rhs, "cmp ", 4) == 0) {
        if (!lhs[0]) j3_fail(f, text);
        else emit_comparison(f, lhs, rhs, false);
        return;
    }
    if (strncmp(rhs, "eq ", 3) == 0) {
        if (!lhs[0]) j3_fail(f, text);
        else emit_comparison(f, lhs, rhs, true);
        return;
    }
    if (strncmp(rhs, "not ", 4) == 0) {
        if (!lhs[0]) j3_fail(f, text);
        else emit_not(f, lhs, rhs);
        return;
    }
    if (strncmp(rhs, "br ", 3) == 0) {
        if (lhs[0]) j3_fail(f, text);
        else emit_br(f, rhs);
        return;
    }
    if (strncmp(rhs, "cbr ", 4) == 0) {
        if (lhs[0]) j3_fail(f, text);
        else emit_cbr(f, rhs);
        return;
    }
    if (strncmp(rhs, "ret ", 4) == 0) {
        if (lhs[0]) j3_fail(f, text);
        else emit_return(f, rhs);
        return;
    }
    if (strncmp(rhs, "unreachable", 11) == 0) {
        if (lhs[0]) j3_fail(f, text);
        else emit_unreachable(f, rhs);
        return;
    }
    const char *space = strchr(rhs, ' ');
    if (lhs[0] && space && arithmetic_op(rhs, (size_t)(space - rhs))) {
        emit_arithmetic(f, lhs, rhs, (size_t)(space - rhs));
        return;
    }
    j3_fail(f, text);
}

static const char *emit_function(FILE *out, const TomIrModule *m, size_t func_index) {
    J3Func f;
    memset(&f, 0, sizeof f);
    f.out = out;
    f.module = m;
    f.func = &m->funcs[func_index];
    f.entry = m->entry;
    f.func_index = func_index;

    scan_names(&f, f.func->header);
    for (size_t b = 0; b < f.func->nblocks && !f.bad; b++) {
        for (size_t j = 0; j < f.func->blocks[b].count && !f.bad; j++)
            scan_names(&f, f.func->blocks[b].instrs[j].text);
    }
    if (f.bad) return f.bad;
    if (!parse_header(&f)) return f.bad;
    emit_prologue_and_params(&f);
    for (size_t b = 0; b < f.func->nblocks && !f.bad; b++) {
        block_label(out, func_index, b);
        fputs(":\n", out);
        for (size_t j = 0; j < f.func->blocks[b].count && !f.bad; j++)
            emit_instr(&f, f.func->blocks[b].instrs[j].text);
    }
    return f.bad;
}

static void emit_source_path(FILE *out, const char *path) {
    fputs("\n\t.section __TEXT,__const\n_tom_j3_source_path:\n", out);
    size_t len = strlen(path);
    for (size_t i = 0; i <= len; i++) {
        if (i % 16 == 0) fputs("\t.byte ", out);
        fprintf(out, "%u", (unsigned)(unsigned char)path[i]);
        if (i % 16 == 15 || i == len) fputc('\n', out);
        else fputs(", ", out);
    }
}

static void emit_c_main(FILE *out, const TomIrModule *m, const char *source_path,
                        int main_line, int main_col) {
    fprintf(out, "\n\t.globl _main\n\t.p2align 2\n_main:\n");
    frame_prologue(out, 0);
    fputs("\tadrp x2, _tom_j3_source_path@PAGE\n"
          "\tadd x2, x2, _tom_j3_source_path@PAGEOFF\n"
          "\tbl _tom_rt_init\n", out);
    fprintf(out, "\tbl _%s\n", m->entry);
    emit_mov_imm(out, "w1", (uint64_t)(uint32_t)main_line, 32);
    emit_mov_imm(out, "w2", (uint64_t)(uint32_t)main_col, 32);
    fputs("\tbl _tom_rt_exit_code\n", out);
    frame_epilogue(out, 0);
    emit_source_path(out, source_path);
    fputs("\n.subsections_via_symbols\n", out);
}

bool tom_nativegen_arm64(FILE *out, const TomIrModule *m, const char *source_path,
                         int main_line, int main_col) {
    if (!out || !m || !source_path || !m->entry || m->nfuncs == 0 ||
        main_line < 0 || main_col < 0) return false;
    const char *bad = NULL;
    if (m->ntypes || m->nexterns || m->nexports)
        bad = "types utilisateur, externs et exports hors du socle J3";

    fprintf(out, "# TOM — assembleur arm64 macOS produit par le backend natif (J3)\n"
                 "# source : %s\n\n\t.section __TEXT,__text,regular,pure_instructions\n",
            m->source_name ? m->source_name : source_path);
    for (size_t i = 0; i < m->nfuncs && !bad; i++) bad = emit_function(out, m, i);
    if (!bad) emit_c_main(out, m, source_path, main_line, main_col);
    if (bad && getenv("TOM_NATIVEGEN_DEBUG"))
        fprintf(stderr, "[nativegen_arm64] échec sur : %s\n", bad);
    return bad == NULL;
}
