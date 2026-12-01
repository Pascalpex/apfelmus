/*
 * Minimal stand-in for <zephyr/device.h>, so target code can be built and tested on the host.
 */
#pragma once

struct device {
    const char *name;
};
