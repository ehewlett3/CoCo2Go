/*
 * CoCo2Go — System Timing, Multicore, Battery Management & Dual-Role USB HAL
 */
#ifndef COCO2GO_HAL_SYSTEM_H
#define COCO2GO_HAL_SYSTEM_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    HAL_USB_MODE_DEVICE = 0, /* PC USB CDC Serial + picotool auto-reset */
    HAL_USB_MODE_HOST   = 1  /* USB-C HID Keyboard Host (Battery / OTG mode) */
} hal_usb_mode_t;

void     hal_system_init(void);
uint64_t hal_time_us(void);
void     hal_sleep_us(uint64_t us);
void     hal_sleep_ms(uint32_t ms);

/* Launch worker function on RP2350 Core 1 (no-op on single-threaded host tests) */
void     hal_launch_core1(void (*entry)(void));

/* Non-blocking debug serial character read (-1 if none available) */
int      hal_serial_getchar_nonblock(void);

/* Battery power management (Waveshare MX1.25 3.7V LiPo latch, button & ADC) */
uint16_t hal_battery_voltage_mv(void);
uint8_t  hal_battery_percent(void);
bool     hal_battery_is_vbus_present(void);
void     hal_battery_poll_button(void);
void     hal_battery_power_off(void);

/* Dual-role USB (PC Device mode <-> USB-C HID Keyboard Host mode) */
void           hal_usb_init(void);
void           hal_usb_service(void);
void           hal_usb_set_mode(hal_usb_mode_t mode);
hal_usb_mode_t hal_usb_get_mode(void);
bool           hal_usb_kbd_connected(void);

/* Pop next 8-byte USB HID boot keyboard report [mod, resv, k0..k5]. Returns true if popped. */
bool           hal_usb_pop_hid_report(uint8_t out_report[8]);

/* Onboard QMI8658 6-axis IMU (I2C1 0x6B) for auto-landscape orientation */
typedef struct {
    bool    present;
    int16_t acc_x;  /* +-4g scale (1g ~= 8192 LSB) */
    int16_t acc_y;
    int16_t acc_z;
    int16_t gyr_x;  /* +-512 dps */
    int16_t gyr_y;
    int16_t gyr_z;
} hal_imu_sample_t;

bool hal_imu_init(void);
bool hal_imu_is_present(void);
bool hal_imu_read(hal_imu_sample_t *out);

#endif /* COCO2GO_HAL_SYSTEM_H */
