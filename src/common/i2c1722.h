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
 * i2c1722.h - shared definitions for I2C over IEEE 1722 (ACF_I2C, IEEE 1722-2025 §9.4.16)
 *
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "avtp/Udp.h"
#include "avtp/acf/Ntscf.h"
#include "avtp/acf/I2C.h"
#include "avtp/acf/I2CBrief.h"

#include "avtp_i2c_codes.h" /* AVTP_I2C_CODE_* and AVTP_I2C_EXC_* values */
#include "avtp_ntscf.h"
#include "avtp_tscf.h"

#ifdef __cplusplus
extern "C" {
#endif

#define I2C1722_UDP_PORT 17220

// Example values
#define I2C1722_CONTROLLER_STREAM_ID 0xAABBCCDDEEFF0010ULL // controller talks on this
#define I2C1722_TARGET_STREAM_ID 0xAABBCCDDEEFF0011ULL     // target talks on this

/* Project specific exception codes, from the user defined range 0x4-0x7 (IEEE 1722-2025, Table 29) */
#define I2C1722_EXC_UNSUPPORTED (AVTP_I2C_EXC_USER_FIRST + 0) /* CR2, CR8 or reserved i2c_code */
#define I2C1722_EXC_NO_BUFFER   (AVTP_I2C_EXC_USER_FIRST + 1) /* listener buffer limit exceeded */

/* Max. ACF_I2C messages per frame (64 * 16 B = 1 KB, below the Ethernet MTU). */
#define I2C1722_MAX_MSGS 64
#define I2C1722_ACF_FORMAT_FULL  0
#define I2C1722_ACF_FORMAT_BRIEF 1

typedef enum {
    I2C1722_ACF_FULL = I2C1722_ACF_FORMAT_FULL,
    I2C1722_ACF_BRIEF = I2C1722_ACF_FORMAT_BRIEF
} i2c1722_acf_format_t;

/**
 * Format-neutral representation of one ACF-I2C command or response.
 * message_timestamp is meaningful for Full-format messages; Brief messages
 * do not carry that field.
 */
typedef struct {
    uint16_t bus_id;
    uint64_t message_timestamp;
    uint8_t code;
    uint8_t transaction_num;
    uint8_t event;
    uint8_t exception_code;
    uint8_t data;
    bool mtv;
    bool trr;
} i2c1722_message_t;

#define I2C1722_MAX_ACF_DATA_SIZE (I2C1722_MAX_MSGS * AVTP_I2C_HEADER_LEN)

/* Reserve space for the largest supported AVTP and ACF-I2C headers. */
#define I2C1722_MAX_PDU_SIZE(num_msgs) \
    (AVTP_UDP_HEADER_LEN + AVTP_TSCF_HEADER_LEN_V1 + \
     (num_msgs) * AVTP_I2C_HEADER_LEN)

#define I2C1722_TSCF_PDU_SIZE(num_msgs) \
    (AVTP_UDP_HEADER_LEN + AVTP_TSCF_HEADER_LEN_V1 + \
     (num_msgs) * AVTP_I2C_HEADER_LEN)

typedef enum {
    AVTP_FORMAT_NTSCF,
    AVTP_FORMAT_TSCF
} i2c1722_format_t;

/**
 * Packs format-neutral I2C messages into one IEEE 1722 NTSCF or TSCF frame.
 *
 * @param pdu           Output buffer; must not be NULL.
 * @param pdu_size      Size of the output buffer.
 * @param use_udp       Non-zero: prepend the 1722 UDP encapsulation header.
 * @param format        NTSCF or TSCF transport format.
 * @param acf_format    Full ACF-I2C or ACF-I2C_BRIEF.
 * @param avtp_version  AVTPDU_VERSION_0 or AVTPDU_VERSION_1.
 * @param stream_id     Stream ID of the sending side (talker stream).
 * @param seq_num       Sequence number.
 * @param msgs          Format-neutral I2C messages to send; must not be NULL.
 * @param num_msgs      Number of messages in msgs; must be at least 1.
 * @return Number of bytes to send, or -1 on error.
 */
int i2c_to_avtp(
    uint8_t *pdu,
    size_t pdu_size,
    int use_udp,
    i2c1722_format_t format,
    i2c1722_acf_format_t acf_format,
    uint8_t avtp_version,
    uint64_t stream_id,
    uint32_t seq_num,
    uint64_t avtp_timestamp,
    const i2c1722_message_t *msgs,
    uint8_t num_msgs);

/**
 * Validates a received IEEE 1722 frame and copies its ACF_I2C messages out.
 * Frames with an invalid format, a different stream ID, or non-I2C ACF data
 * are rejected.
 *
 * @param pdu        Received frame; must not be NULL.
 * @param pdu_length Number of received bytes.
 * @param use_udp    Non-zero: the frame starts with the UDP encapsulation header.
 * @param format     NTSCF or TSCF transport format.
 * @param acf_format Expected Full ACF-I2C or ACF-I2C_BRIEF format.
 * @param stream_id  Stream ID to accept (listener stream).
 * @param msgs       Output array; must not be NULL.
 * @param max_msgs   Number of entries available in msgs.
 * @param seq_num    Output sequence number; must not be NULL.
 * @return Number of messages copied, or -1 on error.
 */
int avtp_to_i2c(
    const uint8_t *pdu,
    size_t pdu_length,
    int use_udp,
    i2c1722_format_t format,
    i2c1722_acf_format_t acf_format,
    uint64_t stream_id,
    i2c1722_message_t *msgs,
    uint8_t max_msgs,
    uint32_t *seq_num,
    uint64_t *avtp_timestamp);  // Return the received TSCF timestamp.

/*
 * Remote I2C API (controller side): works like the local Zephyr I2C API
 * (i2c_write / i2c_read / i2c_write_read), but the transaction is executed
 * on the target over IEEE 1722. Each call blocks until the answer arrives.
 *
 * Transport and state for one I2C-over-1722 connection.
 * Initialize all fields before the first API call.
 * The application owns the context and callback implementations.
 */
struct i2c1722_link {
    /* Sends one frame. Returns 0 or a negative errno. */
    int (*send)(void *ctx, const uint8_t *pdu, size_t len);
    /*
    * Receives one frame.
    * Returns the positive frame length, -ETIMEDOUT if no frame arrives,
    * or another negative errno on error.
    * Must never return a length greater than max_len.
    */
    int (*recv)(void *ctx, uint8_t *pdu, size_t max_len);
    void *ctx;       /* passed to send/recv, e.g. the socket fd */
    int use_udp;     /* non-zero: frames carry the 1722 UDP encapsulation header */

    /* Internal state: initialize both fields to 0; do not modify after initialization. */
    uint32_t seq;    /* sequence number of the next frame */
    uint8_t txn;     /* transaction number of the last request */

    i2c1722_format_t format; // Selects NTSCF or TSCF.
    i2c1722_acf_format_t acf_format; // Selects Full ACF-I2C or ACF-I2C_BRIEF.
    uint8_t avtp_version;    // AVTP version 0 or 1.

    /* Returns the current platform clock in nanoseconds. */
    int (*get_timestamp)(void *ctx, uint64_t *timestamp);

    uint64_t avtp_timestamp; // Timestamp used when encoding TSCF frames.
};

/**
 * Writes len bytes to the device addr on bus bus_id:
 * START, addr+W, data, STOP.
 *
 * @return 0 on success; a negative errno on failure:
 *         -EINVAL for invalid arguments or a request that does not fit;
 *         -EIO for an I2C bus error or invalid response;
 *         -ETIMEDOUT if no response arrives;
 *         or a negative transport error from the callbacks.
 */
int i2c1722_write(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr,
                  const uint8_t *buf, size_t len);

/**
 * Reads len bytes from the device addr on bus bus_id:
 * START, addr+R, data, STOP.
 *
 * @return 0 on success; a negative errno on failure.
 *         See i2c1722_write() for the error details.
 */
int i2c1722_read(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr,
                 uint8_t *buf, size_t len);

/**
 * Writes wlen bytes, then reads rlen bytes with a repeated START in between.
 * At least one byte must be read (rlen > 0).
 *
 * @param wbuf Write data; may be NULL when wlen is 0.
 * @param rbuf Read buffer; must not be NULL.
 * @return 0 on success; a negative errno on failure.
 *         See i2c1722_write() for the error details.
 */
int i2c1722_write_read(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr,
                       const uint8_t *wbuf, size_t wlen, uint8_t *rbuf, size_t rlen);

#ifdef __cplusplus
}
#endif
