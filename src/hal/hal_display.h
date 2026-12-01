/*
 * CoCo2Go — Display Hardware Abstraction Layer
 * Native Portrait 240x320 RGB565 with windowed strip streaming.
 */
#ifndef COCO2GO_HAL_DISPLAY_H
#define COCO2GO_HAL_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#define HAL_DISP_WIDTH   240
#define HAL_DISP_HEIGHT  320
#define HAL_DISP_MAX_DIM 320
#define HAL_STRIP_LINES  16

typedef enum {
    HAL_DISP_ROT_0   = 0, /* 240x320 Portrait (USB-C at bottom, MADCTL 0x00) */
    HAL_DISP_ROT_90  = 1, /* 320x240 Landscape (USB-C on right, MADCTL 0x60) */
    HAL_DISP_ROT_180 = 2, /* 240x320 Portrait inverted (MADCTL 0xC0) */
    HAL_DISP_ROT_270 = 3  /* 320x240 Landscape (USB-C on left, MADCTL 0xA0) */
} hal_disp_rot_t;

void           hal_display_init(void);
void           hal_display_set_backlight(uint8_t percent);
void           hal_display_set_rotation(hal_disp_rot_t rot);
hal_disp_rot_t hal_display_get_rotation(void);
uint16_t       hal_display_width(void);
uint16_t       hal_display_height(void);

/*
 * Wait until any previous asynchronous DMA strip transfer completes.
 */
void hal_display_wait_idle(void);

/*
 * Push an RGB565 pixel buffer (big-endian wire order or native; HAL handles
 * byte-order consistently via hal_display_rgb565()) to the inclusive window
 * [x0..x1] x [y0..y1]. Must remain valid until hal_display_wait_idle() or
 * until the next call using the alternate ping-pong strip buffer.
 */
void hal_display_blit_window(uint16_t x0, uint16_t y0,
                             uint16_t x1, uint16_t y1,
                             const uint16_t *pixels, bool wait);

void hal_display_fill_rect(uint16_t x0, uint16_t y0,
                           uint16_t w, uint16_t h,
                           uint16_t color);

/* Convert 8-bit R,G,B to native little-endian RGB565.
 * Note: Waveshare ST7789T3 init sets 0xB0={0x00,0xE8} (ENDIAN=1 little-endian),
 * so ARM native uint16_t RGB565 streams directly over 8-bit SPI DMA without swapping! */
static inline uint16_t hal_rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

#endif /* COCO2GO_HAL_DISPLAY_H */
