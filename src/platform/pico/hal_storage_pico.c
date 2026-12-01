/*
 * CoCo2Go — RP2350 Dual-Backend Storage HAL:
 *   1. MicroSD (4-bit SDIO via no-OS-FatFS: CLK=GP19, CMD=GP20, D0..D3=GP21..GP24)
 *   2. Internal 16 MB Flash Media Volume ("C2GF" at XIP 0x10100000, up to 15 MB)
 *
 * MicroSD takes priority when a file exists in both; directory listings merge
 * both sources cleanly so ROMs, .CAS tapes, .DSK/.JVC disks, and .CCC carts
 * work out-of-the-box with zero MicroSD card required.
 */
#include "hal_storage.h"
#include "board_pins.h"
#include "flash_fs.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "ff.h"
#include "hw_config.h"

/* Hardware SDIO configuration required by no-OS-FatFS-SD-SDIO-SPI-RPi-Pico */
static sd_sdio_if_t s_sdio_if = {
    .CMD_gpio  = BOARD_SD_CMD_PIN,
    .D0_gpio   = BOARD_SD_D0_PIN,
    .baud_rate = 150 * 1000 * 1000 / 8  /* 18.75 MHz conservative & reliable */
};

static sd_card_t s_sd_card = {
    .type      = SD_IF_SDIO,
    .sdio_if_p = &s_sdio_if
};

size_t sd_get_num(void) { return 1; }

sd_card_t *sd_get_by_num(size_t num) {
    return (num == 0) ? &s_sd_card : NULL;
}

/* Static file handle pool (zero malloc) */
struct hal_file {
    FIL                     fil;
    const flash_fs_entry_t *flash_entry;
    bool                    is_flash;
    bool                    in_use;
    uint32_t                size;
};

#define MAX_OPEN_FILES 4
static FATFS           s_fs;
static bool            s_sd_mounted = false;
static bool            s_flash_checked = false;
static struct hal_file s_files[MAX_OPEN_FILES];

static bool name_equals_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return false;
    }
    return *a == '\0' && *b == '\0';
}

bool hal_storage_mount(void) {
    if (!s_flash_checked) {
        s_flash_checked = true;
        flash_fs_init((const void *)(uintptr_t)COCO_FLASH_FS_XIP_ADDR,
                      COCO_FLASH_FS_MAX_BYTES);
    }

    if (!s_sd_mounted) {
        FRESULT fr = f_mount(&s_fs, "", 1);
        s_sd_mounted = (fr == FR_OK);
        if (!s_sd_mounted) {
            printf("[sd] f_mount failed (%d)\n", (int)fr);
        } else {
            printf("[sd] MicroSD mounted (4-bit SDIO)\n");
        }
    }

    return s_sd_mounted || flash_fs_is_valid();
}

void hal_storage_unmount(void) {
    if (s_sd_mounted) {
        f_unmount("");
        s_sd_mounted = false;
    }
}

bool hal_storage_is_mounted(void) {
    return s_sd_mounted || flash_fs_is_valid();
}

int32_t hal_storage_read_file(const char *path, uint8_t *dst, size_t max_len) {
    if (s_sd_mounted) {
        FIL fil;
        if (f_open(&fil, path, FA_READ) == FR_OK) {
            UINT br = 0;
            FRESULT fr = f_read(&fil, dst, (UINT)max_len, &br);
            f_close(&fil);
            if (fr == FR_OK) return (int32_t)br;
        }
    }
    if (flash_fs_is_valid()) {
        return flash_fs_read_file(path, dst, max_len);
    }
    return -1;
}

hal_file_t *hal_storage_open(const char *path, bool write_access) {
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (s_files[i].in_use) continue;

        /* 1. Try MicroSD first if mounted */
        if (s_sd_mounted) {
            BYTE mode = write_access ? (FA_READ | FA_WRITE) : FA_READ;
            if (f_open(&s_files[i].fil, path, mode) == FR_OK) {
                s_files[i].in_use      = true;
                s_files[i].is_flash    = false;
                s_files[i].flash_entry = NULL;
                s_files[i].size        = (uint32_t)f_size(&s_files[i].fil);
                return &s_files[i];
            }
        }

        /* 2. Fall back to Internal Flash Volume (read-only; FDC auto-retries read-only) */
        if (!write_access && flash_fs_is_valid()) {
            const flash_fs_entry_t *e = flash_fs_find(path);
            if (e) {
                s_files[i].in_use      = true;
                s_files[i].is_flash    = true;
                s_files[i].flash_entry = e;
                s_files[i].size        = e->size;
                return &s_files[i];
            }
        }
        return NULL;
    }
    return NULL;
}

void hal_storage_close(hal_file_t *f) {
    if (!f || !f->in_use) return;
    if (!f->is_flash) {
        f_close(&f->fil);
    }
    f->in_use      = false;
    f->is_flash    = false;
    f->flash_entry = NULL;
    f->size        = 0;
}

int32_t hal_storage_read_at(hal_file_t *f, uint32_t offset, uint8_t *dst, size_t len) {
    if (!f || !f->in_use) return -1;
    if (f->is_flash) {
        return flash_fs_read_at(f->flash_entry, offset, dst, len);
    }
    if (f_lseek(&f->fil, (FSIZE_t)offset) != FR_OK) return -1;
    UINT br = 0;
    if (f_read(&f->fil, dst, (UINT)len, &br) != FR_OK) return -1;
    return (int32_t)br;
}

int32_t hal_storage_write_at(hal_file_t *f, uint32_t offset, const uint8_t *src, size_t len) {
    if (!f || !f->in_use || f->is_flash) return -1;
    if (f_lseek(&f->fil, (FSIZE_t)offset) != FR_OK) return -1;
    UINT bw = 0;
    if (f_write(&f->fil, src, (UINT)len, &bw) != FR_OK) return -1;
    f_sync(&f->fil);
    return (int32_t)bw;
}

uint32_t hal_storage_size(hal_file_t *f) {
    return (f && f->in_use) ? f->size : 0u;
}

int32_t hal_storage_list_dir(const char *dir_path, hal_dirent_t *out, size_t max_entries) {
    if (!out || max_entries == 0) return -1;
    int32_t n = 0;
    bool any_ok = false;

    if (s_sd_mounted) {
        DIR dir;
        if (f_opendir(&dir, dir_path) == FR_OK) {
            any_ok = true;
            FILINFO fno;
            while ((size_t)n < max_entries) {
                if (f_readdir(&dir, &fno) != FR_OK || fno.fname[0] == '\0') break;
                if (fno.fname[0] == '.') continue;
                snprintf(out[n].name, sizeof(out[n].name), "%.63s", fno.fname);
                out[n].size   = (uint32_t)fno.fsize;
                out[n].is_dir = (fno.fattrib & AM_DIR) != 0;
                n++;
            }
            f_closedir(&dir);
        }
    }

    if (flash_fs_is_valid()) {
        hal_dirent_t ftmp[32];
        int32_t fn = flash_fs_list_dir(dir_path, ftmp, 32);
        if (fn >= 0) {
            any_ok = true;
            for (int32_t i = 0; i < fn && (size_t)n < max_entries; i++) {
                bool dup = false;
                for (int32_t j = 0; j < n; j++) {
                    if (name_equals_ci(out[j].name, ftmp[i].name)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    out[n++] = ftmp[i];
                }
            }
        }
    }

    return any_ok ? n : -1;
}
