
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include <string.h>

#include "avtp_ntscf.h"
#include "avtp/acf/Ntscf.h"
#include "avtp/Udp.h"



/*
 * Encode an ACF payload into an NTSCF AVTP PDU.
 *
 * The ACF payload is copied directly after the NTSCF header.
 */
int avtp_ntscf_encode(
    uint8_t *pdu,
    size_t pdu_size,
    int use_udp,
    uint8_t ntscf_version,
    uint64_t stream_id,
    uint32_t seq_num,
    const uint8_t *acf_data,
    size_t acf_len)
{
    size_t offset = use_udp ? AVTP_UDP_HEADER_LEN : 0;

    if ((use_udp != 0 && use_udp != 1) || (ntscf_version != AVTPDU_VERSION_0 &&
    ntscf_version != AVTPDU_VERSION_1))
    {
        return -1;
    }

    size_t cf_header_len;
    const Avtp_FieldDescriptor_t *field_desc;

    /* Select the correct header length and field descriptor. */
    if (ntscf_version == AVTPDU_VERSION_0)
    {
        cf_header_len = AVTP_NTSCF_HEADER_LEN_V0;
        field_desc = Avtp_NtscfFieldDescV0;
    }
    else if (ntscf_version == AVTPDU_VERSION_1)
    {
        cf_header_len = AVTP_NTSCF_HEADER_LEN_V1;
        field_desc = Avtp_NtscfFieldDescV1;
    }
    else
    {
        return -1;
    }

    /* Calculate the maximum ACF payload length. */
    size_t max_acf_len =
        (1U << field_desc[
            AVTP_NTSCF_FIELD_NTSCF_DATA_LENGTH].bits) - 1;

    if (pdu == NULL ||
        acf_data == NULL ||
        acf_len == 0 ||
        acf_len > max_acf_len ||
        pdu_size < offset + cf_header_len ||
        acf_len > pdu_size - offset - cf_header_len ||
        offset + cf_header_len + acf_len > INT_MAX)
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

    /* 2. NTSCF header */
    Avtp_Ntscf_t *ntscf =
        (Avtp_Ntscf_t *)(pdu + offset);

    Avtp_Ntscf_Init(ntscf, ntscf_version);
    Avtp_Ntscf_SetSequenceNum(ntscf, seq_num);
    Avtp_Ntscf_SetStreamId(ntscf, stream_id);

    /* 3. Copy ACF payload */
    memcpy((uint8_t *)ntscf + cf_header_len,
           acf_data,
           acf_len);

    /* 4. Set NTSCF data length */
    Avtp_Ntscf_SetNtscfDataLength(
        ntscf, (uint16_t)acf_len);

    return (int)(offset + cf_header_len + acf_len);
}


/*
 * Decode an NTSCF AVTP PDU.
 *
 * On success, acf_data points to the ACF payload inside the
 * original PDU. The caller must keep the PDU buffer valid.
 *
 * Returns 0 on success, or -1 on failure.
 * No I2C-specific processing is performed here.
 */
int avtp_ntscf_decode(
    const uint8_t *pdu,
    size_t pdu_length,
    int use_udp,
    uint64_t stream_id,
    const uint8_t **acf_data,
    size_t *acf_len,
    uint32_t *seq_num)
{
    size_t offset = use_udp ? AVTP_UDP_HEADER_LEN : 0;

    if (pdu == NULL ||
        acf_data == NULL ||
        acf_len == NULL ||
        seq_num == NULL ||
        (use_udp != 0 && use_udp != 1) ||
        pdu_length < offset)
    {
        return -1;
    }

    /* 1. Validate NTSCF header and stream ID */
    const Avtp_Ntscf_t *ntscf =
        (const Avtp_Ntscf_t *)(pdu + offset);

    if (!Avtp_Ntscf_IsValid(ntscf, pdu_length - offset) ||
        Avtp_Ntscf_GetStreamId(ntscf) != stream_id)
    {
        return -1;
    }

    /* 2. Extract sequence number */
    *seq_num = Avtp_Ntscf_GetSequenceNum(ntscf);

    /* 3. Locate ACF payload */
    *acf_data =
        (const uint8_t *)ntscf +
        Avtp_Ntscf_GetHeaderLen(ntscf);

    *acf_len = Avtp_Ntscf_GetNtscfDataLength(ntscf);

    return 0;
}
