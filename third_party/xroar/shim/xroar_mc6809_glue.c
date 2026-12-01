/*
 * Zero-allocation static allocator & debug type stubs for vendored XRoar MC6809.
 */
#include <assert.h>
#include <string.h>
#include "debug.h"
#include "part.h"
#include "mc6809.h"

const struct debug_feature_type debug_feature_type_uint8 = { .type = debug_feature_base_type_uint8, .id = "uint8", .size = 1 };
const struct debug_feature_type debug_feature_type_uint16 = { .type = debug_feature_base_type_uint16, .id = "uint16", .size = 2 };
const struct debug_feature_type debug_feature_type_code_ptr16 = { .type = debug_feature_base_type_code_ptr16, .id = "code_ptr16", .size = 2 };

extern const struct partdb_entry mc6809_part;

/* Static single-instance storage for zero-malloc bare-metal operation */
static struct MC6809 g_static_mc6809;

void *part_new(size_t sz) {
    assert(sz <= sizeof(g_static_mc6809));
    (void)sz;
    memset(&g_static_mc6809, 0, sizeof(g_static_mc6809));
    return &g_static_mc6809;
}

struct MC6809 *coco_xroar_mc6809_init(void) {
    struct part *p = mc6809_part.funcs->allocate();
    if (mc6809_part.funcs->initialise) {
        mc6809_part.funcs->initialise(p, NULL);
    }
    return (struct MC6809 *)p;
}
