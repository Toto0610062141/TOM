#include <stdint.h>

/* String en paramètre (FFI-D-04) : (const char *ptr, int64_t len) ;
 * la somme porte sur len octets (jamais sur un NUL terminal). Le
 * runtime garantit un NUL après le dernier octet, mais le C ne s'y
 * fie pas. Note : les littéraux TOM ne permettent pas d'écrire un
 * NUL interne par échappement dans ce test — le cas est couvert par
 * la somme sur len plutôt que par strlen. */
int64_t byte_sum(const char *s, int64_t len) {
    int64_t t = 0;
    for (int64_t i = 0; i < len; i++) t += (unsigned char)s[i];
    return t;
}

int64_t byte_len(const char *s, int64_t len) {
    (void)s;
    return len;
}
