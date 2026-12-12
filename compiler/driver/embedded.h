/* Fichiers intégrés à tomc lors de la construction (tools/embed.c). */
#ifndef TOM_EMBEDDED_H
#define TOM_EMBEDDED_H
extern const unsigned char tom_embedded_runtime_bytes[];
extern const unsigned long tom_embedded_runtime_len;
extern const unsigned char tom_embedded_diagnostics_bytes[];
extern const unsigned long tom_embedded_diagnostics_len;
/* Bibliothèque standard écrite en TOM (jalon 0.5, répertoire stdlib). */
extern const unsigned char tom_embedded_std_text_bytes[];
extern const unsigned long tom_embedded_std_text_len;
extern const unsigned char tom_embedded_std_collections_bytes[];
extern const unsigned long tom_embedded_std_collections_len;
extern const unsigned char tom_embedded_std_io_bytes[];
extern const unsigned long tom_embedded_std_io_len;
extern const unsigned char tom_embedded_std_time_bytes[];
extern const unsigned long tom_embedded_std_time_len;
/* Jalon 1.4 (OD-098) : std.json, std.path, std.fs. */
extern const unsigned char tom_embedded_std_json_bytes[];
extern const unsigned long tom_embedded_std_json_len;
extern const unsigned char tom_embedded_std_path_bytes[];
extern const unsigned long tom_embedded_std_path_len;
extern const unsigned char tom_embedded_std_fs_bytes[];
extern const unsigned long tom_embedded_std_fs_len;
/* Jalon 1.5 (OD-100) : std.math, std.encoding. */
extern const unsigned char tom_embedded_std_math_bytes[];
extern const unsigned long tom_embedded_std_math_len;
extern const unsigned char tom_embedded_std_encoding_bytes[];
extern const unsigned long tom_embedded_std_encoding_len;
/* TOM Flow 0.3 : std.flow. */
extern const unsigned char tom_embedded_std_flow_bytes[];
extern const unsigned long tom_embedded_std_flow_len;
#define tom_embedded_runtime ((const char *)tom_embedded_runtime_bytes)
#define tom_embedded_diagnostics ((const char *)tom_embedded_diagnostics_bytes)
#endif
