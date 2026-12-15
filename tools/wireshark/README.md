# Wireshark dissector for ACF_I2C

`acf-i2c.lua` decodes the ACF_I2C (`acf_msg_type` 0x0F) and ACF_I2C_BRIEF (0x10) messages
of IEEE 1722-2025 (9.4.16, 9.4.17): every field, `i2c_code` as CR1…TR5 and `exception_code`
with the names from Table 27–29. For START / restart codes the address and R/W bit of
`i2c_data` are shown as well.

The script hooks into Wireshark's own IEEE 1722 dissector (dissector table `acf.msg_type`),
which already handles Ethernet (EtherType 0x22F0), UDP (port 17220) and the NTSCF / TSCF
header. This needs a Wireshark version whose IEEE 1722 dissector supports UDP (4.4 or newer).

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
