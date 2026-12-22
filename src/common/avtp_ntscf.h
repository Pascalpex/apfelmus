#ifndef AVTP_NTSCF_H
#define AVTP_NTSCF_H

#include <stdint.h>
#include <stddef.h>

/*
 * Encode an ACF payload into an NTSCF AVTP PDU.
 *
 * Returns the number of bytes written, or -1 on failure.
 */
int avtp_ntscf_encode(
    uint8_t *pdu,
    size_t pdu_size,
    int use_udp,
    uint8_t ntscf_version,
    uint64_t stream_id,
    uint32_t seq_num,
    const uint8_t *acf_data,
    size_t acf_len
);

/*
 * Decode an NTSCF AVTP PDU.
 *
 * On success, acf_data points into the supplied PDU buffer.
 * The caller must keep the PDU buffer valid while using this pointer.
 *
 * Returns 0 on success, or -1 on failure.
 */
int avtp_ntscf_decode(
    const uint8_t *pdu,
    size_t pdu_length,
    int use_udp,
    uint64_t stream_id,
    const uint8_t **acf_data,
    size_t *acf_len,
    uint32_t *seq_num
);

#endif