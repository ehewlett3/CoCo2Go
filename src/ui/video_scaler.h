/*
 * CoCo2Go — Proportional 4:3 Video Scaler (256x192 -> 240x180) + Cell Reticle
 *
 * Streams CoCo VDG output in 16-line RGB565 ping-pong strips directly to ST7789 DMA
 * with zero full-screen RGB565 framebuffer allocation.
 */
#ifndef COCO2GO_VIDEO_SCALER_H
#define COCO2GO_VIDEO_SCALER_H

#include <stdbool.h>
#include <stdint.h>
#include "vdg_mc6847.h"

#define VIEWPORT_W  240
#define VIEWPORT_H  180

void video_scaler_init(void);

/*
 * Push the entire 240x180 upper CoCo viewport to the display using ping-pong
 * 16-line RGB565 DMA strip buffers. Optionally draws a 1 px visual highlight box
 * around character cell (reticle_col, reticle_row) when show_reticle is true.
 */
void video_scaler_present(const coco_vdg_t *vdg,
                          bool show_reticle,
                          uint8_t reticle_col,
                          uint8_t reticle_row);

/* Shared ping-pong RGB565 strip buffers (2 x 240 x 16 x 2 B = 15,360 B) */
uint16_t *video_scaler_get_strip_buf(int idx);

#endif /* COCO2GO_VIDEO_SCALER_H */
