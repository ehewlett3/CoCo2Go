#include "video_scaler.h"
#include "hal_display.h"

/* Two 16-line RGB565 ping-pong strip buffers (2 x 320 x 16 x 2 = 20,480 bytes) */
static uint16_t s_strip_buf[2][VIEWPORT_LAND_W * HAL_STRIP_LINES];

/* Precomputed coordinate lookup tables (zero division per pixel):
 *   - Portrait GFX:  proportional 16:15 downscale (256x192 -> 240x180)
 *   - Portrait TEXT: drops ONLY blank MC6847 margin col 0 and blank row 0,
 *                    preserving 100% of all 5x7 glyph rows (3..9) & cols (2..6)
 *   - Landscape:     exact 5:4 upscale (256x192 -> 320x240, 10x15 px/cell, 0 dropped px!) */
static uint16_t s_x_map_gfx[VIEWPORT_W];
static uint16_t s_y_map_gfx[VIEWPORT_H];
static uint16_t s_x_map_text[VIEWPORT_W];
static uint16_t s_y_map_text[VIEWPORT_H];
static uint16_t s_x_map_land[VIEWPORT_LAND_W];
static uint16_t s_y_map_land[VIEWPORT_LAND_H];
static bool     s_inited = false;

void video_scaler_init(void) {
    if (s_inited) return;

    for (uint16_t x = 0; x < VIEWPORT_W; x++) {
        s_x_map_gfx[x] = (uint16_t)((uint32_t)x * VDG_WIDTH / VIEWPORT_W);
    }
    for (uint16_t y = 0; y < VIEWPORT_H; y++) {
        s_y_map_gfx[y] = (uint16_t)((uint32_t)y * VDG_HEIGHT / VIEWPORT_H);
    }

    /* Text-safe horizontal map: 32 cols of 8px -> 240px (alternating 7px and 8px).
     * On 7px cells, skip ONLY blank left margin col 0 (bit 7 = 0 for all 64 MC6847 glyphs). */
    for (uint16_t col = 0; col < 32u; col++) {
        uint16_t dx0 = (uint16_t)((uint32_t)col * VIEWPORT_W / 32u);
        uint16_t dx1 = (uint16_t)((uint32_t)(col + 1u) * VIEWPORT_W / 32u);
        uint16_t w = (uint16_t)(dx1 - dx0); /* 7 or 8 */
        uint16_t sx_base = (uint16_t)(col * 8u);
        uint16_t skip = (w < 8u) ? 1u : 0u;
        for (uint16_t i = 0; i < w && (dx0 + i) < VIEWPORT_W; i++) {
            s_x_map_text[dx0 + i] = (uint16_t)(sx_base + skip + i);
        }
    }

    /* Text-safe vertical map: 16 rows of 12px -> 180px (twelve 11px rows + four 12px rows).
     * On 11px rows, skip ONLY blank top margin scanline 0 (glyphs live on scanlines 3..9!). */
    for (uint16_t row = 0; row < 16u; row++) {
        uint16_t dy0 = (uint16_t)((uint32_t)row * VIEWPORT_H / 16u);
        uint16_t dy1 = (uint16_t)((uint32_t)(row + 1u) * VIEWPORT_H / 16u);
        uint16_t h = (uint16_t)(dy1 - dy0); /* 11 or 12 */
        uint16_t sy_base = (uint16_t)(row * 12u);
        uint16_t skip = (h < 12u) ? 1u : 0u;
        for (uint16_t i = 0; i < h && (dy0 + i) < VIEWPORT_H; i++) {
            s_y_map_text[dy0 + i] = (uint16_t)(sy_base + skip + i);
        }
    }

    /* Full-screen landscape exact 5:4 upscale (256x192 -> 320x240):
     * 32 cols x 10px = 320px and 16 rows x 15px = 240px, zero dropped pixels! */
    for (uint16_t x = 0; x < VIEWPORT_LAND_W; x++) {
        s_x_map_land[x] = (uint16_t)((uint32_t)x * VDG_WIDTH / VIEWPORT_LAND_W);
    }
    for (uint16_t y = 0; y < VIEWPORT_LAND_H; y++) {
        s_y_map_land[y] = (uint16_t)((uint32_t)y * VDG_HEIGHT / VIEWPORT_LAND_H);
    }

    s_inited = true;
}

uint16_t *video_scaler_get_strip_buf(int idx) {
    return s_strip_buf[idx & 1];
}

static void present_viewport(const coco_vdg_t *vdg,
                             uint16_t vp_w, uint16_t vp_h,
                             const uint16_t *x_map, const uint16_t *y_map,
                             bool show_reticle,
                             uint8_t reticle_col,
                             uint8_t reticle_row) {
    if (!s_inited) video_scaler_init();

    const uint16_t *pal = vdg_get_palette_rgb565();
    uint16_t rx0 = 0, rx1 = 0, ry0 = 0, ry1 = 0;
    uint16_t reticle_color = hal_rgb565(0x00, 0xFF, 0xFF); /* Bright cyan cell box */

    if (show_reticle && reticle_col < 32u && reticle_row < 16u) {
        rx0 = (uint16_t)((uint32_t)reticle_col * vp_w / 32u);
        rx1 = (uint16_t)((uint32_t)(reticle_col + 1u) * vp_w / 32u - 1u);
        ry0 = (uint16_t)((uint32_t)reticle_row * vp_h / 16u);
        ry1 = (uint16_t)((uint32_t)(reticle_row + 1u) * vp_h / 16u - 1u);
    } else {
        show_reticle = false;
    }

    int buf_idx = 0;
    for (uint16_t y0 = 0; y0 < vp_h; y0 += HAL_STRIP_LINES) {
        uint16_t strip_h = HAL_STRIP_LINES;
        if (y0 + strip_h > vp_h) {
            strip_h = (uint16_t)(vp_h - y0);
        }

        uint16_t *dst = s_strip_buf[buf_idx];
        for (uint16_t dy = 0; dy < strip_h; dy++) {
            uint16_t y = (uint16_t)(y0 + dy);
            const uint8_t *src_row = &vdg->fb[y_map[y] * VDG_WIDTH];
            uint16_t *out_row = &dst[dy * vp_w];

            for (uint16_t x = 0; x < vp_w; x++) {
                out_row[x] = pal[src_row[x_map[x]] & 0x0Fu];
            }

            /* Overlay 1-pixel visual character cell reticle directly in strip buffer */
            if (show_reticle && y >= ry0 && y <= ry1) {
                if (y == ry0 || y == ry1) {
                    for (uint16_t x = rx0; x <= rx1; x++) {
                        out_row[x] = reticle_color;
                    }
                } else {
                    out_row[rx0] = reticle_color;
                    out_row[rx1] = reticle_color;
                }
            }
        }

        /* Overlap CPU rendering of next strip with SPI DMA of this strip */
        hal_display_blit_window(0, y0, (uint16_t)(vp_w - 1u), (uint16_t)(y0 + strip_h - 1u),
                                dst, false);
        buf_idx ^= 1;
    }

    hal_display_wait_idle();
}

void video_scaler_present(const coco_vdg_t *vdg,
                          bool show_reticle,
                          uint8_t reticle_col,
                          uint8_t reticle_row) {
    if (!s_inited) video_scaler_init();
    const uint16_t *x_map = vdg->is_graphics ? s_x_map_gfx : s_x_map_text;
    const uint16_t *y_map = vdg->is_graphics ? s_y_map_gfx : s_y_map_text;
    present_viewport(vdg, VIEWPORT_W, VIEWPORT_H, x_map, y_map,
                     show_reticle, reticle_col, reticle_row);
}

void video_scaler_present_landscape(const coco_vdg_t *vdg,
                                    bool show_reticle,
                                    uint8_t reticle_col,
                                    uint8_t reticle_row) {
    if (!s_inited) video_scaler_init();
    present_viewport(vdg, VIEWPORT_LAND_W, VIEWPORT_LAND_H,
                     s_x_map_land, s_y_map_land,
                     show_reticle, reticle_col, reticle_row);
}
