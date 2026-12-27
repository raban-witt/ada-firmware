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

Direct, Prepare, GO and TX trace take a payload. GO takes a CueKey
(nonzero session ID and nonzero cue ID, both uint32). Every response
starts with a one-byte status. Extra bytes are listed below.

| Opcode (hex) | CLI | Successful reply |
|---|---|---|
| 01 | echo | 00 |
| 02 | ping | 00 and one six-byte MAC in address order |
| 03 | ping all | 00 and one to eight consecutive MAC addresses |
| 04 | status | Cue status below |
| 06 | go | 00 if ready, 01 if sent without confirmation |
| 0B | prepare FILE.json | 03 and CueKey |
| 0C | direct FILE.json | 00 on send success |
| 0D | bench_tx.py | 00 and diagnostic data below |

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

## Send a direct update

Use one JSON object. Set exactly one destination and supply the same update
fields as for Prepare. Replace the example address with the actual receiver
MAC. No discovery is required for explicit commands.

```json
{"mac": "02:00:00:00:00:01", "update": {"red": 0}}
```

```json
{"group": 3, "update": {"brightness": 32768}}
```

```json
{"all": true, "update": {"red": 0, "green": 0, "blue": 0, "white": 0}}
```

Opcode 0C carries a six-byte destination MAC, one group byte and exactly
one compact update (11..63 payload bytes). Unicast requires a nonzero
individual address and group 0. For a group use the broadcast MAC and
group 1..255. Broadcast with group 0 reaches every active receiver.
The receiver uses its existing group membership filter.

The controller sends once. Success reports transport completion only.
There is no Direct application ACK or automatic resend. A send failure
does not cancel an existing cue. A fatal radio fault requires a reset.

Direct is accepted even while preparing. The controller serializes radio
sends, so a Direct transmission can delay the next attempt. An incoming
Prepare ACK is evaluated by reception time. Direct never consumes the cue
key. GO applies the prepared update to the then-current state, using the
explicit start of a transition when one was supplied.

The CLI remembers the address from ping for fade, cut, to and prepare fade.
Use ping all before the fade all shortcut. The host waits 150 ms after the
first successful Direct reply before sending a cut or to follow-up.
There is no controller cooldown. Opcodes 05 and 07..0A are retired.

## Prepare a cue

Copy `tools/cue.example.json` to a local file and replace the example
addresses with real MACs from `ping` or `ping all`. Remove unused entries.
Discovery reports up to eight replies. It cancels the previous cue.
An explicit Prepare does not require discovery or change manual selection.

The USB payload stays unchanged. On the radio, each entry uses broadcast
command 0x23 with group 0, the six target MAC bytes, then the existing
CueKey and Update. Only the target replies by unicast. A successful send
callback alone never confirms a Prepare. Each attempt gets a new packet ID.
The controller waits up to 50 ms for its ACK after a successful send and
makes at most three attempts per entry. GO may interrupt this wait.

Update both endpoints together. Older receivers ignore 0x23 and current
receivers ignore the retired 0x22. A successful ping does not prove that
Prepare is compatible.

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

## TX trace (0D)

Close the interactive client and start with an idle controller. Run
`python3 tools/bench_tx.py PORT -n 5 --csv /tmp/ada-tx.csv` with the Athom
receiver online. Override its MAC with `--mac`. Keep 02:00:00:00:00:01
through 02:00:00:00:00:05 unused. Each run prepares OFF for all six
addresses without GO. A final ping clears the controller cue on normal
completion. The optional CSV must be a new file.

- 01 resets and starts a capture. No response data after OK.
- 02 freezes the first 64 events and returns uint8 count and uint32 dropped.
- 03 followed by a zero-based uint8 index reads one frozen event.

Each 31-byte event contains uint8 operation (0 add, 1 remove, 2 send),
uint8 outcome (0 OK, 1 API rejection, 2 callback failure, 3 timeout),
uint8 radio command and uint16 packet ID (both zero for peer operations),
six physical destination MAC bytes and five uint32 microsecond values in order.

| Field | Interval |
|---|---|
| start_us | Capture start to API entry, wraps after about 71 minutes |
| api_us | API entry to return |
| callback_us | API entry to callback entry, valid only for sends with outcome 0 or 2 |
| wait_us | API return to completion queue read finishing |
| post_us | Queue read finishing to recording, including error logging |

For peer operations only start and API times apply. For sends the host
computes total as API + wait + post, and resume as API + wait − callback
when available. Callback time overlaps the other intervals and may precede
API return. Send success reports the driver result. Prepare ACKs, internal
MAC retry counts and optical latency are outside this measurement.

With addressed Prepare, expect FF:FF:FF:FF:FF:FF and command 35 (0x23)
for every send. Even absent targets can show a successful broadcast.
Compare the send timings with the final cue status. With one reachable
target and five absent, expect one ready and five unconfirmed, usually
16 sends, with no peer changes for Prepare.
