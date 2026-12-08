/*
 * Host-side tests for the target listener. Fake Zephyr I2C functions let the
 * tests verify bus operations and ACF_I2C responses without hardware.
 */
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <string.h>

#include <cmocka.h>

#include "avtp_i2c_codes.h"
#include "i2c_listener.h"

#define TEST_TXN 7
#define TEST_BUS_ID 3
#define TEST_I2C_ADDR 0x50
#define TEST_WRITE_CAPACITY 256
#define TEST_READ_CAPACITY 64

/* Records the simulated bus calls and supplies predictable read bytes. */
struct i2c_mock_state {
    unsigned int write_calls;
    unsigned int read_calls;
    unsigned int write_read_calls;
    uint16_t address;
    uint32_t write_length;
    uint32_t read_length;
    uint8_t write_data[TEST_WRITE_CAPACITY];
    uint8_t read_data[TEST_READ_CAPACITY];
    int write_result;
    int read_result;
    int write_read_result;
};

static struct device mock_device;
static struct i2c_mock_state mock;

/* Test doubles for the Zephyr I2C API. */
int i2c_write(const struct device *dev, const uint8_t *buf, uint32_t num_bytes,
              uint16_t addr)
{
    if (dev != &mock_device || num_bytes > sizeof(mock.write_data)) {
        return -1;
    }

    mock.write_calls++;
    mock.address = addr;
    mock.write_length = num_bytes;
    memcpy(mock.write_data, buf, num_bytes);
    return mock.write_result;
}

int i2c_read(const struct device *dev, uint8_t *buf, uint32_t num_bytes,
             uint16_t addr)
{
    if (dev != &mock_device || num_bytes > sizeof(mock.read_data)) {
        return -1;
    }

    mock.read_calls++;
    mock.address = addr;
    mock.read_length = num_bytes;
    memcpy(buf, mock.read_data, num_bytes);
    return mock.read_result;
}

int i2c_write_read(const struct device *dev, uint16_t addr, const uint8_t *write_buf,
                   uint32_t num_write, uint8_t *read_buf, uint32_t num_read)
{
    if (dev != &mock_device || num_write > sizeof(mock.write_data) ||
        num_read > sizeof(mock.read_data)) {
        return -1;
    }

    mock.write_read_calls++;
    mock.address = addr;
    mock.write_length = num_write;
    mock.read_length = num_read;
    memcpy(mock.write_data, write_buf, num_write);
    memcpy(read_buf, mock.read_data, num_read);
    return mock.write_read_result;
}

/* Clear previous calls and return fixed bytes for read operations. */
static int reset_mock(void **state)
{
    (void)state;
    memset(&mock, 0, sizeof(mock));
    for (size_t i = 0; i < sizeof(mock.read_data); i++) {
        mock.read_data[i] = (uint8_t)i;
    }
    mock.read_data[0] = 0xA5;
    mock.read_data[1] = 0x5A;
    return 0;
}

/* Build requests with shared transaction and bus identifiers. */
static void create_request(Avtp_I2C_t *request, uint8_t code, uint8_t data)
{
    Avtp_I2C_CreateAcfMessage(request, code, true, TEST_TXN, 0, AVTP_I2C_EXC_NONE, data);
    Avtp_I2C_SetI2CBusId(request, TEST_BUS_ID);
}

/* Check the response code and identifiers echoed from the request. */
static void assert_response(const Avtp_I2C_t *response, uint8_t code)
{
    assert_int_equal(Avtp_I2C_GetI2CCode(response), code);
    assert_int_equal(Avtp_I2C_GetTransactionNum(response), TEST_TXN);
    assert_int_equal(Avtp_I2C_GetI2CBusId(response), TEST_BUS_ID);
}

/* A write must call i2c_write and return ACKs plus a STOP confirmation. */
static void test_write_transaction_responses(void **state)
{
    (void)state;
    Avtp_I2C_t requests[4];
    Avtp_I2C_t responses[4];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, TEST_I2C_ADDR << 1);
    create_request(&requests[1], AVTP_I2C_CODE_CR3, 0x12);
    create_request(&requests[2], AVTP_I2C_CODE_CR3, 0x34);
    create_request(&requests[3], AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses, 4), 4);
    assert_response(&responses[0], AVTP_I2C_CODE_TR2);
    assert_response(&responses[1], AVTP_I2C_CODE_TR2);
    assert_response(&responses[2], AVTP_I2C_CODE_TR2);
    assert_response(&responses[3], AVTP_I2C_CODE_TR5);

    assert_int_equal(mock.write_calls, 1);
    assert_int_equal(mock.address, TEST_I2C_ADDR);
    assert_int_equal(mock.write_length, 2);
    assert_int_equal(mock.write_data[0], 0x12);
    assert_int_equal(mock.write_data[1], 0x34);
}

/* A read must return each byte from the simulated I2C device as TR3 data. */
static void test_read_transaction_responses(void **state)
{
    (void)state;
    Avtp_I2C_t requests[3];
    Avtp_I2C_t responses[3];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, (TEST_I2C_ADDR << 1) | 1);
    create_request(&requests[1], AVTP_I2C_CODE_CR6, 0);
    create_request(&requests[2], AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses, 3), 3);
    assert_response(&responses[0], AVTP_I2C_CODE_TR2);
    assert_response(&responses[1], AVTP_I2C_CODE_TR3);
    assert_response(&responses[2], AVTP_I2C_CODE_TR3);
    assert_int_equal(Avtp_I2C_GetI2CData(&responses[1]), 0xA5);
    assert_int_equal(Avtp_I2C_GetI2CData(&responses[2]), 0x5A);

    assert_int_equal(mock.read_calls, 1);
    assert_int_equal(mock.address, TEST_I2C_ADDR);
    assert_int_equal(mock.read_length, 2);
}

/* A register write followed by a repeated-start read must use i2c_write_read. */
static void test_write_read_transaction_responses(void **state)
{
    (void)state;
    Avtp_I2C_t requests[5];
    Avtp_I2C_t responses[5];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, TEST_I2C_ADDR << 1);
    create_request(&requests[1], AVTP_I2C_CODE_CR3, 0x10);
    create_request(&requests[2], AVTP_I2C_CODE_CR5, (TEST_I2C_ADDR << 1) | 1);
    create_request(&requests[3], AVTP_I2C_CODE_CR6, 0);
    create_request(&requests[4], AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses, 5), 5);
    assert_response(&responses[0], AVTP_I2C_CODE_TR2);
    assert_response(&responses[1], AVTP_I2C_CODE_TR2);
    assert_response(&responses[2], AVTP_I2C_CODE_TR2);
    assert_response(&responses[3], AVTP_I2C_CODE_TR3);
    assert_response(&responses[4], AVTP_I2C_CODE_TR3);
    assert_int_equal(Avtp_I2C_GetI2CData(&responses[3]), 0xA5);
    assert_int_equal(Avtp_I2C_GetI2CData(&responses[4]), 0x5A);

    assert_int_equal(mock.write_read_calls, 1);
    assert_int_equal(mock.address, TEST_I2C_ADDR);
    assert_int_equal(mock.write_length, 1);
    assert_int_equal(mock.write_data[0], 0x10);
    assert_int_equal(mock.read_length, 2);
}

/* A failed bus write must not produce the TR5 STOP-success response. */
static void test_write_failure_does_not_confirm_stop(void **state)
{
    (void)state;
    Avtp_I2C_t requests[3];
    Avtp_I2C_t responses[3];
    mock.write_result = -EIO;

    create_request(&requests[0], AVTP_I2C_CODE_CR1, TEST_I2C_ADDR << 1);
    create_request(&requests[1], AVTP_I2C_CODE_CR3, 0x12);
    create_request(&requests[2], AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses, 3), 2);
    assert_response(&responses[0], AVTP_I2C_CODE_TR2);
    assert_response(&responses[1], AVTP_I2C_CODE_TR2);
    assert_int_equal(mock.write_calls, 1);
}

/* A failed read must not return any read-data response or retry later bytes. */
static void test_read_failure_does_not_return_data(void **state)
{
    (void)state;
    Avtp_I2C_t requests[3];
    Avtp_I2C_t responses[3];
    mock.read_result = -EIO;

    create_request(&requests[0], AVTP_I2C_CODE_CR1, (TEST_I2C_ADDR << 1) | 1);
    create_request(&requests[1], AVTP_I2C_CODE_CR6, 0);
    create_request(&requests[2], AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses, 3), 1);
    assert_response(&responses[0], AVTP_I2C_CODE_TR2);
    assert_int_equal(mock.read_calls, 1);
}

/* A failed combined transfer must not return the simulated read bytes. */
static void test_write_read_failure_does_not_return_data(void **state)
{
    (void)state;
    Avtp_I2C_t requests[5];
    Avtp_I2C_t responses[5];
    mock.write_read_result = -EIO;

    create_request(&requests[0], AVTP_I2C_CODE_CR1, TEST_I2C_ADDR << 1);
    create_request(&requests[1], AVTP_I2C_CODE_CR3, 0x10);
    create_request(&requests[2], AVTP_I2C_CODE_CR5, (TEST_I2C_ADDR << 1) | 1);
    create_request(&requests[3], AVTP_I2C_CODE_CR6, 0);
    create_request(&requests[4], AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses, 5), 3);
    assert_response(&responses[0], AVTP_I2C_CODE_TR2);
    assert_response(&responses[1], AVTP_I2C_CODE_TR2);
    assert_response(&responses[2], AVTP_I2C_CODE_TR2);
    assert_int_equal(mock.write_read_calls, 1);
}

/* A read sequence without CR7 must be rejected before calling the I2C bus. */
static void test_incomplete_read_sequence_skips_bus(void **state)
{
    (void)state;
    Avtp_I2C_t requests[2];
    Avtp_I2C_t responses[2];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, (TEST_I2C_ADDR << 1) | 1);
    create_request(&requests[1], AVTP_I2C_CODE_CR6, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses, 2), 1);
    assert_response(&responses[0], AVTP_I2C_CODE_TR2);
    assert_int_equal(mock.read_calls, 0);
}

/* A write exactly at the listener's buffer limit must complete successfully. */
static void test_maximum_write_length_is_accepted(void **state)
{
    (void)state;
    Avtp_I2C_t requests[TEST_WRITE_CAPACITY + 2];
    Avtp_I2C_t responses[TEST_WRITE_CAPACITY + 2];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, TEST_I2C_ADDR << 1);
    for (size_t i = 0; i < TEST_WRITE_CAPACITY; i++) {
        create_request(&requests[i + 1], AVTP_I2C_CODE_CR3, (uint8_t)i);
    }
    create_request(&requests[TEST_WRITE_CAPACITY + 1], AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses,
                                          TEST_WRITE_CAPACITY + 2),
                     TEST_WRITE_CAPACITY + 2);
    assert_int_equal(mock.write_calls, 1);
    assert_int_equal(mock.write_length, TEST_WRITE_CAPACITY);
    assert_int_equal(mock.write_data[0], 0);
    assert_int_equal(mock.write_data[TEST_WRITE_CAPACITY - 1],
                     (TEST_WRITE_CAPACITY - 1) & 0xFF);
}

/* A write one byte over capacity must stop before calling the I2C bus. */
static void test_write_over_capacity_stops_before_bus(void **state)
{
    (void)state;
    Avtp_I2C_t requests[TEST_WRITE_CAPACITY + 3];
    Avtp_I2C_t responses[TEST_WRITE_CAPACITY + 3];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, TEST_I2C_ADDR << 1);
    for (size_t i = 0; i < TEST_WRITE_CAPACITY + 1; i++) {
        create_request(&requests[i + 1], AVTP_I2C_CODE_CR3, (uint8_t)i);
    }
    create_request(&requests[TEST_WRITE_CAPACITY + 2], AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses,
                                          TEST_WRITE_CAPACITY + 3),
                     TEST_WRITE_CAPACITY + 1);
    assert_int_equal(mock.write_calls, 0);
}

/* A read exactly at the listener's buffer limit must return every byte. */
static void test_maximum_read_length_is_accepted(void **state)
{
    (void)state;
    Avtp_I2C_t requests[TEST_READ_CAPACITY + 1];
    Avtp_I2C_t responses[TEST_READ_CAPACITY + 1];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, (TEST_I2C_ADDR << 1) | 1);
    for (size_t i = 0; i < TEST_READ_CAPACITY - 1; i++) {
        create_request(&requests[i + 1], AVTP_I2C_CODE_CR6, 0);
    }
    create_request(&requests[TEST_READ_CAPACITY], AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses,
                                          TEST_READ_CAPACITY + 1),
                     TEST_READ_CAPACITY + 1);
    assert_int_equal(mock.read_calls, 1);
    assert_int_equal(mock.read_length, TEST_READ_CAPACITY);
    assert_int_equal(Avtp_I2C_GetI2CData(&responses[1]), 0xA5);
    assert_int_equal(Avtp_I2C_GetI2CData(&responses[2]), 0x5A);
    assert_int_equal(Avtp_I2C_GetI2CData(&responses[TEST_READ_CAPACITY]),
                     TEST_READ_CAPACITY - 1);
}

/* A read one byte over capacity must be rejected without a bus access. */
static void test_read_over_capacity_skips_bus(void **state)
{
    (void)state;
    Avtp_I2C_t requests[TEST_READ_CAPACITY + 2];
    Avtp_I2C_t responses[TEST_READ_CAPACITY + 2];

    create_request(&requests[0], AVTP_I2C_CODE_CR1, (TEST_I2C_ADDR << 1) | 1);
    for (size_t i = 0; i < TEST_READ_CAPACITY; i++) {
        create_request(&requests[i + 1], AVTP_I2C_CODE_CR6, 0);
    }
    create_request(&requests[TEST_READ_CAPACITY + 1], AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(i2c_listener_execute(&mock_device, requests, responses,
                                          TEST_READ_CAPACITY + 2),
                     1);
    assert_int_equal(mock.read_calls, 0);
}

int main(void)
{
    /* Reset the fake bus before each case and report CMocka's result. */
    const struct CMUnitTest tests[] = {
        cmocka_unit_test_setup(test_write_transaction_responses, reset_mock),
        cmocka_unit_test_setup(test_read_transaction_responses, reset_mock),
        cmocka_unit_test_setup(test_write_read_transaction_responses, reset_mock),
        cmocka_unit_test_setup(test_write_failure_does_not_confirm_stop, reset_mock),
        cmocka_unit_test_setup(test_read_failure_does_not_return_data, reset_mock),
        cmocka_unit_test_setup(test_write_read_failure_does_not_return_data, reset_mock),
        cmocka_unit_test_setup(test_incomplete_read_sequence_skips_bus, reset_mock),
        cmocka_unit_test_setup(test_maximum_write_length_is_accepted, reset_mock),
        cmocka_unit_test_setup(test_write_over_capacity_stops_before_bus, reset_mock),
        cmocka_unit_test_setup(test_maximum_read_length_is_accepted, reset_mock),
        cmocka_unit_test_setup(test_read_over_capacity_skips_bus, reset_mock),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
