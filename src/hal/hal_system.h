/*
 * CoCo2Go — System Timing, Multicore & Debug Console HAL
 */
#ifndef COCO2GO_HAL_SYSTEM_H
#define COCO2GO_HAL_SYSTEM_H

#include <stdbool.h>
#include <stdint.h>

void     hal_system_init(void);
uint64_t hal_time_us(void);
void     hal_sleep_us(uint64_t us);
void     hal_sleep_ms(uint32_t ms);

/* Launch worker function on RP2350 Core 1 (no-op on single-threaded host tests) */
void     hal_launch_core1(void (*entry)(void));

/* Non-blocking debug serial character read (-1 if none available) */
int      hal_serial_getchar_nonblock(void);

#endif /* COCO2GO_HAL_SYSTEM_H */
