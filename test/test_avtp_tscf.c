#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <string.h>

#include <cmocka.h>

#include "avtp_tscf.h"
#include "avtp/acf/Tscf.h"
#include "avtp/Udp.h"

#define TEST_STREAM_ID 0x1122334455667788ULL
#define TEST_SEQ_NUM   0x12345678U
#define TEST_TIMESTAMP 0x1122334455667788ULL

static const uint8_t test_payload[] = {
    0x10, 0x20, 0x30, 0x40,
    0x50, 0x60, 0x70, 0x80
};

/*
 * Tests successful TSCF V0 encoding and decoding.
 * Verifies that the decoded payload, sequence number and timestamp
 * match the original values.
 */
static void test_tscf_roundtrip_v0(void **state)
{
    (void)state;

    uint8_t pdu[256];

    uint32_t seq_num = 0x78;
    uint64_t timestamp = 0x11223344;

    int encoded_len = avtp_tscf_encode(
        pdu, sizeof(pdu),
        0,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        seq_num,
        timestamp,
        test_payload,
        sizeof(test_payload));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_payload = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;
    uint64_t decoded_timestamp = 0;

    int ret = avtp_tscf_decode(
        pdu, (size_t)encoded_len,
        0,
        TEST_STREAM_ID,
        &decoded_payload,
        &decoded_len,
        &decoded_seq,
        &decoded_timestamp);

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, sizeof(test_payload));
    assert_int_equal(decoded_seq, seq_num);
    assert_int_equal(decoded_timestamp, timestamp);
    assert_memory_equal(decoded_payload, test_payload, sizeof(test_payload));
}

/*
 * Tests successful TSCF V1 encoding and decoding.
 * Verifies that the decoded payload, sequence number and timestamp
 * match the original values.
 */
static void test_tscf_roundtrip_v1(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_tscf_encode(
        pdu, sizeof(pdu),
        0,
        AVTPDU_VERSION_1,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        TEST_TIMESTAMP,
        test_payload,
        sizeof(test_payload));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_payload = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;
    uint64_t decoded_timestamp = 0;

    int ret = avtp_tscf_decode(
        pdu, (size_t)encoded_len,
        0,
        TEST_STREAM_ID,
        &decoded_payload,
        &decoded_len,
        &decoded_seq,
        &decoded_timestamp);

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, sizeof(test_payload));
    assert_int_equal(decoded_seq, TEST_SEQ_NUM);
    assert_int_equal(decoded_timestamp, TEST_TIMESTAMP);
    assert_memory_equal(decoded_payload, test_payload, sizeof(test_payload));
}

/*
 * Tests successful TSCF V0 encoding and decoding with UDP
 * encapsulation enabled.
 */
static void test_tscf_roundtrip_v0_udp(void **state)
{
    (void)state;

    uint8_t pdu[256];
    uint32_t seq_num = 0x78;
    uint64_t timestamp = 0x11223344;

    int encoded_len = avtp_tscf_encode(
        pdu, sizeof(pdu), 1,
        AVTPDU_VERSION_0, TEST_STREAM_ID,
        seq_num, timestamp,
        test_payload, sizeof(test_payload));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_payload = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;
    uint64_t decoded_timestamp = 0;

    int ret = avtp_tscf_decode(
        pdu, (size_t)encoded_len, 1, TEST_STREAM_ID,
        &decoded_payload, &decoded_len,
        &decoded_seq, &decoded_timestamp);

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, sizeof(test_payload));
    assert_int_equal(decoded_seq, seq_num);
    assert_int_equal(decoded_timestamp, timestamp);
    assert_memory_equal(decoded_payload, test_payload, sizeof(test_payload));
}

/*
 * Tests successful TSCF V1 encoding and decoding with UDP
 * encapsulation enabled.
 */
static void test_tscf_roundtrip_v1_udp(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_tscf_encode(
        pdu, sizeof(pdu), 1,
        AVTPDU_VERSION_1, TEST_STREAM_ID,
        TEST_SEQ_NUM, TEST_TIMESTAMP,
        test_payload, sizeof(test_payload));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_payload = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;
    uint64_t decoded_timestamp = 0;

    int ret = avtp_tscf_decode(
        pdu, (size_t)encoded_len, 1, TEST_STREAM_ID,
        &decoded_payload, &decoded_len,
        &decoded_seq, &decoded_timestamp);

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, sizeof(test_payload));
    assert_int_equal(decoded_seq, TEST_SEQ_NUM);
    assert_int_equal(decoded_timestamp, TEST_TIMESTAMP);
    assert_memory_equal(decoded_payload, test_payload, sizeof(test_payload));
}

/*
 * Tests that decoding rejects a packet with an unexpected Stream ID.
 */
static void test_tscf_wrong_stream_id(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_tscf_encode(
        pdu, sizeof(pdu), 0,
        AVTPDU_VERSION_1, TEST_STREAM_ID,
        TEST_SEQ_NUM, TEST_TIMESTAMP,
        test_payload, sizeof(test_payload));

    assert_true(encoded_len > 0);

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;

    int ret = avtp_tscf_decode(
        pdu, (size_t)encoded_len, 0,
        TEST_STREAM_ID + 1,
        &payload, &payload_len, &seq_num, &timestamp);

    assert_int_equal(ret, -1);
}

/*
 * Tests that decoding rejects a packet whose supplied length is
 * shorter than the encoded packet length.
 */
static void test_tscf_truncated_packet(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_tscf_encode(
        pdu, sizeof(pdu), 0,
        AVTPDU_VERSION_1, TEST_STREAM_ID,
        TEST_SEQ_NUM, TEST_TIMESTAMP,
        test_payload, sizeof(test_payload));

    assert_true(encoded_len > 0);

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;

    int ret = avtp_tscf_decode(
        pdu, (size_t)encoded_len - 1, 0,
        TEST_STREAM_ID,
        &payload, &payload_len, &seq_num, &timestamp);

    assert_int_equal(ret, -1);
}

/*
 * Tests encoder input validation, including NULL pointers and
 * an unsupported AVTP version.
 */
static void test_tscf_invalid_arguments(void **state)
{
    (void)state;

    uint8_t pdu[256];

    assert_int_equal(
        avtp_tscf_encode(
            NULL, sizeof(pdu), 0,
            AVTPDU_VERSION_0, TEST_STREAM_ID,
            0x78, 0x11223344,
            test_payload, sizeof(test_payload)),
        -1);

    assert_int_equal(
        avtp_tscf_encode(
            pdu, sizeof(pdu), 0,
            AVTPDU_VERSION_0, TEST_STREAM_ID,
            0x78, 0x11223344,
            NULL, sizeof(test_payload)),
        -1);

    assert_int_equal(
        avtp_tscf_encode(
            pdu, sizeof(pdu), 0,
            0xFF, TEST_STREAM_ID,
            TEST_SEQ_NUM, TEST_TIMESTAMP,
            test_payload, sizeof(test_payload)),
        -1);
}

/*
 * Tests that the V0 encoder rejects a sequence number exceeding
 * the 8-bit limit.
 */
static void test_tscf_v0_sequence_overflow(void **state)
{
    (void)state;

    uint8_t pdu[256];

    assert_int_equal(
        avtp_tscf_encode(
            pdu, sizeof(pdu), 0,
            AVTPDU_VERSION_0, TEST_STREAM_ID,
            256, 0x11223344,
            test_payload, sizeof(test_payload)),
        -1);
}

/*
 * Tests that the V0 encoder rejects a timestamp exceeding
 * the 32-bit limit.
 */
static void test_tscf_v0_timestamp_overflow(void **state)
{
    (void)state;

    uint8_t pdu[256];

    assert_int_equal(
        avtp_tscf_encode(
            pdu, sizeof(pdu), 0,
            AVTPDU_VERSION_0, TEST_STREAM_ID,
            0x78, 0x100000000ULL,
            test_payload, sizeof(test_payload)),
        -1);
}

/*
 * Tests that the decoder rejects NULL pointers for required arguments.
 */
static void test_tscf_decode_null_arguments(void **state)
{
    (void)state;

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;

    assert_int_equal(
        avtp_tscf_decode(
            NULL, 64, 0, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, &timestamp),
        -1);

    assert_int_equal(
        avtp_tscf_decode(
            test_payload, sizeof(test_payload), 0, TEST_STREAM_ID,
            NULL, &payload_len, &seq_num, &timestamp),
        -1);

    assert_int_equal(
        avtp_tscf_decode(
            test_payload, sizeof(test_payload), 0, TEST_STREAM_ID,
            &payload, NULL, &seq_num, &timestamp),
        -1);

    assert_int_equal(
        avtp_tscf_decode(
            test_payload, sizeof(test_payload), 0, TEST_STREAM_ID,
            &payload, &payload_len, NULL, &timestamp),
        -1);

    assert_int_equal(
        avtp_tscf_decode(
            test_payload, sizeof(test_payload), 0, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, NULL),
        -1);
}

/*
 * Tests that the decoder rejects an incomplete TSCF V0 header.
 */
static void test_tscf_decode_short_v0_header(void **state)
{
    (void)state;

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;
    uint8_t pdu[AVTP_TSCF_HEADER_LEN_V0] = {0};

    assert_int_equal(
        avtp_tscf_decode(
            pdu, sizeof(pdu) - 1, 0, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, &timestamp),
        -1);
}

/*
 * Tests that the decoder rejects an incomplete TSCF V1 header.
 */
static void test_tscf_decode_short_v1_header(void **state)
{
    (void)state;

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;
    uint8_t pdu[AVTP_TSCF_HEADER_LEN_V1] = {0};

    assert_int_equal(
        avtp_tscf_decode(
            pdu, sizeof(pdu) - 1, 0, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, &timestamp),
        -1);
}

/*
 * Tests that the encoder and decoder reject an invalid use_udp value.
 */
static void test_tscf_invalid_udp_flags(void **state)
{
    (void)state;

    uint8_t pdu[256];

    assert_int_equal(
        avtp_tscf_encode(
            pdu, sizeof(pdu), 2,
            AVTPDU_VERSION_1, TEST_STREAM_ID,
            TEST_SEQ_NUM, TEST_TIMESTAMP,
            test_payload, sizeof(test_payload)),
        -1);

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;

    assert_int_equal(
        avtp_tscf_decode(
            pdu, sizeof(pdu), 2, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, &timestamp),
        -1);
}

/*
 * Tests that the decoder rejects an incomplete V0 header when
 * UDP encapsulation is enabled.
 */
static void test_tscf_decode_short_v0_udp_header(void **state)
{
    (void)state;

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;

    uint8_t pdu[AVTP_UDP_HEADER_LEN + AVTP_TSCF_HEADER_LEN_V0 - 1] = {0};

    assert_int_equal(
        avtp_tscf_decode(
            pdu, sizeof(pdu), 1, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, &timestamp),
        -1);
}

/*
 * Tests that the decoder rejects an incomplete V1 header when
 * UDP encapsulation is enabled.
 */
static void test_tscf_decode_short_v1_udp_header(void **state)
{
    (void)state;

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;

    uint8_t pdu[AVTP_UDP_HEADER_LEN + AVTP_TSCF_HEADER_LEN_V1 - 1] = {0};

    assert_int_equal(
        avtp_tscf_decode(
            pdu, sizeof(pdu), 1, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, &timestamp),
        -1);
}

/*
 * Tests output buffer size validation: encoding must fail when the
 * buffer is too small and succeed when it is exactly large enough.
 */
static void test_tscf_encode_buffer_size(void **state)
{
    (void)state;

    uint8_t pdu[256];

    size_t header_len = AVTP_TSCF_HEADER_LEN_V1;
    size_t required_len = header_len + sizeof(test_payload);

    /* Buffer one byte too small */
    assert_int_equal(
        avtp_tscf_encode(
            pdu, required_len - 1, 0,
            AVTPDU_VERSION_1, TEST_STREAM_ID,
            TEST_SEQ_NUM, TEST_TIMESTAMP,
            test_payload, sizeof(test_payload)),
        -1);

    /* Buffer exactly large enough */
    assert_int_equal(
        avtp_tscf_encode(
            pdu, required_len, 0,
            AVTPDU_VERSION_1, TEST_STREAM_ID,
            TEST_SEQ_NUM, TEST_TIMESTAMP,
            test_payload, sizeof(test_payload)),
        (int)required_len);
}

/*
 * Tests encoding and decoding with the maximum supported V0
 * sequence number (8 bits) and timestamp (32 bits).
 */
static void test_tscf_v0_max_values(void **state)
{
    (void)state;

    uint8_t pdu[256];

    assert_true(
        avtp_tscf_encode(
            pdu, sizeof(pdu), 0,
            AVTPDU_VERSION_0, TEST_STREAM_ID,
            UINT8_MAX, UINT32_MAX,
            test_payload, sizeof(test_payload)) > 0);

    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    uint32_t seq_num = 0;
    uint64_t timestamp = 0;

    size_t pdu_len = AVTP_TSCF_HEADER_LEN_V0 + sizeof(test_payload);

    assert_int_equal(
        avtp_tscf_decode(
            pdu, pdu_len, 0, TEST_STREAM_ID,
            &payload, &payload_len, &seq_num, &timestamp),
        0);

    assert_int_equal(seq_num, UINT8_MAX);
    assert_int_equal(timestamp, UINT32_MAX);
    assert_int_equal(payload_len, sizeof(test_payload));
}


int main(void)
{
    const struct CMUnitTest tests[] = {
    cmocka_unit_test(test_tscf_roundtrip_v0),
    cmocka_unit_test(test_tscf_roundtrip_v1),
    cmocka_unit_test(test_tscf_roundtrip_v0_udp),
    cmocka_unit_test(test_tscf_roundtrip_v1_udp),
    cmocka_unit_test(test_tscf_wrong_stream_id),
    cmocka_unit_test(test_tscf_truncated_packet),
    cmocka_unit_test(test_tscf_invalid_arguments),
    cmocka_unit_test(test_tscf_v0_sequence_overflow),
    cmocka_unit_test(test_tscf_v0_timestamp_overflow),
    cmocka_unit_test(test_tscf_decode_null_arguments),
    cmocka_unit_test(test_tscf_decode_short_v0_header),
    cmocka_unit_test(test_tscf_decode_short_v1_header),
    cmocka_unit_test(test_tscf_invalid_udp_flags),
    cmocka_unit_test(test_tscf_decode_short_v0_udp_header),
    cmocka_unit_test(test_tscf_decode_short_v1_udp_header),
    cmocka_unit_test(test_tscf_encode_buffer_size),
    cmocka_unit_test(test_tscf_v0_max_values),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}