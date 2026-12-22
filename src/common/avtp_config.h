#ifndef AVTP_CONFIG_H
#define AVTP_CONFIG_H

#include "i2c1722.h"
#include "avtp_format.h"  // Include the header defining AVTPDU_VERSION_1.

// Select AVTP format.
#define I2C1722_AVTP_FORMAT I2C1722_FORMAT_TSCF

// Select AVTP version.
#define I2C1722_AVTP_VERSION AVTPDU_VERSION_1

#define I2C1722_SYNC_PORT 5005

#endif