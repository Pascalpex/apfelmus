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

/* Target Controller (board): receives ACF_I2C messages over IEEE 1722 / UDP. */
#include <stdio.h>
#include <string.h>
#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/posix/arpa/inet.h>
#include <zephyr/posix/sys/socket.h>
#include <zephyr/posix/unistd.h>
#include <zephyr/drivers/ptp_clock.h>
#include <zephyr/net/ptp_time.h>
#include "i2c_listener.h"
#include "avtp_config.h"
#include "clock_sync.h"
#include "i2c1722.h"

LOG_MODULE_REGISTER(i2c1722_target, LOG_LEVEL_INF);

static uint64_t tx_timestamp = 0;  // Timestamp for outgoing TSCF frames.
uint64_t rx_timestamp = 0;  // Received AVTP timestamp.

static const struct device *ptp_clock =
    DEVICE_DT_GET(DT_NODELABEL(ptp_clock));

/* I2C bus the requests are executed on (ACF_I2C bus ID 0) */
static const struct device *i2c_bus = DEVICE_DT_GET(DT_ALIAS(i2c1722_bus));

/* static: keeps the buffers off the main stack */
static uint8_t rx_buf[I2C1722_MAX_PDU_SIZE(I2C1722_MAX_MSGS)];
static Avtp_I2C_t msgs[I2C1722_MAX_MSGS];
static uint8_t tx_buf[I2C1722_MAX_PDU_SIZE(I2C1722_MAX_MSGS)];
static Avtp_I2C_t rsp_msgs[I2C1722_MAX_MSGS];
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

static int create_sync_socket(void)
{
    return create_listener_socket_udp(I2C1722_SYNC_PORT);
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

static void test_ptp_clock(void)
{
    struct net_ptp_time now;

    if (!device_is_ready(ptp_clock)) {
        LOG_ERR("PTP clock device is not ready");
        return;
    }

    for (int i = 0; i < 3; i++) {
        int ret = ptp_clock_get(ptp_clock, &now);

        if (ret < 0) {
            LOG_ERR("Failed to read PTP clock: %d", ret);
            return;
        }

        LOG_INF("PTP clock: %llu s, %u ns",
                (unsigned long long)now.second,
                now.nanosecond);

        k_sleep(K_SECONDS(1));
    }
}

static int get_ptp_time_ns(uint64_t *timestamp)
{
    struct net_ptp_time now;

    int ret = ptp_clock_get(ptp_clock, &now);
    if (ret < 0) {
        return ret;
    }

    *timestamp = now.second * 1000000000ULL + now.nanosecond;

    return 0;
}

static int set_ptp_time_ns(uint64_t timestamp)
{
    struct net_ptp_time tm = {
        .second = timestamp / 1000000000ULL,
        .nanosecond = timestamp % 1000000000ULL
    };

    return ptp_clock_set(ptp_clock, &tm);
}

static void handle_sync_request(int fd,
                                const struct sockaddr_in *src,
                                socklen_t src_len,
                                const clock_sync_msg_t *request)
{
    if (request->type == CLOCK_SYNC_TYPE_SET) {
        if (set_ptp_time_ns(request->t1) < 0) {
            LOG_ERR("Failed to set PTP clock");
        } else {
            LOG_INF("PTP clock synchronized");
        }
        return;
    }

    if (request->type != CLOCK_SYNC_TYPE_MEASURE) {
        LOG_WRN("Unknown clock sync message type: %u",
                request->type);
        return;
    }

    clock_sync_msg_t response = {
        .magic = CLOCK_SYNC_MAGIC,
        .type = CLOCK_SYNC_TYPE_MEASURE,
        .t1 = request->t1,
    };

    if (get_ptp_time_ns(&response.t2) < 0 ||
        get_ptp_time_ns(&response.t3) < 0) {
        LOG_ERR("Failed to read PTP clock");
        return;
    }

    uint8_t tx_buf[CLOCK_SYNC_MSG_SIZE];
    clock_sync_encode(tx_buf, &response);

    if (sendto(fd, tx_buf, sizeof(tx_buf), 0,
               (const struct sockaddr *)src, src_len) < 0) {
        LOG_ERR("Failed to send clock sync response: %d", errno);
    }
}


#define SYNC_STACK_SIZE 1024
#define SYNC_PRIORITY 5

K_THREAD_STACK_DEFINE(sync_stack, SYNC_STACK_SIZE);
static struct k_thread sync_thread_data;

static void sync_thread(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg1);
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);

    int fd = create_sync_socket();

    if (fd < 0) {
        LOG_ERR("Failed to create clock sync socket");
        return;
    }

    LOG_INF("Clock sync listening on UDP port %d", I2C1722_SYNC_PORT);

    for (;;) {
        struct sockaddr_in src;
        socklen_t src_len = sizeof(src);
        uint8_t rx_buf[CLOCK_SYNC_MSG_SIZE];
        clock_sync_msg_t request;

        ssize_t len = recvfrom(fd, rx_buf, sizeof(rx_buf), 0,
                               (struct sockaddr *)&src, &src_len);

        if (len < 0) {
            continue;
        }

        if (clock_sync_decode(rx_buf, (size_t)len, &request) < 0) {
            continue;
        }

        handle_sync_request(fd, &src, src_len, &request);
    }
}

static int get_ptp_timestamp(uint64_t *timestamp)
{
    struct net_ptp_time now;

    if (ptp_clock_get(ptp_clock, &now) < 0) {
        return -1;
    }

    *timestamp = now.second * 1000000000ULL +
                 now.nanosecond;

    return 0;
}



int main(void)
{
    test_ptp_clock();
    print_ip_addresses();
    k_thread_create(&sync_thread_data, sync_stack,
                K_THREAD_STACK_SIZEOF(sync_stack),
                sync_thread, NULL, NULL, NULL,
                SYNC_PRIORITY, 0, K_NO_WAIT);

    int fd = create_listener_socket_udp(I2C1722_UDP_PORT);
    if (fd < 0)
    {
        return 0;
    }
    LOG_INF("Listening for ACF_I2C on UDP port %d", I2C1722_UDP_PORT);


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

        uint32_t seq;
        // extracts the ACF-I2C messages from the received UDP packet
        int n = avtp_to_i2c(rx_buf, (size_t)len, 1, I2C1722_AVTP_FORMAT, I2C1722_CONTROLLER_STREAM_ID, msgs, I2C1722_MAX_MSGS, &seq, &rx_timestamp);
                            
        if (n < 0) {
            LOG_ERR("Invalid number of I2C messages: %d", n);
            continue;
        }

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &src.sin_addr, ip, sizeof(ip));
        LOG_INF("Frame seq=%u from %s: %d ACF_I2C message(s)", seq, ip, n);

        /* Run the requests on the I2C bus, one response message per request message */
        size_t rsp_count = i2c_listener_execute(i2c_bus, msgs, rsp_msgs, (size_t)n);

        /* Update the TSCF timestamp using the synchronized PTP clock. */
        if (I2C1722_AVTP_FORMAT == I2C1722_FORMAT_TSCF) {
            if (get_ptp_timestamp(&tx_timestamp) < 0) {
                LOG_ERR("Failed to read PTP clock");
                continue;
            }
        }

        // pack the i2C response messages into an ACF-I2C frame and send it back to the requester
        /* Encode and send only if responses exist */
        if (rsp_count > 0) {
            // LOG_INF("TSCF TX timestamp: %llu ns",(unsigned long long)tx_timestamp);

            uint32_t current_seq = tx_seq++;
            int rsp_len = i2c_to_avtp(tx_buf, sizeof(tx_buf), 1, I2C1722_AVTP_FORMAT, I2C1722_AVTP_VERSION, I2C1722_TARGET_STREAM_ID, current_seq, tx_timestamp, rsp_msgs, (uint8_t)rsp_count);
            if (rsp_len < 0 ||
                sendto(fd, tx_buf, (size_t)rsp_len, 0, (struct sockaddr *)&src, src_len) < 0)
            {
                LOG_ERR("Sending response failed: %d", errno);
                continue;
            }
            // LOG_INF("TSCF TX seq=%u timestamp=%llu ns", current_seq, (unsigned long long)tx_timestamp);

            LOG_INF("Response seq=%u sent to %s: %d ACF_I2C message(s)", tx_seq - 1, ip, (int)rsp_count);
        }
    }
    return 0;
}
