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

#include "i2c_listener.h"
#include "i2c1722.h"

#include <zephyr/drivers/i2c.h>
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#define WRITE_BUF_SIZE 256
#define READ_BUF_SIZE  64

/* The target has a single I2C bus, requests for other bus IDs are rejected */
#define LISTENER_BUS_ID 0

/**
 * @brief Stores the state and data of an ongoing I2C transaction.
 *
 * Device independent: write bytes (CR3) are buffered and executed on the bus
 * at STOP (CR4) or at the first read (CR6/CR7), because Zephyr executes a
 * whole I2C transaction in one call.
 */
typedef struct {
    bool active;            /* between CR1 and the end of the transaction */
    uint8_t address;
    bool read;              /* read phase: CR1 with R bit, or after CR5 */
    uint8_t transaction_num;

    uint8_t write_data[WRITE_BUF_SIZE];
    size_t write_length;

    uint8_t read_data[READ_BUF_SIZE];
    size_t read_length;
    size_t read_pos;
} i2c_transaction_t;

/** Holds the state of the currently active ACF-I2C transaction. */
static i2c_transaction_t current_transaction;

/* Creates the response: copies transaction number, event and bus ID from the request. */
static void create_response(const i2c1722_message_t *request, i2c1722_message_t *response,
                            uint8_t response_code, uint8_t exception_code, uint8_t response_data)
{
    Avtp_I2C_CreateAcfMessage(response, response_code, false,
                              Avtp_I2C_GetTransactionNum(request), Avtp_I2C_GetEvt(request),
                              exception_code, response_data);
    Avtp_I2C_SetI2CBusId(response, Avtp_I2C_GetI2CBusId(request));
}

static bool create_response_if_requested(const Avtp_I2C_t *request, Avtp_I2C_t *response,
                                         uint8_t response_code, uint8_t exception_code,
                                         uint8_t response_data)
{
    if (!Avtp_I2C_IsTrr(request)) {
        return false;
    }

    create_response(request, response, response_code, exception_code, response_data);
    return true;
}

/* Ends the transaction, e.g. after an error. Following requests need a new CR1. */
static void abort_transaction(void)
{
    memset(&current_transaction, 0, sizeof(current_transaction));
}

/*
 * Maps the return value of the Zephyr I2C functions to an exception code
 * (IEEE 1722-2025, Table 29). A NACK is reported by TR1 itself, so it has no exception.
 */
static uint8_t bus_error_to_exception(int ret)
{
    switch (ret) {
    case -EIO:
        return AVTP_I2C_EXC_NONE;
    case -EBUSY:
        return AVTP_I2C_EXC_BUS_BUSY;
    default:
        return AVTP_I2C_EXC_BUS_TIMEOUT;
    }
}

/*
 * Number of bytes to read for the read starting at requests[index]:
 * the CR6 messages that follow plus the final CR7.
 */
static bool count_reads(const i2c1722_message_t *requests, size_t num_requests,
                        size_t index, size_t *count)
{
    *count = 0;

    for (size_t i = index; i < num_requests; i++) {
        uint8_t code = requests[i].code;

        if (code == AVTP_I2C_CODE_CR6 || code == AVTP_I2C_CODE_CR7) {
            (*count)++;

            if (code == AVTP_I2C_CODE_CR7) {
                return true;
            }
        } else {
            break;
        }
    }

    return false;
}

/**
 * @brief Executes requests[index] and creates its response, device independent.
 *
 * CR1 START + address, CR3 write byte, CR5 repeated START + read address,
 * CR6/CR7 read byte (CR7 = last byte + STOP), CR4 STOP.
 * The whole request list is passed so a read can look ahead for its length.
 *
 * Errors are answered with TR1 and an exception code, and the transaction is
 * aborted: bus errors (NACK, timeout, busy), a wrong bus ID (0xA), requests
 * without a running transaction (0xC), requests that do not fit the current
 * phase (0xD), unsupported codes and full buffers (I2C1722_EXC_*).
 *
 * @return true if a response was requested and created.
 */
static bool execute_request(const struct device *i2c_dev, const i2c1722_message_t *requests,
                            size_t num_requests, size_t index, i2c1722_message_t *response)
{
    const i2c1722_message_t *request = &requests[index];
    i2c_transaction_t *t = &current_transaction;
    uint8_t code = request->code;
    uint8_t data = request->data;
    uint8_t rsp_code = AVTP_I2C_CODE_TR2;
    uint8_t exc = AVTP_I2C_EXC_NONE;
    uint8_t rsp_data = 0;
    int ret;

    if (Avtp_I2C_GetI2CBusId(request) != LISTENER_BUS_ID) {
        return create_response_if_requested(request, response, AVTP_I2C_CODE_TR1,
                                            AVTP_I2C_EXC_CONTROLLER_CONFLICT, 0);
    }

    if (t->active &&
        Avtp_I2C_GetTransactionNum(request) != t->transaction_num) {
        abort_transaction();
        return create_response_if_requested(request, response, AVTP_I2C_CODE_TR1,
                                            AVTP_I2C_EXC_TRANSACTION_NUM, 0);
    }

    /* Everything except START needs a running transaction */
    if (!t->active && (code == AVTP_I2C_CODE_CR3 || code == AVTP_I2C_CODE_CR4 ||
                       code == AVTP_I2C_CODE_CR5 || code == AVTP_I2C_CODE_CR6 ||
                       code == AVTP_I2C_CODE_CR7)) {
        return create_response_if_requested(request, response, AVTP_I2C_CODE_TR1,
                                            AVTP_I2C_EXC_START_ERROR, 0);
    }

    switch (code) {
    case AVTP_I2C_CODE_CR1: /* START + address byte: new transaction */
        memset(t, 0, sizeof(*t));
        t->active = true;
        t->address = data >> 1;
        t->read = (data & 0x01U) != 0U;
        t->transaction_num = Avtp_I2C_GetTransactionNum(request);
        break;

    case AVTP_I2C_CODE_CR3: /* buffer one write byte */
        if (t->read) {
            exc = AVTP_I2C_EXC_SEQUENCE_ERROR; /* write byte in the read phase */
        } else if (t->write_length >= WRITE_BUF_SIZE) {
            exc = I2C1722_EXC_NO_BUFFER;
        } else {
            t->write_data[t->write_length++] = data;
        }
        break;

    case AVTP_I2C_CODE_CR5: /* repeated START: read phase */
        if (t->read) {
            exc = AVTP_I2C_EXC_SEQUENCE_ERROR; /* restart from the read phase would be CR8 */
        } else {
            t->read = true;
        }
        break;

    case AVTP_I2C_CODE_CR6: /* read one byte */
    case AVTP_I2C_CODE_CR7: /* read last byte, NACK + STOP */
    {
        size_t n;

        /* The read sequence must contain a final CR7. */
        if (!count_reads(requests, num_requests, index, &n)) {
            exc = AVTP_I2C_EXC_SEQUENCE_ERROR;
            break;
        }

        /* Make sure the requested read fits into the buffer. */
        if (n > READ_BUF_SIZE) {
            exc = I2C1722_EXC_NO_BUFFER;
            break;
        }

        /* First read of this phase: execute the transaction on the bus. */
        if (t->read_pos >= t->read_length) {
            if (t->write_length > 0) {
                ret = i2c_write_read(i2c_dev, t->address, t->write_data,
                                     t->write_length, t->read_data, n);
            } else {
                ret = i2c_read(i2c_dev, t->read_data, (uint32_t)n, t->address);
            }

            if (ret < 0) {
                rsp_code = AVTP_I2C_CODE_TR1;
                exc = bus_error_to_exception(ret);
                break;
            }

            t->write_length = 0;
            t->read_length = n;
            t->read_pos = 0;
        }

        rsp_code = AVTP_I2C_CODE_TR3;
        rsp_data = t->read_data[t->read_pos++];

        if (code == AVTP_I2C_CODE_CR7) {
            t->active = false; /* STOP */
        }
        break;
    }

    case AVTP_I2C_CODE_CR4: /* STOP: execute the buffered write */
        if (!t->read && t->write_length > 0) {
            ret = i2c_write(i2c_dev, t->write_data, (uint32_t)t->write_length, t->address);
            if (ret < 0) {
                rsp_code = AVTP_I2C_CODE_TR1;
                exc = bus_error_to_exception(ret);
                break;
            }
        }
        t->active = false;
        rsp_code = AVTP_I2C_CODE_TR5;
        break;

    default: /* CR2 (10-bit address), CR8, response and reserved codes */
        exc = I2C1722_EXC_UNSUPPORTED;
        break;
    }

    if (rsp_code == AVTP_I2C_CODE_TR1 || exc != AVTP_I2C_EXC_NONE) {
        abort_transaction();
        return create_response_if_requested(request, response, AVTP_I2C_CODE_TR1, exc, 0);
    }

    return create_response_if_requested(request, response, rsp_code, AVTP_I2C_EXC_NONE,
                                        rsp_data);
}

size_t i2c_listener_execute(const struct device *i2c_dev,
                            const i2c1722_message_t *requests,
                            i2c1722_message_t *responses,
                            size_t num_requests)
{
    size_t rsp_count = 0;

    for (size_t i = 0; i < num_requests; i++) {
        if (execute_request(i2c_dev, requests, num_requests, i, &responses[rsp_count])) {
            rsp_count++;
        }
    }
    return rsp_count;
}
