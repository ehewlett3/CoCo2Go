#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "coco_machine.h"

static coco_machine_t g_m;

static void vdg_line_to_ascii(const uint8_t *ram, uint16_t addr, char *out, int len) {
    for (int i = 0; i < len; i++) {
        out[i] = (char)touch_io_vdg_to_ascii(ram[addr + i]);
    }
    out[len] = '\0';
}

int main(void) {
    coco_init(&g_m);
    coco_use_diag_rom(&g_m, true);
    coco_reset(&g_m, true);

    /* Run 60 full NTSC frames (~1 simulated second) */
    for (int f = 0; f < 60; f++) {
        coco_run_frame(&g_m);
    }

    char row0[33], row1[33];
    vdg_line_to_ascii(g_m.ram, 0x0400, row0, 32);
    vdg_line_to_ascii(g_m.ram, 0x0420, row1, 32);

    printf("Row 0: [%s]\n", row0);
    printf("Row 1: [%s]\n", row1);

    assert(strncmp(row0, "COCO2GO 6809 READY", 18) == 0);
    assert(strncmp(row1, "TAP SCREEN OR TYPE:", 19) == 0);

    uint16_t vsync_cnt = (uint16_t)(((uint16_t)g_m.ram[0x0200] << 8) | g_m.ram[0x0201]);
    printf("VSYNC IRQ counter after 60 frames: %u\n", (unsigned)vsync_cnt);
    assert(vsync_cnt >= 58 && vsync_cnt <= 61);

    /* Verify audio samples were produced (2 samples/line * 262 lines = 524/frame) */
    assert(audio_coco_available(&g_m.audio) > 0);

    printf("PASS: test_6809_diag\n");
    return 0;
}
