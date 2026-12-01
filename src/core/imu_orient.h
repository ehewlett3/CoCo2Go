/*
 * CoCo2Go — Portable QMI8658 IMU Gravity Orientation Detector
 *
 * Smooths +-4g accelerometer samples (1g ~= 8192 LSB) and detects Portrait (0 deg)
 * vs Landscape-Right (90 deg, USB-C right) vs Landscape-Left (270 deg, USB-C left)
 * with hysteresis, flat-surface deadband, and multi-sample debounce.
 */
#ifndef COCO2GO_IMU_ORIENT_H
#define COCO2GO_IMU_ORIENT_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_display.h"

/* Board-specific axis calibration for Waveshare RP2350-Touch-LCD-2.8 */
#ifndef COCO_IMU_SWAP_XY
#define COCO_IMU_SWAP_XY     0
#endif
#ifndef COCO_IMU_LAND_INVERT
#define COCO_IMU_LAND_INVERT 0
#endif

typedef struct {
    bool           seeded;
    int32_t        fx;
    int32_t        fy;
    int32_t        fz;
    hal_disp_rot_t current;
    hal_disp_rot_t pending;
    uint8_t        pending_count;
} imu_orient_state_t;

void           imu_orient_init(imu_orient_state_t *st);
hal_disp_rot_t imu_orient_update(imu_orient_state_t *st,
                                 int16_t acc_x, int16_t acc_y, int16_t acc_z);

#endif /* COCO2GO_IMU_ORIENT_H */
