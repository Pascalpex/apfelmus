/*
 * Minimal stand-in for <zephyr/drivers/i2c.h> with the same signatures as Zephyr.
 * The functions are implemented by the test (fake I2C bus).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <zephyr/device.h>

#ifdef __cplusplus
extern "C" {
#endif

int i2c_write(const struct device *dev, const uint8_t *buf, uint32_t num_bytes, uint16_t addr);
int i2c_read(const struct device *dev, uint8_t *buf, uint32_t num_bytes, uint16_t addr);
int i2c_write_read(const struct device *dev, uint16_t addr, const void *write_buf, size_t num_write,
                   void *read_buf, size_t num_read);

#ifdef __cplusplus
}
#endif
