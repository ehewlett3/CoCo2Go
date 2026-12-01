/*
 * CoCo2Go — RP2350 PIO1 I2S Audio HAL (PCM5101A DAC + NS4150B Speaker Amp)
 *
 * Verified pins: BCK=GP2, LRCK=GP3, DIN=GP4 on PIO1 @ 31,440 Hz stereo 16-bit.
 */
#include "hal_audio.h"
#include "board_pins.h"
#include "i2s_out.pio.h"

#include <string.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/pio.h"

#define I2S_DMA_FRAMES   256u
#define I2S_RING_SIZE    2048u

static int16_t  s_mono_ring[I2S_RING_SIZE];
static volatile uint32_t s_wr = 0;
static volatile uint32_t s_rd = 0;

static uint32_t s_dma_buf[2][I2S_DMA_FRAMES];
static int      s_dma_ch = -1;
static int      s_cur_buf = 0;
static bool     s_inited = false;

void hal_audio_init(uint32_t sample_rate_hz) {
    memset(s_mono_ring, 0, sizeof(s_mono_ring));
    memset(s_dma_buf, 0, sizeof(s_dma_buf));
    s_wr = s_rd = 0;

    pio_gpio_init(BOARD_I2S_PIO, BOARD_I2S_DIN_PIN);
    pio_gpio_init(BOARD_I2S_PIO, BOARD_I2S_BCK_PIN);
    pio_gpio_init(BOARD_I2S_PIO, BOARD_I2S_LRCK_PIN);

    int sm = pio_claim_unused_sm(BOARD_I2S_PIO, true);
    uint offset = pio_add_program(BOARD_I2S_PIO, &i2s_out_program);

    pio_sm_config cfg = i2s_out_program_get_default_config(offset);
    sm_config_set_out_pins(&cfg, BOARD_I2S_DIN_PIN, 1);
    sm_config_set_sideset_pins(&cfg, BOARD_I2S_BCK_PIN);
    sm_config_set_out_shift(&cfg, false, true, 32);
    sm_config_set_fifo_join(&cfg, PIO_FIFO_JOIN_TX);

    pio_sm_init(BOARD_I2S_PIO, (uint)sm, offset, &cfg);
    uint pin_mask = (1u << BOARD_I2S_DIN_PIN) | (3u << BOARD_I2S_BCK_PIN);
    pio_sm_set_pindirs_with_mask(BOARD_I2S_PIO, (uint)sm, pin_mask, pin_mask);
    pio_sm_set_pins(BOARD_I2S_PIO, (uint)sm, 0);

    /* 2 PIO instructions per bit x 32 bits/frame = 64 cycles/frame -> div_fp8 = clk_sys * 4 / freq */
    uint32_t div_fp8 = (uint32_t)(((uint64_t)clock_get_hz(clk_sys) * 4ULL) / sample_rate_hz);
    pio_sm_set_clkdiv_int_frac(BOARD_I2S_PIO, (uint)sm, (uint16_t)(div_fp8 >> 8), (uint8_t)(div_fp8 & 0xFFu));
    pio_sm_set_enabled(BOARD_I2S_PIO, (uint)sm, true);

    s_dma_ch = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config((uint)s_dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(BOARD_I2S_PIO, (uint)sm, true));
    dma_channel_configure((uint)s_dma_ch, &c,
                          &BOARD_I2S_PIO->txf[sm],
                          NULL, 0, false);
    s_inited = true;
}

void hal_audio_push_samples(const int16_t *mono_samples, size_t count) {
    uint32_t wr = s_wr;
    uint32_t rd = s_rd;
    for (size_t i = 0; i < count; i++) {
        uint32_t next = (wr + 1u) & (I2S_RING_SIZE - 1u);
        if (next == rd) break;
        s_mono_ring[wr] = mono_samples[i];
        wr = next;
    }
    s_wr = wr;
}

uint32_t hal_audio_buffered_samples(void) {
    return (s_wr - s_rd) & (I2S_RING_SIZE - 1u);
}

void hal_audio_service(void) {
    if (!s_inited) return;
    if (dma_channel_is_busy((uint)s_dma_ch)) return;

    uint32_t *dst = s_dma_buf[s_cur_buf];
    uint32_t rd = s_rd;
    uint32_t wr = s_wr;
    int16_t last = 0;

    for (uint32_t i = 0; i < I2S_DMA_FRAMES; i++) {
        if (rd != wr) {
            last = s_mono_ring[rd];
            rd = (rd + 1u) & (I2S_RING_SIZE - 1u);
        }
        uint16_t u = (uint16_t)last;
        dst[i] = ((uint32_t)u << 16) | (uint32_t)u; /* Mono -> L+R stereo */
    }
    s_rd = rd;

    dma_channel_transfer_from_buffer_now((uint)s_dma_ch, dst, I2S_DMA_FRAMES);
    s_cur_buf ^= 1;
}
