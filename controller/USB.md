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

Only Prepare and GO take a payload. GO takes a CueKey
(nonzero session ID and nonzero cue ID, both uint32). Every response
starts with a one-byte status. Extra bytes are listed below.

| Opcode (hex) | CLI | Successful reply |
|---|---|---|
| 01 | echo | 00 |
| 02 | ping | 00 and one six-byte MAC in address order |
| 03 | ping all | 00 and one to eight consecutive MAC addresses |
| 04 | status | Cue status below |
| 05 | prepare fade | 03 and CueKey |
| 06 | go | 00 if ready, 01 if sent without confirmation |
| 07 | fade | 00 |
| 08 | fade all | 00 |
| 09 | cut | 00 |
| 0A | to | 00 |
| 0B | prepare FILE.json | 03 and CueKey |

| Cue status (hex) | Fields after status |
|---|---|
| 02 Idle | None |
| 03 Preparing | CueKey |
| 04 Ready | CueKey, uint32 attempts, uint64 elapsed microseconds |
| 05 Unconfirmed | CueKey, uint32 attempts |
| 06 Failed | CueKey, uint32 attempts |

Only status queries (04) append three uint8 counters to every non-idle
result, in order of total receivers, confirmed receivers and receivers
that exhausted their retries. A failed receiver is not counted as confirmed
or unconfirmed. The CLI hides these counters for a single receiver.

## Prepare a cue

Copy `tools/cue.example.json` to a local file and replace the example
addresses with real MACs from `ping` or `ping all`. Remove unused entries.
Discovery reports up to eight replies. It cancels the previous cue.
An explicit Prepare does not require discovery or change manual selection.

Run `prepare FILE.json`, then `status` until ready. Check the key and counts
before issuing `go`. Preparation alone does not change the light. An early
GO ends preparation, so receivers not yet prepared can miss the cue.
A manual GO also works after missing ACKs. A failed cue blocks GO.

Each array element has a unique unicast MAC and an update. Omitted
parameters keep running. A parameter is either an integer (set), or an
object with `to`, positive `duration_us`, optional `from` and optional
`easing` (0..35, default linear). Omit `from` to start at the current
value on GO. Parameter values are uint16, temperature in kelvin.

Opcode 0B carries a uint8 count (1..64) followed by that many pairs of a
six-byte MAC in address order and a compact update. The update begins with
a uint16 containing two bits per parameter from least significant to most
significant (red, green, blue, white, temperature, brightness). The upper
four bits are zero. Operations 0..3 mean unchanged, set, fade to and fade
from-to. In that order of parameters, emit no data for unchanged, a uint16
target for set, and for fades an optional uint16 start (operation 3 only),
uint16 target, uint32 duration in microseconds and uint8 easing.
The maximum payload is 3969 bytes. The controller validates the whole
cue before allocating a key or sending any Prepare. A rejected replacement
leaves the previous cue armed.

## Errors and reference frame

Errors have no additional data. In order from 0x80 through 0x89 they are
UNKNOWN, INVALID_PAYLOAD, BUSY, NO_TARGET, DISCOVERY, SESSION, COOLDOWN,
CUE, SEND and RADIO_FAULT.

The GO test vector uses request ID `0x12340078`, session `0xFFFFFFFF`
and cue `0x80000000`. The complete frame including the delimiter is
`03 06 78 07 34 12 FF FF FF FF 01 01 06 80 56 85 9C 19 00`.
