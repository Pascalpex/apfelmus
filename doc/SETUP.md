# Setup

The board firmware is built with Zephyr (Windows or Linux). The controller is a Linux program; on Windows it runs in WSL.

## Common

1. Install the Zephyr workspace and SDK: [Zephyr Getting Started](https://docs.zephyrproject.org/latest/develop/getting_started/index.html).
2. Install [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html). `west flash` uses it for this board.
3. Check out the Open1722 submodule:
   ```bash
   git submodule update --init
   ```
4. Configure the board network in `src/target/prj.conf`, choose one option:
   - **DHCP:** set `CONFIG_NET_DHCPV4=y` and comment out the two `CONFIG_NET_CONFIG_MY_IPV4_*` lines. The router assigns the address, and the board is reachable as `apfelmus.local`.
   - **Static IP (safer):** leave DHCP disabled and set `CONFIG_NET_CONFIG_MY_IPV4_ADDR` and `CONFIG_NET_CONFIG_MY_IPV4_NETMASK`. Use a free address outside the router's DHCP range. The Controller must be in the same subnet.

## Windows

Activate the Zephyr virtual environment. The repository is outside the Zephyr workspace, so also tell west where Zephyr is:
```powershell
~\zephyrproject\.venv\Scripts\Activate.ps1
$env:ZEPHYR_BASE = "$HOME\zephyrproject\zephyr"
```
If PowerShell refuses to run the script, allow it once with `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned`.

Build and flash (from the repository root):
```powershell
west build -p always -b nucleo_f439zi -d build/target src/target
west flash -d build/target
```

Serial console: ST-LINK COM port (see Device Manager), 115200 baud.

Controller (in WSL, from the repository root):
```bash
sudo apt install build-essential
cd src/controller && make
```

## Linux

From the repository root:
```bash
source ~/zephyrproject/.venv/bin/activate
export ZEPHYR_BASE=~/zephyrproject/zephyr
west build -p always -b nucleo_f439zi -d build/target src/target
west flash -d build/target
picocom -b 115200 /dev/ttyACM0

cd src/controller && make
```

## Controller Commands

```bash
./controller <--acf | --gbb> <board-ip-or-hostname> <command> [option]
```
`<board-ip-or-hostname>` is the static IP or, with DHCP, `apfelmus.local` (on Linux/WSL this needs `libnss-mdns`).

| Command | Option | Device (I2C address) | Description |
|---|---|---|---|
| `oled` | – | 128x64 OLED, SSD1306 (`0x3C`) | Shows each typed line centered, `q!` quits. Letters, digits and spaces only, max. 21 characters. |
| `display` | – | 16x2 LCD, HD44780 + PCF8574 (`0x27`) | Shows each typed line, `q!` quits. |
| `bh1750` | – | BH1750 light sensor (`0x23`) | Prints the light level in lx every 5 s until Ctrl+C. |
| `mpu6050` | – | MPU-6050 (`0x68`) | Prints acceleration, rotation rate and temperature every 5 s until Ctrl+C. |
| `fram_write` | `[text]`, default `HELLO` | MB85RC256V FRAM (`0x50`) | Writes the text to FRAM address `0x0010`. |
| `fram_read` | `[len]`, 1–256, default 5 | MB85RC256V FRAM (`0x50`) | Reads `len` bytes from FRAM address `0x0010` and prints them as hex and text. |

`--acf` sends ACF_I2C messages (one per bus event), `--gbb` sends ACF_GBB messages (one per transaction). One of them is required.

Example: `./controller --acf apfelmus.local fram_write TEST`

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `west` is not recognized / `command not found` | The Zephyr virtual environment is not activated. |
| `west: unknown command "build"` | `ZEPHYR_BASE` is not set. |
| `STM32_Programmer_CLI.exe not found` | STM32CubeProgrammer is not installed or not in its default location. |
| `make`: `The system cannot find the file specified` | The controller does not build on Windows, use WSL. |
| Controller prints `FAILED` from WSL, but the board is reachable from Windows | Enable WSL mirrored networking (below), then run `wsl --shutdown`. |

WSL mirrored networking, in `%USERPROFILE%\.wslconfig`:
```ini
[wsl2]
networkingMode=mirrored
```
