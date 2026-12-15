--
-- Wireshark dissector for the I2C related ACF messages of IEEE 1722-2025:
--   ACF_I2C (9.4.16), ACF_I2C_BRIEF (9.4.17),
--   ACF_BYTE_BUS / GBB (9.4.14) and ACF_BYTE_BUS_BRIEF / ABB (9.4.15).
--
-- Wireshark's own IEEE 1722 dissector handles Ethernet / UDP, the NTSCF / TSCF header
-- and the common ACF header (acf_msg_type, acf_msg_length). It hands the rest of each
-- ACF message to the "acf.msg_type" dissector table, where this script registers.
-- The buffer passed to the dissectors therefore starts after acf_msg_length.
-- This works the same for messages in NTSCF and TSCF frames, version 0 and 1.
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

-- GBB / ABB

local OP = {[0] = "Read", [1] = "Write"}
local RSP = {[0] = "request", [1] = "response"}
local READ_SIZE_UNIT = {[0] = "bytes", [1] = "KiB"}

local function create_byte_bus_fields(prefix)
    local f = {}
    f.pad = ProtoField.uint16(prefix .. ".pad", "pad", base.DEC, nil, 0xC000)
    f.mtv = ProtoField.bool(prefix .. ".mtv", "mtv (message_timestamp valid)", 16, nil, 0x2000)
    f.rsv1 = ProtoField.uint16(prefix .. ".rsv1", "rsv", base.HEX, nil, 0x1800)
    f.bus_id = ProtoField.uint16(prefix .. ".bus_id", "byte_bus_id", base.DEC, nil, 0x07FF)
    f.timestamp = ProtoField.uint64(prefix .. ".message_timestamp", "message_timestamp (ns)",
                                    base.DEC)
    f.evt = ProtoField.uint8(prefix .. ".evt", "evt", base.HEX, nil, 0xF0)
    f.rsv2 = ProtoField.uint8(prefix .. ".rsv2", "rsv", base.HEX, nil, 0x0C)
    f.hs = ProtoField.bool(prefix .. ".hs", "hs (hold stop)", 8, nil, 0x02)
    f.cs = ProtoField.bool(prefix .. ".cs", "cs (conditional start)", 8, nil, 0x01)
    f.transaction_num = ProtoField.uint8(prefix .. ".transaction_num", "transaction_num",
                                         base.DEC)
    f.op = ProtoField.uint16(prefix .. ".op", "op (operation)", base.DEC, OP, 0x8000)
    f.rsp = ProtoField.bool(prefix .. ".rsp", "rsp (response)", 16, nil, 0x4000)
    f.err = ProtoField.bool(prefix .. ".err", "err (error)", 16, nil, 0x2000)
    f.ms = ProtoField.bool(prefix .. ".ms", "ms (more segments)", 16, nil, 0x1000)
    f.read_size = ProtoField.uint16(prefix .. ".read_size", "read_size", base.DEC, nil, 0x0FFF)
    f.read_size_unit = ProtoField.uint16(prefix .. ".read_size_unit", "Unit", base.DEC,
                                         READ_SIZE_UNIT, 0x0800)
    f.read_size_value = ProtoField.uint16(prefix .. ".read_size_value", "Value", base.DEC, nil,
                                          0x07FF)
    f.segment_num = ProtoField.uint16(prefix .. ".segment_num", "segment_num", base.DEC, nil,
                                      0x0FFF)
    f.unused = ProtoField.uint16(prefix .. ".read_size_segment_num",
                                 "read_size/segment_num (ignored in write responses)", base.DEC,
                                 nil, 0x0FFF)
    f.payload = ProtoField.bytes(prefix .. ".payload", "byte_msg_payload")
    f.padding = ProtoField.bytes(prefix .. ".padding", "Padding")
    f.address = ProtoField.uint8(prefix .. ".address", "Target address (7-bit)", base.HEX, nil,
                                 0xFE)
    f.rw = ProtoField.uint8(prefix .. ".rw", "R/W", base.DEC, RW_BIT, 0x01)
    return f
end

-- Shows the payload of a request the way Annex M maps an I2C transaction to GBB
-- (M.2.1, M.2.3, Figure M.3 and M.7): the first byte is the target address with the R/W bit,
-- the rest are data bytes (write) or register bytes (read). For a read the responder writes
-- the address (W) and the register bytes, then reads read_size bytes after a repeated START.
-- Only an interpretation of the bytes, GBB also carries SPI and SMBus.
local function add_annex_m(tree, f, payload, op)
    local len = payload:len()
    local sub = tree:add(payload, "I2C transaction (Annex M)")
    local item = sub:add(f.address, payload(0, 1))
    item:add(f.rw, payload(0, 1))
    if len > 1 then
        local label = op == 1 and "Write data" or "Register bytes, written before the read"
        sub:add(payload(1, len - 1), string.format("%s: %d byte(s)", label, len - 1))
    end
end

-- Dissects one GBB / ABB message. info_offset is where the Byte Message Info quadlet starts:
-- after message_timestamp for GBB, right after the first quadlet for ABB.
local function dissect_byte_bus(proto, f, info_offset, buffer, tree)
    local header_len = info_offset + 4
    if buffer:len() < header_len then
        return 0
    end

    local pad = buffer(0, 1):bitfield(0, 2)
    local txn = buffer(info_offset + 1, 1):uint()
    local flags = buffer(info_offset + 2, 2)
    local op = flags:bitfield(0, 1)
    local rsp = flags:bitfield(1, 1)
    local err = flags:bitfield(2, 1)
    local data_len = buffer:len() - header_len - pad
    if data_len < 0 then
        data_len = 0
    end

    local subtree = tree:add(proto, buffer())
    subtree:append_text(string.format(": %s %s, transaction_num %d, %d payload byte(s)%s",
                                      OP[op], RSP[rsp], txn, data_len,
                                      err == 1 and ", err" or ""))

    subtree:add(f.pad, buffer(0, 2))
    subtree:add(f.mtv, buffer(0, 2))
    subtree:add(f.rsv1, buffer(0, 2))
    subtree:add(f.bus_id, buffer(0, 2))
    if info_offset > 2 then
        subtree:add(f.timestamp, buffer(2, 8))
    end
    local info = buffer(info_offset, 1)
    subtree:add(f.evt, info)
    subtree:add(f.rsv2, info)
    subtree:add(f.hs, info)
    subtree:add(f.cs, info)
    subtree:add(f.transaction_num, buffer(info_offset + 1, 1))
    subtree:add(f.op, flags)
    subtree:add(f.rsp, flags)
    subtree:add(f.err, flags)
    subtree:add(f.ms, flags)

    -- One field, two meanings depending on op and rsp (9.4.14.14)
    if op == 0 and rsp == 0 then
        local item = subtree:add(f.read_size, flags)
        item:add(f.read_size_unit, flags)
        item:add(f.read_size_value, flags)
    elseif op == 1 and rsp == 1 then
        subtree:add(f.unused, flags)
    else
        subtree:add(f.segment_num, flags)
    end

    if data_len > 0 then
        local payload = buffer(header_len, data_len)
        subtree:add(f.payload, payload)
        if rsp == 0 and proto.prefs.annex_m then
            add_annex_m(subtree, f, payload, op)
        end
    end
    if pad > 0 and buffer:len() >= header_len + data_len + pad then
        subtree:add(f.padding, buffer(header_len + data_len, pad))
    end

    return buffer:len()
end

local ANNEX_M_DESCRIPTION = "Show the payload of requests as I2C transaction (Annex M)"

-- ACF_BYTE_BUS (acf_msg_type 0x0D, 9.4.14, Figure 84)
local acf_gbb = Proto.new("acf_gbb", "IEEE 1722 ACF Generic Byte Bus")
local acf_gbb_fields = create_byte_bus_fields("acf_gbb")
acf_gbb.fields = field_list(acf_gbb_fields)
acf_gbb.prefs.annex_m = Pref.bool("Decode as I2C", true, ANNEX_M_DESCRIPTION)

function acf_gbb.dissector(buffer, pinfo, tree)
    return dissect_byte_bus(acf_gbb, acf_gbb_fields, 10, buffer, tree)
end

-- ACF_BYTE_BUS_BRIEF (acf_msg_type 0x0E, 9.4.15, Figure 85)
local acf_abb = Proto.new("acf_abb", "IEEE 1722 ACF Abbreviated Byte Bus")
local acf_abb_fields = create_byte_bus_fields("acf_abb")
acf_abb_fields.timestamp = nil
acf_abb.fields = field_list(acf_abb_fields)
acf_abb.prefs.annex_m = Pref.bool("Decode as I2C", true, ANNEX_M_DESCRIPTION)

function acf_abb.dissector(buffer, pinfo, tree)
    return dissect_byte_bus(acf_abb, acf_abb_fields, 2, buffer, tree)
end

local acf_table = DissectorTable.get("acf.msg_type")
acf_table:add(0x0D, acf_gbb)
acf_table:add(0x0E, acf_abb)
acf_table:add(0x0F, acf_i2c)
acf_table:add(0x10, acf_i2c_brief)
