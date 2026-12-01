/*
 * CoCo2Go — RP2350 Dual-Role TinyUSB Driver (PC CDC/picotool <-> USB-C HID Keyboard Host)
 *
 * - Device Mode: Standard Raspberry Pi Pico CDC serial (VID=0x2E8A, PID=0x0009) +
 *   RPI_RESET vendor interface (0xFF/0x00/0x01) so `picotool load -f` and `screen`
 *   serial typing keep working seamlessly when plugged into a Mac/PC.
 * - Host Mode: TinyUSB HID Host (`tuh_hid`) with Hub support for external USB-C
 *   keyboards (auto-engaged on battery when no VBUS is detected, or after 2.5 s
 *   without PC host enumeration for 5V OTG Y-splitter setups, or via [MENU]).
 */
#include "hal_system.h"

#include <string.h>
#include "hardware/structs/usb.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/mutex.h"
#include "pico/stdio/driver.h"
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "tusb.h"
#include "device/usbd_pvt.h"

/* ================= USB Device Descriptors (CDC + picotool RPI_RESET) ================= */

#define USBD_VID                  0x2E8Au /* Raspberry Pi */
#define USBD_PID                  0x0009u /* Pico SDK RP2350 CDC */
#define USBD_ITF_CDC              0u      /* Uses interfaces 0 & 1 */
#define USBD_ITF_RPI_RESET        2u      /* picotool reset vendor interface */
#define USBD_ITF_MAX              3u

#define USBD_CDC_EP_CMD           0x81u
#define USBD_CDC_EP_OUT           0x02u
#define USBD_CDC_EP_IN            0x82u

#define USBD_STR_0                0u
#define USBD_STR_MANUF            1u
#define USBD_STR_PRODUCT          2u
#define USBD_STR_SERIAL           3u
#define USBD_STR_CDC              4u
#define USBD_STR_RESET            5u

#define RPI_RESET_SUBCLASS        0x00u
#define RPI_RESET_PROTOCOL        0x01u
#define RPI_RESET_REQ_BOOTSEL     0x01u
#define RPI_RESET_REQ_FLASH       0x02u

#define TUD_RPI_RESET_DESC_LEN    9u
#define USBD_DESC_LEN             (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_RPI_RESET_DESC_LEN)

static const tusb_desc_device_t s_desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200u,
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USBD_VID,
    .idProduct          = USBD_PID,
    .bcdDevice          = 0x0100u,
    .iManufacturer      = USBD_STR_MANUF,
    .iProduct           = USBD_STR_PRODUCT,
    .iSerialNumber      = USBD_STR_SERIAL,
    .bNumConfigurations = 1u,
};

static const uint8_t s_desc_cfg[USBD_DESC_LEN] = {
    TUD_CONFIG_DESCRIPTOR(1, USBD_ITF_MAX, USBD_STR_0, USBD_DESC_LEN, 0, 250),
    TUD_CDC_DESCRIPTOR(USBD_ITF_CDC, USBD_STR_CDC, USBD_CDC_EP_CMD, 8,
                       USBD_CDC_EP_OUT, USBD_CDC_EP_IN, 64),
    /* Standard Pico SDK picotool reset interface (class 0xFF, subclass 0x00, proto 0x01) */
    9, TUSB_DESC_INTERFACE, USBD_ITF_RPI_RESET, 0, 0,
    TUSB_CLASS_VENDOR_SPECIFIC, RPI_RESET_SUBCLASS, RPI_RESET_PROTOCOL, USBD_STR_RESET,
};

static char s_serial_str[PICO_UNIQUE_BOARD_ID_SIZE_BYTES * 2 + 1];

static const char *const s_desc_str[] = {
    [USBD_STR_MANUF]   = "CoCo2Go",
    [USBD_STR_PRODUCT] = "CoCo2Go RP2350",
    [USBD_STR_SERIAL]  = s_serial_str,
    [USBD_STR_CDC]     = "CoCo2Go Serial",
    [USBD_STR_RESET]   = "Reset",
};

const uint8_t *tud_descriptor_device_cb(void) {
    return (const uint8_t *)&s_desc_device;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return s_desc_cfg;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    static uint16_t buf[32];
    uint8_t len = 0;

    if (index == 0u) {
        buf[1] = 0x0409u;
        len = 1u;
    } else {
        if (index == USBD_STR_SERIAL && s_serial_str[0] == '\0') {
            pico_get_unique_board_id_string(s_serial_str, sizeof(s_serial_str));
        }
        if (index >= sizeof(s_desc_str) / sizeof(s_desc_str[0]) || !s_desc_str[index]) {
            return NULL;
        }
        const char *str = s_desc_str[index];
        len = (uint8_t)strlen(str);
        if (len > 30u) len = 30u;
        for (uint8_t i = 0; i < len; i++) {
            buf[1u + i] = (uint8_t)str[i];
        }
    }
    buf[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2u * len + 2u));
    return buf;
}

/* ================= picotool Reset Class Driver ================= */

static uint8_t s_reset_itf_num = 0xFFu;

static void rpi_reset_init(void) {}
static void rpi_reset_reset(uint8_t rhport) { (void)rhport; s_reset_itf_num = 0xFFu; }

static uint16_t rpi_reset_open(uint8_t rhport, tusb_desc_interface_t const *itf_desc, uint16_t max_len) {
    (void)rhport;
    TU_VERIFY(itf_desc->bInterfaceClass == TUSB_CLASS_VENDOR_SPECIFIC &&
              itf_desc->bInterfaceSubClass == RPI_RESET_SUBCLASS &&
              itf_desc->bInterfaceProtocol == RPI_RESET_PROTOCOL, 0);
    TU_VERIFY(max_len >= sizeof(tusb_desc_interface_t), 0);
    s_reset_itf_num = itf_desc->bInterfaceNumber;
    return sizeof(tusb_desc_interface_t);
}

static bool rpi_reset_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *req) {
    (void)rhport;
    if (stage != CONTROL_STAGE_SETUP) return true;
    if (req->wIndex != s_reset_itf_num) return false;

    if (req->bRequest == RPI_RESET_REQ_BOOTSEL) {
        int gpio = -1;
        bool active_low = false;
        if (req->wValue & (1u << 8)) {
            active_low = (req->wValue & (1u << 7)) != 0;
            gpio = (int)(req->wValue >> 9u);
        }
        rom_reset_usb_boot_extra(gpio, (uint32_t)(req->wValue & 0x3u), active_low);
    } else if (req->bRequest == RPI_RESET_REQ_FLASH) {
        watchdog_reboot(0, 0, 10);
        return true;
    }
    return false;
}

static bool rpi_reset_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t result, uint32_t xferred) {
    (void)rhport; (void)ep_addr; (void)result; (void)xferred;
    return true;
}

static const usbd_class_driver_t s_rpi_reset_driver = {
#if CFG_TUSB_DEBUG >= 2
    .name             = "RPI_RESET",
#endif
    .init             = rpi_reset_init,
    .reset            = rpi_reset_reset,
    .open             = rpi_reset_open,
    .control_xfer_cb  = rpi_reset_control_xfer_cb,
    .xfer_cb          = rpi_reset_xfer_cb,
    .sof              = NULL,
};

usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count) {
    *driver_count = 1u;
    return &s_rpi_reset_driver;
}

/* Also support classic 1200-baud CDC touch to enter BOOTSEL */
void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *coding) {
    (void)itf;
    if (coding && coding->bit_rate == 1200u) {
        rom_reset_usb_boot_extra(-1, 0, false);
    }
}

/* ================= Dual-Role State & HID Report Ring Buffer ================= */

static volatile hal_usb_mode_t s_usb_mode      = HAL_USB_MODE_DEVICE;
static volatile bool           s_usb_inited    = false;
static volatile bool           s_manual_mode   = false;
static volatile uint8_t        s_kbd_count     = 0;
static uint64_t                s_auto_host_at  = 0;
static mutex_t                 s_usb_mutex;
static bool                    s_mutex_ready   = false;

/* Lock-free 16-slot SPSC ring buffer for 8-byte USB HID boot keyboard reports */
#define HID_Q_MASK 15u
static uint8_t           s_hid_q[16][8];
static volatile uint32_t s_hid_head = 0;
static volatile uint32_t s_hid_tail = 0;

static void push_hid_report(const uint8_t report[8]) {
    uint32_t next = (s_hid_tail + 1u) & HID_Q_MASK;
    if (next == s_hid_head) {
        /* Drop oldest report if full */
        s_hid_head = (s_hid_head + 1u) & HID_Q_MASK;
    }
    memcpy(s_hid_q[s_hid_tail], report, 8u);
    __dmb();
    s_hid_tail = next;
}

bool hal_usb_pop_hid_report(uint8_t out_report[8]) {
    if (s_hid_head == s_hid_tail) return false;
    memcpy(out_report, s_hid_q[s_hid_head], 8u);
    __dmb();
    s_hid_head = (s_hid_head + 1u) & HID_Q_MASK;
    return true;
}

/* ================= TinyUSB Host HID Keyboard Callbacks ================= */

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *desc_report, uint16_t desc_len) {
    (void)desc_report;
    (void)desc_len;
    if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD) {
        /* Ensure boot protocol so reports are standard 8-byte [mod, resv, k0..k5] */
        if (tuh_hid_get_protocol(dev_addr, instance) == HID_PROTOCOL_REPORT) {
            tuh_hid_set_protocol(dev_addr, instance, HID_PROTOCOL_BOOT);
        }
        if (tuh_hid_receive_report(dev_addr, instance)) {
            s_kbd_count++;
        }
    }
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
    if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD) {
        if (s_kbd_count > 0u) s_kbd_count--;
        uint8_t zeros[8] = {0};
        push_hid_report(zeros); /* Prevent stuck keys on unplug */
    }
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *report, uint16_t len) {
    if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD && len >= 8u) {
        push_hid_report(report);
    }
    tuh_hid_receive_report(dev_addr, instance);
}

/* ================= Lightweight CDC stdio Driver (Device Mode only) ================= */

static void coco_cdc_out_chars(const char *buf, int length) {
    if (!s_usb_inited || s_usb_mode != HAL_USB_MODE_DEVICE || !s_mutex_ready) return;
    /* Non-blocking try-lock so Core 0 printf never stalls emulation while Core 1 services USB */
    if (!mutex_try_enter(&s_usb_mutex, NULL)) return;
    if (s_usb_inited && s_usb_mode == HAL_USB_MODE_DEVICE && tud_cdc_connected()) {
        int left = length;
        const char *p = buf;
        while (left > 0) {
            uint32_t avail = tud_cdc_write_available();
            if (avail == 0u) {
                tud_cdc_write_flush();
                break;
            }
            uint32_t n = ((uint32_t)left < avail) ? (uint32_t)left : avail;
            uint32_t w = tud_cdc_write(p, n);
            p += w;
            left -= (int)w;
            if (w == 0u) break;
        }
        tud_cdc_write_flush();
    }
    mutex_exit(&s_usb_mutex);
}

static int coco_cdc_in_chars(char *buf, int length) {
    if (!s_usb_inited || s_usb_mode != HAL_USB_MODE_DEVICE || !s_mutex_ready) return PICO_ERROR_NO_DATA;
    if (!mutex_try_enter(&s_usb_mutex, NULL)) return PICO_ERROR_NO_DATA;
    int ret = PICO_ERROR_NO_DATA;
    if (s_usb_inited && s_usb_mode == HAL_USB_MODE_DEVICE && tud_cdc_available()) {
        ret = (int)tud_cdc_read(buf, (uint32_t)length);
    }
    mutex_exit(&s_usb_mutex);
    return ret;
}

static stdio_driver_t s_coco_cdc_stdio = {
    .out_chars = coco_cdc_out_chars,
    .in_chars  = coco_cdc_in_chars,
    .crlf_enabled = true,
};

/* ================= Role Initialization & Runtime Switching ================= */

static void start_role(hal_usb_mode_t mode) {
    if (s_usb_inited) {
        if (s_usb_mode == HAL_USB_MODE_DEVICE) {
            tud_deinit(0);
        } else {
            tuh_deinit(0);
        }
        s_usb_inited = false;
        s_kbd_count = 0;
        uint8_t zeros[8] = {0};
        push_hid_report(zeros);
        sleep_ms(10);
    }

    s_usb_mode = mode;
    tusb_rhport_init_t rh = {
        .role  = (mode == HAL_USB_MODE_HOST) ? TUSB_ROLE_HOST : TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL,
    };
    tusb_rhport_init(0, &rh);
    s_usb_inited = true;
}

bool hal_battery_is_vbus_present(void) {
    /* On RP2350, TinyUSB DCD forces VBUS_DETECT=1, so use live USB host mount state
     * (true when enumerated by a PC/Mac, false when running standalone on battery/OTG). */
    return s_usb_inited && (s_usb_mode == HAL_USB_MODE_DEVICE) && tud_mounted();
}

void hal_usb_init(void) {
    mutex_init(&s_usb_mutex);
    s_mutex_ready = true;
    stdio_set_driver_enabled(&s_coco_cdc_stdio, true);
    s_manual_mode = false;

    mutex_enter_blocking(&s_usb_mutex);
    /* Always probe Device mode first so a connected Mac/PC enumerates CDC + picotool
     * within ~200ms. On battery (or a 5V OTG Y-splitter without a PC), no PC mounts
     * within 2.5s and hal_usb_service() automatically switches to USB-C Keyboard Host! */
    start_role(HAL_USB_MODE_DEVICE);
    s_auto_host_at = time_us_64() + 2500000ULL;
    mutex_exit(&s_usb_mutex);
}

void hal_usb_set_mode(hal_usb_mode_t mode) {
    if (!s_mutex_ready) return;
    mutex_enter_blocking(&s_usb_mutex);
    s_manual_mode = true;
    s_auto_host_at = 0;
    if (!s_usb_inited || s_usb_mode != mode) {
        start_role(mode);
    }
    mutex_exit(&s_usb_mutex);
}

hal_usb_mode_t hal_usb_get_mode(void) {
    return s_usb_mode;
}

bool hal_usb_kbd_connected(void) {
    return (s_usb_mode == HAL_USB_MODE_HOST) && (s_kbd_count > 0u);
}

void hal_usb_service(void) {
    if (!s_usb_inited || !s_mutex_ready) return;
    mutex_enter_blocking(&s_usb_mutex);

    if (s_usb_mode == HAL_USB_MODE_DEVICE) {
        tud_task();
        if (!s_manual_mode) {
            if (tud_mounted()) {
                /* PC host enumerated cleanly -> stay in Device mode for CDC & picotool */
                s_auto_host_at = 0;
            } else if (s_auto_host_at != 0 && time_us_64() >= s_auto_host_at) {
                /* No PC host enumerated within 2.5s (battery or OTG Y-splitter) -> Keyboard Host! */
                s_auto_host_at = 0;
                start_role(HAL_USB_MODE_HOST);
            }
        }
    } else {
        tuh_task();
    }

    mutex_exit(&s_usb_mutex);
}

int hal_serial_getchar_nonblock(void) {
    if (!s_usb_inited || s_usb_mode != HAL_USB_MODE_DEVICE || !s_mutex_ready) return -1;
    mutex_enter_blocking(&s_usb_mutex);
    int ret = -1;
    if (s_usb_inited && s_usb_mode == HAL_USB_MODE_DEVICE && tud_cdc_available()) {
        uint8_t ch = 0;
        if (tud_cdc_read(&ch, 1u) == 1u) {
            ret = (int)ch;
        }
    }
    mutex_exit(&s_usb_mutex);
    return ret;
}
