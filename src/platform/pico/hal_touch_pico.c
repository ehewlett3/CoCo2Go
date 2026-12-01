/*
 * CoCo2Go — RP2350 Capacitive Multi-Touch HAL (Auto-Probes CST328 V1 & CST3530 V2)
 *
 * Verified pins on Waveshare RP2350-Touch-LCD-2.8 (both V1 and V2):
 *   I2C1: SDA=GP6, SCL=GP7 @ 400 kHz
 *   TP_RST=GP17, TP_INT=GP18
 *   V1 CST328:  I2C 0x1A, 16-bit big-endian reg addressing, check code 0xCACA
 *   V2 CST3530: I2C 0x58, 32-bit big-endian reg addressing, end-read 0xD00002AB
 */
#include "hal_touch.h"
#include "board_pins.h"

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"

static hal_touch_ic_t    s_ic = HAL_TOUCH_IC_NONE;
static volatile bool     s_int_fired = false;
static hal_touch_state_t s_last_state;
static uint64_t          s_last_poll_us = 0;
static uint8_t           s_touch_rot = 0;

/* Timeout-safe I2C register helpers */
static bool i2c_write_reg16(uint8_t addr, uint16_t reg, const uint8_t *buf, size_t len) {
    uint8_t tmp[32];
    if (len + 2u > sizeof(tmp)) return false;
    tmp[0] = (uint8_t)(reg >> 8);
    tmp[1] = (uint8_t)(reg & 0xFFu);
    if (buf && len > 0) memcpy(tmp + 2, buf, len);
    int r = i2c_write_timeout_us(BOARD_I2C_INST, addr, tmp, len + 2u, false, 10000);
    return r == (int)(len + 2u);
}

static bool i2c_read_reg16(uint8_t addr, uint16_t reg, uint8_t *buf, size_t len) {
    uint8_t rbuf[2] = { (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFFu) };
    if (i2c_write_timeout_us(BOARD_I2C_INST, addr, rbuf, 2, true, 10000) != 2) return false;
    return i2c_read_timeout_us(BOARD_I2C_INST, addr, buf, len, false, 15000) == (int)len;
}

static bool i2c_write_reg32(uint8_t addr, uint32_t reg, const uint8_t *buf, size_t len) {
    uint8_t tmp[32];
    if (len + 4u > sizeof(tmp)) return false;
    tmp[0] = (uint8_t)(reg >> 24);
    tmp[1] = (uint8_t)(reg >> 16);
    tmp[2] = (uint8_t)(reg >> 8);
    tmp[3] = (uint8_t)(reg & 0xFFu);
    if (buf && len > 0) memcpy(tmp + 4, buf, len);
    int r = i2c_write_timeout_us(BOARD_I2C_INST, addr, tmp, len + 4u, false, 10000);
    return r == (int)(len + 4u);
}

static bool i2c_read_reg32(uint8_t addr, uint32_t reg, uint8_t *buf, size_t len) {
    uint8_t rbuf[4] = {
        (uint8_t)(reg >> 24), (uint8_t)(reg >> 16),
        (uint8_t)(reg >> 8),  (uint8_t)(reg & 0xFFu)
    };
    if (i2c_write_timeout_us(BOARD_I2C_INST, addr, rbuf, 4, true, 10000) != 4) return false;
    return i2c_read_timeout_us(BOARD_I2C_INST, addr, buf, len, false, 15000) == (int)len;
}

static void touch_gpio_isr(uint gpio, uint32_t events) {
    (void)events;
    if (gpio == BOARD_TP_INT_PIN) {
        s_int_fired = true;
    }
}

static bool probe_cst328(void) {
    uint8_t info[24] = {0};
    if (!i2c_write_reg16(BOARD_CST328_ADDR, 0xD101u, NULL, 0)) return false;
    bool ok = i2c_read_reg16(BOARD_CST328_ADDR, 0xD1F4u, info, sizeof(info));
    (void)i2c_write_reg16(BOARD_CST328_ADDR, 0xD109u, NULL, 0); /* Normal mode */
    if (!ok) return false;
    uint16_t check_code = (uint16_t)(((uint16_t)info[11] << 8) | info[10]);
    return (check_code == 0xCACAu);
}

static bool probe_cst3530(void) {
    uint8_t data[9] = {0};
    if (!i2c_read_reg32(BOARD_CST3530_ADDR, 0xD0070000u, data, sizeof(data))) return false;
    (void)i2c_write_reg32(BOARD_CST3530_ADDR, 0xD00002ABu, NULL, 0); /* End read */
    return true;
}

hal_touch_ic_t hal_touch_init(void) {
    memset(&s_last_state, 0, sizeof(s_last_state));
    s_ic = HAL_TOUCH_IC_NONE;
    s_int_fired = false;

    /* Shared I2C1 bus init */
    i2c_init(BOARD_I2C_INST, BOARD_I2C_FREQ_HZ);
    gpio_set_function(BOARD_I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(BOARD_I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(BOARD_I2C_SDA_PIN);
    gpio_pull_up(BOARD_I2C_SCL_PIN);

    /* Hardware reset touch IC */
    gpio_init(BOARD_TP_RST_PIN);
    gpio_set_dir(BOARD_TP_RST_PIN, GPIO_OUT);
    gpio_put(BOARD_TP_RST_PIN, 0);
    sleep_ms(10);
    gpio_put(BOARD_TP_RST_PIN, 1);
    sleep_ms(60);

    /* Auto-detect V1 CST328 vs V2 CST3530 */
    if (probe_cst3530()) {
        s_ic = HAL_TOUCH_IC_CST3530;
        printf("[touch] Detected V2 CST3530 at I2C 0x%02X\n", BOARD_CST3530_ADDR);
    } else if (probe_cst328()) {
        s_ic = HAL_TOUCH_IC_CST328;
        printf("[touch] Detected V1 CST328 at I2C 0x%02X\n", BOARD_CST328_ADDR);
    } else {
        /* Fallback: probe raw ACK at 0x1A or 0x58 */
        uint8_t dummy = 0;
        if (i2c_read_timeout_us(BOARD_I2C_INST, BOARD_CST328_ADDR, &dummy, 1, false, 5000) >= 0) {
            s_ic = HAL_TOUCH_IC_CST328;
            printf("[touch] Fallback V1 CST328 at I2C 0x%02X\n", BOARD_CST328_ADDR);
        } else if (i2c_read_timeout_us(BOARD_I2C_INST, BOARD_CST3530_ADDR, &dummy, 1, false, 5000) >= 0) {
            s_ic = HAL_TOUCH_IC_CST3530;
            printf("[touch] Fallback V2 CST3530 at I2C 0x%02X\n", BOARD_CST3530_ADDR);
        } else {
            printf("[touch] WARNING: No touch controller detected on I2C1\n");
        }
    }

    gpio_init(BOARD_TP_INT_PIN);
    gpio_set_dir(BOARD_TP_INT_PIN, GPIO_IN);
    gpio_pull_up(BOARD_TP_INT_PIN);
    gpio_set_irq_enabled_with_callback(BOARD_TP_INT_PIN, GPIO_IRQ_EDGE_FALL, true, touch_gpio_isr);

    return s_ic;
}

hal_touch_ic_t hal_touch_detected_ic(void) {
    return s_ic;
}

void hal_touch_set_rotation(uint8_t rot) {
    s_touch_rot = rot & 3u;
}

static void read_cst328(hal_touch_state_t *out) {
    uint8_t buf[28] = {0};
    out->count = 0;

    if (!i2c_read_reg16(BOARD_CST328_ADDR, 0xD005u, &buf[0], 1)) return;
    uint8_t points = (uint8_t)(buf[0] & 0x0Fu);
    if (points == 0) {
        return;
    }

    if (!i2c_read_reg16(BOARD_CST328_ADDR, 0xD000u, &buf[1], 27)) return;

    if (points > HAL_TOUCH_MAX_POINTS) points = HAL_TOUCH_MAX_POINTS;

    uint8_t valid = 0;
    for (uint8_t i = 0; i < points; i++) {
        uint8_t num = (i > 0) ? 2u : 0u;
        uint8_t id_stat = buf[i * 5u + 1u + num];
        if ((id_stat & 0x0Fu) != 0x06u) continue; /* Not actively pressed */

        uint16_t x = (uint16_t)(((uint16_t)buf[i * 5u + 2u + num] << 4) |
                                ((buf[i * 5u + 4u + num] & 0xF0u) >> 4));
        uint16_t y = (uint16_t)(((uint16_t)buf[i * 5u + 3u + num] << 4) |
                                (buf[i * 5u + 4u + num] & 0x0Fu));
        if (x >= 240u) x = 239u;
        if (y >= 320u) y = 319u;

        out->points[valid].id       = (uint8_t)(id_stat >> 4);
        out->points[valid].x        = x;
        out->points[valid].y        = y;
        out->points[valid].pressure = buf[i * 5u + 5u + num];
        valid++;
    }
    out->count = valid;
}

static void read_cst3530(hal_touch_state_t *out) {
    uint8_t buf[36] = {0};
    out->count = 0;

    if (!i2c_read_reg32(BOARD_CST3530_ADDR, 0xD0070000u, &buf[0], 9)) return;

    uint8_t cnt = (uint8_t)(buf[3] & 0x0Fu);
    if (cnt == 0 || (buf[8] & 0xF0u) == 0x00u) {
        (void)i2c_write_reg32(BOARD_CST3530_ADDR, 0xD00002ABu, NULL, 0);
        return;
    }

    if (cnt > HAL_TOUCH_MAX_POINTS) cnt = HAL_TOUCH_MAX_POINTS;
    if (cnt > 1u) {
        (void)i2c_read_reg32(BOARD_CST3530_ADDR, 0xD0070900u, &buf[9], (size_t)(cnt - 1u) * 5u);
    }
    (void)i2c_write_reg32(BOARD_CST3530_ADDR, 0xD00002ABu, NULL, 0);

    uint8_t valid = 0;
    for (uint8_t i = 0; i < cnt; i++) {
        uint8_t state = buf[i * 5u + 8u];
        uint8_t evt   = (uint8_t)(state >> 4); /* 1=Press, 2=Hold, 0=Lift */
        if (evt == 0) continue;

        uint16_t x = (uint16_t)(((uint16_t)(buf[i * 5u + 7u] & 0x0Fu) << 8) | buf[i * 5u + 4u]);
        uint16_t y = (uint16_t)(((uint16_t)(buf[i * 5u + 7u] & 0xF0u) << 4) | buf[i * 5u + 5u]);
        if (x >= 240u) x = 239u;
        if (y >= 320u) y = 319u;

        out->points[valid].id       = (uint8_t)(state & 0x0Fu);
        out->points[valid].x        = x;
        out->points[valid].y        = y;
        out->points[valid].pressure = buf[i * 5u + 6u];
        valid++;
    }
    out->count = valid;
}

bool hal_touch_poll(hal_touch_state_t *out) {
    if (s_ic == HAL_TOUCH_IC_NONE) {
        out->count = 0;
        return false;
    }

    uint64_t now = time_us_64();
    bool int_low = (gpio_get(BOARD_TP_INT_PIN) == 0);

    /*
     * Only query CST328/CST3530 when an interrupt event is signaled — querying
     * CST328 between reports can read points=0 and cause false lift/re-press chatter!
     */
    if (s_int_fired || int_low) {
        s_int_fired = false;
        s_last_poll_us = now;
        hal_touch_state_t cur;
        memset(&cur, 0, sizeof(cur));
        if (s_ic == HAL_TOUCH_IC_CST3530) {
            read_cst3530(&cur);
        } else {
            read_cst328(&cur);
        }
        s_last_state = cur;
    } else if (s_last_state.count > 0 && (now - s_last_poll_us) >= 80000u) {
        /* 80 ms safety watchdog: clear touch if a lift interrupt was ever dropped */
        s_last_state.count = 0;
    }

    *out = s_last_state;
    if (s_touch_rot != 0u && out->count > 0u) {
        for (uint8_t i = 0; i < out->count; i++) {
            uint16_t px = out->points[i].x; /* raw portrait 0..239 */
            uint16_t py = out->points[i].y; /* raw portrait 0..319 */
            if (s_touch_rot == 1u) {
                /* Landscape 90 deg (MADCTL 0x60, 320x240) */
                out->points[i].x = py;
                out->points[i].y = (uint16_t)(239u - px);
            } else if (s_touch_rot == 2u) {
                /* Portrait 180 deg (MADCTL 0xC0, 240x320) */
                out->points[i].x = (uint16_t)(239u - px);
                out->points[i].y = (uint16_t)(319u - py);
            } else if (s_touch_rot == 3u) {
                /* Landscape 270 deg (MADCTL 0xA0, 320x240) */
                out->points[i].x = (uint16_t)(319u - py);
                out->points[i].y = px;
            }
        }
    }
    return out->count > 0;
}
