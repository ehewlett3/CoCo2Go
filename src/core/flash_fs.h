/*
 * CoCo2Go — Internal 16 MB Flash Read-Only Media Volume ("C2GF")
 *
 * Lives at RP2350 XIP address 0x10100000 (+1 MB offset), giving 15 MB of
 * zero-SRAM-overhead internal storage for:
 *   /coco/roms/   (bas12.rom, extbas11.rom, disk11.rom, ...)
 *   /coco/tapes/  (*.cas)
 *   /coco/disks/  (*.dsk, *.jvc — mounted read-only / write-protected)
 *   /coco/carts/  (*.ccc, *.rom)
 *
 * Firmware (coco2go.uf2) resides at 0x10000000..0x100FFFFF, so firmware
 * updates never erase user media, and media updates never touch firmware.
 */
#ifndef COCO2GO_FLASH_FS_H
#define COCO2GO_FLASH_FS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hal_storage.h"

#define COCO_FLASH_FS_XIP_ADDR   0x10100000u
#define COCO_FLASH_FS_MAX_BYTES  (15u * 1024u * 1024u)
#define COCO_FLASH_FS_MAGIC      0x46473243u /* "C2GF" little-endian */
#define COCO_FLASH_FS_VERSION    1u
#define COCO_FLASH_FS_MAX_FILES  256u

typedef struct {
    uint32_t magic;       /* COCO_FLASH_FS_MAGIC ("C2GF") */
    uint32_t version;     /* COCO_FLASH_FS_VERSION (1) */
    uint32_t file_count;  /* Number of flash_fs_entry_t immediately following header */
    uint32_t total_size;  /* Total volume bytes (header + table + all payloads) */
    uint32_t crc32;       /* IEEE CRC32 over bytes [20 .. total_size - 1] */
    char     label[44];   /* NUL-terminated ASCII volume label */
} flash_fs_header_t;      /* 64 bytes */

typedef struct {
    char     path[96];    /* Canonical path, e.g. "/coco/roms/bas12.rom" */
    uint32_t offset;      /* Byte offset from start of volume */
    uint32_t size;        /* Payload length in bytes */
    uint32_t flags;       /* Reserved (0) */
    uint32_t reserved;    /* Reserved (0) */
} flash_fs_entry_t;       /* 112 bytes */

/* Standard IEEE 802.3 CRC32 (matches Python zlib.crc32) */
uint32_t flash_fs_crc32(const uint8_t *data, size_t len);

/* Validate and mount an in-memory or XIP-mapped C2GF volume. */
bool     flash_fs_init(const void *base_ptr, size_t max_bytes);
void     flash_fs_unmount(void);
bool     flash_fs_is_valid(void);
const char *flash_fs_label(void);
uint32_t flash_fs_file_count(void);
uint32_t flash_fs_total_bytes(void);

/* Case-insensitive file lookup, read, and directory listing */
const flash_fs_entry_t *flash_fs_find(const char *path);
int32_t flash_fs_read_file(const char *path, uint8_t *dst, size_t max_len);
int32_t flash_fs_read_at(const flash_fs_entry_t *entry, uint32_t offset,
                         uint8_t *dst, size_t len);
int32_t flash_fs_list_dir(const char *dir_path, hal_dirent_t *out, size_t max_entries);

#endif /* COCO2GO_FLASH_FS_H */
