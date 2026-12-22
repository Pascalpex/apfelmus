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

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "avtp/Udp.h"
#include "avtp/acf/Gbb.h"
#include "avtp/acf/Ntscf.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Maximum payload of one ACF_GBB message in bytes: 511 quadlets
 * (9-bit acf_msg_length) minus the ACF_GBB header.
 */
#define GBB1722_MAX_PAYLOAD (511 * 4 - AVTP_GBB_HEADER_LEN)

/**
 * Size of an ACF_GBB message with the given payload length in bytes,
 * including the padding to a quadlet boundary.
 */
#define GBB1722_MSG_SIZE(payload_len) (AVTP_GBB_HEADER_LEN + (((payload_len) + 3) & ~3u))

/**
 * Size of a frame with the UDP encapsulation header, an NTSCF version 0
 * header and one ACF_GBB message with the given payload length in bytes.
 */
#define GBB1722_PDU_SIZE(payload_len) \
    (AVTP_UDP_HEADER_LEN + AVTP_NTSCF_HEADER_LEN_V0 + GBB1722_MSG_SIZE(payload_len))

/**
 * Creates an ACF_GBB write request (op = 1). The payload contains the target
 * address byte with rd = 0, followed by the data. See IEEE Std. 1722-2025,
 * Figure M.3.
 *
 * @param buf Buffer for the message, at least GBB1722_MSG_SIZE(1 + len) bytes.
 * @param buf_size Size of buf in bytes.
 * @param txn Value of the transaction_num field.
 * @param bus_id Value of the byte_bus_id field (11 bits).
 * @param addr 7-bit I2C target address.
 * @param data Bytes to write. May be NULL if len is 0.
 * @param len Number of bytes in data.
 * @returns Length of the message in bytes, or -1 on invalid arguments.
 */
int gbb_build_write(uint8_t *buf, size_t buf_size, uint8_t txn, uint16_t bus_id, uint8_t addr,
                    const uint8_t *data, size_t len);

/**
 * Creates an ACF_GBB read request (op = 0). The payload contains the target
 * address byte with rd = 1, followed by the bytes to write before the read
 * (e.g. a register address). The read_size field is set to rlen. See IEEE
 * Std. 1722-2025, Figure M.7.
 *
 * @param buf Buffer for the message, at least GBB1722_MSG_SIZE(1 + wlen) bytes.
 * @param buf_size Size of buf in bytes.
 * @param txn Value of the transaction_num field.
 * @param bus_id Value of the byte_bus_id field (11 bits).
 * @param addr 7-bit I2C target address.
 * @param wdata Bytes to write before the read. May be NULL if wlen is 0.
 * @param wlen Number of bytes in wdata.
 * @param rlen Number of bytes to read, 1 to 2047.
 * @returns Length of the message in bytes, or -1 on invalid arguments.
 */
int gbb_build_write_read(uint8_t *buf, size_t buf_size, uint8_t txn, uint16_t bus_id,
                         uint8_t addr, const uint8_t *wdata, size_t wlen, size_t rlen);

/**
 * Creates the ACF_GBB response to a request (rsp = 1). The fields
 * transaction_num, byte_bus_id and op are copied from the request. The
 * payload contains the read data of a read response and is empty for a write
 * response. See IEEE Std. 1722-2025, Figures M.4 and M.8.
 *
 * @param buf Buffer for the message, at least GBB1722_MSG_SIZE(len) bytes.
 * @param buf_size Size of buf in bytes.
 * @param req ACF_GBB request to answer.
 * @param err Value of the err field: true if the request failed.
 * @param data Read data. May be NULL if len is 0.
 * @param len Number of bytes in data. If err is set, this can be less than the
 *            requested read_size (Annex M, Note in M.2.3).
 * @returns Length of the message in bytes, or -1 on invalid arguments.
 */
int gbb_build_response(uint8_t *buf, size_t buf_size, const Avtp_Gbb_t *req, bool err,
                       const uint8_t *data, size_t len);

/**
 * Creates an IEEE 1722 frame with an NTSCF version 0 header that carries one
 * ACF_GBB message.
 *
 * @param pdu Buffer for the frame.
 * @param pdu_size Size of pdu in bytes.
 * @param use_udp Non-zero to prepend the UDP encapsulation header (Annex J).
 * @param stream_id Value of the stream_id field.
 * @param seq_num Value of the sequence_num field, and of the encapsulation
 *                sequence number if use_udp is set.
 * @param msg ACF_GBB message, as created by gbb_build_write() or
 *            gbb_build_write_read().
 * @param msg_len Length of msg in bytes.
 * @returns Length of the frame in bytes, or -1 on invalid arguments.
 */
int gbb_to_avtp(uint8_t *pdu, size_t pdu_size, int use_udp, uint64_t stream_id, uint32_t seq_num,
                const uint8_t *msg, size_t msg_len);

/**
 * Validates a received IEEE 1722 frame and returns the ACF_GBB message it
 * carries. The frame has to contain exactly one ACF_GBB message. The message
 * is not copied, msg points into pdu.
 *
 * @param pdu Received frame.
 * @param pdu_length Length of pdu in bytes.
 * @param use_udp Non-zero if the frame starts with the UDP encapsulation header.
 * @param stream_id Expected value of the stream_id field.
 * @param msg Set to the ACF_GBB message inside pdu.
 * @param seq_num Set to the value of the sequence_num field.
 * @returns 0 on success, or -1 if the frame is invalid.
 */
int avtp_to_gbb(const uint8_t *pdu, size_t pdu_length, int use_udp, uint64_t stream_id,
                const Avtp_Gbb_t **msg, uint32_t *seq_num);

#ifdef __cplusplus
}
#endif
