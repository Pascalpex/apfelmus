#
# Copyright (c) 2024, COVESA
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
#    # Redistributions of source code must retain the above copyright notice,
#      this list of conditions and the following disclaimer.
#    # Redistributions in binary form must reproduce the above copyright
#      notice, this list of conditions and the following disclaimer in the
#      documentation and/or other materials provided with the distribution.
#    # Neither the name of COVESA nor the names of its contributors may be
#      used to endorse or promote products derived from this software without
#      specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
# CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
# OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
# SPDX-License-Identifier: BSD-3-Clause
#

cmake_minimum_required(VERSION 3.20)

project(apfelmus-tests LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED TRUE)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)

set(CMAKE_EXPORT_COMPILE_COMMANDS "ON")

add_compile_options(-Wall -Wextra -Wconversion -Wsign-conversion -Wfatal-errors)

enable_testing()
add_custom_target(unittests)

include(CTest)
find_package(cmocka 1.1.0 QUIET)

if (NOT cmocka_FOUND)
  message(STATUS "cmocka not found, tests will not be built")
  return()
endif()

# Function to create dual tests (C and C++ compilation) for the same source file
function(add_dual_test TEST_NAME SOURCE_FILE)
    # Parse additional arguments for extra libraries
    set(EXTRA_LIBS ${ARGN})
    set(BASE_LIBS cmocka ${EXTRA_LIBS})

    # Alignment guard: flag pointer casts that increase the required alignment
    # (e.g. uint8_t* to uint32_t*), which fault on strict-alignment targets.
    # On GCC, -Werror=cast-align must precede -Wcast-align=strict or the level
    # assignment downgrades the error back to a warning. Clang's -Wcast-align
    # already warns on every target.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(CAST_ALIGN_FLAGS -Werror=cast-align -Wcast-align=strict)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set(CAST_ALIGN_FLAGS -Werror=cast-align -Wcast-align)
    else()
        set(CAST_ALIGN_FLAGS)
    endif()

    # C version
    add_executable(${TEST_NAME} ${SOURCE_FILE})
    target_link_libraries(${TEST_NAME} ${BASE_LIBS})
    target_include_directories(${TEST_NAME} SYSTEM PUBLIC ../Open1722/include)
    target_include_directories(${TEST_NAME} PUBLIC ../src/common)
    target_compile_options(${TEST_NAME} PRIVATE -coverage ${CAST_ALIGN_FLAGS})
    target_link_options(${TEST_NAME} PRIVATE -coverage)
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})

    # C++ version (compile same source file as C++)
    set_source_files_properties(${SOURCE_FILE} PROPERTIES LANGUAGE CXX)
    add_executable(${TEST_NAME}-cpp ${SOURCE_FILE})
    target_link_libraries(${TEST_NAME}-cpp ${BASE_LIBS})
    target_include_directories(${TEST_NAME}-cpp SYSTEM PUBLIC ../Open1722/include)
    target_include_directories(${TEST_NAME}-cpp PUBLIC ../src/common)
    target_compile_options(${TEST_NAME}-cpp PRIVATE -coverage ${CAST_ALIGN_FLAGS})
    target_link_options(${TEST_NAME}-cpp PRIVATE -coverage)
    add_test(NAME ${TEST_NAME}-cpp COMMAND ${TEST_NAME}-cpp)

    # Automatically add both targets to unittests dependencies
    add_dependencies(unittests ${TEST_NAME} ${TEST_NAME}-cpp)
endfunction()


# ============================================================
# Shared I2C1722 codec
# ============================================================

add_library(i2c1722 STATIC
    ../src/common/i2c1722.c
    ../src/common/avtp_ntscf.c
    ../src/common/avtp_tscf.c
)

target_include_directories(i2c1722 PUBLIC
    ../Open1722/include
    ../src/common
)

add_dual_test(
    test_i2c1722
    test_i2c1722.c
    i2c1722
)


# ============================================================
# I2C protocol code tests
# ============================================================

add_dual_test(
    test_i2c_codes
    test_i2c_codes.c
)


# ============================================================
# Target-side I2C listener tests
# ============================================================

add_executable(test_i2c_listener
    test_i2c_listener.c
    ../src/target/src/i2c_listener.c
)
target_include_directories(test_i2c_listener BEFORE PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/fakes
)
target_include_directories(test_i2c_listener PRIVATE
    ../src/common
    ../src/target/src
)
target_include_directories(test_i2c_listener SYSTEM PRIVATE ../Open1722/include)
target_link_libraries(test_i2c_listener PRIVATE cmocka)
target_compile_options(test_i2c_listener PRIVATE -coverage)
target_link_options(test_i2c_listener PRIVATE -coverage)
add_test(NAME test_i2c_listener COMMAND test_i2c_listener)
add_dependencies(unittests test_i2c_listener)

# Test controller peripheral drivers with a mocked remote-I2C API.
add_executable(test_controller_drivers
    test_controller_drivers.c
    ../src/controller/bh1750.c
    ../src/controller/fram.c
    ../src/controller/mpu6050.c
    ../src/controller/oled.c
    ../src/controller/display.c
)
target_include_directories(test_controller_drivers PRIVATE
    ../src/common
    ../src/controller
)
target_include_directories(test_controller_drivers SYSTEM PRIVATE ../Open1722/include)
target_link_libraries(test_controller_drivers PRIVATE cmocka)
target_compile_options(test_controller_drivers PRIVATE -coverage)
target_link_options(test_controller_drivers PRIVATE -coverage)
add_test(NAME test_controller_drivers COMMAND test_controller_drivers)
add_dependencies(unittests test_controller_drivers)


# ============================================================
# Generic AVTP NTSCF codec tests
# ============================================================

add_executable(test_avtp_ntscf
    test_avtp_ntscf.c
    ../src/common/avtp_ntscf.c
)

target_include_directories(test_avtp_ntscf PRIVATE
    ../Open1722/include
    ../src/common
)

target_link_libraries(test_avtp_ntscf PRIVATE
    cmocka
)

target_compile_options(test_avtp_ntscf PRIVATE
    -coverage
)

target_link_options(test_avtp_ntscf PRIVATE
    -coverage
)

add_test(
    NAME test_avtp_ntscf
    COMMAND test_avtp_ntscf
)

add_dependencies(unittests test_avtp_ntscf)

# ============================================================
# Generic AVTP TSCF codec tests
# ============================================================

add_executable(test_avtp_tscf
    test_avtp_tscf.c
    ../src/common/avtp_tscf.c
)

target_include_directories(test_avtp_tscf PRIVATE
    ../Open1722/include
    ../src/common
)

target_link_libraries(test_avtp_tscf PRIVATE
    cmocka
)

target_compile_options(test_avtp_tscf PRIVATE
    -coverage
)

target_link_options(test_avtp_tscf PRIVATE
    -coverage
)

add_test(
    NAME test_avtp_tscf
    COMMAND test_avtp_tscf
)

add_dependencies(unittests test_avtp_tscf)

# ============================================================
# Optional UDP link tests (currently disabled)
# ============================================================

# find_package(Threads REQUIRED)
# add_executable(test_udp_link
#     test_udp_link.cpp
#     ../src/controller/udp_link.c
# )
# target_include_directories(test_udp_link PRIVATE
#     ../Open1722/include
#     ../src/common
#     ../src/controller
# )
# target_link_libraries(test_udp_link PRIVATE Threads::Threads)
# add_test(NAME test_udp_link COMMAND test_udp_link)
# set_tests_properties(test_udp_link PROPERTIES
#     DISABLED TRUE
#     RUN_SERIAL TRUE
#     TIMEOUT 10
# )
# add_dependencies(unittests test_udp_link)
