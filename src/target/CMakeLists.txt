#
# Copyright (c) 2026, Pascalpex
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
# 1. Redistributions of source code must retain the above copyright notice,
#    this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright notice,
#    this list of conditions and the following disclaimer in the documentation
#    and/or other materials provided with the distribution.
# 3. Neither the name of the copyright holder nor the names of its contributors
#    may be used to endorse or promote products derived from this software
#    without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
# LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
# CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
# SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
# INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
# CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
# ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.
#
# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.20.0)

# Default network setup is DHCP (see prj.conf).

# I2C backend:
#   west build -b nucleo_f439zi

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(i2c1722_target)

set_property(TARGET app PROPERTY C_STANDARD 99)
set_property(TARGET app PROPERTY C_STANDARD_REQUIRED ON)
set_property(TARGET app PROPERTY C_EXTENSIONS OFF)
target_compile_options(app PRIVATE
    -Wall -Wextra -Wconversion -Wsign-conversion -Wfatal-errors
)

set(OPEN1722_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../Open1722 CACHE PATH "Open1722 checkout")

target_include_directories(app SYSTEM PRIVATE ${OPEN1722_DIR}/include)
target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)
target_sources(app PRIVATE
    src/main.c
    src/i2c_listener.c
    src/gbb_listener.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../common/i2c1722.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../common/gbb1722.c
)

