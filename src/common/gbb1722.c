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

#include <errno.h>
#include <string.h>

#include "gbb1722.h"
#include "i2c1722.h"

/**
 * Creates an ACF_GBB request. The payload contains the target address byte,
 * with rd = 1 for a read request, followed by the data.
 *
 * @param buf Buffer for the message.
 * @param buf_size Size of buf in bytes.
 * @param op Non-zero for a write request, zero for a read request.
 * @param txn Value of the transaction_num field.
 * @param bus_id Value of the byte_bus_id field.
 * @param addr 7-bit I2C target address.
 * @param data Bytes to write. May be NULL if len is 0.
 * @param len Number of bytes in data.
 * @param read_size Value of the read_size field.
 * @returns Length of the message in bytes, or -1 on invalid arguments.
 */
static int build_request(uint8_t *buf, size_t buf_size, int op, uint8_t txn, uint16_t bus_id,
                         uint8_t addr, const uint8_t *data, size_t len, uint16_t read_size)
{
    size_t payload_len = 1 + len;

    if (buf == NULL || (len > 0 && data == NULL) || addr > 0x7F || bus_id > 0x7FF ||
        payload_len > GBB1722_MAX_PAYLOAD || buf_size < GBB1722_MSG_SIZE(payload_len))
    {
        return -1;
    }

    Avtp_Gbb_t *msg = (Avtp_Gbb_t *)buf;
    Avtp_Gbb_Init(msg);
    Avtp_Gbb_SetByteBusId(msg, bus_id);
    Avtp_Gbb_SetTransactionNum(msg, txn);
    Avtp_Gbb_SetOp(msg, op != 0);
    Avtp_Gbb_SetReadSize(msg, read_size);

    msg->payload[0] = (uint8_t)((addr << 1) | (op ? 0 : 1));
    if (len > 0)
    {
        memcpy(&msg->payload[1], data, len);
    }

    Avtp_Gbb_SetPayloadLength(msg, (uint16_t)payload_len);

    return (int)GBB1722_MSG_SIZE(payload_len);
}

int gbb_build_write(uint8_t *buf, size_t buf_size, uint8_t txn, uint16_t bus_id, uint8_t addr,
                    const uint8_t *data, size_t len)
{
    return build_request(buf, buf_size, 1, txn, bus_id, addr, data, len, 0);
}

int gbb_build_write_read(uint8_t *buf, size_t buf_size, uint8_t txn, uint16_t bus_id,
                         uint8_t addr, const uint8_t *wdata, size_t wlen, size_t rlen)
{
    if (rlen == 0 || rlen > 0x7FF)
    {
        return -1;
    }
    return build_request(buf, buf_size, 0, txn, bus_id, addr, wdata, wlen, (uint16_t)rlen);
}

int gbb_build_response(uint8_t *buf, size_t buf_size, const Avtp_Gbb_t *req, bool err,
                       const uint8_t *data, size_t len)
{
    if (buf == NULL || req == NULL || (len > 0 && data == NULL) || len > GBB1722_MAX_PAYLOAD ||
        buf_size < GBB1722_MSG_SIZE(len))
    {
        return -1;
    }

    Avtp_Gbb_t *msg = (Avtp_Gbb_t *)buf;
    Avtp_Gbb_Init(msg);
    Avtp_Gbb_SetByteBusId(msg, Avtp_Gbb_GetByteBusId(req));
    Avtp_Gbb_SetTransactionNum(msg, Avtp_Gbb_GetTransactionNum(req));
    Avtp_Gbb_SetOp(msg, Avtp_Gbb_IsOp(req));
    Avtp_Gbb_SetRsp(msg, true);
    Avtp_Gbb_SetErr(msg, err);

    if (len > 0)
    {
        memcpy(msg->payload, data, len);
    }
    Avtp_Gbb_SetPayloadLength(msg, (uint16_t)len);

    return (int)GBB1722_MSG_SIZE(len);
}

int gbb_to_avtp(uint8_t *pdu, size_t pdu_size, int use_udp, uint64_t stream_id, uint32_t seq_num,
                const uint8_t *msg, size_t msg_len)
{
    size_t offset = use_udp ? AVTP_UDP_HEADER_LEN : 0;

    if (pdu == NULL || msg == NULL || msg_len == 0 ||
        pdu_size < offset + AVTP_NTSCF_HEADER_LEN_V0 + msg_len)
    {
        return -1;
    }

    if (use_udp)
    {
        Avtp_Udp_Init((Avtp_Udp_t *)pdu);
        Avtp_Udp_SetEncapsulationSeqNo((Avtp_Udp_t *)pdu, seq_num);
    }

    Avtp_Ntscf_t *ntscf = (Avtp_Ntscf_t *)(pdu + offset);
    Avtp_Ntscf_Init(ntscf, AVTPDU_VERSION_0);
    Avtp_Ntscf_SetSequenceNum(ntscf, seq_num);
    Avtp_Ntscf_SetStreamId(ntscf, stream_id);
    Avtp_Ntscf_SetNtscfDataLength(ntscf, (uint16_t)msg_len);

    memcpy(pdu + offset + AVTP_NTSCF_HEADER_LEN_V0, msg, msg_len);

    return (int)(offset + AVTP_NTSCF_HEADER_LEN_V0 + msg_len);
}

int avtp_to_gbb(const uint8_t *pdu, size_t pdu_length, int use_udp, uint64_t stream_id,
                const Avtp_Gbb_t **msg, uint32_t *seq_num)
{
    size_t offset = use_udp ? AVTP_UDP_HEADER_LEN : 0;

    if (pdu == NULL || msg == NULL || seq_num == NULL || pdu_length < offset)
    {
        return -1;
    }

    const Avtp_Ntscf_t *ntscf = (const Avtp_Ntscf_t *)(pdu + offset);
    if (!Avtp_Ntscf_IsValid(ntscf, pdu_length - offset) ||
        Avtp_Ntscf_GetStreamId(ntscf) != stream_id)
    {
        return -1;
    }

    /* The NTSCF payload has to consist of exactly one ACF_GBB message. */
    const uint8_t *acf = (const uint8_t *)ntscf + Avtp_Ntscf_GetHeaderLen(ntscf);
    size_t acf_len = Avtp_Ntscf_GetNtscfDataLength(ntscf);
    const Avtp_Gbb_t *gbb = (const Avtp_Gbb_t *)acf;
    if (!Avtp_Gbb_IsValid(gbb, acf_len) ||
        Avtp_AcfCommon_GetAcfMsgLengthInBytes((const Avtp_AcfCommon_t *)gbb) != acf_len)
    {
        return -1;
    }

    *seq_num = Avtp_Ntscf_GetSequenceNum(ntscf);
    *msg = gbb;
    return 0;
}

/**
 * Sends one ACF_GBB request and waits for its response. Responses that do not
 * match the request (transaction_num, byte_bus_id, op) are dropped.
 *
 * @param link Link to the target.
 * @param msg ACF_GBB request.
 * @param msg_len Length of msg in bytes, or -1 if the request could not be created.
 * @param rdata Buffer for the read bytes. May be NULL if rlen is 0.
 * @param rlen Number of bytes expected in the response.
 * @returns 0 on success or a negative errno, see gbb1722_write_read().
 */
static int request(struct i2c1722_link *link, const uint8_t *msg, int msg_len, uint8_t *rdata,
                   size_t rlen)
{
    uint8_t pdu[GBB1722_PDU_SIZE(GBB1722_LINK_MAX_PAYLOAD)];
    const Avtp_Gbb_t *req = (const Avtp_Gbb_t *)msg;

    if (msg_len < 0 || rlen > GBB1722_LINK_MAX_PAYLOAD)
    {
        return -EINVAL;
    }

    int len = gbb_to_avtp(pdu, sizeof(pdu), link->use_udp, I2C1722_CONTROLLER_STREAM_ID,
                          link->seq++, msg, (size_t)msg_len);
    if (len < 0)
    {
        return -EINVAL;
    }
    int ret = link->send(link->ctx, pdu, (size_t)len);
    if (ret < 0)
    {
        return ret;
    }

    for (;;)
    {
        int rx_len = link->recv(link->ctx, pdu, sizeof(pdu));
        if (rx_len < 0)
        {
            return rx_len;
        }

        const Avtp_Gbb_t *rsp;
        uint32_t rsp_seq;
        if (avtp_to_gbb(pdu, (size_t)rx_len, link->use_udp, I2C1722_TARGET_STREAM_ID, &rsp,
                        &rsp_seq) != 0 ||
            !Avtp_Gbb_IsRsp(rsp) ||
            Avtp_Gbb_GetTransactionNum(rsp) != Avtp_Gbb_GetTransactionNum(req) ||
            Avtp_Gbb_GetByteBusId(rsp) != Avtp_Gbb_GetByteBusId(req) ||
            Avtp_Gbb_IsOp(rsp) != Avtp_Gbb_IsOp(req))
        {
            continue;
        }

        if (Avtp_Gbb_IsErr(rsp) || (size_t)Avtp_Gbb_GetPayloadLength(rsp) != rlen)
        {
            return -EIO;
        }
        if (rlen > 0)
        {
            memcpy(rdata, Avtp_Gbb_GetPayload(rsp), rlen);
        }
        return 0;
    }
}

int gbb1722_write(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr, const uint8_t *buf,
                  size_t len)
{
    uint8_t msg[GBB1722_MSG_SIZE(GBB1722_LINK_MAX_PAYLOAD)];
    int msg_len = gbb_build_write(msg, sizeof(msg), ++link->txn, bus_id, addr, buf, len);
    return request(link, msg, msg_len, NULL, 0);
}

int gbb1722_write_read(struct i2c1722_link *link, uint16_t bus_id, uint8_t addr,
                       const uint8_t *wbuf, size_t wlen, uint8_t *rbuf, size_t rlen)
{
    uint8_t msg[GBB1722_MSG_SIZE(GBB1722_LINK_MAX_PAYLOAD)];
    int msg_len =
        gbb_build_write_read(msg, sizeof(msg), ++link->txn, bus_id, addr, wbuf, wlen, rlen);
    return request(link, msg, msg_len, rbuf, rlen);
}
