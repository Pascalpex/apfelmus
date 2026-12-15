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
 * Host-side tests for controller peripheral drivers. The mocked remote-I2C
 * API records bus requests and supplies deterministic read data.
 */
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <string.h>

#include <cmocka.h>

#include "bh1750.h"
#include "display.h"
#include "fram.h"
#include "mpu6050.h"
#include "oled.h"

#define MAX_CALLS 128
#define MOCK_DATA_SIZE 64

enum mock_operation {
    MOCK_WRITE,
    MOCK_READ,
    MOCK_WRITE_READ
};

struct mock_call {
    enum mock_operation operation;
    uint16_t bus;
    uint8_t address;
    size_t write_length;
    size_t read_length;
    uint8_t data[MOCK_DATA_SIZE];
};

static struct {
    struct mock_call calls[MAX_CALLS];
    size_t call_count;
    size_t read_offset;
    uint8_t read_data[MOCK_DATA_SIZE];
    int write_results[MAX_CALLS];
    int read_results[MAX_CALLS];
    int write_read_results[MAX_CALLS];
} mock;

static struct i2c1722_link test_link;

static struct mock_call *record_call(enum mock_operation operation,
                                     uint16_t bus, uint8_t address,
                                     size_t write_length, size_t read_length,
                                     const uint8_t *write_data)
{
    if (mock.call_count >= MAX_CALLS || write_length > MOCK_DATA_SIZE) {
        return NULL;
    }

    struct mock_call *call = &mock.calls[mock.call_count++];
    call->operation = operation;
    call->bus = bus;
    call->address = address;
    call->write_length = write_length;
    call->read_length = read_length;
    if (write_length > 0) {
        memcpy(call->data, write_data, write_length);
    }
    return call;
}

int i2c1722_write(struct i2c1722_link *link, uint16_t bus, uint8_t address,
                  const uint8_t *data, size_t length)
{
    (void)link;
    size_t index = mock.call_count;
    if (record_call(MOCK_WRITE, bus, address, length, 0, data) == NULL) {
        return -E2BIG;
    }
    return mock.write_results[index];
}

int i2c1722_read(struct i2c1722_link *link, uint16_t bus, uint8_t address,
                 uint8_t *data, size_t length)
{
    (void)link;
    size_t index = mock.call_count;
    if (length > MOCK_DATA_SIZE ||
        record_call(MOCK_READ, bus, address, 0, length, NULL) == NULL) {
        return -E2BIG;
    }
    memcpy(data, &mock.read_data[mock.read_offset], length);
    mock.read_offset += length;
    return mock.read_results[index];
}

int i2c1722_write_read(struct i2c1722_link *link, uint16_t bus, uint8_t address,
                       const uint8_t *write_data, size_t write_length,
                       uint8_t *read_data, size_t read_length)
{
    (void)link;
    size_t index = mock.call_count;
    if (read_length > MOCK_DATA_SIZE ||
        record_call(MOCK_WRITE_READ, bus, address, write_length, read_length,
                    write_data) == NULL) {
        return -E2BIG;
    }
    memcpy(read_data, &mock.read_data[mock.read_offset], read_length);
    mock.read_offset += read_length;
    return mock.write_read_results[index];
}

static int reset_mock(void **state)
{
    (void)state;
    memset(&mock, 0, sizeof(mock));
    memset(&test_link, 0, sizeof(test_link));
    for (size_t i = 0; i < MOCK_DATA_SIZE; i++) {
        mock.read_data[i] = (uint8_t)(i + 1);
    }
    return 0;
}

/* A 33-byte write must split at the driver's 32-byte chunk boundary. */
static void test_fram_write_splits_into_chunks(void **state)
{
    (void)state;
    uint8_t data[33];
    for (size_t i = 0; i < sizeof(data); i++) {
        data[i] = (uint8_t)i;
    }

    assert_int_equal(fram_write(&test_link, 0x1234, data, sizeof(data)), 0);
    assert_int_equal(mock.call_count, 2);

    assert_int_equal(mock.calls[0].operation, MOCK_WRITE);
    assert_int_equal(mock.calls[0].bus, FRAM_BUS);
    assert_int_equal(mock.calls[0].address, FRAM_ADDR);
    assert_int_equal(mock.calls[0].write_length, 34);
    assert_int_equal(mock.calls[0].data[0], 0x12);
    assert_int_equal(mock.calls[0].data[1], 0x34);
    assert_int_equal(mock.calls[0].data[2], 0);
    assert_int_equal(mock.calls[0].data[33], 31);

    assert_int_equal(mock.calls[1].write_length, 3);
    assert_int_equal(mock.calls[1].data[0], 0x12);
    assert_int_equal(mock.calls[1].data[1], 0x54);
    assert_int_equal(mock.calls[1].data[2], 32);
}

/* A 33-byte read must advance its memory address between chunks. */
static void test_fram_read_splits_into_chunks(void **state)
{
    (void)state;
    uint8_t data[33] = {0};

    assert_int_equal(fram_read(&test_link, 0x1234, data, sizeof(data)), 0);
    assert_int_equal(mock.call_count, 2);

    assert_int_equal(mock.calls[0].operation, MOCK_WRITE_READ);
    assert_int_equal(mock.calls[0].write_length, 2);
    assert_int_equal(mock.calls[0].data[0], 0x12);
    assert_int_equal(mock.calls[0].data[1], 0x34);
    assert_int_equal(mock.calls[0].read_length, 32);

    assert_int_equal(mock.calls[1].write_length, 2);
    assert_int_equal(mock.calls[1].data[0], 0x12);
    assert_int_equal(mock.calls[1].data[1], 0x54);
    assert_int_equal(mock.calls[1].read_length, 1);
    assert_int_equal(data[0], 1);
    assert_int_equal(data[31], 32);
    assert_int_equal(data[32], 33);
}

/* Out-of-range and empty FRAM transfers must not issue remote bus calls. */
static void test_fram_rejects_invalid_range_and_accepts_empty_transfer(void **state)
{
    (void)state;
    uint8_t data[2] = {0};

    assert_int_equal(fram_write(&test_link, FRAM_SIZE - 1, data, 2), -1);
    assert_int_equal(fram_read(&test_link, FRAM_SIZE - 1, data, 2), -1);
    assert_int_equal(fram_write(&test_link, 0, data, 0), 0);
    assert_int_equal(fram_read(&test_link, 0, data, 0), 0);
    assert_int_equal(mock.call_count, 0);
}

/* A failed later FRAM chunk must stop the transfer and propagate the error. */
static void test_fram_stops_after_chunk_failure(void **state)
{
    (void)state;
    uint8_t data[33] = {0};
    mock.write_results[1] = -EIO;

    assert_int_equal(fram_write(&test_link, 0, data, sizeof(data)), -1);
    assert_int_equal(mock.call_count, 2);
}

/* The BH1750 driver must issue its measurement command and combine two bytes. */
static void test_bh1750_measurement_and_raw_value(void **state)
{
    (void)state;
    uint16_t raw = 0;
    mock.read_data[0] = 0x12;
    mock.read_data[1] = 0x34;

    assert_int_equal(bh1750_read_raw(&test_link, &raw), 0);
    assert_int_equal(mock.call_count, 2);
    assert_int_equal(mock.calls[0].operation, MOCK_WRITE);
    assert_int_equal(mock.calls[0].bus, BH1750_BUS);
    assert_int_equal(mock.calls[0].address, BH1750_ADDR);
    assert_int_equal(mock.calls[0].write_length, 1);
    assert_int_equal(mock.calls[0].data[0], 0x20);
    assert_int_equal(mock.calls[1].operation, MOCK_READ);
    assert_int_equal(mock.calls[1].read_length, 2);
    assert_int_equal(raw, 0x1234);
    assert_int_equal(BH1750_RAW_TO_LUX(120), 100);
}

/* A failed BH1750 command or result read must be reported to the caller. */
static void test_bh1750_propagates_bus_failures(void **state)
{
    (void)state;
    uint16_t raw = 0;

    mock.write_results[0] = -EIO;
    assert_int_equal(bh1750_read_raw(&test_link, &raw), -1);
    assert_int_equal(mock.call_count, 1);

    reset_mock(NULL);
    mock.read_results[1] = -EIO;
    assert_int_equal(bh1750_read_raw(&test_link, &raw), -1);
    assert_int_equal(mock.call_count, 2);
}

/* The MPU6050 burst read must decode all seven signed big-endian values. */
static void test_mpu6050_decodes_signed_burst(void **state)
{
    (void)state;
    const uint8_t burst[14] = {
        0x12, 0x34, 0xFF, 0xFE, 0x80, 0x00, 0x01,
        0x02, 0x7F, 0xFF, 0x80, 0x01, 0xAB, 0xCD,
    };
    struct mpu6050_raw result;
    memcpy(mock.read_data, burst, sizeof(burst));

    assert_int_equal(mpu6050_read_raw(&test_link, &result), 0);
    assert_int_equal(mock.call_count, 2);
    assert_int_equal(mock.calls[0].operation, MOCK_WRITE);
    assert_int_equal(mock.calls[0].write_length, 2);
    assert_int_equal(mock.calls[0].data[0], 0x6B);
    assert_int_equal(mock.calls[0].data[1], 0x00);
    assert_int_equal(mock.calls[1].operation, MOCK_WRITE_READ);
    assert_int_equal(mock.calls[1].data[0], 0x3B);
    assert_int_equal(mock.calls[1].read_length, 14);

    assert_int_equal(result.accel[0], 0x1234);
    assert_int_equal(result.accel[1], -2);
    assert_int_equal(result.accel[2], INT16_MIN);
    assert_int_equal(result.temp, 0x0102);
    assert_int_equal(result.gyro[0], INT16_MAX);
    assert_int_equal(result.gyro[1], (int16_t)0x8001);
    assert_int_equal(result.gyro[2], (int16_t)0xABCD);
    assert_int_equal(MPU6050_ACCEL_TO_G(16384), 1);
    assert_int_equal(MPU6050_GYRO_TO_DPS(131), 1);
}

/* MPU6050 wake-up or burst-read failures must be returned without more I/O. */
static void test_mpu6050_propagates_bus_failures(void **state)
{
    (void)state;
    struct mpu6050_raw result;

    mock.write_results[0] = -EIO;
    assert_int_equal(mpu6050_read_raw(&test_link, &result), -1);
    assert_int_equal(mock.call_count, 1);

    reset_mock(NULL);
    mock.write_read_results[1] = -EIO;
    assert_int_equal(mpu6050_read_raw(&test_link, &result), -1);
    assert_int_equal(mock.call_count, 2);
}

/* OLED text rendering must send the expected page position and glyph bytes. */
static void test_oled_renders_lowercase_as_uppercase(void **state)
{
    (void)state;
    const uint8_t expected_position[] = {0x00, 0xB3, 0x00, 0x10};
    const uint8_t expected_glyph[] = {0x40, 0x7E, 0x11, 0x11, 0x11, 0x7E, 0x00};

    assert_int_equal(oled_print(&test_link, 3, 0, "a"), 0);
    assert_int_equal(mock.call_count, 2);
    assert_int_equal(mock.calls[0].write_length, sizeof(expected_position));
    assert_memory_equal(mock.calls[0].data, expected_position, sizeof(expected_position));
    assert_int_equal(mock.calls[1].write_length, sizeof(expected_glyph));
    assert_memory_equal(mock.calls[1].data, expected_glyph, sizeof(expected_glyph));
}

/* OLED output must be clipped at the right edge and split into safe chunks. */
static void test_oled_clips_and_chunks_output(void **state)
{
    (void)state;
    char text[26];
    memset(text, 'A', sizeof(text) - 1);
    text[sizeof(text) - 1] = '\0';

    assert_int_equal(oled_print(&test_link, 0, 0, text), 0);
    assert_int_equal(mock.call_count, 5);
    assert_int_equal(mock.calls[0].write_length, 4);
    for (size_t i = 1; i < mock.call_count; i++) {
        assert_int_equal(mock.calls[i].data[0], 0x40);
        assert_true(mock.calls[i].write_length <= 33);
    }
    assert_int_equal(mock.calls[1].write_length, 33);
    assert_int_equal(mock.calls[2].write_length, 33);
    assert_int_equal(mock.calls[3].write_length, 33);
    assert_int_equal(mock.calls[4].write_length, 31);
}

/* Centered OLED text must calculate its starting column from text length. */
static void test_oled_centers_text(void **state)
{
    (void)state;
    const uint8_t expected_position[] = {0x00, 0xB2, 0x07, 0x13};

    assert_int_equal(oled_print_centered(&test_link, 2, "ABC"), 0);
    assert_int_equal(mock.call_count, 2);
    assert_memory_equal(mock.calls[0].data, expected_position, sizeof(expected_position));
}

/* LCD text output must encode one character as two four-bit nibbles. */
static void test_lcd_print_encodes_character_nibbles(void **state)
{
    (void)state;
    const uint8_t expected[] = {0x4D, 0x49, 0x1D, 0x19};

    assert_int_equal(lcd_print(&test_link, "A"), 0);
    assert_int_equal(mock.call_count, 1);
    assert_int_equal(mock.calls[0].operation, MOCK_WRITE);
    assert_int_equal(mock.calls[0].bus, LCD_BUS);
    assert_int_equal(mock.calls[0].address, LCD_I2C_ADDR);
    assert_int_equal(mock.calls[0].write_length, sizeof(expected));
    assert_memory_equal(mock.calls[0].data, expected, sizeof(expected));
}

/* LCD cursor coordinates must map to the correct controller DDRAM address. */
static void test_lcd_cursor_maps_row_and_column(void **state)
{
    (void)state;
    const uint8_t row_one_column_five[] = {0xCC, 0xC8, 0x5C, 0x58};

    assert_int_equal(lcd_set_cursor(&test_link, 1, 5), 0);
    assert_int_equal(mock.call_count, 1);
    assert_memory_equal(mock.calls[0].data, row_one_column_five,
                        sizeof(row_one_column_five));

    reset_mock(NULL);
    const uint8_t invalid_row_defaults_to_zero[] = {0x8C, 0x88, 0x0C, 0x08};
    assert_int_equal(lcd_set_cursor(&test_link, 2, 0), 0);
    assert_memory_equal(mock.calls[0].data, invalid_row_defaults_to_zero,
                        sizeof(invalid_row_defaults_to_zero));
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test_setup(test_fram_write_splits_into_chunks, reset_mock),
        cmocka_unit_test_setup(test_fram_read_splits_into_chunks, reset_mock),
        cmocka_unit_test_setup(test_fram_rejects_invalid_range_and_accepts_empty_transfer,
                               reset_mock),
        cmocka_unit_test_setup(test_fram_stops_after_chunk_failure, reset_mock),
        cmocka_unit_test_setup(test_bh1750_measurement_and_raw_value, reset_mock),
        cmocka_unit_test_setup(test_bh1750_propagates_bus_failures, reset_mock),
        cmocka_unit_test_setup(test_mpu6050_decodes_signed_burst, reset_mock),
        cmocka_unit_test_setup(test_mpu6050_propagates_bus_failures, reset_mock),
        cmocka_unit_test_setup(test_oled_renders_lowercase_as_uppercase, reset_mock),
        cmocka_unit_test_setup(test_oled_clips_and_chunks_output, reset_mock),
        cmocka_unit_test_setup(test_oled_centers_text, reset_mock),
        cmocka_unit_test_setup(test_lcd_print_encodes_character_nibbles, reset_mock),
        cmocka_unit_test_setup(test_lcd_cursor_maps_row_and_column, reset_mock),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
