/*
 * CoCo2Go — RP2350 ST7789T3 Display HAL (SPI1 @ 75 MHz + DMA + PWM Backlight)
 *
 * Uses verified Waveshare RP2350-Touch-LCD-2.8 init sequence and GPIO pins:
 *   SCLK=GP10, MOSI=GP11, CS=GP13, DC=GP14, RST=GP15, BL=GP16 (SPI Mode 3)
 */
#include "hal_display.h"
#include "board_pins.h"

#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/spi.h"

static int            s_dma_ch = -1;
static bool           s_dma_active = false;
static uint           s_bl_slice = 0;
static uint           s_bl_chan  = 0;
static hal_disp_rot_t s_rot      = HAL_DISP_ROT_0;
static uint16_t       s_disp_w   = HAL_DISP_WIDTH;
static uint16_t       s_disp_h   = HAL_DISP_HEIGHT;

#define BL_PWM_FREQ 10000u
#define BL_PWM_WRAP 1000u

static void lcd_write_cmd(uint8_t cmd) {
    hal_display_wait_idle();
    gpio_put(BOARD_LCD_CS_PIN, 0);
    gpio_put(BOARD_LCD_DC_PIN, 0);
    spi_write_blocking(BOARD_LCD_SPI, &cmd, 1);
    gpio_put(BOARD_LCD_CS_PIN, 1);
}

static void lcd_write_data8(uint8_t data) {
    gpio_put(BOARD_LCD_CS_PIN, 0);
    gpio_put(BOARD_LCD_DC_PIN, 1);
    spi_write_blocking(BOARD_LCD_SPI, &data, 1);
    gpio_put(BOARD_LCD_CS_PIN, 1);
}

static void lcd_write_data_buf(const uint8_t *data, size_t len) {
    gpio_put(BOARD_LCD_CS_PIN, 0);
    gpio_put(BOARD_LCD_DC_PIN, 1);
    spi_write_blocking(BOARD_LCD_SPI, data, len);
    gpio_put(BOARD_LCD_CS_PIN, 1);
}

static void lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    uint8_t ca[4] = {
        (uint8_t)(x0 >> 8), (uint8_t)(x0 & 0xFFu),
        (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFFu)
    };
    uint8_t ra[4] = {
        (uint8_t)(y0 >> 8), (uint8_t)(y0 & 0xFFu),
        (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFFu)
    };
    lcd_write_cmd(0x2A);
    lcd_write_data_buf(ca, 4);
    lcd_write_cmd(0x2B);
    lcd_write_data_buf(ra, 4);
    lcd_write_cmd(0x2C);
}

static void lcd_backlight_init(void) {
    float sys_clk = (float)clock_get_hz(clk_sys);
    gpio_set_function(BOARD_LCD_BL_PIN, GPIO_FUNC_PWM);
    s_bl_slice = pwm_gpio_to_slice_num(BOARD_LCD_BL_PIN);
    s_bl_chan  = pwm_gpio_to_channel(BOARD_LCD_BL_PIN);
    pwm_set_clkdiv(s_bl_slice, sys_clk / (float)(BL_PWM_FREQ * BL_PWM_WRAP));
    pwm_set_wrap(s_bl_slice, BL_PWM_WRAP);
    pwm_set_chan_level(s_bl_slice, s_bl_chan, 0);
    pwm_set_enabled(s_bl_slice, true);
}

void hal_display_set_backlight(uint8_t percent) {
    if (percent > 100u) percent = 100u;
    pwm_set_chan_level(s_bl_slice, s_bl_chan, (uint16_t)((BL_PWM_WRAP / 100u) * percent));
}

void hal_display_set_rotation(hal_disp_rot_t rot) {
    uint8_t madctl = 0x00u;
    switch (rot) {
        case HAL_DISP_ROT_90:  madctl = 0x60u; s_disp_w = 320u; s_disp_h = 240u; break;
        case HAL_DISP_ROT_180: madctl = 0xC0u; s_disp_w = 240u; s_disp_h = 320u; break;
        case HAL_DISP_ROT_270: madctl = 0xA0u; s_disp_w = 320u; s_disp_h = 240u; break;
        case HAL_DISP_ROT_0:
        default:               madctl = 0x00u; s_disp_w = 240u; s_disp_h = 320u; rot = HAL_DISP_ROT_0; break;
    }
    s_rot = rot;
    lcd_write_cmd(0x36);
    lcd_write_data8(madctl);
}

hal_disp_rot_t hal_display_get_rotation(void) { return s_rot; }
uint16_t       hal_display_width(void)        { return s_disp_w; }
uint16_t       hal_display_height(void)       { return s_disp_h; }

void hal_display_wait_idle(void) {
    if (!s_dma_active) return;
    dma_channel_wait_for_finish_blocking((uint)s_dma_ch);
    while (spi_is_busy(BOARD_LCD_SPI)) {
        tight_loop_contents();
    }
    while (spi_is_readable(BOARD_LCD_SPI)) {
        (void)spi_get_hw(BOARD_LCD_SPI)->dr;
    }
    gpio_put(BOARD_LCD_CS_PIN, 1);
    s_dma_active = false;
}

void hal_display_init(void) {
    /* Waveshare RP2350-Touch-LCD-2.8 runs ST7789T3 on SPI1 Mode 3 at max clk_peri/2 (75 MHz @ 150 MHz) */
    spi_init(BOARD_LCD_SPI, 75 * 1000 * 1000);
    gpio_set_function(BOARD_LCD_MOSI_PIN, GPIO_FUNC_SPI);
    gpio_set_function(BOARD_LCD_SCLK_PIN, GPIO_FUNC_SPI);
    spi_set_format(BOARD_LCD_SPI, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);

    gpio_init(BOARD_LCD_DC_PIN);
    gpio_init(BOARD_LCD_CS_PIN);
    gpio_init(BOARD_LCD_RST_PIN);
    gpio_set_dir(BOARD_LCD_DC_PIN, GPIO_OUT);
    gpio_set_dir(BOARD_LCD_CS_PIN, GPIO_OUT);
    gpio_set_dir(BOARD_LCD_RST_PIN, GPIO_OUT);
    gpio_put(BOARD_LCD_CS_PIN, 1);

    lcd_backlight_init();

    /* Hardware reset */
    gpio_put(BOARD_LCD_RST_PIN, 0);
    sleep_ms(50);
    gpio_put(BOARD_LCD_RST_PIN, 1);
    sleep_ms(50);

    /* Official Waveshare ST7789T3 register sequence (native 240x320 portrait, IPS inversion ON) */
    lcd_write_cmd(0x11); /* Sleep Out */
    sleep_ms(120);

    lcd_write_cmd(0x36); lcd_write_data8(0x00); /* Portrait MADCTL */
    lcd_write_cmd(0x3A); lcd_write_data8(0x05); /* 16-bit RGB565 */

    static const uint8_t d_b0[] = { 0x00, 0xE8 };
    lcd_write_cmd(0xB0); lcd_write_data_buf(d_b0, sizeof(d_b0));

    static const uint8_t d_b2[] = { 0x0C, 0x0C, 0x00, 0x33, 0x33 };
    lcd_write_cmd(0xB2); lcd_write_data_buf(d_b2, sizeof(d_b2));

    lcd_write_cmd(0xB7); lcd_write_data8(0x75);
    lcd_write_cmd(0xBB); lcd_write_data8(0x1A);
    lcd_write_cmd(0xC0); lcd_write_data8(0x2C);

    static const uint8_t d_c2[] = { 0x01, 0xFF };
    lcd_write_cmd(0xC2); lcd_write_data_buf(d_c2, sizeof(d_c2));

    lcd_write_cmd(0xC3); lcd_write_data8(0x13);
    lcd_write_cmd(0xC4); lcd_write_data8(0x20);
    lcd_write_cmd(0xC6); lcd_write_data8(0x0F);

    static const uint8_t d_d0[] = { 0xA4, 0xA1 };
    lcd_write_cmd(0xD0); lcd_write_data_buf(d_d0, sizeof(d_d0));

    lcd_write_cmd(0xD6); lcd_write_data8(0xA1);

    static const uint8_t d_e0[] = {
        0xD0, 0x0D, 0x14, 0x0D, 0x0D, 0x09, 0x38,
        0x44, 0x4E, 0x3A, 0x17, 0x18, 0x2F, 0x30
    };
    lcd_write_cmd(0xE0); lcd_write_data_buf(d_e0, sizeof(d_e0));

    static const uint8_t d_e1[] = {
        0xD0, 0x09, 0x0F, 0x08, 0x07, 0x14, 0x37,
        0x44, 0x4D, 0x38, 0x15, 0x16, 0x2C, 0x2E
    };
    lcd_write_cmd(0xE1); lcd_write_data_buf(d_e1, sizeof(d_e1));

    lcd_write_cmd(0x21); /* IPS Display Inversion On */
    lcd_write_cmd(0x29); /* Display On */
    sleep_ms(10);

    /* Configure DMA TX channel for SPI1 */
    s_dma_ch = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config((uint)s_dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, spi_get_dreq(BOARD_LCD_SPI, true));
    dma_channel_configure((uint)s_dma_ch, &c,
                          &spi_get_hw(BOARD_LCD_SPI)->dr,
                          NULL, 0, false);

    hal_display_fill_rect(0, 0, HAL_DISP_WIDTH, HAL_DISP_HEIGHT, hal_rgb565(0, 0, 0));
    hal_display_set_backlight(80);
}

void hal_display_blit_window(uint16_t x0, uint16_t y0,
                             uint16_t x1, uint16_t y1,
                             const uint16_t *pixels, bool wait) {
    hal_display_wait_idle();
    uint32_t byte_count = (uint32_t)(x1 - x0 + 1u) * (uint32_t)(y1 - y0 + 1u) * 2u;
    lcd_set_window(x0, y0, x1, y1);

    gpio_put(BOARD_LCD_CS_PIN, 0);
    gpio_put(BOARD_LCD_DC_PIN, 1);
    s_dma_active = true;
    dma_channel_transfer_from_buffer_now((uint)s_dma_ch, pixels, byte_count);

    if (wait) {
        hal_display_wait_idle();
    }
}

void hal_display_fill_rect(uint16_t x0, uint16_t y0,
                           uint16_t w, uint16_t h,
                           uint16_t color) {
    if (w == 0 || h == 0) return;
    hal_display_wait_idle();
    uint16_t line[HAL_DISP_MAX_DIM];
    if (w > s_disp_w) w = s_disp_w;
    if (w > HAL_DISP_MAX_DIM) w = HAL_DISP_MAX_DIM;
    for (uint16_t i = 0; i < w; i++) line[i] = color;

    lcd_set_window(x0, y0, (uint16_t)(x0 + w - 1u), (uint16_t)(y0 + h - 1u));
    gpio_put(BOARD_LCD_CS_PIN, 0);
    gpio_put(BOARD_LCD_DC_PIN, 1);
    for (uint16_t y = 0; y < h; y++) {
        spi_write_blocking(BOARD_LCD_SPI, (const uint8_t *)line, (size_t)w * 2u);
    }
    gpio_put(BOARD_LCD_CS_PIN, 1);
}
