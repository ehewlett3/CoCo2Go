#include "audio_coco.h"
#include <string.h>

void audio_coco_init(coco_audio_t *a) {
    memset(a, 0, sizeof(*a));
    a->dac_6bit = 32;
    a->click_enabled = true;
}

void audio_coco_trigger_click(coco_audio_t *a) {
    if (a->click_enabled) {
        a->click_samples_left = 48; /* ~1.5 ms crisp click @ 31.44 kHz */
    }
}

void audio_coco_sample_tick(coco_audio_t *a) {
    int32_t raw = 0;

    if (a->sound_enable && a->mux_select == 0) {
        /* 6-bit DAC centered around 0 (-16384 .. +16384) */
        raw += ((int32_t)a->dac_6bit - 32) * 380;
    }
    if (a->single_bit) {
        raw += 6000;
    } else {
        raw -= 6000;
    }

    /* Gentle 1-pole RC low-pass matching CoCo analog output (~7 kHz cutoff) */
    a->lp_state += (raw - a->lp_state) >> 1;

    /* High-pass DC blocker (~20 Hz) */
    a->dc_state += (a->lp_state - a->dc_state) >> 9;
    int32_t out = a->lp_state - a->dc_state;

    /* Mix optional UI key-click impulse */
    uint16_t cl = a->click_samples_left;
    if (cl > 0) {
        a->click_samples_left = (uint16_t)(cl - 1u);
        int32_t env = (int32_t)cl * 95;
        out += (cl & 4u) ? env : -env;
    }

    if (out > 32767)  out = 32767;
    if (out < -32768) out = -32768;

    uint32_t wr = a->wr_idx;
    uint32_t next = (wr + 1u) & (AUDIO_COCO_RING_SIZE - 1u);
    if (next != a->rd_idx) {
        a->ring[wr] = (int16_t)out;
        a->wr_idx = next;
    }
}

uint32_t audio_coco_available(const coco_audio_t *a) {
    return (a->wr_idx - a->rd_idx) & (AUDIO_COCO_RING_SIZE - 1u);
}

size_t audio_coco_pop(coco_audio_t *a, int16_t *dst, size_t max_count) {
    size_t n = 0;
    uint32_t rd = a->rd_idx;
    uint32_t wr = a->wr_idx;
    while (n < max_count && rd != wr) {
        dst[n++] = a->ring[rd];
        rd = (rd + 1u) & (AUDIO_COCO_RING_SIZE - 1u);
    }
    a->rd_idx = rd;
    return n;
}
