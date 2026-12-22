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

/**
 * @file This file contains the target side of I2C over ACF_GBB messages: it
 * executes ACF_GBB requests on the I2C bus and creates the responses. See
 * IEEE Std. 1722-2025, chapter 9.4.14 and Annex M.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <zephyr/device.h>

#include <avtp/acf/Gbb.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Maximum number of bytes one read request can read. */
#define GBB_LISTENER_MAX_READ 256

/**
 * Executes one ACF_GBB request on the I2C bus and creates its response.
 *
 * Write requests (op = 1) write the payload after the target address byte to
 * the target. Read requests (op = 0) write the payload after the target
 * address byte (if any) and then read read_size bytes, which are returned in
 * the response.
 *
 * Requests that cannot be executed are answered with err = 1: an unknown
 * byte_bus_id, segmented requests (ms or segment_num set), a missing target
 * address byte, a wrong rd bit, a read_size of 0 or above
 * GBB_LISTENER_MAX_READ, and bus errors (e.g. NACK).
 *
 * @param i2c_dev I2C bus of the target (byte_bus_id 0).
 * @param request ACF_GBB request, validated with Avtp_Gbb_IsValid().
 * @param response Buffer for the response message, at least
 *                 GBB1722_MSG_SIZE(GBB_LISTENER_MAX_READ) bytes for read requests.
 * @param response_size Size of response in bytes.
 * @returns Length of the response in bytes, or -1 if the message is not a
 *          request (rsp set) or the response does not fit into response.
 */
int gbb_listener_execute(const struct device *i2c_dev, const Avtp_Gbb_t *request,
                         uint8_t *response, size_t response_size);

#ifdef __cplusplus
}
#endif
