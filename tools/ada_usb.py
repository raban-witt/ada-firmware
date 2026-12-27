"""ADA USB wire format. All integers are little-endian, MAC bytes stay in order."""

import re
import struct
import zlib

MAX_PAYLOAD = 4096
MAX_RAW = MAX_PAYLOAD + 9
MAX_ENCODED = MAX_RAW + MAX_RAW // 254 + 1
COMMANDS = {"echo": 1, "ping": 2, "ping all": 3, "status": 4,
            "go": 6, "prepare": 11, "direct": 12, "tx trace": 13}
BROADCAST = bytes([255]) * 6
ERRORS = ("UNKNOWN", "INVALID_PAYLOAD", "BUSY", "NO_TARGET", "DISCOVERY",
          "SESSION", "COOLDOWN", "CUE", "SEND", "RADIO_FAULT")


PARAMETERS = ("red", "green", "blue", "white", "temperature", "brightness")


def integer(name, value, maximum, minimum=0):
    if type(value) is not int or not minimum <= value <= maximum:
        raise ValueError(f"{name} must be an integer in {minimum}..{maximum}")
    return value


def encode_update(update):
    if not isinstance(update, dict) or not update or update.keys() - set(PARAMETERS):
        raise ValueError("Expected a nonempty update with known parameters")
    operations = 0
    values = bytearray()
    for i, name in enumerate(PARAMETERS):
        if name not in update:
            continue
        value = update[name]
        if isinstance(value, dict):
            if value.keys() - {"from", "to", "duration_us", "easing"}:
                raise ValueError(f"Unknown transition field for {name}")
            op = 2
            if "from" in value:
                op = 3
                values.extend(struct.pack("<H", integer(name, value["from"], 65535)))
            target = integer(name, value.get("to"), 65535)
            duration = integer("duration_us", value.get("duration_us"), 0xFFFFFFFF, 1)
            easing = integer("easing", value.get("easing", 0), 35)
            values.extend(struct.pack("<HIB", target, duration, easing))
        else:
            op = 1
            values.extend(struct.pack("<H", integer(name, value, 65535)))
        operations |= op << (2 * i)
    return struct.pack("<H", operations) + values


def unicast(mac):
    if not isinstance(mac, str) or not re.fullmatch(r"(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}", mac):
        raise ValueError("Expected a six-byte MAC address")
    address = bytes.fromhex(mac.replace(":", ""))
    if not any(address) or address[0] & 1:
        raise ValueError("Expected a nonzero unicast MAC")
    return address


def encode_direct(command):
    if not isinstance(command, dict) or "update" not in command:
        raise ValueError("Expected a Direct object with an update")
    target = command.keys() - {"update"}
    group = 0
    if target == {"mac"}:
        address = unicast(command["mac"])
    elif target == {"group"}:
        address = BROADCAST
        group = integer("group", command["group"], 255, 1)
    elif target == {"all"} and command["all"] is True:
        address = BROADCAST
    else:
        raise ValueError("Choose exactly one target: mac, group or all=true")
    return address + bytes([group]) + encode_update(command["update"])


def encode_cue(entries):
    if not isinstance(entries, list) or not 1 <= len(entries) <= 64:
        raise ValueError("Expected an array of 1..64 receivers")
    seen = set()
    data = bytearray([len(entries)])
    for index, entry in enumerate(entries, 1):
        if not isinstance(entry, dict) or entry.keys() != {"mac", "update"}:
            raise ValueError(f"Entry {index} requires mac and update")
        address = unicast(entry["mac"])
        if address in seen:
            raise ValueError(f"Expected a unique unicast MAC in entry {index}")
        seen.add(address)
        data.extend(address)
        data.extend(encode_update(entry["update"]))
    return bytes(data)


def encode(opcode, request_id, payload=b""):
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("USB payload too large")
    body = struct.pack("<BI", opcode, request_id) + payload
    raw = body + struct.pack("<I", zlib.crc32(body))
    out = bytearray(1)
    code = 0
    for byte in raw:
        if byte:
            out.append(byte)
            if len(out) - code < 255:
                continue
        out[code] = len(out) - code
        code = len(out)
        out.append(0)
    out[code] = len(out) - code
    out.append(0)
    return bytes(out)


def decode(packet):
    """Decode one COBS packet without the delimiter. Drop invalid frames."""
    if len(packet) > MAX_ENCODED or 0 in packet:
        return None
    raw = bytearray()
    i = 0
    while i < len(packet):
        end = i + packet[i]
        if end > len(packet):
            return None
        raw.extend(packet[i + 1:end])
        if packet[i] != 255 and end < len(packet):
            raw.append(0)
        i = end
    if not 9 <= len(raw) <= MAX_RAW:
        return None
    if zlib.crc32(raw[:-4]) != struct.unpack_from("<I", raw, len(raw) - 4)[0]:
        return None
    return (*struct.unpack_from("<BI", raw), bytes(raw[5:-4]))


def reply(command, data):
    if not data:
        raise OSError("Missing USB status")
    status, payload = data[0], data[1:]
    if 128 <= status < 128 + len(ERRORS) and not payload:
        return "ERR " + ERRORS[status - 128]
    if status == 0:
        if command in ("ping", "ping all"):
            if len(payload) == 6 or (command == "ping all" and
                                     0 < len(payload) <= 48 and len(payload) % 6 == 0):
                prefix = "OK PONG" if command == "ping" else "OK ALL"
                return prefix + "".join(" " + payload[i:i+6].hex(":").upper()
                                        for i in range(0, len(payload), 6))
        elif not payload:
            if command == "echo":
                return "OK ECHO"
            if command == "direct":
                return "OK SENT"
            if command == "go":
                return "OK BROADCAST"
    if command == "go" and status == 1 and not payload:
        return "OK BROADCAST UNCONFIRMED"
    if command == "status" and status == 2 and not payload:
        return "OK IDLE"
    progress = ""
    if command == "status" and status in (3, 4, 5, 6):
        if len(payload) < 3:
            raise OSError("Missing cue progress")
        total, ready, missing = payload[-3:]
        payload = payload[:-3]
        if not 1 <= total <= 64 or ready + missing > total or (
                status == 4 and ready != total) or (
                status == 5 and (not missing or ready + missing != total)) or (
                status in (3, 6) and ready + missing >= total):
            raise OSError("Invalid cue progress")
        if total > 1:
            progress = f" ready={ready}/{total} unconfirmed={missing}"
    if command == "status" or (command == "prepare" and status == 3):
        lengths = {3: 8, 4: 20, 5: 12, 6: 12}
        if lengths.get(status) == len(payload):
            session, cue = struct.unpack_from("<II", payload)
            if not session or not cue:
                raise OSError("Invalid cue key")
            key = f"{session:08X} {cue:08X}"
            if status == 3:
                return f"OK PREPARING {key}{progress}"
            attempts, = struct.unpack_from("<I", payload, 8)
            if attempts:
                state = {4: "READY", 5: "UNCONFIRMED", 6: "FAILED"}[status]
                latency = struct.unpack_from("<Q", payload, 12)[0] if status == 4 else "-"
                return f"OK {state} {key} {latency} {attempts}{progress}"
    raise OSError("Unexpected USB reply. Check controller firmware.")
