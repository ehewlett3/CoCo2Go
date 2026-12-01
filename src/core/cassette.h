/*
 * CoCo2Go — .CAS Cassette Tape Streamer (feeds PIA1 $FF20 bit 0)
 *
 * Synthesizes authentic CoCo FSK cassette tones (1200 Hz = '0', 2400 Hz = '1')
 * from standard .CAS byte streams while cassette motor (PIA1 CA2) is enabled.
 */
#ifndef COCO2GO_CASSETTE_H
#define COCO2GO_CASSETTE_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_storage.h"

typedef struct {
    hal_file_t *file;
    uint32_t    file_size;
    uint32_t    file_pos;
    bool        motor_on;
    bool        playing;
    uint32_t    motor_spinup_cyc; /* Realistic CCR-81 ~0.50s motor spin-up delay */

    /* FSK bitstream synthesis at 894,886 Hz CPU cycle ticks */
    uint8_t     cur_byte;
    uint8_t     bit_idx;         /* 0..7 LSB-first */
    uint8_t     trailer_bytes;   /* Synthetic trailing $55 bytes after EOF so final bit finishes */
    uint16_t    half_wave_cyc;   /* cycles per half-wave: 373 (0) or 186 (1) */
    uint16_t    cyc_accum;
    bool        phase_hi;
    uint8_t     buf[256];
    uint32_t    buf_base;
    uint16_t    buf_len;
} coco_cassette_t;

void coco_cas_init(coco_cassette_t *cas);
bool coco_cas_insert(coco_cassette_t *cas, const char *path);
void coco_cas_eject(coco_cassette_t *cas);
void coco_cas_set_motor(coco_cassette_t *cas, bool on);
void coco_cas_rewind(coco_cassette_t *cas);

/* Advance cassette FSK wave by `cpu_cycles` and return PIA1 $FF20 bit 0 state */
bool coco_cas_step(coco_cassette_t *cas, uint32_t cpu_cycles);

/* Read next raw byte from inserted .CAS stream (used by instant BLKIN fast-loader) */
bool coco_cas_read_raw_byte(coco_cassette_t *cas, uint8_t *out_byte);

#endif /* COCO2GO_CASSETTE_H */
