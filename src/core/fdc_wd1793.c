#include "fdc_wd1793.h"
#include <string.h>

/* WD1793 status bits */
#define FDC_ST_BUSY     0x01u
#define FDC_ST_DRQ      0x02u /* Type II/III: DRQ; Type I: Index */
#define FDC_ST_TRACK0   0x04u /* Type I: Track 0; Type II/III: Lost Data */
#define FDC_ST_RNF      0x10u /* Record Not Found / Seek Error */
#define FDC_ST_WP       0x40u /* Write Protect */
#define FDC_ST_NOTREADY 0x80u

void fdc_init(coco_fdc_t *fdc) {
    memset(fdc, 0, sizeof(*fdc));
    fdc->selected_drive = -1;
    fdc->step_dir = 1;
    fdc->status = 0x00;
}

bool fdc_mount(coco_fdc_t *fdc, uint8_t drive, const char *path, bool writable) {
    if (drive >= FDC_MAX_DRIVES) return false;
    fdc_eject(fdc, drive);

    fdc_drive_t *d = &fdc->drives[drive];
    d->file = hal_storage_open(path, writable);
    if (!d->file && writable) {
        d->file = hal_storage_open(path, false);
        writable = false;
    }
    if (!d->file) return false;

    d->file_size       = hal_storage_size(d->file);
    d->header_bytes    = (uint16_t)(d->file_size % FDC_SECTOR_SIZE);
    d->sectors_per_trk = FDC_SECTORS_PER_TRK;
    d->sides           = 1;
    d->first_sector_id = 1;
    d->write_protect   = !writable;
    d->cur_track       = 0;

    /* Parse optional JVC header (1..5 bytes) */
    if (d->header_bytes > 0 && d->header_bytes <= 5) {
        uint8_t hdr[5] = {0};
        if (hal_storage_read_at(d->file, 0, hdr, d->header_bytes) == d->header_bytes) {
            if (d->header_bytes >= 1 && hdr[0] > 0) d->sectors_per_trk = hdr[0];
            if (d->header_bytes >= 2 && hdr[1] >= 1 && hdr[1] <= 2) d->sides = hdr[1];
            if (d->header_bytes >= 4) d->first_sector_id = hdr[3];
        }
    }

    uint32_t data_bytes = d->file_size - d->header_bytes;
    uint32_t trk_bytes  = (uint32_t)d->sectors_per_trk * FDC_SECTOR_SIZE * d->sides;
    d->tracks = (trk_bytes > 0) ? (uint8_t)(data_bytes / trk_bytes) : 35u;
    if (d->tracks == 0) d->tracks = 35u;
    return true;
}

void fdc_eject(coco_fdc_t *fdc, uint8_t drive) {
    if (drive >= FDC_MAX_DRIVES) return;
    fdc_drive_t *d = &fdc->drives[drive];
    if (d->file) {
        hal_storage_close(d->file);
        d->file = NULL;
    }
    memset(d, 0, sizeof(*d));
}

static bool fdc_sector_offset(const fdc_drive_t *d, uint8_t track, uint8_t side,
                              uint8_t sector, uint32_t *out_off) {
    if (!d->file) return false;
    if (track >= d->tracks || side >= d->sides) return false;
    if (sector < d->first_sector_id || sector >= d->first_sector_id + d->sectors_per_trk) {
        return false;
    }
    uint32_t lba = ((uint32_t)track * d->sides + side) * d->sectors_per_trk
                 + (uint32_t)(sector - d->first_sector_id);
    *out_off = d->header_bytes + lba * FDC_SECTOR_SIZE;
    return (*out_off + FDC_SECTOR_SIZE <= d->file_size);
}

static void fdc_exec_command(coco_fdc_t *fdc, uint8_t cmd) {
    fdc->intrq = false;
    fdc->drq = false;
    fdc->reading_sector = false;
    fdc->writing_sector = false;
    fdc->sec_idx = 0;

    uint8_t hi = (uint8_t)(cmd >> 4);
    fdc_drive_t *d = (fdc->selected_drive >= 0 && fdc->selected_drive < FDC_MAX_DRIVES)
                         ? &fdc->drives[fdc->selected_drive]
                         : NULL;

    /* Force Interrupt ($D0-$DF) */
    if (hi == 0x0Du) {
        fdc->status = 0x00;
        if (cmd & 0x08u) fdc->intrq = true;
        return;
    }

    if (!d || !d->file || !fdc->motor_on) {
        fdc->status = FDC_ST_NOTREADY;
        fdc->intrq = true;
        return;
    }

    /* Type I: Restore, Seek, Step */
    if (hi <= 0x07u) {
        if (hi == 0x00u) {
            /* Restore */
            d->cur_track = 0;
            fdc->track = 0;
        } else if (hi == 0x01u) {
            /* Seek to data register */
            d->cur_track = fdc->data;
            fdc->track = fdc->data;
        } else {
            /* Step / Step-In / Step-Out */
            if (hi == 0x04u || hi == 0x05u) fdc->step_dir = 1;
            else if (hi == 0x06u || hi == 0x07u) fdc->step_dir = -1;
            int nt = (int)d->cur_track + fdc->step_dir;
            if (nt < 0) nt = 0;
            if (nt > 80) nt = 80;
            d->cur_track = (uint8_t)nt;
            if (cmd & 0x10u) fdc->track = d->cur_track;
        }
        fdc->status = (d->cur_track == 0) ? FDC_ST_TRACK0 : 0x00;
        if (d->write_protect) fdc->status |= FDC_ST_WP;
        fdc->intrq = true;
        return;
    }

    /* Type II: Read Sector ($8x / $9x) */
    if (hi == 0x08u || hi == 0x09u) {
        uint32_t off = 0;
        if (!fdc_sector_offset(d, fdc->track, fdc->selected_side, fdc->sector, &off) ||
            hal_storage_read_at(d->file, off, fdc->sec_buf, FDC_SECTOR_SIZE) != (int32_t)FDC_SECTOR_SIZE) {
            fdc->status = FDC_ST_RNF;
            fdc->intrq = true;
            return;
        }
        fdc->reading_sector = true;
        fdc->sec_idx = 0;
        fdc->data = fdc->sec_buf[0];
        fdc->drq = true;
        fdc->status = FDC_ST_BUSY | FDC_ST_DRQ;
        return;
    }

    /* Type II: Write Sector ($Ax / $Bx) */
    if (hi == 0x0Au || hi == 0x0Bu) {
        if (d->write_protect) {
            fdc->status = FDC_ST_WP;
            fdc->intrq = true;
            return;
        }
        uint32_t off = 0;
        if (!fdc_sector_offset(d, fdc->track, fdc->selected_side, fdc->sector, &off)) {
            fdc->status = FDC_ST_RNF;
            fdc->intrq = true;
            return;
        }
        fdc->writing_sector = true;
        fdc->sec_idx = 0;
        fdc->drq = true;
        fdc->status = FDC_ST_BUSY | FDC_ST_DRQ;
        return;
    }

    /* Type III: Read Address ($C0-$CF) — minimal valid response */
    if (hi == 0x0Cu) {
        fdc->status = 0x00;
        fdc->intrq = true;
        return;
    }

    fdc->status = 0x00;
    fdc->intrq = true;
}

uint8_t fdc_read(coco_fdc_t *fdc, uint16_t addr) {
    uint8_t reg = (uint8_t)(addr & 0x0Fu);
    if (reg < 0x08u) {
        return 0xFFu; /* $FF40-$FF47 control latch is write-only */
    }
    switch (reg & 0x03u) {
        case 0: /* $FF48 Status */
            fdc->intrq = false;
            return fdc->status;
        case 1: /* $FF49 Track */
            return fdc->track;
        case 2: /* $FF4A Sector */
            return fdc->sector;
        case 3: /* $FF4B Data */
            if (fdc->reading_sector) {
                uint8_t b = fdc->sec_buf[fdc->sec_idx++];
                fdc->data = b;
                if (fdc->sec_idx >= FDC_SECTOR_SIZE) {
                    fdc->reading_sector = false;
                    fdc->drq = false;
                    fdc->status = 0x00;
                    fdc->intrq = true;
                } else {
                    fdc->drq = true;
                    fdc->status = FDC_ST_BUSY | FDC_ST_DRQ;
                }
                return b;
            }
            return fdc->data;
        default:
            return 0xFFu;
    }
}

void fdc_write(coco_fdc_t *fdc, uint16_t addr, uint8_t val) {
    uint8_t reg = (uint8_t)(addr & 0x0Fu);
    if (reg < 0x08u) {
        /* $FF40 FD-502 Control Latch:
         * bit 0: Drive 0 select
         * bit 1: Drive 1 select
         * bit 2: Drive 2 select
         * bit 3: Motor on
         * bit 4: Write precomp
         * bit 5: Double density (DDEN)
         * bit 6: Side select (drive 3 / side 1)
         * bit 7: HALT enable (also NMI gate on FD-502: DDEN/bit5 gates NMI)
         */
        fdc->ctrl_latch  = val;
        fdc->motor_on    = (val & 0x08u) != 0;
        fdc->selected_side = (val & 0x40u) ? 1u : 0u;
        fdc->halt_enable = (val & 0x80u) != 0;
        fdc->nmi_enable  = (val & 0x20u) != 0;
        if (val & 0x01u)      fdc->selected_drive = 0;
        else if (val & 0x02u) fdc->selected_drive = 1;
        else                  fdc->selected_drive = -1;
        return;
    }

    switch (reg & 0x03u) {
        case 0: /* $FF48 Command */
            fdc_exec_command(fdc, val);
            break;
        case 1: /* $FF49 Track */
            fdc->track = val;
            break;
        case 2: /* $FF4A Sector */
            fdc->sector = val;
            break;
        case 3: /* $FF4B Data */
            fdc->data = val;
            if (fdc->writing_sector) {
                fdc->sec_buf[fdc->sec_idx++] = val;
                if (fdc->sec_idx >= FDC_SECTOR_SIZE) {
                    fdc->writing_sector = false;
                    fdc->drq = false;
                    fdc_drive_t *d = (fdc->selected_drive >= 0 && fdc->selected_drive < FDC_MAX_DRIVES)
                                         ? &fdc->drives[fdc->selected_drive]
                                         : NULL;
                    uint32_t off = 0;
                    if (d && fdc_sector_offset(d, fdc->track, fdc->selected_side, fdc->sector, &off)) {
                        hal_storage_write_at(d->file, off, fdc->sec_buf, FDC_SECTOR_SIZE);
                        fdc->status = 0x00;
                    } else {
                        fdc->status = FDC_ST_RNF;
                    }
                    fdc->intrq = true;
                } else {
                    fdc->drq = true;
                    fdc->status = FDC_ST_BUSY | FDC_ST_DRQ;
                }
            }
            break;
        default:
            break;
    }
}

bool fdc_cpu_halt(const coco_fdc_t *fdc) {
    /* On real FD-502, HALT stops CPU while busy and no DRQ/INTRQ; here data is instant */
    (void)fdc;
    return false;
}

bool fdc_nmi_active(const coco_fdc_t *fdc) {
    return fdc->intrq && fdc->nmi_enable;
}
