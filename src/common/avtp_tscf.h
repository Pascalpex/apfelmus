
#ifndef AVTP_TSCF_H
#define AVTP_TSCF_H

#include <stdint.h>
#include <stddef.h>
#include "avtp/acf/Tscf.h"  // Defines the TSCF header lengths.

/*
 * Encode a payload into a TSCF AVTP PDU.
 *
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
    size_t payload_len
);

/*
 * Decode a TSCF AVTP PDU.
 *
 * On success, payload points into the original PDU buffer.
 * The caller must keep that buffer valid.
 *
 * Returns 0 on success, or -1 on failure.
 */

int avtp_tscf_decode(
    const uint8_t *pdu,
    size_t pdu_length,
    int use_udp,
    uint64_t stream_id,
    const uint8_t **payload,
    size_t *payload_len,
    uint32_t *seq_num,
    uint64_t *avtp_timestamp
);

#endif
