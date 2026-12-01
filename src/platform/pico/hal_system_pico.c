/*
 * CoCo2Go — RP2350 System Timing, Multicore & USB CDC Serial Bridge HAL
 */
#include "hal_system.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

void hal_system_init(void) {
    stdio_init_all();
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

int hal_serial_getchar_nonblock(void) {
    int c = getchar_timeout_us(0);
    return (c == PICO_ERROR_TIMEOUT) ? -1 : c;
}
