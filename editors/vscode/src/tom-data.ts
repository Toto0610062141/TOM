// Données du langage TOM (TOM 1.6 / tomc 2.0) pour l'autocomplétion et le survol.
// Source : spec/keywords.txt, spec/stdlib-api.toml (préludes 0.1 → 1.5,
// opérations fonctionnelles 0.6, modules std.*). Les signatures sont
// reprises telles quelles de la spécification.

/** Un mot-clé actif du langage. */
export interface TomKeyword {
    readonly mot: string;
    readonly sorte: "declaration" | "controle" | "operateur" | "module" | "zeta" | "litteral";
}

/** Une signature de fonction : « nom[generiques](params) -> retour ». */
export interface TomSignature {
    readonly sig: string;
    /** Origine affichée dans le survol (ex. « prélude », « std.text »). */
    readonly origine: string;
}

/** Mots-clés actifs (spec/keywords.txt) — tous réservés, aucun ne peut servir d'identifiant. */
export const MOTS_CLES: readonly TomKeyword[] = [
    { mot: "def", sorte: "declaration" },
    { mot: "pub", sorte: "declaration" },
    { mot: "pure", sorte: "declaration" },
    { mot: "let", sorte: "declaration" },
    { mot: "mut", sorte: "declaration" },
    { mot: "enum", sorte: "declaration" },
    { mot: "struct", sorte: "declaration" },
    { mot: "trait", sorte: "declaration" },
    { mot: "impl", sorte: "declaration" },
    { mot: "fn", sorte: "declaration" },
    { mot: "Self", sorte: "declaration" },
    { mot: "requires", sorte: "declaration" },
    { mot: "ensures", sorte: "declaration" },
    { mot: "import", sorte: "module" },
    { mot: "unsafe", sorte: "module" },
    { mot: "extern", sorte: "module" },
    { mot: "export", sorte: "module" },
    { mot: "if", sorte: "controle" },
    { mot: "elif", sorte: "controle" },
    { mot: "else", sorte: "controle" },
    { mot: "while", sorte: "controle" },
    { mot: "for", sorte: "controle" },
    { mot: "in", sorte: "controle" },
    { mot: "break", sorte: "controle" },
    { mot: "continue", sorte: "controle" },
    { mot: "return", sorte: "controle" },
    { mot: "match", sorte: "controle" },
    { mot: "and", sorte: "operateur" },
    { mot: "or", sorte: "operateur" },
    { mot: "not", sorte: "operateur" },
    { mot: "true", sorte: "litteral" },
    { mot: "false", sorte: "litteral" },
    { mot: "zeta", sorte: "zeta" },
    { mot: "context", sorte: "zeta" },
    { mot: "effects", sorte: "zeta" },
    { mot: "chain", sorte: "zeta" },
];

/** Mots réservés (spec/keywords.txt) : rejetés par TOM-PARSE-004. Pas de complétion. */
export const MOTS_RESERVES: readonly string[] = [
    "function", "type", "class", "interface", "module", "const",
    "case", "do", "try", "catch", "finally", "throw", "is", "as",
    "extends", "override", "final", "abstract", "sealed", "private",
    "public", "protected", "require", "ensure", "self",
];

/** Types primitifs et conteneurs du langage (spec/types.toml). */
export const TYPES: readonly string[] = [
    "Int", "UInt", "Float", "Bool", "String", "Byte", "Unit",
    "Array", "Map", "Option", "Result",
];

/** Prélude : fonctions disponibles sans import (spec/stdlib-api.toml). */
export const PRELUDE: readonly TomSignature[] = [
    // core / prelude_0_1
    { sig: "to_string(Int) -> String", origine: "prélude" },
    { sig: "assert(Bool, String) -> Unit", origine: "prélude" },
    { sig: "stdout_write(String) -> Result[Unit, IoError]", origine: "prélude" },
    { sig: "abs(Int) -> Int", origine: "prélude" },
    { sig: "sqrt(Float) -> Float", origine: "prélude" },
    { sig: "sin(Float) -> Float", origine: "prélude" },
    { sig: "cos(Float) -> Float", origine: "prélude" },
    { sig: "log(Float) -> Float", origine: "prélude" },
    { sig: "pow(Float, Float) -> Float", origine: "prélude" },
    { sig: "stdin_read_line() -> Result[String, IoError]", origine: "prélude" },
    { sig: "parse_int(String) -> Result[Int, ParseError]", origine: "prélude" },
    { sig: "arg_count() -> Int", origine: "prélude" },
    { sig: "arg(Int) -> Option[String]", origine: "prélude" },
    { sig: "random_int(Int, Int) -> Int", origine: "prélude" },
    { sig: "min(Int, Int) -> Int", origine: "prélude" },
    { sig: "max(Int, Int) -> Int", origine: "prélude" },
    { sig: "int_to_float(Int) -> Float", origine: "prélude" },
    { sig: "float_to_int(Float) -> Int", origine: "prélude" },
    { sig: "int_to_uint(Int) -> UInt", origine: "prélude" },
    { sig: "uint_to_int(UInt) -> Int", origine: "prélude" },
    { sig: "int_to_byte(Int) -> Byte", origine: "prélude" },
    { sig: "byte_to_int(Byte) -> Int", origine: "prélude" },
    { sig: "float_to_string(Float) -> String", origine: "prélude" },
    { sig: "uint_to_string(UInt) -> String", origine: "prélude" },
    { sig: "bool_to_string(Bool) -> String", origine: "prélude" },
    { sig: "concat(String, String) -> String", origine: "prélude" },
    { sig: "byte_len(String) -> Int", origine: "prélude" },
    { sig: "parse_float(String) -> Result[Float, ParseError]", origine: "prélude" },
    { sig: "bit_and(UInt, UInt) -> UInt", origine: "prélude" },
    { sig: "bit_or(UInt, UInt) -> UInt", origine: "prélude" },
    { sig: "bit_xor(UInt, UInt) -> UInt", origine: "prélude" },
    { sig: "bit_not(UInt) -> UInt", origine: "prélude" },
    { sig: "shl(UInt, UInt) -> UInt", origine: "prélude" },
    { sig: "shr(UInt, UInt) -> UInt", origine: "prélude" },
    // prelude_0_3 (tableaux, sémantique de valeur)
    { sig: "array_new[T]() -> Array[T]", origine: "prélude" },
    { sig: "array_len[T](Array[T]) -> Int", origine: "prélude" },
    { sig: "array_push[T](Array[T], T) -> Array[T]", origine: "prélude" },
    // prelude_0_5 (runtime des modules std.*)
    { sig: "read_file(String) -> Result[Array[UInt], IoError]", origine: "prélude" },
    { sig: "write_file(String, Array[UInt]) -> Result[Unit, IoError]", origine: "prélude" },
    { sig: "read_file_text(String) -> Result[String, IoError]", origine: "prélude" },
    { sig: "write_file_text(String, String) -> Result[Unit, IoError]", origine: "prélude" },
    { sig: "string_bytes(String) -> Array[UInt]", origine: "prélude" },
    { sig: "string_from_bytes(Array[UInt]) -> Result[String, ParseError]", origine: "prélude" },
    { sig: "byte_at(String, Int) -> Int", origine: "prélude" },
    { sig: "monotonic_ns() -> Int", origine: "prélude" },
    // functional_ops_0_6 (opérations fonctionnelles du prélude, DR-13)
    { sig: "map_option[T, U](Option[T], fn(T) -> U) -> Option[U]", origine: "prélude" },
    { sig: "flat_map_option[T, U](Option[T], fn(T) -> Option[U]) -> Option[U]", origine: "prélude" },
    { sig: "filter_option[T](Option[T], fn(T) -> Bool) -> Option[T]", origine: "prélude" },
    { sig: "unwrap_or_option[T](Option[T], T) -> T", origine: "prélude" },
    { sig: "map_result[T, U, E](Result[T, E], fn(T) -> U) -> Result[U, E]", origine: "prélude" },
    { sig: "flat_map_result[T, U, E](Result[T, E], fn(T) -> Result[U, E]) -> Result[U, E]", origine: "prélude" },
    { sig: "map_error_result[T, E, F](Result[T, E], fn(E) -> F) -> Result[T, F]", origine: "prélude" },
    { sig: "unwrap_or_result[T, E](Result[T, E], T) -> T", origine: "prélude" },
    { sig: "map_array[T, U](Array[T], fn(T) -> U) -> Array[U]", origine: "prélude" },
    { sig: "flat_map_array[T, U](Array[T], fn(T) -> Array[U]) -> Array[U]", origine: "prélude" },
    { sig: "filter_array[T](Array[T], fn(T) -> Bool) -> Array[T]", origine: "prélude" },
    // prelude_1_4 (chemins)
    { sig: "path_exists(String) -> Bool", origine: "prélude" },
    { sig: "path_is_dir(String) -> Bool", origine: "prélude" },
    { sig: "list_dir(String) -> Result[Array[String], IoError]", origine: "prélude" },
    { sig: "create_dir(String) -> Result[Unit, IoError]", origine: "prélude" },
    { sig: "remove_file(String) -> Result[Unit, IoError]", origine: "prélude" },
    { sig: "remove_dir(String) -> Result[Unit, IoError]", origine: "prélude" },
    // prelude_1_5 (math)
    { sig: "exp(Float) -> Float", origine: "prélude" },
    { sig: "tan(Float) -> Float", origine: "prélude" },
    { sig: "asin(Float) -> Float", origine: "prélude" },
    { sig: "acos(Float) -> Float", origine: "prélude" },
    { sig: "atan(Float) -> Float", origine: "prélude" },
    { sig: "atan2(Float, Float) -> Float", origine: "prélude" },
    { sig: "hypot(Float, Float) -> Float", origine: "prélude" },
    { sig: "floor(Float) -> Float", origine: "prélude" },
    { sig: "ceil(Float) -> Float", origine: "prélude" },
    { sig: "trunc(Float) -> Float", origine: "prélude" },
    { sig: "round(Float) -> Float", origine: "prélude" },
    { sig: "realtime_ns() -> Int", origine: "prélude" },
];

/** Module std.* : nom d'import (ex. « std.text ») et fonctions. */
export interface TomModuleStd {
    /** Nom d'import complet. */
    readonly import: string;
    /** Qualificatif d'appel (dernière composante : « text.vers_chaine »). */
    readonly prefixe: string;
    readonly fonctions: readonly TomSignature[];
    /** Types notables du module (struct/enum/trait), hors fonctions. */
    readonly types: readonly string[];
}

/** Modules std.* (spec/stdlib-api.toml, stdlib/). */
export const MODULES_STD: readonly TomModuleStd[] = [
    {
        import: "std.text",
        prefixe: "text",
        fonctions: [
            { sig: "vers_chaine[T: Affichable](x: T) -> String", origine: "std.text" },
            { sig: "repeat(String, Int) -> String", origine: "std.text" },
            { sig: "is_empty(String) -> Bool", origine: "std.text" },
            { sig: "slice(String, Int, Int) -> String", origine: "std.text" },
            { sig: "starts_with(String, String) -> Bool", origine: "std.text" },
            { sig: "trim_ascii(String) -> String", origine: "std.text" },
            { sig: "to_upper_ascii(String) -> String", origine: "std.text" },
            { sig: "to_lower_ascii(String) -> String", origine: "std.text" },
        ],
        types: ["Affichable"],
    },
    {
        import: "std.collections",
        prefixe: "collections",
        fonctions: [
            { sig: "fold[T, U](Array[T], U, fn(U, T) -> U) -> U", origine: "std.collections" },
            { sig: "find[T](Array[T], fn(T) -> Bool) -> Option[T]", origine: "std.collections" },
            { sig: "count_if[T](Array[T], fn(T) -> Bool) -> Int", origine: "std.collections" },
            { sig: "reverse[T](Array[T]) -> Array[T]", origine: "std.collections" },
            { sig: "concat_arrays[T](Array[T], Array[T]) -> Array[T]", origine: "std.collections" },
            { sig: "slice_array[T](Array[T], Int, Int) -> Array[T]", origine: "std.collections" },
            { sig: "map_new[K, V]() -> Map[K, V]", origine: "std.collections" },
            { sig: "where[T](Array[T], fn(T) -> Bool) -> Array[T]", origine: "std.collections" },
            { sig: "map[T, U](Array[T], fn(T) -> U) -> Array[U]", origine: "std.collections" },
            { sig: "first[T](Array[T]) -> Option[T]", origine: "std.collections" },
            { sig: "last[T](Array[T]) -> Option[T]", origine: "std.collections" },
            { sig: "each[T](Array[T], fn(T) -> Unit)", origine: "std.collections" },
            { sig: "sort_by[T, K: Ordre](Array[T], fn(T) -> K) -> Array[T]", origine: "std.collections" },
            { sig: "render[T: text.Affichable](Array[T], String) -> String", origine: "std.collections" },
            { sig: "sum_int(Array[Int]) -> Int", origine: "std.collections" },
            { sig: "sum_float(Array[Float]) -> Float", origine: "std.collections" },
            { sig: "mean(Array[Float]) -> Option[Float]", origine: "std.collections" },
            { sig: "group_by[T, K: Egalite](Array[T], fn(T) -> K) -> Array[Groupe[K, T]]", origine: "std.collections" },
            { sig: "count_by[T, K: Egalite](Array[T], fn(T) -> K) -> Array[Groupe[K, Int]]", origine: "std.collections" },
        ],
        types: ["Ordre", "Egalite", "Groupe"],
    },
    {
        import: "std.io",
        prefixe: "io",
        fonctions: [
            { sig: "read_text(String) -> Result[String, IoError]", origine: "std.io" },
            { sig: "write_text(String, String) -> Result[Unit, IoError]", origine: "std.io" },
            { sig: "read_bytes(String) -> Result[Array[UInt], IoError]", origine: "std.io" },
            { sig: "write_bytes(String, Array[UInt]) -> Result[Unit, IoError]", origine: "std.io" },
        ],
        types: [],
    },
    {
        import: "std.time",
        prefixe: "time",
        fonctions: [
            { sig: "now() -> Instant", origine: "std.time" },
            { sig: "elapsed_since(Instant) -> Duration", origine: "std.time" },
            { sig: "between(Instant, Instant) -> Duration", origine: "std.time" },
            { sig: "duration_ms(Duration) -> Int", origine: "std.time" },
            { sig: "duration_ns(Duration) -> Int", origine: "std.time" },
            { sig: "add(Duration, Duration) -> Duration", origine: "std.time" },
            { sig: "sub(Duration, Duration) -> Duration", origine: "std.time" },
            { sig: "wall_now() -> WallTime", origine: "std.time" },
            { sig: "wall_ns(WallTime) -> Int", origine: "std.time" },
            { sig: "to_civil(WallTime) -> Civil", origine: "std.time" },
            { sig: "from_civil(Civil) -> WallTime", origine: "std.time" },
            { sig: "format_iso(WallTime) -> String", origine: "std.time" },
            { sig: "format_duration(Duration) -> String", origine: "std.time" },
        ],
        types: ["Instant", "Duration", "WallTime", "Civil"],
    },
    {
        import: "std.math",
        prefixe: "math",
        fonctions: [
            { sig: "pi() -> Float", origine: "std.math" },
            { sig: "e() -> Float", origine: "std.math" },
            { sig: "tau() -> Float", origine: "std.math" },
            { sig: "log10(Float) -> Float", origine: "std.math" },
            { sig: "log2(Float) -> Float", origine: "std.math" },
            { sig: "abs_float(Float) -> Float", origine: "std.math" },
            { sig: "min_float(Float, Float) -> Float", origine: "std.math" },
            { sig: "max_float(Float, Float) -> Float", origine: "std.math" },
            { sig: "clamp(Float, Float, Float) -> Float", origine: "std.math" },
            { sig: "to_radians(Float) -> Float", origine: "std.math" },
            { sig: "to_degrees(Float) -> Float", origine: "std.math" },
            { sig: "is_nan(Float) -> Bool", origine: "std.math" },
            { sig: "is_inf(Float) -> Bool", origine: "std.math" },
            { sig: "is_finite(Float) -> Bool", origine: "std.math" },
            { sig: "gcd(Int, Int) -> Int", origine: "std.math" },
            { sig: "lcm(Int, Int) -> Int", origine: "std.math" },
        ],
        types: [],
    },
    {
        import: "std.json",
        prefixe: "json",
        fonctions: [
            { sig: "parse(String) -> Result[JsonValue, JsonError]", origine: "std.json" },
            { sig: "stringify(JsonValue) -> String", origine: "std.json" },
            { sig: "pretty(JsonValue) -> String", origine: "std.json" },
            { sig: "get(JsonValue, String) -> Option[JsonValue]", origine: "std.json" },
            { sig: "has(JsonValue, String) -> Bool", origine: "std.json" },
            { sig: "as_int(JsonValue) -> Option[Int]", origine: "std.json" },
            { sig: "as_float(JsonValue) -> Option[Float]", origine: "std.json" },
            { sig: "as_string(JsonValue) -> Option[String]", origine: "std.json" },
            { sig: "as_bool(JsonValue) -> Option[Bool]", origine: "std.json" },
        ],
        types: ["JsonValue", "JsonEntry", "JsonError"],
    },
    {
        import: "std.path",
        prefixe: "path",
        fonctions: [
            { sig: "join(String, String) -> String", origine: "std.path" },
            { sig: "normalize(String) -> String", origine: "std.path" },
            { sig: "filename(String) -> String", origine: "std.path" },
            { sig: "dirname(String) -> String", origine: "std.path" },
            { sig: "extension(String) -> String", origine: "std.path" },
            { sig: "stem(String) -> String", origine: "std.path" },
        ],
        types: [],
    },
    {
        import: "std.fs",
        prefixe: "fs",
        fonctions: [
            { sig: "exists(String) -> Bool", origine: "std.fs" },
            { sig: "is_dir(String) -> Bool", origine: "std.fs" },
            { sig: "read_text(String) -> Result[String, IoError]", origine: "std.fs" },
            { sig: "write_text(String, String) -> Result[Unit, IoError]", origine: "std.fs" },
            { sig: "read_bytes(String) -> Result[Array[UInt], IoError]", origine: "std.fs" },
            { sig: "write_bytes(String, Array[UInt]) -> Result[Unit, IoError]", origine: "std.fs" },
            { sig: "read_dir(String) -> Result[Array[String], IoError]", origine: "std.fs" },
            { sig: "make_dir(String) -> Result[Unit, IoError]", origine: "std.fs" },
            { sig: "delete_file(String) -> Result[Unit, IoError]", origine: "std.fs" },
            { sig: "delete_dir(String) -> Result[Unit, IoError]", origine: "std.fs" },
        ],
        types: [],
    },
    {
        import: "std.encoding",
        prefixe: "encoding",
        fonctions: [
            { sig: "hex_encode(Array[UInt]) -> String", origine: "std.encoding" },
            { sig: "hex_decode(String) -> Option[Array[UInt]]", origine: "std.encoding" },
            { sig: "base64_encode(Array[UInt]) -> String", origine: "std.encoding" },
            { sig: "base64_decode(String) -> Option[Array[UInt]]", origine: "std.encoding" },
            { sig: "hex_encode_string(String) -> String", origine: "std.encoding" },
            { sig: "hex_decode_string(String) -> Option[String]", origine: "std.encoding" },
            { sig: "base64_encode_string(String) -> String", origine: "std.encoding" },
            { sig: "base64_decode_string(String) -> Option[String]", origine: "std.encoding" },
        ],
        types: [],
    },
    {
        import: "std.flow",
        prefixe: "flow",
        fonctions: [
            { sig: "read_json(String) -> Result[json.JsonValue, DataError]", origine: "std.flow" },
            { sig: "write_json(String, json.JsonValue) -> Result[Unit, DataError]", origine: "std.flow" },
        ],
        types: ["DataError"],
    },
];

/** Types d'erreur du prélude, utiles dans les signatures Result. */
export const TYPES_ERREUR: readonly string[] = [
    "IoError", "ParseError",
];
