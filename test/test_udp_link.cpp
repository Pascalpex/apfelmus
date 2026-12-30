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
 * Loopback tests for the controller's UDP transport. A local UDP peer verifies
 * packet delivery, the receive callback and the configured timeout behavior.
 */
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

extern "C" {
#include "udp_link.h"
}

namespace {

constexpr const char *kReply = "ack";
constexpr std::chrono::seconds kWaitLimit(2);

class LocalUdpServer {
public:
    explicit LocalUdpServer(bool reply)
        : reply_(reply)
    {
        worker_ = std::thread(&LocalUdpServer::run, this);
    }

    ~LocalUdpServer()
    {
        release();
        join();
    }

    bool wait_until_ready()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return condition_.wait_for(lock, kWaitLimit, [this] { return ready_; }) &&
               error_ == 0;
    }

    bool wait_for_request()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return condition_.wait_for(lock, kWaitLimit, [this] {
            return request_received_ || error_ != 0;
        }) && request_received_;
    }

    void release()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        condition_.notify_all();
    }

    void join()
    {
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    int error() const
    {
        return error_;
    }

    std::vector<uint8_t> received_request() const
    {
        return received_request_;
    }

private:
    void set_ready(int error)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            error_ = error;
            ready_ = true;
        }
        condition_.notify_all();
    }

    void run()
    {
        const int server_fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (server_fd < 0) {
            set_ready(errno);
            return;
        }

        int reuse_address = 1;
        setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse_address, sizeof(reuse_address));
        timeval receive_timeout{};
        receive_timeout.tv_sec = static_cast<time_t>(kWaitLimit.count());
        setsockopt(server_fd, SOL_SOCKET, SO_RCVTIMEO,
                   &receive_timeout, sizeof(receive_timeout));

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(I2C1722_UDP_PORT);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(server_fd, reinterpret_cast<sockaddr *>(&address),
                 sizeof(address)) < 0) {
            const int error = errno;
            close(server_fd);
            set_ready(error);
            return;
        }
        set_ready(0);

        uint8_t request[64];
        sockaddr_in client_address{};
        socklen_t client_length = sizeof(client_address);
        const ssize_t length = recvfrom(server_fd, request, sizeof(request), 0,
                                        reinterpret_cast<sockaddr *>(&client_address),
                                        &client_length);
        if (length < 0) {
            const int error = errno;
            close(server_fd);
            set_ready(error);
            return;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            received_request_.assign(request, request + length);
            request_received_ = true;
        }
        condition_.notify_all();

        if (reply_) {
            sendto(server_fd, kReply, std::strlen(kReply), 0,
                   reinterpret_cast<sockaddr *>(&client_address), client_length);
        } else {
            std::unique_lock<std::mutex> lock(mutex_);
            condition_.wait(lock, [this] { return stop_; });
        }
        close(server_fd);
    }

    bool reply_;
    mutable std::mutex mutex_;
    std::condition_variable condition_;
    bool ready_ = false;
    bool request_received_ = false;
    bool stop_ = false;
    int error_ = 0;
    std::vector<uint8_t> received_request_;
    std::thread worker_;
};

bool test_udp_round_trip()
{
    LocalUdpServer server(true);
    if (!server.wait_until_ready()) {
        std::cerr << "UDP loopback server could not bind port "
                  << I2C1722_UDP_PORT << ": " << std::strerror(server.error()) << '\n';
        return false;
    }

    i2c1722_link link{};
    if (udp_link_open(&link, "127.0.0.1") != 0) {
        std::cerr << "udp_link_open failed for loopback target\n";
        return false;
    }

    const uint8_t request[] = {0x10, 0x20, 0x30, 0x40};
    uint8_t response[16]{};
    const int send_result = link.send(link.ctx, request, sizeof(request));
    const int receive_result = send_result == 0
        ? link.recv(link.ctx, response, sizeof(response))
        : send_result;
    udp_link_close(&link);
    server.join();

    const std::vector<uint8_t> received = server.received_request();
    const bool passed = send_result == 0 &&
        receive_result == static_cast<int>(std::strlen(kReply)) &&
        std::memcmp(response, kReply, std::strlen(kReply)) == 0 &&
        received.size() == sizeof(request) &&
        std::memcmp(received.data(), request, sizeof(request)) == 0;
    if (!passed) {
        std::cerr << "UDP loopback request/response did not match\n";
        return false;
    }

    std::cout << "PASS: UDP loopback sends a request and receives its response\n";
    return true;
}

bool test_udp_receive_timeout()
{
    LocalUdpServer server(false);
    if (!server.wait_until_ready()) {
        std::cerr << "UDP loopback server could not bind port "
                  << I2C1722_UDP_PORT << ": " << std::strerror(server.error()) << '\n';
        return false;
    }

    i2c1722_link link{};
    if (udp_link_open(&link, "127.0.0.1") != 0) {
        std::cerr << "udp_link_open failed for loopback target\n";
        return false;
    }

    const uint8_t request[] = {0x55};
    const int send_result = link.send(link.ctx, request, sizeof(request));
    const bool request_received = send_result == 0 && server.wait_for_request();
    uint8_t response[8]{};
    const int receive_result = request_received
        ? link.recv(link.ctx, response, sizeof(response))
        : -1;
    udp_link_close(&link);
    server.release();
    server.join();

    if (!request_received || receive_result != -ETIMEDOUT) {
        std::cerr << "UDP receive timeout was not reported as -ETIMEDOUT\n";
        return false;
    }

    std::cout << "PASS: UDP receive reports -ETIMEDOUT when the peer is silent\n";
    return true;
}

} // namespace

int main()
{
    return test_udp_round_trip() && test_udp_receive_timeout() ? 0 : 1;
}
