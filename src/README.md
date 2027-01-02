# Quickstart

The laptop (`controller/`) accesses I2C devices on the Nucleo board (`target/`) via ACF_I2C
messages (IEEE 1722-2025, 9.4.16) in the configured NTSCF or TSCF format over UDP (port 17220).
The application uses full-format ACF_I2C messages; ACF_I2C_BRIEF is not used by the demo.
The PC creates remote I2C requests directly, and the target executes them on its local I2C bus.
This is an integrated network-controlled setup, not a transparent bridge between two physical
I2C buses, so it does not use clock stretching. Device-specific drivers remain on the PC.

| Folder | Content |
|---|---|
| `common/` | Packing/unpacking ACF_I2C messages into IEEE 1722 frames and the remote I2C API `i2c1722_write/read/write_read` (`i2c1722.c/.h`), `i2c_code` / `exception_code` values (`avtp_i2c_codes.h`) |
| `controller/` | Linux command line tool: UDP transport (`udp_link.c`) and the device drivers |
| `target/` | Zephyr app for the Nucleo-F439ZI, device independent ACF_I2C listener |
| `../test/` | Host unit tests (cmocka/CTest) |

All commands below are run from the repository root.

## AVTP format and version

The shared compile-time AVTP settings are in `src/common/avtp_config.h`:

```c
#define I2C1722_AVTP_FORMAT AVTP_FORMAT_TSCF
#define I2C1722_AVTP_VERSION AVTPDU_VERSION_1
#define I2C1722_ACF_FORMAT I2C1722_ACF_FORMAT_FULL
```

Set `I2C1722_AVTP_FORMAT` to one of:

| Value | Format | Timestamp in AVTP header |
|---|---|---|
| `AVTP_FORMAT_NTSCF` | Non-Time-Synchronous Control Format | No TSCF timestamp |
| `AVTP_FORMAT_TSCF` | Time-Synchronous Control Format | Yes |

Set `I2C1722_AVTP_VERSION` to `AVTPDU_VERSION_0` or `AVTPDU_VERSION_1`.
Both format implementations support versions 0 and 1; the selected version controls
the format-specific header layout and fields.

Set `I2C1722_ACF_FORMAT` independently to one of:

| Value | ACF message layout | Per-message size |
|---|---|---:|
| `I2C1722_ACF_FORMAT_FULL` | Full ACF-I2C, including the message timestamp field | 16 bytes |
| `I2C1722_ACF_FORMAT_BRIEF` | ACF-I2C_BRIEF, without a message timestamp field | 8 bytes |

This setting selects the inner ACF-I2C message layout; it is separate from the
outer NTSCF/TSCF transport selection. TSCF's AVTP timestamp is still available
when using either ACF message layout.

The default settings shown above select TSCF version 1 with Full ACF-I2C.
The controller and target share this header, so rebuild both after changing a
setting. They must use the same AVTP transport, version and ACF-I2C layout to
decode each other's packets. These are compile-time selections; the peers do
not negotiate formats at runtime.

## Requirements

- Zephyr workspace and SDK (`west`), see the [Zephyr Getting Started Guide](https://docs.zephyrproject.org/latest/develop/getting_started/index.html)
- Open1722 submodule checked out: `git submodule update --init`
- Board connected via USB (ST-LINK) and Ethernet
- I2C devices on `i2c1`: **SCL = PB8 (D15)**, **SDA = PB9 (D14)**

| Device | Address |
|---|---|
| MB85RC256V FRAM | `0x50` |
| BH1750 light sensor | `0x23` (ADDR pin to GND) |
| MPU-6050 accelerometer/gyroscope | `0x68` (AD0 pin to GND) |
| SSD1306 OLED 128x64 | `0x3C` (some modules: `0x3D`) |
| 16x2 LCD (HD44780 + PCF8574) | `0x27` |
| BMP180 pressure/temperature sensor | `0x77` (fixed) |
| BMP280 / BME280 pressure/temperature(/humidity) sensor, e.g. GY-BME280 | `0x76` (SDO to GND), `0x77` with SDO high |

For the target firmware, the following Zephyr environment is required:

- Zephyr revision: `v4.4.0-17827-g294c03cd64e`
- Zephyr SDK: `1.0.1`

**Local Zephyr modifications**

PTP clock support on the STM32F4 requires two local modifications to the Zephyr Ethernet driver:

- `drivers/ethernet/Kconfig.stm32_hal`
- `drivers/ethernet/eth_stm32_hal_ptp.c`

These modifications are maintained in the project repository as `zephyr-stm32f4-ptp.patch`.

After checking out the specified Zephyr revision, apply the patch from the Zephyr repository root:

```bash
git apply --check /path/to/apfelmus/zephyr-stm32f4-ptp.patch
git apply /path/to/apfelmus/zephyr-stm32f4-ptp.patch
```

## 1. Board
```bash
west build -b nucleo_f439zi -d build/target src/target
west flash -d build/target
picocom -b 115200 /dev/ttyACM0
```
Alternatively copy `build/target/zephyr/zephyr.bin` to the `NODE_F439ZI` USB drive.

Network: DHCP by default, the board is reachable as `apfelmus.local`.
For a static IP set `CONFIG_NET_DHCPV4=n` and uncomment the two `CONFIG_NET_CONFIG_MY_IPV4_*`
lines in `target/prj.conf`.

**PTP clock configuration**

The target uses the STM32 Ethernet hardware PTP clock as its time base. The following Zephyr configuration options must be enabled:

```ini
CONFIG_PTP_CLOCK=y
CONFIG_PTP_CLOCK_STM32_HAL=y
```

The local Zephyr patch described above is required for PTP clock support on the STM32F4.

After flashing and starting the target firmware, the board listens for ACF-I²C traffic on the configured UDP port.

## 2. Laptop
```bash
cd src/controller
make
./controller apfelmus.local <command>   # or the board's IP address
```

| Command | What it does |
|---|---|
| `fram_write [text]` | Writes the text (default `HELLO`) to FRAM address `0x0010`, in transactions of up to 32 data bytes |
| `fram_read [len]` | Reads `len` bytes (1..256, default 5) from FRAM address `0x0010`, prints hex and text |
| `bh1750` | One-time measurement every 5 s, prints raw value and lux, until Ctrl-C |
| `mpu6050` | Every 5 s acceleration [g], rotation rate [°/s] and temperature [°C], until Ctrl-C |
| `bmp180` | Every 5 s temperature [°C] and pressure [hPa], until Ctrl-C |
| `bmp280` | Every 5 s temperature [°C] and pressure [hPa], plus humidity [%RH] on a BME280, until Ctrl-C |
| `oled` | Shows each typed line centered on the OLED (upper case letters, digits and `! . - :`, max. 21 characters), `q!` to quit |
| `display` | Shows each typed line on the LCD (16 characters visible), `q!` to quit |

The controller waits at most 200 ms for an answer (`udp_link.c`).

### Remote I2C API
New devices only need code on the controller side. The API in `common/i2c1722.h` works like
the Zephyr I2C API, but the transaction runs on the target:
```c
struct i2c1722_link link;
udp_link_open(&link, "apfelmus.local");
i2c1722_write(&link, 0, addr, buf, len);                     /* bus ID 0 */
i2c1722_write_read(&link, 0, addr, &reg, 1, rbuf, rlen);
udp_link_close(&link);
```
Each call sends one frame (max. 64 ACF_I2C messages) and blocks until the answer arrives.

### Target behavior
The listener does not know the devices. Write bytes are buffered and sent on the bus at STOP
or at the first read of a transaction, because Zephyr runs a whole I2C transaction in one call.
The board logs every received frame and every response on the serial console.

The controller sets TRR on every request, asking for a response to each message. The target
also checks that messages within an active transaction use the same transaction number; a
mismatch returns TR1 with exception `0xB` and aborts that transaction. Errors requested by TRR
are answered with TR1 and an exception code and abort the transaction: NACK (no
exception), bus timeout (0x8), bus busy (0x9), wrong bus ID (0xA, the target only has bus 0),
request without START (0xC), request that does not fit the current phase (0xD), and the project
specific codes `I2C1722_EXC_UNSUPPORTED` (0x4: CR2, CR8, reserved codes) and
`I2C1722_EXC_NO_BUFFER` (0x5: more than 256 write or 64 read bytes per transaction).
The controller currently reports every TR1 as `FAILED` and does not evaluate the exception code.

## 3. Tests
Host unit tests, structured like the Open1722 unit tests:
```bash
sudo apt install libcmocka-dev
cmake -S test -B test/build
cmake --build test/build --target unittests
ctest --test-dir test/build --output-on-failure
```
