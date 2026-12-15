/*
 * bmp280.h - BMP280 / BME280 pressure, temperature (and humidity) sensor over the remote I2C API
 */
#pragma once

#include <stdbool.h>

#include "i2c1722.h"

#define BMP280_BUS  0    /* I2C bus on the target */
#define BMP280_ADDR 0x76 /* I2C address (SDO pin low), 0x77 with SDO high */

#define BMP280_ERR_BUS     (-1) /* I2C error or no answer */
#define BMP280_ERR_CHIP_ID (-2) /* neither a BMP280 nor a BME280 answers at BMP280_ADDR */

/* Calibration ("trimming") parameters, BMP280 datasheet 3.11.2, BME280 datasheet 4.2.2 */
struct bmp280_calib {
    uint16_t t1;
    int16_t t2, t3;
    uint16_t p1;
    int16_t p2, p3, p4, p5, p6, p7, p8, p9;
    /* BME280 only */
    uint8_t h1, h3;
    int16_t h2, h4, h5;
    int8_t h6;
};

struct bmp280_result {
    bool is_bme280;     /* true: humidity is valid */
    double temp_c;      /* temperature in deg C */
    double pressure_pa; /* pressure in Pa */
    double humidity;    /* relative humidity in %, BME280 only */
};

/**
 * Calculates the physical values from the raw ADC values with the floating point formulas
 * of the datasheets (BMP280 8.1, BME280 8.1). adc_h is ignored if is_bme280 is false.
 */
void bmp280_compensate(const struct bmp280_calib *c, int32_t adc_t, int32_t adc_p, int32_t adc_h,
                       bool is_bme280, struct bmp280_result *out);

/**
 * Checks the chip ID, reads the calibration and runs one measurement in forced mode.
 * @return 0, BMP280_ERR_BUS or BMP280_ERR_CHIP_ID (the ID found is stored in *chip_id).
 */
int bmp280_read(struct i2c1722_link *link, struct bmp280_result *out, uint8_t *chip_id);
