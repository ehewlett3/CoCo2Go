#include "osd_menu.h"
#include "font_5x7.h"
#include "hal_display.h"
#include "hal_system.h"
#include "video_scaler.h"
#include <stdio.h>
#include <string.h>

static const char *k_basic_candidates[]  = {
    "/coco/roms/bas12.rom", "/coco/roms/bas13.rom",
    "/coco/roms/bas11.rom", "/coco/roms/bas10.rom"
};
static const char *k_extbas_candidates[] = {
    "/coco/roms/extbas11.rom", "/coco/roms/extbas10.rom"
};
static const char *k_disk_candidates[]   = {
    "/coco/roms/disk11.rom", "/coco/roms/disk10.rom"
};

bool coco_load_roms_from_sd(coco_machine_t *m) {
    if (!hal_storage_is_mounted()) {
        if (!hal_storage_mount()) return false;
    }

    bool got_basic = false;

    for (size_t i = 0; i < sizeof(k_basic_candidates) / sizeof(k_basic_candidates[0]); i++) {
        int32_t n = hal_storage_read_file(k_basic_candidates[i], m->rom_basic, sizeof(m->rom_basic));
        if (n == 8192) {
            m->has_basic_rom = true;
            got_basic = true;
            break;
        }
    }
    if (!got_basic) return false;

    for (size_t i = 0; i < sizeof(k_extbas_candidates) / sizeof(k_extbas_candidates[0]); i++) {
        int32_t n = hal_storage_read_file(k_extbas_candidates[i], m->rom_extbas, sizeof(m->rom_extbas));
        if (n == 8192) {
            m->has_extbas_rom = true;
            break;
        }
    }
    for (size_t i = 0; i < sizeof(k_disk_candidates) / sizeof(k_disk_candidates[0]); i++) {
        int32_t n = hal_storage_read_file(k_disk_candidates[i], m->rom_disk, sizeof(m->rom_disk));
        if (n == 8192) {
            m->has_disk_rom = true;
            break;
        }
    }

    coco_use_diag_rom(m, false);
    coco_reset(m, true);
    return true;
}

void osd_init(coco_osd_t *osd) {
    memset(osd, 0, sizeof(*osd));
    osd->screen = OSD_CLOSED;
    osd->brightness = 80;
}

void osd_open(coco_osd_t *osd, osd_screen_t screen, coco_machine_t *m) {
    osd->screen = screen;
    osd->dirty = true;
    osd->prev_touch_down = true; /* require fresh tap */
    if (m) m->paused = (screen != OSD_CLOSED);
}

bool osd_is_open(const coco_osd_t *osd) {
    return osd->screen != OSD_CLOSED;
}

static const char *browse_dir_for(osd_browse_kind_t k) {
    switch (k) {
        case OSD_BROWSE_DISK0:
        case OSD_BROWSE_DISK1: return "/coco/disks";
        case OSD_BROWSE_TAPE:  return "/coco/tapes";
        case OSD_BROWSE_CART:  return "/coco/carts";
        default:               return "/coco";
    }
}

static void osd_start_browse(coco_osd_t *osd, osd_browse_kind_t kind) {
    osd->browse_kind = kind;
    osd->scroll_off = 0;
    osd->file_count = 0;
    if (!hal_storage_is_mounted()) hal_storage_mount();
    if (hal_storage_is_mounted()) {
        int32_t n = hal_storage_list_dir(browse_dir_for(kind), osd->files, 16);
        osd->file_count = (n > 0) ? n : 0;
    }
    osd->screen = OSD_FILES;
    osd->dirty = true;
}

/* Strip drawing helpers for OSD */
static void osd_rect(uint16_t *buf, uint16_t y0, uint16_t h,
                     int rx0, int ry0, int rx1, int ry1, uint16_t fill, uint16_t border) {
    int sy0 = ry0 > (int)y0 ? ry0 : (int)y0;
    int sy1 = ry1 < (int)(y0 + h - 1) ? ry1 : (int)(y0 + h - 1);
    if (sy0 > sy1) return;
    if (rx0 < 0) rx0 = 0;
    if (rx1 >= HAL_DISP_WIDTH) rx1 = HAL_DISP_WIDTH - 1;
    for (int y = sy0; y <= sy1; y++) {
        uint16_t *row = &buf[(y - y0) * HAL_DISP_WIDTH];
        for (int x = rx0; x <= rx1; x++) {
            bool is_edge = (y == ry0 || y == ry1 || x == rx0 || x == rx1);
            row[x] = is_edge ? border : fill;
        }
    }
}

static void osd_text(uint16_t *buf, uint16_t y0, uint16_t h,
                     int tx, int ty, const char *s, uint16_t fg) {
    for (int i = 0; s[i]; i++) {
        char ch = s[i];
        if (ch < 0x20 || ch > 0x7E) continue;
        const uint8_t *g = ui_font_5x7[ch - 0x20];
        for (int col = 0; col < 5; col++) {
            uint8_t bits = g[col];
            for (int row = 0; row < 7; row++) {
                if (!(bits & (1u << row))) continue;
                int py = ty + row;
                int px = tx + i * 6 + col;
                if (py >= (int)y0 && py < (int)(y0 + h) && px >= 0 && px < HAL_DISP_WIDTH) {
                    buf[(py - y0) * HAL_DISP_WIDTH + px] = fg;
                }
            }
        }
    }
}

#define OSD_MAIN_ROWS 10

static void build_main_label(int row, const coco_machine_t *m, const coco_ui_input_t *ui,
                             const coco_osd_t *osd, char *out, size_t sz) {
    static const char *art_names[] = { "OFF", "RED/BLU", "BLU/RED" };
    static const char *joy_names[] = { "SPRING", "HOLD", "ARROWS" };
    static const char *rot_names[] = { "AUTO", "LAND-R", "LAND-L", "PORT" };
    switch (row) {
        case 0: snprintf(out, sz, "LOAD DISK 0 (.DSK/.JVC)"); break;
        case 1: snprintf(out, sz, "LOAD TAPE (.CAS)"); break;
        case 2: snprintf(out, sz, "LOAD CARTRIDGE (.CCC)"); break;
        case 3: snprintf(out, sz, "ARTIFACT: %s", art_names[m->vdg.artifact_mode % 3]); break;
        case 4: snprintf(out, sz, "FONT:%-6s ROT:%s",
                         m->vdg.use_t1_font ? "COCO2" : "6847",
                         rot_names[ui->screen_mode % 4]); break;
        case 5: snprintf(out, sz, "JOY:%-6s  CLICK:%s",
                         joy_names[ui->joy_style % 3],
                         m->audio.click_enabled ? "ON" : "OFF"); break;
        case 6: snprintf(out, sz, "CPU SPEED:%uX  RETICLE:%s",
                         (unsigned)(m->cpu_speed_mult ? m->cpu_speed_mult : 1u),
                         ui->show_cell_reticle ? "ON" : "OFF"); break;
        case 7: snprintf(out, sz, "TAP() EXT:%s  FASTCAS:%s",
                         m->touch_ext_enabled ? "ON" : "OFF",
                         m->cas_fast_load ? "ON" : "OFF"); break;
        case 8: {
            const char *um = (hal_usb_get_mode() == HAL_USB_MODE_HOST)
                           ? (hal_usb_kbd_connected() ? "KBD OK" : "KBD HOST")
                           : "PC MODE";
            snprintf(out, sz, "USB:%-8s  BRI:%u%%", um, (unsigned)osd->brightness);
            break;
        }
        case 9: snprintf(out, sz, "RESET  |  DIAG  |  PWR OFF"); break;
        default: out[0] = '\0'; break;
    }
}

static void osd_render(coco_osd_t *osd, const coco_machine_t *m, const coco_ui_input_t *ui) {
    uint16_t c_bg  = hal_rgb565(0x0C, 0x12, 0x16);
    uint16_t c_hdr = hal_rgb565(0x10, 0x48, 0x24);
    uint16_t c_btn = hal_rgb565(0x1C, 0x26, 0x30);
    uint16_t c_hi  = hal_rgb565(0x18, 0x80, 0x38);
    uint16_t c_bd  = hal_rgb565(0x38, 0x58, 0x48);
    uint16_t c_txt = hal_rgb565(0xF0, 0xF8, 0xF0);
    uint16_t c_grn = hal_rgb565(0x20, 0xF0, 0x50);

    int buf_idx = 0;
    for (uint16_t y0 = 0; y0 < HAL_DISP_HEIGHT; y0 += HAL_STRIP_LINES) {
        uint16_t sh = HAL_STRIP_LINES;
        if (y0 + sh > HAL_DISP_HEIGHT) sh = (uint16_t)(HAL_DISP_HEIGHT - y0);
        uint16_t *buf = video_scaler_get_strip_buf(buf_idx);

        osd_rect(buf, y0, sh, 0, 0, 239, 319, c_bg, c_bg);
        osd_rect(buf, y0, sh, 0, 0, 239, 25, c_hdr, c_grn);

        if (osd->screen == OSD_NO_ROM) {
            hal_touch_ic_t ic = hal_touch_detected_ic();
            const char *ic_str = (ic == HAL_TOUCH_IC_CST3530) ? "TOUCH IC: CST3530 (V2)"
                               : (ic == HAL_TOUCH_IC_CST328)  ? "TOUCH IC: CST328 (V1)"
                               : (ic == HAL_TOUCH_IC_HOST)    ? "TOUCH IC: HOST"
                                                              : "TOUCH IC: NOT FOUND";
            osd_text(buf, y0, sh, 12, 9, "COCO2GO - ROM SETUP", c_txt);
            osd_text(buf, y0, sh, 10, 36, "NO COCO ROMS IN FLASH OR SD.", c_txt);
            osd_text(buf, y0, sh, 10, 52, "OPT 1: INTERNAL 16MB FLASH:", c_grn);
            osd_text(buf, y0, sh, 12, 66, "tools/pack_media.py --flash", c_txt);
            osd_text(buf, y0, sh, 10, 84, "OPT 2: FAT32 MICROSD /coco/roms:", c_grn);
            osd_text(buf, y0, sh, 12, 98, "bas12.rom + extbas11.rom", c_txt);
            osd_text(buf, y0, sh, 10, 120, ic_str, c_grn);
            osd_text(buf, y0, sh, 10, 138, "TAP BELOW TO TEST HARDWARE NOW:", c_txt);

            osd_rect(buf, y0, sh, 16, 160, 223, 206, c_hi, c_txt);
            osd_text(buf, y0, sh, 36, 179, "LAUNCH 6809 DIAGNOSTIC", c_txt);

            osd_rect(buf, y0, sh, 16, 222, 223, 264, c_btn, c_bd);
            osd_text(buf, y0, sh, 52, 239, "RETRY MICROSD SCAN", c_txt);
        } else if (osd->screen == OSD_MAIN) {
            char hdr[32];
            uint16_t mv = hal_battery_voltage_mv();
            if (hal_battery_is_vbus_present()) {
                snprintf(hdr, sizeof(hdr), "COCO2GO  USB %u.%uV",
                         (unsigned)(mv / 1000u), (unsigned)((mv % 1000u) / 100u));
            } else {
                snprintf(hdr, sizeof(hdr), "COCO2GO  BAT %u%%", (unsigned)hal_battery_percent());
            }
            osd_text(buf, y0, sh, 8, 9, hdr, c_txt);
            osd_text(buf, y0, sh, 190, 9, "[BACK]", c_grn);

            for (int r = 0; r < OSD_MAIN_ROWS; r++) {
                int ry0 = 30 + r * 28;
                int ry1 = ry0 + 25;
                char lbl[44];
                build_main_label(r, m, ui, osd, lbl, sizeof(lbl));
                osd_rect(buf, y0, sh, 6, ry0, 233, ry1, (r == 9) ? c_hi : c_btn, c_bd);
                osd_text(buf, y0, sh, 14, ry0 + 9, lbl, c_txt);
            }
            if (osd->status_msg[0]) {
                osd_text(buf, y0, sh, 8, 311, osd->status_msg, c_grn);
            }
        } else if (osd->screen == OSD_FILES) {
            osd_text(buf, y0, sh, 8, 9, browse_dir_for(osd->browse_kind), c_txt);
            osd_text(buf, y0, sh, 190, 9, "[BACK]", c_grn);
            if (osd->file_count == 0) {
                osd_text(buf, y0, sh, 16, 60, "NO FILES IN FLASH OR SD", c_txt);
            } else {
                int shown = osd->file_count < 9 ? osd->file_count : 9;
                for (int i = 0; i < shown; i++) {
                    int ry0 = 32 + i * 28;
                    osd_rect(buf, y0, sh, 6, ry0, 233, ry0 + 25, c_btn, c_bd);
                    osd_text(buf, y0, sh, 14, ry0 + 9, osd->files[i].name, c_txt);
                }
            }
            osd_rect(buf, y0, sh, 6, 288, 233, 314, c_hi, c_txt);
            osd_text(buf, y0, sh, 74, 297, "EJECT / CLEAR", c_txt);
        }

        hal_display_blit_window(0, y0, 239, (uint16_t)(y0 + sh - 1), buf, false);
        buf_idx ^= 1;
    }

    hal_display_wait_idle();
    osd->dirty = false;
}

bool osd_step(coco_osd_t *osd, coco_machine_t *m, coco_ui_input_t *ui,
              const hal_touch_state_t *ts) {
    if (osd->screen == OSD_CLOSED) return false;

    if (osd->dirty) {
        osd_render(osd, m, ui);
    }

    bool down = ts->count > 0;
    if (down && !osd->prev_touch_down) {
        uint16_t x = ts->points[0].x;
        uint16_t y = ts->points[0].y;
        audio_coco_trigger_click(&m->audio);

        if (osd->screen == OSD_NO_ROM) {
            if (y >= 160 && y <= 206) {
                coco_use_diag_rom(m, true);
                coco_reset(m, true);
                osd->screen = OSD_CLOSED;
                m->paused = false;
                ui->lower_dirty = true;
            } else if (y >= 222 && y <= 264) {
                if (coco_load_roms_from_sd(m)) {
                    osd->screen = OSD_CLOSED;
                    m->paused = false;
                    ui->lower_dirty = true;
                } else {
                    osd->dirty = true;
                }
            }
        } else if (osd->screen == OSD_MAIN) {
            if (y < 28) {
                osd->screen = OSD_CLOSED;
                m->paused = false;
                ui->lower_dirty = true;
            } else if (y >= 30 && y < 30 + OSD_MAIN_ROWS * 28) {
                int r = (int)((y - 30) / 28);
                switch (r) {
                    case 0: osd_start_browse(osd, OSD_BROWSE_DISK0); break;
                    case 1: osd_start_browse(osd, OSD_BROWSE_TAPE);  break;
                    case 2: osd_start_browse(osd, OSD_BROWSE_CART);  break;
                    case 3:
                        m->vdg.artifact_mode = (vdg_artifact_mode_t)((m->vdg.artifact_mode + 1) % 3);
                        osd->dirty = true;
                        break;
                    case 4:
                        if (x < 120) {
                            m->vdg.use_t1_font = !m->vdg.use_t1_font;
                        } else {
                            ui->screen_mode = (ui_screen_mode_t)((ui->screen_mode + 1) % 4);
                        }
                        osd->dirty = true;
                        break;
                    case 5:
                        if (x < 130) {
                            ui->joy_style = (ui_joy_style_t)((ui->joy_style + 1) % 3);
                        } else {
                            m->audio.click_enabled = !m->audio.click_enabled;
                        }
                        osd->dirty = true;
                        break;
                    case 6:
                        if (x < 120) {
                            m->cpu_speed_mult = (m->cpu_speed_mult == 1u) ? 2u
                                              : (m->cpu_speed_mult == 2u ? 4u : 1u);
                        } else {
                            ui->show_cell_reticle = !ui->show_cell_reticle;
                        }
                        osd->dirty = true;
                        break;
                    case 7:
                        if (x < 125) {
                            m->touch_ext_enabled = !m->touch_ext_enabled;
                            m->touch_ext_hooked = false;
                        } else {
                            m->cas_fast_load = !m->cas_fast_load;
                        }
                        osd->dirty = true;
                        break;
                    case 8:
                        if (x < 140) {
                            hal_usb_mode_t next = (hal_usb_get_mode() == HAL_USB_MODE_HOST)
                                                ? HAL_USB_MODE_DEVICE : HAL_USB_MODE_HOST;
                            hal_usb_set_mode(next);
                        } else {
                            osd->brightness = (osd->brightness >= 100) ? 25 : (uint8_t)(osd->brightness + 25);
                            hal_display_set_backlight(osd->brightness);
                        }
                        osd->dirty = true;
                        break;
                    case 9:
                        if (x < 80) {
                            coco_reset(m, true);
                        } else if (x < 160) {
                            coco_use_diag_rom(m, !m->use_diag_rom);
                            coco_reset(m, true);
                        } else {
                            hal_battery_power_off();
                        }
                        osd->screen = OSD_CLOSED;
                        m->paused = false;
                        ui->lower_dirty = true;
                        break;
                }
            }
        } else if (osd->screen == OSD_FILES) {
            if (y < 28) {
                osd->screen = OSD_MAIN;
                osd->dirty = true;
            } else if (y >= 288) {
                if (osd->browse_kind == OSD_BROWSE_DISK0) fdc_eject(&m->fdc, 0);
                else if (osd->browse_kind == OSD_BROWSE_TAPE) coco_cas_eject(&m->cassette);
                else if (osd->browse_kind == OSD_BROWSE_CART) { coco_load_cart_rom(m, NULL, 0); coco_reset(m, true); }
                snprintf(osd->status_msg, sizeof(osd->status_msg), "EJECTED");
                osd->screen = OSD_MAIN;
                osd->dirty = true;
            } else if (y >= 32) {
                int idx = (int)((y - 32) / 28);
                if (idx >= 0 && idx < osd->file_count && idx < 9) {
                    char fullpath[128];
                    snprintf(fullpath, sizeof(fullpath), "%s/%s",
                             browse_dir_for(osd->browse_kind), osd->files[idx].name);
                    if (osd->browse_kind == OSD_BROWSE_DISK0) {
                        bool ok = fdc_mount(&m->fdc, 0, fullpath, true);
                        snprintf(osd->status_msg, sizeof(osd->status_msg), ok ? "DISK0 MOUNTED" : "MOUNT FAILED");
                    } else if (osd->browse_kind == OSD_BROWSE_TAPE) {
                        bool ok = coco_cas_insert(&m->cassette, fullpath);
                        snprintf(osd->status_msg, sizeof(osd->status_msg), ok ? "TAPE INSERTED" : "TAPE FAILED");
                    } else if (osd->browse_kind == OSD_BROWSE_CART) {
                        int32_t n = hal_storage_read_file(fullpath, m->rom_cart, sizeof(m->rom_cart));
                        if (n > 0) {
                            m->cart_rom_size = (uint16_t)n;
                            m->has_cart_rom = true;
                            m->use_diag_rom = false;
                            coco_reset(m, true);
                            snprintf(osd->status_msg, sizeof(osd->status_msg), "CART LOADED");
                        }
                    }
                    osd->screen = OSD_CLOSED;
                    m->paused = false;
                    ui->lower_dirty = true;
                }
            }
        }
    }

    osd->prev_touch_down = down;
    return osd->screen != OSD_CLOSED;
}
