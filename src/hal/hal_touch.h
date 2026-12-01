/*
 * CoCo2Go — Capacitive Multi-Touch Hardware Abstraction Layer
 * Supports up to 5 simultaneous touch points in native 240x320 portrait coords.
 */
#ifndef COCO2GO_HAL_TOUCH_H
#define COCO2GO_HAL_TOUCH_H

#include <stdbool.h>
#include <stdint.h>

#define HAL_TOUCH_MAX_POINTS 5

typedef enum {
    HAL_TOUCH_IC_NONE    = 0,
    HAL_TOUCH_IC_CST328  = 1,
    HAL_TOUCH_IC_CST3530 = 2,
    HAL_TOUCH_IC_HOST    = 3
} hal_touch_ic_t;

typedef struct {
    uint8_t  id;
    uint16_t x;       /* 0 .. 239 */
    uint16_t y;       /* 0 .. 319 */
    uint8_t  pressure;
} hal_touch_point_t;

typedef struct {
    uint8_t           count;
    hal_touch_point_t points[HAL_TOUCH_MAX_POINTS];
} hal_touch_state_t;

hal_touch_ic_t hal_touch_init(void);
hal_touch_ic_t hal_touch_detected_ic(void);
void           hal_touch_set_rotation(uint8_t rot); /* 0..3 matching hal_disp_rot_t */

/* Poll current active touch points into *out. Returns true if state changed or touched. */
bool hal_touch_poll(hal_touch_state_t *out);

#endif /* COCO2GO_HAL_TOUCH_H */
