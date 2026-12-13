#ifndef AVTP_CODEC_H
#define AVTP_CODEC_H

#include <stddef.h>
#include <stdint.h>

#include "avtp_format.h"

int avtp_encode(
    avtp_format_t format,
    const uint8_t *acf_data,
    size_t acf_len,
    uint8_t *packet,
    size_t *packet_len
);

int avtp_decode(
    avtp_format_t format,
    const uint8_t *packet,
    size_t packet_len,
    uint8_t *acf_data,
    size_t *acf_len
);

#endif