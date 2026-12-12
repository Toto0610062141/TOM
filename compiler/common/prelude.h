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
    TOM_TY_BYTE,       /* 1.3 (OD-097, FFI-C-03) : entier non signé 8 bits */
    TOM_TY_CSTRING,    /* 1.3 (OD-097, FFI-E-16) : vue d'une chaîne C terminée
                          par NUL ; admis en signature extern et comme opérande
                          des conversions FFI du prélude seulement */
    TOM_TY__BASE_COUNT
};

typedef enum {
    TOM_TYK_BASE,
    TOM_TYK_OPTION,
    TOM_TYK_RESULT,
    TOM_TYK_ARRAY,      /* 0.3 (DR-06) : un argument, le type élément */
    TOM_TYK_USER,       /* 0.3 (DR-02) : nom de la déclaration + arguments de type */
    TOM_TYK_TYPE_PARAM, /* 0.3 (OD-007) : indice du paramètre dans sa déclaration */
    TOM_TYK_FUNC,       /* 0.5 (OD-071) : paramètres + type de retour */
    TOM_TYK_ZETA        /* ZÊTA (OD-088) : entrée (a), sortie (b), signature de
                           contexte internée et masque d'effets ; aucune
                           représentation runtime (abaissement statique) */
} TomTypeKind;

/* ZÊTA : signatures de contexte internées (spec/zeta.md §2.1, §6).
 * Une signature est une liste de (nom, type) en forme normale triée
 * par nom ; deux signatures égales par contenu ont le même identifiant.
 * L'identifiant 0 désigne la signature vide. */
typedef uint32_t TomCtxId;

/* Interne une signature : les noms sont recopiés et triés ; l'appelant
 * garantit l'absence de doublons de noms (vérifié au typage). */
TomCtxId tom_ctx_intern(const char *const *names, const uint32_t *name_lens,
                        const TomType *types, size_t n);
size_t tom_ctx_count(TomCtxId id);
const char *tom_ctx_name(TomCtxId id, size_t i, uint32_t *len);
TomType tom_ctx_type(TomCtxId id, size_t i);
/* Indice de la ressource « name » dans la signature, ou -1. */
int tom_ctx_find(TomCtxId id, const char *name, uint32_t len);
/* Union de deux signatures (fusion de contextes, spec/zeta.md §6).
 * En cas de nom commun à types différents : *conflict vaut true, le
 * nom fautif est rendu via cname et clen, et le résultat est 0. */
TomCtxId tom_ctx_union(TomCtxId a, TomCtxId b, bool *conflict, const char **cname,
                       uint32_t *clen);

/* ZÊTA : catégories d'effets (ensemble fermé, OD-090). « Pure » est
 * le masque vide. */
enum {
    TOM_EFF_IO = 1u << 0,
    TOM_EFF_STATE = 1u << 1,
    TOM_EFF_DATABASE = 1u << 2,
    TOM_EFF_NETWORK = 1u << 3,
    TOM_EFF_UNSAFE = 1u << 4
};
/* Nom d'une catégorie -> masque (Pure -> 0, *is_pure vrai) ; false si
 * le nom n'est pas une catégorie de l'ensemble fermé. */
bool tom_effect_from_name(const char *name, uint32_t len, uint32_t *mask, bool *is_pure);
/* Nom canonique d'un bit d'effet (masque à un seul bit). */
const char *tom_effect_name(uint32_t bit);

TomType tom_type_zeta(TomType input, TomType output, TomCtxId ctx, uint32_t effects);
TomCtxId tom_type_zeta_ctx(TomType t);     /* ZETA : signature de contexte ; 0 sinon */
uint32_t tom_type_zeta_effects(TomType t); /* ZETA : masque d'effets ; 0 sinon */

TomType tom_type_option(TomType elem);
TomType tom_type_result(TomType ok, TomType err);
TomType tom_type_array(TomType elem);
/* Type fonction fn(P...) -> R (0.5, OD-071) ; params peut être NULL si
 * nparams == 0. Accès : tom_type_arg(t, i) = i-ième paramètre,
 * tom_type_func_ret(t) = type de retour, tom_type_nparams(t) = nombre
 * de paramètres. Nom : « fn(Int, Bool) -> String » ; mangle :
 * « fn__int__bool__ret_str » (« fn__ret_int » sans paramètre). */
TomType tom_type_func(const TomType *params, size_t nparams, TomType ret);
TomType tom_type_func_ret(TomType t); /* FUNC : type de retour ; autres : TOM_TY_ERROR */
size_t tom_type_nparams(TomType t);   /* FUNC : nombre de paramètres ; autres : 0 */
TomType tom_type_user(const char *name, size_t len, const TomType *args, size_t nargs);
/* Variante consciente du module (0.5, OD-070) : un type utilisateur est
 * identifié par (module, nom, args). mod == NULL ou modlen == 0 :
 * identique à tom_type_user. Le nom affiché reste le nom simple, sans
 * préfixe de module ; le mangle devient « user__<module assaini>__<nom> »
 * (module assaini : minuscules, tout caractère hors [a-z0-9] -> '_'),
 * ex. (« std.text », « Point ») -> « user__std_text__point ». */
TomType tom_type_user_mod(const char *mod, size_t modlen, const char *name, size_t len,
                          const TomType *args, size_t nargs);
const char *tom_type_user_module(TomType t, size_t *len); /* USER : module, NULL si aucun */
TomType tom_type_param(uint32_t index, const char *name, size_t len);
TomTypeKind tom_type_kind(TomType t);
TomType tom_type_arg(TomType t, int i); /* Option/Result/Array : 0 ; Result : 0 (ok), 1 (err) ;
                                           USER : i-ième argument de type ;
                                           FUNC : i-ième paramètre */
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
    TOM_B_INT_TO_BYTE, /* 1.3 (OD-097, FFI-C-06) : int_to_byte(Int) -> Byte, vérifiée (TOM-RUN-012) */
    TOM_B_BYTE_TO_INT, /* 1.3 (OD-097, FFI-C-06) : byte_to_int(Byte) -> Int, totale */
    TOM_B_CSTR_TO_STRING, /* 1.3 (OD-097, FFI-E-17) : cstr_to_string(CString) -> String,
                             fonction FFI : bloc « unsafe: » seulement (TOM-TYPE-021) */
    TOM_B_STR_AS_CSTR,    /* 1.3 (OD-097, FFI-E-17) : str_as_cstr(String) -> CString,
                             fonction FFI : bloc « unsafe: » seulement (TOM-TYPE-021) */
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
    TOM_B_READ_FILE,      /* 0.5 : read_file(String) -> Result[Array[UInt], IoError], impure */
    TOM_B_WRITE_FILE,     /* 0.5 : write_file(String, Array[UInt]) -> Result[Unit, IoError], impure */
    TOM_B_READ_FILE_TEXT, /* 0.5 : read_file_text(String) -> Result[String, IoError], impure */
    TOM_B_WRITE_FILE_TEXT, /* 0.5 : write_file_text(String, String) -> Result[Unit, IoError], impure */
    TOM_B_STRING_BYTES,    /* 0.5 : string_bytes(String) -> Array[UInt], pure */
    TOM_B_STRING_FROM_BYTES, /* 0.5 : string_from_bytes(Array[UInt]) -> Result[String, ParseError], pure */
    TOM_B_BYTE_AT,         /* 0.5 : byte_at(String, Int) -> Int, pure (TOM-RUN-008 hors bornes) */
    TOM_B_MONOTONIC_NS,    /* 0.5 : monotonic_ns() -> Int, impure */
    /* 0.6 (DR-13, OD-076) : opérations fonctionnelles génériques.
     * Impures sauf les deux unwrap_or (aucune valeur fonction). */
    TOM_B_MAP_OPTION,       /* map_option[T, U](Option[T], fn(T) -> U) -> Option[U] */
    TOM_B_FLAT_MAP_OPTION,  /* flat_map_option[T, U](Option[T], fn(T) -> Option[U]) -> Option[U] */
    TOM_B_FILTER_OPTION,    /* filter_option[T](Option[T], fn(T) -> Bool) -> Option[T] */
    TOM_B_UNWRAP_OR_OPTION, /* unwrap_or_option[T](Option[T], T) -> T, pure */
    TOM_B_MAP_RESULT,       /* map_result[T, U, E](Result[T, E], fn(T) -> U) -> Result[U, E] */
    TOM_B_FLAT_MAP_RESULT,  /* flat_map_result[T, U, E](Result[T, E], fn(T) -> Result[U, E]) -> Result[U, E] */
    TOM_B_MAP_ERROR_RESULT, /* map_error_result[T, E, F](Result[T, E], fn(E) -> F) -> Result[T, F] */
    TOM_B_UNWRAP_OR_RESULT, /* unwrap_or_result[T, E](Result[T, E], T) -> T, pure */
    TOM_B_MAP_ARRAY,        /* map_array[T, U](Array[T], fn(T) -> U) -> Array[U] */
    TOM_B_FLAT_MAP_ARRAY,   /* flat_map_array[T, U](Array[T], fn(T) -> Array[U]) -> Array[U] */
    TOM_B_FILTER_ARRAY,     /* filter_array[T](Array[T], fn(T) -> Bool) -> Array[T] */
    TOM_B_PATH_EXISTS,  /* 1.4 : path_exists(String) -> Bool, impure */
    TOM_B_PATH_IS_DIR,  /* 1.4 : path_is_dir(String) -> Bool, impure */
    TOM_B_LIST_DIR,     /* 1.4 : list_dir(String) -> Result[Array[String], IoError], impure */
    TOM_B_CREATE_DIR,   /* 1.4 : create_dir(String) -> Result[Unit, IoError], impure */
    TOM_B_REMOVE_FILE,  /* 1.4 : remove_file(String) -> Result[Unit, IoError], impure */
    TOM_B_REMOVE_DIR,   /* 1.4 : remove_dir(String) -> Result[Unit, IoError], impure */
    /* 1.5 ([prelude_1_5], OD-100) : fonctions libm manquantes (pures,
     * sémantique IEEE-754/libm) et horloge temps réel (impure). */
    TOM_B_EXP,          /* exp(Float) -> Float */
    TOM_B_TAN,          /* tan(Float) -> Float */
    TOM_B_ASIN,         /* asin(Float) -> Float */
    TOM_B_ACOS,         /* acos(Float) -> Float */
    TOM_B_ATAN,         /* atan(Float) -> Float */
    TOM_B_ATAN2,        /* atan2(Float, Float) -> Float */
    TOM_B_HYPOT,        /* hypot(Float, Float) -> Float */
    TOM_B_FLOOR,        /* floor(Float) -> Float */
    TOM_B_CEIL,         /* ceil(Float) -> Float */
    TOM_B_TRUNC,        /* trunc(Float) -> Float */
    TOM_B_ROUND,        /* round(Float) -> Float */
    TOM_B_REALTIME_NS,  /* realtime_ns() -> Int, impure (CLOCK_REALTIME) */
    TOM_B__COUNT
} TomBuiltinId;

typedef struct {
    const char *name;
    TomType ret;
    int nparams;
    TomType params[2];
    bool pure; /* DR-01 : impurs — stdout_write, stdin_read_line, random_int ;
                  0.5 : read_file, write_file, read_file_text, write_file_text,
                  monotonic_ns */
    int ntype_params; /* 0.3 (OD-007) : 1 pour array_new, array_len, array_push ;
                         leurs paramètres et retour utilisent tom_type_param(0).
                         0.6 (OD-076) : 1 à 3 pour les opérations fonctionnelles
                         (map_error_result en a trois) ; la substitution du
                         typecheck couvre les types fn(...) paramétrés. */
} TomBuiltin;

/* Constructeurs de Option et Result (portée du prélude). */
typedef enum { TOM_C_SOME, TOM_C_NONE, TOM_C_OK, TOM_C_ERR, TOM_C__COUNT } TomCtorId;
extern const char *const tom_ctor_names[TOM_C__COUNT];

/* Table des fonctions du prélude ; tom_prelude_init() la remplit (types
 * composés internés). Idempotent. */
void tom_prelude_init(void);
const TomBuiltin *tom_builtin(TomBuiltinId id);

#endif
