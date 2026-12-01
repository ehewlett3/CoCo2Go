/*
 * CoCo2Go — Portable USB HID Boot-Protocol Keyboard to TRS-80 CoCo PIA0 Matrix Mapper
 *
 * Translates 8-byte standard USB HID keyboard reports [mod, resv, k0..k5] into:
 *   - Direct CoCo PIA0 matrix holds (`km->usb_cols[0..7]`) for letters, digits,
 *     arrows, ENTER, SPACE, BREAK, CLEAR (full multi-key rollover for games!).
 *   - Smart US-QWERTY -> CoCo punctuation translation (so ", =, +, (, ), :, ;, *, '
 *     produce the exact character printed on a modern USB keyboard!).
 *   - Convenience emulator hotkeys (F1/F10=Menu, F2=Load, F3=Joy, F5=Reset, F6=Speed).
 */
#ifndef COCO2GO_USB_HID_COCO_H
#define COCO2GO_USB_HID_COCO_H

#include <stdbool.h>
#include <stdint.h>
#include "key_matrix.h"

typedef enum {
    USB_HID_ACT_NONE   = 0,
    USB_HID_ACT_MENU   = 1, /* F1 / F10: open/close [MENU] */
    USB_HID_ACT_LOAD   = 2, /* F2: toggle [LOAD] media browser */
    USB_HID_ACT_JOY    = 3, /* F3: toggle [JOY] / [KEY] */
    USB_HID_ACT_ROTATE = 4, /* F4: cycle screen rotation (AUTO / LAND-R / LAND-L / PORT) */
    USB_HID_ACT_RESET  = 5, /* F5: reset CoCo */
    USB_HID_ACT_SPEED  = 6  /* F6: cycle CPU speed 1x/2x/4x */
} usb_hid_action_t;

typedef struct {
    uint8_t prev_keys[6];
    uint8_t prev_mod;
} coco_usb_hid_state_t;

void usb_hid_coco_init(coco_usb_hid_state_t *st);

/* Clear all USB-held keys (e.g., on keyboard disconnect) */
void usb_hid_coco_clear(coco_usb_hid_state_t *st, coco_key_matrix_t *km);

/* Process an 8-byte USB HID boot keyboard report and update km->usb_cols atomically.
 * Returns any edge-triggered hotkey action (USB_HID_ACT_*). */
usb_hid_action_t usb_hid_coco_process_report(coco_usb_hid_state_t *st,
                                             coco_key_matrix_t *km,
                                             const uint8_t report[8]);

#endif /* COCO2GO_USB_HID_COCO_H */
