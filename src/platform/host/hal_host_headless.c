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

/* Virtual 240x320 (or 320x240 landscape = same 76,800 pixels!) RGB565 display buffer */
uint16_t g_host_fb[HAL_DISP_WIDTH * HAL_DISP_HEIGHT];
static hal_disp_rot_t    g_host_rot    = HAL_DISP_ROT_0;
static uint16_t          g_host_disp_w = HAL_DISP_WIDTH;
static uint16_t          g_host_disp_h = HAL_DISP_HEIGHT;
static hal_touch_state_t g_host_touch;
static uint64_t          g_host_fake_us = 0;

void hal_display_init(void) {
    g_host_rot    = HAL_DISP_ROT_0;
    g_host_disp_w = HAL_DISP_WIDTH;
    g_host_disp_h = HAL_DISP_HEIGHT;
    memset(g_host_fb, 0, sizeof(g_host_fb));
}

void hal_display_set_backlight(uint8_t percent) { (void)percent; }
void hal_display_wait_idle(void) {}

void hal_display_set_rotation(hal_disp_rot_t rot) {
    g_host_rot = rot;
    if (rot == HAL_DISP_ROT_90 || rot == HAL_DISP_ROT_270) {
        g_host_disp_w = 320u;
        g_host_disp_h = 240u;
    } else {
        g_host_disp_w = 240u;
        g_host_disp_h = 320u;
    }
}

hal_disp_rot_t hal_display_get_rotation(void) { return g_host_rot; }
uint16_t       hal_display_width(void)        { return g_host_disp_w; }
uint16_t       hal_display_height(void)       { return g_host_disp_h; }

void hal_display_blit_window(uint16_t x0, uint16_t y0,
                             uint16_t x1, uint16_t y1,
                             const uint16_t *pixels, bool wait) {
    (void)wait;
    if (x1 >= g_host_disp_w) x1 = (uint16_t)(g_host_disp_w - 1u);
    if (y1 >= g_host_disp_h) y1 = (uint16_t)(g_host_disp_h - 1u);
    uint16_t w = (uint16_t)(x1 - x0 + 1u);
    for (uint16_t y = y0; y <= y1; y++) {
        memcpy(&g_host_fb[y * g_host_disp_w + x0],
               &pixels[(y - y0) * w],
               w * sizeof(uint16_t));
    }
}

void hal_display_fill_rect(uint16_t x0, uint16_t y0,
                           uint16_t w, uint16_t h,
                           uint16_t color) {
    for (uint16_t y = y0; y < y0 + h && y < g_host_disp_h; y++) {
        for (uint16_t x = x0; x < x0 + w && x < g_host_disp_w; x++) {
            g_host_fb[y * g_host_disp_w + x] = color;
        }
    }
}

/* Touch HAL */
hal_touch_ic_t hal_touch_init(void) {
    memset(&g_host_touch, 0, sizeof(g_host_touch));
    return HAL_TOUCH_IC_HOST;
}

hal_touch_ic_t hal_touch_detected_ic(void) { return HAL_TOUCH_IC_HOST; }
void hal_touch_set_rotation(uint8_t rot) { (void)rot; }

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

/* Battery & Dual-Role USB stubs for host unit tests */
static hal_usb_mode_t g_host_usb_mode = HAL_USB_MODE_DEVICE;
uint16_t hal_battery_voltage_mv(void) { return 4100u; }
uint8_t  hal_battery_percent(void)    { return 90u; }
bool     hal_battery_is_vbus_present(void) { return true; }
void     hal_battery_poll_button(void) {}
void     hal_battery_power_off(void) {}
void     hal_usb_init(void) {}
void     hal_usb_service(void) {}
void     hal_usb_set_mode(hal_usb_mode_t mode) { g_host_usb_mode = mode; }
hal_usb_mode_t hal_usb_get_mode(void) { return g_host_usb_mode; }
bool     hal_usb_kbd_connected(void)  { return false; }
bool     hal_usb_pop_hid_report(uint8_t out_report[8]) { (void)out_report; return false; }

/* IMU stubs for host unit tests */
bool     hal_imu_init(void)       { return false; }
bool     hal_imu_is_present(void) { return false; }
bool     hal_imu_read(hal_imu_sample_t *out) { if (out) memset(out, 0, sizeof(*out)); return false; }
