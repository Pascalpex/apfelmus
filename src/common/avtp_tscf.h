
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
#pragma once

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
