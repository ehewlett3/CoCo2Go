/*
 * CoCo2Go — CoCo 6-Bit DAC & 1-Bit Sound Synthesizer + RC Filter + Key Click
 */
#ifndef COCO2GO_AUDIO_COCO_H
#define COCO2GO_AUDIO_COCO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_COCO_RING_SIZE 2048u /* power of 2 */

typedef struct {
    int16_t  ring[AUDIO_COCO_RING_SIZE];
    volatile uint32_t wr_idx;
    volatile uint32_t rd_idx;

    /* Current CoCo audio output states */
    uint8_t  dac_6bit;       /* 0..63 from PIA1 $FF20 bits 2..7 */
    bool     sound_enable;   /* PIA1 CB2 */
    uint8_t  mux_select;     /* PIA0 CA2 (bit 0) | PIA0 CB2 (bit 1): 0 = DAC */
    bool     single_bit;     /* PIA1 $FF22 bit 1 */

    /* 1-pole RC low-pass & DC-blocking state */
    int32_t  lp_state;
    int32_t  dc_state;

    /* Subtle tactile UI key-click generator */
    volatile uint16_t click_samples_left;
    bool     click_enabled;
} coco_audio_t;

void     audio_coco_init(coco_audio_t *a);
void     audio_coco_trigger_click(coco_audio_t *a);
void     audio_coco_sample_tick(coco_audio_t *a); /* called 2x per scanline (31,440 Hz) */
uint32_t audio_coco_available(const coco_audio_t *a);
size_t   audio_coco_pop(coco_audio_t *a, int16_t *dst, size_t max_count);

#endif /* COCO2GO_AUDIO_COCO_H */
