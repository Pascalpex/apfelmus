# Wireshark dissector for ACF_I2C and GBB

`acf-i2c.lua` decodes the I2C related ACF messages of IEEE 1722-2025:

| `acf_msg_type` | Message | Section |
|---|---|---|
| 0x0D | ACF_BYTE_BUS (Generic Byte Bus, GBB) | 9.4.14 |
| 0x0E | ACF_BYTE_BUS_BRIEF (Abbreviated Byte Bus, ABB) | 9.4.15 |
| 0x0F | ACF_I2C | 9.4.16 |
| 0x10 | ACF_I2C_BRIEF | 9.4.17 |

- ACF_I2C / ACF_I2C_BRIEF: every field, `i2c_code` as CR1…TR5 and `exception_code` with the
  names from Table 27–29. For START / restart codes the address and R/W bit of `i2c_data`.
- GBB / ABB: every field, `read_size` or `segment_num` depending on `op` / `rsp`
  (9.4.14.14), payload and padding. The payload of requests is also shown as I2C transaction
  as described in Annex M (target address with R/W bit, then data or register bytes).
  This can be switched off under *Edit → Preferences → Protocols → acf_gbb / acf_abb*,
  e.g. for SPI.

The script hooks into Wireshark's own IEEE 1722 dissector (dissector table `acf.msg_type`),
which already handles Ethernet (EtherType 0x22F0), UDP (port 17220) and the NTSCF / TSCF
headers in version 0 and 1. The messages are therefore decoded in all four frame types.
This needs a Wireshark version whose IEEE 1722 dissector supports UDP (4.4 or newer).
Traffic to UDP port 17221 (discrete encapsulation, Annex J.5) can be added with
*Decode As… → UDP port 17221 → IEEE1722*.

## Installation

Copy `acf-i2c.lua` into the personal Lua plugins folder and restart Wireshark
(or *Analyze → Reload Lua Plugins*). The folder is listed under
*Help → About Wireshark → Folders → Personal Lua Plugins*, usually:

- Windows: `%APPDATA%\Wireshark\plugins`
- Linux: `~/.local/lib/wireshark/plugins`

## Display filters

| Filter | Shows |
|---|---|
| `acf_i2c` / `acf_i2c_brief` | frames with ACF_I2C / ACF_I2C_BRIEF messages |
| `acf_i2c.code == 8` | NACK responses (TR1) |
| `acf_i2c.exception_code != 0` | responses with an exception |
| `acf_i2c.transaction_num == 5` | requests and responses of one transaction |
| `acf_i2c.address == 0x50` | START / restart to the FRAM |

The same field names exist with the prefix `acf_i2c_brief`.

| Filter | Shows |
|---|---|
| `acf_gbb \|\| acf_abb` | frames with GBB / ABB messages |
| `acf_abb.err == 1` | responses that report an error |
| `acf_abb.rsp == 0 && acf_abb.op == 0` | read requests |
| `acf_abb.ms == 1` | segments with more to follow |
| `acf_gbb.address == 0x50` | requests to the FRAM (Annex M interpretation) |

The same field names exist with the prefix `acf_gbb`.
