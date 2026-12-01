#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "coco_machine.h"
#include "usb_hid_coco.h"

static coco_machine_t g_m;

static bool is_mat_down(coco_key_matrix_t *km, uint8_t row, uint8_t col) {
    return (key_matrix_scan_rows(km, (uint8_t)~(1u << col)) & (1u << row)) == 0;
}

int main(void) {
    coco_init(&g_m);
    coco_use_diag_rom(&g_m, true);
    coco_reset(&g_m, true);

    /* Direct matrix scan checks */
    key_matrix_set(&g_m.keys, 0, 1, true); /* 'A' = row 0, col 1 */
    assert((key_matrix_scan_rows(&g_m.keys, (uint8_t)~(1u << 1)) & 0x01u) == 0);
    assert((key_matrix_scan_rows(&g_m.keys, (uint8_t)~(1u << 2)) & 0x01u) != 0);
    key_matrix_set(&g_m.keys, 0, 1, false);

    /* SHIFT is Row 6, Col 7 */
    key_matrix_set(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT, true);
    assert((key_matrix_scan_rows(&g_m.keys, (uint8_t)~(1u << 7)) & (1u << 6)) == 0);
    key_matrix_set(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT, false);

    /* Boot diag ROM for 5 frames */
    for (int f = 0; f < 5; f++) coco_run_frame(&g_m);

    /* Enqueue ASCII including auto-shifted CoCo BASIC punctuation: HI"2+2=4" */
    const char *msg = "HI\"2+2=4\"";
    for (size_t i = 0; msg[i]; i++) {
        assert(key_matrix_enqueue_ascii(&g_m.keys, msg[i]));
    }

    /* Step enough frames for all queued + auto-shifted strokes to complete */
    for (int f = 0; f < 100; f++) {
        coco_run_frame(&g_m);
    }

    char echoed[16];
    for (int i = 0; i < 9; i++) {
        echoed[i] = (char)touch_io_vdg_to_ascii(g_m.ram[0x0440 + i]);
    }
    echoed[9] = '\0';
    printf("Echoed via PIA0 matrix: [%s]\n", echoed);
    assert(strcmp(echoed, msg) == 0);

    /* USB HID boot keyboard -> CoCo PIA0 matrix tests */
    coco_usb_hid_state_t uh;
    usb_hid_coco_init(&uh);

    /* Multi-key game hold: UP (0x52) + SPACE (0x2C) simultaneously */
    uint8_t r_multi[8] = { 0x00, 0x00, 0x52, 0x2C, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_multi) == USB_HID_ACT_NONE);
    assert(is_mat_down(&g_m.keys, 3, 3)); /* UP */
    assert(is_mat_down(&g_m.keys, 3, 7)); /* SPACE */
    assert(!is_mat_down(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT));

    /* US-QWERTY '"' (Shift + Apostrophe 0x34) -> CoCo SHIFT + '2' (row 4, col 2) */
    uint8_t r_quote[8] = { 0x02, 0x00, 0x34, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_quote) == USB_HID_ACT_NONE);
    assert(is_mat_down(&g_m.keys, 4, 2));
    assert(is_mat_down(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT));

    /* US-QWERTY ':' (Shift + Semicolon 0x33) -> CoCo UNSHIFTED ':' (row 5, col 2, NO SHIFT!) */
    uint8_t r_colon[8] = { 0x02, 0x00, 0x33, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_colon) == USB_HID_ACT_NONE);
    assert(is_mat_down(&g_m.keys, 5, 2));
    assert(!is_mat_down(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT));

    /* US-QWERTY '@' (Shift + '2' 0x1F) -> CoCo UNSHIFTED '@' (row 0, col 0, NO SHIFT!) */
    uint8_t r_at[8] = { 0x02, 0x00, 0x1F, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_at) == USB_HID_ACT_NONE);
    assert(is_mat_down(&g_m.keys, 0, 0));
    assert(!is_mat_down(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT));

    /* US-QWERTY '=' (unshifted 0x2E) -> CoCo SHIFT + '-' (row 5, col 5 + SHIFT!) */
    uint8_t r_eq[8] = { 0x00, 0x00, 0x2E, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_eq) == USB_HID_ACT_NONE);
    assert(is_mat_down(&g_m.keys, 5, 5));
    assert(is_mat_down(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT));

    /* US-QWERTY '+' (Shift + 0x2E) -> CoCo SHIFT + ';' (row 5, col 3 + SHIFT!) */
    uint8_t r_plus[8] = { 0x02, 0x00, 0x2E, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_plus) == USB_HID_ACT_NONE);
    assert(is_mat_down(&g_m.keys, 5, 3));
    assert(is_mat_down(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT));

    /* Esc (0x29) and Ctrl+C -> CoCo BREAK */
    uint8_t r_esc[8] = { 0x00, 0x00, 0x29, 0, 0, 0, 0, 0 };
    usb_hid_coco_process_report(&uh, &g_m.keys, r_esc);
    assert(is_mat_down(&g_m.keys, COCO_ROW_BREAK, COCO_COL_BREAK));

    /* Emulator hotkeys F1 (Menu), F4 (Rotate), F6 (Speed) are edge-triggered */
    uint8_t r_f1[8] = { 0x00, 0x00, 0x3A, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_f1) == USB_HID_ACT_MENU);
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_f1) == USB_HID_ACT_NONE); /* held */
    uint8_t r_f4[8] = { 0x00, 0x00, 0x3D, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_f4) == USB_HID_ACT_ROTATE);
    uint8_t r_f6[8] = { 0x00, 0x00, 0x3F, 0, 0, 0, 0, 0 };
    assert(usb_hid_coco_process_report(&uh, &g_m.keys, r_f6) == USB_HID_ACT_SPEED);

    /* Disconnect clears all USB-held keys */
    usb_hid_coco_clear(&uh, &g_m.keys);
    assert(!is_mat_down(&g_m.keys, COCO_ROW_BREAK, COCO_COL_BREAK));
    assert(!is_mat_down(&g_m.keys, COCO_ROW_SHIFT, COCO_COL_SHIFT));

    printf("PASS: test_keyboard_matrix\n");
    return 0;
}
