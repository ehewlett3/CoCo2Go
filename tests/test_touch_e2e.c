#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "coco_machine.h"
#include "flash_fs.h"
#include "hal_display.h"
#include "hal_storage.h"
#include "keyboard.h"
#include "video_scaler.h"

static coco_machine_t g_m;
static coco_ui_input_t g_ui;

static void feed_tap(uint16_t x, uint16_t y, int hold_frames) {
    hal_touch_state_t ts = { .count = 1, .points = { { .id = 0, .x = x, .y = y, .pressure = 40 } } };
    for (int i = 0; i < hold_frames; i++) {
        ui_input_process_touch(&g_ui, &g_m, &ts);
        coco_run_frame(&g_m);
    }
    hal_touch_state_t up = { .count = 0 };
    for (int i = 0; i < 4; i++) {
        ui_input_process_touch(&g_ui, &g_m, &up);
        coco_run_frame(&g_m);
    }
}

int main(void) {
    hal_display_init();
    video_scaler_init();
    coco_init(&g_m);
    coco_use_diag_rom(&g_m, true);
    coco_reset(&g_m, true);
    ui_input_init(&g_ui);

    for (int f = 0; f < 5; f++) coco_run_frame(&g_m);

    /* 1. Hold 'C' continuously for 20 frames (with a 1-frame simulated touch drop in the middle)
     *    and verify it echoes EXACTLY ONCE (regression test for repeat-key race!) */
    hal_touch_state_t hold_c = { .count = 1, .points = { { .id = 0, .x = 84, .y = 275, .pressure = 40 } } };
    hal_touch_state_t drop_1 = { .count = 0 };
    for (int f = 0; f < 20; f++) {
        ui_input_process_touch(&g_ui, &g_m, (f == 10) ? &drop_1 : &hold_c);
        coco_run_frame(&g_m);
    }
    for (int f = 0; f < 5; f++) {
        ui_input_process_touch(&g_ui, &g_m, &drop_1);
        coco_run_frame(&g_m);
    }
    assert(touch_io_vdg_to_ascii(g_m.ram[0x0440]) == 'C');
    assert(touch_io_vdg_to_ascii(g_m.ram[0x0441]) == ' '); /* Must NOT repeat! */

    /* Tap 'O' (row 0 col 8 => x=204, y=215) on ABC keyboard */
    feed_tap(204, 215, 4); /* 'O' */

    /* Switch to 123/SYM layer via toolbar [123] (x=112, y=190), tap '"' (x=12, y=245) auto-shift macro */
    feed_tap(112, 190, 2);
    assert(g_ui.layer == UI_KBD_LAYER_SYM);
    feed_tap(12, 245, 2); /* '"' = SHIFT+2 auto-shift macro */
    /* Advance frames for macro sequencer to complete */
    hal_touch_state_t none = { .count = 0 };
    for (int f = 0; f < 12; f++) {
        ui_input_process_touch(&g_ui, &g_m, &none);
        coco_run_frame(&g_m);
    }

    assert(touch_io_vdg_to_ascii(g_m.ram[0x0440]) == 'C');
    assert(touch_io_vdg_to_ascii(g_m.ram[0x0441]) == 'O');
    assert(touch_io_vdg_to_ascii(g_m.ram[0x0442]) == '"');
    assert(touch_io_vdg_to_ascii(g_m.ram[0x0443]) == ' ');

    /* 1b. Verify Internal Flash Media Volume (C2GF) CRC32, ROM/CAS lookup & [LOAD] lower UI */
    static uint8_t fake_vol[1024];
    memset(fake_vol, 0xFF, sizeof(fake_vol));
    assert(!flash_fs_init(fake_vol, sizeof(fake_vol))); /* Empty flash rejected */

    /* Build a valid 2-file C2GF volume: 1 ROM + 1 CAS tape */
    const uint8_t sample_cas[] = {
        0x55, 0x3C, 0x00, 0x0F,
        'T', 'E', 'S', 'T', 'P', 'R', 'G', ' ',
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x58, 0x55
    };
    const uint8_t sample_rom[] = { 0x12, 0x34, 0x56, 0x78 };
    uint32_t off0 = sizeof(flash_fs_header_t) + 2u * sizeof(flash_fs_entry_t);
    uint32_t off1 = (off0 + sizeof(sample_rom) + 3u) & ~3u;
    uint32_t tot  = (off1 + sizeof(sample_cas) + 3u) & ~3u;
    memset(fake_vol, 0, tot);

    flash_fs_entry_t ents[2];
    memset(ents, 0, sizeof(ents));
    snprintf(ents[0].path, sizeof(ents[0].path), "/coco/roms/bas12.rom");
    ents[0].offset = off0;
    ents[0].size   = sizeof(sample_rom);
    snprintf(ents[1].path, sizeof(ents[1].path), "/coco/tapes/demo.cas");
    ents[1].offset = off1;
    ents[1].size   = sizeof(sample_cas);

    memcpy(fake_vol + sizeof(flash_fs_header_t), ents, sizeof(ents));
    memcpy(fake_vol + off0, sample_rom, sizeof(sample_rom));
    memcpy(fake_vol + off1, sample_cas, sizeof(sample_cas));

    flash_fs_header_t fhdr;
    memset(&fhdr, 0, sizeof(fhdr));
    fhdr.magic      = COCO_FLASH_FS_MAGIC;
    fhdr.version    = COCO_FLASH_FS_VERSION;
    fhdr.file_count = 2;
    fhdr.total_size = tot;
    snprintf(fhdr.label, sizeof(fhdr.label), "Unit Test Flash Media");
    memcpy(fake_vol, &fhdr, sizeof(fhdr));
    fhdr.crc32 = flash_fs_crc32(fake_vol + 20u, tot - 20u);
    memcpy(fake_vol, &fhdr, sizeof(fhdr));

    assert(flash_fs_init(fake_vol, sizeof(fake_vol)));
    uint8_t rbuf[4] = {0};
    assert(hal_storage_read_file("/coco/roms/BAS12.ROM", rbuf, 4) == 4);
    assert(rbuf[0] == 0x12 && rbuf[3] == 0x78);

    /* Tap toolbar [LOAD] (x=68, y=190) -> opens lower-panel media list with demo.cas */
    feed_tap(68, 190, 2);
    assert(g_ui.lower_mode == UI_LOWER_LOAD);
    assert(g_ui.media_count >= 1);
    ui_input_render_lower(&g_ui, true);
    /* Tap [OPEN TAPE] button (x=100, y=308) -> scans demo.cas & finds TESTPRG! */
    feed_tap(100, 308, 2);
    assert(g_ui.load_tape_view == true);
    assert(g_ui.cas_prog_count == 1);
    assert(strcmp(g_ui.cas_progs[0].name, "TESTPRG") == 0);
    ui_input_render_lower(&g_ui, true);
    /* Tap [KEY] (x=215, y=190) -> returns cleanly to Keyboard */
    feed_tap(215, 190, 2);
    assert(g_ui.lower_mode == UI_LOWER_KEYBOARD);
    flash_fs_unmount();

    /* Restore diag ROM state for remaining E2E checks */
    coco_use_diag_rom(&g_m, true);
    coco_reset(&g_m, true);
    for (int f = 0; f < 5; f++) coco_run_frame(&g_m);

    /* 2. Tap upper CoCo screen at cell (col=10, row=5) -> diag_rom plots '*' at $0400 + 5*32 + 10! */
    uint16_t cell_x = (uint16_t)(10u * 240u / 32u + 3u);
    uint16_t cell_y = (uint16_t)(5u * 180u / 16u + 5u);
    feed_tap(cell_x, cell_y, 3);
    assert(touch_io_vdg_to_ascii(g_m.ram[0x0400 + 5 * 32 + 10]) == '*');

    /* 3. Toggle to Joystick Mode via upper-right [JOY] button (x=200, y=190) */
    feed_tap(200, 190, 2);
    assert(g_ui.lower_mode == UI_LOWER_JOYSTICK);
    assert(g_m.touch_io.lower_joystick_active == true);

    /* 4. Multi-touch: left thumb steering far-right/up on touchpad (x=150, y=190) + right thumb FIRE (x=200, y=275) */
    hal_touch_state_t mt = {
        .count = 2,
        .points = {
            { .id = 0, .x = 150, .y = 190, .pressure = 50 },
            { .id = 1, .x = 200, .y = 275, .pressure = 50 }
        }
    };
    ui_input_process_touch(&g_ui, &g_m, &mt);
    assert(g_m.keys.joy_x[0] > 50);
    assert(g_m.keys.joy_y[0] < 10);
    assert(g_m.keys.joy_btn[0] == true);
    assert(g_ui.lower_mode == UI_LOWER_JOYSTICK);

    /* 5. Tap the 8px safety dead-zone gap (x=200, y=225) -> MUST NOT toggle back to keyboard! */
    feed_tap(200, 225, 2);
    assert(g_ui.lower_mode == UI_LOWER_JOYSTICK);

    /* 6. Lift fingers -> spring-return back to center (31, 31) and fire released */
    ui_input_process_touch(&g_ui, &g_m, &none);
    assert(g_m.keys.joy_x[0] == 31 && g_m.keys.joy_y[0] == 31);
    assert(g_m.keys.joy_btn[0] == false);

    /* 7. Render both modes & upper viewport into host FB cleanly */
    ui_input_render_lower(&g_ui, true);
    video_scaler_present(&g_m.vdg, true, 10, 5);

    /* 8. Tap upper-right [KEY] toggle button (x=200, y=200) -> switches back to Keyboard Mode! */
    feed_tap(200, 200, 2);
    assert(g_ui.lower_mode == UI_LOWER_KEYBOARD);
    ui_input_render_lower(&g_ui, true);

    printf("PASS: test_touch_e2e\n");
    return 0;
}
