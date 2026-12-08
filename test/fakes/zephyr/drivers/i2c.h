#ifndef TEST_FAKE_ZEPHYR_DRIVERS_I2C_H
#define TEST_FAKE_ZEPHYR_DRIVERS_I2C_H

#include <stdint.h>

#include <zephyr/device.h>

int i2c_write(const struct device *dev, const uint8_t *buf, uint32_t num_bytes,
              uint16_t addr);
int i2c_read(const struct device *dev, uint8_t *buf, uint32_t num_bytes,
             uint16_t addr);
int i2c_write_read(const struct device *dev, uint16_t addr, const uint8_t *write_buf,
                   uint32_t num_write, uint8_t *read_buf, uint32_t num_read);

#endif
