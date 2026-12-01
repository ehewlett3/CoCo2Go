/*
 * CoCo2Go — 64 KB TRS-80 Color Computer (CoCo 1 / CoCo 2) Machine Core
 *
 * Wires XRoar's cycle-accurate MC6809E CPU to:
 *   - 64 KB static RAM + Color BASIC / Extended BASIC / Disk BASIC / Cart ROMs
 *   - MC6883 SAM (address mode, 64K TY, video base/mode, CPU rate)
 *   - Dual MC6821 PIAs (PIA0: keys/joy/HSYNC/VSYNC; PIA1: audio/VDG/cassette/cart)
 *   - Scanline MC6847 / MC6847T1 VDG renderer
 *   - FD-502 WD1793 floppy controller & .CAS cassette streamer
 *   - Virtual $FF70-$FF77 character-position touch peripheral & $FC00 TOUCH(n) ext
 */
#ifndef COCO2GO_COCO_MACHINE_H
#define COCO2GO_COCO_MACHINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "audio_coco.h"
#include "cassette.h"
#include "fdc_wd1793.h"
#include "key_matrix.h"
#include "touch_io.h"
#include "vdg_mc6847.h"

struct MC6809;

/* Compact accurate MC6821 PIA model */
typedef struct {
    uint8_t ddr_a, out_a, cr_a;
    uint8_t ddr_b, out_b, cr_b;
    bool    ca1, ca2;
    bool    cb1, cb2;
    bool    irqa1, irqa2;
    bool    irqb1, irqb2;
} coco_pia_t;

/* MC6883 SAM register state */
typedef struct {
    uint8_t  v_mode;    /* V0..V2 (0..7) */
    uint8_t  f_offset;  /* F0..F6 (0..127 -> vdg_base = f_offset * 512) */
    bool     page_1;    /* P1: 32K RAM page bit */
    uint8_t  cpu_rate;  /* R0..R1: 0=0.895MHz, 1=addr-dep, 2/3=1.79MHz */
    uint8_t  mem_size;  /* M0..M1 */
    bool     all_ram;   /* TY: 0=32K RAM+ROM, 1=64K all RAM */
} coco_sam_t;

typedef struct {
    struct MC6809 *cpu;

    /* 64 KB CoCo guest RAM */
    uint8_t  ram[65536];

    /* Dynamically loaded ROM banks (stored in SRAM so user drops ROMs on SD) */
    uint8_t  rom_basic[8192];     /* $A000-$BFFF Color BASIC */
    uint8_t  rom_extbas[8192];    /* $8000-$9FFF Extended Color BASIC */
    uint8_t  rom_disk[8192];      /* $C000-$DFFF Disk Extended Color BASIC */
    uint8_t  rom_cart[32768];     /* $C000-$FEFF Program Pak cartridge */
    bool     has_basic_rom;
    bool     has_extbas_rom;
    bool     has_disk_rom;
    bool     has_cart_rom;
    uint16_t cart_rom_size;
    bool     use_diag_rom;        /* true when running built-in 6809 diagnostic ROM */

    /* Custom TOUCH(n) BASIC extension ($FC00-$FDFF + COMVEC hook) */
    bool     touch_ext_enabled;
    bool     touch_ext_hooked;

    /* Instant Color BASIC cassette fast-load trap (CSRDON/BLKIN via ROM vectors) */
    bool     cas_fast_load;
    uint16_t cas_vec_csrdon;
    uint16_t cas_vec_blkin;

    /* Peripherals */
    coco_sam_t        sam;
    coco_pia_t        pia0;
    coco_pia_t        pia1;
    coco_vdg_t        vdg;
    coco_key_matrix_t keys;
    coco_touch_io_t   touch_io;
    coco_audio_t      audio;
    coco_fdc_t        fdc;
    coco_cassette_t   cassette;

    /* Frame/scanline pacing state */
    int32_t  cycles_remaining;
    uint32_t frame_count;
    uint16_t cur_scanline;
    uint32_t cas_pending_cyc;
    uint8_t  cpu_speed_mult; /* 1=Normal (honors POKE 65495/65497), 2=2x, 4=4x */
    bool     cas_bit;
    bool     paused;
} coco_machine_t;

/* Initialize machine (zero-malloc using static XRoar MC6809) */
void coco_init(coco_machine_t *m);

/* Load ROM images (pass NULL or 0 to clear a slot) */
void coco_load_basic_rom(coco_machine_t *m, const uint8_t *data, size_t len);
void coco_load_extbas_rom(coco_machine_t *m, const uint8_t *data, size_t len);
void coco_load_disk_rom(coco_machine_t *m, const uint8_t *data, size_t len);
void coco_load_cart_rom(coco_machine_t *m, const uint8_t *data, size_t len);
void coco_use_diag_rom(coco_machine_t *m, bool enable);

/* Reset (cold=true clears RAM & SAM; cold=false performs warm /RESET pulse) */
void coco_reset(coco_machine_t *m, bool cold);

/* Step exactly one NTSC frame (262 scanlines, 59.923 Hz) */
void coco_run_frame(coco_machine_t *m);

/* Attempt to hook TOUCH(n) into COMVEC / USR once Extended Color BASIC has booted */
bool coco_try_hook_touch_basic_ext(coco_machine_t *m);

/* Current SAM VDG base address in guest RAM */
static inline uint16_t coco_vdg_base(const coco_machine_t *m) {
    return (uint16_t)((uint16_t)m->sam.f_offset << 9);
}

#endif /* COCO2GO_COCO_MACHINE_H */
