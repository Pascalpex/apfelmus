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
 * Unit tests for packing and unpacking ACF-I2C messages in IEEE 1722
 * NTSCF and TSCF frames (src/common/i2c1722.c).
 *
 * The tests verify the wire representation, encode/decode round trips,
 * format and version handling, and rejection of invalid or incompatible
 * input data.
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

/*
 * Helper used by the tests to create one ACF-I2C message.
 * It sets the requested I2C command code, transaction number and data byte,
 * and assigns the message to I2C bus 0.
 */
static void create_msg(i2c1722_message_t *message, uint8_t code, uint8_t txn, uint8_t data)
{
    memset(message, 0, sizeof(*message));
    message->code = code;
    message->transaction_num = txn;
    message->exception_code = AVTP_I2C_EXC_NONE;
    message->data = data;
    message->bus_id = 0;
}

typedef struct {
    uint8_t response[I2C1722_MAX_PDU_SIZE(1)];
    size_t response_length;
    i2c1722_acf_format_t acf_format;
    int sends;
} fake_link_t;

static int fake_link_send(void *context, const uint8_t *pdu, size_t length)
{
    fake_link_t *fake = (fake_link_t *)context;
    i2c1722_message_t requests[I2C1722_MAX_MSGS];
    i2c1722_message_t response;
    memset(&response, 0, sizeof(response));
    uint32_t seq_num;
    uint64_t timestamp;
    int count = avtp_to_i2c(pdu, length, 1, AVTP_FORMAT_NTSCF, fake->acf_format,
                            I2C1722_CONTROLLER_STREAM_ID, requests,
                            I2C1722_MAX_MSGS, &seq_num, &timestamp);

    if (count <= 0) {
        return -1;
    }

    response.code = AVTP_I2C_CODE_TR5;
    response.transaction_num = requests[0].transaction_num;
    response.bus_id = requests[0].bus_id;
    int response_length = i2c_to_avtp(
        fake->response, sizeof(fake->response), 1, AVTP_FORMAT_NTSCF,
        fake->acf_format, AVTPDU_VERSION_0, I2C1722_TARGET_STREAM_ID,
        seq_num, 0, &response, 1);
    if (response_length <= 0) {
        return -1;
    }

    fake->response_length = (size_t)response_length;
    fake->sends++;
    return 0;
}

static int fake_link_recv(void *context, uint8_t *pdu, size_t max_length)
{
    fake_link_t *fake = (fake_link_t *)context;

    if (fake->response_length > max_length) {
        return -1;
    }

    memcpy(pdu, fake->response, fake->response_length);
    return (int)fake->response_length;
}

static int fake_link_timestamp(void *context, uint64_t *timestamp)
{
    (void)context;
    *timestamp = 0;
    return 0;
}

/*
 * Test: i2c1722_wire_format
 *
 * Encodes one CR1 ACF-I2C request into an NTSCF Version 0 frame with the
 * additional UDP encapsulation header enabled. It compares the complete
 * encoded frame byte by byte against an expected byte sequence. This checks
 * the layout and values of the UDP encapsulation header, NTSCF header,
 * Stream ID and ACF-I2C message.
 */
static void i2c1722_wire_format(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(1)];
    i2c1722_message_t msgs;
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
    AVTP_FORMAT_NTSCF,
    I2C1722_ACF_FULL,
    AVTPDU_VERSION_0,
    I2C1722_CONTROLLER_STREAM_ID,
    0,
    0,
    &msgs,
    1),
                     sizeof(expected));
    assert_memory_equal(pdu, expected, sizeof(expected));
}

static void i2c1722_brief_wire_format(void **state)
{
    (void)state;
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(1)];
    i2c1722_message_t req;
    i2c1722_message_t rsp[MAX_MSGS];
    uint32_t seq = 0;
    uint64_t received_timestamp = 0;
    const uint8_t expected[] = {
        0x00, 0x00, 0x00, 0x00, /* UDP encapsulation */
        0x82, 0x80, 0x08, 0x00, /* NTSCF V0, eight-byte ACF payload */
        0xAA, 0xBB, 0xCC, 0xDD, /* stream_id */
        0xEE, 0xFF, 0x00, 0x10,
        0x20, 0x02, 0x00, 0x00, /* ACF_I2C_BRIEF, length = two quadlets */
        0x00, 0x05, 0x00, 0x90, /* CR1, transaction_num = 5, address 0x48 + write */
    };

    create_msg(&req, AVTP_I2C_CODE_CR1, 0x05, 0x48 << 1);
    int len = i2c_to_avtp(
        pdu, sizeof(pdu), 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_BRIEF,
        AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID, 0, 0, &req, 1);

    assert_int_equal(len, sizeof(expected));
    assert_memory_equal(pdu, expected, sizeof(expected));
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_BRIEF,
                    I2C1722_CONTROLLER_STREAM_ID, rsp, MAX_MSGS, &seq,
                    &received_timestamp),
        1);
    assert_memory_equal(&rsp[0], &req, sizeof(req));

    /* A peer configured for the other ACF layout must reject this frame. */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    I2C1722_CONTROLLER_STREAM_ID, rsp, MAX_MSGS, &seq,
                    &received_timestamp),
        -1);

    const uint64_t expected_tscf_timestamp = 0x123456789ABCDEF0ULL;
    len = i2c_to_avtp(
        pdu, sizeof(pdu), 1, AVTP_FORMAT_TSCF, I2C1722_ACF_BRIEF,
        AVTPDU_VERSION_1, I2C1722_CONTROLLER_STREAM_ID, 9,
        expected_tscf_timestamp, &req, 1);
    assert_true(len > 0);
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_TSCF, I2C1722_ACF_BRIEF,
                    I2C1722_CONTROLLER_STREAM_ID, rsp, MAX_MSGS, &seq,
                    &received_timestamp),
        1);
    assert_int_equal(seq, 9);
    assert_int_equal(received_timestamp, expected_tscf_timestamp);
    assert_memory_equal(&rsp[0], &req, sizeof(req));

    req.message_timestamp = 1;
    assert_int_equal(
        i2c_to_avtp(pdu, sizeof(pdu), 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_BRIEF,
                    AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID, 0, 0,
                    &req, 1),
        -1);
}

static void i2c1722_controller_uses_selected_acf_format(void **state)
{
    (void)state;
    const i2c1722_acf_format_t formats[] = {
        I2C1722_ACF_FULL,
        I2C1722_ACF_BRIEF
    };
    const uint8_t value = 0x42;

    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++) {
        fake_link_t fake;
        memset(&fake, 0, sizeof(fake));
        fake.acf_format = formats[i];

        struct i2c1722_link link;
        memset(&link, 0, sizeof(link));
        link.send = fake_link_send;
        link.recv = fake_link_recv;
        link.ctx = &fake;
        link.use_udp = 1;
        link.format = AVTP_FORMAT_NTSCF;
        link.acf_format = formats[i];
        link.avtp_version = AVTPDU_VERSION_0;
        link.get_timestamp = fake_link_timestamp;

        assert_int_equal(i2c1722_write(&link, 0, 0x50, &value, 1), 0);
        assert_int_equal(fake.sends, 1);
        assert_true(fake.response_length > 0);
    }
}

/*
 * Test: i2c1722_round_trip
 *
 * Encodes three ACF-I2C messages into an NTSCF Version 0 frame and decodes
 * the frame again. The test runs once without the additional UDP
 * encapsulation header and once with it. It verifies the decoded message
 * count, sequence number, message contents and the fact that NTSCF does not
 * return a TSCF timestamp.
 */
static void i2c1722_round_trip(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    i2c1722_message_t req[3];
    i2c1722_message_t rsp[MAX_MSGS];
    uint32_t seq = 0;
    uint64_t received_timestamp = 0;

    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR3, 2, 0x00);
    create_msg(&req[2], AVTP_I2C_CODE_CR3, 3, 0x10);

    for (int use_udp = 0; use_udp <= 1; use_udp++) {
        int len = i2c_to_avtp(pdu, sizeof(pdu), use_udp,
            AVTP_FORMAT_NTSCF,
            I2C1722_ACF_FULL,
            AVTPDU_VERSION_0,
            I2C1722_CONTROLLER_STREAM_ID,
            42,
            0,
            req, 3);
        assert_true(len > 0);
        assert_int_equal(avtp_to_i2c(
            pdu, (size_t)len, use_udp,
            AVTP_FORMAT_NTSCF,
            I2C1722_ACF_FULL,
            I2C1722_CONTROLLER_STREAM_ID,
            rsp, MAX_MSGS, &seq, &received_timestamp), 3);
        assert_int_equal(seq, 42);
        assert_memory_equal(rsp, req, sizeof(req));
        assert_int_equal(received_timestamp, 0);
    }
}

/*
 * Test: i2c1722_round_trip_v1
 *
 * Checks NTSCF Version 1 encoding and decoding with UDP encapsulation.
 * One ACF-I2C message is encoded, decoded and compared with the original.
 * The test also checks the expected total frame length, the sequence number
 * and that the decoded timestamp remains zero because NTSCF has no TSCF
 * timestamp field.
 */
static void i2c1722_round_trip_v1(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    i2c1722_message_t req;
    i2c1722_message_t rsp[MAX_MSGS];
    uint32_t seq = 0;
    uint64_t received_timestamp = 0;

    create_msg(&req, AVTP_I2C_CODE_CR7, 9, 0);
    req.mtv = true;
    req.message_timestamp = 0x0123456789ABCDEFULL;

    int len =
        i2c_to_avtp(pdu, sizeof(pdu), 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    AVTPDU_VERSION_1, I2C1722_TARGET_STREAM_ID, 7, 0, &req, 1);
    assert_int_equal(len, AVTP_UDP_HEADER_LEN + AVTP_NTSCF_HEADER_LEN_V1 + AVTP_I2C_HEADER_LEN);

    assert_int_equal(
        avtp_to_i2c(
            pdu, (size_t)len, 1,
            AVTP_FORMAT_NTSCF,
            I2C1722_ACF_FULL,
            I2C1722_TARGET_STREAM_ID,
            rsp, MAX_MSGS, &seq, &received_timestamp), 1);
    assert_int_equal(seq, 7);
    assert_memory_equal(&rsp[0], &req, sizeof(req));
    assert_int_equal(received_timestamp, 0);
}

/*
 * Test: i2c1722_pack_invalid
 *
 * Checks that i2c_to_avtp() rejects invalid encoding inputs: a NULL output
 * PDU buffer, a NULL message array, zero messages and an output buffer that
 * is one byte too small. It also verifies that a buffer with exactly the
 * required capacity is accepted.
 */
static void i2c1722_pack_invalid(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    i2c1722_message_t req[2];

    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR4, 2, 0);

    /* Missing buffers and zero messages must be rejected. */
    assert_int_equal(
        i2c_to_avtp(NULL, sizeof(pdu), 1, AVTP_FORMAT_NTSCF,
                    I2C1722_ACF_FULL, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
                    0, 0, req, 2), -1);

    assert_int_equal(
        i2c_to_avtp(pdu, sizeof(pdu), 1, AVTP_FORMAT_NTSCF,
                    I2C1722_ACF_FULL, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
                    0, 0, NULL, 2), -1);

    assert_int_equal(
        i2c_to_avtp(pdu, sizeof(pdu), 1, AVTP_FORMAT_NTSCF,
                    I2C1722_ACF_FULL, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
                    0, 0, req, 0), -1);

    /* A buffer one byte too small must fail; an exact-fit buffer must work. */
    const size_t needed =
        AVTP_UDP_HEADER_LEN +
        AVTP_NTSCF_HEADER_LEN_V0 +
        2 * AVTP_I2C_HEADER_LEN;

    int exact_len = i2c_to_avtp(
        pdu, needed, 1, AVTP_FORMAT_NTSCF,
        I2C1722_ACF_FULL, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
        0, 0, req, 2);

    int short_len = i2c_to_avtp(
        pdu, needed - 1, 1, AVTP_FORMAT_NTSCF,
        I2C1722_ACF_FULL, AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID,
        0, 0, req, 2);

    assert_int_equal(exact_len, (int)needed);
    assert_int_equal(short_len, -1);
}

/*
 * Test: i2c1722_unpack_invalid
 *
 * Checks that avtp_to_i2c() rejects frames that do not match the expected
 * Stream ID, frames truncated relative to their announced NTSCF data length,
 * frames containing more I2C messages than the output array can hold, and
 * calls with missing required output pointers.
 */
static void i2c1722_unpack_invalid(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    i2c1722_message_t req[2];
    i2c1722_message_t rsp[MAX_MSGS];
    uint32_t seq;
    uint64_t received_timestamp = 0;

    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR4, 2, 0);
    int len =
        i2c_to_avtp(pdu, sizeof(pdu), 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID, 0, 0, req, 2);
    assert_true(len > 0);

    /* A frame from a different Stream ID must be rejected. */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, &seq, &received_timestamp), -1);

    /* A truncated frame must be rejected. */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len - 1, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, &seq, &received_timestamp),
        -1);

    /* The output array is too small for the two decoded messages. */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    I2C1722_TARGET_STREAM_ID, rsp, 1, &seq, &received_timestamp),
        -1);

    /* Required output pointers must not be NULL. */
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    I2C1722_TARGET_STREAM_ID, NULL, MAX_MSGS, &seq, &received_timestamp), -1);
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, NULL, &received_timestamp), -1);
}

/*
 * Test: i2c1722_unpack_other_acf_type
 *
 * Modifies the ACF message type from ACF-I2C to ACF-CAN after constructing
 * the message. Encoding is expected to succeed, but decoding through
 * avtp_to_i2c() must reject the frame because the payload is not an
 * ACF-I2C message.
 */
static void i2c1722_unpack_other_acf_type(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    i2c1722_message_t req;
    i2c1722_message_t rsp[MAX_MSGS];
    uint32_t seq;
    uint64_t received_timestamp = 0;

    create_msg(&req, AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    int len = i2c_to_avtp(
        pdu, sizeof(pdu), 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
        AVTPDU_VERSION_0, I2C1722_CONTROLLER_STREAM_ID, 0, 0, &req, 1);
    assert_true(len > 0);
    uint8_t *acf = pdu + AVTP_UDP_HEADER_LEN + AVTP_NTSCF_HEADER_LEN_V0;
    Avtp_AcfCommon_SetAcfMsgType((Avtp_AcfCommon_t *)acf, AVTP_ACF_TYPE_CAN);
    assert_int_equal(
        avtp_to_i2c(pdu, (size_t)len, 1, AVTP_FORMAT_NTSCF, I2C1722_ACF_FULL,
                    I2C1722_TARGET_STREAM_ID, rsp, MAX_MSGS, &seq, &received_timestamp), -1);
}

/*
 * Test: i2c1722_round_trip_tscf_v1
 *
 * Checks the TSCF Version 1 path independently of NTSCF. It encodes two
 * ACF-I2C messages with a known sequence number and 64-bit timestamp, then
 * decodes the frame and verifies the message count, sequence number,
 * timestamp and contents of both messages.
 */
static void i2c1722_round_trip_tscf_v1(void **state)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(MAX_MSGS)];
    i2c1722_message_t req[2];
    i2c1722_message_t rsp[MAX_MSGS];
    uint64_t received_timestamp = 0;

    const uint32_t expected_seq = 42;
    const uint64_t expected_timestamp = 0x123456789ABCDEF0ULL;

    create_msg(&req[0], AVTP_I2C_CODE_CR1, 1, 0x50 << 1);
    create_msg(&req[1], AVTP_I2C_CODE_CR4, 2, 0);

    int len = i2c_to_avtp(
        pdu, sizeof(pdu), 1,
        AVTP_FORMAT_TSCF,
        I2C1722_ACF_FULL,
        AVTPDU_VERSION_1,
        I2C1722_CONTROLLER_STREAM_ID,
        expected_seq,
        expected_timestamp,
        req, 2);

    assert_true(len > 0);

    uint32_t seq = 0;

    int count = avtp_to_i2c(
        pdu, (size_t)len, 1,
        AVTP_FORMAT_TSCF,
        I2C1722_ACF_FULL,
        I2C1722_CONTROLLER_STREAM_ID,
        rsp, MAX_MSGS, &seq, &received_timestamp);

    assert_int_equal(count, 2);
    assert_int_equal(seq, expected_seq);
    assert_int_equal(received_timestamp, expected_timestamp);

    assert_memory_equal(&rsp[0], &req[0], sizeof(i2c1722_message_t));
    assert_memory_equal(&rsp[1], &req[1], sizeof(i2c1722_message_t));
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        /* Valid NTSCF wire-format and round-trip tests. */
        cmocka_unit_test(i2c1722_wire_format),
        cmocka_unit_test(i2c1722_brief_wire_format),
        cmocka_unit_test(i2c1722_controller_uses_selected_acf_format),
        cmocka_unit_test(i2c1722_round_trip),
        cmocka_unit_test(i2c1722_round_trip_v1),

        /* Invalid encoder inputs and insufficient output-buffer capacity. */
        cmocka_unit_test(i2c1722_pack_invalid),

        /* Invalid or incompatible frames presented to the decoder. */
        cmocka_unit_test(i2c1722_unpack_invalid),
        cmocka_unit_test(i2c1722_unpack_other_acf_type),

        /* Valid TSCF Version 1 encode/decode round trip. */
        cmocka_unit_test(i2c1722_round_trip_tscf_v1),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
