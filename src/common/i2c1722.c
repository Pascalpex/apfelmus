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
 * i2c1722.c - packing / unpacking of ACF_I2C messages into IEEE 1722 NTSCF frames
 */
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include "i2c1722.h"

int i2c_to_avtp(
    uint8_t *pdu,
    size_t pdu_size,
    int use_udp,
    i2c1722_format_t format,
    uint8_t avtp_version,
    uint64_t stream_id,
    uint32_t seq_num,
    uint64_t avtp_timestamp,
    const Avtp_I2C_t *msgs,
    uint8_t num_msgs)
{

    if (msgs == NULL || num_msgs == 0)
    {
        return -1;
    }

    size_t acf_len = (size_t)num_msgs * AVTP_I2C_HEADER_LEN;

    // Select the generic AVTP codec; I2C messages are the shared payload.
    switch (format)
    {
    case I2C1722_FORMAT_NTSCF:
        return avtp_ntscf_encode(
            pdu, pdu_size, use_udp, avtp_version,
            stream_id, seq_num,
            (const uint8_t *)msgs, acf_len);

    case I2C1722_FORMAT_TSCF:
        return avtp_tscf_encode(
            pdu, pdu_size, use_udp, avtp_version,
            stream_id, seq_num, avtp_timestamp,
            (const uint8_t *)msgs, acf_len);

    default:
        return -1; // Reject unknown transport formats.
    }
}




int avtp_to_i2c(
    const uint8_t *pdu,
    size_t pdu_length,
    int use_udp,
    i2c1722_format_t format,
    uint64_t stream_id,
    Avtp_I2C_t *msgs,
    uint8_t max_msgs,
    uint32_t *seq_num, 
    uint64_t *avtp_timestamp)
{
    const uint8_t *acf = NULL;
    size_t remaining = 0;

    if (msgs == NULL || seq_num == NULL || max_msgs == 0)
    {
        return -1;
    }
    
    if (avtp_timestamp != NULL) 
    {
        *avtp_timestamp = 0;  // NTSCF has no TSCF timestamp.
    }

    // Decode the selected AVTP transport format.
    switch (format)
    {
    case I2C1722_FORMAT_NTSCF:
        if (avtp_ntscf_decode(
                pdu, pdu_length, use_udp, stream_id,
                &acf, &remaining, seq_num) < 0)
        {
            return -1;
        }
        break;

    case I2C1722_FORMAT_TSCF:
        if (avtp_tscf_decode(
                pdu, pdu_length, use_udp, stream_id,
                &acf, &remaining, seq_num, avtp_timestamp) < 0)
        {
            return -1;
        }

        if (avtp_timestamp != NULL) {
            printf("TSCF RX seq=%u timestamp=%llu ns\n",
               *seq_num,
               (unsigned long long)*avtp_timestamp);
    }

        break;

    default:
        return -1; // Reject unknown transport formats.
    }

    // Each I2C ACF message must occupy exactly one fixed-size entry.
    if (remaining % AVTP_I2C_HEADER_LEN != 0)
    {
        return -1;
    }

    // Validate and copy individual I2C ACF messages.
    uint8_t n = 0;

    while (remaining > 0)
    {
        if (n >= max_msgs ||
            !Avtp_I2C_IsValid((const Avtp_I2C_t *)acf, remaining))
        {
            return -1;
        }

        memcpy(&msgs[n++], acf, AVTP_I2C_HEADER_LEN);

        acf += AVTP_I2C_HEADER_LEN;
        remaining -= AVTP_I2C_HEADER_LEN;
    }

    return n;
}

/* ---------------- Remote I2C API (controller side) ---------------- */

/* Appends one request message (TRR set, so the target answers every message). */
static void add_request(Avtp_I2C_t *msgs, size_t *n, uint8_t code, uint8_t txn, uint16_t bus_id,
                        uint8_t data)
{
    Avtp_I2C_CreateAcfMessage(&msgs[*n], code, true, txn, 0, AVTP_I2C_EXC_NONE, data);
    Avtp_I2C_SetI2CBusId(&msgs[*n], bus_id);
    (*n)++;
}

/* Write transaction: CR1 (addr+W), CR3 per data byte, CR4 (STOP). Returns -1 if too long. */
static int build_write(Avtp_I2C_t *msgs, uint8_t txn, uint16_t bus_id, uint8_t addr,
                       const uint8_t *data, size_t len)
{
    size_t n = 0;

    if (len > I2C1722_MAX_MSGS - 2)
    {
        return -1;
    }
    add_request(msgs, &n, AVTP_I2C_CODE_CR1, txn, bus_id, (uint8_t)(addr << 1));
    for (size_t i = 0; i < len; i++)
    {
        add_request(msgs, &n, AVTP_I2C_CODE_CR3, txn, bus_id, data[i]);
    }
    add_request(msgs, &n, AVTP_I2C_CODE_CR4, txn, bus_id, 0);
    return (int)n;
}

/*
 * Read transaction. With wlen > 0: CR1 (addr+W), CR3 per write byte, CR5 (addr+R);
 * with wlen == 0: CR1 (addr+R). Then CR6 per read byte and CR7 for the last one.
 * Returns -1 if too long.
 */
static int build_write_read(Avtp_I2C_t *msgs, uint8_t txn, uint16_t bus_id, uint8_t addr,
                            const uint8_t *wdata, size_t wlen, size_t rlen)
{
    size_t n = 0;

    if (rlen == 0 ||
        wlen > I2C1722_MAX_MSGS - 2 ||
        rlen > I2C1722_MAX_MSGS - 2 - wlen)
    {
        return -1;
    }
    if (wlen > 0)
    {
        add_request(msgs, &n, AVTP_I2C_CODE_CR1, txn, bus_id, (uint8_t)(addr << 1));
        for (size_t i = 0; i < wlen; i++)
        {
            add_request(msgs, &n, AVTP_I2C_CODE_CR3, txn, bus_id, wdata[i]);
        }
        add_request(msgs, &n, AVTP_I2C_CODE_CR5, txn, bus_id, (uint8_t)((addr << 1) | 1));
    }
    else
    {
        add_request(msgs, &n, AVTP_I2C_CODE_CR1, txn, bus_id, (uint8_t)((addr << 1) | 1));
    }
    for (size_t i = 0; i + 1 < rlen; i++)
    {
        add_request(msgs, &n, AVTP_I2C_CODE_CR6, txn, bus_id, 0);
    }
    add_request(msgs, &n, AVTP_I2C_CODE_CR7, txn, bus_id, 0);
    return (int)n;
}

/* Returns 0 if no response is TR1 and exactly rlen TR3 bytes were collected, -1 otherwise. */
static int parse_response(const Avtp_I2C_t *rsp, int n, uint8_t *rdata, size_t rlen)
{
    size_t got = 0;

    for (int i = 0; i < n; i++)
    {
        uint8_t code = Avtp_I2C_GetI2CCode(&rsp[i]);
        if (code == AVTP_I2C_CODE_TR1)
        {
            return -1;
        }
        if (code == AVTP_I2C_CODE_TR3 && got < rlen)
        {
            rdata[got++] = Avtp_I2C_GetI2CData(&rsp[i]);
        }
    }
    return got == rlen ? 0 : -1;
}

/*
 * Sends the requests in one frame, waits for the answer to this transaction
 * and evaluates it (TR1 -> -EIO, TR3 bytes -> rdata).
 * Answers to older transactions (e.g. arriving after a timeout) are dropped.
 * Returns 0 or a negative errno.
 */
static int request(struct i2c1722_link *link, const Avtp_I2C_t *req, int nreq,
                   uint8_t *rdata, size_t rlen)
{
    uint8_t pdu[I2C1722_MAX_PDU_SIZE(I2C1722_MAX_MSGS)]; // Supports both formats.
    Avtp_I2C_t rsp[I2C1722_MAX_MSGS];
    uint64_t rsp_timestamp = 0;  // Stores the timestamp received in the response.

    if (link == NULL || req == NULL || nreq <= 0 ||
        (rlen > 0 && rdata == NULL) ||
        link->send == NULL || link->recv == NULL)
    {
        return -EINVAL;
    }

    uint8_t txn = Avtp_I2C_GetTransactionNum(&req[0]);

    // Encode the request using the configured transport format.
    if (link->format == I2C1722_FORMAT_TSCF) {
        if (link->get_timestamp == NULL) {
            return -ENOTSUP;
        }

        int ret = link->get_timestamp(link->ctx, &link->avtp_timestamp);
        if (ret < 0) {
            return ret;
        }
    }

    int len = i2c_to_avtp(
        pdu, sizeof(pdu), link->use_udp,
        link->format, link->avtp_version,
        I2C1722_CONTROLLER_STREAM_ID, link->seq++,
        link->avtp_timestamp, req, (uint8_t)nreq);

    if (len < 0)
    {
        return -EINVAL;
    }
    printf("Controller: sending %d bytes\n", len);

    int ret = link->send(link->ctx, pdu, (size_t)len);
    if (ret < 0)
    {
        return ret;
    }

    for (;;)
    {
        int rx_len = link->recv(link->ctx, pdu, sizeof(pdu));
        if (rx_len <= 0)
        {
            return rx_len < 0 ? rx_len : -EIO;
        }

        uint64_t t4 = 0;

        if (link->get_timestamp(link->ctx, &t4) < 0) {
            return -EIO;
        }

        printf("T1 (request sent): %llu ns\n",
            (unsigned long long)link->avtp_timestamp);
        printf("T4 (response received): %llu ns\n",
            (unsigned long long)t4);
        printf("Controller round-trip time: %.3f ms\n",
            (double)(t4 - link->avtp_timestamp) / 1000000.0);

        if ((size_t)rx_len > sizeof(pdu))
        {
            return -EMSGSIZE;
        }

        uint32_t rsp_seq;

        // Decode the response using the same configured format.
        int m = avtp_to_i2c(
            pdu, (size_t)rx_len, link->use_udp,
            link->format, I2C1722_TARGET_STREAM_ID,
            rsp, I2C1722_MAX_MSGS, &rsp_seq, &rsp_timestamp);

        if (m > 0 && Avtp_I2C_GetTransactionNum(&rsp[0]) == txn)
        {
            return parse_response(rsp, m, rdata, rlen) == 0 ? 0 : -EIO;
        }

        // Invalid frame or answer to another transaction: keep waiting.
    }
}

int i2c1722_write(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr,
                  const uint8_t *buf, size_t len)
{
    if (link == NULL || (len > 0 && buf == NULL))
    {
        return -EINVAL;
    }

    Avtp_I2C_t req[I2C1722_MAX_MSGS];
    uint8_t txn = link->txn + 1;

    int n = build_write(req, txn, bus_id, addr, buf, len);
    if (n < 0)
    {
        return -EINVAL;
    }

    link->txn = txn;
    return request(link, req, n, NULL, 0);
}

int i2c1722_read(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr,
                 uint8_t *buf, size_t len)
{
    return i2c1722_write_read(link, bus_id, addr, NULL, 0, buf, len);
}

int i2c1722_write_read(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr,
                       const uint8_t *wbuf, size_t wlen, uint8_t *rbuf, size_t rlen)
{
    if (link == NULL ||
        (wlen > 0 && wbuf == NULL) ||
        (rlen > 0 && rbuf == NULL))
    {
        return -EINVAL;
    }

    Avtp_I2C_t req[I2C1722_MAX_MSGS];
    uint8_t txn = link->txn + 1;

    int n = build_write_read(req, txn, bus_id, addr, wbuf, wlen, rlen);
    if (n < 0)
    {
        return -EINVAL;
    }

    link->txn = txn;
    return request(link, req, n, rbuf, rlen);
}