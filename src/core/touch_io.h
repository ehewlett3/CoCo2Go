/*
 * CoCo2Go — Character-Position Viewport Touchscreen Peripheral ($FF70-$FF77)
 *
 * Maps upper 240x180 portrait CoCo viewport touches to:
 *   Tier 1: KoalaPad / TRS-80 Touch Pad JOYSTK(0..1) + Right Fire Button (in Keyboard Mode)
 *   Tier 2: Virtual I/O registers $FF70-$FF77 (latched tap, col, row, PRINT @, px, char)
 *   Tier 3: Backing hardware for the custom TOUCH(0..7) BASIC function
 */
#ifndef COCO2GO_TOUCH_IO_H
#define COCO2GO_TOUCH_IO_H

#include <stdbool.h>
#include <stdint.h>
#include "key_matrix.h"

#define TOUCH_IO_BASE       0xFF70u
#define TOUCH_IO_END        0xFF77u

/* Status bits at $FF70 */
#define TCH_STAT_DOWN       0x01u
#define TCH_STAT_LATCH_TAP  0x02u
#define TCH_STAT_DRAG_CELL  0x04u
#define TCH_STAT_PRESENT    0x80u

/* Control bits written to $FF77 */
#define TCH_CTRL_CLR_LATCH  0x01u
#define TCH_CTRL_JOY_MIRROR 0x02u
#define TCH_CTRL_ON_RELEASE 0x04u
#define TCH_CTRL_FIRQ_EN    0x08u

typedef struct {
    volatile bool    down;
    volatile bool    latch_tap;
    volatile bool    latch_drag;
    volatile uint8_t touch_count;
    volatile uint8_t col;        /* 0..31, or 0xFF if untouched */
    volatile uint8_t row;        /* 0..15, or 0xFF if untouched */
    volatile uint8_t px_x;       /* 0..255 */
    volatile uint8_t px_y;       /* 0..191 */
    volatile uint8_t ctrl;       /* TCH_CTRL_* flags */
    volatile bool    firq_pending;

    /* Previous frame tracking for tap-on-down vs tap-on-release & drag */
    bool    prev_down;
    uint8_t prev_col;
    uint8_t prev_row;

    /* Arbitration: true when lower panel is in Joystick Mode (suppresses Tier 1 JOYSTK mirror) */
    volatile bool lower_joystick_active;
} coco_touch_io_t;

void    touch_io_init(coco_touch_io_t *tio);

/* Feed an upper-viewport touch (lcd_x in 0..239, lcd_y in 0..179). */
void    touch_io_update_viewport(coco_touch_io_t *tio, coco_key_matrix_t *km,
                                 bool down, uint16_t lcd_x, uint16_t lcd_y,
                                 uint8_t viewport_count);

/* Feed a viewport touch with custom viewport dimensions (e.g. 320x240 landscape). */
void    touch_io_update_viewport_sized(coco_touch_io_t *tio, coco_key_matrix_t *km,
                                       bool down, uint16_t lcd_x, uint16_t lcd_y,
                                       uint16_t vp_w, uint16_t vp_h,
                                       uint8_t viewport_count);

/* Convert a CoCo MC6847 VDG screen byte into standard ASCII (or raw 128..255 for SG) */
uint8_t touch_io_vdg_to_ascii(uint8_t vdg_byte);

/* CPU memory-mapped I/O read/write for $FF70-$FF77 */
uint8_t touch_io_read(coco_touch_io_t *tio, uint16_t addr,
                      const uint8_t *coco_ram, uint16_t vdg_base);
void    touch_io_write(coco_touch_io_t *tio, uint16_t addr, uint8_t val);

/* Read raw VDG byte at current touched cell (used by TOUCH(7)) */
uint8_t touch_io_raw_char(const coco_touch_io_t *tio,
                          const uint8_t *coco_ram, uint16_t vdg_base);

#endif /* COCO2GO_TOUCH_IO_H */
