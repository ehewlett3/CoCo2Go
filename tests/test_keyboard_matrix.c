#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "coco_machine.h"

static coco_machine_t g_m;

int main(void) {
    coco_init(&g_m);
    coco_use_diag_rom(&g_m, true);
    coco_reset(&g_m, true);

    /* Direct matrix scan checks */
    key_matrix_set(&g_m.keys, 0, 1, true); /* 'A' = row 0, col 1 */
    assert((key_matrix_scan_rows(&g_m.keys, (uint8_t)~(1u << 1)) & 0x01u) == 0);
    assert((key_matrix_scan_rows(&g_m.keys, (uint8_t)~(1u << 2)) & 0x01u) != 0);
    key_matrix_set(&g_m.keys, 0, 1, false);

    /* SHIFT is Row 6, Col 7 */
    key_matrix_set(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT, true);
    assert((key_matrix_scan_rows(&g_m.keys, (uint8_t)~(1u << 7)) & (1u << 6)) == 0);
    key_matrix_set(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT, false);

    /* Boot diag ROM for 5 frames */
    for (int f = 0; f < 5; f++) coco_run_frame(&g_m);

    /* Enqueue ASCII including auto-shifted CoCo BASIC punctuation: HI"2+2=4" */
    const char *msg = "HI\"2+2=4\"";
    for (size_t i = 0; msg[i]; i++) {
        assert(key_matrix_enqueue_ascii(&g_m.keys, msg[i]));
    }

    /* Step enough frames for all queued + auto-shifted strokes to complete */
    for (int f = 0; f < 100; f++) {
        coco_run_frame(&g_m);
    }

    char echoed[16];
    for (int i = 0; i < 9; i++) {
        echoed[i] = (char)touch_io_vdg_to_ascii(g_m.ram[0x0440 + i]);
    }
    echoed[9] = '\0';
    printf("Echoed via PIA0 matrix: [%s]\n", echoed);
    assert(strcmp(echoed, msg) == 0);

    printf("PASS: test_keyboard_matrix\n");
    return 0;
}
