#define _POSIX_C_SOURCE 200809L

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

#define SYNC_INTERVAL_SECONDS 10

/*
 * Read the controller's clock in nanoseconds.
 */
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

/*
 * Open a connected UDP socket to the target clock sync port.
 */
static int open_sync_socket(const char *host)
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

    struct timeval timeout = {
        .tv_sec = 2,
        .tv_usec = 0
    };

    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) < 0) {
        perror("Clock sync receive timeout");
        close(fd);
        return -1;
    }

    return fd;
}

/*
 * Perform one four-timestamp clock measurement.
 *
 * T1: Controller sends request
 * T2: Target receives request
 * T3: Target sends response
 * T4: Controller receives response
 *
 * Positive offset means target clock is ahead.
 */
static int measure_clock(int fd, int64_t *offset, int64_t *delay)
{
    clock_sync_msg_t request = {
        .magic = CLOCK_SYNC_MAGIC,
        .type = CLOCK_SYNC_TYPE_MEASURE
    };

    if (get_time_ns(&request.t1) < 0) {
        perror("Read controller clock");
        return -1;
    }

    uint8_t tx_buf[CLOCK_SYNC_MSG_SIZE];
    uint8_t rx_buf[CLOCK_SYNC_MSG_SIZE];

    clock_sync_encode(tx_buf, &request);

    if (send(fd, tx_buf, sizeof(tx_buf), 0) < 0) {
        perror("Clock sync send");
        return -1;
    }

    ssize_t len = recv(fd, rx_buf, sizeof(rx_buf), 0);

    if (len < 0) {
        perror("Clock sync receive");
        return -1;
    }

    uint64_t t4 = 0;

    if (get_time_ns(&t4) < 0) {
        perror("Read controller clock");
        return -1;
    }

    clock_sync_msg_t response;

    if (clock_sync_decode(rx_buf, (size_t)len, &response) < 0) {
        fprintf(stderr, "Invalid clock sync response\n");
        return -1;
    }

    if (response.type != CLOCK_SYNC_TYPE_MEASURE ||
        response.t1 != request.t1) {
        fprintf(stderr, "Invalid or mismatched clock sync response\n");
        return -1;
    }

    *offset =
        ((int64_t)response.t2 - (int64_t)request.t1 +
         (int64_t)response.t3 - (int64_t)t4) / 2;

    *delay =
        ((int64_t)t4 - (int64_t)request.t1) -
        ((int64_t)response.t3 - (int64_t)response.t2);

    if (*delay < 0) {
        fprintf(stderr, "Invalid negative network delay\n");
        return -1;
    }

    return 0;
}

/*
 * Send a SET request to adjust the target clock.
 *
 * Half the measured network delay is added to compensate
 * for the estimated one-way transmission time.
 */
static int set_target_clock(int fd, int64_t delay)
{
    clock_sync_msg_t request = {
        .magic = CLOCK_SYNC_MAGIC,
        .type = CLOCK_SYNC_TYPE_SET
    };

    if (get_time_ns(&request.t1) < 0) {
        perror("Read controller clock");
        return -1;
    }

    request.t1 += (uint64_t)(delay / 2);

    uint8_t tx_buf[CLOCK_SYNC_MSG_SIZE];

    clock_sync_encode(tx_buf, &request);

    if (send(fd, tx_buf, sizeof(tx_buf), 0) < 0) {
        perror("Clock sync SET");
        return -1;
    }

    return 0;
}

/*
 * Perform one synchronization cycle:
 * measure the clock offset and set the target clock.
 */
static int synchronize_once(int fd, unsigned int cycle)
{
    int64_t offset;
    int64_t delay;

    printf("\n==================================\n");
    printf("Synchronization cycle %u\n", cycle);
    printf("==================================\n");

    if (measure_clock(fd, &offset, &delay) < 0) {
        return -1;
    }

    printf("  Target offset: %lld ns\n", (long long)offset);
    printf("  Network delay: %lld ns\n", (long long)delay);

    if (set_target_clock(fd, delay) < 0) {
        return -1;
    }

    printf("  Target clock synchronized.\n");

    return 0;
}

/*
 * Continuous clock synchronization.
 *
 * Runs until interrupted with Ctrl+C.
 */
int clock_sync_run(const char *host)
{
    int fd = open_sync_socket(host);

    if (fd < 0) {
        return -1;
    }

    printf("Continuous clock synchronization with %s\n", host);
    printf("Synchronization interval: %d seconds\n",
           SYNC_INTERVAL_SECONDS);
    printf("Press Ctrl+C to stop.\n");

    unsigned int cycle = 1;

    while (1) {
        if (synchronize_once(fd, cycle) < 0) {
            fprintf(stderr, "Synchronization cycle %u failed.\n",
                    cycle);
        }

        cycle++;

        printf("\nNext synchronization in %d seconds...\n",
               SYNC_INTERVAL_SECONDS);
        fflush(stdout);

        sleep(SYNC_INTERVAL_SECONDS);
    }

    close(fd);
    return 0;
}
