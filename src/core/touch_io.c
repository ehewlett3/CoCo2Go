#include "touch_io.h"
#include <string.h>

void touch_io_init(coco_touch_io_t *tio) {
    memset(tio, 0, sizeof(*tio));
    tio->col = 0xFFu;
    tio->row = 0xFFu;
    tio->prev_col = 0xFFu;
    tio->prev_row = 0xFFu;
    /* Default: Tier 1 KoalaPad JOYSTK mirror ON (in Keyboard Mode), tap-on-down */
    tio->ctrl = TCH_CTRL_JOY_MIRROR;
}

void touch_io_update_viewport(coco_touch_io_t *tio, coco_key_matrix_t *km,
                              bool down, uint16_t lcd_x, uint16_t lcd_y,
                              uint8_t viewport_count) {
    touch_io_update_viewport_sized(tio, km, down, lcd_x, lcd_y, 240u, 180u, viewport_count);
}

void touch_io_update_viewport_sized(coco_touch_io_t *tio, coco_key_matrix_t *km,
                                    bool down, uint16_t lcd_x, uint16_t lcd_y,
                                    uint16_t vp_w, uint16_t vp_h,
                                    uint8_t viewport_count) {
    bool tap_on_release = (tio->ctrl & TCH_CTRL_ON_RELEASE) != 0;
    if (vp_w == 0u) vp_w = 240u;
    if (vp_h == 0u) vp_h = 180u;

    if (down) {
        if (lcd_x >= vp_w) lcd_x = (uint16_t)(vp_w - 1u);
        if (lcd_y >= vp_h) lcd_y = (uint16_t)(vp_h - 1u);

        /* Exact proportional 4:3 mapping: vp_w x vp_h -> 256x192 */
        uint8_t px_x = (uint8_t)((uint32_t)lcd_x * 256u / vp_w);
        uint8_t px_y = (uint8_t)((uint32_t)lcd_y * 192u / vp_h);
        uint8_t col  = (uint8_t)(px_x >> 3);    /* 0..31 */
        uint8_t row  = (uint8_t)(px_y / 12u);   /* 0..15 */
        if (row > 15u) row = 15u;

        tio->px_x = px_x;
        tio->px_y = px_y;
        tio->col  = col;
        tio->row  = row;
        tio->down = true;
        tio->touch_count = (viewport_count > 5u) ? 5u : viewport_count;

        if (!tio->prev_down) {
            if (!tap_on_release) {
                tio->latch_tap = true;
                if (tio->ctrl & TCH_CTRL_FIRQ_EN) {
                    tio->firq_pending = true;
                }
            }
        } else if (col != tio->prev_col || row != tio->prev_row) {
            tio->latch_drag = true;
        }

        tio->prev_col = col;
        tio->prev_row = row;

        /* Tier 1: Mirror to Right Joystick / KoalaPad only if lower Joystick Mode is OFF */
        if (km && (tio->ctrl & TCH_CTRL_JOY_MIRROR) && !tio->lower_joystick_active) {
            uint8_t jx = (uint8_t)(px_x >> 2); /* 0..63 -> INT(jx/2) == col */
            uint8_t jy = (uint8_t)(px_y / 3u); /* 0..63 -> INT(jy/4) == row */
            if (jy > 63u) jy = 63u;
            key_matrix_set_joy(km, 0, jx, jy, true);
        }
    } else {
        if (tio->prev_down && tap_on_release) {
            tio->latch_tap = true;
            if (tio->ctrl & TCH_CTRL_FIRQ_EN) {
                tio->firq_pending = true;
            }
        }
        tio->down = false;
        tio->touch_count = 0;

        /* Release fire button on Tier 1 mirror (leave last X/Y readable like KoalaPad!) */
        if (km && (tio->ctrl & TCH_CTRL_JOY_MIRROR) && !tio->lower_joystick_active) {
            km->joy_btn[0] = false;
        }
    }

    tio->prev_down = down;
}

uint8_t touch_io_vdg_to_ascii(uint8_t vdg_byte) {
    if (vdg_byte >= 0x80u) {
        return vdg_byte; /* Semigraphics block byte */
    }
    uint8_t code = (uint8_t)(vdg_byte & 0x3Fu);
    if (code < 0x20u) {
        return (uint8_t)(code + 0x40u); /* @, A-Z, [ \ ] ^ <- */
    }
    return code; /* Space, ! " # ... 0-9 : ; < = > ? */
}

uint8_t touch_io_raw_char(const coco_touch_io_t *tio,
                          const uint8_t *coco_ram, uint16_t vdg_base) {
    if (!coco_ram || tio->col > 31u || tio->row > 15u) {
        return 0x60u; /* VDG space */
    }
    uint16_t offset = (uint16_t)((tio->row << 5) | tio->col);
    return coco_ram[(uint16_t)(vdg_base + offset)];
}

uint8_t touch_io_read(coco_touch_io_t *tio, uint16_t addr,
                      const uint8_t *coco_ram, uint16_t vdg_base) {
    uint16_t pos = (tio->col <= 31u && tio->row <= 15u)
                       ? (uint16_t)((tio->row << 5) | tio->col)
                       : 0xFFFFu;

    switch (addr & 0x07u) {
        case 0: { /* $FF70 TCH_STAT */
            uint8_t st = TCH_STAT_PRESENT;
            if (tio->down)       st |= TCH_STAT_DOWN;
            if (tio->latch_tap)  st |= TCH_STAT_LATCH_TAP;
            if (tio->latch_drag) st |= TCH_STAT_DRAG_CELL;
            st |= (uint8_t)((tio->touch_count & 0x07u) << 4);
            return st;
        }
        case 1: /* $FF71 TCH_COL */
            return tio->col;
        case 2: /* $FF72 TCH_ROW */
            return tio->row;
        case 3: /* $FF73 TCH_POS_HI */
            return (uint8_t)(pos >> 8);
        case 4: /* $FF74 TCH_POS_LO */
            return (uint8_t)(pos & 0xFFu);
        case 5: /* $FF75 TCH_PX_X */
            return tio->px_x;
        case 6: /* $FF76 TCH_PX_Y */
            return tio->px_y;
        case 7: /* $FF77 TCH_CHAR (ASCII) */
            return touch_io_vdg_to_ascii(touch_io_raw_char(tio, coco_ram, vdg_base));
        default:
            return 0xFFu;
    }
}

void touch_io_write(coco_touch_io_t *tio, uint16_t addr, uint8_t val) {
    if ((addr & 0x07u) == 7u) { /* $FF77 TCH_CTRL */
        if (val & TCH_CTRL_CLR_LATCH) {
            tio->latch_tap = false;
            tio->latch_drag = false;
            tio->firq_pending = false;
        }
        /* Persist mode bits (bits 1..3) */
        tio->ctrl = (uint8_t)(val & (TCH_CTRL_JOY_MIRROR | TCH_CTRL_ON_RELEASE | TCH_CTRL_FIRQ_EN));
    }
}
