#include "cassette.h"
#include <string.h>

/* CoCo 0.894886 MHz cycles per half-period: 1200 Hz -> 373 cyc, 2400 Hz -> 186 cyc */
#define CAS_HALF_CYC_0      373u
#define CAS_HALF_CYC_1      186u
/* Authentic CCR-81 cassette deck motor spin-up delay (~0.50 s = 450,000 cycles)
 * prevents tape bytes from passing during Color BASIC's 0.58s $A7D2 motor-on wait */
#define CAS_MOTOR_SPINUP    450000u

void coco_cas_init(coco_cassette_t *cas) {
    memset(cas, 0, sizeof(*cas));
}

static bool cas_fetch_next_byte(coco_cassette_t *cas) {
    if (!cas->file) {
        cas->playing = false;
        return false;
    }
    if (cas->file_pos >= cas->file_size) {
        if (cas->trailer_bytes > 0u) {
            cas->trailer_bytes--;
            cas->cur_byte = 0x55u;
            cas->bit_idx = 0;
            return true;
        }
        cas->playing = false;
        return false;
    }
    if (cas->file_pos < cas->buf_base || cas->file_pos >= cas->buf_base + cas->buf_len) {
        int32_t got = hal_storage_read_at(cas->file, cas->file_pos, cas->buf, sizeof(cas->buf));
        if (got <= 0) {
            cas->playing = false;
            return false;
        }
        cas->buf_base = cas->file_pos;
        cas->buf_len  = (uint16_t)got;
    }
    cas->cur_byte = cas->buf[cas->file_pos - cas->buf_base];
    cas->file_pos++;
    cas->bit_idx = 0;
    return true;
}

bool coco_cas_read_raw_byte(coco_cassette_t *cas, uint8_t *out_byte) {
    if (!cas->file || cas->file_pos >= cas->file_size) {
        cas->playing = false;
        return false;
    }
    if (cas->file_pos < cas->buf_base || cas->file_pos >= cas->buf_base + cas->buf_len) {
        int32_t got = hal_storage_read_at(cas->file, cas->file_pos, cas->buf, sizeof(cas->buf));
        if (got <= 0) {
            cas->playing = false;
            return false;
        }
        cas->buf_base = cas->file_pos;
        cas->buf_len  = (uint16_t)got;
    }
    *out_byte = cas->buf[cas->file_pos - cas->buf_base];
    cas->file_pos++;
    return true;
}

bool coco_cas_insert(coco_cassette_t *cas, const char *path) {
    coco_cas_eject(cas);
    cas->file = hal_storage_open(path, false);
    if (!cas->file) return false;
    cas->file_size = hal_storage_size(cas->file);
    cas->file_pos  = 0;
    cas->buf_len   = 0;
    cas->trailer_bytes = 8u;
    cas->playing   = (cas->file_size > 0);
    cas->bit_idx   = 8u; /* Lazy fetch byte 0 on first FSK step so file_pos stays 0 for fast-load */
    cas->half_wave_cyc = CAS_HALF_CYC_0;
    cas->cyc_accum = 0;
    cas->phase_hi  = false;
    return cas->playing;
}

void coco_cas_eject(coco_cassette_t *cas) {
    if (cas->file) {
        hal_storage_close(cas->file);
        cas->file = NULL;
    }
    cas->file_size = 0;
    cas->file_pos  = 0;
    cas->buf_len   = 0;
    cas->playing   = false;
    cas->phase_hi  = false;
}

void coco_cas_set_motor(coco_cassette_t *cas, bool on) {
    if (on && !cas->motor_on) {
        cas->motor_spinup_cyc = CAS_MOTOR_SPINUP;
    }
    cas->motor_on = on;
}

void coco_cas_rewind(coco_cassette_t *cas) {
    if (!cas->file) return;
    cas->file_pos = 0;
    cas->buf_len  = 0;
    cas->trailer_bytes = 8u;
    cas->playing  = (cas->file_size > 0);
    cas->bit_idx  = 8u;
    cas->half_wave_cyc = CAS_HALF_CYC_0;
    cas->cyc_accum = 0;
    cas->phase_hi  = false;
}

bool coco_cas_step(coco_cassette_t *cas, uint32_t cpu_cycles) {
    if (!cas->motor_on || !cas->playing) {
        return false;
    }
    if (cas->motor_spinup_cyc > 0u) {
        if (cpu_cycles <= cas->motor_spinup_cyc) {
            cas->motor_spinup_cyc -= cpu_cycles;
            return false;
        }
        cpu_cycles -= cas->motor_spinup_cyc;
        cas->motor_spinup_cyc = 0u;
    }
    if (cas->bit_idx >= 8u) {
        if (!cas_fetch_next_byte(cas)) {
            return false;
        }
        cas->half_wave_cyc = (cas->cur_byte & 1u) ? CAS_HALF_CYC_1 : CAS_HALF_CYC_0;
        cas->cyc_accum = 0;
        cas->phase_hi = true;
    }
    cas->cyc_accum += (uint16_t)cpu_cycles;
    while (cas->cyc_accum >= cas->half_wave_cyc) {
        cas->cyc_accum -= cas->half_wave_cyc;
        cas->phase_hi = !cas->phase_hi;
        if (cas->phase_hi) {
            /* Completed 1 full cycle = 1 bit (LSB first) */
            cas->bit_idx++;
            if (cas->bit_idx >= 8u) {
                if (!cas_fetch_next_byte(cas)) {
                    return false;
                }
            }
            bool bit = ((cas->cur_byte >> cas->bit_idx) & 1u) != 0;
            cas->half_wave_cyc = bit ? CAS_HALF_CYC_1 : CAS_HALF_CYC_0;
        }
    }
    return cas->phase_hi;
}
