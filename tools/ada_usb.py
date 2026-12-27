"""ADA USB wire format. All integers are little-endian, MAC bytes stay in order."""

import struct
import zlib

MAX_PAYLOAD = 4096
MAX_RAW = MAX_PAYLOAD + 9
MAX_ENCODED = MAX_RAW + MAX_RAW // 254 + 1
COMMANDS = {"echo": 1, "ping": 2, "ping all": 3, "status": 4,
            "prepare fade": 5, "go": 6, "fade": 7, "fade all": 8,
            "cut": 9, "to": 10}
ERRORS = ("UNKNOWN", "INVALID_PAYLOAD", "BUSY", "NO_TARGET", "DISCOVERY",
          "SESSION", "COOLDOWN", "CUE", "SEND", "RADIO_FAULT")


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
            if len(payload) == 3 or (command == "ping all" and
                                     0 < len(payload) <= 24 and len(payload) % 3 == 0):
                prefix = "OK PONG" if command == "ping" else "OK ALL"
                return prefix + "".join(" " + payload[i:i+3].hex().upper()
                                        for i in range(0, len(payload), 3))
        elif not payload:
            if command == "echo":
                return "OK ECHO"
            if command in ("fade", "cut", "to"):
                return "OK SENT"
            if command in ("go", "fade all"):
                return "OK BROADCAST"
    if command == "go" and status == 1 and not payload:
        return "OK BROADCAST UNCONFIRMED"
    if command == "status" and status == 2 and not payload:
        return "OK IDLE"
    if command == "status" or (command == "prepare fade" and status == 3):
        lengths = {3: 8, 4: 20, 5: 12, 6: 12}
        if lengths.get(status) == len(payload):
            session, cue = struct.unpack_from("<II", payload)
            if not session or not cue:
                raise OSError("Invalid cue key")
            key = f"{session:08X} {cue:08X}"
            if status == 3:
                return f"OK PREPARING {key}"
            attempts, = struct.unpack_from("<I", payload, 8)
            if attempts:
                state = {4: "READY", 5: "UNCONFIRMED", 6: "FAILED"}[status]
                latency = struct.unpack_from("<Q", payload, 12)[0] if status == 4 else "-"
                return f"OK {state} {key} {latency} {attempts}"
    raise OSError("Unexpected USB reply. Check controller firmware.")
