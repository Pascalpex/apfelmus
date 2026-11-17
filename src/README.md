# Quickstart

The laptop (`controller/`) accesses I2C devices on the Nucleo board (`target/`) via ACF_I2C
messages (IEEE 1722-2025, 9.4.16) in NTSCF frames over UDP (port 17220).
The board runs the requests on its I2C bus and sends the responses back.

| Folder | Content |
|---|---|
| `common/` | Packing/unpacking ACF_I2C messages into IEEE 1722 frames (`i2c1722.c`) and the `i2c_code` / `exception_code` values (`avtp_i2c_codes.h`), shared by both sides |
| `controller/` | Linux command line tool (laptop) |
| `target/` | Zephyr app for the Nucleo-F429ZI/F439ZI (board) |
| `../test/` | Host unit tests (cmocka/CTest) |

All commands below are run from the repository root.

## Requirements
- Zephyr workspace and SDK (`west`), see the [Zephyr Getting Started Guide](https://docs.zephyrproject.org/latest/develop/getting_started/index.html)
- Open1722 submodule checked out: `git submodule update --init`
- Board connected via USB (ST-LINK) and Ethernet
- I2C devices on `i2c1`: **SCL = PB8 (D15)**, **SDA = PB9 (D14)**
  - MB85RC256V FRAM at `0x50`
  - BH1750 light sensor at `0x23` (ADDR pin to GND)

## 1. Board
```bash
west build -b nucleo_f429zi -d build/target src/target
west flash -d build/target
picocom -b 115200 /dev/ttyACM0
```
Alternatively copy `build/target/zephyr/zephyr.bin` to the `NODE_F429ZI` USB drive.

Network: DHCP by default, the board is reachable as `apfelmus.local`.
For a static IP set `CONFIG_NET_DHCPV4=n` and uncomment the two `CONFIG_NET_CONFIG_MY_IPV4_*`
lines in `target/prj.conf`.

## 2. Laptop
```bash
cd src/controller
make
./controller apfelmus.local [fram-write|fram-read|bh1750]   # or the board's IP address
```

| Demo | What it does |
|---|---|
| `fram-write` (default) | Writes `0x42` to FRAM address `0x0010` |
| `fram-read` | Reads two bytes from FRAM address `0x0010` |
| `bh1750` | Starts a one-time high-resolution measurement and reads the two result bytes |

The controller prints every ACF_I2C response it receives (`i2c_code`, `transaction_num`, `exception_code`, `i2c_data`).

## 3. Tests
Host unit tests, structured like the Open1722 unit tests:
```bash
sudo apt install libcmocka-dev
cmake -S test -B test/build
cmake --build test/build --target unittests
ctest --test-dir test/build --output-on-failure
```

`target/src/i2c_test_listener.c` contains manual on-target tests for the listener (real FRAM and
BH1750 needed). They are currently not part of the build.
