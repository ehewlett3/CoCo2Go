#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "hal_display.h"
#include "vdg_mc6847.h"
#include "video_scaler.h"

extern uint16_t g_host_fb[HAL_DISP_WIDTH * HAL_DISP_HEIGHT];

int main(void) {
    hal_display_init();
    video_scaler_init();

    coco_vdg_t vdg;
    vdg_init(&vdg);

    uint8_t ram[65536];
    memset(ram, 0, sizeof(ram));

    /* 1. Test Alphanumeric mode: normal 'A' ($41, bit6=1 -> dark green on bright green)
     *    and inverted 'A' ($01, bit6=0 -> bright green on dark green), plus text-safe scaler! */
    ram[0x0400] = 0x41;
    ram[0x0401] = 0x01;
    for (uint16_t y = 0; y < 12; y++) {
        vdg_render_scanline(&vdg, y, ram, 0x0400, 0, 0x00);
    }
    int dark_fg = 0, bright_bg = 0, inv_bright_fg = 0;
    for (uint16_t y = 0; y < 12; y++) {
        for (uint16_t x = 0; x < 8; x++) {
            if (vdg.fb[y * VDG_WIDTH + x] == VDG_COL_DARK_GREEN) dark_fg++;
            if (vdg.fb[y * VDG_WIDTH + x] == VDG_COL_GREEN) bright_bg++;
            if (vdg.fb[y * VDG_WIDTH + 8 + x] == VDG_COL_GREEN) inv_bright_fg++;
        }
    }
    assert(dark_fg > 10 && bright_bg > 60); /* Normal CoCo 'A': dark text on green bg */
    assert(inv_bright_fg == dark_fg);       /* Inverted CoCo 'A': green text on dark bg */

    /* Verify text-safe scaler preserves ALL 7 glyph rows (0 dropped glyph lines) on every text row! */
    for (uint16_t r = 0; r < 16; r++) ram[0x0400 + r * 32] = 0x45; /* 'E' in col 0 of all 16 rows */
    for (uint16_t y = 0; y < 192; y++) {
        vdg_render_scanline(&vdg, y, ram, 0x0400, 0, 0x00);
    }
    video_scaler_present(&vdg, false, 0, 0);
    uint16_t dark_px = vdg_get_palette_rgb565()[VDG_COL_DARK_GREEN];
    for (uint16_t r = 0; r < 16; r++) {
        uint16_t dy0 = (uint16_t)(r * VIEWPORT_H / 16u);
        uint16_t dy1 = (uint16_t)((r + 1u) * VIEWPORT_H / 16u);
        int glyph_rows_seen = 0;
        for (uint16_t y = dy0; y < dy1; y++) {
            bool has_dark = false;
            for (uint16_t x = 0; x < 7; x++) {
                if (g_host_fb[y * HAL_DISP_WIDTH + x] == dark_px) has_dark = true;
            }
            if (has_dark) glyph_rows_seen++;
        }
        assert(glyph_rows_seen == 7); /* Every single row of 'E' must have all 7 glyph rows! */
    }

    /* 2. Test PMODE 4 (RG6, A/G=1, GM=7, CSS=1 => pia1_pb = 0xF8) with NTSC Red/Blue artifacting */
    ram[0x0E00] = 0xAA; /* 10101010 -> even bit set -> Blue in RED_BLUE phase */
    ram[0x0E01] = 0x55; /* 01010101 -> odd bit set  -> Red  in RED_BLUE phase */
    ram[0x0E02] = 0xFF; /* 11111111 -> White */
    vdg.artifact_mode = VDG_ARTIFACT_RED_BLUE;
    vdg_render_scanline(&vdg, 0, ram, 0x0E00, 6, 0xF8);
    assert(vdg.fb[0] == VDG_COL_ART_BLUE);
    assert(vdg.fb[8] == VDG_COL_ART_RED);
    assert(vdg.fb[16] == VDG_COL_WHITE);

    /* 3. Flip NTSC artifact phase -> swaps Blue & Red */
    vdg.artifact_mode = VDG_ARTIFACT_BLUE_RED;
    vdg_render_scanline(&vdg, 0, ram, 0x0E00, 6, 0xF8);
    assert(vdg.fb[0] == VDG_COL_ART_RED);
    assert(vdg.fb[8] == VDG_COL_ART_BLUE);

    /* 4. Present via proportional 4:3 scaler with visual cell reticle at (0, 0) */
    video_scaler_present(&vdg, true, 0, 0);
    assert(g_host_fb[0] == hal_rgb565(0x00, 0xFF, 0xFF)); /* Top-left reticle corner pixel */

    printf("PASS: test_vdg_render\n");
    return 0;
}
