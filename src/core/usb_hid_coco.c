#include "usb_hid_coco.h"
#include <string.h>

/* Standard USB HID Usage Page 0x07 (Keyboard/Keypad) keycodes */
#define HID_KEY_A           0x04u
#define HID_KEY_Z           0x1Du
#define HID_KEY_1           0x1Eu
#define HID_KEY_9           0x26u
#define HID_KEY_0           0x27u
#define HID_KEY_ENTER       0x28u
#define HID_KEY_ESC         0x29u
#define HID_KEY_BACKSPACE   0x2Au
#define HID_KEY_TAB         0x2Bu
#define HID_KEY_SPACE       0x2Cu
#define HID_KEY_MINUS       0x2Du  /* - / _ */
#define HID_KEY_EQUAL       0x2Eu  /* = / + */
#define HID_KEY_LBRACKET    0x2Fu  /* [ / { */
#define HID_KEY_RBRACKET    0x30u  /* ] / } */
#define HID_KEY_BACKSLASH   0x31u
#define HID_KEY_SEMICOLON   0x33u  /* ; / : */
#define HID_KEY_APOSTROPHE  0x34u  /* ' / " */
#define HID_KEY_GRAVE       0x35u
#define HID_KEY_COMMA       0x36u  /* , / < */
#define HID_KEY_PERIOD      0x37u  /* . / > */
#define HID_KEY_SLASH       0x38u  /* / / ? */
#define HID_KEY_F1          0x3Au
#define HID_KEY_F2          0x3Bu
#define HID_KEY_F3          0x3Cu
#define HID_KEY_F4          0x3Du
#define HID_KEY_F5          0x3Eu
#define HID_KEY_F6          0x3Fu
#define HID_KEY_F10         0x43u
#define HID_KEY_HOME        0x4Au
#define HID_KEY_DELETE      0x4Cu
#define HID_KEY_RIGHT       0x4Fu
#define HID_KEY_LEFT        0x50u
#define HID_KEY_DOWN        0x51u
#define HID_KEY_UP          0x52u

/* HID modifier bitmask */
#define HID_MOD_LCTRL       0x01u
#define HID_MOD_LSHIFT      0x02u
#define HID_MOD_RCTRL       0x10u
#define HID_MOD_RSHIFT      0x20u

void usb_hid_coco_init(coco_usb_hid_state_t *st) {
    memset(st, 0, sizeof(*st));
}

void usb_hid_coco_clear(coco_usb_hid_state_t *st, coco_key_matrix_t *km) {
    memset(st, 0, sizeof(*st));
    if (km) {
        for (int c = 0; c < COCO_KEY_COLS; c++) {
            km->usb_cols[c] = 0;
        }
    }
}

static bool key_in_prev(const coco_usb_hid_state_t *st, uint8_t kc) {
    for (int i = 0; i < 6; i++) {
        if (st->prev_keys[i] == kc) return true;
    }
    return false;
}

static void set_mat(uint8_t cols[COCO_KEY_COLS], uint8_t row, uint8_t col) {
    if (row < COCO_KEY_ROWS && col < COCO_KEY_COLS) {
        cols[col] |= (uint8_t)(1u << row);
    }
}

/* Map a single US-QWERTY HID keycode + shift state onto CoCo matrix (row, col, want_shift).
 * Returns false if the key has no CoCo matrix equivalent (e.g. F-keys).
 * *shift_override: -1 = leave shift as physical, 0 = force CoCo SHIFT OFF, 1 = force CoCo SHIFT ON */
static bool map_hid_to_coco(uint8_t kc, bool shift, bool ctrl,
                            uint8_t *out_row, uint8_t *out_col, int *shift_override) {
    *shift_override = -1;

    /* Ctrl+C -> CoCo BREAK */
    if (ctrl && kc == (HID_KEY_A + ('C' - 'A'))) {
        *out_row = COCO_ROW_BREAK;
        *out_col = COCO_COL_BREAK;
        *shift_override = 0;
        return true;
    }

    /* Letters A..Z */
    if (kc >= HID_KEY_A && kc <= HID_KEY_Z) {
        uint8_t idx = (uint8_t)(kc - HID_KEY_A);
        if (idx <= 6u)       { *out_row = 0; *out_col = (uint8_t)(idx + 1u); }       /* A..G */
        else if (idx <= 14u) { *out_row = 1; *out_col = (uint8_t)(idx - 7u); }       /* H..O */
        else if (idx <= 22u) { *out_row = 2; *out_col = (uint8_t)(idx - 15u); }      /* P..W */
        else                 { *out_row = 3; *out_col = (uint8_t)(idx - 23u); }      /* X..Z */
        return true;
    }

    /* Digits 0..9 + US-QWERTY shifted symbols */
    if (kc >= HID_KEY_1 && kc <= HID_KEY_0) {
        if (!shift) {
            if (kc == HID_KEY_0)      { *out_row = 4; *out_col = 0; }
            else if (kc <= 0x24u)     { *out_row = 4; *out_col = (uint8_t)(kc - HID_KEY_1 + 1u); } /* 1..7 */
            else if (kc == 0x25u)     { *out_row = 5; *out_col = 0; } /* 8 */
            else                      { *out_row = 5; *out_col = 1; } /* 9 */
            *shift_override = 0;
            return true;
        }
        /* Shifted US-QWERTY digit row: ! @ # $ % ^ & * ( ) */
        switch (kc) {
            case 0x1Eu: *out_row = 4; *out_col = 1; *shift_override = 1; return true; /* ! -> SHF+1 */
            case 0x1Fu: *out_row = 0; *out_col = 0; *shift_override = 0; return true; /* @ -> unshifted @ */
            case 0x20u: *out_row = 4; *out_col = 3; *shift_override = 1; return true; /* # -> SHF+3 */
            case 0x21u: *out_row = 4; *out_col = 4; *shift_override = 1; return true; /* $ -> SHF+4 */
            case 0x22u: *out_row = 4; *out_col = 5; *shift_override = 1; return true; /* % -> SHF+5 */
            case 0x23u: *out_row = 3; *out_col = 3; *shift_override = 0; return true; /* ^ -> CoCo UP/exponent */
            case 0x24u: *out_row = 4; *out_col = 6; *shift_override = 1; return true; /* & -> SHF+6 */
            case 0x25u: *out_row = 5; *out_col = 2; *shift_override = 1; return true; /* * -> SHF+: */
            case 0x26u: *out_row = 5; *out_col = 0; *shift_override = 1; return true; /* ( -> SHF+8 */
            case 0x27u: *out_row = 5; *out_col = 1; *shift_override = 1; return true; /* ) -> SHF+9 */
            default: return false;
        }
    }

    /* Special & punctuation keys */
    switch (kc) {
        case HID_KEY_ENTER:     *out_row = COCO_ROW_ENTER; *out_col = COCO_COL_ENTER; *shift_override = 0; return true;
        case HID_KEY_ESC:       *out_row = COCO_ROW_BREAK; *out_col = COCO_COL_BREAK; *shift_override = 0; return true;
        case HID_KEY_HOME:
        case HID_KEY_DELETE:    *out_row = COCO_ROW_CLEAR; *out_col = COCO_COL_CLEAR; *shift_override = 0; return true;
        case HID_KEY_BACKSPACE: *out_row = 3; *out_col = 5; *shift_override = 0; return true; /* CoCo LEFT */
        case HID_KEY_SPACE:     *out_row = 3; *out_col = 7; return true;
        case HID_KEY_UP:        *out_row = 3; *out_col = 3; return true;
        case HID_KEY_DOWN:      *out_row = 3; *out_col = 4; return true;
        case HID_KEY_LEFT:      *out_row = 3; *out_col = 5; return true;
        case HID_KEY_RIGHT:     *out_row = 3; *out_col = 6; return true;
        case HID_KEY_TAB:       *out_row = 3; *out_col = 6; *shift_override = 0; return true;

        case HID_KEY_MINUS:     /* '-' -> unshifted '-'; '_' -> SHF+'-' (closest) */
            *out_row = 5; *out_col = 5; *shift_override = 0; return true;
        case HID_KEY_EQUAL:     /* '=' -> SHF+'-'; '+' -> SHF+';' */
            if (!shift) { *out_row = 5; *out_col = 5; *shift_override = 1; }
            else        { *out_row = 5; *out_col = 3; *shift_override = 1; }
            return true;
        case HID_KEY_SEMICOLON: /* ';' -> unshifted ';'; ':' -> unshifted ':'! */
            if (!shift) { *out_row = 5; *out_col = 3; *shift_override = 0; }
            else        { *out_row = 5; *out_col = 2; *shift_override = 0; }
            return true;
        case HID_KEY_APOSTROPHE: /* '\'' -> SHF+7; '"' -> SHF+2! */
            if (!shift) { *out_row = 4; *out_col = 7; *shift_override = 1; }
            else        { *out_row = 4; *out_col = 2; *shift_override = 1; }
            return true;
        case HID_KEY_COMMA:     /* ',' -> unshifted ','; '<' -> SHF+',' */
            *out_row = 5; *out_col = 4; *shift_override = shift ? 1 : 0; return true;
        case HID_KEY_PERIOD:    /* '.' -> unshifted '.'; '>' -> SHF+'.' */
            *out_row = 5; *out_col = 6; *shift_override = shift ? 1 : 0; return true;
        case HID_KEY_SLASH:     /* '/' -> unshifted '/'; '?' -> SHF+'/' */
            *out_row = 5; *out_col = 7; *shift_override = shift ? 1 : 0; return true;
        case HID_KEY_LBRACKET:  /* '[' -> SHF+DOWN on CoCo */
            *out_row = 3; *out_col = 4; *shift_override = 1; return true;
        case HID_KEY_RBRACKET:  /* ']' -> SHF+RIGHT on CoCo */
            *out_row = 3; *out_col = 6; *shift_override = 1; return true;
        case HID_KEY_BACKSLASH: /* '\' -> SHF+CLEAR on CoCo (or /) */
            *out_row = 5; *out_col = 7; *shift_override = 0; return true;
        case HID_KEY_GRAVE:     /* '`' -> @ */
            *out_row = 0; *out_col = 0; *shift_override = 0; return true;
        default:
            return false;
    }
}

usb_hid_action_t usb_hid_coco_process_report(coco_usb_hid_state_t *st,
                                             coco_key_matrix_t *km,
                                             const uint8_t report[8]) {
    uint8_t mod = report[0];
    bool shift = (mod & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) != 0;
    bool ctrl  = (mod & (HID_MOD_LCTRL | HID_MOD_RCTRL)) != 0;

    usb_hid_action_t action = USB_HID_ACT_NONE;
    uint8_t next_cols[COCO_KEY_COLS] = {0};
    bool coco_shift_on = shift;
    bool shift_forced  = false;

    for (int i = 0; i < 6; i++) {
        uint8_t kc = report[2 + i];
        if (kc == 0u || kc == 1u) continue; /* 0=none, 1=rollover error */

        /* Edge-triggered emulator hotkeys */
        if (!key_in_prev(st, kc)) {
            if (kc == HID_KEY_F1 || kc == HID_KEY_F10) action = USB_HID_ACT_MENU;
            else if (kc == HID_KEY_F2)                 action = USB_HID_ACT_LOAD;
            else if (kc == HID_KEY_F3)                 action = USB_HID_ACT_JOY;
            else if (kc == HID_KEY_F4)                 action = USB_HID_ACT_ROTATE;
            else if (kc == HID_KEY_F5)                 action = USB_HID_ACT_RESET;
            else if (kc == HID_KEY_F6)                 action = USB_HID_ACT_SPEED;
        }

        uint8_t r = 0, c = 0;
        int shf_ov = -1;
        if (map_hid_to_coco(kc, shift, ctrl, &r, &c, &shf_ov)) {
            set_mat(next_cols, r, c);
            if (shf_ov >= 0) {
                coco_shift_on = (shf_ov != 0);
                shift_forced = true;
            }
        }
    }

    if (coco_shift_on || (!shift_forced && shift)) {
        set_mat(next_cols, COCO_ROW_SHIFT, COCO_COL_SHIFT);
    }

    /* Atomic per-column publish into km->usb_cols (zero Core 0 glitch!) */
    if (km) {
        for (int c = 0; c < COCO_KEY_COLS; c++) {
            km->usb_cols[c] = next_cols[c];
        }
    }

    st->prev_mod = mod;
    memcpy(st->prev_keys, &report[2], 6);
    return action;
}
