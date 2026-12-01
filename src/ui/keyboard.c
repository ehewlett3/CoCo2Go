#include "keyboard.h"
#include "font_5x7.h"
#include "hal_display.h"
#include "hal_storage.h"
#include "video_scaler.h"
#include <stdio.h>
#include <string.h>

/* Special virtual action codes for keyboard descriptors */
#define KEY_ACT_MATRIX  0u
#define KEY_ACT_SHIFT   1u
#define KEY_ACT_LAYER   2u
#define KEY_ACT_MACRO   3u  /* Auto-shifted CoCo BASIC punctuation via macro sequencer */

typedef struct {
    uint16_t    x0, y0, x1, y1;
    uint8_t     action;
    uint8_t     row;
    uint8_t     col;
    bool        shift_macro;
    const char *label;
    uint8_t     arrow_glyph; /* 0=none, 1=Up, 2=Down, 3=Left, 4=Right */
} key_desc_t;

/* Helper macros for concise key layout tables */
#define K_MAT(x0,y0,w,h,r,c,lbl)       { (x0), (y0), (x0)+(w)-1, (y0)+(h)-1, KEY_ACT_MATRIX, (r), (c), false, (lbl), 0 }
#define K_ARR(x0,y0,w,h,r,c,ag)        { (x0), (y0), (x0)+(w)-1, (y0)+(h)-1, KEY_ACT_MATRIX, (r), (c), false, "",    (ag) }
#define K_MAC(x0,y0,w,h,r,c,shf,lbl)   { (x0), (y0), (x0)+(w)-1, (y0)+(h)-1, KEY_ACT_MACRO,  (r), (c), (shf), (lbl), 0 }
#define K_SHF(x0,y0,w,h)               { (x0), (y0), (x0)+(w)-1, (y0)+(h)-1, KEY_ACT_SHIFT,  6,   7,   false, "SHF", 0 }
#define K_LAY(x0,y0,w,h,lbl)           { (x0), (y0), (x0)+(w)-1, (y0)+(h)-1, KEY_ACT_LAYER,  0,   0,   false, (lbl), 0 }

/* Layer 0: ABC (CoCo QWERTY, 4 rows x 30 px starting at y=200) */
static const key_desc_t k_keys_abc[] = {
    /* Row 0 (y = 200..229): Q W E R T Y U I O P */
    K_MAT(  0, 200, 24, 30, 2, 1, "Q"),
    K_MAT( 24, 200, 24, 30, 2, 7, "W"),
    K_MAT( 48, 200, 24, 30, 0, 5, "E"),
    K_MAT( 72, 200, 24, 30, 2, 2, "R"),
    K_MAT( 96, 200, 24, 30, 2, 4, "T"),
    K_MAT(120, 200, 24, 30, 3, 1, "Y"),
    K_MAT(144, 200, 24, 30, 2, 5, "U"),
    K_MAT(168, 200, 24, 30, 1, 1, "I"),
    K_MAT(192, 200, 24, 30, 1, 7, "O"),
    K_MAT(216, 200, 24, 30, 2, 0, "P"),

    /* Row 1 (y = 230..259): A S D F G H J K L CLR */
    K_MAT(  0, 230, 24, 30, 0, 1, "A"),
    K_MAT( 24, 230, 24, 30, 2, 3, "S"),
    K_MAT( 48, 230, 24, 30, 0, 4, "D"),
    K_MAT( 72, 230, 24, 30, 0, 6, "F"),
    K_MAT( 96, 230, 24, 30, 0, 7, "G"),
    K_MAT(120, 230, 24, 30, 1, 0, "H"),
    K_MAT(144, 230, 24, 30, 1, 2, "J"),
    K_MAT(168, 230, 24, 30, 1, 3, "K"),
    K_MAT(192, 230, 24, 30, 1, 4, "L"),
    K_MAT(216, 230, 24, 30, 6, 1, "CLR"),

    /* Row 2 (y = 260..289): SHF Z X C V B N M <- -> */
    K_SHF(  0, 260, 24, 30),
    K_MAT( 24, 260, 24, 30, 3, 2, "Z"),
    K_MAT( 48, 260, 24, 30, 3, 0, "X"),
    K_MAT( 72, 260, 24, 30, 0, 3, "C"),
    K_MAT( 96, 260, 24, 30, 2, 6, "V"),
    K_MAT(120, 260, 24, 30, 0, 2, "B"),
    K_MAT(144, 260, 24, 30, 1, 6, "N"),
    K_MAT(168, 260, 24, 30, 1, 5, "M"),
    K_ARR(192, 260, 24, 30, 3, 5, 3), /* LEFT / Backspace */
    K_ARR(216, 260, 24, 30, 3, 6, 4), /* RIGHT */

    /* Row 3 (y = 290..319): 123 | BRK | SPACE | UP | DOWN | ENT (40px, matches 123/SYM!) */
    K_LAY(  0, 290, 36, 30, "123"),
    K_MAT( 36, 290, 34, 30, 6, 2, "BRK"),
    K_MAT( 70, 290, 74, 30, 3, 7, "SPACE"),
    K_ARR(144, 290, 28, 30, 3, 3, 1), /* UP */
    K_ARR(172, 290, 28, 30, 3, 4, 2), /* DOWN */
    K_MAT(200, 290, 40, 30, 6, 0, "ENT"),
};

/* Layer 1: 123 / SYM — Numbers & one-tap Color BASIC punctuation (auto-shifted!) */
static const key_desc_t k_keys_sym[] = {
    /* Row 0 (y = 200..229): 1 2 3 4 5 6 7 8 9 0 */
    K_MAT(  0, 200, 24, 30, 4, 1, "1"),
    K_MAT( 24, 200, 24, 30, 4, 2, "2"),
    K_MAT( 48, 200, 24, 30, 4, 3, "3"),
    K_MAT( 72, 200, 24, 30, 4, 4, "4"),
    K_MAT( 96, 200, 24, 30, 4, 5, "5"),
    K_MAT(120, 200, 24, 30, 4, 6, "6"),
    K_MAT(144, 200, 24, 30, 4, 7, "7"),
    K_MAT(168, 200, 24, 30, 5, 0, "8"),
    K_MAT(192, 200, 24, 30, 5, 1, "9"),
    K_MAT(216, 200, 24, 30, 4, 0, "0"),

    /* Row 1 (y = 230..259): " = + - * / ( ) : ; */
    K_MAC(  0, 230, 24, 30, 4, 2, true,  "\""),
    K_MAC( 24, 230, 24, 30, 5, 5, true,  "="),
    K_MAC( 48, 230, 24, 30, 5, 3, true,  "+"),
    K_MAT( 72, 230, 24, 30, 5, 5, "-"),
    K_MAC( 96, 230, 24, 30, 5, 2, true,  "*"),
    K_MAT(120, 230, 24, 30, 5, 7, "/"),
    K_MAC(144, 230, 24, 30, 5, 0, true,  "("),
    K_MAC(168, 230, 24, 30, 5, 1, true,  ")"),
    K_MAT(192, 230, 24, 30, 5, 2, ":"),
    K_MAT(216, 230, 24, 30, 5, 3, ";"),

    /* Row 2 (y = 260..289): ! # $ % & ' , . ? <- */
    K_MAC(  0, 260, 24, 30, 4, 1, true,  "!"),
    K_MAC( 24, 260, 24, 30, 4, 3, true,  "#"),
    K_MAC( 48, 260, 24, 30, 4, 4, true,  "$"),
    K_MAC( 72, 260, 24, 30, 4, 5, true,  "%"),
    K_MAC( 96, 260, 24, 30, 4, 6, true,  "&"),
    K_MAC(120, 260, 24, 30, 4, 7, true,  "'"),
    K_MAT(144, 260, 24, 30, 5, 4, ","),
    K_MAT(168, 260, 24, 30, 5, 6, "."),
    K_MAC(192, 260, 24, 30, 5, 7, true,  "?"),
    K_ARR(216, 260, 24, 30, 3, 5, 3),

    /* Row 3 (y = 290..319): ABC | @ | SPACE | < | > | ENT */
    K_LAY(  0, 290, 36, 30, "ABC"),
    K_MAT( 36, 290, 28, 30, 0, 0, "@"),
    K_MAT( 64, 290, 80, 30, 3, 7, "SPACE"),
    K_MAC(144, 290, 28, 30, 5, 4, true,  "<"),
    K_MAC(172, 290, 28, 30, 5, 6, true,  ">"),
    K_MAT(200, 290, 40, 30, 6, 0, "ENT"),
};

#define NUM_KEYS_ABC ((int)(sizeof(k_keys_abc) / sizeof(k_keys_abc[0])))
#define NUM_KEYS_SYM ((int)(sizeof(k_keys_sym) / sizeof(k_keys_sym[0])))

static const key_desc_t *get_layer_keys(ui_kbd_layer_t layer, int *out_count) {
    if (layer == UI_KBD_LAYER_SYM) {
        *out_count = NUM_KEYS_SYM;
        return k_keys_sym;
    }
    *out_count = NUM_KEYS_ABC;
    return k_keys_abc;
}

int ui_input_hit_test_key(ui_kbd_layer_t layer, uint16_t x, uint16_t y) {
    int count = 0;
    const key_desc_t *keys = get_layer_keys(layer, &count);
    for (int i = 0; i < count; i++) {
        if (x >= keys[i].x0 && x <= keys[i].x1 &&
            y >= keys[i].y0 && y <= keys[i].y1) {
            return i;
        }
    }
    return -1;
}

static bool hit_rect(uint16_t x, uint16_t y, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

void ui_input_init(coco_ui_input_t *ui) {
    memset(ui, 0, sizeof(*ui));
    ui->lower_mode        = UI_LOWER_KEYBOARD;
    ui->layer             = UI_KBD_LAYER_ABC;
    ui->shift_state       = UI_SHIFT_OFF;
    ui->joy_style         = UI_JOY_ANALOG_SPRING;
    ui->joy_port          = 0; /* Right joystick */
    ui->show_cell_reticle = true;
    ui->lower_dirty       = true;
    ui->toolbar_dirty     = true;
    ui->active_key_idx    = -1;
    ui->prev_key_idx      = -1;
    ui->puck_x            = 31;
    ui->puck_y            = 31;
    ui->prev_puck_x       = 31;
    ui->prev_puck_y       = 31;
}

void ui_input_scan_media(coco_ui_input_t *ui) {
    static const struct {
        ui_media_kind_t kind;
        const char     *dir;
    } k_dirs[] = {
        { UI_MEDIA_TAPE, "/coco/tapes" },
        { UI_MEDIA_DISK, "/coco/disks" },
        { UI_MEDIA_CART, "/coco/carts" },
    };

    ui->media_count = 0;
    ui->media_sel = 0;
    ui->media_page = 0;
    ui->load_tape_view = false;

    if (!hal_storage_is_mounted()) {
        hal_storage_mount();
    }
    if (!hal_storage_is_mounted()) {
        return;
    }

    for (size_t d = 0; d < sizeof(k_dirs) / sizeof(k_dirs[0]); d++) {
        if (ui->media_count >= UI_MEDIA_MAX_ITEMS) break;
        hal_dirent_t ents[16];
        int32_t n = hal_storage_list_dir(k_dirs[d].dir, ents, 16);
        for (int32_t i = 0; i < n && ui->media_count < UI_MEDIA_MAX_ITEMS; i++) {
            if (ents[i].is_dir) continue;
            ui_media_item_t *it = &ui->media[ui->media_count++];
            it->kind = k_dirs[d].kind;
            snprintf(it->name, sizeof(it->name), "%.63s", ents[i].name);
            it->size = ents[i].size;
        }
    }
}

/* Scan a CoCo .CAS image for $55 $3C $00 filename header blocks (small stack footprint) */
static void ui_scan_cas_programs(coco_ui_input_t *ui, const char *path) {
    ui->cas_prog_count = 0;
    ui->cas_prog_sel = 0;
    hal_file_t *f = hal_storage_open(path, false);
    if (!f) return;

    uint32_t fsize = hal_storage_size(f);
    uint8_t buf[512];
    uint32_t pos = 0;

    while (pos < fsize && ui->cas_prog_count < UI_CAS_MAX_PROGS) {
        int32_t got = hal_storage_read_at(f, pos, buf, sizeof(buf));
        if (got < 20) break;

        int32_t limit = got - 19;
        for (int32_t i = 0; i < limit && ui->cas_prog_count < UI_CAS_MAX_PROGS; i++) {
            if (buf[i] == 0x55u && buf[i + 1] == 0x3Cu &&
                buf[i + 2] == 0x00u && buf[i + 3] == 0x0Fu) {
                /* Verify 8-bit header checksum: sum(type + len + 15 payload bytes) & 0xFF */
                uint8_t sum = 0;
                for (int k = 2; k < 19; k++) sum = (uint8_t)(sum + buf[i + k]);
                if (sum != buf[i + 19]) continue;

                ui_cas_prog_t *pr = &ui->cas_progs[ui->cas_prog_count++];
                int len = 8;
                while (len > 0 && (buf[i + 4 + len - 1] == ' ' || buf[i + 4 + len - 1] == 0)) {
                    len--;
                }
                for (int k = 0; k < len; k++) {
                    char ch = (char)buf[i + 4 + k];
                    pr->name[k] = (ch >= 0x20 && ch <= 0x7E) ? ch : '?';
                }
                pr->name[len] = '\0';
                pr->filetype = buf[i + 12]; /* 0=BASIC, 1=DATA, 2=ML */
                i += 19;
            }
        }

        if ((uint32_t)got < sizeof(buf)) break;
        pos += (uint32_t)(got - 20);
    }

    hal_storage_close(f);
}

static const char *media_dir_for(ui_media_kind_t k) {
    switch (k) {
        case UI_MEDIA_TAPE: return "/coco/tapes";
        case UI_MEDIA_DISK: return "/coco/disks";
        case UI_MEDIA_CART: return "/coco/carts";
        default:            return "/coco";
    }
}

void ui_input_set_mode(coco_ui_input_t *ui, coco_machine_t *m, ui_lower_mode_t mode) {
    if (ui->lower_mode == mode) return;
    ui->lower_mode = mode;
    ui->lower_dirty = true;
    ui->toolbar_dirty = true;
    ui->active_key_idx = -1;
    ui->prev_key_idx = -1;
    /* Require finger lift before ANY lower-panel control on the new panel can activate */
    ui->prev_tb_down = true;
    ui->prev_toggle_down = true;
    ui->prev_load_down = true;
    ui->wait_lower_release = true;
    ui->fire_down = false;
    ui->puck_down = false;
    ui->puck_x = 31;
    ui->puck_y = 31;

    if (mode == UI_LOWER_LOAD) {
        ui_input_scan_media(ui);
    }

    if (m) {
        /* Clear held keys and sync arbitration flag for upper viewport touch */
        for (int c = 0; c < COCO_KEY_COLS; c++) {
            m->keys.held_cols[c] = 0;
            ui->last_held_cols[c] = 0;
        }
        ui->key_drop_grace = 0;
        m->touch_io.lower_joystick_active = (mode == UI_LOWER_JOYSTICK);
        key_matrix_set_joy(&m->keys, ui->joy_port, 31, 31, false);
        audio_coco_trigger_click(&m->audio);
    }
}

void ui_input_process_touch(coco_ui_input_t *ui, coco_machine_t *m,
                            const hal_touch_state_t *ts) {
    /* Keep arbitration state synchronized */
    m->touch_io.lower_joystick_active = (ui->lower_mode == UI_LOWER_JOYSTICK);

    /* 1. Route any touches inside upper CoCo viewport (y < 180) to character-mapped touch */
    bool     vp_down = false;
    uint16_t vp_x = 0, vp_y = 0;
    uint8_t  vp_cnt = 0;

    for (uint8_t i = 0; i < ts->count && i < HAL_TOUCH_MAX_POINTS; i++) {
        if (ts->points[i].y < UI_UPPER_H) {
            if (!vp_down) {
                vp_down = true;
                vp_x = ts->points[i].x;
                vp_y = ts->points[i].y;
            }
            vp_cnt++;
        }
    }
    touch_io_update_viewport(&m->touch_io, &m->keys, vp_down, vp_x, vp_y, vp_cnt);

    /* After any mode switch, wait for all fingers to lift off the lower panel so the
     * previous button tap never bleeds through onto a key (e.g. BRK) on the new panel. */
    if (ui->wait_lower_release) {
        bool any_lower = false;
        for (uint8_t i = 0; i < ts->count && i < HAL_TOUCH_MAX_POINTS; i++) {
            if (ts->points[i].y >= UI_LOWER_Y) { any_lower = true; break; }
        }
        if (any_lower) {
            return;
        }
        ui->wait_lower_release = false;
        ui->prev_tb_down = false;
        ui->prev_toggle_down = false;
        ui->prev_load_down = false;
    }

    /* 2. Lower Panel — Touchpad Joystick Mode */
    if (ui->lower_mode == UI_LOWER_JOYSTICK) {
        bool toggle_hit = false;
        bool pad_hit    = false;
        bool fire_hit   = false;
        uint16_t pad_x = 0, pad_y = 0;

        for (uint8_t i = 0; i < ts->count && i < HAL_TOUCH_MAX_POINTS; i++) {
            uint16_t x = ts->points[i].x;
            uint16_t y = ts->points[i].y;
            if (y < UI_LOWER_Y) continue;

            if (hit_rect(x, y, UI_JOY_TOGGLE_X0, UI_JOY_TOGGLE_Y0, UI_JOY_TOGGLE_X1, UI_JOY_TOGGLE_Y1)) {
                toggle_hit = true;
            } else if (hit_rect(x, y, UI_JOY_FIRE_X0, UI_JOY_FIRE_Y0, UI_JOY_FIRE_X1, UI_JOY_FIRE_Y1)) {
                fire_hit = true;
            } else if (hit_rect(x, y, UI_JOY_PAD_X0, UI_JOY_PAD_Y0, UI_JOY_PAD_X1, UI_JOY_PAD_Y1)) {
                if (!pad_hit) {
                    pad_hit = true;
                    pad_x = x;
                    pad_y = y;
                }
            }
            /* Note: y in [222..229] on x>=168 is the intentional 8px dead-zone gap! */
        }

        /* Toggle back to Keyboard on rising edge of [KEY] */
        if (toggle_hit && !ui->prev_toggle_down) {
            ui->prev_toggle_down = true;
            ui_input_set_mode(ui, m, UI_LOWER_KEYBOARD);
            return;
        }
        ui->prev_toggle_down = toggle_hit;

        if (pad_hit) {
            uint8_t jx = (uint8_t)((uint32_t)(pad_x - UI_JOY_PAD_X0) * 63u / (UI_JOY_PAD_X1 - UI_JOY_PAD_X0));
            uint8_t jy = (uint8_t)((uint32_t)(pad_y - UI_JOY_PAD_Y0) * 63u / (UI_JOY_PAD_Y1 - UI_JOY_PAD_Y0));
            ui->puck_x = jx;
            ui->puck_y = jy;
            ui->puck_down = true;
        } else {
            ui->puck_down = false;
            if (ui->joy_style != UI_JOY_ANALOG_HOLD) {
                ui->puck_x = 31;
                ui->puck_y = 31;
            }
        }
        ui->fire_down = fire_hit;

        if (ui->joy_style == UI_JOY_DIGITAL_ARROW) {
            /* Build arrow mask locally and write columns atomically (zero Core0/Core1 glitch) */
            uint8_t next_cols[COCO_KEY_COLS] = {0};
            if (ui->puck_down && ui->puck_y < 21) next_cols[3] |= (1u << 3); /* UP */
            if (ui->puck_down && ui->puck_y > 42) next_cols[4] |= (1u << 3); /* DOWN */
            if (ui->puck_down && ui->puck_x < 21) next_cols[5] |= (1u << 3); /* LEFT */
            if (ui->puck_down && ui->puck_x > 42) next_cols[6] |= (1u << 3); /* RIGHT */
            if (fire_hit)                         next_cols[7] |= (1u << 3); /* SPACE */
            for (int c = 0; c < COCO_KEY_COLS; c++) m->keys.held_cols[c] = next_cols[c];
            key_matrix_set_joy(&m->keys, ui->joy_port, 31, 31, false);
        } else {
            key_matrix_set_joy(&m->keys, ui->joy_port, ui->puck_x, ui->puck_y, fire_hit);
        }

        if (ui->puck_x != ui->prev_puck_x || ui->puck_y != ui->prev_puck_y ||
            ui->puck_down != ui->prev_puck_down || ui->fire_down != ui->prev_fire_down) {
            ui->lower_dirty = true;
            ui->prev_puck_x = ui->puck_x;
            ui->prev_puck_y = ui->puck_y;
            ui->prev_puck_down = ui->puck_down;
            ui->prev_fire_down = ui->fire_down;
        }
        return;
    }

    /* 2b. Lower Panel — Unified Media Loader Mode (y = 180..319; CoCo screen stays live!) */
    if (ui->lower_mode == UI_LOWER_LOAD) {
        bool hit = false;
        uint16_t lx = 0, ly = 0;
        for (uint8_t i = 0; i < ts->count && i < HAL_TOUCH_MAX_POINTS; i++) {
            if (ts->points[i].y >= UI_LOWER_Y) {
                hit = true;
                lx = ts->points[i].x;
                ly = ts->points[i].y;
                break;
            }
        }

        if (hit && !ui->prev_load_down) {
            ui->prev_load_down = true;
            audio_coco_trigger_click(&m->audio);

            if (!ui->load_tape_view) {
                /* Main Media List: Header y=180..199, Rows y=200..295 (4x24px), Footer y=296..319 */
                if (ly < UI_KBD_Y) {
                    if (lx <= 51) {
                        ui_input_set_mode(ui, m, UI_LOWER_KEYBOARD);
                        return;
                    } else if (lx >= 188) {
                        /* Eject tape, disk 0, and cart */
                        m->paused = true;
                        coco_cas_eject(&m->cassette);
                        fdc_eject(&m->fdc, 0);
                        if (m->has_cart_rom) {
                            coco_load_cart_rom(m, NULL, 0);
                            coco_reset(m, true);
                        }
                        m->paused = false;
                        ui->lower_dirty = true;
                    }
                } else if (ly < 296) {
                    int32_t row = (int32_t)((ly - UI_KBD_Y) / 24);
                    int32_t idx = ui->media_page * 4 + row;
                    if (idx >= 0 && idx < ui->media_count) {
                        ui->media_sel = idx;
                        ui->lower_dirty = true;
                    }
                } else {
                    /* Bottom action bar y=296..319: [<] [LOAD] [SCAN] [>] */
                    if (lx <= 35) {
                        if (ui->media_page > 0) {
                            ui->media_page--;
                            ui->media_sel = ui->media_page * 4;
                            ui->lower_dirty = true;
                        }
                    } else if (lx >= 204) {
                        if ((ui->media_page + 1) * 4 < ui->media_count) {
                            ui->media_page++;
                            ui->media_sel = ui->media_page * 4;
                            ui->lower_dirty = true;
                        }
                    } else if (lx >= 166) {
                        ui_input_scan_media(ui);
                        ui->lower_dirty = true;
                    } else if (ui->media_sel >= 0 && ui->media_sel < ui->media_count) {
                        /* Primary [LOAD] button */
                        const ui_media_item_t *it = &ui->media[ui->media_sel];
                        char fullpath[128];
                        snprintf(fullpath, sizeof(fullpath), "%s/%s", media_dir_for(it->kind), it->name);

                        if (it->kind == UI_MEDIA_TAPE) {
                            snprintf(ui->tape_path, sizeof(ui->tape_path), "%.95s", fullpath);
                            snprintf(ui->tape_title, sizeof(ui->tape_title), "%.39s", it->name);
                            ui_scan_cas_programs(ui, fullpath);
                            ui->load_tape_view = true;
                            ui->lower_dirty = true;
                        } else if (it->kind == UI_MEDIA_DISK) {
                            m->paused = true;
                            fdc_mount(&m->fdc, 0, fullpath, true);
                            m->paused = false;
                            ui_input_set_mode(ui, m, UI_LOWER_KEYBOARD);
                            return;
                        } else if (it->kind == UI_MEDIA_CART) {
                            m->paused = true;
                            int32_t n = hal_storage_read_file(fullpath, m->rom_cart, sizeof(m->rom_cart));
                            if (n > 0) {
                                m->cart_rom_size = (uint16_t)n;
                                m->has_cart_rom = true;
                                m->use_diag_rom = false;
                                coco_reset(m, true);
                            }
                            m->paused = false;
                            ui_input_set_mode(ui, m, UI_LOWER_KEYBOARD);
                            return;
                        }
                    }
                }
            } else {
                /* Tape Program Picker View: Header y=180..199, Rows y=200..295, Footer y=296..319 */
                if (ly < UI_KBD_Y) {
                    if (lx <= 55) {
                        ui->load_tape_view = false;
                        ui->lower_dirty = true;
                    } else if (lx >= 188) {
                        ui_input_set_mode(ui, m, UI_LOWER_KEYBOARD);
                        return;
                    }
                } else if (ly < 296) {
                    int32_t row = (int32_t)((ly - UI_KBD_Y) / 24);
                    if (row >= 0 && row < ui->cas_prog_count) {
                        ui->cas_prog_sel = row;
                        ui->lower_dirty = true;
                    }
                } else {
                    /* Footer y=296..319: [CLOAD] (0..118) | [INSERT] (121..191) | [KEY] (194..239) */
                    if (lx >= 194) {
                        ui_input_set_mode(ui, m, UI_LOWER_KEYBOARD);
                        return;
                    } else {
                        bool auto_type = (lx <= 118);
                        m->paused = true;
                        bool ok = coco_cas_insert(&m->cassette, ui->tape_path);
                        m->paused = false;
                        if (ok && auto_type) {
                            char cmd[32];
                            if (ui->cas_prog_count > 0 && ui->cas_prog_sel < ui->cas_prog_count) {
                                const ui_cas_prog_t *pr = &ui->cas_progs[ui->cas_prog_sel];
                                const char *verb = (pr->filetype == 2u) ? "CLOADM" : "CLOAD";
                                if (pr->name[0]) {
                                    snprintf(cmd, sizeof(cmd), "%s\"%s\"\r", verb, pr->name);
                                } else {
                                    snprintf(cmd, sizeof(cmd), "%s\r", verb);
                                }
                            } else {
                                snprintf(cmd, sizeof(cmd), "CLOAD\r");
                            }
                            key_matrix_enqueue_string(&m->keys, cmd);
                        }
                        ui_input_set_mode(ui, m, UI_LOWER_KEYBOARD);
                        return;
                    }
                }
            }
        }
        ui->prev_load_down = hit;
        return;
    }

    /* 3. Lower Panel — Keyboard Mode */
    bool tb_any = false;
    bool tb_menu = false, tb_load = false, tb_layer = false, tb_shift = false, tb_joy = false;

    /* Compute next matrix column bitmasks locally (NEVER transiently zero shared held_cols!) */
    uint8_t next_cols[COCO_KEY_COLS] = {0};

    int count = 0;
    const key_desc_t *keys = get_layer_keys(ui->layer, &count);
    int8_t primary_key = -1;
    bool   shift_held_phys = false;
    bool   non_shift_pressed_now = false;
    bool   any_kbd_touch = false;

    for (uint8_t i = 0; i < ts->count && i < HAL_TOUCH_MAX_POINTS; i++) {
        uint16_t x = ts->points[i].x;
        uint16_t y = ts->points[i].y;
        if (y < UI_TOOLBAR_Y) continue;

        /* Toolbar strip (y = 180..199) */
        if (y < UI_KBD_Y) {
            tb_any = true;
            if (x <= UI_TB_MENU_X1)       tb_menu  = true;
            else if (x <= UI_TB_LOAD_X1)  tb_load  = true;
            else if (x <= UI_TB_LAYER_X1) tb_layer = true;
            else if (x <= UI_TB_SHIFT_X1) tb_shift = true;
            else if (x >= UI_TB_JOY_X0)   tb_joy   = true;
            continue;
        }

        /* Keyboard area (y = 200..319) */
        int idx = ui_input_hit_test_key(ui->layer, x, y);
        if (idx < 0) continue;
        any_kbd_touch = true;
        if (primary_key < 0) primary_key = (int8_t)idx;

        const key_desc_t *k = &keys[idx];
        if (k->action == KEY_ACT_SHIFT) {
            shift_held_phys = true;
            next_cols[COCO_COL_SHIFT] |= (uint8_t)(1u << COCO_ROW_SHIFT);
        } else if (k->action == KEY_ACT_MATRIX) {
            next_cols[k->col] |= (uint8_t)(1u << k->row);
            non_shift_pressed_now = true;
        }
    }

    /* Handle edge-triggered toolbar actions */
    if (tb_any && !ui->prev_tb_down) {
        if (tb_menu) {
            ui->menu_requested = true;
            audio_coco_trigger_click(&m->audio);
        } else if (tb_load) {
            ui->prev_tb_down = true;
            ui_input_set_mode(ui, m, UI_LOWER_LOAD);
            return;
        } else if (tb_joy) {
            ui->prev_tb_down = true;
            ui_input_set_mode(ui, m, UI_LOWER_JOYSTICK);
            return;
        } else if (tb_layer) {
            ui->layer = (ui->layer == UI_KBD_LAYER_ABC) ? UI_KBD_LAYER_SYM : UI_KBD_LAYER_ABC;
            ui->lower_dirty = true;
            ui->toolbar_dirty = true;
            audio_coco_trigger_click(&m->audio);
        } else if (tb_shift) {
            ui->shift_state = (ui_shift_state_t)((ui->shift_state + 1) % 3);
            ui->toolbar_dirty = true;
            ui->lower_dirty = true;
            audio_coco_trigger_click(&m->audio);
        }
    }
    ui->prev_tb_down = tb_any;

    /* Brief 2-frame release grace prevents single-frame capacitive flicker from splitting 1 tap into 2 */
    if (!any_kbd_touch && ui->key_drop_grace > 0) {
        ui->key_drop_grace--;
        primary_key = ui->prev_key_idx;
        memcpy(next_cols, ui->last_held_cols, sizeof(next_cols));
    } else if (any_kbd_touch) {
        ui->key_drop_grace = 2;
        memcpy(ui->last_held_cols, next_cols, sizeof(next_cols));
    } else {
        memset(ui->last_held_cols, 0, sizeof(ui->last_held_cols));
    }

    /* Handle edge-triggered keyboard actions (LAYER toggle, sticky SHIFT, auto-shift MACRO) */
    if (primary_key >= 0 && primary_key != ui->prev_key_idx) {
        const key_desc_t *k = &keys[primary_key];
        audio_coco_trigger_click(&m->audio);
        if (k->action == KEY_ACT_LAYER) {
            ui->layer = (ui->layer == UI_KBD_LAYER_ABC) ? UI_KBD_LAYER_SYM : UI_KBD_LAYER_ABC;
            ui->lower_dirty = true;
            ui->toolbar_dirty = true;
            ui->key_drop_grace = 0;
        } else if (k->action == KEY_ACT_SHIFT) {
            ui->shift_state = (ui->shift_state == UI_SHIFT_OFF)
                                  ? UI_SHIFT_STICKY
                                  : ((ui->shift_state == UI_SHIFT_STICKY) ? UI_SHIFT_LOCKED : UI_SHIFT_OFF);
            ui->toolbar_dirty = true;
            ui->lower_dirty = true;
            ui->key_drop_grace = 0;
        } else if (k->action == KEY_ACT_MACRO) {
            key_matrix_enqueue(&m->keys, k->row, k->col, k->shift_macro);
        }
    }

    /* Apply sticky/locked SHIFT onto local next_cols before atomic publish */
    if (ui->shift_state != UI_SHIFT_OFF) {
        next_cols[COCO_COL_SHIFT] |= (uint8_t)(1u << COCO_ROW_SHIFT);
    }

    /* Publish all 8 columns atomically so Core 0 NEVER observes a transient all-zero gap! */
    for (int c = 0; c < COCO_KEY_COLS; c++) {
        m->keys.held_cols[c] = next_cols[c];
    }

    /* Clear one-shot sticky SHIFT when a non-shift key is cleanly released */
    if (ui->shift_state == UI_SHIFT_STICKY && !shift_held_phys &&
        ui->prev_key_idx >= 0 && primary_key < 0 && !non_shift_pressed_now) {
        const key_desc_t *pk = &keys[ui->prev_key_idx];
        if (pk->action != KEY_ACT_SHIFT) {
            ui->shift_state = UI_SHIFT_OFF;
            ui->toolbar_dirty = true;
            ui->lower_dirty = true;
        }
    }

    ui->active_key_idx = primary_key;
    if (ui->active_key_idx != ui->prev_key_idx) {
        ui->lower_dirty = true;
        ui->prev_key_idx = ui->active_key_idx;
    }
}

/* ================= Fast Strip-Based RGB565 UI Rasterizer ================= */

static void strip_fill_rect(uint16_t *buf, uint16_t y0, uint16_t h,
                            int rx0, int ry0, int rx1, int ry1, uint16_t col) {
    int sy0 = ry0 > (int)y0 ? ry0 : (int)y0;
    int sy1 = ry1 < (int)(y0 + h - 1) ? ry1 : (int)(y0 + h - 1);
    if (sy0 > sy1) return;
    if (rx0 < 0) rx0 = 0;
    if (rx1 >= HAL_DISP_WIDTH) rx1 = HAL_DISP_WIDTH - 1;
    for (int y = sy0; y <= sy1; y++) {
        uint16_t *row = &buf[(y - y0) * HAL_DISP_WIDTH];
        for (int x = rx0; x <= rx1; x++) {
            row[x] = col;
        }
    }
}

static void strip_draw_box(uint16_t *buf, uint16_t y0, uint16_t h,
                           int rx0, int ry0, int rx1, int ry1,
                           uint16_t fill, uint16_t border) {
    strip_fill_rect(buf, y0, h, rx0, ry0, rx1, ry1, fill);
    strip_fill_rect(buf, y0, h, rx0, ry0, rx1, ry0, border);
    strip_fill_rect(buf, y0, h, rx0, ry1, rx1, ry1, border);
    strip_fill_rect(buf, y0, h, rx0, ry0, rx0, ry1, border);
    strip_fill_rect(buf, y0, h, rx1, ry0, rx1, ry1, border);
}

static void strip_draw_glyph5x7(uint16_t *buf, uint16_t y0, uint16_t h,
                                int gx, int gy, const uint8_t glyph[5],
                                uint16_t fg, int scale) {
    for (int col = 0; col < 5; col++) {
        uint8_t bits = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (!(bits & (1u << row))) continue;
            for (int sy = 0; sy < scale; sy++) {
                int py = gy + row * scale + sy;
                if (py < (int)y0 || py >= (int)(y0 + h)) continue;
                uint16_t *dst = &buf[(py - y0) * HAL_DISP_WIDTH];
                for (int sx = 0; sx < scale; sx++) {
                    int px = gx + col * scale + sx;
                    if (px >= 0 && px < HAL_DISP_WIDTH) dst[px] = fg;
                }
            }
        }
    }
}

static void strip_draw_text_centered(uint16_t *buf, uint16_t y0, uint16_t h,
                                     int rx0, int ry0, int rx1, int ry1,
                                     const char *text, uint16_t fg, int scale) {
    int len = (int)strlen(text);
    if (len == 0) return;
    int tw = len * 6 * scale - scale;
    int th = 7 * scale;
    int tx = rx0 + ((rx1 - rx0 + 1) - tw) / 2;
    int ty = ry0 + ((ry1 - ry0 + 1) - th) / 2;
    for (int i = 0; i < len; i++) {
        char ch = text[i];
        if (ch >= 0x20 && ch <= 0x7E) {
            strip_draw_glyph5x7(buf, y0, h, tx + i * 6 * scale, ty,
                                ui_font_5x7[ch - 0x20], fg, scale);
        }
    }
}

static void strip_draw_text_left(uint16_t *buf, uint16_t y0, uint16_t h,
                                 int tx, int ty, int max_x,
                                 const char *text, uint16_t fg) {
    for (int i = 0; text[i]; i++) {
        int gx = tx + i * 6;
        if (gx + 5 > max_x) break;
        char ch = text[i];
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
        if (ch >= 0x20 && ch <= 0x7E) {
            strip_draw_glyph5x7(buf, y0, h, gx, ty, ui_font_5x7[ch - 0x20], fg, 1);
        }
    }
}

void ui_input_render_lower(coco_ui_input_t *ui, bool force_full) {
    if (!force_full && !ui->lower_dirty && !ui->toolbar_dirty) {
        return;
    }

    /* Classic high-contrast CoCo silver-gray keycaps with crisp BLACK lettering */
    uint16_t c_bg      = hal_rgb565(0x1A, 0x1E, 0x24); /* Dark keyboard chassis bezel */
    uint16_t c_bar     = hal_rgb565(0x22, 0x28, 0x30); /* Toolbar strip */
    uint16_t c_key     = hal_rgb565(0xE2, 0xE6, 0xEC); /* Bright warm silver-gray keycap */
    uint16_t c_key_sp  = hal_rgb565(0xBD, 0xC6, 0xD2); /* Modifier / arrow / space keycap */
    uint16_t c_key_ent = hal_rgb565(0x88, 0xE4, 0x9C); /* Soft CoCo green ENT keycap */
    uint16_t c_key_brk = hal_rgb565(0xF0, 0x8C, 0x84); /* Soft CoCo coral-red BRK keycap */
    uint16_t c_key_hi  = hal_rgb565(0x28, 0xE8, 0x58); /* Active pressed key flash */
    uint16_t c_border  = hal_rgb565(0x52, 0x5C, 0x68); /* Crisp keycap outline */
    uint16_t c_black   = hal_rgb565(0x00, 0x00, 0x00); /* Pure black keycap lettering */
    uint16_t c_text    = hal_rgb565(0xF4, 0xF8, 0xFA); /* Light text for dark bar/FIRE */
    uint16_t c_green   = hal_rgb565(0x30, 0xE8, 0x60); /* CoCo green accent */
    uint16_t c_amber   = hal_rgb565(0xFF, 0xC4, 0x38); /* Warm gold LOAD / SHIFT accent */
    uint16_t c_cyan    = hal_rgb565(0x48, 0xD4, 0xF8); /* Disk badge */
    uint16_t c_mag     = hal_rgb565(0xE0, 0x88, 0xF8); /* Cart badge */
    uint16_t c_sel     = hal_rgb565(0x88, 0xE4, 0x9C); /* Highlighted list row (black text) */
    uint16_t c_fire    = hal_rgb565(0xD8, 0x24, 0x20); /* Classic red FIRE button */
    uint16_t c_fire_hi = hal_rgb565(0xFF, 0x58, 0x38);
    uint16_t c_pad_bg  = hal_rgb565(0x14, 0x1E, 0x18);
    uint16_t c_grid    = hal_rgb565(0x24, 0x42, 0x30);

    char fps_str[8];
    snprintf(fps_str, sizeof(fps_str), "%2u", (unsigned)ui->fps_display);

    int buf_idx = 0;
    for (uint16_t y0 = UI_LOWER_Y; y0 < HAL_DISP_HEIGHT; y0 += HAL_STRIP_LINES) {
        uint16_t sh = HAL_STRIP_LINES;
        if (y0 + sh > HAL_DISP_HEIGHT) sh = (uint16_t)(HAL_DISP_HEIGHT - y0);
        uint16_t *buf = video_scaler_get_strip_buf(buf_idx);

        strip_fill_rect(buf, y0, sh, 0, UI_LOWER_Y, HAL_DISP_WIDTH - 1, HAL_DISP_HEIGHT - 1, c_bg);

        if (ui->lower_mode == UI_LOWER_KEYBOARD) {
            /* Action toolbar y=180..199: [MENU] [LOAD] [123] [SHF] FPS [JOY] */
            if (y0 < UI_KBD_Y) {
                strip_fill_rect(buf, y0, sh, 0, UI_TOOLBAR_Y, 239, UI_KBD_Y - 1, c_bar);
                strip_draw_box(buf, y0, sh, UI_TB_MENU_X0 + 1, 181, UI_TB_MENU_X1 - 1, 198, c_key_sp, c_border);
                strip_draw_text_centered(buf, y0, sh, UI_TB_MENU_X0 + 1, 181, UI_TB_MENU_X1 - 1, 198, "MENU", c_black, 1);

                strip_draw_box(buf, y0, sh, UI_TB_LOAD_X0 + 1, 181, UI_TB_LOAD_X1 - 1, 198, c_amber, c_border);
                strip_draw_text_centered(buf, y0, sh, UI_TB_LOAD_X0 + 1, 181, UI_TB_LOAD_X1 - 1, 198, "LOAD", c_black, 1);

                strip_draw_box(buf, y0, sh, UI_TB_LAYER_X0 + 1, 181, UI_TB_LAYER_X1 - 1, 198, c_key, c_border);
                strip_draw_text_centered(buf, y0, sh, UI_TB_LAYER_X0 + 1, 181, UI_TB_LAYER_X1 - 1, 198,
                                         (ui->layer == UI_KBD_LAYER_ABC) ? "123" : "ABC", c_black, 1);

                uint16_t shf_bg = (ui->shift_state == UI_SHIFT_LOCKED) ? c_amber
                                : (ui->shift_state == UI_SHIFT_STICKY ? c_key_hi : c_key_sp);
                strip_draw_box(buf, y0, sh, UI_TB_SHIFT_X0 + 1, 181, UI_TB_SHIFT_X1 - 1, 198, shf_bg, c_border);
                strip_draw_text_centered(buf, y0, sh, UI_TB_SHIFT_X0 + 1, 181, UI_TB_SHIFT_X1 - 1, 198,
                                         (ui->shift_state == UI_SHIFT_LOCKED) ? "CAP" : "SHF", c_black, 1);

                if (ui->usb_kbd_connected) {
                    strip_draw_text_centered(buf, y0, sh, UI_TB_FPS_X0, 181, UI_TB_FPS_X1, 198, "KB", c_cyan, 1);
                } else {
                    strip_draw_text_centered(buf, y0, sh, UI_TB_FPS_X0, 181, UI_TB_FPS_X1, 198, fps_str, c_green, 1);
                }

                strip_draw_box(buf, y0, sh, UI_TB_JOY_X0 + 1, 181, UI_TB_JOY_X1 - 1, 198, c_key_ent, c_border);
                strip_draw_text_centered(buf, y0, sh, UI_TB_JOY_X0 + 1, 181, UI_TB_JOY_X1 - 1, 198, "JOY", c_black, 1);
            }

            /* Keyboard keys y=200..319 */
            if (y0 + sh > UI_KBD_Y) {
                int count = 0;
                const key_desc_t *keys = get_layer_keys(ui->layer, &count);
                for (int i = 0; i < count; i++) {
                    const key_desc_t *k = &keys[i];
                    if ((int)k->y1 < (int)y0 || (int)k->y0 >= (int)(y0 + sh)) continue;
                    bool pressed = (i == ui->active_key_idx);
                    bool is_shift_lit = (k->action == KEY_ACT_SHIFT && ui->shift_state != UI_SHIFT_OFF);
                    bool is_enter = (k->action == KEY_ACT_MATRIX && k->row == COCO_ROW_ENTER && k->col == COCO_COL_ENTER);
                    bool is_break = (k->action == KEY_ACT_MATRIX && k->row == COCO_ROW_BREAK && k->col == COCO_COL_BREAK);
                    bool is_clear = (k->action == KEY_ACT_MATRIX && k->row == COCO_ROW_CLEAR && k->col == COCO_COL_CLEAR);
                    uint16_t bg;
                    if (pressed)           bg = c_key_hi;
                    else if (is_shift_lit) bg = c_amber;
                    else if (is_enter)     bg = c_key_ent;
                    else if (is_break)     bg = c_key_brk;
                    else if (is_clear || k->action != KEY_ACT_MATRIX || k->arrow_glyph != 0 || k->x1 - k->x0 > 25)
                                           bg = c_key_sp;
                    else                   bg = c_key;

                    strip_draw_box(buf, y0, sh, k->x0 + 1, k->y0 + 1, k->x1 - 1, k->y1 - 1, bg, c_border);
                    if (k->arrow_glyph >= 1 && k->arrow_glyph <= 4) {
                        int gx = (k->x0 + k->x1 - 5) / 2;
                        int gy = (k->y0 + k->y1 - 7) / 2;
                        strip_draw_glyph5x7(buf, y0, sh, gx, gy,
                                            ui_arrows_5x7[k->arrow_glyph - 1], c_black, 1);
                    } else {
                        strip_draw_text_centered(buf, y0, sh, k->x0 + 1, k->y0 + 1,
                                                 k->x1 - 1, k->y1 - 1, k->label, c_black, 1);
                    }
                }
            }
        } else if (ui->lower_mode == UI_LOWER_LOAD) {
            /* Unified Media Loader (y=180..319) — live CoCo screen stays visible on top! */
            if (!ui->load_tape_view) {
                /* Header y=180..199: [KEY] | LOAD MEDIA (N) | [EJCT] */
                if (y0 < UI_KBD_Y) {
                    char hdr[24];
                    snprintf(hdr, sizeof(hdr), "MEDIA (%d)", (int)ui->media_count);
                    strip_fill_rect(buf, y0, sh, 0, UI_TOOLBAR_Y, 239, UI_KBD_Y - 1, c_bar);
                    strip_draw_box(buf, y0, sh, 1, 181, 50, 198, c_key_ent, c_border);
                    strip_draw_text_centered(buf, y0, sh, 1, 181, 50, 198, "KEY", c_black, 1);
                    strip_draw_text_centered(buf, y0, sh, 52, 181, 187, 198, hdr, c_amber, 1);
                    strip_draw_box(buf, y0, sh, 189, 181, 238, 198, c_key_brk, c_border);
                    strip_draw_text_centered(buf, y0, sh, 189, 181, 238, 198, "EJCT", c_black, 1);
                }

                /* 4 Media Rows y=200..295 (24 px each) */
                if (ui->media_count == 0) {
                    strip_draw_text_centered(buf, y0, sh, 4, 218, 235, 240, "NO TAPES/DISKS/CARTS FOUND", c_text, 1);
                    strip_draw_text_centered(buf, y0, sh, 4, 244, 235, 266, "PACK WITH tools/pack_media.py", c_amber, 1);
                } else {
                    for (int r = 0; r < 4; r++) {
                        int32_t idx = ui->media_page * 4 + r;
                        if (idx >= ui->media_count) break;
                        int ry0 = UI_KBD_Y + r * 24;
                        int ry1 = ry0 + 22;
                        if (ry1 < (int)y0 || ry0 >= (int)(y0 + sh)) continue;
                        bool sel = (idx == ui->media_sel);
                        const ui_media_item_t *it = &ui->media[idx];
                        const char *tag = (it->kind == UI_MEDIA_TAPE) ? "CAS"
                                        : (it->kind == UI_MEDIA_DISK) ? "DSK" : "CRT";
                        uint16_t tag_c  = (it->kind == UI_MEDIA_TAPE) ? c_amber
                                        : (it->kind == UI_MEDIA_DISK) ? c_cyan : c_mag;

                        strip_draw_box(buf, y0, sh, 2, ry0, 237, ry1,
                                       sel ? c_sel : c_key, sel ? c_black : c_border);
                        strip_draw_box(buf, y0, sh, 5, ry0 + 3, 28, ry1 - 3, tag_c, c_border);
                        strip_draw_text_centered(buf, y0, sh, 5, ry0 + 3, 28, ry1 - 3, tag, c_black, 1);
                        strip_draw_text_left(buf, y0, sh, 33, ry0 + 8, 233, it->name, c_black);
                    }
                }

                /* Footer Action Bar y=296..319: [<] [LOAD] [SCAN] [>] */
                if (y0 + sh > 296) {
                    bool has_sel = (ui->media_sel >= 0 && ui->media_sel < ui->media_count);
                    const char *load_lbl = "LOAD";
                    if (has_sel) {
                        ui_media_kind_t k = ui->media[ui->media_sel].kind;
                        load_lbl = (k == UI_MEDIA_TAPE) ? "OPEN TAPE"
                                 : (k == UI_MEDIA_DISK) ? "MOUNT DSK" : "RUN CART";
                    }
                    strip_draw_box(buf, y0, sh, 1, 297, 34, 318, c_key_sp, c_border);
                    strip_draw_text_centered(buf, y0, sh, 1, 297, 34, 318, "<", c_black, 1);

                    strip_draw_box(buf, y0, sh, 37, 297, 163, 318,
                                   has_sel ? c_key_hi : c_key_sp, c_border);
                    strip_draw_text_centered(buf, y0, sh, 37, 297, 163, 318, load_lbl, c_black, 1);

                    strip_draw_box(buf, y0, sh, 166, 297, 202, 318, c_key_sp, c_border);
                    strip_draw_text_centered(buf, y0, sh, 166, 297, 202, 318, "SCAN", c_black, 1);

                    strip_draw_box(buf, y0, sh, 205, 297, 238, 318, c_key_sp, c_border);
                    strip_draw_text_centered(buf, y0, sh, 205, 297, 238, 318, ">", c_black, 1);
                }
            } else {
                /* Tape Program Picker View (y=180..319) */
                if (y0 < UI_KBD_Y) {
                    strip_fill_rect(buf, y0, sh, 0, UI_TOOLBAR_Y, 239, UI_KBD_Y - 1, c_bar);
                    strip_draw_box(buf, y0, sh, 1, 181, 54, 198, c_key_sp, c_border);
                    strip_draw_text_centered(buf, y0, sh, 1, 181, 54, 198, "BACK", c_black, 1);
                    strip_draw_text_left(buf, y0, sh, 58, 186, 186, ui->tape_title, c_amber);
                    strip_draw_box(buf, y0, sh, 189, 181, 238, 198, c_key_ent, c_border);
                    strip_draw_text_centered(buf, y0, sh, 189, 181, 238, 198, "KEY", c_black, 1);
                }

                if (ui->cas_prog_count == 0) {
                    strip_draw_text_centered(buf, y0, sh, 4, 224, 235, 248, "RAW CASSETTE TAPE", c_text, 1);
                    strip_draw_text_centered(buf, y0, sh, 4, 248, 235, 270, "TAP CLOAD OR INSERT BELOW", c_amber, 1);
                } else {
                    int shown = (ui->cas_prog_count < 4) ? (int)ui->cas_prog_count : 4;
                    for (int r = 0; r < shown; r++) {
                        int ry0 = UI_KBD_Y + r * 24;
                        int ry1 = ry0 + 22;
                        if (ry1 < (int)y0 || ry0 >= (int)(y0 + sh)) continue;
                        bool sel = (r == ui->cas_prog_sel);
                        const ui_cas_prog_t *pr = &ui->cas_progs[r];
                        const char *ft = (pr->filetype == 2u) ? "ML " : "BAS";
                        uint16_t ft_c  = (pr->filetype == 2u) ? c_cyan : c_amber;
                        char line[36];
                        snprintf(line, sizeof(line), "%s \"%s\"",
                                 (pr->filetype == 2u) ? "CLOADM" : "CLOAD", pr->name);

                        strip_draw_box(buf, y0, sh, 2, ry0, 237, ry1,
                                       sel ? c_sel : c_key, sel ? c_black : c_border);
                        strip_draw_box(buf, y0, sh, 5, ry0 + 3, 28, ry1 - 3, ft_c, c_border);
                        strip_draw_text_centered(buf, y0, sh, 5, ry0 + 3, 28, ry1 - 3, ft, c_black, 1);
                        strip_draw_text_left(buf, y0, sh, 34, ry0 + 8, 233, line, c_black);
                    }
                }

                /* Footer y=296..319: [CLOAD] (0..118) | [INSERT] (121..191) | [KEY] (194..239) */
                if (y0 + sh > 296) {
                    const char *cload_lbl = "CLOAD";
                    if (ui->cas_prog_count > 0 && ui->cas_prog_sel < ui->cas_prog_count &&
                        ui->cas_progs[ui->cas_prog_sel].filetype == 2u) {
                        cload_lbl = "CLOADM";
                    }
                    strip_draw_box(buf, y0, sh, 1, 297, 118, 318, c_key_hi, c_border);
                    strip_draw_text_centered(buf, y0, sh, 1, 297, 118, 318, cload_lbl, c_black, 1);

                    strip_draw_box(buf, y0, sh, 121, 297, 191, 318, c_amber, c_border);
                    strip_draw_text_centered(buf, y0, sh, 121, 297, 191, 318, "INSERT", c_black, 1);

                    strip_draw_box(buf, y0, sh, 194, 297, 238, 318, c_key_sp, c_border);
                    strip_draw_text_centered(buf, y0, sh, 194, 297, 238, 318, "KEY", c_black, 1);
                }
            }
        } else {
            /* Touchpad Joystick Mode (y=180..319, full 240x140) */
            /* Left/Main Touchpad (0..167, 180..319) */
            strip_draw_box(buf, y0, sh, UI_JOY_PAD_X0 + 2, UI_JOY_PAD_Y0 + 2,
                           UI_JOY_PAD_X1 - 2, UI_JOY_PAD_Y1 - 2, c_pad_bg, c_green);

            /* Subtle crosshair at touchpad center (84, 250) */
            int cx = (UI_JOY_PAD_X0 + UI_JOY_PAD_X1) / 2;
            int cy = (UI_JOY_PAD_Y0 + UI_JOY_PAD_Y1) / 2;
            strip_fill_rect(buf, y0, sh, UI_JOY_PAD_X0 + 10, cy, UI_JOY_PAD_X1 - 10, cy, c_grid);
            strip_fill_rect(buf, y0, sh, cx, UI_JOY_PAD_Y0 + 10, cx, UI_JOY_PAD_Y1 - 10, c_grid);

            /* Live thumb puck indicator */
            int px = UI_JOY_PAD_X0 + 12 + (int)ui->puck_x * (UI_JOY_PAD_X1 - UI_JOY_PAD_X0 - 24) / 63;
            int py = UI_JOY_PAD_Y0 + 12 + (int)ui->puck_y * (UI_JOY_PAD_Y1 - UI_JOY_PAD_Y0 - 24) / 63;
            uint16_t puck_c = ui->puck_down ? c_green : c_key_sp;
            strip_draw_box(buf, y0, sh, px - 9, py - 9, px + 9, py + 9, puck_c, c_black);

            /* Upper-Right smaller [KEY] toggle button (172..235, 184..221) */
            strip_draw_box(buf, y0, sh, UI_JOY_TOGGLE_X0, UI_JOY_TOGGLE_Y0,
                           UI_JOY_TOGGLE_X1, UI_JOY_TOGGLE_Y1, c_key_ent, c_border);
            strip_draw_text_centered(buf, y0, sh, UI_JOY_TOGGLE_X0, UI_JOY_TOGGLE_Y0,
                                     UI_JOY_TOGGLE_X1, UI_JOY_TOGGLE_Y1, "KEY", c_black, 2);

            /* Lower-Right large single [FIRE] button (172..235, 230..315) */
            strip_draw_box(buf, y0, sh, UI_JOY_FIRE_X0, UI_JOY_FIRE_Y0,
                           UI_JOY_FIRE_X1, UI_JOY_FIRE_Y1,
                           ui->fire_down ? c_fire_hi : c_fire, c_text);
            strip_draw_text_centered(buf, y0, sh, UI_JOY_FIRE_X0, UI_JOY_FIRE_Y0,
                                     UI_JOY_FIRE_X1, UI_JOY_FIRE_Y1, "FIRE", c_text, 2);
        }

        hal_display_blit_window(0, y0, HAL_DISP_WIDTH - 1, (uint16_t)(y0 + sh - 1), buf, false);
        buf_idx ^= 1;
    }

    hal_display_wait_idle();
    ui->lower_dirty = false;
    ui->toolbar_dirty = false;
}
