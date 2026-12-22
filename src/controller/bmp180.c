/*
 * bmp180.c - BMP180 pressure/temperature sensor over the remote I2C API
 */
#define _DEFAULT_SOURCE

#include <unistd.h>

#include "bmp180.h"

#define BMP180_REG_CALIB   0xAA /* AC1 ... MD, 11 x 16 bit, big endian */
#define BMP180_REG_CHIP_ID 0xD0
#define BMP180_REG_CTRL    0xF4
#define BMP180_REG_DATA    0xF6 /* MSB, LSB, XLSB */

#define BMP180_CHIP_ID    0x55
#define BMP180_CMD_TEMP   0x2E
#define BMP180_CMD_PRESS  0x34 /* + (oss << 6) */
#define BMP180_WAIT_T_US  4500 /* temperature conversion time max. 4.5 ms */

/* Pressure conversion time per oversampling setting (datasheet Table 3) */
static const unsigned int press_wait_us[4] = {4500, 7500, 13500, 25500};

static int read_regs(struct i2c1722_link *link, uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c1722_write_read(link, BMP180_BUS, BMP180_ADDR, &reg, 1, buf, len);
}

static int write_reg(struct i2c1722_link *link, uint8_t reg, uint8_t value)
{
    const uint8_t d[2] = {reg, value};
    return i2c1722_write(link, BMP180_BUS, BMP180_ADDR, d, sizeof(d));
}

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

void bmp180_compensate(const struct bmp180_calib *c, int32_t ut, int32_t up, int oss,
                       struct bmp180_result *out)
{
    int32_t x1, x2, x3, b3, b5, b6, p;
    uint32_t b4, b7;

    /* Temperature */
    x1 = ((ut - c->ac6) * c->ac5) >> 15;
    x2 = ((int32_t)c->mc << 11) / (x1 + c->md);
    b5 = x1 + x2;
    out->temp_01c = (b5 + 8) >> 4;

    /* Pressure */
    b6 = b5 - 4000;
    x1 = (c->b2 * ((b6 * b6) >> 12)) >> 11;
    x2 = (c->ac2 * b6) >> 11;
    x3 = x1 + x2;
    b3 = ((((int32_t)c->ac1 * 4 + x3) << oss) + 2) / 4;
    x1 = (c->ac3 * b6) >> 13;
    x2 = (c->b1 * ((b6 * b6) >> 12)) >> 16;
    x3 = ((x1 + x2) + 2) >> 2;
    b4 = (c->ac4 * (uint32_t)(x3 + 32768)) >> 15;
    b7 = ((uint32_t)up - (uint32_t)b3) * (uint32_t)(50000 >> oss);
    if (b7 < 0x80000000U) {
        p = (int32_t)((b7 * 2) / b4);
    } else {
        p = (int32_t)((b7 / b4) * 2);
    }
    x1 = (p >> 8) * (p >> 8);
    x1 = (x1 * 3038) >> 16;
    x2 = (-7357 * p) >> 16;
    out->pressure_pa = p + ((x1 + x2 + 3791) >> 4);
}

int bmp180_read(struct i2c1722_link *link, struct bmp180_result *out, uint8_t *chip_id)
{
    struct bmp180_calib c;
    uint8_t d[22];
    int32_t ut, up;

    if (read_regs(link, BMP180_REG_CHIP_ID, chip_id, 1) != 0) {
        return BMP180_ERR_BUS;
    }
    if (*chip_id != BMP180_CHIP_ID) {
        return BMP180_ERR_CHIP_ID;
    }

    if (read_regs(link, BMP180_REG_CALIB, d, sizeof(d)) != 0) {
        return BMP180_ERR_BUS;
    }
    c.ac1 = (int16_t)be16(&d[0]);
    c.ac2 = (int16_t)be16(&d[2]);
    c.ac3 = (int16_t)be16(&d[4]);
    c.ac4 = be16(&d[6]);
    c.ac5 = be16(&d[8]);
    c.ac6 = be16(&d[10]);
    c.b1 = (int16_t)be16(&d[12]);
    c.b2 = (int16_t)be16(&d[14]);
    c.mb = (int16_t)be16(&d[16]);
    c.mc = (int16_t)be16(&d[18]);
    c.md = (int16_t)be16(&d[20]);

    if (write_reg(link, BMP180_REG_CTRL, BMP180_CMD_TEMP) != 0) {
        return BMP180_ERR_BUS;
    }
    usleep(BMP180_WAIT_T_US);
    if (read_regs(link, BMP180_REG_DATA, d, 2) != 0) {
        return BMP180_ERR_BUS;
    }
    ut = be16(d);

    if (write_reg(link, BMP180_REG_CTRL, BMP180_CMD_PRESS + (BMP180_OSS << 6)) != 0) {
        return BMP180_ERR_BUS;
    }
    usleep(press_wait_us[BMP180_OSS]);
    if (read_regs(link, BMP180_REG_DATA, d, 3) != 0) {
        return BMP180_ERR_BUS;
    }
    up = (((int32_t)d[0] << 16) | (d[1] << 8) | d[2]) >> (8 - BMP180_OSS);

    bmp180_compensate(&c, ut, up, BMP180_OSS, out);
    return 0;
}
