#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include <string.h>

#include "avtp_tscf.h"
#include "avtp/acf/Tscf.h"
#include "avtp/Udp.h"

/*
 * Encode a payload into a TSCF AVTP PDU.
 *
 * The payload is copied directly after the TSCF header.
 * Returns the number of bytes written, or -1 on failure.
 */
int avtp_tscf_encode(
    uint8_t *pdu,
    size_t pdu_size,
    int use_udp,
    uint8_t tscf_version,
    uint64_t stream_id,
    uint32_t seq_num,
    uint64_t avtp_timestamp,
    const uint8_t *payload,
    size_t payload_len)
{
    size_t offset = use_udp ? AVTP_UDP_HEADER_LEN : 0;

    if ((use_udp != 0 && use_udp != 1) ||
        (tscf_version != AVTPDU_VERSION_0 &&
        tscf_version != AVTPDU_VERSION_1) ||
        (tscf_version == AVTPDU_VERSION_0 &&
        (seq_num > UINT8_MAX || avtp_timestamp > UINT32_MAX)))
    {
        return -1;
    }

    size_t header_len =
        (tscf_version == AVTPDU_VERSION_1)
            ? AVTP_TSCF_HEADER_LEN_V1
            : AVTP_TSCF_HEADER_LEN_V0;

    if (pdu == NULL ||
        payload == NULL ||
        payload_len == 0 ||
        payload_len > UINT16_MAX ||
        pdu_size < offset + header_len ||
        payload_len > pdu_size - offset - header_len ||
        offset + header_len + payload_len > INT_MAX)
    {
        return -1;
    }

    /* 1. UDP encapsulation header */
    if (use_udp)
    {
        Avtp_Udp_Init((Avtp_Udp_t *)pdu);
        Avtp_Udp_SetEncapsulationSeqNo(
            (Avtp_Udp_t *)pdu, seq_num);
    }

    /* 2. TSCF header */
    Avtp_Tscf_t *tscf = (Avtp_Tscf_t *)(pdu + offset);

    Avtp_Tscf_Init(tscf, tscf_version);
    Avtp_Tscf_SetSequenceNum(tscf, seq_num);
    Avtp_Tscf_SetStreamId(tscf, stream_id);
    Avtp_Tscf_SetAvtpTimestamp(tscf, avtp_timestamp);

    /* 3. Copy payload */
    memcpy((uint8_t *)tscf + header_len, payload, payload_len);

    /* 4. Set stream data length */
    Avtp_Tscf_SetStreamDataLength(
        tscf, (uint16_t)payload_len);

    return (int)(offset + header_len + payload_len);
}

/*
 * Decodes a TSCF AVTP PDU by validating its header and Stream ID,
 * and extracting the sequence number, timestamp, and payload.
 */
int avtp_tscf_decode(
    const uint8_t *pdu,
    size_t pdu_length,
    int use_udp,
    uint64_t stream_id,
    const uint8_t **payload,
    size_t *payload_len,
    uint32_t *seq_num,
    uint64_t *avtp_timestamp)
{
    size_t offset = use_udp ? AVTP_UDP_HEADER_LEN : 0;

    if (pdu == NULL ||
        payload == NULL ||
        payload_len == NULL ||
        seq_num == NULL ||
        avtp_timestamp == NULL ||
        (use_udp != 0 && use_udp != 1) ||
        pdu_length < offset)
    {
        return -1;
    }

    const Avtp_Tscf_t *tscf =
        (const Avtp_Tscf_t *)(pdu + offset);

    if (!Avtp_Tscf_IsValid(tscf, pdu_length - offset) ||
        Avtp_Tscf_GetStreamId(tscf) != stream_id)
    {
        return -1;
    }

    *seq_num = Avtp_Tscf_GetSequenceNum(tscf);
    *avtp_timestamp = Avtp_Tscf_GetAvtpTimestamp(tscf);
    *payload = (const uint8_t *)tscf +
               Avtp_Tscf_GetHeaderLen(tscf);
    *payload_len = Avtp_Tscf_GetStreamDataLength(tscf);

    return 0;
}