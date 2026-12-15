/*
 * bmp180.h - BMP180 pressure/temperature sensor over the remote I2C API
 * (register compatible with the older BMP085)
 */
#pragma once

#include "i2c1722.h"

#define BMP180_BUS  0    /* I2C bus on the target */
#define BMP180_ADDR 0x77 /* I2C address (fixed) */
#define BMP180_OSS  3    /* oversampling setting 0..3, 3 = ultra high resolution */

#define BMP180_ERR_BUS     (-1) /* I2C error or no answer */
#define BMP180_ERR_CHIP_ID (-2) /* another chip answers at BMP180_ADDR */

/* Calibration coefficients from the sensor's EEPROM (datasheet 3.4) */
struct bmp180_calib {
    int16_t ac1, ac2, ac3;
    uint16_t ac4, ac5, ac6;
    int16_t b1, b2, mb, mc, md;
};

struct bmp180_result {
    int32_t temp_01c;    /* temperature in 0.1 deg C */
    int32_t pressure_pa; /* pressure in Pa */
};

/**
 * Calculates temperature and pressure from the raw values (datasheet 3.5).
 * ut / up are the uncompensated temperature / pressure, oss the oversampling setting used.
 */
void bmp180_compensate(const struct bmp180_calib *c, int32_t ut, int32_t up, int oss,
                       struct bmp180_result *out);

/**
 * Checks the chip ID, reads the calibration, measures temperature and pressure.
 * @return 0, BMP180_ERR_BUS or BMP180_ERR_CHIP_ID (the ID found is stored in *chip_id).
 */
int bmp180_read(struct i2c1722_link *link, struct bmp180_result *out, uint8_t *chip_id);
