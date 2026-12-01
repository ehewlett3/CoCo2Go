/*
 * CoCo2Go — RP2350 QMI8658 6-Axis IMU HAL (Shared I2C1 @ 0x6B)
 *
 * Register init matches official Waveshare RP2350-Touch-LCD-2.8 bsp_qmi8658.c:
 *   - WHO_AM_I (0x00) == 0x05
 *   - Accel: +-4g @ 250 Hz (1g ~= 8192 LSB)
 *   - Gyro:  +-512 dps @ 250 Hz
 */
#include "hal_system.h"
#include "board_pins.h"

#include <stdio.h>
#include <string.h>
#include "hardware/i2c.h"
#include "pico/stdlib.h"

#define QMI8658_REG_WHO_AM_I  0x00u
#define QMI8658_REG_CTRL1     0x02u
#define QMI8658_REG_CTRL2     0x03u
#define QMI8658_REG_CTRL3     0x04u
#define QMI8658_REG_CTRL7     0x08u
#define QMI8658_REG_STATUS0   0x2Eu
#define QMI8658_REG_AX_L      0x35u
#define QMI8658_REG_RESET     0x60u

static uint8_t s_imu_addr    = 0u;
static bool    s_imu_present = false;

static bool imu_write_reg(uint8_t addr, uint8_t reg, uint8_t val) {
    uint8_t buf[2] = { reg, val };
    return i2c_write_timeout_us(BOARD_I2C_INST, addr, buf, 2, false, 8000) == 2;
}

static bool imu_read_regs(uint8_t addr, uint8_t reg, uint8_t *dst, size_t len) {
    if (i2c_write_timeout_us(BOARD_I2C_INST, addr, &reg, 1, true, 8000) != 1) return false;
    return i2c_read_timeout_us(BOARD_I2C_INST, addr, dst, len, false, 12000) == (int)len;
}

bool hal_imu_init(void) {
    s_imu_present = false;
    s_imu_addr = 0u;

    static const uint8_t addrs[2] = { BOARD_QMI8658_ADDR, BOARD_QMI8658_ADDR_ALT };
    for (int i = 0; i < 2; i++) {
        uint8_t id = 0;
        if (imu_read_regs(addrs[i], QMI8658_REG_WHO_AM_I, &id, 1) && id == 0x05u) {
            s_imu_addr = addrs[i];
            break;
        }
    }
    if (s_imu_addr == 0u) {
        printf("[imu] QMI8658 not found on I2C1\n");
        return false;
    }

    (void)imu_write_reg(s_imu_addr, QMI8658_REG_RESET, 0xB0u);
    sleep_ms(10);
    (void)imu_write_reg(s_imu_addr, QMI8658_REG_CTRL1, 0x40u); /* Address auto-increment */
    (void)imu_write_reg(s_imu_addr, QMI8658_REG_CTRL7, 0x03u); /* Enable Accel + Gyro */
    (void)imu_write_reg(s_imu_addr, QMI8658_REG_CTRL2, 0x95u); /* Accel +-4g, 250 Hz */
    (void)imu_write_reg(s_imu_addr, QMI8658_REG_CTRL3, 0xD5u); /* Gyro +-512 dps, 250 Hz */
    sleep_ms(20);

    s_imu_present = true;
    printf("[imu] Detected QMI8658 at I2C 0x%02X\n", s_imu_addr);
    return true;
}

bool hal_imu_is_present(void) {
    return s_imu_present;
}

bool hal_imu_read(hal_imu_sample_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!s_imu_present) return false;

    uint8_t status = 0;
    if (!imu_read_regs(s_imu_addr, QMI8658_REG_STATUS0, &status, 1)) return false;
    if ((status & 0x03u) == 0u) return false;

    uint8_t raw[12] = {0};
    if (!imu_read_regs(s_imu_addr, QMI8658_REG_AX_L, raw, sizeof(raw))) return false;

    out->present = true;
    out->acc_x = (int16_t)((uint16_t)raw[0]  | ((uint16_t)raw[1]  << 8));
    out->acc_y = (int16_t)((uint16_t)raw[2]  | ((uint16_t)raw[3]  << 8));
    out->acc_z = (int16_t)((uint16_t)raw[4]  | ((uint16_t)raw[5]  << 8));
    out->gyr_x = (int16_t)((uint16_t)raw[6]  | ((uint16_t)raw[7]  << 8));
    out->gyr_y = (int16_t)((uint16_t)raw[8]  | ((uint16_t)raw[9]  << 8));
    out->gyr_z = (int16_t)((uint16_t)raw[10] | ((uint16_t)raw[11] << 8));
    return true;
}
