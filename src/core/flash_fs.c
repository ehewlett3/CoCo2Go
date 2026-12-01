#include "flash_fs.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const uint8_t          *s_base       = NULL;
static const flash_fs_entry_t *s_entries    = NULL;
static uint32_t                s_file_count = 0;
static uint32_t                s_total_size = 0;
static char                    s_label[44]  = {0};
static bool                    s_valid      = false;

uint32_t flash_fs_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static int ascii_casecmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = tolower((unsigned char)*a++);
        int cb = tolower((unsigned char)*b++);
        if (ca != cb) return ca - cb;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int ascii_ncasecmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb || ca == 0) return ca - cb;
    }
    return 0;
}

/* Strip leading '/' for canonical comparison */
static const char *skip_leading_slash(const char *p) {
    while (p && *p == '/') p++;
    return p ? p : "";
}

void flash_fs_unmount(void) {
    s_base = NULL;
    s_entries = NULL;
    s_file_count = 0;
    s_total_size = 0;
    s_label[0] = '\0';
    s_valid = false;
}

bool flash_fs_init(const void *base_ptr, size_t max_bytes) {
    flash_fs_unmount();
    if (!base_ptr || max_bytes < sizeof(flash_fs_header_t)) {
        return false;
    }

    const uint8_t *raw = (const uint8_t *)base_ptr;
    uint32_t magic      = rd_le32(raw + 0);
    uint32_t version    = rd_le32(raw + 4);
    uint32_t file_count = rd_le32(raw + 8);
    uint32_t total_size = rd_le32(raw + 12);
    uint32_t stored_crc = rd_le32(raw + 16);

    if (magic != COCO_FLASH_FS_MAGIC || version != COCO_FLASH_FS_VERSION) {
        return false;
    }
    if (file_count > COCO_FLASH_FS_MAX_FILES) {
        return false;
    }
    size_t min_size = sizeof(flash_fs_header_t) + (size_t)file_count * sizeof(flash_fs_entry_t);
    if (total_size < min_size || total_size > max_bytes) {
        printf("[flash_fs] Invalid size=%lu (min=%zu max=%zu)\n",
               (unsigned long)total_size, min_size, max_bytes);
        return false;
    }

    uint32_t calc_crc = flash_fs_crc32(raw + 20u, (size_t)(total_size - 20u));
    if (calc_crc != stored_crc) {
        printf("[flash_fs] CRC32 mismatch (got 0x%08lX, expected 0x%08lX)\n",
               (unsigned long)calc_crc, (unsigned long)stored_crc);
        return false;
    }

    const flash_fs_entry_t *entries = (const flash_fs_entry_t *)(raw + sizeof(flash_fs_header_t));
    for (uint32_t i = 0; i < file_count; i++) {
        uint32_t off = entries[i].offset;
        uint32_t sz  = entries[i].size;
        if (off < min_size || off > total_size || sz > total_size - off) {
            printf("[flash_fs] Entry %lu out of bounds\n", (unsigned long)i);
            return false;
        }
    }

    s_base       = raw;
    s_entries    = entries;
    s_file_count = file_count;
    s_total_size = total_size;
    memcpy(s_label, raw + 20u, sizeof(s_label) - 1u);
    s_label[sizeof(s_label) - 1u] = '\0';
    s_valid = true;

    printf("[flash_fs] Mounted '%s' (%lu files, %lu bytes)\n",
           s_label[0] ? s_label : "Flash Media",
           (unsigned long)s_file_count, (unsigned long)s_total_size);
    return true;
}

bool flash_fs_is_valid(void) { return s_valid; }
const char *flash_fs_label(void) { return s_label; }
uint32_t flash_fs_file_count(void) { return s_file_count; }
uint32_t flash_fs_total_bytes(void) { return s_total_size; }

const flash_fs_entry_t *flash_fs_find(const char *path) {
    if (!s_valid || !path) return NULL;
    const char *want = skip_leading_slash(path);
    for (uint32_t i = 0; i < s_file_count; i++) {
        const char *cand = skip_leading_slash(s_entries[i].path);
        if (ascii_casecmp(want, cand) == 0) {
            return &s_entries[i];
        }
    }
    return NULL;
}

int32_t flash_fs_read_file(const char *path, uint8_t *dst, size_t max_len) {
    const flash_fs_entry_t *e = flash_fs_find(path);
    if (!e || !dst) return -1;
    size_t n = (e->size < max_len) ? (size_t)e->size : max_len;
    memcpy(dst, s_base + e->offset, n);
    return (int32_t)n;
}

int32_t flash_fs_read_at(const flash_fs_entry_t *entry, uint32_t offset,
                         uint8_t *dst, size_t len) {
    if (!s_valid || !entry || !dst) return -1;
    if (offset >= entry->size) return 0;
    size_t avail = (size_t)(entry->size - offset);
    size_t n = (len < avail) ? len : avail;
    memcpy(dst, s_base + entry->offset + offset, n);
    return (int32_t)n;
}

int32_t flash_fs_list_dir(const char *dir_path, hal_dirent_t *out, size_t max_entries) {
    if (!s_valid || !dir_path || !out || max_entries == 0) return -1;

    /* Normalize directory prefix (strip leading & trailing '/') */
    const char *d = skip_leading_slash(dir_path);
    size_t dlen = strlen(d);
    while (dlen > 0 && d[dlen - 1] == '/') dlen--;

    int32_t count = 0;
    for (uint32_t i = 0; i < s_file_count && (size_t)count < max_entries; i++) {
        const char *p = skip_leading_slash(s_entries[i].path);
        const char *rel = p;
        if (dlen > 0) {
            if (ascii_ncasecmp(p, d, dlen) != 0 || p[dlen] != '/') {
                continue;
            }
            rel = p + dlen + 1;
        }
        /* Direct children only (skip nested subdirectories) */
        if (rel[0] == '\0' || strchr(rel, '/') != NULL) {
            continue;
        }
        snprintf(out[count].name, sizeof(out[count].name), "%.63s", rel);
        out[count].size   = s_entries[i].size;
        out[count].is_dir = false;
        count++;
    }
    return count;
}
