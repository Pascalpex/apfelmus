
#ifndef CLOCK_SYNC_H
#define CLOCK_SYNC_H

#include <stdint.h>
#include <stddef.h>

#define CLOCK_SYNC_MAGIC 0x50545031U
#define CLOCK_SYNC_TYPE_MEASURE 1
#define CLOCK_SYNC_TYPE_SET     2
#define CLOCK_SYNC_MSG_SIZE 32

typedef struct {
    uint32_t magic;
    uint32_t type;
    uint64_t t1;
    uint64_t t2;
    uint64_t t3;
} clock_sync_msg_t;

static inline void clock_sync_encode(
    uint8_t *buf, const clock_sync_msg_t *msg)
{
    uint32_t header[2] = {msg->magic, msg->type};
    uint64_t values[3] = {msg->t1, msg->t2, msg->t3};

    /* Encode magic and message type. */
    for (int i = 0; i < 2; i++) {
        buf[i * 4]     = (uint8_t)(header[i] >> 24);
        buf[i * 4 + 1] = (uint8_t)(header[i] >> 16);
        buf[i * 4 + 2] = (uint8_t)(header[i] >> 8);
        buf[i * 4 + 3] = (uint8_t)header[i];
    }

    /* Encode timestamps. */
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 8; j++) {
            buf[8 + i * 8 + j] =
                (uint8_t)(values[i] >> (56 - j * 8));
        }
    }
}

static inline int clock_sync_decode(
    const uint8_t *buf, size_t len, clock_sync_msg_t *msg)
{
    if (len != CLOCK_SYNC_MSG_SIZE) {
        return -1;
    }

    /* Decode magic and message type. */
    msg->magic = ((uint32_t)buf[0] << 24) |
                 ((uint32_t)buf[1] << 16) |
                 ((uint32_t)buf[2] << 8) |
                 buf[3];

    msg->type = ((uint32_t)buf[4] << 24) |
                ((uint32_t)buf[5] << 16) |
                ((uint32_t)buf[6] << 8) |
                buf[7];

    if (msg->magic != CLOCK_SYNC_MAGIC) {
        return -1;
    }

    /* Decode timestamps. */
    uint64_t *values[3] = {&msg->t1, &msg->t2, &msg->t3};

    for (int i = 0; i < 3; i++) {
        *values[i] = 0;

        for (int j = 0; j < 8; j++) {
            *values[i] = (*values[i] << 8) |
                         buf[8 + i * 8 + j];
        }
    }

    return 0;
}

int clock_sync_run(const char *host);
#endif
