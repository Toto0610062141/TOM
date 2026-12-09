#include "codegen.h"

#include <stdint.h>
#include <string.h>

typedef struct {
    FILE *out;
    const TomAst *ast;
    const TomResolution *res;
    const TomTypes *ty;
    int ind;
    unsigned tmp;
    TomType ret; /* type de retour de la fonction courante (pour ?) */
} Gen;

/* Nom C d'un type. Option et Result : structures générées (emit_types). */
static const char *ctype(TomType t) {
    static char buf[8][256];
    static int k;
    switch (t) {
    case TOM_TY_INT: return "int64_t";
    case TOM_TY_UINT: return "uint64_t";
    case TOM_TY_FLOAT: return "double";
    case TOM_TY_BOOL: return "bool";
    case TOM_TY_STRING: return "tom_str";
    case TOM_TY_UNIT: return "tom_unit";
    case TOM_TY_IOERROR: return "tom_ioerror";
    case TOM_TY_PARSEERROR: return "tom_parseerror";
    case TOM_TY_ERROR: return "int /* type invalide */";
    default: break;
    }
    char *b = buf[k++ % 8];
    snprintf(b, sizeof buf[0], "tom_%s", tom_type_mangle(t));
    return b;
}

/* Structures déjà définies par le runtime (résultats des fonctions du prélude). */
static bool predefined(TomType t) {
    const char *m = tom_type_mangle(t);
    return !strcmp(m, "res__unit__ioerror") || !strcmp(m, "res__str__ioerror") ||
           !strcmp(m, "res__int__parseerror") || !strcmp(m, "res__float__parseerror") ||
           !strcmp(m, "opt__str");
}

/* Une structure par Option/Result utilisé, dans l'ordre de création : les
 * arguments d'un type sont toujours créés avant lui. Les autres kinds
 * (Array, types utilisateur, paramètres de type) sont ignorés ici : leurs
 * structures C relèvent du codegen 0.3 (agent codegen). */
static void emit_types(FILE *out) {
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        if (predefined(t)) continue;
        TomTypeKind k = tom_type_kind(t);
        if (k != TOM_TYK_OPTION && k != TOM_TYK_RESULT) continue;
        if (k == TOM_TYK_OPTION)
            fprintf(out, "typedef struct { bool some; %s value; } %s; /* %s */\n",
                    ctype(tom_type_arg(t, 0)), ctype(t), tom_type_name(t));
        else
            fprintf(out, "typedef struct { bool ok; %s value; %s error; } %s; /* %s */\n",
                    ctype(tom_type_arg(t, 0)), ctype(tom_type_arg(t, 1)), ctype(t),
                    tom_type_name(t));
    }
}

static void line(Gen *g) {
    for (int i = 0; i < g->ind; i++) fputs("    ", g->out);
}

/* Littéral de chaîne C : ASCII imprimable tel quel, le reste en octal ;
 * « ? » échappé (trigraphes possibles en C11 strict). */
static void c_string(FILE *out, const char *s, size_t n) {
    fputc('"', out);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\' || c == '?') fprintf(out, "\\%c", c);
        else if (c >= 0x20 && c < 0x7F) fputc(c, out);
        else fprintf(out, "\\%03o", c);
    }
    fputc('"', out);
}

static void var_name(Gen *g, const TomSymbol *s) {
    fprintf(g->out, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
}

static TomType type_of(const Gen *g, const TomNode *n) { return g->ty->node_type[n->id]; }

static unsigned new_tmp(Gen *g, TomType t) {
    unsigned k = g->tmp++;
    line(g);
    fprintf(g->out, "%s t%u = ", ctype(t), k);
    return k;
}

#define POS(n) (int)(n)->span.line, (int)(n)->span.column

static unsigned expr(Gen *g, const TomNode *e);

static const char *arith_fn(TomTokenKind op) {
    switch (op) {
    case TOM_TK_PLUS: case TOM_TK_PLUS_ASSIGN: return "add";
    case TOM_TK_MINUS: case TOM_TK_MINUS_ASSIGN: return "sub";
    case TOM_TK_STAR: case TOM_TK_STAR_ASSIGN: return "mul";
    case TOM_TK_SLASH: case TOM_TK_SLASH_ASSIGN: return "div";
    case TOM_TK_PERCENT: return "mod";
    default: return "?";
    }
}

static char arith_c(TomTokenKind op) {
    switch (op) {
    case TOM_TK_PLUS: case TOM_TK_PLUS_ASSIGN: return '+';
    case TOM_TK_MINUS: case TOM_TK_MINUS_ASSIGN: return '-';
    case TOM_TK_STAR: case TOM_TK_STAR_ASSIGN: return '*';
    default: return '/';
    }
}

/* Écrit « a OP b » pour une opération arithmétique de type t. */
static void arith(Gen *g, TomType t, TomTokenKind op, const char *a, const char *b, const TomNode *at) {
    if (t == TOM_TY_FLOAT)
        fprintf(g->out, "%s %c %s", a, arith_c(op), b);
    else
        fprintf(g->out, "tom_%s_%s(%s, %s, %d, %d)", arith_fn(op), t == TOM_TY_INT ? "i64" : "u64",
                a, b, POS(at));
}

static unsigned call(Gen *g, const TomNode *e) {
    unsigned args[64];
    size_t n = e->list.count < 64 ? e->list.count : 64;
    for (size_t i = 0; i < n; i++) args[i] = expr(g, e->list.items[i]);
    const TomSymbol *s = tom_symbol_of(g->res, e->a);
    unsigned k = new_tmp(g, type_of(g, e));
    if (s->kind == TOM_SYM_CTOR) {
        const char *ct = ctype(type_of(g, e));
        switch (s->ctor) {
        case TOM_C_SOME: fprintf(g->out, "(%s){ .some = true, .value = t%u };\n", ct, args[0]); break;
        case TOM_C_OK: fprintf(g->out, "(%s){ .ok = true, .value = t%u };\n", ct, args[0]); break;
        case TOM_C_ERR: fprintf(g->out, "(%s){ .ok = false, .error = t%u };\n", ct, args[0]); break;
        case TOM_C_NONE: case TOM_C__COUNT: break;
        }
        return k;
    }
    if (s->kind == TOM_SYM_BUILTIN) {
        switch (s->builtin) {
        case TOM_B_TO_STRING: fprintf(g->out, "tom_b_to_string(t%u);\n", args[0]); break;
        case TOM_B_ASSERT:
            fprintf(g->out, "tom_b_assert(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_STDOUT_WRITE: fprintf(g->out, "tom_b_stdout_write(t%u);\n", args[0]); break;
        case TOM_B_ABS: fprintf(g->out, "tom_b_abs(t%u, %d, %d);\n", args[0], POS(e)); break;
        case TOM_B_SQRT: fprintf(g->out, "sqrt(t%u);\n", args[0]); break;
        case TOM_B_SIN: fprintf(g->out, "sin(t%u);\n", args[0]); break;
        case TOM_B_COS: fprintf(g->out, "cos(t%u);\n", args[0]); break;
        case TOM_B_LOG: fprintf(g->out, "log(t%u);\n", args[0]); break;
        case TOM_B_POW: fprintf(g->out, "pow(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_STDIN_READ_LINE: fputs("tom_b_stdin_read_line();\n", g->out); break;
        case TOM_B_PARSE_INT: fprintf(g->out, "tom_b_parse_int(t%u);\n", args[0]); break;
        case TOM_B_ARG_COUNT: fputs("tom_b_arg_count();\n", g->out); break;
        case TOM_B_ARG: fprintf(g->out, "tom_b_arg(t%u);\n", args[0]); break;
        case TOM_B_RANDOM_INT:
            fprintf(g->out, "tom_b_random_int(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_MIN: fprintf(g->out, "tom_b_min(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_MAX: fprintf(g->out, "tom_b_max(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_INT_TO_FLOAT: fprintf(g->out, "tom_b_int_to_float(t%u);\n", args[0]); break;
        case TOM_B_FLOAT_TO_INT:
            fprintf(g->out, "tom_b_float_to_int(t%u, %d, %d);\n", args[0], POS(e));
            break;
        case TOM_B_INT_TO_UINT:
            fprintf(g->out, "tom_b_int_to_uint(t%u, %d, %d);\n", args[0], POS(e));
            break;
        case TOM_B_UINT_TO_INT:
            fprintf(g->out, "tom_b_uint_to_int(t%u, %d, %d);\n", args[0], POS(e));
            break;
        case TOM_B_FLOAT_TO_STRING: fprintf(g->out, "tom_b_float_to_string(t%u);\n", args[0]); break;
        case TOM_B_UINT_TO_STRING: fprintf(g->out, "tom_b_uint_to_string(t%u);\n", args[0]); break;
        case TOM_B_BOOL_TO_STRING: fprintf(g->out, "tom_b_bool_to_string(t%u);\n", args[0]); break;
        case TOM_B_CONCAT: fprintf(g->out, "tom_b_concat(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BYTE_LEN: fprintf(g->out, "tom_b_byte_len(t%u);\n", args[0]); break;
        case TOM_B_PARSE_FLOAT: fprintf(g->out, "tom_b_parse_float(t%u);\n", args[0]); break;
        case TOM_B_BIT_AND: fprintf(g->out, "tom_b_bit_and(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BIT_OR: fprintf(g->out, "tom_b_bit_or(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BIT_XOR: fprintf(g->out, "tom_b_bit_xor(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BIT_NOT: fprintf(g->out, "tom_b_bit_not(t%u);\n", args[0]); break;
        case TOM_B_SHL:
            fprintf(g->out, "tom_b_shl(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_SHR:
            fprintf(g->out, "tom_b_shr(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        /* 0.3 (DR-06) : garde de compilation — les fonctions runtime
         * tom_b_array_* sont à fournir par l'agent codegen ; en attendant,
         * le C généré ne lie pas (comme les types utilisateur). */
        case TOM_B_ARRAY_NEW: fputs("tom_b_array_new();\n", g->out); break;
        case TOM_B_ARRAY_LEN: fprintf(g->out, "tom_b_array_len(t%u);\n", args[0]); break;
        case TOM_B_ARRAY_PUSH:
            fprintf(g->out, "tom_b_array_push(t%u, t%u);\n", args[0], args[1]);
            break;
        case TOM_B__COUNT: break;
        }
        return k;
    }
    fprintf(g->out, "tom_f_%.*s(", (int)s->name_len, s->name);
    for (size_t i = 0; i < n; i++) fprintf(g->out, "%st%u", i ? ", " : "", args[i]);
    fputs(");\n", g->out);
    return k;
}

static unsigned expr(Gen *g, const TomNode *e) {
    TomType t = type_of(g, e);
    unsigned k;
    switch (e->kind) {
    case TOM_N_INT:
        k = new_tmp(g, t);
        fprintf(g->out, t == TOM_TY_UINT ? "UINT64_C(%llu);\n" : "INT64_C(%llu);\n",
                (unsigned long long)e->token->int_value);
        return k;
    case TOM_N_FLOAT:
        k = new_tmp(g, t);
        fprintf(g->out, "%a;\n", e->token->float_value);
        return k;
    case TOM_N_STRING:
        k = new_tmp(g, t);
        fputs("TOM_STR(", g->out);
        c_string(g->out, e->token->str_value, e->token->str_len);
        fprintf(g->out, ", %zu);\n", e->token->str_len);
        return k;
    case TOM_N_BOOL:
        k = new_tmp(g, t);
        fputs(e->bool_value ? "true;\n" : "false;\n", g->out);
        return k;
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(g->res, e);
        k = new_tmp(g, t);
        if (s->kind == TOM_SYM_CTOR) fprintf(g->out, "(%s){ .some = false };\n", ctype(t)); /* None */
        else { var_name(g, s); fputs(";\n", g->out); }
        return k;
    }
    case TOM_N_TRY: {
        unsigned a = expr(g, e->a);
        TomType ot = type_of(g, e->a);
        line(g);
        if (tom_type_kind(ot) == TOM_TYK_OPTION)
            fprintf(g->out, "if (!t%u.some) return (%s){ .some = false };\n", a, ctype(g->ret));
        else
            fprintf(g->out, "if (!t%u.ok) return (%s){ .ok = false, .error = t%u.error };\n", a,
                    ctype(g->ret), a);
        k = new_tmp(g, t);
        fprintf(g->out, "t%u.value;\n", a);
        return k;
    }
    case TOM_N_UNARY: {
        if (g->ty->neg_literal[e->id]) {
            uint64_t v = e->a->token->int_value;
            k = new_tmp(g, t);
            if (v == (uint64_t)INT64_MAX + 1u) fputs("INT64_MIN;\n", g->out);
            else fprintf(g->out, "-INT64_C(%llu);\n", (unsigned long long)v);
            return k;
        }
        unsigned a = expr(g, e->a);
        k = new_tmp(g, t);
        if (e->op == TOM_TK_KW_NOT) fprintf(g->out, "!t%u;\n", a);
        else if (t == TOM_TY_FLOAT) fprintf(g->out, "-t%u;\n", a);
        else fprintf(g->out, "tom_neg_i64(t%u, %d, %d);\n", a, POS(e));
        return k;
    }
    case TOM_N_BINARY: {
        TomTokenKind op = e->op;
        if (op == TOM_TK_KW_AND || op == TOM_TK_KW_OR) {
            unsigned a = expr(g, e->a);
            k = new_tmp(g, TOM_TY_BOOL);
            fprintf(g->out, "t%u;\n", a);
            line(g);
            fprintf(g->out, "if (%st%u) {\n", op == TOM_TK_KW_AND ? "" : "!", k);
            g->ind++;
            unsigned b = expr(g, e->b);
            line(g);
            fprintf(g->out, "t%u = t%u;\n", k, b);
            g->ind--;
            line(g);
            fputs("}\n", g->out);
            return k;
        }
        unsigned a = expr(g, e->a), b = expr(g, e->b);
        TomType ot = type_of(g, e->a);
        char sa[16], sb[16];
        snprintf(sa, sizeof sa, "t%u", a);
        snprintf(sb, sizeof sb, "t%u", b);
        k = new_tmp(g, t);
        switch (op) {
        case TOM_TK_EQ:
        case TOM_TK_NE:
            if (ot == TOM_TY_STRING)
                fprintf(g->out, "%stom_str_eq(%s, %s);\n", op == TOM_TK_NE ? "!" : "", sa, sb);
            else
                fprintf(g->out, "%s %s %s;\n", sa, op == TOM_TK_EQ ? "==" : "!=", sb);
            break;
        case TOM_TK_LT: case TOM_TK_LE: case TOM_TK_GT: case TOM_TK_GE:
            fprintf(g->out, "%s %s %s;\n", sa, tom_token_kind_text(op), sb);
            break;
        default:
            arith(g, t, op, sa, sb, e);
            fputs(";\n", g->out);
            break;
        }
        return k;
    }
    case TOM_N_CALL: return call(g, e);
    default:
        /* Inatteignable : le typage refuse les autres constructions en 0.1. */
        k = new_tmp(g, TOM_TY_INT);
        fputs("0; /* construction non supportée */\n", g->out);
        return k;
    }
}

static void stmts(Gen *g, const TomNodeList *l);

static void open_block(Gen *g) {
    fputs("{\n", g->out);
    g->ind++;
}

static void close_block(Gen *g) {
    g->ind--;
    line(g);
    fputs("}", g->out);
}

static void gen_if(Gen *g, const TomNode *n, size_t i) {
    const TomNode *br = n->list.items[i];
    unsigned c = expr(g, br->a);
    line(g);
    fprintf(g->out, "if (t%u) ", c);
    open_block(g);
    stmts(g, &br->list);
    close_block(g);
    if (i + 1 < n->list.count) {
        fputs(" else ", g->out);
        open_block(g);
        gen_if(g, n, i + 1);
        close_block(g);
    } else if (n->has_else) {
        fputs(" else ", g->out);
        open_block(g);
        stmts(g, &n->list2);
        close_block(g);
    }
    fputc('\n', g->out);
}

static void stmt(Gen *g, const TomNode *n) {
    line(g);
    fprintf(g->out, "/* %u:%u */\n", (unsigned)n->span.line, (unsigned)n->span.column);
    switch (n->kind) {
    case TOM_N_LET: {
        unsigned v = expr(g, n->b);
        line(g);
        fprintf(g->out, "%s ", ctype(type_of(g, n)));
        var_name(g, tom_symbol_of(g->res, n));
        fprintf(g->out, " = t%u;\n", v);
        break;
    }
    case TOM_N_ASSIGN: {
        const TomSymbol *s = tom_symbol_of(g->res, n->a);
        TomType t = type_of(g, n->a);
        unsigned v = expr(g, n->b);
        char var[160], val[16];
        snprintf(var, sizeof var, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
        snprintf(val, sizeof val, "t%u", v);
        line(g);
        fprintf(g->out, "%s = ", var);
        if (n->op == TOM_TK_ASSIGN) fputs(val, g->out);
        else arith(g, t, n->op, var, val, n);
        fputs(";\n", g->out);
        break;
    }
    case TOM_N_RETURN:
        if (n->a) {
            unsigned v = expr(g, n->a);
            line(g);
            fprintf(g->out, "return t%u;\n", v);
        } else {
            line(g);
            fputs("return TOM_UNIT;\n", g->out);
        }
        break;
    case TOM_N_BREAK:
        line(g);
        fputs("break;\n", g->out);
        break;
    case TOM_N_CONTINUE:
        line(g);
        fputs("continue;\n", g->out);
        break;
    case TOM_N_EXPR_STMT: {
        unsigned v = expr(g, n->a);
        line(g);
        fprintf(g->out, "(void)t%u;\n", v);
        break;
    }
    case TOM_N_IF: gen_if(g, n, 0); break;
    case TOM_N_MATCH: {
        unsigned sv = expr(g, n->a);
        bool res = tom_type_kind(type_of(g, n->a)) == TOM_TYK_RESULT;
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *arm = n->list.items[i];
            const char *cond;
            const char *field = "value";
            if (arm->name_len == 1 && arm->name[0] == '_') cond = "1";
            else if (!res) cond = arm->name[0] == 'S' ? "" : "!";
            else {
                bool okarm = arm->name[0] == 'O';
                cond = okarm ? "" : "!";
                if (!okarm) field = "error";
            }
            if (i == 0) line(g);
            else fputs(" else ", g->out);
            if (cond[0] == '1') fputs("if (1) ", g->out);
            else fprintf(g->out, "if (%st%u.%s) ", cond, sv, res ? "ok" : "some");
            open_block(g);
            if (arm->a && !(arm->a->name_len == 1 && arm->a->name[0] == '_')) {
                line(g);
                fprintf(g->out, "%s ", ctype(type_of(g, arm->a)));
                var_name(g, tom_symbol_of(g->res, arm->a));
                fprintf(g->out, " = t%u.%s;\n", sv, field);
            }
            stmts(g, &arm->list);
            close_block(g);
        }
        fputc('\n', g->out);
        break;
    }
    case TOM_N_WHILE: {
        line(g);
        fputs("for (;;) ", g->out);
        open_block(g);
        unsigned c = expr(g, n->a);
        line(g);
        fprintf(g->out, "if (!t%u) break;\n", c);
        stmts(g, &n->list);
        close_block(g);
        fputc('\n', g->out);
        break;
    }
    default: break;
    }
}

static void stmts(Gen *g, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) stmt(g, l->items[i]);
}

static void signature(Gen *g, const TomNode *f) {
    fprintf(g->out, "static %s tom_f_%.*s(", ctype(g->ty->fn_ret[f->id]), (int)f->name_len, f->name);
    if (f->list.count == 0) fputs("void", g->out);
    for (size_t i = 0; i < f->list.count; i++) {
        const TomNode *p = f->list.items[i];
        fprintf(g->out, "%s%s ", i ? ", " : "", ctype(type_of(g, p)));
        var_name(g, tom_symbol_of(g->res, p));
    }
    fputc(')', g->out);
}

void tom_codegen_c11(FILE *out, const TomAst *ast, const TomResolution *res,
                     const TomTypes *types, const char *source_name, const char *runtime_src) {
    Gen g = {out, ast, res, types, 0, 0, TOM_TY_UNIT};
    fputs("/* Produit par tomc 0.1 (backend C11). Ne pas modifier : régénérer depuis ", out);
    fputs("le source TOM. */\n", out);
    fputs(runtime_src, out);
    fputs("\n/* ---- types Option et Result du programme ---- */\n", out);
    emit_types(out);
    fputs("\n/* ---- programme ---- */\n\n", out);
    const TomNodeList *fns = &ast->root->list;
    /* Seuls les TOM_N_FUNC sont des fonctions : les déclarations de types
     * (TOM_N_TYPE_DECL) n'ont pas de signature à émettre (garde 0.3 ; le
     * codegen des types utilisateur relève de l'agent codegen). */
    for (size_t i = 0; i < fns->count; i++) {
        if (fns->items[i]->kind != TOM_N_FUNC) continue;
        signature(&g, fns->items[i]);
        fputs(";\n", out);
    }
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_FUNC) continue;
        g.tmp = 0;
        g.ret = types->fn_ret[f->id];
        fprintf(out, "\n/* def %.*s — %s:%u */\n", (int)f->name_len, f->name, source_name,
                (unsigned)f->span.line);
        signature(&g, f);
        fputc(' ', out);
        open_block(&g);
        stmts(&g, &f->list2);
        line(&g);
        if (types->fn_ret[f->id] == TOM_TY_UNIT) fputs("return TOM_UNIT;\n", out);
        else fprintf(out, "tom_rt_unreachable(%d, %d);\n", POS(f));
        close_block(&g);
        fputc('\n', out);
    }
    fputs("\nint main(int argc, char **argv) {\n    tom_rt_init(argc, argv, ", out);
    c_string(out, source_name, strlen(source_name));
    fputs(");\n", out);
    fprintf(out, "    int64_t r = tom_f_main();\n    return tom_rt_exit_code(r, %d, %d);\n}\n",
            POS(res->main_fn));
}
