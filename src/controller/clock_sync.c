#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netdb.h>
#include <sys/time.h>

#include "avtp_config.h"
#include "clock_sync.h"


static int get_time_ns(uint64_t *timestamp)
{
    struct timespec now;

    if (clock_gettime(CLOCK_REALTIME, &now) < 0) {
        return -errno;
    }

    *timestamp = (uint64_t)now.tv_sec * 1000000000ULL +
                 (uint64_t)now.tv_nsec;

    return 0;
}

int clock_sync_run(const char *host)
{
    char port[6];
    snprintf(port, sizeof(port), "%d", I2C1722_SYNC_PORT);

    struct addrinfo hints = {
        .ai_family = AF_INET,
        .ai_socktype = SOCK_DGRAM
    };
    struct addrinfo *target;

    if (getaddrinfo(host, port, &hints, &target) != 0) {
        fprintf(stderr, "Cannot resolve sync target %s\n", host);
        return -1;
    }

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("Clock sync socket");
        freeaddrinfo(target);
        return -1;
    }

    if (connect(fd, target->ai_addr, target->ai_addrlen) < 0) {
        perror("Clock sync connect");
        close(fd);
        freeaddrinfo(target);
        return -1;
    }

    freeaddrinfo(target);

    struct timeval timeout = {.tv_sec = 2};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    clock_sync_msg_t request = {
        .magic = CLOCK_SYNC_MAGIC,
        .type = CLOCK_SYNC_TYPE_MEASURE
    };

    if (get_time_ns(&request.t1) < 0) {
        perror("Read controller clock");
        close(fd);
        return -1;
    }

    uint8_t tx_buf[CLOCK_SYNC_MSG_SIZE];
    clock_sync_encode(tx_buf, &request);

    if (send(fd, tx_buf, sizeof(tx_buf), 0) < 0) {
        perror("Clock sync send");
        close(fd);
        return -1;
    }

    uint8_t rx_buf[CLOCK_SYNC_MSG_SIZE];
    ssize_t len = recv(fd, rx_buf, sizeof(rx_buf), 0);

    if (len < 0) {
        perror("Clock sync receive");
        close(fd);
        return -1;
    }

    uint64_t t4 = 0;
    if (get_time_ns(&t4) < 0) {
        perror("Read controller clock");
        close(fd);
        return -1;
    }

    clock_sync_msg_t response;

    if (clock_sync_decode(rx_buf, (size_t)len, &response) < 0) {
        fprintf(stderr, "Invalid clock sync response\n");
        close(fd);
        return -1;
    }

    if (response.type != CLOCK_SYNC_TYPE_MEASURE) {
        fprintf(stderr, "Unexpected clock sync response type\n");
        close(fd);
        return -1;
    }

    printf("T1 controller: %llu ns\n", (unsigned long long)request.t1);
    printf("T2 target:     %llu ns\n", (unsigned long long)response.t2);
    printf("T3 target:     %llu ns\n", (unsigned long long)response.t3);
    printf("T4 controller: %llu ns\n", (unsigned long long)t4);

    int64_t offset =
        ((int64_t)response.t2 - (int64_t)request.t1 +
         (int64_t)response.t3 - (int64_t)t4) / 2;

    int64_t delay =
        ((int64_t)t4 - (int64_t)request.t1) -
        ((int64_t)response.t3 - (int64_t)response.t2);

    printf("Clock sync measurement:\n");
    printf("  Target offset: %lld ns\n", (long long)offset);
    printf("  Network delay: %lld ns\n", (long long)delay);

        if (delay < 0) {
        fprintf(stderr, "Invalid negative network delay\n");
        close(fd);
        return -1;
    }

    clock_sync_msg_t set_request = {
        .magic = CLOCK_SYNC_MAGIC,
        .type = CLOCK_SYNC_TYPE_SET
    };

    /* Estimate controller time when the SET packet reaches the target. */
    if (get_time_ns(&set_request.t1) < 0) {
        perror("Read controller clock");
        close(fd);
        return -1;
    }

    set_request.t1 += (uint64_t)(delay / 2);

    clock_sync_encode(tx_buf, &set_request);

    if (send(fd, tx_buf, sizeof(tx_buf), 0) < 0) {
        perror("Clock sync set");
        close(fd);
        return -1;
    }

    printf("Sent clock SET request: %llu ns\n",
           (unsigned long long)set_request.t1);

    close(fd);
    return 0;
}