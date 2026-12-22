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

/* Target Controller (board): receives ACF_I2C or ACF_GBB messages over IEEE 1722 / UDP. */
#include <stdio.h>
#include <string.h>
#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/posix/arpa/inet.h>
#include <zephyr/posix/sys/socket.h>
#include <zephyr/posix/unistd.h>
#include "i2c_listener.h"
#include "gbb_listener.h"

#include "i2c1722.h"
#include "gbb1722.h"

LOG_MODULE_REGISTER(i2c1722_target, LOG_LEVEL_INF);


/* I2C bus the requests are executed on (ACF_I2C bus ID 0) */
static const struct device *i2c_bus = DEVICE_DT_GET(DT_ALIAS(i2c1722_bus));

/* Largest UDP payload in one Ethernet frame: 1500 - 20 (IPv4) - 8 (UDP) */
#define RX_BUF_SIZE 1472

/* static: keeps the buffers off the main stack */
static uint8_t rx_buf[RX_BUF_SIZE];
static Avtp_I2C_t msgs[I2C1722_MAX_MSGS];
static uint8_t tx_buf[I2C1722_PDU_SIZE(I2C1722_MAX_MSGS)];
static Avtp_I2C_t rsp_msgs[I2C1722_MAX_MSGS];
static uint8_t gbb_rsp[GBB1722_MSG_SIZE(GBB_LISTENER_MAX_READ)];
static uint32_t tx_seq; /* sequence number of the target's own stream */

/* from create_listener_socket_udp() in Open1722 examples/acf-can/zephyr */
static int create_listener_socket_udp(uint32_t udp_port)
{

    int fd, res;
    struct sockaddr_in sk_addr;

    // create a UDP socket
    fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0)
    {
        perror("Failed to open socket");
        return -1;
    }

    // Initialize the socket
    memset((char *)&sk_addr, 0, sizeof(sk_addr));
    sk_addr.sin_family = AF_INET;
    sk_addr.sin_port = htons(udp_port);
    sk_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    res = bind(fd, (struct sockaddr *)&sk_addr, sizeof(sk_addr));
    if (res < 0)
    {
        perror("Couldn't bind() to port");
        close(fd);
        return -1;
    }

    return fd;
}

void print_ip_addresses(void)
{
    struct net_if *iface = net_if_get_default();
    if (!iface) {
        LOG_INF("No default network interface found.");
        return;
    }

    struct net_if_ipv4 *ipv4 = iface->config.ip.ipv4;
    if (ipv4) {
        for (int i = 0; i < NET_IF_MAX_IPV4_ADDR; i++) {
            if (ipv4->unicast[i].ipv4.is_used) {
                char ip_str[NET_IPV4_ADDR_LEN];
                net_addr_ntop(AF_INET, &ipv4->unicast[i].ipv4.address.in_addr, ip_str, sizeof(ip_str));
                LOG_INF("IPv4 Address: %s", ip_str);
            }
        }
    }
}

/* Executes the ACF_I2C requests in rx_buf and sends the responses back to the requester. */
static void handle_acf(int fd, const struct sockaddr_in *src, socklen_t src_len, size_t len,
                       const char *ip)
{
    uint32_t seq;

    // extracts the ACF-I2C messages from the received UDP packet
    int n = avtp_to_i2c(rx_buf, len, 1, I2C1722_CONTROLLER_STREAM_ID, msgs, I2C1722_MAX_MSGS,
                        &seq);
    if (n < 0)
    {
        LOG_ERR("Invalid number of I2C messages: %d", n);
        return;
    }

    LOG_INF("Frame seq=%u from %s: %d ACF_I2C message(s)", seq, ip, n);

    /* Run the requests on the I2C bus, one response message per request message */
    size_t rsp_count = i2c_listener_execute(i2c_bus, msgs, rsp_msgs, (size_t)n);

    // pack the i2C response messages into an ACF-I2C frame and send it back to the requester
    /* Encode and send only if responses exist */
    if (rsp_count > 0)
    {
        int rsp_len = i2c_to_avtp(tx_buf, sizeof(tx_buf), 1, AVTPDU_VERSION_0,
                                  I2C1722_TARGET_STREAM_ID, tx_seq++, rsp_msgs, (uint8_t)rsp_count);
        if (rsp_len < 0 ||
            sendto(fd, tx_buf, (size_t)rsp_len, 0, (const struct sockaddr *)src, src_len) < 0)
        {
            LOG_ERR("Sending response failed: %d", errno);
            return;
        }
        LOG_INF("Response seq=%u sent to %s: %d ACF_I2C message(s)", tx_seq - 1, ip,
                (int)rsp_count);
    }
}

/* Executes one ACF_GBB request and sends the response back to the requester. */
static void handle_gbb(int fd, const struct sockaddr_in *src, socklen_t src_len,
                       const Avtp_Gbb_t *request, const char *ip)
{
    int rsp_len = gbb_listener_execute(i2c_bus, request, gbb_rsp, sizeof(gbb_rsp));
    if (rsp_len < 0)
    {
        return; /* not a request */
    }

    int len = gbb_to_avtp(tx_buf, sizeof(tx_buf), 1, I2C1722_TARGET_STREAM_ID, tx_seq++, gbb_rsp,
                          (size_t)rsp_len);
    if (len < 0 ||
        sendto(fd, tx_buf, (size_t)len, 0, (const struct sockaddr *)src, src_len) < 0)
    {
        LOG_ERR("Sending GBB response failed: %d", errno);
        return;
    }
    LOG_INF("Response seq=%u sent to %s: ACF_GBB, err=%d", tx_seq - 1, ip,
            Avtp_Gbb_IsErr((const Avtp_Gbb_t *)gbb_rsp));
}

int main(void)
{
    print_ip_addresses();

    int fd = create_listener_socket_udp(I2C1722_UDP_PORT);
    if (fd < 0)
    {
        return 0;
    }
    LOG_INF("Listening for ACF_I2C and ACF_GBB on UDP port %d", I2C1722_UDP_PORT);

    for (;;)
    {
        struct sockaddr_in src;
        socklen_t src_len = sizeof(src);
        ssize_t len = recvfrom(fd, rx_buf, sizeof(rx_buf), 0, (struct sockaddr *)&src, &src_len); //if a message is received it is stored in rx_buf and the length of the message is returned in len
        if (len < 0)
        {
            LOG_ERR("recvfrom() failed: %d", errno);
            continue;
        }

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &src.sin_addr, ip, sizeof(ip));

        /* A frame with one ACF_GBB message goes to the GBB listener, all others to ACF_I2C */
        uint32_t seq;
        const Avtp_Gbb_t *gbb_req;
        if (avtp_to_gbb(rx_buf, (size_t)len, 1, I2C1722_CONTROLLER_STREAM_ID, &gbb_req, &seq) == 0)
        {
            LOG_INF("Frame seq=%u from %s: ACF_GBB message", seq, ip);
            handle_gbb(fd, &src, src_len, gbb_req, ip);
        }
        else
        {
            handle_acf(fd, &src, src_len, (size_t)len, ip);
        }
    }
    return 0;
}
