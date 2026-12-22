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

#include "gbb_listener.h"
#include "gbb1722.h"

#include <zephyr/drivers/i2c.h>
#include <stdbool.h>

/* The target has a single I2C bus, requests for other bus IDs are rejected. */
#define LISTENER_BUS_ID 0

/**
 * Executes an ACF_GBB write request: the payload starts with the target
 * address byte (rd = 0), followed by the bytes to write.
 *
 * @param i2c_dev I2C bus of the target.
 * @param payload Payload of the request.
 * @param len Length of payload in bytes, at least 1.
 * @returns true if the write failed.
 */
static bool execute_write(const struct device *i2c_dev, const uint8_t *payload, size_t len)
{
    uint8_t addr = payload[0] >> 1;

    if ((payload[0] & 0x01U) != 0U) {
        return true; /* rd must be 0 in a write request */
    }
    return i2c_write(i2c_dev, &payload[1], (uint32_t)(len - 1), addr) < 0;
}

/**
 * Executes an ACF_GBB read request: the payload starts with the target
 * address byte (rd = 1), followed by the bytes to write before the read.
 *
 * @param i2c_dev I2C bus of the target.
 * @param payload Payload of the request.
 * @param len Length of payload in bytes, at least 1.
 * @param data Buffer for the read bytes.
 * @param read_len Number of bytes to read.
 * @returns true if the read failed.
 */
static bool execute_read(const struct device *i2c_dev, const uint8_t *payload, size_t len,
                         uint8_t *data, size_t read_len)
{
    uint8_t addr = payload[0] >> 1;

    if ((payload[0] & 0x01U) == 0U) {
        return true; /* rd must be 1 in a read request */
    }
    if (len > 1) {
        return i2c_write_read(i2c_dev, addr, &payload[1], len - 1, data, read_len) < 0;
    }
    return i2c_read(i2c_dev, data, (uint32_t)read_len, addr) < 0;
}

int gbb_listener_execute(const struct device *i2c_dev, const Avtp_Gbb_t *request,
                         uint8_t *response, size_t response_size)
{
    const uint8_t *payload = Avtp_Gbb_GetPayload(request);
    size_t len = Avtp_Gbb_GetPayloadLength(request);
    uint8_t data[GBB_LISTENER_MAX_READ];
    size_t read_len = 0;
    bool err;

    if (Avtp_Gbb_IsRsp(request)) {
        return -1;
    }

    if (Avtp_Gbb_GetByteBusId(request) != LISTENER_BUS_ID || Avtp_Gbb_IsMs(request) ||
        len == 0) {
        err = true;
    } else if (Avtp_Gbb_IsOp(request)) {
        /* segment_num has to be 0: segmented writes are not supported */
        err = Avtp_Gbb_GetSegmentNum(request) != 0 || execute_write(i2c_dev, payload, len);
    } else {
        /* read_size values with bit 11 set (KiB units) are above GBB_LISTENER_MAX_READ */
        read_len = Avtp_Gbb_GetReadSize(request);
        err = read_len == 0 || read_len > GBB_LISTENER_MAX_READ ||
              execute_read(i2c_dev, payload, len, data, read_len);
    }

    /* A failed read returns no data. */
    return gbb_build_response(response, response_size, request, err, data, err ? 0 : read_len);
}
