/*
 * CoCo2Go — Hardware-Accurate PIA0 8x7 Keyboard Matrix, Joystick & Auto-Shift Sequencer
 *
 * PIA0 Port B ($FF02): active-low column strobe (cols 0..7)
 * PIA0 Port A ($FF00): active-low row sense (bits 0..6 = rows 0..6, bit 7 = joy comparator)
 */
#ifndef COCO2GO_KEY_MATRIX_H
#define COCO2GO_KEY_MATRIX_H

#include <stdbool.h>
#include <stdint.h>

#define COCO_KEY_ROWS   7
#define COCO_KEY_COLS   8

/* Special CoCo matrix coordinates */
#define COCO_ROW_ENTER  6
#define COCO_COL_ENTER  0
#define COCO_ROW_CLEAR  6
#define COCO_COL_CLEAR  1
#define COCO_ROW_BREAK  6
#define COCO_COL_BREAK  2
#define COCO_ROW_SHIFT  6
#define COCO_COL_SHIFT  7

#define COCO_KEY_NONE   0xFFu
#define COCO_KEY_PACK(row, col) ((uint8_t)(((row) << 3) | ((col) & 7u)))
#define COCO_KEY_ROW(packed)    ((uint8_t)((packed) >> 3))
#define COCO_KEY_COL(packed)    ((uint8_t)((packed) & 7u))

typedef struct {
    /* Live physical/touch-held keys: col 0..7 -> bitmask of rows 0..6 (1 = pressed) */
    volatile uint8_t held_cols[COCO_KEY_COLS];

    /* External USB-C HID keyboard overlay (independent of touchscreen held_cols) */
    volatile uint8_t usb_cols[COCO_KEY_COLS];

    /* Macro sequencer overlay (for auto-shifted BASIC punctuation & USB serial typing) */
    volatile uint8_t macro_cols[COCO_KEY_COLS];

    /* Auto-shift / queued keystroke FIFO */
    uint8_t queue_key[64];
    bool    queue_shift[64];
    uint8_t queue_head;
    uint8_t queue_tail;

    /* Macro timing state machine (stepped once per 60 Hz frame) */
    uint8_t macro_phase;     /* 0=idle, 1=pre-shift, 2=hold-both, 3=post-shift, 4=gap */
    uint8_t macro_ticks;
    uint8_t macro_cur_key;
    bool    macro_cur_shift;

    /* Analog joysticks (0..63; 31 = center) and fire buttons (true = pressed) */
    volatile uint8_t joy_x[2];     /* 0 = Right joystick, 1 = Left joystick */
    volatile uint8_t joy_y[2];
    volatile bool    joy_btn[2];
} coco_key_matrix_t;

void    key_matrix_init(coco_key_matrix_t *km);
void    key_matrix_clear_all(coco_key_matrix_t *km);

/* Direct live key press/release (multi-touch safe) */
void    key_matrix_set(coco_key_matrix_t *km, uint8_t row, uint8_t col, bool down);

/* Queue a single timed keystroke (optionally with auto-SHIFT pre/post frames for BASIC POLCAT) */
bool    key_matrix_enqueue(coco_key_matrix_t *km, uint8_t row, uint8_t col, bool shift);

/* Translate standard ASCII char or string into queued CoCo matrix strokes */
bool    key_matrix_enqueue_ascii(coco_key_matrix_t *km, char ch);
void    key_matrix_enqueue_string(coco_key_matrix_t *km, const char *s);

/* Step macro sequencer once per NTSC frame (59.92 Hz) */
void    key_matrix_tick_frame(coco_key_matrix_t *km);

/* Evaluate PIA0 Port A ($FF00) bits 0..6 for a given active-low column strobe on $FF02 */
uint8_t key_matrix_scan_rows(const coco_key_matrix_t *km, uint8_t col_strobe);

/* Set joystick position (port: 0=right, 1=left; x,y in 0..63) */
void    key_matrix_set_joy(coco_key_matrix_t *km, uint8_t port, uint8_t x, uint8_t y, bool fire);

#endif /* COCO2GO_KEY_MATRIX_H */
