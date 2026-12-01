/*
 * CoCo2Go — Touch OSD Settings Menu, SD File Browser & Missing-ROM Setup Screen
 */
#ifndef COCO2GO_OSD_MENU_H
#define COCO2GO_OSD_MENU_H

#include <stdbool.h>
#include <stdint.h>
#include "coco_machine.h"
#include "hal_storage.h"
#include "hal_touch.h"
#include "keyboard.h"

typedef enum {
    OSD_CLOSED = 0,
    OSD_MAIN   = 1,
    OSD_FILES  = 2,
    OSD_NO_ROM = 3
} osd_screen_t;

typedef enum {
    OSD_BROWSE_DISK0 = 0,
    OSD_BROWSE_DISK1 = 1,
    OSD_BROWSE_TAPE  = 2,
    OSD_BROWSE_CART  = 3
} osd_browse_kind_t;

typedef struct {
    osd_screen_t      screen;
    osd_browse_kind_t browse_kind;
    bool              dirty;
    bool              prev_touch_down;
    uint8_t           brightness;      /* 25, 50, 75, 100 */

    /* File browser cache */
    hal_dirent_t      files[16];
    int32_t           file_count;
    int32_t           scroll_off;
    char              status_msg[40];
} coco_osd_t;

void osd_init(coco_osd_t *osd);
void osd_open(coco_osd_t *osd, osd_screen_t screen, coco_machine_t *m);
bool osd_is_open(const coco_osd_t *osd);

/* Process touch & render OSD while open. Returns false once OSD closes. */
bool osd_step(coco_osd_t *osd, coco_machine_t *m, coco_ui_input_t *ui,
              const hal_touch_state_t *ts);

/* Attempt to load CoCo 1/2 ROMs from /coco/roms/ on MicroSD. Returns true if BASIC loaded. */
bool coco_load_roms_from_sd(coco_machine_t *m);

#endif /* COCO2GO_OSD_MENU_H */
