#include "key_matrix.h"
#include <string.h>

void key_matrix_init(coco_key_matrix_t *km) {
    memset(km, 0, sizeof(*km));
    km->joy_x[0] = 31;
    km->joy_y[0] = 31;
    km->joy_x[1] = 31;
    km->joy_y[1] = 31;
}

void key_matrix_clear_all(coco_key_matrix_t *km) {
    for (int c = 0; c < COCO_KEY_COLS; c++) {
        km->held_cols[c] = 0;
        km->usb_cols[c] = 0;
        km->macro_cols[c] = 0;
    }
    km->queue_head = 0;
    km->queue_tail = 0;
    km->macro_phase = 0;
    km->macro_ticks = 0;
}

void key_matrix_set(coco_key_matrix_t *km, uint8_t row, uint8_t col, bool down) {
    if (row >= COCO_KEY_ROWS || col >= COCO_KEY_COLS) {
        return;
    }
    uint8_t mask = (uint8_t)(1u << row);
    if (down) {
        km->held_cols[col] |= mask;
    } else {
        km->held_cols[col] &= (uint8_t)~mask;
    }
}

bool key_matrix_enqueue(coco_key_matrix_t *km, uint8_t row, uint8_t col, bool shift) {
    if (row >= COCO_KEY_ROWS || col >= COCO_KEY_COLS) {
        return false;
    }
    uint8_t next = (uint8_t)((km->queue_tail + 1u) & 63u);
    if (next == km->queue_head) {
        return false; /* queue full */
    }
    km->queue_key[km->queue_tail] = COCO_KEY_PACK(row, col);
    km->queue_shift[km->queue_tail] = shift;
    km->queue_tail = next;
    return true;
}

bool key_matrix_enqueue_ascii(coco_key_matrix_t *km, char ch) {
    if (ch >= 'a' && ch <= 'z') {
        ch = (char)(ch - 'a' + 'A');
    }
    if (ch == '\r' || ch == '\n') {
        return key_matrix_enqueue(km, COCO_ROW_ENTER, COCO_COL_ENTER, false);
    }
    if (ch == '\b' || ch == 0x7F) {
        return key_matrix_enqueue(km, 3, 5, false); /* LEFT arrow = CoCo backspace */
    }
    if (ch == 0x03 || ch == 0x1B) {
        return key_matrix_enqueue(km, COCO_ROW_BREAK, COCO_COL_BREAK, false);
    }
    if (ch == ' ') {
        return key_matrix_enqueue(km, 3, 7, false);
    }
    if (ch == '@') {
        return key_matrix_enqueue(km, 0, 0, false);
    }
    if (ch >= 'A' && ch <= 'G') return key_matrix_enqueue(km, 0, (uint8_t)(ch - 'A' + 1), false);
    if (ch >= 'H' && ch <= 'O') return key_matrix_enqueue(km, 1, (uint8_t)(ch - 'H'), false);
    if (ch >= 'P' && ch <= 'W') return key_matrix_enqueue(km, 2, (uint8_t)(ch - 'P'), false);
    if (ch >= 'X' && ch <= 'Z') return key_matrix_enqueue(km, 3, (uint8_t)(ch - 'X'), false);
    if (ch >= '0' && ch <= '7') return key_matrix_enqueue(km, 4, (uint8_t)(ch - '0'), false);
    if (ch == '8') return key_matrix_enqueue(km, 5, 0, false);
    if (ch == '9') return key_matrix_enqueue(km, 5, 1, false);

    switch (ch) {
        case ':':  return key_matrix_enqueue(km, 5, 2, false);
        case ';':  return key_matrix_enqueue(km, 5, 3, false);
        case ',':  return key_matrix_enqueue(km, 5, 4, false);
        case '-':  return key_matrix_enqueue(km, 5, 5, false);
        case '.':  return key_matrix_enqueue(km, 5, 6, false);
        case '/':  return key_matrix_enqueue(km, 5, 7, false);
        /* Shifted CoCo punctuation */
        case '!':  return key_matrix_enqueue(km, 4, 1, true);
        case '"':  return key_matrix_enqueue(km, 4, 2, true);
        case '#':  return key_matrix_enqueue(km, 4, 3, true);
        case '$':  return key_matrix_enqueue(km, 4, 4, true);
        case '%':  return key_matrix_enqueue(km, 4, 5, true);
        case '&':  return key_matrix_enqueue(km, 4, 6, true);
        case '\'': return key_matrix_enqueue(km, 4, 7, true);
        case '(':  return key_matrix_enqueue(km, 5, 0, true);
        case ')':  return key_matrix_enqueue(km, 5, 1, true);
        case '*':  return key_matrix_enqueue(km, 5, 2, true);
        case '+':  return key_matrix_enqueue(km, 5, 3, true);
        case '<':  return key_matrix_enqueue(km, 5, 4, true);
        case '=':  return key_matrix_enqueue(km, 5, 5, true);
        case '>':  return key_matrix_enqueue(km, 5, 6, true);
        case '?':  return key_matrix_enqueue(km, 5, 7, true);
        default:   return false;
    }
}

void key_matrix_enqueue_string(coco_key_matrix_t *km, const char *s) {
    if (!km || !s) return;
    while (*s) {
        key_matrix_enqueue_ascii(km, *s++);
    }
}

static void macro_clear(coco_key_matrix_t *km) {
    for (int c = 0; c < COCO_KEY_COLS; c++) {
        km->macro_cols[c] = 0;
    }
}

static void macro_set_bit(coco_key_matrix_t *km, uint8_t row, uint8_t col) {
    km->macro_cols[col] |= (uint8_t)(1u << row);
}

void key_matrix_tick_frame(coco_key_matrix_t *km) {
    if (km->macro_phase == 0) {
        if (km->queue_head == km->queue_tail) {
            return;
        }
        km->macro_cur_key = km->queue_key[km->queue_head];
        km->macro_cur_shift = km->queue_shift[km->queue_head];
        km->queue_head = (uint8_t)((km->queue_head + 1u) & 63u);
        macro_clear(km);
        if (km->macro_cur_shift) {
            /* Phase 1: assert SHIFT 1 frame before target key for BASIC POLCAT debounce */
            macro_set_bit(km, COCO_ROW_SHIFT, COCO_COL_SHIFT);
            km->macro_phase = 1;
            km->macro_ticks = 1;
        } else {
            /* Assert target key directly for 3 frames */
            macro_set_bit(km, COCO_KEY_ROW(km->macro_cur_key), COCO_KEY_COL(km->macro_cur_key));
            km->macro_phase = 2;
            km->macro_ticks = 3;
        }
        return;
    }

    if (km->macro_ticks > 1) {
        km->macro_ticks--;
        return;
    }

    if (km->macro_phase == 1) {
        /* Phase 2: hold both SHIFT and target key for 3 frames */
        macro_set_bit(km, COCO_ROW_SHIFT, COCO_COL_SHIFT);
        macro_set_bit(km, COCO_KEY_ROW(km->macro_cur_key), COCO_KEY_COL(km->macro_cur_key));
        km->macro_phase = 2;
        km->macro_ticks = 3;
    } else if (km->macro_phase == 2) {
        macro_clear(km);
        if (km->macro_cur_shift) {
            /* Phase 3: release target key first, keep SHIFT 1 frame */
            macro_set_bit(km, COCO_ROW_SHIFT, COCO_COL_SHIFT);
            km->macro_phase = 3;
            km->macro_ticks = 1;
        } else {
            /* Phase 4: 2-frame inter-key gap so BASIC sees key-up */
            km->macro_phase = 4;
            km->macro_ticks = 2;
        }
    } else if (km->macro_phase == 3) {
        macro_clear(km);
        km->macro_phase = 4;
        km->macro_ticks = 2;
    } else {
        macro_clear(km);
        km->macro_phase = 0;
        km->macro_ticks = 0;
    }
}

uint8_t key_matrix_scan_rows(const coco_key_matrix_t *km, uint8_t col_strobe) {
    uint8_t rows = 0x7Fu; /* bits 0..6 pulled high when unpressed */
    for (int col = 0; col < COCO_KEY_COLS; col++) {
        if (!(col_strobe & (1u << col))) {
            uint8_t pressed = (uint8_t)(km->held_cols[col] | km->usb_cols[col] | km->macro_cols[col]);
            rows &= (uint8_t)~pressed;
        }
    }
    /* Joystick fire buttons pull PA0 (Right) and PA1 (Left) active-low */
    if (km->joy_btn[0]) rows &= (uint8_t)~0x01u;
    if (km->joy_btn[1]) rows &= (uint8_t)~0x02u;
    return rows;
}

void key_matrix_set_joy(coco_key_matrix_t *km, uint8_t port, uint8_t x, uint8_t y, bool fire) {
    if (port > 1) return;
    if (x > 63) x = 63;
    if (y > 63) y = 63;
    km->joy_x[port] = x;
    km->joy_y[port] = y;
    km->joy_btn[port] = fire;
}
