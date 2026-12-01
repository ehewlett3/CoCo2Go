#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "hal_display.h"
#include "imu_orient.h"
#include "touch_io.h"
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

    /* 5. Test full-screen 320x240 landscape scaler (exact 5:4 upscale, 0 dropped glyph rows!) */
    hal_display_set_rotation(HAL_DISP_ROT_90);
    assert(hal_display_width() == 320u && hal_display_height() == 240u);
    for (uint16_t y = 0; y < 192; y++) {
        vdg_render_scanline(&vdg, y, ram, 0x0400, 0, 0x00);
    }
    video_scaler_present_landscape(&vdg, true, 31, 15);
    /* Reticle around bottom-right cell (31, 15): x=310..319, y=225..239 */
    assert(g_host_fb[239u * 320u + 319u] == hal_rgb565(0x00, 0xFF, 0xFF));
    /* Every row of 'E' in col 0 must have >= 7 glyph rows visible (upscaled 12->15) */
    for (uint16_t r = 0; r < 16; r++) {
        int glyph_rows_seen = 0;
        for (uint16_t y = (uint16_t)(r * 15u); y < (uint16_t)((r + 1u) * 15u); y++) {
            bool has_dark = false;
            for (uint16_t x = 0; x < 10; x++) {
                if (g_host_fb[y * 320u + x] == dark_px) has_dark = true;
            }
            if (has_dark) glyph_rows_seen++;
        }
        assert(glyph_rows_seen >= 7);
    }
    hal_display_set_rotation(HAL_DISP_ROT_0);

    /* 6. Test 320x240 landscape touch-to-cell mapping */
    coco_touch_io_t tio;
    touch_io_init(&tio);
    touch_io_update_viewport_sized(&tio, NULL, true, 315u, 232u, 320u, 240u, 1u);
    assert(tio.col == 31u && tio.row == 15u);
    touch_io_update_viewport_sized(&tio, NULL, true, 160u, 120u, 320u, 240u, 1u);
    assert(tio.col == 16u && tio.row == 8u);

    /* 7. Test QMI8658 IMU orientation detector (hysteresis, debounce & flat-table hold) */
    imu_orient_state_t imu;
    imu_orient_init(&imu);
    /* Start upright portrait (gravity on Y = 8192) */
    assert(imu_orient_update(&imu, 0, 8192, 0) == HAL_DISP_ROT_0);
    /* Rotate 90 deg CCW (gravity on +X = 8192): needs debounce before switching */
    hal_disp_rot_t r = HAL_DISP_ROT_0;
    for (int i = 0; i < 8; i++) {
        r = imu_orient_update(&imu, 8192, 0, 0);
    }
    assert(r == HAL_DISP_ROT_90);
    /* Lay flat on desk (gravity on Z = 8192) -> MUST hold ROT_90, never bounce! */
    for (int i = 0; i < 12; i++) {
        r = imu_orient_update(&imu, 0, 0, 8192);
    }
    assert(r == HAL_DISP_ROT_90);
    /* Rotate to opposite landscape (gravity on -X = -8192) -> switches to ROT_270 */
    for (int i = 0; i < 12; i++) {
        r = imu_orient_update(&imu, -8192, 0, 0);
    }
    assert(r == HAL_DISP_ROT_270);
    /* Return upright (gravity on Y = 8192) -> switches back to ROT_0 */
    for (int i = 0; i < 12; i++) {
        r = imu_orient_update(&imu, 0, 8192, 0);
    }
    assert(r == HAL_DISP_ROT_0);

    printf("PASS: test_vdg_render\n");
    return 0;
}
