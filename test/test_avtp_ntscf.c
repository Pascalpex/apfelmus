
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <string.h>

#include <cmocka.h>

#include "avtp_ntscf.h"
#include "avtp/acf/I2C.h"
#include "avtp/acf/Ntscf.h"
#include "avtp/Udp.h"
#include "avtp_i2c_codes.h"

#define TEST_STREAM_ID 0x1122334455667788ULL
#define TEST_SEQ_NUM   0x12345678

static const uint8_t test_acf[] = {
    0x10, 0x20, 0x30, 0x40,
    0x50, 0x60, 0x70, 0x80
};

static const uint8_t golden_packet_v0[] = {
    0x82, 0x80, 0x10, 0x78,
    0x11, 0x22, 0x33, 0x44,
    0x55, 0x66, 0x77, 0x88,
    0x1E, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x00, 0x42
};
static const uint8_t golden_packet_v0_udp[] = {
    0x12, 0x34, 0x56, 0x78,
    0x82, 0x80, 0x10, 0x78,
    0x11, 0x22, 0x33, 0x44,
    0x55, 0x66, 0x77, 0x88,
    0x1E, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x00, 0x42
};

static const uint8_t golden_packet_v1_udp[] = {
    0x12, 0x34, 0x56, 0x78,
    0x82, 0x90, 0x00, 0x00,
    0x12, 0x34, 0x56, 0x78,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x10, 0x78,
    0x11, 0x22, 0x33, 0x44,
    0x55, 0x66, 0x77, 0x88,
    0x1E, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x00, 0x42
};

static const uint8_t golden_packet_v1[] = {
    0x82, 0x90, 0x00, 0x00,
    0x12, 0x34, 0x56, 0x78,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x10, 0x78,
    0x11, 0x22, 0x33, 0x44,
    0x55, 0x66, 0x77, 0x88,
    0x1E, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x00, 0x42
};

static void test_ntscf_roundtrip_v0(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_ntscf_encode(
        pdu, sizeof(pdu),
        0,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        test_acf,
        sizeof(test_acf));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_acf = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;

    int ret = avtp_ntscf_decode(
        pdu, (size_t)encoded_len,
        0,
        TEST_STREAM_ID,
        &decoded_acf,
        &decoded_len,
        &decoded_seq);

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, sizeof(test_acf));
    assert_int_equal(decoded_seq, TEST_SEQ_NUM & 0xFFU);
    assert_memory_equal(decoded_acf, test_acf, sizeof(test_acf));

}

static void test_ntscf_roundtrip_v1(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_ntscf_encode(
        pdu, sizeof(pdu),
        0,
        AVTPDU_VERSION_1,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        test_acf,
        sizeof(test_acf));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_acf = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;

    int ret = avtp_ntscf_decode(
        pdu, (size_t)encoded_len,
        0,
        TEST_STREAM_ID,
        &decoded_acf,
        &decoded_len,
        &decoded_seq);

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, sizeof(test_acf));
    assert_int_equal(decoded_seq, TEST_SEQ_NUM);
    assert_memory_equal(decoded_acf, test_acf, sizeof(test_acf));
}

static void test_ntscf_roundtrip_udp(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_ntscf_encode(
        pdu, sizeof(pdu),
        1,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        test_acf,
        sizeof(test_acf));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_acf = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;

    int ret = avtp_ntscf_decode(
        pdu, (size_t)encoded_len,
        1,
        TEST_STREAM_ID,
        &decoded_acf,
        &decoded_len,
        &decoded_seq);

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, sizeof(test_acf));
    assert_int_equal(decoded_seq, TEST_SEQ_NUM & 0xFFU);
    assert_memory_equal(decoded_acf, test_acf, sizeof(test_acf));
}

static void test_ntscf_wrong_stream_id(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_ntscf_encode(
        pdu, sizeof(pdu),
        0,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        test_acf,
        sizeof(test_acf));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_acf = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;

    int ret = avtp_ntscf_decode(
        pdu, (size_t)encoded_len,
        0,
        TEST_STREAM_ID + 1,
        &decoded_acf,
        &decoded_len,
        &decoded_seq);

    assert_int_equal(ret, -1);
}

static void test_ntscf_truncated_packet(void **state)
{
    (void)state;

    uint8_t pdu[256];

    int encoded_len = avtp_ntscf_encode(
        pdu, sizeof(pdu),
        0,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        test_acf,
        sizeof(test_acf));

    assert_true(encoded_len > 0);

    const uint8_t *decoded_acf = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;

    int ret = avtp_ntscf_decode(
        pdu, (size_t)encoded_len - 1,
        0,
        TEST_STREAM_ID,
        &decoded_acf,
        &decoded_len,
        &decoded_seq);

    assert_int_equal(ret, -1);
}

static void test_ntscf_small_output_buffer(void **state)
{
    (void)state;

    uint8_t pdu[4];

    int ret = avtp_ntscf_encode(
        pdu, sizeof(pdu),
        0,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        test_acf,
        sizeof(test_acf));

    assert_int_equal(ret, -1);
}

static void test_ntscf_null_arguments(void **state)
{
    (void)state;

    uint8_t pdu[256];

    assert_int_equal(
        avtp_ntscf_encode(
            NULL, sizeof(pdu), 0,
            AVTPDU_VERSION_0,
            TEST_STREAM_ID, TEST_SEQ_NUM,
            test_acf, sizeof(test_acf)),
        -1);

    assert_int_equal(
        avtp_ntscf_encode(
            pdu, sizeof(pdu), 0,
            AVTPDU_VERSION_0,
            TEST_STREAM_ID, TEST_SEQ_NUM,
            NULL, sizeof(test_acf)),
        -1);

    assert_int_equal(
        avtp_ntscf_decode(
            NULL, sizeof(pdu), 0,
            TEST_STREAM_ID,
            NULL, NULL, NULL),
        -1);
}

static void test_encode_unsupported_version(void **state)
{
    (void)state;

    uint8_t pdu[128];
    const uint8_t acf_data[] = {
        0x11, 0x22, 0x33, 0x44
    };

    int result = avtp_ntscf_encode(
        pdu,
        sizeof(pdu),
        0,
        0xFF, /* Unsupported version */
        0x1122334455667788ULL,
        0x12345678,
        acf_data,
        sizeof(acf_data)
    );

    assert_int_equal(result, -1);
}


static void test_golden_vector_v0_encode(void **state)
{
    (void)state;

    uint8_t pdu[256] = {0};

    /* Create the same ACF I2C message used by the original encoder. */
    Avtp_I2C_t msg;
    memset(&msg, 0, sizeof(msg));

    Avtp_I2C_CreateAcfMessage(
        &msg,
        AVTP_I2C_CODE_CR1,
        false,
        1,
        0,
        0,
        0x42
    );

    /* Encode using the new generic NTSCF encoder. */
    int encoded_len = avtp_ntscf_encode(
        pdu,
        sizeof(pdu),
        0,                  /* no UDP */
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        (const uint8_t *)&msg,
        AVTP_I2C_HEADER_LEN
    );

    /* Check packet length. */
    assert_int_equal(encoded_len, sizeof(golden_packet_v0));

    /* Check every byte against the original implementation. */
    assert_memory_equal(
        pdu,
        golden_packet_v0,
        sizeof(golden_packet_v0)
    );
}

static void test_golden_vector_v0_decode(void **state)
{
    (void)state;

    const uint8_t *decoded_acf = NULL;
    size_t decoded_len = 0;
    uint32_t decoded_seq = 0;

    int ret = avtp_ntscf_decode(
        golden_packet_v0,
        sizeof(golden_packet_v0),
        0,
        TEST_STREAM_ID,
        &decoded_acf,
        &decoded_len,
        &decoded_seq
    );

    assert_int_equal(ret, 0);
    assert_int_equal(decoded_len, AVTP_I2C_HEADER_LEN);
    assert_int_equal(decoded_seq, TEST_SEQ_NUM & 0xFFU);

    /* Verify the complete ACF I2C message. */
    assert_memory_equal(
        decoded_acf,
        golden_packet_v0 + AVTP_NTSCF_HEADER_LEN_V0,
        AVTP_I2C_HEADER_LEN
    );

    /* Verify the I2C data field. */
    const Avtp_I2C_t *decoded_msg =
        (const Avtp_I2C_t *)decoded_acf;

    assert_int_equal(
        Avtp_I2C_GetI2CData(decoded_msg),
        0x42
    );
}

static void test_golden_vector_v0_udp_encode(void **state)
{
    (void)state;

    uint8_t packet[sizeof(golden_packet_v0_udp)] = {0};

    Avtp_I2C_t msg;
    memset(&msg, 0, sizeof(msg));

    Avtp_I2C_CreateAcfMessage(
        &msg,
        AVTP_I2C_CODE_CR1,
        false,
        1,
        0,
        0,
        0x42
    );

    int packet_len = avtp_ntscf_encode(
        packet,
        sizeof(packet),
        1,                  /* UDP enabled */
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        (const uint8_t *)&msg,
        AVTP_I2C_HEADER_LEN
    );

    assert_int_equal(packet_len, sizeof(golden_packet_v0_udp));
    assert_memory_equal(
        packet,
        golden_packet_v0_udp,
        sizeof(golden_packet_v0_udp)
    );
}

static void test_golden_vector_v0_udp_decode(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int result = avtp_ntscf_decode(
        golden_packet_v0_udp,
        sizeof(golden_packet_v0_udp),
        1,                  /* UDP enabled */
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(result, 0);
    assert_int_equal(acf_len, AVTP_I2C_HEADER_LEN);
    assert_int_equal(seq_num, TEST_SEQ_NUM & 0xFFU);

    assert_memory_equal(
        acf_data,
        golden_packet_v0_udp + 4 + AVTP_NTSCF_HEADER_LEN_V0,
        AVTP_I2C_HEADER_LEN
    );

    assert_int_equal(Avtp_I2C_GetI2CData((Avtp_I2C_t *)acf_data), 0x42);
}

static void test_golden_vector_v1_udp_encode(void **state)
{
    (void)state;

    uint8_t packet[sizeof(golden_packet_v1_udp)] = {0};

    Avtp_I2C_t msg;
    memset(&msg, 0, sizeof(msg));

    Avtp_I2C_CreateAcfMessage(
        &msg,
        AVTP_I2C_CODE_CR1,
        false,
        1,
        0,
        0,
        0x42
    );

    int packet_len = avtp_ntscf_encode(
        packet,
        sizeof(packet),
        1,
        AVTPDU_VERSION_1,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        (const uint8_t *)&msg,
        AVTP_I2C_HEADER_LEN
    );

    assert_int_equal(packet_len, sizeof(golden_packet_v1_udp));
    assert_memory_equal(
        packet,
        golden_packet_v1_udp,
        sizeof(golden_packet_v1_udp)
    );
}

static void test_golden_vector_v1_udp_decode(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int result = avtp_ntscf_decode(
        golden_packet_v1_udp,
        sizeof(golden_packet_v1_udp),
        1,
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(result, 0);
    assert_int_equal(acf_len, AVTP_I2C_HEADER_LEN);
    assert_int_equal(seq_num, TEST_SEQ_NUM);

    assert_memory_equal(
        acf_data,
        golden_packet_v1_udp + 4 + AVTP_NTSCF_HEADER_LEN_V1,
        AVTP_I2C_HEADER_LEN
    );

    assert_int_equal(
        Avtp_I2C_GetI2CData((Avtp_I2C_t *)acf_data),
        0x42
    );
}

static void test_golden_vector_v1_encode(void **state)
{
    (void)state;

    uint8_t packet[sizeof(golden_packet_v1)] = {0};

    Avtp_I2C_t msg;
    memset(&msg, 0, sizeof(msg));

    Avtp_I2C_CreateAcfMessage(
        &msg, AVTP_I2C_CODE_CR1, false, 1, 0, 0, 0x42
    );

    int packet_len = avtp_ntscf_encode(
        packet,
        sizeof(packet),
        0,
        AVTPDU_VERSION_1,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        (const uint8_t *)&msg,
        AVTP_I2C_HEADER_LEN
    );

    assert_int_equal(packet_len, sizeof(golden_packet_v1));
    assert_memory_equal(
        packet,
        golden_packet_v1,
        sizeof(golden_packet_v1)
    );
}

static void test_golden_vector_v1_decode(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int result = avtp_ntscf_decode(
        golden_packet_v1,
        sizeof(golden_packet_v1),
        0,
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(result, 0);
    assert_int_equal(acf_len, AVTP_I2C_HEADER_LEN);
    assert_int_equal(seq_num, TEST_SEQ_NUM);

    assert_memory_equal(
        acf_data,
        golden_packet_v1 + AVTP_NTSCF_HEADER_LEN_V1,
        AVTP_I2C_HEADER_LEN
    );

    assert_int_equal(
        Avtp_I2C_GetI2CData((Avtp_I2C_t *)acf_data),
        0x42
    );
}

static void test_encode_zero_length_acf(void **state)
{
    (void)state;

    uint8_t pdu[128];
    const uint8_t acf[] = {0x42};

    int ret = avtp_ntscf_encode(
        pdu, sizeof(pdu), 0,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID, TEST_SEQ_NUM,
        acf, 0
    );

    assert_int_equal(ret, -1);
}

static void test_encode_exact_fit_buffer(void **state)
{
    (void)state;

    uint8_t pdu[sizeof(golden_packet_v0)] = {0};

    Avtp_I2C_t msg;
    memset(&msg, 0, sizeof(msg));

    Avtp_I2C_CreateAcfMessage(
        &msg, AVTP_I2C_CODE_CR1, false, 1, 0, 0, 0x42
    );

    int ret = avtp_ntscf_encode(
        pdu, sizeof(pdu), 0,
        AVTPDU_VERSION_0,
        TEST_STREAM_ID, TEST_SEQ_NUM,
        (const uint8_t *)&msg,
        AVTP_I2C_HEADER_LEN
    );

    assert_int_equal(ret, sizeof(golden_packet_v0));
    assert_memory_equal(pdu, golden_packet_v0, sizeof(golden_packet_v0));
}

static void test_decode_null_output_pointers(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    assert_int_equal(
        avtp_ntscf_decode(
            golden_packet_v0, sizeof(golden_packet_v0),
            0, TEST_STREAM_ID,
            NULL, &acf_len, &seq_num
        ),
        -1
    );

    assert_int_equal(
        avtp_ntscf_decode(
            golden_packet_v0, sizeof(golden_packet_v0),
            0, TEST_STREAM_ID,
            &acf_data, NULL, &seq_num
        ),
        -1
    );

    assert_int_equal(
        avtp_ntscf_decode(
            golden_packet_v0, sizeof(golden_packet_v0),
            0, TEST_STREAM_ID,
            &acf_data, &acf_len, NULL
        ),
        -1
    );
}

static void test_decode_short_v0_header(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int ret = avtp_ntscf_decode(
        golden_packet_v0,
        AVTP_NTSCF_HEADER_LEN_V0 - 1,
        0,
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(ret, -1);
}

static void test_decode_short_v1_header(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int ret = avtp_ntscf_decode(
        golden_packet_v1,
        AVTP_NTSCF_HEADER_LEN_V1 - 1,
        0,
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(ret, -1);
}

static void test_decode_short_udp_header(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int ret = avtp_ntscf_decode(
        golden_packet_v0_udp,
        AVTP_UDP_HEADER_LEN - 1,
        1,
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(ret, -1);
}

static void test_decode_short_udp_v1_header(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int ret = avtp_ntscf_decode(
        golden_packet_v1_udp,
        AVTP_UDP_HEADER_LEN + AVTP_NTSCF_HEADER_LEN_V1 - 1,
        1,
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(ret, -1);
}

static void test_decode_truncated_v1_payload(void **state)
{
    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    (void)state;

    assert_int_equal(
        avtp_ntscf_decode(
            golden_packet_v1,
            sizeof(golden_packet_v1) - 1,
            0,
            TEST_STREAM_ID,
            &acf_data,
            &acf_len,
            &seq_num),
        -1);
}

static void test_decode_truncated_v0_udp_payload(void **state)
{
    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    (void)state;

    assert_int_equal(
        avtp_ntscf_decode(
            golden_packet_v0_udp,
            sizeof(golden_packet_v0_udp) - 1,
            1,
            TEST_STREAM_ID,
            &acf_data,
            &acf_len,
            &seq_num),
        -1);
}

static void test_decode_truncated_v1_udp_payload(void **state)
{
    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    (void)state;

    assert_int_equal(
        avtp_ntscf_decode(
            golden_packet_v1_udp,
            sizeof(golden_packet_v1_udp) - 1,
            1,
            TEST_STREAM_ID,
            &acf_data,
            &acf_len,
            &seq_num),
        -1);
}

static void test_decode_truncated_v0_payload(void **state)
{
    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    (void)state;

    assert_int_equal(
        avtp_ntscf_decode(
            golden_packet_v0,
            sizeof(golden_packet_v0) - 1,
            0,
            TEST_STREAM_ID,
            &acf_data,
            &acf_len,
            &seq_num),
        -1);
}

static void test_encode_invalid_udp_flag(void **state)
{
    (void)state;

    uint8_t pdu[128];

    int ret = avtp_ntscf_encode(
        pdu,
        sizeof(pdu),
        2,  /* Invalid UDP flag */
        AVTPDU_VERSION_0,
        TEST_STREAM_ID,
        TEST_SEQ_NUM,
        test_acf,
        sizeof(test_acf)
    );

    assert_int_equal(ret, -1);
}

static void test_decode_invalid_udp_flag(void **state)
{
    (void)state;

    const uint8_t *acf_data = NULL;
    size_t acf_len = 0;
    uint32_t seq_num = 0;

    int ret = avtp_ntscf_decode(
        golden_packet_v0,
        sizeof(golden_packet_v0),
        2,  /* Invalid UDP flag */
        TEST_STREAM_ID,
        &acf_data,
        &acf_len,
        &seq_num
    );

    assert_int_equal(ret, -1);
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_ntscf_roundtrip_v0),
        cmocka_unit_test(test_ntscf_roundtrip_v1),
        cmocka_unit_test(test_ntscf_roundtrip_udp),
        cmocka_unit_test(test_ntscf_wrong_stream_id),
        cmocka_unit_test(test_ntscf_truncated_packet),
        cmocka_unit_test(test_ntscf_small_output_buffer),
        cmocka_unit_test(test_ntscf_null_arguments),
        cmocka_unit_test(test_encode_unsupported_version),
        cmocka_unit_test(test_golden_vector_v0_encode),
        cmocka_unit_test(test_golden_vector_v0_decode),
        cmocka_unit_test(test_golden_vector_v0_udp_encode),
        cmocka_unit_test(test_golden_vector_v0_udp_decode),
        cmocka_unit_test(test_golden_vector_v1_udp_encode),
        cmocka_unit_test(test_golden_vector_v1_udp_decode),
        cmocka_unit_test(test_golden_vector_v1_encode),
        cmocka_unit_test(test_golden_vector_v1_decode),
        cmocka_unit_test(test_encode_zero_length_acf),
        cmocka_unit_test(test_encode_exact_fit_buffer),
        cmocka_unit_test(test_decode_null_output_pointers),
        cmocka_unit_test(test_decode_short_v0_header),
        cmocka_unit_test(test_decode_short_v1_header),
        cmocka_unit_test(test_decode_short_udp_header),
        cmocka_unit_test(test_decode_short_udp_v1_header),
        cmocka_unit_test(test_decode_truncated_v0_payload),
        cmocka_unit_test(test_decode_truncated_v1_payload),
        cmocka_unit_test(test_decode_truncated_v0_udp_payload),
        cmocka_unit_test(test_decode_truncated_v1_udp_payload),
        cmocka_unit_test(test_encode_invalid_udp_flag),
        cmocka_unit_test(test_decode_invalid_udp_flag),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
