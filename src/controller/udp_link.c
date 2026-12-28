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
 * udp_link.c - IEEE 1722 over UDP transport for the remote I2C API (i2c1722_link)
 */
#define _POSIX_C_SOURCE 200809L

#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <errno.h>
#include <netdb.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <sys/time.h>
#include <unistd.h>

#include "udp_link.h"

/* Max. wait for an answer; a normal answer takes a few ms */
#define UDP_LINK_TIMEOUT_US (200 * 1000)

/* ctx holds the socket fd */
#define CTX_FD(ctx) ((int)(intptr_t)(ctx))


static int udp_send(void *ctx, const uint8_t *pdu, size_t len)
{
    return send(CTX_FD(ctx), pdu, len, 0) < 0 ? -errno : 0;
}

static int udp_recv(void *ctx, uint8_t *pdu, size_t max_len)
{
    ssize_t n = recv(CTX_FD(ctx), pdu, max_len, 0);
    if (n < 0) {
        return (errno == EAGAIN || errno == EWOULDBLOCK) ? -ETIMEDOUT : -errno;
    }
    return (int)n;
}

static int udp_link_get_timestamp(void *ctx, uint64_t *timestamp)
{
    struct timespec now;
    (void)ctx;

    if (timestamp == NULL) {
        return -EINVAL;
    }

    if (clock_gettime(CLOCK_REALTIME, &now) < 0) {
        return -errno;
    }

    *timestamp = (uint64_t)now.tv_sec * 1000000000ULL +
                 (uint64_t)now.tv_nsec;

    return 0;
}

int udp_link_open(struct i2c1722_link *link, const char *host)
{
    // Target address: IP or hostname
    char port[6];
    snprintf(port, sizeof(port), "%d", I2C1722_UDP_PORT);
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_DGRAM};
    struct addrinfo *target;
    if (getaddrinfo(host, port, &hints, &target) != 0) {
        fprintf(stderr, "Cannot resolve %s\n", host);
        return -1;
    }

    // UDP socket connected to the target
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        freeaddrinfo(target);
        return -1;
    }
    if (connect(fd, target->ai_addr, target->ai_addrlen) < 0) {
        perror("connect");
        close(fd);
        freeaddrinfo(target);
        return -1;
    }
    freeaddrinfo(target);

    struct timeval timeout = {.tv_usec = UDP_LINK_TIMEOUT_US};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    memset(link, 0, sizeof(*link));
    link->send = udp_send;
    link->recv = udp_recv;
    link->get_timestamp = udp_link_get_timestamp;
    link->ctx = (void *)(intptr_t)fd;
    link->use_udp = 1;
    link->format = I2C1722_AVTP_FORMAT;  
    link->avtp_version = I2C1722_AVTP_VERSION; // Use the selected AVTP version.
int udp_link_open(struct i2c1722_link *link, const char *host)
{
    // Target address: IP or hostname
    char port[6];
    snprintf(port, sizeof(port), "%d", I2C1722_UDP_PORT);
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_DGRAM};
    struct addrinfo *target;
    if (getaddrinfo(host, port, &hints, &target) != 0) {
        fprintf(stderr, "Cannot resolve %s\n", host);
        return -1;
    }

    // UDP socket connected to the target
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        freeaddrinfo(target);
        return -1;
    }
    if (connect(fd, target->ai_addr, target->ai_addrlen) < 0) {
        perror("connect");
        close(fd);
        freeaddrinfo(target);
        return -1;
    }
    freeaddrinfo(target);

    struct timeval timeout = {.tv_usec = UDP_LINK_TIMEOUT_US};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    memset(link, 0, sizeof(*link));
    link->send = udp_send;
    link->recv = udp_recv;
    link->get_timestamp = udp_link_get_timestamp;
    link->ctx = (void *)(intptr_t)fd;
    link->use_udp = 1;
    link->format = I2C1722_AVTP_FORMAT;  // Use TSCF framing.
    link->avtp_version = I2C1722_AVTP_VERSION; // Use the selected AVTP version.
    return 0;
}
    return 0;
}

void udp_link_close(struct i2c1722_link *link)
{
    close(CTX_FD(link->ctx));
}
