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
 * oled.h - 128x64 OLED (SSD1306 / SH1106, e.g. GME12864) over the remote I2C API
 *
 * The display has 8 pages (rows of 8 pixels). Text uses a 5x7 font
 * (A-Z, 0-9, space ! . - :), 6 px per character, lowercase shown as uppercase.
 */
#pragma once

#include "i2c1722.h"

#define OLED_BUS  0    /* I2C bus on the target */
#define OLED_ADDR 0x3C /* I2C address (some modules: 0x3D) */

#define OLED_WIDTH     128
#define OLED_PAGES     8
#define OLED_MAX_CHARS (OLED_WIDTH / 6) /* characters per line */

/**
 * Initializes the display and clears it.
 * @return 0, or -1 on error.
 */
int oled_init(struct i2c1722_link *link);

/**
 * Clears the whole display.
 * @return 0, or -1 on error.
 */
int oled_clear(struct i2c1722_link *link);

/**
 * Prints text on page (0..7) starting at column col (0..127).
 * Text beyond the right edge is cut off.
 * @return 0, or -1 on error.
 */
int oled_print(struct i2c1722_link *link, uint8_t page, uint8_t col, const char *text);

/**
 * Prints text horizontally centered on page (0..7), max. OLED_MAX_CHARS characters.
 * @return 0, or -1 on error.
 */
int oled_print_centered(struct i2c1722_link *link, uint8_t page, const char *text);
