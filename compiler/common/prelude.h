/* TOM — types du sous-ensemble 0.1 et prélude (OD-042, OD-058, OD-065, OD-066).
 * Source de vérité : spec/types.toml et spec/stdlib-api.toml [prelude_0_1].
 *
 * Les types sont internés dans une table unique par processus : deux types
 * égaux ont le même identifiant, l'égalité se teste donc par ==. */
#ifndef TOM_PRELUDE_H
#define TOM_PRELUDE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t TomType;

enum {
    TOM_TY_ERROR,      /* expression erronée : supprime les cascades */
    TOM_TY_INT,
    TOM_TY_UINT,
    TOM_TY_FLOAT,
    TOM_TY_BOOL,
    TOM_TY_STRING,
    TOM_TY_UNIT,
    TOM_TY_IOERROR,    /* opaque */
    TOM_TY_PARSEERROR, /* opaque */
    TOM_TY__BASE_COUNT
};

typedef enum {
    TOM_TYK_BASE,
    TOM_TYK_OPTION,
    TOM_TYK_RESULT,
    TOM_TYK_ARRAY,      /* 0.3 (DR-06) : un argument, le type élément */
    TOM_TYK_USER,       /* 0.3 (DR-02) : nom de la déclaration + arguments de type */
    TOM_TYK_TYPE_PARAM  /* 0.3 (OD-007) : indice du paramètre dans sa déclaration */
} TomTypeKind;

TomType tom_type_option(TomType elem);
TomType tom_type_result(TomType ok, TomType err);
TomType tom_type_array(TomType elem);
TomType tom_type_user(const char *name, size_t len, const TomType *args, size_t nargs);
TomType tom_type_param(uint32_t index, const char *name, size_t len);
TomTypeKind tom_type_kind(TomType t);
TomType tom_type_arg(TomType t, int i); /* Option/Result/Array : 0 ; Result : 0 (ok), 1 (err) ;
                                           USER : i-ième argument de type */
size_t tom_type_nargs(TomType t);       /* USER : nombre d'arguments ; autres : 0 */
const char *tom_type_user_name(TomType t, size_t *len); /* USER : nom de la déclaration */
uint32_t tom_type_param_index(TomType t); /* TYPE_PARAM : indice du paramètre */
const char *tom_type_name(TomType t);   /* nom TOM, ex. « Result[Int, ParseError] » */
const char *tom_type_mangle(TomType t); /* nom C, ex. « res__int__parseerror » */
size_t tom_type_count(void);            /* identifiants valides : 0 .. count-1 */

/* Nom de type : 0 inconnu, 1 type simple utilisable (*out), 2 déclaré mais
 * refusé en 0.3, 3 constructeur de type (Option : 1 argument, Result : 2,
 * Array : 1). Les noms de types utilisateur déclarés dans le fichier ne
 * passent pas par ici : ils sont résolus par le resolver (table des
 * déclarations de types, TomResolution.types), puis construits avec
 * tom_type_user. */
int tom_type_lookup(const char *name, size_t len, TomType *out, int *arity);

typedef enum {
    TOM_B_TO_STRING,
    TOM_B_ASSERT,
    TOM_B_STDOUT_WRITE,
    TOM_B_ABS,
    TOM_B_SQRT,
    TOM_B_SIN,
    TOM_B_COS,
    TOM_B_LOG,
    TOM_B_POW,
    TOM_B_STDIN_READ_LINE,
    TOM_B_PARSE_INT,
    TOM_B_ARG_COUNT,
    TOM_B_ARG,
    TOM_B_RANDOM_INT,
    TOM_B_MIN,
    TOM_B_MAX,
    TOM_B_INT_TO_FLOAT,
    TOM_B_FLOAT_TO_INT,
    TOM_B_INT_TO_UINT,
    TOM_B_UINT_TO_INT,
    TOM_B_FLOAT_TO_STRING,
    TOM_B_UINT_TO_STRING,
    TOM_B_BOOL_TO_STRING,
    TOM_B_CONCAT,
    TOM_B_BYTE_LEN,
    TOM_B_PARSE_FLOAT,
    TOM_B_BIT_AND,
    TOM_B_BIT_OR,
    TOM_B_BIT_XOR,
    TOM_B_BIT_NOT,
    TOM_B_SHL,
    TOM_B_SHR,
    TOM_B_ARRAY_NEW,  /* 0.3 (DR-06) : array_new[T]() -> Array[T], générique */
    TOM_B_ARRAY_LEN,  /* 0.3 (DR-06) : array_len[T](Array[T]) -> Int, générique */
    TOM_B_ARRAY_PUSH, /* 0.3 (DR-06) : array_push[T](Array[T], T) -> Array[T], générique */
    TOM_B__COUNT
} TomBuiltinId;

typedef struct {
    const char *name;
    TomType ret;
    int nparams;
    TomType params[2];
    bool pure; /* DR-01 : impurs — stdout_write, stdin_read_line, random_int */
    int ntype_params; /* 0.3 (OD-007) : 1 pour array_new, array_len, array_push ;
                         leurs paramètres et retour utilisent tom_type_param(0) */
} TomBuiltin;

/* Constructeurs de Option et Result (portée du prélude). */
typedef enum { TOM_C_SOME, TOM_C_NONE, TOM_C_OK, TOM_C_ERR, TOM_C__COUNT } TomCtorId;
extern const char *const tom_ctor_names[TOM_C__COUNT];

/* Table des fonctions du prélude ; tom_prelude_init() la remplit (types
 * composés internés). Idempotent. */
void tom_prelude_init(void);
const TomBuiltin *tom_builtin(TomBuiltinId id);

#endif
