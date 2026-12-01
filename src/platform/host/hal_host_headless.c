/*
 * CoCo2Go — Native Host (macOS/Linux) Headless HAL for Unit & E2E Tests
 */
#include "hal_audio.h"
#include "hal_display.h"
#include "hal_storage.h"
#include "hal_system.h"
#include "hal_touch.h"
#include "flash_fs.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>

/* Virtual 240x320 RGB565 display buffer for host verification */
uint16_t g_host_fb[HAL_DISP_WIDTH * HAL_DISP_HEIGHT];
static hal_touch_state_t g_host_touch;
static uint64_t g_host_fake_us = 0;

void hal_display_init(void) {
    memset(g_host_fb, 0, sizeof(g_host_fb));
}

void hal_display_set_backlight(uint8_t percent) { (void)percent; }
void hal_display_wait_idle(void) {}

void hal_display_blit_window(uint16_t x0, uint16_t y0,
                             uint16_t x1, uint16_t y1,
                             const uint16_t *pixels, bool wait) {
    (void)wait;
    if (x1 >= HAL_DISP_WIDTH)  x1 = HAL_DISP_WIDTH - 1;
    if (y1 >= HAL_DISP_HEIGHT) y1 = HAL_DISP_HEIGHT - 1;
    uint16_t w = (uint16_t)(x1 - x0 + 1);
    for (uint16_t y = y0; y <= y1; y++) {
        memcpy(&g_host_fb[y * HAL_DISP_WIDTH + x0],
               &pixels[(y - y0) * w],
               w * sizeof(uint16_t));
    }
}

void hal_display_fill_rect(uint16_t x0, uint16_t y0,
                           uint16_t w, uint16_t h,
                           uint16_t color) {
    for (uint16_t y = y0; y < y0 + h && y < HAL_DISP_HEIGHT; y++) {
        for (uint16_t x = x0; x < x0 + w && x < HAL_DISP_WIDTH; x++) {
            g_host_fb[y * HAL_DISP_WIDTH + x] = color;
        }
    }
}

/* Touch HAL */
hal_touch_ic_t hal_touch_init(void) {
    memset(&g_host_touch, 0, sizeof(g_host_touch));
    return HAL_TOUCH_IC_HOST;
}

hal_touch_ic_t hal_touch_detected_ic(void) { return HAL_TOUCH_IC_HOST; }

bool hal_touch_poll(hal_touch_state_t *out) {
    *out = g_host_touch;
    return out->count > 0;
}

void host_hal_set_touch(const hal_touch_state_t *ts) {
    g_host_touch = *ts;
}

/* Audio HAL (no-op sink for headless tests) */
void hal_audio_init(uint32_t sample_rate_hz) { (void)sample_rate_hz; }
void hal_audio_push_samples(const int16_t *mono_samples, size_t count) {
    (void)mono_samples; (void)count;
}
void hal_audio_service(void) {}
uint32_t hal_audio_buffered_samples(void) { return 0; }

/* Storage HAL (POSIX filesystem relative to configurable root, plus optional FlashFS fallback) */
struct hal_file {
    FILE                   *fp;
    const flash_fs_entry_t *flash_entry;
    bool                    is_flash;
    uint32_t                size;
};

static char g_storage_root[256] = ".";
static bool g_mounted = false;

void host_hal_set_storage_root(const char *root) {
    snprintf(g_storage_root, sizeof(g_storage_root), "%s", root);
}

static void resolve_path(const char *path, char *out, size_t sz) {
    if (path[0] == '/') {
        snprintf(out, sz, "%s%s", g_storage_root, path);
    } else {
        snprintf(out, sz, "%s/%s", g_storage_root, path);
    }
}

bool hal_storage_mount(void) { g_mounted = true; return true; }
void hal_storage_unmount(void) { g_mounted = false; }
bool hal_storage_is_mounted(void) { return g_mounted || flash_fs_is_valid(); }

int32_t hal_storage_read_file(const char *path, uint8_t *dst, size_t max_len) {
    char full[512];
    resolve_path(path, full, sizeof(full));
    FILE *fp = fopen(full, "rb");
    if (fp) {
        size_t n = fread(dst, 1, max_len, fp);
        fclose(fp);
        return (int32_t)n;
    }
    if (flash_fs_is_valid()) {
        return flash_fs_read_file(path, dst, max_len);
    }
    return -1;
}

hal_file_t *hal_storage_open(const char *path, bool write_access) {
    char full[512];
    resolve_path(path, full, sizeof(full));
    FILE *fp = fopen(full, write_access ? "r+b" : "rb");
    if (fp) {
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        hal_file_t *f = (hal_file_t *)calloc(1, sizeof(hal_file_t));
        if (!f) { fclose(fp); return NULL; }
        f->fp = fp;
        f->size = (sz > 0) ? (uint32_t)sz : 0u;
        return f;
    }
    if (!write_access && flash_fs_is_valid()) {
        const flash_fs_entry_t *e = flash_fs_find(path);
        if (e) {
            hal_file_t *f = (hal_file_t *)calloc(1, sizeof(hal_file_t));
            if (!f) return NULL;
            f->is_flash = true;
            f->flash_entry = e;
            f->size = e->size;
            return f;
        }
    }
    return NULL;
}

void hal_storage_close(hal_file_t *f) {
    if (!f) return;
    if (f->fp) fclose(f->fp);
    free(f);
}

int32_t hal_storage_read_at(hal_file_t *f, uint32_t offset, uint8_t *dst, size_t len) {
    if (!f) return -1;
    if (f->is_flash) return flash_fs_read_at(f->flash_entry, offset, dst, len);
    if (!f->fp) return -1;
    if (fseek(f->fp, (long)offset, SEEK_SET) != 0) return -1;
    return (int32_t)fread(dst, 1, len, f->fp);
}

int32_t hal_storage_write_at(hal_file_t *f, uint32_t offset, const uint8_t *src, size_t len) {
    if (!f || f->is_flash || !f->fp) return -1;
    if (fseek(f->fp, (long)offset, SEEK_SET) != 0) return -1;
    size_t w = fwrite(src, 1, len, f->fp);
    fflush(f->fp);
    return (int32_t)w;
}

uint32_t hal_storage_size(hal_file_t *f) { return f ? f->size : 0u; }

int32_t hal_storage_list_dir(const char *dir_path, hal_dirent_t *out, size_t max_entries) {
    int32_t n = 0;
    bool ok = false;
    char full[512];
    resolve_path(dir_path, full, sizeof(full));
    DIR *d = opendir(full);
    if (d) {
        ok = true;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && (size_t)n < max_entries) {
            if (ent->d_name[0] == '.') continue;
            snprintf(out[n].name, sizeof(out[n].name), "%s", ent->d_name);
            out[n].size = 0;
            out[n].is_dir = false;
            n++;
        }
        closedir(d);
    }
    if (flash_fs_is_valid() && (size_t)n < max_entries) {
        int32_t fn = flash_fs_list_dir(dir_path, &out[n], max_entries - (size_t)n);
        if (fn >= 0) {
            ok = true;
            n += fn;
        }
    }
    return ok ? n : -1;
}

/* System HAL */
void hal_system_init(void) {}
uint64_t hal_time_us(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec + g_host_fake_us;
}
void hal_sleep_us(uint64_t us) { g_host_fake_us += us; }
void hal_sleep_ms(uint32_t ms) { g_host_fake_us += (uint64_t)ms * 1000ULL; }
void hal_launch_core1(void (*entry)(void)) { (void)entry; }
int  hal_serial_getchar_nonblock(void) { return -1; }
