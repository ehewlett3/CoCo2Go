#include "coco_machine.h"
#include "diag_rom.h"
#include "touch_basic_ext.h"
#include "mc6809.h"
#include <string.h>

extern struct MC6809 *coco_xroar_mc6809_init(void);

/* NTSC CoCo timing: 262 lines/frame, 57 cycles/line @ 0.894886 MHz (114 @ 1.79 MHz) */
#define COCO_LINES_PER_FRAME   262u
#define COCO_ACTIVE_LINES      192u
#define COCO_CYCLES_PER_LINE   57u

/* ================= MC6821 PIA Helpers ================= */

static void pia_reset(coco_pia_t *p) {
    memset(p, 0, sizeof(*p));
    p->ca1 = true;
    p->cb1 = true;
}

static bool pia_irq_a(const coco_pia_t *p) {
    bool a1 = p->irqa1 && ((p->cr_a & 0x01u) != 0);
    bool a2 = p->irqa2 && ((p->cr_a & 0x20u) == 0) && ((p->cr_a & 0x08u) != 0);
    return a1 || a2;
}

static bool pia_irq_b(const coco_pia_t *p) {
    bool b1 = p->irqb1 && ((p->cr_b & 0x01u) != 0);
    bool b2 = p->irqb2 && ((p->cr_b & 0x20u) == 0) && ((p->cr_b & 0x08u) != 0);
    return b1 || b2;
}

static void pia_set_ca1(coco_pia_t *p, bool level) {
    bool rising_edge = (p->cr_a & 0x02u) != 0;
    if (level != p->ca1) {
        if ((rising_edge && level) || (!rising_edge && !level)) {
            p->irqa1 = true;
        }
        p->ca1 = level;
    }
}

static void pia_set_cb1(coco_pia_t *p, bool level) {
    bool rising_edge = (p->cr_b & 0x02u) != 0;
    if (level != p->cb1) {
        if ((rising_edge && level) || (!rising_edge && !level)) {
            p->irqb1 = true;
        }
        p->cb1 = level;
    }
}

static bool pia_ca2_out(const coco_pia_t *p) {
    /* Bits 5..3 = 11x -> output follows bit 3 */
    if ((p->cr_a & 0x30u) == 0x30u) return (p->cr_a & 0x08u) != 0;
    return true;
}

static bool pia_cb2_out(const coco_pia_t *p) {
    if ((p->cr_b & 0x30u) == 0x30u) return (p->cr_b & 0x08u) != 0;
    return true;
}

static void coco_update_interrupts(coco_machine_t *m) {
    /* CoCo 1/2: PIA0 IRQA/IRQB -> CPU IRQ; PIA1 IRQA/IRQB + Touch FIRQ -> CPU FIRQ; FDC -> NMI */
    bool irq  = pia_irq_a(&m->pia0) || pia_irq_b(&m->pia0);
    bool firq = pia_irq_a(&m->pia1) || pia_irq_b(&m->pia1) || m->touch_io.firq_pending;
    bool nmi  = fdc_nmi_active(&m->fdc);

    MC6809_IRQ_SET(m->cpu, irq);
    MC6809_FIRQ_SET(m->cpu, firq);
    MC6809_NMI_SET(m->cpu, nmi);
    MC6809_HALT_SET(m->cpu, fdc_cpu_halt(&m->fdc));
}

static void coco_sync_audio_mux(coco_machine_t *m) {
    uint8_t sel_a = pia_ca2_out(&m->pia0) ? 1u : 0u;
    uint8_t sel_b = pia_cb2_out(&m->pia0) ? 2u : 0u;
    m->audio.mux_select   = (uint8_t)(sel_a | sel_b);
    m->audio.sound_enable = pia_cb2_out(&m->pia1);
    m->audio.dac_6bit     = (uint8_t)((m->pia1.out_a >> 2) & 0x3Fu);
    m->audio.single_bit   = (m->pia1.out_b & 0x02u) != 0;
    coco_cas_set_motor(&m->cassette, pia_ca2_out(&m->pia1));
}

/* Evaluate CoCo joystick analog comparator (PIA0 PA7) against 6-bit DAC */
static bool coco_joy_comparator(const coco_machine_t *m) {
    /* MUX: CA2 = X(0)/Y(1), CB2 = Right(0)/Left(1) */
    uint8_t axis = pia_ca2_out(&m->pia0) ? 1u : 0u;
    uint8_t port = pia_cb2_out(&m->pia0) ? 1u : 0u;
    uint8_t joy_val = (axis == 0u) ? m->keys.joy_x[port] : m->keys.joy_y[port];
    uint8_t dac_val = (uint8_t)((m->pia1.out_a >> 2) & 0x3Fu);
    return joy_val >= dac_val;
}

static uint8_t coco_pia0_read(coco_machine_t *m, uint16_t addr) {
    coco_pia_t *p = &m->pia0;
    switch (addr & 0x03u) {
        case 0: /* $FF00 Data A / DDRA */
            if (!(p->cr_a & 0x04u)) return p->ddr_a;
            p->irqa1 = false;
            p->irqa2 = false;
            coco_update_interrupts(m);
            {
                uint8_t col_strobe = (uint8_t)(p->out_b | ~p->ddr_b);
                uint8_t in_a = key_matrix_scan_rows(&m->keys, col_strobe);
                if (coco_joy_comparator(m)) {
                    in_a |= 0x80u;
                }
                return (uint8_t)((in_a & ~p->ddr_a) | (p->out_a & p->ddr_a));
            }
        case 1: /* $FF01 Control A */
            return (uint8_t)((p->cr_a & 0x3Fu) | (p->irqa1 ? 0x80u : 0u) | (p->irqa2 ? 0x40u : 0u));
        case 2: /* $FF02 Data B / DDRB */
            if (!(p->cr_b & 0x04u)) return p->ddr_b;
            p->irqb1 = false;
            p->irqb2 = false;
            coco_update_interrupts(m);
            return (uint8_t)((0xFFu & ~p->ddr_b) | (p->out_b & p->ddr_b));
        case 3: /* $FF03 Control B */
            return (uint8_t)((p->cr_b & 0x3Fu) | (p->irqb1 ? 0x80u : 0u) | (p->irqb2 ? 0x40u : 0u));
        default:
            return 0xFFu;
    }
}

static void coco_pia0_write(coco_machine_t *m, uint16_t addr, uint8_t val) {
    coco_pia_t *p = &m->pia0;
    switch (addr & 0x03u) {
        case 0:
            if (p->cr_a & 0x04u) p->out_a = val;
            else p->ddr_a = val;
            break;
        case 1:
            p->cr_a = (uint8_t)(val & 0x3Fu);
            coco_sync_audio_mux(m);
            coco_update_interrupts(m);
            break;
        case 2:
            if (p->cr_b & 0x04u) p->out_b = val;
            else p->ddr_b = val;
            break;
        case 3:
            p->cr_b = (uint8_t)(val & 0x3Fu);
            coco_sync_audio_mux(m);
            coco_update_interrupts(m);
            break;
    }
}

static uint8_t coco_pia1_read(coco_machine_t *m, uint16_t addr) {
    coco_pia_t *p = &m->pia1;
    switch (addr & 0x03u) {
        case 0: /* $FF20 Data A / DDRA (bit 0 = cassette in, bits 2..7 = 6-bit DAC) */
            if (!(p->cr_a & 0x04u)) return p->ddr_a;
            p->irqa1 = false;
            p->irqa2 = false;
            coco_update_interrupts(m);
            if (m->cas_pending_cyc > 0u) {
                m->cas_bit = coco_cas_step(&m->cassette, m->cas_pending_cyc);
                m->cas_pending_cyc = 0u;
            }
            {
                uint8_t in_a = (uint8_t)(0xFEu | (m->cas_bit ? 1u : 0u));
                return (uint8_t)((in_a & ~p->ddr_a) | (p->out_a & p->ddr_a));
            }
        case 1:
            return (uint8_t)((p->cr_a & 0x3Fu) | (p->irqa1 ? 0x80u : 0u) | (p->irqa2 ? 0x40u : 0u));
        case 2: /* $FF22 Data B / DDRB (bit 2 = RAM size jumper: 1=16K/64K, bits 3..7 = VDG) */
            if (!(p->cr_b & 0x04u)) return p->ddr_b;
            p->irqb1 = false;
            p->irqb2 = false;
            coco_update_interrupts(m);
            {
                uint8_t in_b = 0xFFu;
                return (uint8_t)((in_b & ~p->ddr_b) | (p->out_b & p->ddr_b));
            }
        case 3:
            return (uint8_t)((p->cr_b & 0x3Fu) | (p->irqb1 ? 0x80u : 0u) | (p->irqb2 ? 0x40u : 0u));
        default:
            return 0xFFu;
    }
}

static void coco_pia1_write(coco_machine_t *m, uint16_t addr, uint8_t val) {
    coco_pia_t *p = &m->pia1;
    switch (addr & 0x03u) {
        case 0:
            if (p->cr_a & 0x04u) {
                p->out_a = val;
                coco_sync_audio_mux(m);
            } else {
                p->ddr_a = val;
            }
            break;
        case 1:
            p->cr_a = (uint8_t)(val & 0x3Fu);
            coco_sync_audio_mux(m);
            coco_update_interrupts(m);
            break;
        case 2:
            if (p->cr_b & 0x04u) {
                p->out_b = val;
                coco_sync_audio_mux(m);
            } else {
                p->ddr_b = val;
            }
            break;
        case 3:
            p->cr_b = (uint8_t)(val & 0x3Fu);
            coco_sync_audio_mux(m);
            coco_update_interrupts(m);
            break;
    }
}

/* ================= MC6883 SAM Register Writes ($FFC0-$FFDF) ================= */

static void coco_sam_write(coco_machine_t *m, uint16_t addr) {
    uint8_t reg = (uint8_t)((addr - 0xFFC0u) >> 1);
    bool    set = (addr & 1u) != 0;

    if (reg <= 2u) {
        /* V0..V2 ($FFC0-$FFC5) */
        uint8_t bit = (uint8_t)(1u << reg);
        if (set) m->sam.v_mode |= bit;
        else     m->sam.v_mode &= (uint8_t)~bit;
    } else if (reg <= 9u) {
        /* F0..F6 ($FFC6-$FFD3) */
        uint8_t bit = (uint8_t)(1u << (reg - 3u));
        if (set) m->sam.f_offset |= bit;
        else     m->sam.f_offset &= (uint8_t)~bit;
    } else if (reg == 10u) {
        /* P1 ($FFD4-$FFD5) */
        m->sam.page_1 = set;
    } else if (reg <= 12u) {
        /* R0..R1 ($FFD6-$FFD9) */
        uint8_t bit = (uint8_t)(1u << (reg - 11u));
        if (set) m->sam.cpu_rate |= bit;
        else     m->sam.cpu_rate &= (uint8_t)~bit;
    } else if (reg <= 14u) {
        /* M0..M1 ($FFDA-$FFDD) */
        uint8_t bit = (uint8_t)(1u << (reg - 13u));
        if (set) m->sam.mem_size |= bit;
        else     m->sam.mem_size &= (uint8_t)~bit;
    } else if (reg == 15u) {
        /* TY ($FFDE-$FFDF): 0 = 32K RAM + ROM, 1 = 64K All RAM */
        m->sam.all_ram = set;
    }
}

/* ================= CPU Memory Bus Read/Write ================= */

static uint8_t coco_mem_read(coco_machine_t *m, uint16_t addr) {
    /* Hardware vectors $FFF0-$FFFF: always mapped from ROM (Color BASIC or Diag ROM) */
    if (addr >= 0xFFF0u) {
        if (m->use_diag_rom) {
            return diag_rom_vectors[addr - 0xFFF0u];
        }
        if (m->has_basic_rom) {
            /* Standard CoCo maps $BFF0-$BFFF to $FFF0-$FFFF */
            return m->rom_basic[0x1FF0u + (addr - 0xFFF0u)];
        }
        return diag_rom_vectors[addr - 0xFFF0u];
    }

    /* I/O Space $FF00-$FFEF */
    if (addr >= 0xFF00u) {
        if (addr <= 0xFF1Fu) return coco_pia0_read(m, addr);
        if (addr <= 0xFF3Fu) return coco_pia1_read(m, addr);
        if (addr <= 0xFF5Fu) return fdc_read(&m->fdc, addr);
        if (addr >= TOUCH_IO_BASE && addr <= TOUCH_IO_END) {
            return touch_io_read(&m->touch_io, addr, m->ram, coco_vdg_base(m));
        }
        return 0xFFu;
    }

    /* Lower 32 KB RAM ($0000-$7FFF) */
    if (addr < 0x8000u) {
        if (m->sam.page_1 && !m->sam.all_ram) {
            return m->ram[addr + 0x8000u];
        }
        return m->ram[addr];
    }

    /* Upper 32 KB ($8000-$FEFF): All-RAM mode when SAM TY=1 */
    if (m->sam.all_ram) {
        return m->ram[addr];
    }

    /* Built-in 6809 diagnostic ROM ($E000-$FEFF) */
    if (m->use_diag_rom) {
        if (addr >= DIAG_ROM_BASE && addr < DIAG_ROM_BASE + DIAG_ROM_CODE_LEN) {
            return diag_rom_code[addr - DIAG_ROM_BASE];
        }
        return 0xFFu;
    }

    /* Extended Color BASIC ($8000-$9FFF) */
    if (addr < 0xA000u) {
        return m->has_extbas_rom ? m->rom_extbas[addr - 0x8000u] : 0xFFu;
    }

    /* Color BASIC ($A000-$BFFF) */
    if (addr < 0xC000u) {
        return m->has_basic_rom ? m->rom_basic[addr - 0xA000u] : 0xFFu;
    }

    /* Cartridge / Disk ROM space ($C000-$FEFF) */
    if (m->has_cart_rom) {
        uint16_t off = (uint16_t)(addr - 0xC000u);
        if (off < m->cart_rom_size) {
            return m->rom_cart[off];
        }
        /* Mirror 8K/16K cart across $C000-$FEFF if smaller */
        if (m->cart_rom_size > 0) {
            return m->rom_cart[off % m->cart_rom_size];
        }
    }

    /* Disk Extended Color BASIC ($C000-$DFFF) */
    if (addr < 0xE000u && m->has_disk_rom) {
        return m->rom_disk[addr - 0xC000u];
    }

    /* Open-source TOUCH(n) BASIC extension window ($FC00-$FDFF) when no cart occupies it */
    if (m->touch_ext_enabled && addr >= TOUCH_EXT_BASE && addr < TOUCH_EXT_BASE + TOUCH_EXT_LEN) {
        return touch_basic_ext_rom[addr - TOUCH_EXT_BASE];
    }

    return 0xFFu;
}

static void coco_mem_write(coco_machine_t *m, uint16_t addr, uint8_t val) {
    /* I/O Space $FF00-$FFFF */
    if (addr >= 0xFF00u) {
        if (addr <= 0xFF1Fu) { coco_pia0_write(m, addr, val); return; }
        if (addr <= 0xFF3Fu) { coco_pia1_write(m, addr, val); return; }
        if (addr <= 0xFF5Fu) { fdc_write(&m->fdc, addr, val); coco_update_interrupts(m); return; }
        if (addr >= TOUCH_IO_BASE && addr <= TOUCH_IO_END) {
            touch_io_write(&m->touch_io, addr, val);
            coco_update_interrupts(m);
            return;
        }
        if (addr >= 0xFFC0u && addr <= 0xFFDFu) {
            coco_sam_write(m, addr);
            return;
        }
        return;
    }

    if (addr < 0x8000u) {
        if (m->sam.page_1 && !m->sam.all_ram) {
            m->ram[addr + 0x8000u] = val;
        } else {
            m->ram[addr] = val;
        }
        return;
    }

    if (m->sam.all_ram) {
        m->ram[addr] = val;
    }
}

/* XRoar MC6809 per-bus-cycle callback */
static void coco_cpu_mem_cycle(void *sptr, bool is_read, uint16_t addr) {
    coco_machine_t *m = (coco_machine_t *)sptr;
    if (m->cassette.motor_on && m->cassette.playing) {
        m->cas_pending_cyc++;
    }
    if (is_read) {
        m->cpu->D = coco_mem_read(m, addr);
    } else {
        coco_mem_write(m, addr, m->cpu->D);
    }

    /* Authentic MC6883 SAM address-dependent clock (POKE 65495,0: cpu_rate == 1):
     * ROM & I/O ($8000-$FFFF when TY=0) run at 1.79 MHz (cost 1); RAM runs at 0.895 MHz (cost 2). */
    int32_t cost = 1;
    if (m->cpu_speed_mult <= 1u && m->sam.cpu_rate == 1u) {
        bool fast_addr = (addr >= 0x8000u) && (!m->sam.all_ram || addr >= 0xFF00u);
        cost = fast_addr ? 1 : 2;
    }
    m->cycles_remaining -= cost;
    if (m->cycles_remaining <= 0) {
        m->cpu->running = false;
    }
}

/* ================= Instant Color BASIC Cassette Fast-Load (CSRDON / BLKIN) ================= */

static uint16_t coco_cpu_pop16(coco_machine_t *m) {
    uint8_t hi = coco_mem_read(m, m->cpu->reg_s++);
    uint8_t lo = coco_mem_read(m, m->cpu->reg_s++);
    return (uint16_t)(((uint16_t)hi << 8) | lo);
}

static void coco_instruction_hook(void *sptr, uint32_t pc) {
    coco_machine_t *m = (coco_machine_t *)sptr;
    if (!m->cas_fast_load || !m->cassette.playing || m->use_diag_rom ||
        !m->has_basic_rom || m->sam.all_ram) {
        return;
    }

    if (pc == m->cas_vec_csrdon) {
        /* Color BASIC CSRDON ($A77C): mask IRQ/FIRQ, turn cassette motor ON, skip spin-up/leader */
        m->cpu->reg_cc |= 0x50u;
        m->pia1.cr_a |= 0x08u;
        coco_sync_audio_mux(m);
        m->ram[0x84] = 0x00u; /* polarity */
        m->cpu->reg_pc = coco_cpu_pop16(m);
        return;
    }

    if (pc == m->cas_vec_blkin) {
        /* Color BASIC BLKIN ($A70B): read one $3C block directly from .CAS into RAM[CBUFAD] */
        m->cpu->reg_cc |= 0x50u;
        if (m->ram[0x68] == 0xFFu) {
            m->ram[0x0400] ^= 0x40u; /* Authentic flashing top-left S/F activity indicator */
        }

        uint8_t b = 0;
        bool synced = false;
        while (coco_cas_read_raw_byte(&m->cassette, &b)) {
            if (b == 0x3Cu) {
                synced = true;
                break;
            }
        }

        uint8_t status = 1u; /* Default: ?IO ERROR if EOF before sync */
        uint16_t dst = (uint16_t)(((uint16_t)m->ram[0x7E] << 8) | m->ram[0x7F]);

        if (synced) {
            uint8_t blk_type = 0, blk_len = 0, file_csum = 0;
            if (coco_cas_read_raw_byte(&m->cassette, &blk_type) &&
                coco_cas_read_raw_byte(&m->cassette, &blk_len)) {
                m->ram[0x7C] = blk_type;
                m->ram[0x7D] = blk_len;
                uint8_t csum = (uint8_t)(blk_type + blk_len);
                status = 0u;
                for (uint16_t i = 0; i < blk_len; i++) {
                    if (!coco_cas_read_raw_byte(&m->cassette, &b)) {
                        status = 1u;
                        break;
                    }
                    coco_mem_write(m, dst, b);
                    if (coco_mem_read(m, dst) != b) {
                        status = 2u; /* Memory/ROM write error */
                    }
                    dst++;
                    csum = (uint8_t)(csum + b);
                }
                if (status == 0u) {
                    if (!coco_cas_read_raw_byte(&m->cassette, &file_csum) || file_csum != csum) {
                        status = 1u;
                    }
                }
                m->ram[0x80] = csum;
            }
        }

        m->ram[0x81] = status;
        m->cpu->reg_x = dst;
        m->cpu->reg_d = (uint16_t)((m->cpu->reg_d & 0x00FFu) | ((uint16_t)status << 8));
        if (status == 0u) {
            m->cpu->reg_cc |= 0x04u;  /* Set Z */
        } else {
            m->cpu->reg_cc &= (uint8_t)~0x04u; /* Clear Z */
        }
        m->cpu->reg_pc = coco_cpu_pop16(m);
    }
}

/* ================= Custom TOUCH(n) COMVEC Hook (Tier 3) ================= */

bool coco_try_hook_touch_basic_ext(coco_machine_t *m) {
    if (!m->touch_ext_enabled || m->touch_ext_hooked || m->use_diag_rom || m->has_cart_rom) {
        return false;
    }
    if (!m->has_basic_rom) {
        return false;
    }

    /* Wait until Color BASIC has initialized COMVEC at $0120 (Byte 0 = command count > 0) */
    if (m->ram[0x0120] == 0) {
        return false;
    }

    /* Plain Color BASIC (no ECB): wire USR vector ($0113-$0114) to TOUCH_EVAL */
    if (!m->has_extbas_rom) {
        m->ram[0x0113] = (uint8_t)(TOUCH_EXT_EVAL_ADDR >> 8);
        m->ram[0x0114] = (uint8_t)(TOUCH_EXT_EVAL_ADDR & 0xFFu);
        m->touch_ext_hooked = true;
        return true;
    }

    /* Extended Color BASIC: wait until ECB table ($012A) is populated */
    if (m->ram[0x012A] == 0) {
        return false;
    }

    if (m->has_disk_rom) {
        /* Wait until Disk BASIC finishes its full init: populates slot 3 ($0134),
         * initializes slot 4 ($0141=$B277), and initializes relocated USR0..9 ($095F..$0972).
         * That leaves $013E..$0151 free for COMVEC slot 4 + zero-terminated sentinel slot 5. */
        if (m->ram[0x0134] == 0 || m->ram[0x0141] != 0xB2u || m->ram[0x0142] != 0x77u ||
            m->ram[0x0971] != 0xB4u || m->ram[0x0972] != 0x4Au) {
            return false;
        }
        /* Slot 4 ($013E..$0147): 0 primary cmds, 2 secondary functions TAP(n), TCH(n) */
        m->ram[0x013E] = 0u;
        m->ram[0x013F] = (uint8_t)(TOUCH_EXT_CMD_WORDS >> 8);
        m->ram[0x0140] = (uint8_t)(TOUCH_EXT_CMD_WORDS & 0xFFu);
        m->ram[0x0141] = 0xB2u; /* $B277 = Color BASIC ?SN ERROR for unknown cmd */
        m->ram[0x0142] = 0x77u;
        m->ram[0x0143] = 2u;    /* 2 new secondary functions: TAP, TCH */
        m->ram[0x0144] = (uint8_t)(TOUCH_EXT_FUNC_WORDS >> 8);
        m->ram[0x0145] = (uint8_t)(TOUCH_EXT_FUNC_WORDS & 0xFFu);
        m->ram[0x0146] = (uint8_t)(TOUCH_EXT_DISPATCH_ADDR >> 8);
        m->ram[0x0147] = (uint8_t)(TOUCH_EXT_DISPATCH_ADDR & 0xFFu);

        /* Slot 5 ($0148..$0151): explicit zero-count terminator for CRUNCH & LIST */
        m->ram[0x0148] = 0u;
        m->ram[0x0149] = 0u;
        m->ram[0x014A] = 0u;
        m->ram[0x014B] = 0xB2u;
        m->ram[0x014C] = 0x77u;
        m->ram[0x014D] = 0u;
        m->ram[0x014E] = 0u;
        m->ram[0x014F] = 0u;
        m->ram[0x0150] = 0xB2u;
        m->ram[0x0151] = 0x77u;

        /* Also wire Disk BASIC's relocated USR9 ($0971-$0972) as universal backup */
        m->ram[0x0971] = (uint8_t)(TOUCH_EXT_EVAL_ADDR >> 8);
        m->ram[0x0972] = (uint8_t)(TOUCH_EXT_EVAL_ADDR & 0xFFu);
    } else {
        /* ECB without Disk BASIC: $013E..$0151 holds ECB's USR0..USR9 table, so wire USR9
         * cleanly without disturbing USR0..USR8 or KEYBUF ($0152). */
        m->ram[0x0150] = (uint8_t)(TOUCH_EXT_EVAL_ADDR >> 8);
        m->ram[0x0151] = (uint8_t)(TOUCH_EXT_EVAL_ADDR & 0xFFu);
    }

    m->touch_ext_hooked = true;
    return true;
}

/* ================= Public Lifecycle ================= */

void coco_init(coco_machine_t *m) {
    memset(m, 0, sizeof(*m));
    m->cpu = coco_xroar_mc6809_init();
    m->cpu->mem_cycle = DELEGATE_AS2(void, bool, uint16, coco_cpu_mem_cycle, m);

    vdg_init(&m->vdg);
    key_matrix_init(&m->keys);
    touch_io_init(&m->touch_io);
    audio_coco_init(&m->audio);
    fdc_init(&m->fdc);
    coco_cas_init(&m->cassette);

    m->use_diag_rom = true;
    m->touch_ext_enabled = true;
    m->cas_fast_load = true;
    m->cpu_speed_mult = 1u;
    coco_reset(m, true);
}

void coco_load_basic_rom(coco_machine_t *m, const uint8_t *data, size_t len) {
    if (data && len >= 8192u) {
        memcpy(m->rom_basic, data, 8192u);
        m->has_basic_rom = true;
        m->use_diag_rom = false;
    } else {
        m->has_basic_rom = false;
    }
}

void coco_load_extbas_rom(coco_machine_t *m, const uint8_t *data, size_t len) {
    if (data && len >= 8192u) {
        memcpy(m->rom_extbas, data, 8192u);
        m->has_extbas_rom = true;
    } else {
        m->has_extbas_rom = false;
    }
}

void coco_load_disk_rom(coco_machine_t *m, const uint8_t *data, size_t len) {
    if (data && len >= 8192u) {
        memcpy(m->rom_disk, data, 8192u);
        m->has_disk_rom = true;
    } else {
        m->has_disk_rom = false;
    }
}

void coco_load_cart_rom(coco_machine_t *m, const uint8_t *data, size_t len) {
    if (data && len > 0 && len <= sizeof(m->rom_cart)) {
        memcpy(m->rom_cart, data, len);
        m->cart_rom_size = (uint16_t)len;
        m->has_cart_rom = true;
        m->use_diag_rom = false;
    } else {
        m->has_cart_rom = false;
        m->cart_rom_size = 0;
    }
}

void coco_use_diag_rom(coco_machine_t *m, bool enable) {
    m->use_diag_rom = enable;
}

void coco_reset(coco_machine_t *m, bool cold) {
    if (cold) {
        memset(m->ram, 0, sizeof(m->ram));
    }
    memset(&m->sam, 0, sizeof(m->sam));
    m->sam.f_offset = 2u; /* Default VDG text screen at $0400 (2 * 512) */
    pia_reset(&m->pia0);
    pia_reset(&m->pia1);
    m->touch_ext_hooked = false;
    m->frame_count = 0;
    m->cur_scanline = 0;
    m->cas_pending_cyc = 0;
    if (m->has_basic_rom) {
        /* Read official Tandy Color BASIC ROM vectors ($A004=CSRDON, $A006=BLKIN) */
        m->cas_vec_csrdon = (uint16_t)(((uint16_t)m->rom_basic[4] << 8) | m->rom_basic[5]);
        m->cas_vec_blkin  = (uint16_t)(((uint16_t)m->rom_basic[6] << 8) | m->rom_basic[7]);
    } else {
        m->cas_vec_csrdon = 0;
        m->cas_vec_blkin  = 0;
    }
    m->cpu->instruction_hook.func = NULL;
    m->cpu->reset(m->cpu);
    coco_sync_audio_mux(m);
    coco_update_interrupts(m);
}

static void coco_run_cycles(coco_machine_t *m, uint32_t cycles) {
    m->cycles_remaining += (int32_t)cycles;
    if (m->cycles_remaining > 0) {
        m->cpu->running = true;
        m->cpu->run(m->cpu);
    }
    if (m->cas_pending_cyc > 0u) {
        m->cas_bit = coco_cas_step(&m->cassette, m->cas_pending_cyc);
        m->cas_pending_cyc = 0u;
    }
}

void coco_run_frame(coco_machine_t *m) {
    if (m->paused) return;

    /* Advance keyboard auto-shift macro sequencer once per frame */
    key_matrix_tick_frame(&m->keys);

    /* Auto-hook TOUCH(n) into COMVEC after BASIC cold-start completes (~30 frames) */
    if (!m->touch_ext_hooked && m->touch_ext_enabled && m->frame_count >= 25u) {
        coco_try_hook_touch_basic_ext(m);
    }

    /* Attach instant BLKIN/CSRDON instruction hook ONLY when a tape is playing & fast-load is ON */
    if (m->cas_fast_load && m->cassette.playing && !m->use_diag_rom &&
        m->has_basic_rom && m->cas_vec_blkin >= 0xA000u) {
        m->cpu->instruction_hook = DELEGATE_AS1(void, uint32, coco_instruction_hook, m);
    } else {
        m->cpu->instruction_hook.func = NULL;
    }

    /* CPU clock rate per scanline:
     *   - Menu override 4x -> 228 cyc/line (3.58 MHz)
     *   - Menu override 2x or SAM POKE 65497,0 (R1=1) -> 114 cyc/line (1.79 MHz)
     *   - SAM POKE 65495,0 (R0=1, address-dependent)  -> 114 slots/line (ROM=1, RAM=2)
     *   - Standard CoCo 1/2                           ->  57 cyc/line (0.895 MHz) */
    uint32_t cyc_line;
    if (m->cpu_speed_mult >= 4u) {
        cyc_line = COCO_CYCLES_PER_LINE * 4u;
    } else if (m->cpu_speed_mult >= 2u || m->sam.cpu_rate >= 1u) {
        cyc_line = COCO_CYCLES_PER_LINE * 2u;
    } else {
        cyc_line = COCO_CYCLES_PER_LINE;
    }
    uint32_t cyc_half = cyc_line >> 1;

    for (uint16_t line = 0; line < COCO_LINES_PER_FRAME; line++) {
        m->cur_scanline = line;

        /* First half of scanline + audio sample #1 (31,440 Hz = 2 samples/line) */
        coco_run_cycles(m, cyc_half);
        audio_coco_sample_tick(&m->audio);

        /* Render active VDG scanlines 0..191 on the fly (captures raster effects!) */
        if (line < COCO_ACTIVE_LINES) {
            vdg_render_scanline(&m->vdg, line, m->ram,
                                coco_vdg_base(m), m->sam.v_mode, m->pia1.out_b);
        }

        /* Second half of scanline + audio sample #2 */
        coco_run_cycles(m, cyc_line - cyc_half);
        audio_coco_sample_tick(&m->audio);

        /* HSYNC pulse on PIA0 CA1 at end of every scanline */
        pia_set_ca1(&m->pia0, false);
        pia_set_ca1(&m->pia0, true);

        /* Cartridge auto-start FIRQ pulse on PIA1 CB1 (Cartridge Q clock) */
        if (m->has_cart_rom && (line == 0u || line == 131u)) {
            pia_set_cb1(&m->pia1, false);
            pia_set_cb1(&m->pia1, true);
        }

        /* VSYNC (Field Sync /FS) falling edge on PIA0 CB1 at end of active picture */
        if (line == COCO_ACTIVE_LINES) {
            pia_set_cb1(&m->pia0, false);
        } else if (line == COCO_ACTIVE_LINES + 3u) {
            pia_set_cb1(&m->pia0, true);
        }

        coco_update_interrupts(m);
    }

    m->frame_count++;
}
