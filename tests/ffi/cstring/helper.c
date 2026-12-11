#include <stdint.h>
#include <string.h>

/* CString (FFI-D-05, FFI-E-16/E-17) : un seul « const char * » dans
 * les deux sens. version retourne une chaîne statique, convertie en
 * String TOM par cstr_to_string ; c_strlen reçoit le pointeur
 * emprunté produit par str_as_cstr. */
const char *version(void) { return "v1"; }

int64_t c_strlen(const char *s) { return (int64_t)strlen(s); }
