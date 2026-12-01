/*
 * CoCo2Go — Portrait Split-Screen Touch Keyboard, Media Loader, Touchpad Joystick & Input Router
 *
 * Screen geometry (240 x 320 portrait):
 *   Upper zone (y =   0..179, 240 x 180): CoCo 4:3 display + character-mapped touch
 *   Lower zone (y = 180..319, 240 x 140): Toggleable between:
 *     - KEYBOARD MODE:
 *         Toolbar (y = 180..199, 240 x 20): [MENU] [LOAD] [123] [SHF] FPS [JOY]
 *         Keys    (y = 200..319, 240 x 120): 4 rows x 30 px (ABC / 123-SYM layers)
 *     - LOAD MEDIA MODE (replaces lower panel while CoCo display stays live on top!):
 *         Header  (y = 180..199, 240 x 20): [KEY]  LOAD MEDIA  [EJCT]
 *         List    (y = 200..295, 240 x 96): 4 rows x 24 px (all CAS/DSK/CRT or CAS progs)
 *         Actions (y = 296..319, 240 x 24): [<] [LOAD / CLOAD] [INS/RWD] [>]
 *     - JOYSTICK MODE:
 *         Touchpad Joystick (x =   0..167, y = 180..319, 168 x 140)
 *         [KEY] Toggle      (x = 172..235, y = 184..221,  64 x  38)
 *         Safety Dead-Zone  (y = 222..229,   8 px gap)
 *         [FIRE] Button     (x = 172..235, y = 230..315,  64 x  86)
 */
#ifndef COCO2GO_KEYBOARD_H
#define COCO2GO_KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>
#include "coco_machine.h"
#include "hal_touch.h"

/* Lower panel geometry constants (shared with tests and renderer) */
#define UI_UPPER_H          180
#define UI_LOWER_Y          180
#define UI_LOWER_H          140
#define UI_TOOLBAR_Y        180
#define UI_TOOLBAR_H        20
#define UI_KBD_Y            200
#define UI_KBD_H            120
#define UI_KEY_ROW_H        30

/* Joystick mode rectangles */
#define UI_JOY_PAD_X0       0
#define UI_JOY_PAD_X1       167
#define UI_JOY_PAD_Y0       180
#define UI_JOY_PAD_Y1       319

#define UI_JOY_TOGGLE_X0    172
#define UI_JOY_TOGGLE_X1    235
#define UI_JOY_TOGGLE_Y0    184
#define UI_JOY_TOGGLE_Y1    221

/* Dead-zone gap: y = 222..229 */
#define UI_JOY_FIRE_X0      172
#define UI_JOY_FIRE_X1      235
#define UI_JOY_FIRE_Y0      230
#define UI_JOY_FIRE_Y1      315

/* Keyboard toolbar buttons (y = 180..199, 240 px total) */
#define UI_TB_MENU_X0       0
#define UI_TB_MENU_X1       41
#define UI_TB_LOAD_X0       42
#define UI_TB_LOAD_X1       93
#define UI_TB_LAYER_X0      94
#define UI_TB_LAYER_X1      131
#define UI_TB_SHIFT_X0      132
#define UI_TB_SHIFT_X1      167
#define UI_TB_FPS_X0        168
#define UI_TB_FPS_X1        187
#define UI_TB_JOY_X0        188
#define UI_TB_JOY_X1        239

#define UI_MEDIA_MAX_ITEMS  32
#define UI_CAS_MAX_PROGS    8

typedef enum {
    UI_LOWER_KEYBOARD = 0,
    UI_LOWER_JOYSTICK = 1,
    UI_LOWER_LOAD     = 2
} ui_lower_mode_t;

typedef enum {
    UI_MEDIA_TAPE = 0,
    UI_MEDIA_DISK = 1,
    UI_MEDIA_CART = 2
} ui_media_kind_t;

typedef struct {
    ui_media_kind_t kind;
    char            name[64];
    uint32_t        size;
} ui_media_item_t;

typedef struct {
    char    name[9];   /* CoCo 8-char program name (trimmed) */
    uint8_t filetype;  /* 0=BASIC (CLOAD), 1=DATA, 2=ML (CLOADM) */
} ui_cas_prog_t;

typedef enum {
    UI_KBD_LAYER_ABC = 0,
    UI_KBD_LAYER_SYM = 1
} ui_kbd_layer_t;

typedef enum {
    UI_SHIFT_OFF    = 0,
    UI_SHIFT_STICKY = 1,
    UI_SHIFT_LOCKED = 2
} ui_shift_state_t;

typedef enum {
    UI_JOY_ANALOG_SPRING = 0, /* Spring-return to (31,31) on lift */
    UI_JOY_ANALOG_HOLD   = 1, /* Keep last X/Y on lift */
    UI_JOY_DIGITAL_ARROW = 2  /* Map touchpad to UP/DOWN/LEFT/RIGHT & FIRE to SPACE */
} ui_joy_style_t;

typedef enum {
    UI_SCREEN_AUTO     = 0, /* IMU auto-landscape (320x240) when USB keyboard connected */
    UI_SCREEN_LAND_R   = 1, /* Force 320x240 landscape (90 deg, USB-C right) */
    UI_SCREEN_LAND_L   = 2, /* Force 320x240 landscape (270 deg, USB-C left) */
    UI_SCREEN_PORTRAIT = 3  /* Lock 240x320 portrait with on-screen keyboard */
} ui_screen_mode_t;

typedef struct {
    ui_lower_mode_t  lower_mode;
    ui_kbd_layer_t   layer;
    ui_shift_state_t shift_state;
    ui_joy_style_t   joy_style;
    ui_screen_mode_t screen_mode;
    uint8_t          joy_port;        /* 0 = Right joystick, 1 = Left joystick */
    bool             show_cell_reticle;

    /* Visual/runtime state */
    bool             lower_dirty;
    bool             toolbar_dirty;
    bool             menu_requested;
    bool             usb_kbd_connected;
    uint8_t          fps_display;

    /* Per-touch-slot tracking for multi-touch (up to 5 fingers) */
    bool             prev_active;
    int8_t           active_key_idx;  /* Currently highlighted key (-1 if none) */
    int8_t           prev_key_idx;
    uint8_t          key_drop_grace;  /* Brief release debounce against 1-frame touch flicker */
    uint8_t          last_held_cols[COCO_KEY_COLS];
    bool             prev_tb_down;
    bool             prev_toggle_down;
    bool             wait_lower_release; /* Ignore lower panel until finger lifts after mode switch */

    /* Joystick touchpad visual puck & fire state */
    uint8_t          puck_x;          /* 0..63 */
    uint8_t          puck_y;          /* 0..63 */
    bool             puck_down;
    bool             fire_down;
    uint8_t          prev_puck_x;
    uint8_t          prev_puck_y;
    bool             prev_fire_down;
    bool             prev_puck_down;
    uint8_t          prev_arrow_mask; /* bits 0..3 = U/D/L/R for digital mode */

    /* Lower-panel unified media loader state (UI_LOWER_LOAD) */
    ui_media_item_t  media[UI_MEDIA_MAX_ITEMS];
    int32_t          media_count;
    int32_t          media_sel;
    int32_t          media_page;
    bool             load_tape_view;  /* true = picking a named program inside selected .CAS */
    char             tape_path[96];
    char             tape_title[40];
    ui_cas_prog_t    cas_progs[UI_CAS_MAX_PROGS];
    int32_t          cas_prog_count;
    int32_t          cas_prog_sel;
    bool             prev_load_down;
} coco_ui_input_t;

void ui_input_init(coco_ui_input_t *ui);
void ui_input_set_mode(coco_ui_input_t *ui, coco_machine_t *m, ui_lower_mode_t mode);
void ui_input_scan_media(coco_ui_input_t *ui);

/* Process live touch points and drive CoCo PIA0, Joystick, and $FF70-$FF77 Touch I/O */
void ui_input_process_touch(coco_ui_input_t *ui, coco_machine_t *m,
                            const hal_touch_state_t *ts);

/* Render lower control panel (keyboard or touchpad joystick) when dirty */
void ui_input_render_lower(coco_ui_input_t *ui, bool force_full);

/* Helper used by tests/UI to inspect a key label */
int  ui_input_hit_test_key(ui_kbd_layer_t layer, uint16_t x, uint16_t y);

#endif /* COCO2GO_KEYBOARD_H */
