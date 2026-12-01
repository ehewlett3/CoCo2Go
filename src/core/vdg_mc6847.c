#include "vdg_mc6847.h"
#include "hal_display.h"
#include "font-6847.h"
#include "font-6847t1.h"
#include <string.h>

static uint16_t s_palette_rgb565[16];
static bool     s_palette_ready = false;

static void init_palette_once(void) {
    if (s_palette_ready) return;
    s_palette_rgb565[VDG_COL_BLACK]       = hal_rgb565(0x00, 0x00, 0x00);
    s_palette_rgb565[VDG_COL_GREEN]       = hal_rgb565(0x0C, 0xEA, 0x24);
    s_palette_rgb565[VDG_COL_YELLOW]      = hal_rgb565(0xF8, 0xFA, 0x35);
    s_palette_rgb565[VDG_COL_BLUE]        = hal_rgb565(0x28, 0x38, 0xF0);
    s_palette_rgb565[VDG_COL_RED]         = hal_rgb565(0xE0, 0x24, 0x24);
    s_palette_rgb565[VDG_COL_BUFF]        = hal_rgb565(0xF0, 0xF0, 0xE0);
    s_palette_rgb565[VDG_COL_CYAN]        = hal_rgb565(0x20, 0xE0, 0xD0);
    s_palette_rgb565[VDG_COL_MAGENTA]     = hal_rgb565(0xE8, 0x30, 0xE8);
    s_palette_rgb565[VDG_COL_ORANGE]      = hal_rgb565(0xF8, 0x70, 0x10);
    s_palette_rgb565[VDG_COL_DARK_GREEN]  = hal_rgb565(0x00, 0x22, 0x04);
    s_palette_rgb565[VDG_COL_DARK_ORANGE] = hal_rgb565(0x4A, 0x16, 0x00);
    s_palette_rgb565[VDG_COL_ART_RED]     = hal_rgb565(0xFF, 0x4C, 0x18);
    s_palette_rgb565[VDG_COL_ART_BLUE]    = hal_rgb565(0x20, 0x98, 0xFF);
    s_palette_rgb565[VDG_COL_ART_ORANGE]  = hal_rgb565(0xFF, 0x6C, 0x20);
    s_palette_rgb565[VDG_COL_ART_CYAN]    = hal_rgb565(0x20, 0xC8, 0xFF);
    s_palette_rgb565[VDG_COL_WHITE]       = hal_rgb565(0xFF, 0xFF, 0xFF);
    s_palette_ready = true;
}

void vdg_init(coco_vdg_t *vdg) {
    init_palette_once();
    memset(vdg, 0, sizeof(*vdg));
    vdg->artifact_mode = VDG_ARTIFACT_RED_BLUE;
    vdg->use_t1_font = false; /* Authentic CoCo 1 MC6847 default */
    vdg->border_color_idx = VDG_COL_DARK_GREEN;
}

const uint16_t *vdg_get_palette_rgb565(void) {
    init_palette_once();
    return s_palette_rgb565;
}

/* Color lookup tables for CSS=0 and CSS=1 */
static const uint8_t k_css_colors[2][4] = {
    { VDG_COL_GREEN, VDG_COL_YELLOW, VDG_COL_BLUE,    VDG_COL_RED    },
    { VDG_COL_BUFF,  VDG_COL_CYAN,   VDG_COL_MAGENTA, VDG_COL_ORANGE }
};

/* Semigraphics 4 color table (3-bit color field 0..7) */
static const uint8_t k_sg4_colors[8] = {
    VDG_COL_GREEN, VDG_COL_YELLOW, VDG_COL_BLUE,    VDG_COL_RED,
    VDG_COL_BUFF,  VDG_COL_CYAN,   VDG_COL_MAGENTA, VDG_COL_ORANGE
};

static inline void draw_cg_line(uint8_t *dst, const uint8_t *src,
                                uint16_t bytes_per_row, uint8_t css) {
    const uint8_t *pal = k_css_colors[css];
    uint16_t px_per_pixel = (uint16_t)(256u / (bytes_per_row * 4u));
    uint16_t x = 0;
    for (uint16_t i = 0; i < bytes_per_row; i++) {
        uint8_t b = src[i];
        uint8_t c0 = pal[(b >> 6) & 3u];
        uint8_t c1 = pal[(b >> 4) & 3u];
        uint8_t c2 = pal[(b >> 2) & 3u];
        uint8_t c3 = pal[b & 3u];
        for (uint16_t k = 0; k < px_per_pixel; k++) dst[x++] = c0;
        for (uint16_t k = 0; k < px_per_pixel; k++) dst[x++] = c1;
        for (uint16_t k = 0; k < px_per_pixel; k++) dst[x++] = c2;
        for (uint16_t k = 0; k < px_per_pixel; k++) dst[x++] = c3;
    }
}

static inline void draw_rg_line(uint8_t *dst, const uint8_t *src,
                                uint16_t bytes_per_row, uint8_t css,
                                vdg_artifact_mode_t artifact_mode) {
    uint8_t fg = css ? VDG_COL_BUFF : VDG_COL_GREEN;
    uint8_t bg = VDG_COL_BLACK;

    /* PMODE 4 (256x192 2-color) with NTSC artifacting when CSS=1 (Buff/Black) */
    if (bytes_per_row == 32u && css && artifact_mode != VDG_ARTIFACT_OFF) {
        uint8_t c_even = (artifact_mode == VDG_ARTIFACT_RED_BLUE) ? VDG_COL_ART_BLUE : VDG_COL_ART_RED;
        uint8_t c_odd  = (artifact_mode == VDG_ARTIFACT_RED_BLUE) ? VDG_COL_ART_RED  : VDG_COL_ART_BLUE;
        uint16_t x = 0;
        for (uint16_t i = 0; i < 32u; i++) {
            uint8_t b = src[i];
            for (int pair = 3; pair >= 0; pair--) {
                uint8_t bits = (uint8_t)((b >> (pair * 2)) & 3u);
                uint8_t p0, p1;
                if (bits == 0u) {
                    p0 = p1 = VDG_COL_BLACK;
                } else if (bits == 3u) {
                    p0 = p1 = VDG_COL_WHITE;
                } else if (bits == 2u) {
                    p0 = p1 = c_even;
                } else {
                    p0 = p1 = c_odd;
                }
                dst[x++] = p0;
                dst[x++] = p1;
            }
        }
        return;
    }

    uint16_t px_per_bit = (uint16_t)(256u / (bytes_per_row * 8u));
    uint16_t x = 0;
    for (uint16_t i = 0; i < bytes_per_row; i++) {
        uint8_t b = src[i];
        for (int bit = 7; bit >= 0; bit--) {
            uint8_t c = (b & (1u << bit)) ? fg : bg;
            for (uint16_t k = 0; k < px_per_bit; k++) {
                dst[x++] = c;
            }
        }
    }
}

void vdg_render_scanline(coco_vdg_t *vdg,
                         uint16_t y,
                         const uint8_t *ram,
                         uint16_t sam_vdg_base,
                         uint8_t  sam_v_mode,
                         uint8_t  pia1_pb) {
    if (y >= VDG_HEIGHT) return;

    uint8_t *dst = &vdg->fb[y * VDG_WIDTH];
    /* PIA1 Port B ($FF22): bit7=A/G, bit6=GM2, bit5=GM1, bit4=GM0/INT_EXT, bit3=CSS */
    bool    ag   = (pia1_pb & 0x80u) != 0;
    uint8_t gm   = (uint8_t)((pia1_pb >> 4) & 0x07u);
    uint8_t css  = (uint8_t)((pia1_pb >> 3) & 0x01u);
    if (y == 0u || y == 96u) {
        vdg->is_graphics = ag;
    }

    if (!ag) {
        /* Alphanumeric / Semigraphics 4 / Semigraphics 6 */
        bool int_ext = (pia1_pb & 0x10u) != 0; /* GM0 doubles as INT/EXT (SG6) */
        vdg->border_color_idx = VDG_COL_BLACK;

        uint16_t text_row = y / 12u;
        uint16_t glyph_y  = y % 12u;
        /* SAM V modes allow SG8/SG12/SG24 variants via finer row step */
        uint16_t row_step = 32u;
        uint16_t v_row = text_row;
        if (sam_v_mode == 2u) {
            v_row = y / 3u;  /* SG8 (64x64) */
        } else if (sam_v_mode == 4u) {
            v_row = y / 2u;  /* SG12 (64x96) */
        } else if (sam_v_mode == 6u) {
            v_row = y;       /* SG24 (64x192) */
        }

        uint16_t row_addr = (uint16_t)(sam_vdg_base + v_row * row_step);
        uint8_t fg_normal = css ? VDG_COL_ORANGE : VDG_COL_GREEN;
        uint8_t bg_normal = css ? VDG_COL_DARK_ORANGE : VDG_COL_DARK_GREEN;

        for (uint16_t col = 0; col < 32u; col++) {
            uint8_t ch = ram[(uint16_t)(row_addr + col)];
            uint8_t *cell = dst + col * 8u;

            if (ch & 0x80u) {
                /* Semigraphics */
                if (!int_ext) {
                    /* SG4: bits 6..4 = color (0..7), bits 3..0 = 2x2 sub-blocks */
                    uint8_t fg = k_sg4_colors[(ch >> 4) & 7u];
                    bool left_on, right_on;
                    if (glyph_y < 6u) {
                        left_on  = (ch & 0x08u) != 0;
                        right_on = (ch & 0x04u) != 0;
                    } else {
                        left_on  = (ch & 0x02u) != 0;
                        right_on = (ch & 0x01u) != 0;
                    }
                    uint8_t lc = left_on  ? fg : VDG_COL_BLACK;
                    uint8_t rc = right_on ? fg : VDG_COL_BLACK;
                    cell[0] = cell[1] = cell[2] = cell[3] = lc;
                    cell[4] = cell[5] = cell[6] = cell[7] = rc;
                } else {
                    /* SG6: bits 7..6 = color (in active CSS), bits 5..0 = 2x3 sub-blocks */
                    uint8_t fg = k_css_colors[css][(ch >> 6) & 3u];
                    bool left_on, right_on;
                    if (glyph_y < 4u) {
                        left_on  = (ch & 0x20u) != 0;
                        right_on = (ch & 0x10u) != 0;
                    } else if (glyph_y < 8u) {
                        left_on  = (ch & 0x08u) != 0;
                        right_on = (ch & 0x04u) != 0;
                    } else {
                        left_on  = (ch & 0x02u) != 0;
                        right_on = (ch & 0x01u) != 0;
                    }
                    uint8_t lc = left_on  ? fg : VDG_COL_BLACK;
                    uint8_t rc = right_on ? fg : VDG_COL_BLACK;
                    cell[0] = cell[1] = cell[2] = cell[3] = lc;
                    cell[4] = cell[5] = cell[6] = cell[7] = rc;
                }
            } else {
                /* Internal Alphanumeric 8x12 character.
                 * Hardware MC6847 wiring on CoCo: D6 (0x40) -> INV pin.
                 *   bit 6 = 1 ($40..$7F, standard CoCo screen): dark text on bright green/orange
                 *   bit 6 = 0 ($00..$3F, inverted CoCo text):   bright green/orange text on dark */
                bool inv = (ch & 0x40u) != 0;
                uint8_t fg = inv ? bg_normal : fg_normal;
                uint8_t bg = inv ? fg_normal : bg_normal;
                uint8_t bits;

                if (vdg->use_t1_font) {
                    /* MC6847T1 (CoCo 2B): lowercase when INT/EXT=1 and bit 6=0 */
                    uint8_t idx = (uint8_t)(int_ext ? (ch & 0x7Fu) : ((ch & 0x3Fu) | 0x40u));
                    bits = font_6847t1[idx * 12u + glyph_y];
                    if (int_ext) {
                        fg = bg_normal;
                        bg = fg_normal;
                    }
                } else {
                    /* Original CoCo 1 MC6847: 64-char internal ROM */
                    uint8_t idx = (uint8_t)(ch & 0x3Fu);
                    bits = font_6847[idx * 12u + glyph_y];
                }

                /* font_6847 stores 5x7 glyph in bits 5..1 (centered in 8px cell) */
                cell[0] = (bits & 0x80u) ? fg : bg;
                cell[1] = (bits & 0x40u) ? fg : bg;
                cell[2] = (bits & 0x20u) ? fg : bg;
                cell[3] = (bits & 0x10u) ? fg : bg;
                cell[4] = (bits & 0x08u) ? fg : bg;
                cell[5] = (bits & 0x04u) ? fg : bg;
                cell[6] = (bits & 0x02u) ? fg : bg;
                cell[7] = (bits & 0x01u) ? fg : bg;
            }
        }
        return;
    }

    /* Graphics Modes (A/G = 1): GM2..GM0 selects CG1..RG6 */
    vdg->border_color_idx = css ? VDG_COL_BUFF : VDG_COL_GREEN;
    uint16_t bytes_per_row;
    uint16_t lines_per_row;
    bool is_rg;

    switch (gm) {
        case 0: bytes_per_row = 16; lines_per_row = 3; is_rg = false; break; /* CG1 64x64x4   */
        case 1: bytes_per_row = 16; lines_per_row = 3; is_rg = true;  break; /* RG1 128x64x2  */
        case 2: bytes_per_row = 32; lines_per_row = 3; is_rg = false; break; /* CG2 128x64x4  */
        case 3: bytes_per_row = 16; lines_per_row = 2; is_rg = true;  break; /* RG2 128x96x2  */
        case 4: bytes_per_row = 32; lines_per_row = 2; is_rg = false; break; /* CG3 128x96x4  */
        case 5: bytes_per_row = 16; lines_per_row = 1; is_rg = true;  break; /* RG3 128x192x2 */
        case 6: bytes_per_row = 32; lines_per_row = 1; is_rg = false; break; /* CG6 128x192x4 */
        default:bytes_per_row = 32; lines_per_row = 1; is_rg = true;  break; /* RG6 256x192x2 */
    }

    uint16_t v_row = y / lines_per_row;
    uint16_t addr  = (uint16_t)(sam_vdg_base + v_row * bytes_per_row);

    /* Handle potential 64KB wrap safely */
    uint8_t line_buf[32];
    for (uint16_t i = 0; i < bytes_per_row; i++) {
        line_buf[i] = ram[(uint16_t)(addr + i)];
    }

    if (is_rg) {
        draw_rg_line(dst, line_buf, bytes_per_row, css, vdg->artifact_mode);
    } else {
        draw_cg_line(dst, line_buf, bytes_per_row, css);
    }
}
