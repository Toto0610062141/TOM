#include "prelude.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Table des types internés                                            */

typedef struct {
    TomTypeKind kind;
    TomType a, b;
    char *name;
    char *mangle;
} TypeEntry;

static TypeEntry *types;
static size_t ntypes, captypes;

static char *dup(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (!d) exit(70);
    memcpy(d, s, n);
    return d;
}

static void init_types(void) {
    if (types) return;
    static const char *const names[TOM_TY__BASE_COUNT] = {
        "<erreur>", "Int", "UInt", "Float", "Bool", "String", "Unit", "IoError", "ParseError"};
    static const char *const mangles[TOM_TY__BASE_COUNT] = {
        "err", "int", "uint", "float", "bool", "str", "unit", "ioerror", "parseerror"};
    captypes = 64;
    types = calloc(captypes, sizeof *types);
    if (!types) exit(70);
    for (size_t i = 0; i < TOM_TY__BASE_COUNT; i++) {
        types[i].kind = TOM_TYK_BASE;
        types[i].name = dup(names[i]);
        types[i].mangle = dup(mangles[i]);
    }
    ntypes = TOM_TY__BASE_COUNT;
}

static TomType intern(TomTypeKind kind, TomType a, TomType b) {
    init_types();
    for (size_t i = TOM_TY__BASE_COUNT; i < ntypes; i++)
        if (types[i].kind == kind && types[i].a == a && types[i].b == b) return (TomType)i;
    if (ntypes == captypes) {
        captypes *= 2;
        TypeEntry *nt = realloc(types, captypes * sizeof *types);
        if (!nt) exit(70);
        types = nt;
    }
    TypeEntry *e = &types[ntypes];
    memset(e, 0, sizeof *e);
    e->kind = kind;
    e->a = a;
    e->b = b;
    size_t n = strlen(types[a].name) + strlen(types[b].name) + strlen(types[a].mangle) +
               strlen(types[b].mangle) + 32;
    e->name = malloc(n);
    e->mangle = malloc(n);
    if (!e->name || !e->mangle) exit(70);
    if (kind == TOM_TYK_OPTION) {
        snprintf(e->name, n, "Option[%s]", types[a].name);
        snprintf(e->mangle, n, "opt__%s", types[a].mangle);
    } else {
        snprintf(e->name, n, "Result[%s, %s]", types[a].name, types[b].name);
        snprintf(e->mangle, n, "res__%s__%s", types[a].mangle, types[b].mangle);
    }
    return (TomType)ntypes++;
}

TomType tom_type_option(TomType elem) { return intern(TOM_TYK_OPTION, elem, 0); }
TomType tom_type_result(TomType ok, TomType err) { return intern(TOM_TYK_RESULT, ok, err); }

TomTypeKind tom_type_kind(TomType t) {
    init_types();
    return t < ntypes ? types[t].kind : TOM_TYK_BASE;
}

TomType tom_type_arg(TomType t, int i) {
    init_types();
    if (t >= ntypes || types[t].kind == TOM_TYK_BASE) return TOM_TY_ERROR;
    return i == 0 ? types[t].a : types[t].b;
}

const char *tom_type_name(TomType t) {
    init_types();
    return t < ntypes ? types[t].name : "?";
}

const char *tom_type_mangle(TomType t) {
    init_types();
    return t < ntypes ? types[t].mangle : "err";
}

size_t tom_type_count(void) {
    init_types();
    return ntypes;
}

static bool eq(const char *a, size_t n, const char *b) {
    return strlen(b) == n && memcmp(a, b, n) == 0;
}

int tom_type_lookup(const char *name, size_t len, TomType *out, int *arity) {
    static const struct { const char *n; TomType t; } usable[] = {
        {"Int", TOM_TY_INT},       {"UInt", TOM_TY_UINT},     {"Float", TOM_TY_FLOAT},
        {"Bool", TOM_TY_BOOL},     {"String", TOM_TY_STRING}, {"Unit", TOM_TY_UNIT},
        {"IoError", TOM_TY_IOERROR}, {"ParseError", TOM_TY_PARSEERROR},
    };
    static const char *const declared_only[] = {"Array", "Map", "Instant", "Duration"};
    for (size_t i = 0; i < sizeof usable / sizeof usable[0]; i++)
        if (eq(name, len, usable[i].n)) {
            *out = usable[i].t;
            return 1;
        }
    if (eq(name, len, "Option")) { *arity = 1; return 3; }
    if (eq(name, len, "Result")) { *arity = 2; return 3; }
    for (size_t i = 0; i < sizeof declared_only / sizeof declared_only[0]; i++)
        if (eq(name, len, declared_only[i])) return 2;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Prélude                                                             */

const char *const tom_ctor_names[TOM_C__COUNT] = {"Some", "None", "Ok", "Err"};

static TomBuiltin builtins[TOM_B__COUNT];
static bool builtins_ready;

static void def(TomBuiltinId id, const char *name, TomType ret, int np, TomType p0,
                TomType p1, bool pure) {
    builtins[id] = (TomBuiltin){name, ret, np, {p0, p1}, pure};
}

void tom_prelude_init(void) {
    if (builtins_ready) return;
    init_types();
    const TomType E = TOM_TY_ERROR;
    def(TOM_B_TO_STRING, "to_string", TOM_TY_STRING, 1, TOM_TY_INT, E, true);
    def(TOM_B_ASSERT, "assert", TOM_TY_UNIT, 2, TOM_TY_BOOL, TOM_TY_STRING, true);
    def(TOM_B_STDOUT_WRITE, "stdout_write", tom_type_result(TOM_TY_UNIT, TOM_TY_IOERROR), 1,
        TOM_TY_STRING, E, false);
    def(TOM_B_ABS, "abs", TOM_TY_INT, 1, TOM_TY_INT, E, true);
    def(TOM_B_SQRT, "sqrt", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_SIN, "sin", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_COS, "cos", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_LOG, "log", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_POW, "pow", TOM_TY_FLOAT, 2, TOM_TY_FLOAT, TOM_TY_FLOAT, true);
    def(TOM_B_STDIN_READ_LINE, "stdin_read_line", tom_type_result(TOM_TY_STRING, TOM_TY_IOERROR),
        0, E, E, false);
    def(TOM_B_PARSE_INT, "parse_int", tom_type_result(TOM_TY_INT, TOM_TY_PARSEERROR), 1,
        TOM_TY_STRING, E, true);
    def(TOM_B_ARG_COUNT, "arg_count", TOM_TY_INT, 0, E, E, true);
    def(TOM_B_ARG, "arg", tom_type_option(TOM_TY_STRING), 1, TOM_TY_INT, E, true);
    def(TOM_B_RANDOM_INT, "random_int", TOM_TY_INT, 2, TOM_TY_INT, TOM_TY_INT, false);
    def(TOM_B_MIN, "min", TOM_TY_INT, 2, TOM_TY_INT, TOM_TY_INT, true);
    def(TOM_B_MAX, "max", TOM_TY_INT, 2, TOM_TY_INT, TOM_TY_INT, true);
    def(TOM_B_INT_TO_FLOAT, "int_to_float", TOM_TY_FLOAT, 1, TOM_TY_INT, E, true);
    def(TOM_B_FLOAT_TO_INT, "float_to_int", TOM_TY_INT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_INT_TO_UINT, "int_to_uint", TOM_TY_UINT, 1, TOM_TY_INT, E, true);
    def(TOM_B_UINT_TO_INT, "uint_to_int", TOM_TY_INT, 1, TOM_TY_UINT, E, true);
    def(TOM_B_FLOAT_TO_STRING, "float_to_string", TOM_TY_STRING, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_UINT_TO_STRING, "uint_to_string", TOM_TY_STRING, 1, TOM_TY_UINT, E, true);
    def(TOM_B_BOOL_TO_STRING, "bool_to_string", TOM_TY_STRING, 1, TOM_TY_BOOL, E, true);
    def(TOM_B_CONCAT, "concat", TOM_TY_STRING, 2, TOM_TY_STRING, TOM_TY_STRING, true);
    def(TOM_B_BYTE_LEN, "byte_len", TOM_TY_INT, 1, TOM_TY_STRING, E, true);
    def(TOM_B_PARSE_FLOAT, "parse_float", tom_type_result(TOM_TY_FLOAT, TOM_TY_PARSEERROR), 1,
        TOM_TY_STRING, E, true);
    def(TOM_B_BIT_AND, "bit_and", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_BIT_OR, "bit_or", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_BIT_XOR, "bit_xor", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_BIT_NOT, "bit_not", TOM_TY_UINT, 1, TOM_TY_UINT, E, true);
    def(TOM_B_SHL, "shl", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_SHR, "shr", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    builtins_ready = true;
}

const TomBuiltin *tom_builtin(TomBuiltinId id) {
    tom_prelude_init();
    return &builtins[id];
}
