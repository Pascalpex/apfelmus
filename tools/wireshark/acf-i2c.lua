--
-- Wireshark dissector for the ACF_I2C and ACF_I2C_BRIEF messages of IEEE 1722-2025
-- (9.4.16, 9.4.17).
--
-- Wireshark's own IEEE 1722 dissector handles Ethernet / UDP, the NTSCF / TSCF header
-- and the common ACF header (acf_msg_type, acf_msg_length). It hands the rest of each
-- ACF message to the "acf.msg_type" dissector table, where this script registers.
-- The buffer passed to the dissectors therefore starts after acf_msg_length.
--

-- i2c_code (Table 27 and 28)
local I2C_CODES = {
    [0x0] = "CR1 (START + address)",
    [0x1] = "CR2 (10-bit address, low byte)",
    [0x2] = "CR3 (write byte)",
    [0x3] = "CR4 (end write, STOP)",
    [0x4] = "CR5 (end write, repeated START + address)",
    [0x5] = "CR6 (read byte, ACK)",
    [0x6] = "CR7 (read last byte, NACK + STOP)",
    [0x7] = "CR8 (ACK, repeated START + address)",
    [0x8] = "TR1 (NACK)",
    [0x9] = "TR2 (ACK)",
    [0xA] = "TR3 (read byte)",
    [0xB] = "TR4 (ACK + read byte)",
    [0xC] = "TR5 (STOP done)",
    [0xD] = "Reserved",
    [0xE] = "Reserved",
    [0xF] = "Reserved",
}

-- Short names for the tree summary
local I2C_CODE_NAMES = {
    [0x0] = "CR1", [0x1] = "CR2", [0x2] = "CR3", [0x3] = "CR4",
    [0x4] = "CR5", [0x5] = "CR6", [0x6] = "CR7", [0x7] = "CR8",
    [0x8] = "TR1", [0x9] = "TR2", [0xA] = "TR3", [0xB] = "TR4",
    [0xC] = "TR5", [0xD] = "Reserved", [0xE] = "Reserved", [0xF] = "Reserved",
}

-- exception_code (Table 29)
local EXCEPTION_CODES = {
    [0x0] = "None",
    [0x1] = "Reserved",
    [0x2] = "Reserved",
    [0x3] = "Reserved",
    [0x4] = "User defined",
    [0x5] = "User defined",
    [0x6] = "User defined",
    [0x7] = "User defined",
    [0x8] = "Bus timeout",
    [0x9] = "Bus busy",
    [0xA] = "Controller conflict",
    [0xB] = "transaction_num sequence error",
    [0xC] = "Start error",
    [0xD] = "Sequence error",
    [0xE] = "Reserved",
    [0xF] = "Reserved",
}

local RW_BIT = {[0] = "Write", [1] = "Read"}

-- Codes whose i2c_data carries an address byte (9.4.16.11)
local ADDRESS_CODES = {[0x0] = true, [0x4] = true, [0x7] = true}

-- Creates the fields for one message type. Both types share the same fields,
-- only the filter prefix differs (e.g. acf_i2c.code / acf_i2c_brief.code).
local function create_fields(prefix)
    local f = {}
    f.pad = ProtoField.uint16(prefix .. ".pad", "pad", base.DEC, nil, 0xC000)
    f.mtv = ProtoField.bool(prefix .. ".mtv", "mtv (message_timestamp valid)", 16, nil, 0x2000)
    f.rsv = ProtoField.uint16(prefix .. ".rsv", "rsv", base.HEX, nil, 0x1800)
    f.bus_id = ProtoField.uint16(prefix .. ".bus_id", "i2c_bus_id", base.DEC, nil, 0x07FF)
    f.timestamp = ProtoField.uint64(prefix .. ".message_timestamp", "message_timestamp (ns)",
                                    base.DEC)
    f.code = ProtoField.uint8(prefix .. ".code", "i2c_code", base.DEC, I2C_CODES, 0xF0)
    f.trr = ProtoField.bool(prefix .. ".trr", "trr (target response request)", 8, nil, 0x08)
    f.reserved = ProtoField.uint8(prefix .. ".reserved", "reserved", base.HEX, nil, 0x07)
    f.transaction_num = ProtoField.uint8(prefix .. ".transaction_num", "transaction_num",
                                         base.DEC)
    f.evt = ProtoField.uint8(prefix .. ".evt", "evt", base.HEX, nil, 0xF0)
    f.exception = ProtoField.uint8(prefix .. ".exception_code", "exception_code", base.HEX,
                                   EXCEPTION_CODES, 0x0F)
    f.data = ProtoField.uint8(prefix .. ".data", "i2c_data", base.HEX)
    f.address = ProtoField.uint8(prefix .. ".address", "Address (7-bit)", base.HEX, nil, 0xFE)
    f.address_10bit = ProtoField.uint8(prefix .. ".address_10bit_high",
                                       "Address bits 9:8 (10-bit address)", base.HEX, nil, 0x06)
    f.rw = ProtoField.uint8(prefix .. ".rw", "R/W", base.DEC, RW_BIT, 0x01)
    return f
end

-- Proto.fields expects a plain list
local function field_list(fields)
    local list = {}
    for _, field in pairs(fields) do
        list[#list + 1] = field
    end
    return list
end

-- Adds the i2c_data byte; for START / restart codes also the address and R/W bit.
local function add_data(tree, f, range, code)
    local data_item = tree:add(f.data, range)
    if ADDRESS_CODES[code] then
        -- 11110xx in bits 7:3 marks the first byte of a 10-bit address (9.4.16.11)
        if range:bitfield(0, 5) == 0x1E then
            data_item:add(f.address_10bit, range)
        else
            data_item:add(f.address, range)
        end
        data_item:add(f.rw, range)
    end
end

-- Dissects one message. info_offset is where the I2C message info quadlet starts:
-- after message_timestamp for ACF_I2C, right after the first quadlet for ACF_I2C_BRIEF.
local function dissect_i2c(proto, f, info_offset, buffer, tree)
    local length = info_offset + 4
    if buffer:len() < length then
        return 0
    end

    local code = buffer(info_offset, 1):bitfield(0, 4)
    local txn = buffer(info_offset + 1, 1):uint()
    local data = buffer(info_offset + 3, 1):uint()

    local subtree = tree:add(proto, buffer(0, length))
    subtree:append_text(string.format(": %s, transaction_num %d, i2c_data 0x%02X",
                                      I2C_CODE_NAMES[code], txn, data))

    subtree:add(f.pad, buffer(0, 2))
    subtree:add(f.mtv, buffer(0, 2))
    subtree:add(f.rsv, buffer(0, 2))
    subtree:add(f.bus_id, buffer(0, 2))
    if info_offset > 2 then
        subtree:add(f.timestamp, buffer(2, 8))
    end
    subtree:add(f.code, buffer(info_offset, 1))
    subtree:add(f.trr, buffer(info_offset, 1))
    subtree:add(f.reserved, buffer(info_offset, 1))
    subtree:add(f.transaction_num, buffer(info_offset + 1, 1))
    subtree:add(f.evt, buffer(info_offset + 2, 1))
    subtree:add(f.exception, buffer(info_offset + 2, 1))
    add_data(subtree, f, buffer(info_offset + 3, 1), code)

    return length
end

-- ACF_I2C (acf_msg_type 0x0F, 9.4.16, Figure 89)
local acf_i2c = Proto.new("acf_i2c", "IEEE 1722 ACF I2C")
local acf_i2c_fields = create_fields("acf_i2c")
acf_i2c.fields = field_list(acf_i2c_fields)

function acf_i2c.dissector(buffer, pinfo, tree)
    return dissect_i2c(acf_i2c, acf_i2c_fields, 10, buffer, tree)
end

-- ACF_I2C_BRIEF (acf_msg_type 0x10, 9.4.17, Figure 91)
local acf_i2c_brief = Proto.new("acf_i2c_brief", "IEEE 1722 ACF I2C Brief")
local acf_i2c_brief_fields = create_fields("acf_i2c_brief")
acf_i2c_brief_fields.timestamp = nil
acf_i2c_brief.fields = field_list(acf_i2c_brief_fields)

function acf_i2c_brief.dissector(buffer, pinfo, tree)
    return dissect_i2c(acf_i2c_brief, acf_i2c_brief_fields, 2, buffer, tree)
end

local acf_table = DissectorTable.get("acf.msg_type")
acf_table:add(0x0F, acf_i2c)
acf_table:add(0x10, acf_i2c_brief)
