#include <errno.h>

#include "avtp_codec.h"
#include "avtp_ntscf.h"
#include "avtp_tscf.h"

int avtp_encode(
    avtp_format_t format,
    const uint8_t *acf_data,
    size_t acf_len,
    uint8_t *packet,
    size_t *packet_len)
{
    switch (format) {

    case AVTP_FORMAT_NTSCF:
        return ntscf_encode(
            acf_data, acf_len, packet, packet_len
        );

    case AVTP_FORMAT_TSCF:
        return tscf_encode(
            acf_data, acf_len, packet, packet_len
        );

    default:
        return -EINVAL;
    }
}

int avtp_decode(
    avtp_format_t format,
    const uint8_t *packet,
    size_t packet_len,
    uint8_t *acf_data,
    size_t *acf_len)
{
    switch (format) {

    case AVTP_FORMAT_NTSCF:
        return ntscf_decode(
            packet, packet_len, acf_data, acf_len
        );

    case AVTP_FORMAT_TSCF:
        return tscf_decode(
            packet, packet_len, acf_data, acf_len
        );

    default:
        return -EINVAL;
    }
}