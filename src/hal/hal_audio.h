/*
 * CoCo2Go — Audio Hardware Abstraction Layer
 * Consumes mono signed 16-bit PCM samples produced by CoCo emulation.
 */
#ifndef COCO2GO_HAL_AUDIO_H
#define COCO2GO_HAL_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 31,440 Hz = exact 2 samples per CoCo NTSC scanline (262 * 60 = 15,720 * 2) */
#define HAL_AUDIO_SAMPLE_RATE 31440

void hal_audio_init(uint32_t sample_rate_hz);
void hal_audio_push_samples(const int16_t *mono_samples, size_t count);
void hal_audio_service(void);
uint32_t hal_audio_buffered_samples(void);

#endif /* COCO2GO_HAL_AUDIO_H */
