#include <stdint.h>
#include <stddef.h>

/* Option[opaque] (FFI-E-05) : NULL ↔ None dans les deux sens —
 * retour (maybe) et paramètre (is_null). */
struct tom_opaque_Handle *maybe(int64_t flag) {
    return flag ? (struct tom_opaque_Handle *)(uintptr_t)0x1234 : NULL;
}

int64_t is_null(struct tom_opaque_Handle *h) { return h == NULL ? 1 : 0; }
