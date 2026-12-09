/* TOM — manifeste de build (« tomc build --manifest », DR-10).
 * Le JSON est écrit sur une seule ligne, champs dans un ordre fixe,
 * sans date ni chemin temporaire : deux builds identiques produisent
 * un manifeste identique octet pour octet. */
#include "manifest.h"

#include <stdio.h>
#include <string.h>

#include "../common/sha256.h"
#include "../diag/diag.h"

int tom_write_manifest(const char *path, const char *tomc_version, const char *target,
                       const char *cc_command, const char *source_name,
                       const unsigned char *src, size_t src_len,
                       const unsigned char *c_src, size_t c_len,
                       const unsigned char *exe, size_t exe_len) {
    if (!path || !tomc_version || !target || !cc_command || !source_name) {
        return -1;
    }
    if ((src_len > 0 && !src) || (c_len > 0 && !c_src) || (exe_len > 0 && !exe)) {
        return -1;
    }
    char src_sha[65];
    char c_sha[65];
    char exe_sha[65];
    tom_sha256(src, src_len, src_sha);
    tom_sha256(c_src, c_len, c_sha);
    tom_sha256(exe, exe_len, exe_sha);

    FILE *out = fopen(path, "w");
    if (!out) {
        return -1;
    }
    /* Chaînes via tom_json_string (guillemets + échappement JSON) ;
     * empreintes hexadécimales : sûres, écrites telles quelles. */
    fputs("{\"tomc\":", out);
    tom_json_string(out, tomc_version, strlen(tomc_version));
    fputs(",\"target\":", out);
    tom_json_string(out, target, strlen(target));
    fputs(",\"command\":", out);
    tom_json_string(out, cc_command, strlen(cc_command));
    fputs(",\"source\":", out);
    tom_json_string(out, source_name, strlen(source_name));
    fprintf(out, ",\"source_sha256\":\"%s\"", src_sha);
    fprintf(out, ",\"c_sha256\":\"%s\"", c_sha);
    fprintf(out, ",\"binary_sha256\":\"%s\"}\n", exe_sha);
    if (ferror(out) || fclose(out) != 0) {
        return -1;
    }
    return 0;
}
