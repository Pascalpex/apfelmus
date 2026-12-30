/*
 * Copyright (c) 2026, Pascalpex
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * 3. Neither the name of the copyright holder nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*
 * mpu6050.h - MPU-6050 accelerometer/gyroscope over the remote I2C API
 */
#pragma once

#include "i2c1722.h"

#define MPU6050_BUS  0    /* I2C bus on the target */
#define MPU6050_ADDR 0x68 /* I2C address (AD0 pin low) */

/* Raw -> physical units (default ranges: +-2 g, +-250 deg/s) */
#define MPU6050_ACCEL_TO_G(raw)   ((raw) / 16384.0)
#define MPU6050_GYRO_TO_DPS(raw)  ((raw) / 131.0)
#define MPU6050_TEMP_TO_C(raw)    ((raw) / 340.0 + 36.53)

struct mpu6050_raw {
    int16_t accel[3]; /* x, y, z */
    int16_t temp;
    int16_t gyro[3];  /* x, y, z */
};

/**
 * Wakes the sensor and reads accel, temperature and gyro in one burst.
 * @return 0, or -1 on error.
 */
int mpu6050_read_raw(struct i2c1722_link *link, struct mpu6050_raw *out);
