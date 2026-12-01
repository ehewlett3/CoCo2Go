/*
 * CoCo2Go — FD-502 Floppy Disk Controller (WD1793) for .DSK / .JVC Images
 *
 * Registers:
 *   $FF40: Drive control latch (motor, drive select 0-2, side, density, halt-en)
 *   $FF48: WD1793 Status (R) / Command (W)
 *   $FF49: WD1793 Track
 *   $FF4A: WD1793 Sector (1..18)
 *   $FF4B: WD1793 Data
 */
#ifndef COCO2GO_FDC_WD1793_H
#define COCO2GO_FDC_WD1793_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_storage.h"

#define FDC_MAX_DRIVES      2
#define FDC_SECTOR_SIZE     256u
#define FDC_SECTORS_PER_TRK 18u

typedef struct {
    hal_file_t *file;
    uint32_t    file_size;
    uint16_t    header_bytes;    /* 0 for raw .DSK; 1..5 for .JVC header */
    uint8_t     sectors_per_trk; /* typically 18 */
    uint8_t     sides;           /* 1 or 2 */
    uint8_t     first_sector_id; /* typically 1 */
    uint8_t     tracks;          /* 35, 40, or 80 */
    uint8_t     cur_track;
    bool        write_protect;
} fdc_drive_t;

typedef struct {
    fdc_drive_t drives[FDC_MAX_DRIVES];

    /* FD-502 control latch ($FF40) */
    uint8_t  ctrl_latch;
    int8_t   selected_drive; /* 0, 1, or -1 */
    uint8_t  selected_side;
    bool     motor_on;
    bool     halt_enable;
    bool     nmi_enable;

    /* WD1793 registers */
    uint8_t  status;
    uint8_t  track;
    uint8_t  sector;
    uint8_t  data;
    int8_t   step_dir;       /* +1 or -1 */

    /* Active sector transfer buffer */
    uint8_t  sec_buf[FDC_SECTOR_SIZE];
    uint16_t sec_idx;
    bool     reading_sector;
    bool     writing_sector;
    bool     drq;
    bool     intrq;
} coco_fdc_t;

void    fdc_init(coco_fdc_t *fdc);
bool    fdc_mount(coco_fdc_t *fdc, uint8_t drive, const char *path, bool writable);
void    fdc_eject(coco_fdc_t *fdc, uint8_t drive);

uint8_t fdc_read(coco_fdc_t *fdc, uint16_t addr);
void    fdc_write(coco_fdc_t *fdc, uint16_t addr, uint8_t val);

/* True when CPU should be halted waiting for DRQ (FD-502 HALT handshake) */
bool    fdc_cpu_halt(const coco_fdc_t *fdc);
/* True when NMI should be asserted (INTRQ && nmi_enable) */
bool    fdc_nmi_active(const coco_fdc_t *fdc);

#endif /* COCO2GO_FDC_WD1793_H */
