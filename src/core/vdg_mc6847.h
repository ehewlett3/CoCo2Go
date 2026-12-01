/*
 * CoCo2Go — Scanline MC6847 / MC6847T1 Video Display Generator (VDG)
 *
 * Renders active 256x192 scanlines into a 48 KB 8-bit indexed framebuffer.
 * Supports all CoCo 1/2 text, semigraphics, CG1-CG6, RG1-RG6 (PMODE 4),
 * optional CoCo 2B MC6847T1 lowercase font, and table-driven NTSC artifact colors.
 */
#ifndef COCO2GO_VDG_MC6847_H
#define COCO2GO_VDG_MC6847_H

#include <stdbool.h>
#include <stdint.h>

#define VDG_WIDTH   256
#define VDG_HEIGHT  192

/* Palette indices (0..15) */
enum {
    VDG_COL_BLACK        = 0,
    VDG_COL_GREEN        = 1,
    VDG_COL_YELLOW       = 2,
    VDG_COL_BLUE         = 3,
    VDG_COL_RED          = 4,
    VDG_COL_BUFF         = 5,
    VDG_COL_CYAN         = 6,
    VDG_COL_MAGENTA      = 7,
    VDG_COL_ORANGE       = 8,
    VDG_COL_DARK_GREEN   = 9,
    VDG_COL_DARK_ORANGE  = 10,
    VDG_COL_ART_RED      = 11,
    VDG_COL_ART_BLUE     = 12,
    VDG_COL_ART_ORANGE   = 13,
    VDG_COL_ART_CYAN     = 14,
    VDG_COL_WHITE        = 15
};

typedef enum {
    VDG_ARTIFACT_OFF      = 0, /* Crisp B&W / Green monochrome */
    VDG_ARTIFACT_RED_BLUE = 1, /* NTSC phase 0: Red / Blue */
    VDG_ARTIFACT_BLUE_RED = 2  /* NTSC phase 1: Blue / Red */
} vdg_artifact_mode_t;

typedef struct {
    uint8_t fb[VDG_WIDTH * VDG_HEIGHT]; /* 48 KB 8-bit palette-indexed screen */
    vdg_artifact_mode_t artifact_mode;
    bool    use_t1_font;                /* false = CoCo 1 MC6847, true = CoCo 2B MC6847T1 */
    bool    is_graphics;                /* true when current frame is A/G graphics mode */
    uint8_t border_color_idx;           /* Border palette index for current mode */
} coco_vdg_t;

void     vdg_init(coco_vdg_t *vdg);

/* Render one active scanline y (0..191) using PIA1 $FF22 mode bits & SAM video regs */
void     vdg_render_scanline(coco_vdg_t *vdg,
                             uint16_t y,
                             const uint8_t *ram,
                             uint16_t sam_vdg_base,
                             uint8_t  sam_v_mode,
                             uint8_t  pia1_pb);

/* Get wire-ready RGB565 palette table (16 entries) */
const uint16_t *vdg_get_palette_rgb565(void);

#endif /* COCO2GO_VDG_MC6847_H */
