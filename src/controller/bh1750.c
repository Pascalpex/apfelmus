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
 * bh1750.c - BH1750 ambient light sensor over the remote I2C API
 */
#define _DEFAULT_SOURCE

#include <unistd.h>

#include "bh1750.h"

#define BH1750_ONETIME_HR 0x20 /* one-time measurement, 1 lx resolution */
#define BH1750_WAIT_US    (200 * 1000) /* conversion time max. 180 ms */

int bh1750_read_raw(struct i2c1722_link *link, uint16_t *raw)
{
    const uint8_t cmd = BH1750_ONETIME_HR;
    uint8_t data[2];

    if (i2c1722_write(link, BH1750_BUS, BH1750_ADDR, &cmd, 1) != 0) {
        return -1;
    }
    usleep(BH1750_WAIT_US);

    if (i2c1722_read(link, BH1750_BUS, BH1750_ADDR, data, sizeof(data)) != 0) {
        return -1;
    }
    *raw = (uint16_t)((data[0] << 8) | data[1]);
    return 0;
}
