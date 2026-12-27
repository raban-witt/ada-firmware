# ADA USB protocol

Use the matching controller firmware and `python3 tools/ada.py PORT`.
The native USB Serial/JTAG connection carries binary frames only.
Text in the interactive prompt is local to the Python client.

## Framing

Send `COBS(opcode | request_id | payload | crc32)` followed by one zero byte.
The opcode is one byte. All integers use little-endian byte order.
The request ID is a 32-bit value chosen by the host. A response repeats the
ID and sets bit 7 of the request opcode. Match both fields. Keep one request
outstanding. The ID correlates replies and does not suppress duplicates.

CRC-32/ISO-HDLC covers the unencoded opcode, request ID and payload.
The reflected polynomial is `0xEDB88320`, initial value and final XOR are
`0xFFFFFFFF`. The CRC of ASCII `123456789` is `0xCBF43926`.
Payload size is implicit, up to 4096 bytes (4123 bytes on wire at most).
USB reads may split a frame or contain several frames. Ignore empty frames.
Discard oversized input through the next zero. Drop malformed COBS, bad
checksums and incomplete frames without replying. A timeout leaves the
outcome unknown. Never automatically repeat a lighting command or GO.

## Commands and replies

The request payload is empty except for GO, which takes a CueKey
(nonzero session ID and nonzero cue ID, both uint32). Every response
starts with a one-byte status. Extra bytes are listed below.

| Opcode (hex) | CLI | Successful reply |
|---|---|---|
| 01 | echo | 00 |
| 02 | ping | 00 and one three-byte MAC suffix in address order |
| 03 | ping all | 00 and one to eight consecutive MAC suffixes |
| 04 | status | Cue status below |
| 05 | prepare fade | 03 and CueKey |
| 06 | go | 00 if ready, 01 if sent without confirmation |
| 07 | fade | 00 |
| 08 | fade all | 00 |
| 09 | cut | 00 |
| 0A | to | 00 |

| Cue status (hex) | Fields after status |
|---|---|
| 02 Idle | None |
| 03 Preparing | CueKey |
| 04 Ready | CueKey, uint32 attempts, uint64 elapsed microseconds |
| 05 Unconfirmed | CueKey, uint32 attempts |
| 06 Failed | CueKey, uint32 attempts |

Errors have no additional data. In order from 0x80 through 0x89 they are
UNKNOWN, INVALID_PAYLOAD, BUSY, NO_TARGET, DISCOVERY, SESSION, COOLDOWN,
CUE, SEND and RADIO_FAULT.

The GO test vector uses request ID `0x12340078`, session `0xFFFFFFFF`
and cue `0x80000000`. The complete frame including the delimiter is
`03 06 78 07 34 12 FF FF FF FF 01 01 06 80 56 85 9C 19 00`.
