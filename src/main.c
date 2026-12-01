/*
 * CoCo2Go — Main Dual-Core Entry Point for Waveshare RP2350-Touch-LCD-2.8
 *
 * Core 0: Real-time 59.92 Hz TRS-80 Color Computer 1/2 (64K) emulation loop
 * Core 1: ST7789T3 DMA display streaming (240x180+140 portrait / 320x240 landscape),
 *         auto-probed CST328/CST3530 multi-touch UI, QMI8658 IMU auto-rotate,
 *         dual-role USB (PC CDC/picotool <-> USB-C HID keyboard host), battery
 *         power button, OSD menu & I2S audio DMA
 */
#include <stdio.h>
#include <string.h>

#include "coco_machine.h"
#include "flash_fs.h"
#include "hal_audio.h"
#include "hal_display.h"
#include "hal_storage.h"
#include "hal_system.h"
#include "hal_touch.h"
#include "imu_orient.h"
#include "keyboard.h"
#include "osd_menu.h"
#include "touch_io.h"
#include "usb_hid_coco.h"
#include "video_scaler.h"

/* Target NTSC CoCo frame period: 1 / 59.9227 Hz = 16,688 us */
#define COCO_FRAME_US 16688ULL

static coco_machine_t       g_coco;
static coco_ui_input_t      g_ui;
static coco_osd_t           g_osd;
static coco_usb_hid_state_t g_usb_hid;
static imu_orient_state_t   g_imu_orient;

static volatile uint32_t    g_emu_frames_rendered = 0;
static volatile bool        g_core1_ready         = false;
static volatile uint8_t     g_cur_rot             = HAL_DISP_ROT_0;
static volatile int16_t     g_last_ax = 0, g_last_ay = 0, g_last_az = 0;

static void core1_ui_loop(void) {
    /* Bring up Dual-Role USB on Core 1 so USBCTRL_IRQ & TinyUSB stay completely off Core 0 */
    hal_usb_init();

    uint32_t       last_presented = 0xFFFFFFFFu;
    uint32_t       fps_frames     = 0;
    uint64_t       fps_t0         = hal_time_us();
    uint64_t       usb_t0         = fps_t0;
    uint64_t       imu_t0         = fps_t0;
    hal_disp_rot_t cur_rot        = HAL_DISP_ROT_0;
    hal_disp_rot_t imu_rot        = HAL_DISP_ROT_0;
    bool           prev_land_2f   = false;
    int16_t        audio_tmp[256];

    /* Initial full lower panel paint if OSD isn't covering screen */
    if (!osd_is_open(&g_osd)) {
        ui_input_render_lower(&g_ui, true);
    }
    g_core1_ready = true;

    for (;;) {
        uint64_t now = hal_time_us();
        bool did_frame = false;

        /* 1. Service Dual-Role USB & Battery button at 1 kHz (avoids XIP cache thrashing!) */
        if (now - usb_t0 >= 1000ULL) {
            usb_t0 = now;
            hal_usb_service();
            hal_battery_poll_button();

            /* Optional USB CDC serial keyboard bridge (type from Mac/PC into CoCo in Device mode) */
            int sch = hal_serial_getchar_nonblock();
            while (sch >= 0) {
                if (!g_coco.paused) {
                    key_matrix_enqueue_ascii(&g_coco.keys, (char)sch);
                }
                sch = hal_serial_getchar_nonblock();
            }

            /* Sync USB HID keyboard connection badge & drain HID reports */
            bool kbd = hal_usb_kbd_connected();
            if (kbd != g_ui.usb_kbd_connected) {
                g_ui.usb_kbd_connected = kbd;
                g_ui.toolbar_dirty = true;
                if (!kbd) {
                    usb_hid_coco_clear(&g_usb_hid, &g_coco.keys);
                }
            }

            uint8_t hid_rep[8];
            while (hal_usb_pop_hid_report(hid_rep)) {
                usb_hid_action_t act = usb_hid_coco_process_report(&g_usb_hid, &g_coco.keys, hid_rep);
                switch (act) {
                    case USB_HID_ACT_MENU:
                        if (osd_is_open(&g_osd)) {
                            g_osd.screen = OSD_CLOSED;
                            g_coco.paused = false;
                            g_ui.lower_dirty = true;
                        } else {
                            osd_open(&g_osd, OSD_MAIN, &g_coco);
                        }
                        break;
                    case USB_HID_ACT_LOAD:
                        if (!osd_is_open(&g_osd)) {
                            ui_lower_mode_t next = (g_ui.lower_mode == UI_LOWER_LOAD)
                                                 ? UI_LOWER_KEYBOARD : UI_LOWER_LOAD;
                            ui_input_set_mode(&g_ui, &g_coco, next);
                        }
                        break;
                    case USB_HID_ACT_JOY:
                        if (!osd_is_open(&g_osd)) {
                            ui_lower_mode_t next = (g_ui.lower_mode == UI_LOWER_JOYSTICK)
                                                 ? UI_LOWER_KEYBOARD : UI_LOWER_JOYSTICK;
                            ui_input_set_mode(&g_ui, &g_coco, next);
                        }
                        break;
                    case USB_HID_ACT_ROTATE:
                        g_ui.screen_mode = (ui_screen_mode_t)((g_ui.screen_mode + 1) % 4);
                        if (osd_is_open(&g_osd)) g_osd.dirty = true;
                        break;
                    case USB_HID_ACT_RESET:
                        coco_reset(&g_coco, true);
                        break;
                    case USB_HID_ACT_SPEED:
                        g_coco.cpu_speed_mult = (g_coco.cpu_speed_mult == 1u) ? 2u
                                              : (g_coco.cpu_speed_mult == 2u ? 4u : 1u);
                        if (osd_is_open(&g_osd)) g_osd.dirty = true;
                        break;
                    case USB_HID_ACT_NONE:
                    default:
                        break;
                }
            }
        }
        bool kbd = g_ui.usb_kbd_connected;

        /* 2. Keep PCM5101A I2S DMA fed continuously */
        size_t got = audio_coco_pop(&g_coco.audio, audio_tmp, 256);
        if (got > 0) {
            hal_audio_push_samples(audio_tmp, got);
        }
        hal_audio_service();

        /* 3. Poll QMI8658 IMU at 10 Hz for automatic full-screen landscape rotation */
        if (hal_imu_is_present() && (now - imu_t0 >= 100000ULL)) {
            imu_t0 = now;
            hal_imu_sample_t imu;
            if (hal_imu_read(&imu)) {
                g_last_ax = imu.acc_x;
                g_last_ay = imu.acc_y;
                g_last_az = imu.acc_z;
                imu_rot = imu_orient_update(&g_imu_orient, imu.acc_x, imu.acc_y, imu.acc_z);
            }
        }

        /* 4. Resolve desired display rotation (Portrait 240x320 vs Full-Screen Landscape 320x240) */
        hal_disp_rot_t desired_rot = HAL_DISP_ROT_0;
        if (osd_is_open(&g_osd) || g_ui.lower_mode == UI_LOWER_LOAD) {
            /* OSD menus and lower-panel [LOAD] browser always run in crisp portrait */
            desired_rot = HAL_DISP_ROT_0;
        } else {
            switch (g_ui.screen_mode) {
                case UI_SCREEN_LAND_R:   desired_rot = HAL_DISP_ROT_90;  break;
                case UI_SCREEN_LAND_L:   desired_rot = HAL_DISP_ROT_270; break;
                case UI_SCREEN_PORTRAIT: desired_rot = HAL_DISP_ROT_0;   break;
                case UI_SCREEN_AUTO:
                default:
                    /* Auto-rotate into full-screen landscape whenever a USB keyboard is attached */
                    desired_rot = kbd ? imu_rot : HAL_DISP_ROT_0;
                    break;
            }
        }

        if (desired_rot != cur_rot) {
            cur_rot = desired_rot;
            g_cur_rot = (uint8_t)cur_rot;
            hal_display_set_rotation(cur_rot);
            hal_touch_set_rotation((uint8_t)cur_rot);
            hal_display_fill_rect(0, 0, hal_display_width(), hal_display_height(), 0);
            last_presented = 0xFFFFFFFFu;
            if (cur_rot == HAL_DISP_ROT_90 || cur_rot == HAL_DISP_ROT_270) {
                /* Clear any touch-held on-screen keys when entering full-screen landscape */
                for (int c = 0; c < COCO_KEY_COLS; c++) {
                    g_coco.keys.held_cols[c] = 0;
                }
                g_coco.touch_io.lower_joystick_active = false;
            } else {
                g_ui.lower_dirty   = true;
                g_ui.toolbar_dirty = true;
                if (osd_is_open(&g_osd)) {
                    g_osd.dirty = true;
                }
            }
        }

        /* 5. Poll capacitive multi-touch (coordinates auto-transformed to cur_rot) */
        hal_touch_state_t ts;
        hal_touch_poll(&ts);

        /* 6. OSD Menu / Missing ROM Setup Screen */
        if (osd_is_open(&g_osd)) {
            osd_step(&g_osd, &g_coco, &g_ui, &ts);
            if (!osd_is_open(&g_osd)) {
                ui_input_render_lower(&g_ui, true);
                last_presented = 0xFFFFFFFFu;
            }
            hal_sleep_us(2000);
            continue;
        }

        bool is_landscape = (cur_rot == HAL_DISP_ROT_90 || cur_rot == HAL_DISP_ROT_270);
        if (is_landscape) {
            /* 7A. Full-Screen Landscape (320x240):
             *     - Two-finger tap anywhere opens [MENU]
             *     - Single-finger touch drives TAP()/TCH()/KoalaPad across full 320x240 display */
            bool two_finger = (ts.count >= 2u);
            if (two_finger && !prev_land_2f) {
                prev_land_2f = true;
                touch_io_update_viewport_sized(&g_coco.touch_io, &g_coco.keys,
                                               false, 0, 0, VIEWPORT_LAND_W, VIEWPORT_LAND_H, 0);
                osd_open(&g_osd, OSD_MAIN, &g_coco);
                continue;
            }
            prev_land_2f = two_finger;

            if (ts.count == 1u) {
                touch_io_update_viewport_sized(&g_coco.touch_io, &g_coco.keys,
                                               true, ts.points[0].x, ts.points[0].y,
                                               VIEWPORT_LAND_W, VIEWPORT_LAND_H, 1u);
            } else {
                touch_io_update_viewport_sized(&g_coco.touch_io, &g_coco.keys,
                                               false, 0, 0, VIEWPORT_LAND_W, VIEWPORT_LAND_H, 0);
            }

            uint32_t cur_frame = g_emu_frames_rendered;
            if (cur_frame != last_presented) {
                last_presented = cur_frame;
                bool reticle = g_ui.show_cell_reticle && g_coco.touch_io.down;
                video_scaler_present_landscape(&g_coco.vdg, reticle,
                                               g_coco.touch_io.col, g_coco.touch_io.row);
                fps_frames++;
                did_frame = true;
            }
        } else {
            /* 7B. Portrait Split-Screen (240x180 upper CoCo + 240x140 lower Keyboard/Load/Joy) */
            prev_land_2f = false;
            ui_input_process_touch(&g_ui, &g_coco, &ts);
            if (g_ui.menu_requested) {
                g_ui.menu_requested = false;
                osd_open(&g_osd, OSD_MAIN, &g_coco);
                continue;
            }

            uint32_t cur_frame = g_emu_frames_rendered;
            if (cur_frame != last_presented) {
                last_presented = cur_frame;
                bool reticle = g_ui.show_cell_reticle && g_coco.touch_io.down;
                video_scaler_present(&g_coco.vdg, reticle,
                                     g_coco.touch_io.col, g_coco.touch_io.row);
                fps_frames++;
                did_frame = true;
            }

            ui_input_render_lower(&g_ui, false);
        }

        /* Update FPS display once per second */
        if (now - fps_t0 >= 1000000ULL) {
            g_ui.fps_display = (fps_frames > 99u) ? 99u : (uint8_t)fps_frames;
            if (!is_landscape && g_ui.lower_mode == UI_LOWER_KEYBOARD) {
                g_ui.toolbar_dirty = true;
            }
            fps_frames = 0;
            fps_t0 = now;
        }

        /* Yield shared XIP Flash cache to Core 0 when no frame was presented on this pass */
        if (!did_frame) {
            hal_sleep_us(500);
        }
    }
}

int main(void) {
    hal_system_init();
    hal_display_init();
    video_scaler_init();
    hal_touch_ic_t ic = hal_touch_init();
    bool imu_ok = hal_imu_init();
    hal_audio_init(HAL_AUDIO_SAMPLE_RATE);

    printf("\n=== CoCo2Go (TRS-80 Color Computer 1/2 64K for RP2350-Touch-LCD-2.8) ===\n");
    printf("[boot] Touch IC: %s | IMU: %s | VBUS=%d Bat=%umV (%u%%)\n",
           (ic == HAL_TOUCH_IC_CST3530) ? "CST3530 (V2)" :
           (ic == HAL_TOUCH_IC_CST328)  ? "CST328 (V1)"  : "NONE",
           imu_ok ? "QMI8658" : "NONE",
           hal_battery_is_vbus_present() ? 1 : 0,
           (unsigned)hal_battery_voltage_mv(),
           (unsigned)hal_battery_percent());

    coco_init(&g_coco);
    ui_input_init(&g_ui);
    osd_init(&g_osd);
    usb_hid_coco_init(&g_usb_hid);
    imu_orient_init(&g_imu_orient);

    /* Mount storage (MicroSD + Internal 16MB Flash Media Volume at 0x10100000) and load CoCo ROMs */
    hal_storage_mount();
    if (coco_load_roms_from_sd(&g_coco)) {
        printf("[boot] Loaded CoCo ROMs (ExtBAS=%d, Disk=%d, FlashFiles=%lu)\n",
               g_coco.has_extbas_rom ? 1 : 0, g_coco.has_disk_rom ? 1 : 0,
               (unsigned long)flash_fs_file_count());
    } else {
        printf("[boot] No CoCo ROMs in MicroSD or Internal Flash -> showing setup screen\n");
        osd_open(&g_osd, OSD_NO_ROM, &g_coco);
    }

    /* Launch Core 1 for Display DMA, Multi-Touch UI, IMU Auto-Rotate, Dual-Role USB & Audio */
    hal_launch_core1(core1_ui_loop);
    while (!g_core1_ready) {
        hal_sleep_ms(1);
    }

    /* Core 0: Paced 59.92 Hz MC6809 + SAM + PIA + MC6847 Emulation Loop */
    uint64_t next_frame_us = hal_time_us();
    uint64_t next_log_us   = next_frame_us + 2000000ULL;
    uint32_t last_frame_us = 0;
    for (;;) {
        if (!g_coco.paused) {
            uint64_t f0 = hal_time_us();
            coco_run_frame(&g_coco);
            last_frame_us = (uint32_t)(hal_time_us() - f0);
            g_emu_frames_rendered++;
        }

        uint64_t now = hal_time_us();
        if (now >= next_log_us) {
            next_log_us = now + 5000000ULL;
            const char *mstr = (g_ui.lower_mode == UI_LOWER_JOYSTICK) ? "JOY"
                             : (g_ui.lower_mode == UI_LOWER_LOAD)     ? "LOAD" : "KBD";
            const char *ustr = (hal_usb_get_mode() == HAL_USB_MODE_HOST) ? "HOST" : "PC";
            printf("[coco2go] touch_ic=%d fps=%u f_us=%lu frames=%lu mode=%s flash=%lu usb=%s kbd=%d bat=%umV rot=%u imu=%d,%d,%d\n",
                   (int)hal_touch_detected_ic(), (unsigned)g_ui.fps_display,
                   (unsigned long)last_frame_us,
                   (unsigned long)g_emu_frames_rendered, mstr,
                   (unsigned long)flash_fs_file_count(),
                   ustr, hal_usb_kbd_connected() ? 1 : 0,
                   (unsigned)hal_battery_voltage_mv(), (unsigned)g_cur_rot,
                   (int)g_last_ax, (int)g_last_ay, (int)g_last_az);
        }

        /* Turbo-load while virtual cassette motor is actively streaming a .CAS file */
        if (g_coco.cassette.motor_on && g_coco.cassette.playing) {
            next_frame_us = now;
        } else {
            next_frame_us += COCO_FRAME_US;
            if (now < next_frame_us) {
                hal_sleep_us(next_frame_us - now);
            } else if (now - next_frame_us > COCO_FRAME_US * 4ULL) {
                /* Resync pacing after OSD pause, turbo load, or slow SD access */
                next_frame_us = now;
            }
        }
    }
}
