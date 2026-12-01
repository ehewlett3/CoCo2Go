#include <assert.h>
#include <stdio.h>
#include "coco_machine.h"

static coco_machine_t g_m;

int main(void) {
    coco_init(&g_m);
    coco_use_diag_rom(&g_m, true);
    coco_reset(&g_m, true);
    for (int f = 0; f < 5; f++) coco_run_frame(&g_m);

    /* Sweep every single character cell (col=0..31, row=0..15) at cell centers in 240x180 */
    for (uint8_t row = 0; row < 16; row++) {
        for (uint8_t col = 0; col < 32; col++) {
            uint16_t lx = (uint16_t)((col * 240u + 120u / 16u) / 32u + 3u);
            uint16_t ly = (uint16_t)((row * 180u) / 16u + 5u);
            if (lx >= 240) lx = 239;
            if (ly >= 180) ly = 179;

            /* Ensure clean tap edge */
            touch_io_update_viewport(&g_m.touch_io, &g_m.keys, false, 0, 0, 0);
            touch_io_write(&g_m.touch_io, 0xFF77, TCH_CTRL_CLR_LATCH | TCH_CTRL_JOY_MIRROR);

            touch_io_update_viewport(&g_m.touch_io, &g_m.keys, true, lx, ly, 1);

            uint8_t stat = touch_io_read(&g_m.touch_io, 0xFF70, g_m.ram, coco_vdg_base(&g_m));
            uint8_t rcol = touch_io_read(&g_m.touch_io, 0xFF71, g_m.ram, coco_vdg_base(&g_m));
            uint8_t rrow = touch_io_read(&g_m.touch_io, 0xFF72, g_m.ram, coco_vdg_base(&g_m));
            uint16_t pos = (uint16_t)(((uint16_t)touch_io_read(&g_m.touch_io, 0xFF73, g_m.ram, coco_vdg_base(&g_m)) << 8)
                                     | touch_io_read(&g_m.touch_io, 0xFF74, g_m.ram, coco_vdg_base(&g_m)));

            assert((stat & TCH_STAT_PRESENT) != 0);
            assert((stat & TCH_STAT_DOWN) != 0);
            assert((stat & TCH_STAT_LATCH_TAP) != 0);
            assert(rcol == col);
            assert(rrow == row);
            assert(pos == (uint16_t)(row * 32u + col));

            /* Tier 1 KoalaPad JOYSTK integer alignment check! */
            assert((g_m.keys.joy_x[0] / 2u) == col);
            assert((g_m.keys.joy_y[0] / 4u) == row);
            assert(g_m.keys.joy_btn[0] == true);
        }
    }

    /* Read character currently on screen at (col=0, row=0) -> 'C' from "COCO2GO 6809 READY" */
    touch_io_update_viewport(&g_m.touch_io, &g_m.keys, false, 0, 0, 0);
    touch_io_update_viewport(&g_m.touch_io, &g_m.keys, true, 3, 5, 1);
    uint8_t ch = touch_io_read(&g_m.touch_io, 0xFF77, g_m.ram, coco_vdg_base(&g_m));
    assert(ch == 'C');

    /* Arbitration check: when lower_joystick_active=true, upper touch MUST NOT overwrite JOYSTK */
    g_m.touch_io.lower_joystick_active = true;
    key_matrix_set_joy(&g_m.keys, 0, 50, 10, false);
    touch_io_update_viewport(&g_m.touch_io, &g_m.keys, false, 0, 0, 0);
    touch_io_update_viewport(&g_m.touch_io, &g_m.keys, true, 120, 90, 1);
    assert(g_m.keys.joy_x[0] == 50);
    assert(g_m.keys.joy_y[0] == 10);
    assert(g_m.keys.joy_btn[0] == false);
    assert(g_m.touch_io.col == 16 && g_m.touch_io.row == 8); /* Still updates $FF70-$FF77! */

    printf("PASS: test_touch_viewport\n");
    return 0;
}
