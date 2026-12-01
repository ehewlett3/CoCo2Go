#include "imu_orient.h"
#include <string.h>

/* QMI8658 +-4g scale: 1g ~= 8192 LSB.
 * - Flat deadband: both in-plane axes < 3000 (~0.37g, < ~22 deg from flat) -> hold current.
 * - Active threshold: dominant axis >= 3400 (~0.42g) and leads other axis by >= 1800 (~0.22g).
 * - Debounce: 4 consecutive polls (~400 ms at 10 Hz) before rotating. */
#define IMU_FLAT_THRESH    3000
#define IMU_ACTIVE_THRESH  3400
#define IMU_HYST_MARGIN    1800
#define IMU_DEBOUNCE_COUNT 4u

static int32_t i32_abs(int32_t v) {
    return (v < 0) ? -v : v;
}

void imu_orient_init(imu_orient_state_t *st) {
    memset(st, 0, sizeof(*st));
    st->current = HAL_DISP_ROT_0;
    st->pending = HAL_DISP_ROT_0;
}

hal_disp_rot_t imu_orient_update(imu_orient_state_t *st,
                                 int16_t acc_x, int16_t acc_y, int16_t acc_z) {
    if (!st->seeded) {
        st->fx = acc_x;
        st->fy = acc_y;
        st->fz = acc_z;
        st->seeded = true;
    } else {
        /* 1/4 IIR low-pass filter to reject finger taps and bumps */
        st->fx += ((int32_t)acc_x - st->fx) / 4;
        st->fy += ((int32_t)acc_y - st->fy) / 4;
        st->fz += ((int32_t)acc_z - st->fz) / 4;
    }

    int32_t port_g = COCO_IMU_SWAP_XY ? st->fx : st->fy;
    int32_t land_g = COCO_IMU_SWAP_XY ? st->fy : st->fx;
    int32_t ap = i32_abs(port_g);
    int32_t al = i32_abs(land_g);

    /* Lying nearly flat on a desk -> hold current orientation */
    if (ap < IMU_FLAT_THRESH && al < IMU_FLAT_THRESH) {
        st->pending_count = 0;
        return st->current;
    }

    hal_disp_rot_t cand = st->current;
    if (al >= IMU_ACTIVE_THRESH && al > ap + IMU_HYST_MARGIN) {
        bool pos = (land_g > 0);
        if (COCO_IMU_LAND_INVERT) pos = !pos;
        cand = pos ? HAL_DISP_ROT_90 : HAL_DISP_ROT_270;
    } else if (ap >= IMU_ACTIVE_THRESH && ap > al + IMU_HYST_MARGIN) {
        cand = HAL_DISP_ROT_0;
    } else {
        /* Inside diagonal hysteresis zone -> hold current */
        st->pending_count = 0;
        return st->current;
    }

    if (cand == st->current) {
        st->pending = cand;
        st->pending_count = 0;
        return st->current;
    }

    if (cand == st->pending) {
        if (st->pending_count < 255u) st->pending_count++;
        if (st->pending_count >= IMU_DEBOUNCE_COUNT) {
            st->current = cand;
            st->pending_count = 0;
        }
    } else {
        st->pending = cand;
        st->pending_count = 1u;
    }

    return st->current;
}
