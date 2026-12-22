/*
 * bmp280.c - BMP280 / BME280 pressure, temperature (and humidity) sensor over the remote I2C API
 */
#define _DEFAULT_SOURCE

#include <unistd.h>

#include "bmp280.h"

#define BMP280_REG_CALIB_TP 0x88 /* dig_T1 ... dig_P9, 12 x 16 bit, little endian */
#define BME280_REG_CALIB_H1 0xA1
#define BME280_REG_CALIB_H2 0xE1 /* dig_H2 ... dig_H6, 7 bytes */
#define BMP280_REG_CHIP_ID  0xD0
#define BME280_REG_CTRL_HUM 0xF2
#define BMP280_REG_CTRL     0xF4 /* ctrl_meas */
#define BMP280_REG_DATA     0xF7 /* press (3), temp (3), BME280: hum (2) */

#define BMP280_CHIP_ID      0x58
#define BMP280_CHIP_ID_S1   0x56 /* engineering samples */
#define BMP280_CHIP_ID_S2   0x57
#define BME280_CHIP_ID      0x60

/* Oversampling x1 for all values, forced mode: "weather monitoring" setting of the datasheets */
#define BME280_CTRL_HUM_X1  0x01
#define BMP280_CTRL_FORCED  0x25 /* osrs_t = 1, osrs_p = 1, mode = forced */
#define BMP280_WAIT_US      (10 * 1000) /* measurement time max. 9.3 ms */

static int read_regs(struct i2c1722_link *link, uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c1722_write_read(link, BMP280_BUS, BMP280_ADDR, &reg, 1, buf, len);
}

static int write_reg(struct i2c1722_link *link, uint8_t reg, uint8_t value)
{
    const uint8_t d[2] = {reg, value};
    return i2c1722_write(link, BMP280_BUS, BMP280_ADDR, d, sizeof(d));
}

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

void bmp280_compensate(const struct bmp280_calib *c, int32_t adc_t, int32_t adc_p, int32_t adc_h,
                       bool is_bme280, struct bmp280_result *out)
{
    double var1, var2, t_fine, p, h;

    /* Temperature */
    var1 = (adc_t / 16384.0 - c->t1 / 1024.0) * c->t2;
    var2 = (adc_t / 131072.0 - c->t1 / 8192.0) * (adc_t / 131072.0 - c->t1 / 8192.0) * c->t3;
    t_fine = var1 + var2;
    out->temp_c = t_fine / 5120.0;

    /* Pressure */
    var1 = t_fine / 2.0 - 64000.0;
    var2 = var1 * var1 * c->p6 / 32768.0;
    var2 = var2 + var1 * c->p5 * 2.0;
    var2 = var2 / 4.0 + c->p4 * 65536.0;
    var1 = (c->p3 * var1 * var1 / 524288.0 + c->p2 * var1) / 524288.0;
    var1 = (1.0 + var1 / 32768.0) * c->p1;
    if (var1 == 0.0) {
        out->pressure_pa = 0.0; /* avoid division by zero */
    } else {
        p = 1048576.0 - adc_p;
        p = (p - var2 / 4096.0) * 6250.0 / var1;
        var1 = c->p9 * p * p / 2147483648.0;
        var2 = p * c->p8 / 32768.0;
        out->pressure_pa = p + (var1 + var2 + c->p7) / 16.0;
    }

    /* Humidity */
    out->is_bme280 = is_bme280;
    out->humidity = 0.0;
    if (is_bme280) {
        h = t_fine - 76800.0;
        h = (adc_h - (c->h4 * 64.0 + c->h5 / 16384.0 * h)) *
            (c->h2 / 65536.0 * (1.0 + c->h6 / 67108864.0 * h * (1.0 + c->h3 / 67108864.0 * h)));
        h = h * (1.0 - c->h1 * h / 524288.0);
        out->humidity = h > 100.0 ? 100.0 : (h < 0.0 ? 0.0 : h);
    }
}

static int read_calib(struct i2c1722_link *link, bool is_bme280, struct bmp280_calib *c)
{
    uint8_t d[24];

    if (read_regs(link, BMP280_REG_CALIB_TP, d, sizeof(d)) != 0) {
        return -1;
    }
    c->t1 = le16(&d[0]);
    c->t2 = (int16_t)le16(&d[2]);
    c->t3 = (int16_t)le16(&d[4]);
    c->p1 = le16(&d[6]);
    c->p2 = (int16_t)le16(&d[8]);
    c->p3 = (int16_t)le16(&d[10]);
    c->p4 = (int16_t)le16(&d[12]);
    c->p5 = (int16_t)le16(&d[14]);
    c->p6 = (int16_t)le16(&d[16]);
    c->p7 = (int16_t)le16(&d[18]);
    c->p8 = (int16_t)le16(&d[20]);
    c->p9 = (int16_t)le16(&d[22]);

    if (!is_bme280) {
        return 0;
    }
    if (read_regs(link, BME280_REG_CALIB_H1, &c->h1, 1) != 0 ||
        read_regs(link, BME280_REG_CALIB_H2, d, 7) != 0) {
        return -1;
    }
    /* dig_H4 and dig_H5 are 12 bit values that share the register 0xE5 */
    c->h2 = (int16_t)le16(&d[0]);
    c->h3 = d[2];
    c->h4 = (int16_t)(((int8_t)d[3] * 16) | (d[4] & 0x0F));
    c->h5 = (int16_t)(((int8_t)d[5] * 16) | (d[4] >> 4));
    c->h6 = (int8_t)d[6];
    return 0;
}

int bmp280_read(struct i2c1722_link *link, struct bmp280_result *out, uint8_t *chip_id)
{
    struct bmp280_calib c;
    uint8_t d[8];
    bool is_bme280;

    if (read_regs(link, BMP280_REG_CHIP_ID, chip_id, 1) != 0) {
        return BMP280_ERR_BUS;
    }
    is_bme280 = *chip_id == BME280_CHIP_ID;
    if (!is_bme280 && *chip_id != BMP280_CHIP_ID && *chip_id != BMP280_CHIP_ID_S1 &&
        *chip_id != BMP280_CHIP_ID_S2) {
        return BMP280_ERR_CHIP_ID;
    }
    if (read_calib(link, is_bme280, &c) != 0) {
        return BMP280_ERR_BUS;
    }

    /* BME280: ctrl_hum only takes effect after a write to ctrl_meas */
    if (is_bme280 && write_reg(link, BME280_REG_CTRL_HUM, BME280_CTRL_HUM_X1) != 0) {
        return BMP280_ERR_BUS;
    }
    if (write_reg(link, BMP280_REG_CTRL, BMP280_CTRL_FORCED) != 0) {
        return BMP280_ERR_BUS;
    }
    usleep(BMP280_WAIT_US);

    if (read_regs(link, BMP280_REG_DATA, d, is_bme280 ? 8 : 6) != 0) {
        return BMP280_ERR_BUS;
    }
    int32_t adc_p = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    int32_t adc_t = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4);
    int32_t adc_h = is_bme280 ? ((d[6] << 8) | d[7]) : 0;

    bmp280_compensate(&c, adc_t, adc_p, adc_h, is_bme280, out);
    return 0;
}
