/*
 * CoCo2Go — Dual-Role TinyUSB Configuration for RP2350
 *
 * Enables BOTH USB Device (CDC serial + picotool reset interface) and
 * USB Host (HID boot-protocol keyboard + USB hub) on rhport 0 so CoCo2Go
 * can switch cleanly at runtime between PC mode and Battery/OTG Keyboard mode.
 */
#ifndef COCO2GO_TUSB_CONFIG_H
#define COCO2GO_TUSB_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CFG_TUSB_MCU
#define CFG_TUSB_MCU              OPT_MCU_RP2040
#endif

#define CFG_TUSB_OS               OPT_OS_PICO
#define CFG_TUSB_RHPORT0_MODE     (OPT_MODE_DEVICE | OPT_MODE_HOST)
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN        __attribute__((aligned(4)))

/* ================= USB Device Mode (PC Serial + picotool) ================= */
#define CFG_TUD_ENDPOINT0_SIZE    64
#define CFG_TUD_CDC               1
#define CFG_TUD_CDC_RX_BUFSIZE    256
#define CFG_TUD_CDC_TX_BUFSIZE    512
#define CFG_TUD_CDC_EP_BUFSIZE    64
#define CFG_TUD_MSC               0
#define CFG_TUD_HID               0
#define CFG_TUD_MIDI              0
#define CFG_TUD_VENDOR            0

/* ================= USB Host Mode (USB-C HID Keyboard + Hub) ================= */
#define CFG_TUH_ENUMERATION_BUFSIZE 256
#define CFG_TUH_HUB               1
#define CFG_TUH_CDC               0
#define CFG_TUH_HID               4
#define CFG_TUH_HID_EPIN_BUFSIZE  64
#define CFG_TUH_HID_EPOUT_BUFSIZE 64
#define CFG_TUH_MSC               0
#define CFG_TUH_VENDOR            0
#define CFG_TUH_DEVICE_MAX        (CFG_TUH_HUB ? 4 : 1)

#ifdef __cplusplus
}
#endif

#endif /* COCO2GO_TUSB_CONFIG_H */
