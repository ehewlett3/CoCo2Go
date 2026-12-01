/*
 * CoCo2Go — Storage Hardware Abstraction Layer (FatFs on Pico, POSIX on Host)
 */
#ifndef COCO2GO_HAL_STORAGE_H
#define COCO2GO_HAL_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct hal_file hal_file_t;

typedef struct {
    char     name[64];
    uint32_t size;
    bool     is_dir;
} hal_dirent_t;

bool hal_storage_mount(void);
void hal_storage_unmount(void);
bool hal_storage_is_mounted(void);

/* Read an entire file into dst (up to max_len). Returns bytes read, or -1 on error. */
int32_t hal_storage_read_file(const char *path, uint8_t *dst, size_t max_len);

/* Streamed random-access file operations (used by FDC .DSK and .CAS) */
hal_file_t *hal_storage_open(const char *path, bool write_access);
void        hal_storage_close(hal_file_t *f);
int32_t     hal_storage_read_at(hal_file_t *f, uint32_t offset, uint8_t *dst, size_t len);
int32_t     hal_storage_write_at(hal_file_t *f, uint32_t offset, const uint8_t *src, size_t len);
uint32_t    hal_storage_size(hal_file_t *f);

/* List directory entries into out[0..max_entries-1]. Returns entry count or -1. */
int32_t hal_storage_list_dir(const char *dir_path, hal_dirent_t *out, size_t max_entries);

#endif /* COCO2GO_HAL_STORAGE_H */
