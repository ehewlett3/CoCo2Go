/*
 * CoCo2Go — RP2350 System Timing, Multicore & Waveshare Battery Power Management HAL
 *
 * Waveshare RP2350-Touch-LCD-2.8 MX1.25 3.7V LiPo Battery Circuit:
 *   GP26 (BAT_EN)  — Power latch output: MUST be driven HIGH at boot to stay powered on battery!
 *   GP25 (BAT_KEY) — Power button input (active LOW: 0=pressed, 1=released)
 *   GP27 (BAT_ADC) — ADC1 voltage divider: Vbat = adc * 3.3 / 4096 * 3.0
 */
#include "hal_system.h"
#include "hal_display.h"
#include "board_pins.h"

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

static bool     s_bat_key_seen_released = false;
static uint64_t s_bat_key_down_us       = 0;
static uint16_t s_cached_mv             = 4100u;
static uint64_t s_last_adc_us           = 0;

static uint16_t sample_battery_mv(void) {
    /* 9-sample trimmed mean on ADC1 (GP27) matching Waveshare bsp_battery.c */
    uint16_t s[9];
    adc_select_input(BOARD_BAT_ADC_PIN - 26u);
    for (int i = 0; i < 9; i++) {
        s[i] = adc_read();
    }
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8 - i; j++) {
            if (s[j] > s[j + 1]) {
                uint16_t t = s[j];
                s[j] = s[j + 1];
                s[j + 1] = t;
            }
        }
    }
    uint32_t sum = 0;
    for (int i = 1; i < 8; i++) sum += s[i];
    uint32_t avg = sum / 7u;
    /* Vbat(mV) = avg * 3300 * 3 / 4096 */
    return (uint16_t)((avg * 9900u) / 4096u);
}

void hal_system_init(void) {
    /* 1. Immediately latch battery power HIGH so MX1.25 LiPo stays powered after button release */
    gpio_init(BOARD_BAT_EN_PIN);
    gpio_set_dir(BOARD_BAT_EN_PIN, GPIO_OUT);
    gpio_put(BOARD_BAT_EN_PIN, true);

    gpio_init(BOARD_BAT_KEY_PIN);
    gpio_set_dir(BOARD_BAT_KEY_PIN, GPIO_IN);

    adc_init();
    adc_gpio_init(BOARD_BAT_ADC_PIN);
    s_cached_mv = sample_battery_mv();
    s_last_adc_us = time_us_64();
}

uint64_t hal_time_us(void) {
    return time_us_64();
}

void hal_sleep_us(uint64_t us) {
    sleep_us(us);
}

void hal_sleep_ms(uint32_t ms) {
    sleep_ms(ms);
}

void hal_launch_core1(void (*entry)(void)) {
    multicore_launch_core1(entry);
}

uint16_t hal_battery_voltage_mv(void) {
    uint64_t now = time_us_64();
    if (now - s_last_adc_us >= 500000ULL) {
        s_cached_mv = sample_battery_mv();
        s_last_adc_us = now;
    }
    return s_cached_mv;
}

uint8_t hal_battery_percent(void) {
    uint16_t mv = hal_battery_voltage_mv();
    if (mv <= 3300u) return 0u;
    if (mv >= 4150u) return 100u;
    return (uint8_t)(((uint32_t)(mv - 3300u) * 100u) / (4150u - 3300u));
}

void hal_battery_power_off(void) {
    hal_display_set_backlight(0);
    sleep_ms(50);
    gpio_put(BOARD_BAT_EN_PIN, false);
    /* Wait while power rail collapses (if on USB power, keep screen off until release/reboot) */
    sleep_ms(500);
}

void hal_battery_poll_button(void) {
    /* GP25 is active LOW: 0 = pressed, 1 = released */
    bool pressed = (gpio_get(BOARD_BAT_KEY_PIN) == 0);
    if (!pressed) {
        s_bat_key_seen_released = true;
        s_bat_key_down_us = 0;
        return;
    }
    if (!s_bat_key_seen_released) {
        return; /* Ignore button still held from power-on */
    }
    uint64_t now = time_us_64();
    if (s_bat_key_down_us == 0) {
        s_bat_key_down_us = now;
    } else if (now - s_bat_key_down_us >= 2000000ULL) {
        /* Held 2 seconds -> clean battery power-off */
        hal_battery_power_off();
    }
}
