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
 * Unit tests for the target's ACF_I2C listener (src/target/src/i2c_listener.c).
 * The Zephyr I2C functions are replaced by a fake bus (test/fakes), so the tests
 * run on the host without a board.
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
#include <errno.h>
#include <string.h>

#include <zephyr/drivers/i2c.h>

#include "i2c1722.h"
#include "i2c_listener.h"

#define MAX_MSGS 300

/* ---------------- fake I2C bus ---------------- */

enum fake_call { FAKE_NONE, FAKE_WRITE, FAKE_READ, FAKE_WRITE_READ };

static struct {
    enum fake_call call; /* last called function */
    int calls;           /* number of calls */
    uint16_t addr;
    uint8_t written[300];
    size_t num_written;
    size_t num_read;
    uint8_t read_data[300]; /* returned by reads */
    int ret;                /* return value of the next call */
} fake;

int i2c_write(const struct device *dev, const uint8_t *buf, uint32_t num_bytes, uint16_t addr)
{
    (void)dev;
    fake.call = FAKE_WRITE;
    fake.calls++;
    fake.addr = addr;
    memcpy(fake.written, buf, num_bytes);
    fake.num_written = num_bytes;
    return fake.ret;
}

int i2c_read(const struct device *dev, uint8_t *buf, uint32_t num_bytes, uint16_t addr)
{
    (void)dev;
    fake.call = FAKE_READ;
    fake.calls++;
    fake.addr = addr;
    fake.num_read = num_bytes;
    memcpy(buf, fake.read_data, num_bytes);
    return fake.ret;
}

int i2c_write_read(const struct device *dev, uint16_t addr, const void *write_buf, size_t num_write,
                   void *read_buf, size_t num_read)
{
    (void)dev;
    fake.call = FAKE_WRITE_READ;
    fake.calls++;
    fake.addr = addr;
    memcpy(fake.written, write_buf, num_write);
    fake.num_written = num_write;
    fake.num_read = num_read;
    memcpy(read_buf, fake.read_data, num_read);
    return fake.ret;
}

static const struct device bus = {"fake-i2c"};

/* ---------------- helpers ---------------- */

static Avtp_I2C_t req[MAX_MSGS];
static Avtp_I2C_t rsp[MAX_MSGS];
static size_t nreq;

static void add_with_options(uint8_t code, uint8_t data, uint8_t transaction_num, bool trr)
{
    Avtp_I2C_CreateAcfMessage(&req[nreq], code, trr, transaction_num, 0, AVTP_I2C_EXC_NONE, data);
    Avtp_I2C_SetI2CBusId(&req[nreq], 0);
    nreq++;
}

static void add(uint8_t code, uint8_t data)
{
    add_with_options(code, data, 1, true);
}

static size_t run(void)
{
    return i2c_listener_execute(&bus, req, rsp, nreq);
}

static void expect_rsp(size_t i, uint8_t code, uint8_t exc)
{
    assert_int_equal(Avtp_I2C_GetI2CCode(&rsp[i]), code);
    assert_int_equal(Avtp_I2C_GetExceptionCode(&rsp[i]), exc);
}

/* Fresh fake bus and an idle listener (a write without data bytes does not touch the bus) */
static int setup(void **state)
{
    (void)state;
    memset(&fake, 0, sizeof(fake));
    nreq = 0;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    add(AVTP_I2C_CODE_CR4, 0);
    run();
    memset(&fake, 0, sizeof(fake));
    nreq = 0;
    return 0;
}

/* ---------------- normal transactions ---------------- */

static void listener_write(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    add(AVTP_I2C_CODE_CR3, 0x00);
    add(AVTP_I2C_CODE_CR3, 0x10);
    add(AVTP_I2C_CODE_CR3, 0x42);
    add(AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(run(), 5);
    expect_rsp(0, AVTP_I2C_CODE_TR2, AVTP_I2C_EXC_NONE);
    expect_rsp(3, AVTP_I2C_CODE_TR2, AVTP_I2C_EXC_NONE);
    expect_rsp(4, AVTP_I2C_CODE_TR5, AVTP_I2C_EXC_NONE);

    assert_int_equal(fake.call, FAKE_WRITE);
    assert_int_equal(fake.addr, 0x50);
    assert_int_equal(fake.num_written, 3);
    assert_int_equal(fake.written[2], 0x42);
}

static void listener_write_read(void **state)
{
    (void)state;
    fake.read_data[0] = 0xAB;
    fake.read_data[1] = 0xCD;
    add(AVTP_I2C_CODE_CR1, 0x48 << 1);
    add(AVTP_I2C_CODE_CR3, 0x00);
    add(AVTP_I2C_CODE_CR5, (0x48 << 1) | 1);
    add(AVTP_I2C_CODE_CR6, 0);
    add(AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(run(), 5);
    expect_rsp(2, AVTP_I2C_CODE_TR2, AVTP_I2C_EXC_NONE);
    expect_rsp(3, AVTP_I2C_CODE_TR3, AVTP_I2C_EXC_NONE);
    expect_rsp(4, AVTP_I2C_CODE_TR3, AVTP_I2C_EXC_NONE);
    assert_int_equal(Avtp_I2C_GetI2CData(&rsp[3]), 0xAB);
    assert_int_equal(Avtp_I2C_GetI2CData(&rsp[4]), 0xCD);

    assert_int_equal(fake.calls, 1);
    assert_int_equal(fake.call, FAKE_WRITE_READ);
    assert_int_equal(fake.num_written, 1);
    assert_int_equal(fake.num_read, 2);
}

static void listener_read(void **state)
{
    (void)state;
    fake.read_data[0] = 0x11;
    add(AVTP_I2C_CODE_CR1, (0x23 << 1) | 1);
    add(AVTP_I2C_CODE_CR6, 0);
    add(AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(run(), 3);
    expect_rsp(1, AVTP_I2C_CODE_TR3, AVTP_I2C_EXC_NONE);
    assert_int_equal(Avtp_I2C_GetI2CData(&rsp[1]), 0x11);
    assert_int_equal(fake.call, FAKE_READ);
    assert_int_equal(fake.addr, 0x23);
    assert_int_equal(fake.num_read, 2);
}

/* Responses carry the transaction_num and bus ID of their request (9.4.16.8) */
static void listener_response_fields(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    Avtp_I2C_SetTransactionNum(&req[0], 0x77);

    run();
    assert_int_equal(Avtp_I2C_GetTransactionNum(&rsp[0]), 0x77);
    assert_int_equal(Avtp_I2C_GetI2CBusId(&rsp[0]), 0);
}

static void listener_transaction_num_mismatch(void **state)
{
    (void)state;
    add_with_options(AVTP_I2C_CODE_CR1, 0x50 << 1, 0x10, true);
    add_with_options(AVTP_I2C_CODE_CR3, 0x42, 0x11, true);
    add_with_options(AVTP_I2C_CODE_CR4, 0, 0x10, true);

    assert_int_equal(run(), 3);
    expect_rsp(0, AVTP_I2C_CODE_TR2, AVTP_I2C_EXC_NONE);
    expect_rsp(1, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_TRANSACTION_NUM);
    expect_rsp(2, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_START_ERROR);
    assert_int_equal(fake.calls, 0);
}

static void listener_suppresses_unrequested_responses(void **state)
{
    (void)state;
    add_with_options(AVTP_I2C_CODE_CR1, 0x50 << 1, 1, false);
    add_with_options(AVTP_I2C_CODE_CR3, 0x42, 1, false);
    add_with_options(AVTP_I2C_CODE_CR4, 0, 1, false);

    assert_int_equal(run(), 0);
    assert_int_equal(fake.call, FAKE_WRITE);
    assert_int_equal(fake.addr, 0x50);
    assert_int_equal(fake.num_written, 1);
    assert_int_equal(fake.written[0], 0x42);
}

/* ---------------- bus errors ---------------- */

static void listener_write_nack(void **state)
{
    (void)state;
    fake.ret = -EIO;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    add(AVTP_I2C_CODE_CR3, 0x00);
    add(AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(run(), 3);
    expect_rsp(2, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_NONE);
}

static void listener_read_timeout(void **state)
{
    (void)state;
    fake.ret = -ETIMEDOUT;
    add(AVTP_I2C_CODE_CR1, (0x23 << 1) | 1);
    add(AVTP_I2C_CODE_CR6, 0);
    add(AVTP_I2C_CODE_CR7, 0);

    assert_int_equal(run(), 3);
    expect_rsp(1, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_BUS_TIMEOUT);
    /* transaction aborted: the rest has no START */
    expect_rsp(2, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_START_ERROR);
    assert_int_equal(fake.calls, 1);
}

static void listener_bus_busy(void **state)
{
    (void)state;
    fake.ret = -EBUSY;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    add(AVTP_I2C_CODE_CR3, 0x00);
    add(AVTP_I2C_CODE_CR4, 0);

    run();
    expect_rsp(2, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_BUS_BUSY);
}

/* ---------------- protocol errors ---------------- */

static void listener_start_error(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR3, 0x00);
    add(AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(run(), 2);
    expect_rsp(0, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_START_ERROR);
    expect_rsp(1, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_START_ERROR);
    assert_int_equal(fake.calls, 0);
}

static void listener_sequence_error(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    add(AVTP_I2C_CODE_CR6, 0); /* read byte in the write phase */
    add(AVTP_I2C_CODE_CR4, 0);

    assert_int_equal(run(), 3);
    expect_rsp(0, AVTP_I2C_CODE_TR2, AVTP_I2C_EXC_NONE);
    expect_rsp(1, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_SEQUENCE_ERROR);
    expect_rsp(2, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_START_ERROR);
    assert_int_equal(fake.calls, 0);
}

static void listener_wrong_bus(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    Avtp_I2C_SetI2CBusId(&req[0], 1);

    assert_int_equal(run(), 1);
    expect_rsp(0, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_CONTROLLER_CONFLICT);
    assert_int_equal(Avtp_I2C_GetI2CBusId(&rsp[0]), 1);
}

static void listener_unsupported(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR2, 0x12);
    add(AVTP_I2C_CODE_CR8, 0x50 << 1);
    add(AVTP_I2C_CODE_TR2, 0);
    add(0xD, 0); /* reserved */

    assert_int_equal(run(), 4);
    for (size_t i = 0; i < 4; i++) {
        expect_rsp(i, AVTP_I2C_CODE_TR1, I2C1722_EXC_UNSUPPORTED);
    }
}

/* ---------------- buffer limits ---------------- */

static void listener_write_buffer_full(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR1, 0x50 << 1);
    for (int i = 0; i < 257; i++) {
        add(AVTP_I2C_CODE_CR3, (uint8_t)i);
    }

    assert_int_equal(run(), 258);
    expect_rsp(256, AVTP_I2C_CODE_TR2, AVTP_I2C_EXC_NONE);
    expect_rsp(257, AVTP_I2C_CODE_TR1, I2C1722_EXC_NO_BUFFER);
    assert_int_equal(fake.calls, 0);
}

static void listener_read_buffer_full(void **state)
{
    (void)state;
    add(AVTP_I2C_CODE_CR1, (0x50 << 1) | 1);
    for (int i = 0; i < 64; i++) {
        add(AVTP_I2C_CODE_CR6, 0);
    }
    add(AVTP_I2C_CODE_CR7, 0); /* 65 bytes in total */

    run();
    expect_rsp(1, AVTP_I2C_CODE_TR1, I2C1722_EXC_NO_BUFFER);
    assert_int_equal(fake.calls, 0);
}

static void listener_read_missing_cr7(void **state)
{
    (void)state;

    /* Start a read transaction. */
    add(AVTP_I2C_CODE_CR1, 0xA1);

    /* Request one read byte, but omit the final CR7. */
    add(AVTP_I2C_CODE_CR6, 0x00);
    size_t nrsp = run();

    /* The incomplete read must produce an error. */
    assert_int_equal(nrsp, 2);
    expect_rsp(0, AVTP_I2C_CODE_TR2, AVTP_I2C_EXC_NONE);
    expect_rsp(1, AVTP_I2C_CODE_TR1, AVTP_I2C_EXC_SEQUENCE_ERROR);

    /* The physical I2C driver must not have been called. */
    assert_int_equal(fake.calls, 0);
}


int main(void)
{
    const struct CMUnitTest tests[] = {
        /* normal transactions */
        cmocka_unit_test_setup(listener_write, setup),
        cmocka_unit_test_setup(listener_write_read, setup),
        cmocka_unit_test_setup(listener_read, setup),
        cmocka_unit_test_setup(listener_response_fields, setup),
        cmocka_unit_test_setup(listener_transaction_num_mismatch, setup),
        cmocka_unit_test_setup(listener_suppresses_unrequested_responses, setup),
        /* bus errors */
        cmocka_unit_test_setup(listener_write_nack, setup),
        cmocka_unit_test_setup(listener_read_timeout, setup),
        cmocka_unit_test_setup(listener_bus_busy, setup),
        /* protocol errors */
        cmocka_unit_test_setup(listener_start_error, setup),
        cmocka_unit_test_setup(listener_sequence_error, setup),
        cmocka_unit_test_setup(listener_wrong_bus, setup),
        cmocka_unit_test_setup(listener_unsupported, setup),
        cmocka_unit_test_setup(listener_read_missing_cr7, setup),
        /* buffer limits */
        cmocka_unit_test_setup(listener_write_buffer_full, setup),
        cmocka_unit_test_setup(listener_read_buffer_full, setup),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
