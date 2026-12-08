#ifndef I2C_LISTENER_H
#define I2C_LISTENER_H

#include <stddef.h>
#include <zephyr/device.h>

#include <avtp/acf/I2C.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Executes a list of ACF_I2C requests on the I2C bus (device independent).
 * The bus ID is copied into the responses; everything runs on i2c_dev (bus ID 0).
 * Errors are answered with TR1 and an exception code (IEEE 1722-2025, Table 29,
 * plus I2C1722_EXC_* from i2c1722.h) and abort the transaction.
 * Responses are packed densely into responses (one per request).
 * The transaction state is kept between calls, so a transaction may span lists.
 *
 * @return Number of response messages generated before processing stopped.
 */
size_t i2c_listener_execute(
    const struct device *i2c_dev,
    const Avtp_I2C_t *requests,
    Avtp_I2C_t *responses,
    size_t num_requests
);

#ifdef __cplusplus
}
#endif

#endif
