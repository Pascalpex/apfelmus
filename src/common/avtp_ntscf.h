
#ifndef AVTP_NTSCF_H
#define AVTP_NTSCF_H

#include <stdint.h>
#include <stddef.h>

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
