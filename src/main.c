/*
 * CoCo2Go — Main Dual-Core Entry Point for Waveshare RP2350-Touch-LCD-2.8
 *
 * Core 0: Real-time 59.92 Hz TRS-80 Color Computer 1/2 (64K) emulation loop
 * Core 1: ST7789T3 DMA display streaming (240x180 top + 240x140 bottom),
 *         auto-probed CST328/CST3530 multi-touch UI, OSD menu & I2S audio DMA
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
#include "keyboard.h"
#include "osd_menu.h"
#include "video_scaler.h"

/* Target NTSC CoCo frame period: 1 / 59.9227 Hz = 16,688 us */
#define COCO_FRAME_US 16688ULL

static coco_machine_t  g_coco;
static coco_ui_input_t g_ui;
static coco_osd_t      g_osd;

static volatile uint32_t g_emu_frames_rendered = 0;
static volatile bool     g_core1_ready = false;

static void core1_ui_loop(void) {
    uint32_t last_presented = 0xFFFFFFFFu;
    uint32_t fps_frames = 0;
    uint64_t fps_t0 = hal_time_us();
    int16_t  audio_tmp[256];

    /* Initial full lower panel paint if OSD isn't covering screen */
    if (!osd_is_open(&g_osd)) {
        ui_input_render_lower(&g_ui, true);
    }
    g_core1_ready = true;

    for (;;) {
        /* 1. Keep PCM5101A I2S DMA fed continuously */
        size_t got = audio_coco_pop(&g_coco.audio, audio_tmp, 256);
        if (got > 0) {
            hal_audio_push_samples(audio_tmp, got);
        }
        hal_audio_service();

        /* 2. Poll capacitive multi-touch (CST328 V1 / CST3530 V2) */
        hal_touch_state_t ts;
        hal_touch_poll(&ts);

        /* 3. OSD Menu / Missing ROM Setup Screen */
        if (osd_is_open(&g_osd)) {
            osd_step(&g_osd, &g_coco, &g_ui, &ts);
            if (!osd_is_open(&g_osd)) {
                ui_input_render_lower(&g_ui, true);
                last_presented = 0xFFFFFFFFu;
            }
            hal_sleep_us(4000);
            continue;
        }

        /* 4. Route touch into upper CoCo viewport & lower keyboard/joystick panel */
        ui_input_process_touch(&g_ui, &g_coco, &ts);
        if (g_ui.menu_requested) {
            g_ui.menu_requested = false;
            osd_open(&g_osd, OSD_MAIN, &g_coco);
            continue;
        }

        /* 5. Present upper 240x180 CoCo viewport whenever a new frame is ready */
        uint32_t cur_frame = g_emu_frames_rendered;
        if (cur_frame != last_presented) {
            last_presented = cur_frame;
            bool reticle = g_ui.show_cell_reticle && g_coco.touch_io.down;
            video_scaler_present(&g_coco.vdg, reticle,
                                 g_coco.touch_io.col, g_coco.touch_io.row);
            fps_frames++;
        }

        /* 6. Redraw lower 240x140 keyboard or touchpad joystick only when dirty */
        ui_input_render_lower(&g_ui, false);

        /* Update FPS display once per second */
        uint64_t now = hal_time_us();
        if (now - fps_t0 >= 1000000ULL) {
            g_ui.fps_display = (fps_frames > 99u) ? 99u : (uint8_t)fps_frames;
            if (g_ui.lower_mode == UI_LOWER_KEYBOARD) {
                g_ui.toolbar_dirty = true;
            }
            fps_frames = 0;
            fps_t0 = now;
        }
    }
}

int main(void) {
    hal_system_init();
    hal_display_init();
    video_scaler_init();
    hal_touch_ic_t ic = hal_touch_init();
    hal_audio_init(HAL_AUDIO_SAMPLE_RATE);

    printf("\n=== CoCo2Go (TRS-80 Color Computer 1/2 64K for RP2350-Touch-LCD-2.8) ===\n");
    printf("[boot] Touch IC: %s\n",
           (ic == HAL_TOUCH_IC_CST3530) ? "CST3530 (V2)" :
           (ic == HAL_TOUCH_IC_CST328)  ? "CST328 (V1)"  : "NONE");

    coco_init(&g_coco);
    ui_input_init(&g_ui);
    osd_init(&g_osd);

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

    /* Launch Core 1 for Display DMA, Multi-Touch UI, OSD & I2S Audio */
    hal_launch_core1(core1_ui_loop);
    while (!g_core1_ready) {
        hal_sleep_ms(1);
    }

    /* Core 0: Paced 59.92 Hz MC6809 + SAM + PIA + MC6847 Emulation Loop */
    uint64_t next_frame_us = hal_time_us();
    uint64_t next_log_us   = next_frame_us + 2000000ULL;
    for (;;) {
        /* Optional USB CDC serial keyboard bridge (type from Mac/PC into CoCo!) */
        int ch = hal_serial_getchar_nonblock();
        if (ch >= 0 && !g_coco.paused) {
            key_matrix_enqueue_ascii(&g_coco.keys, (char)ch);
        }

        if (!g_coco.paused) {
            coco_run_frame(&g_coco);
            g_emu_frames_rendered++;
        }

        uint64_t now = hal_time_us();
        if (now >= next_log_us) {
            next_log_us = now + 5000000ULL;
            const char *mstr = (g_ui.lower_mode == UI_LOWER_JOYSTICK) ? "JOY"
                             : (g_ui.lower_mode == UI_LOWER_LOAD)     ? "LOAD" : "KBD";
            printf("[coco2go] touch_ic=%d fps=%u frames=%lu mode=%s paused=%d storage=%d flash=%lu\n",
                   (int)hal_touch_detected_ic(), (unsigned)g_ui.fps_display,
                   (unsigned long)g_emu_frames_rendered, mstr,
                   g_coco.paused ? 1 : 0, hal_storage_is_mounted() ? 1 : 0,
                   (unsigned long)flash_fs_file_count());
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
