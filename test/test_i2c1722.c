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
 * Unit tests for packing / unpacking ACF_I2C messages into IEEE 1722 NTSCF frames
 * (src/common/i2c1722.c). Written in the style of the Open1722 unit tests.
 */

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>  

#if defined(__cplusplus)
extern "C" {
#include <cmocka.h>
}
#else
#include <cmocka.h>
#endif
#include <string.h>

#include "i2c1722.h"
#include "avtp_i2c_codes.h"

#define MAX_MSGS 4

static void create_msg(Avtp_I2C_t *msgs, uint8_t code, uint8_t txn, uint8_t data)
{
    Avtp_I2C_CreateAcfMessage(msgs, code, false, txn, 0, AVTP_I2C_EXC_NONE, data);
    Avtp_I2C_SetI2CBusId(msgs, 0);
}

/* One request packed with UDP encapsulation, byte by byte (Figure 89, NTSCF header). */
static void i2c1722_wire_format(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(1)];
    Avtp_I2C_t msgs;
    const uint8_t expected[] = {
        0x00, 0x00, 0x00, 0x00, /* UDP encapsulation: encapsulation_seq_no = 0 */
        0x82, 0x80, 0x10, 0x00, /* NTSCF: subtype, sv = 1, ntscf_data_length = 16, seq = 0 */
        0xAA, 0xBB, 0xCC, 0xDD, /* stream_id */
        0xEE, 0xFF, 0x00, 0x10,
        0x1E, 0x04, 0x00, 0x00, /* ACF_I2C: acf_msg_type, acf_msg_length = 4, mtv = 0 */
        0x00, 0x00, 0x00, 0x00, /* message_timestamp */
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x05, 0x00, 0x90, /* CR1, transaction_num = 5, address 0x48 + write */
    };

    memset(pdu, 0, sizeof(pdu));
    create_msg(&msgs, AVTP_I2C_CODE_CR1, 0x05, 0x48 << 1);

    assert_int_equal(i2c_to_avtp(
    pdu, sizeof(pdu), 1,
    I2C1722_FORMAT_NTSCF,  // Select NTSCF format.
    AVTPDU_VERSION_0,      // AVTP version.
    I2C1722_CONTROLLER_STREAM_ID,
    0,
    0,                     // Timestamp is unused for NTSCF.
    &msgs,
    1),
                     sizeof(expected));
    assert_memory_equal(pdu, expected, sizeof(expected));
}

/* Several messages in one frame, with and without UDP encapsulation. */
static void i2c1722_round_trip(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    Avtp_I2C_t req[3];
    Avtp_I2C_t rsp[MAX_MSGS];
    uint32_t seq = 0;
    uint64_t received_timestamp = 0;

    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR3, 2, 0x00);
    create_msg(&req[2], AVTP_I2C_CODE_CR3, 3, 0x10);

    for (int use_udp = 0; use_udp <= 1; use_udp++) {
    int len = i2c_to_avtp(pdu, sizeof(pdu), use_udp,
        I2C1722_FORMAT_NTSCF,  // Select NTSCF.
        AVTPDU_VERSION_0,      // AVTP version.
        I2C1722_CONTROLLER_STREAM_ID,
        42,                    // Sequence number.
        0,                     // Timestamp unused by NTSCF.
        req, 3);               // Messages and message count.
        assert_true(len > 0);
        assert_int_equal(avtp_to_i2c(
            pdu, (size_t)len, use_udp,
            I2C1722_FORMAT_NTSCF,       // Select NTSCF.
            I2C1722_CONTROLLER_STREAM_ID,
            rsp, MAX_MSGS, &seq, &received_timestamp), 3);
        assert_int_equal(seq, 42);
        assert_memory_equal(rsp, req, sizeof(req));
        assert_int_equal(received_timestamp, 0);  // NTSCF has no timestamp.
    }
}

/* NTSCF version 1 has a longer header (28 instead of 12 bytes). */
static void i2c1722_round_trip_v1(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    Avtp_I2C_t req;
    Avtp_I2C_t rsp[MAX_MSGS];
    uint32_t seq = 0;
    uint64_t received_timestamp = 0;

    create_msg(&req, AVTP_I2C_CODE_CR7, 9, 0);

    int len =
        i2c_to_avtp(pdu, sizeof(pdu), 1, I2C1722_FORMAT_NTSCF,AVTPDU_VERSION_1, I2C1722_TARGET_STREAM_ID, 7, 0,&req, 1);               // One I2C message.
    assert_int_equal(len, AVTP_UDP_HEADER_LEN + AVTP_NTSCF_HEADER_LEN_V1 + AVTP_I2C_HEADER_LEN);

    assert_int_equal(
    avtp_to_i2c(
        pdu, (size_t)len, 1,
        I2C1722_FORMAT_NTSCF,  // Select NTSCF.
        I2C1722_TARGET_STREAM_ID,
        rsp, MAX_MSGS, &seq, &received_timestamp), 1);
    assert_int_equal(seq, 7);
    assert_memory_equal(&rsp[0], &req, sizeof(req));
    assert_int_equal(received_timestamp, 0);
}

static void i2c1722_pack_invalid(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    Avtp_I2C_t req[2];

    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR4, 2, 0);

    /* missing buffers, no messages */
assert_int_equal(
    i2c_to_avtp(NULL, sizeof(pdu), 1, I2C1722_FORMAT_NTSCF,
                AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
                0, 0, req, 2), -1);  // Output buffer is NULL.

assert_int_equal(
    i2c_to_avtp(pdu, sizeof(pdu), 1, I2C1722_FORMAT_NTSCF,
                AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
                0, 0, NULL, 2), -1);  // Message array is NULL.
    assert_int_equal(
        i2c_to_avtp(pdu, sizeof(pdu), 1, I2C1722_FORMAT_NTSCF, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID, 0, 0, req, 0),
        -1);

    /* buffer one byte too small for two messages (I2C1722_MAX_PDU_SIZE() is sized for NTSCF v1) */
    const size_t needed =
    AVTP_UDP_HEADER_LEN +
    AVTP_NTSCF_HEADER_LEN_V0 +
    2 * AVTP_I2C_HEADER_LEN;

    int exact_len = i2c_to_avtp(
        pdu, needed, 1, I2C1722_FORMAT_NTSCF,
        AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
        0, 0, req, 2);

    int short_len = i2c_to_avtp(
        pdu, needed - 1, 1, I2C1722_FORMAT_NTSCF,
        AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
        0, 0, req, 2);

    assert_int_equal(exact_len, (int)needed);
    assert_int_equal(short_len, -1);
}

static void i2c1722_unpack_invalid(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    Avtp_I2C_t req[2];
    Avtp_I2C_t rsp[MAX_MSGS];
    uint32_t seq;
    uint64_t received_timestamp = 0;

    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR4, 2, 0);
    int len =
        i2c_to_avtp(pdu, sizeof(pdu), 1, I2C1722_FORMAT_NTSCF, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID, 0, 0, req, 2);
    assert_true(len > 0);

    /* frame of the other stream */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, I2C1722_FORMAT_NTSCF, I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, &seq, &received_timestamp), -1);

    /* frame shorter than announced in ntscf_data_length */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len - 1, 1, I2C1722_FORMAT_NTSCF,I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, &seq, &received_timestamp),
        -1);

    /* more messages than fit into the output array */
    assert_int_equal(avtp_to_i2c(pdu, (size_t)len, 1, I2C1722_FORMAT_NTSCF,I2C1722_TARGET_STREAM_ID, rsp, 1, &seq, &received_timestamp),
                     -1);

    /* missing output pointers */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, I2C1722_FORMAT_NTSCF,I2C1722_TARGET_STREAM_ID, NULL, MAX_MSGS, &seq, &received_timestamp), -1);
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, I2C1722_FORMAT_NTSCF,I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, NULL, &received_timestamp), -1);
}

/* Frames with an ACF message other than ACF_I2C are rejected. */
static void i2c1722_unpack_other_acf_type(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    Avtp_I2C_t req;
    Avtp_I2C_t rsp[MAX_MSGS];
    uint32_t seq;
    uint64_t received_timestamp = 0;

    create_msg(&req, AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    Avtp_AcfCommon_SetAcfMsgType((Avtp_AcfCommon_t *)&req, AVTP_ACF_TYPE_CAN);

    int len = i2c_to_avtp(
    pdu, sizeof(pdu), 1, I2C1722_FORMAT_NTSCF, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID, 0, 0, &req, 1);
    assert_true(len > 0);
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, I2C1722_FORMAT_NTSCF, I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, &seq, &received_timestamp), -1);
}

static void i2c1722_round_trip_tscf_v1(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    Avtp_I2C_t req[2];
    Avtp_I2C_t rsp[MAX_MSGS];
    uint64_t received_timestamp = 0;

    const uint32_t expected_seq = 42;
    const uint64_t expected_timestamp = 0x123456789ABCDEF0ULL;

    /* Create two I2C messages. */
    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR4, 2, 0);

    /* Encode the messages using TSCF version 1. */
    int len = i2c_to_avtp(
        pdu, sizeof(pdu), 1,
        I2C1722_FORMAT_TSCF,  // Select TSCF.
        AVTPDU_VERSION_1,     // Use TSCF version 1.
        I2C1722_CONTROLLER_STREAM_ID,
        expected_seq,
        expected_timestamp,
        req, 2);

    assert_true(len > 0);

    uint32_t seq = 0;

    /* Decode the TSCF PDU. */
    int count = avtp_to_i2c(
        pdu, (size_t)len, 1,
        I2C1722_FORMAT_TSCF,
        I2C1722_CONTROLLER_STREAM_ID,
        rsp, MAX_MSGS, &seq, &received_timestamp);

    assert_int_equal(count, 2);
    assert_int_equal(seq, expected_seq);
    assert_int_equal(received_timestamp, expected_timestamp);

    /* Verify both decoded I2C messages. */
    assert_memory_equal(&rsp[0], &req[0], sizeof(Avtp_I2C_t));
    assert_memory_equal(&rsp[1], &req[1], sizeof(Avtp_I2C_t));
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        /* valid frames */
        cmocka_unit_test(i2c1722_wire_format),
        cmocka_unit_test(i2c1722_round_trip),
        cmocka_unit_test(i2c1722_round_trip_v1),
        /* invalid input and frames */
        cmocka_unit_test(i2c1722_pack_invalid),
        cmocka_unit_test(i2c1722_unpack_invalid),
        cmocka_unit_test(i2c1722_unpack_other_acf_type),

        cmocka_unit_test(i2c1722_round_trip_tscf_v1),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
