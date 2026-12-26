# ADA

An ESP-NOW-based distributed control system consisting of a central
controller and multiple receivers for controlling various types of devices.

## Development Environment

- ESP-IDF 6.1.1, C++, FreeRTOS
- ESP32-S3 N16R8 (16 MiB flash, 8 MiB PSRAM)
- VS Code, clangd, Wokwi
- ESP32-C3 receivers (breadboard and Athom LB10-12W)

## Project Structure

```text
ada/
├── components/
│   ├── esp_raii/      # FreeRTOS resource management
│   ├── espnow/        # ESP-NOW communication
│   ├── groups/        # Persistent group membership
│   ├── maintenance/   # Maintenance mode and power-cycle detection
│   ├── ota/           # Firmware updates and confirmation
│   └── protocol/      # Binary communication protocol
├── controller/
└── receiver/
```

The controller and receiver are independent ESP-IDF projects sharing
common components, with separate build and SDK configurations.

## Build & Flash

From the repository root in an ESP-IDF terminal:

```sh
idf.py -C receiver build
idf.py -C controller build

idf.py -C receiver -p PORT flash monitor
idf.py -C controller -p PORT flash monitor
```

To flash only the receiver application without overwriting the
partition table:

```sh
idf.py -C receiver -p PORT app-flash monitor
```

Save SDK configuration changes to the respective `sdkconfig.defaults`:

```sh
idf.py -C receiver save-defconfig
idf.py -C controller save-defconfig
```

## Architecture

### Controller

Build the S3 with `make controller`. For an already provisioned S3, use
`make flash-controller monitor-controller` with its local port and MAC.
Booting the controller does not send any ADA packets.

- `main.cpp` reads serial lines and runs the manual steps in order.
- `controller/manual.hpp` maps input to the existing light commands.
- `protocol/light_command.hpp` defines the shared light command type.
- `radio.cpp` owns ESP-NOW callbacks, peer selection, packet IDs and sends.

Enter `ping` with one receiver active. Compare the reported MAC suffix
before using `fade`, `cut` or `to`. See [the test procedure](athom/SET-FADE.md).
Discovery broadcasts a PING and waits about 600 ms. A plain `ping`
requires exactly one distinct responder and enables unicast only.
Each new search clears the previous selection, even on failure.
Both modes share the three-second cooldown for light commands.

#### P6.3 broadcast test

Use only with the intended ADA receivers active on channel 1. Run
`ping all` and check every suffix in `OK ALL`. The current test collects
up to eight replies, deduplicated by full MAC address. No valid reply
or a detected queue overflow leaves both modes locked. Missing replies
are possible. This list is diagnostic only, never an address filter.

`fade all` sends one group-zero LIGHT_FADE_FROM_TO to FF:FF:FF:FF:FF:FF.
Every active compatible receiver in range may act on it, including
receivers that did not reply. The effect is the existing low red pulse
fading to black in 500 ms. `OK BROADCAST` confirms local transmission
only. There are no per-receiver light acknowledgements or retries.
Run `ping` again with one receiver to return to unicast.

For both modes the receiver uses callback entry as the local fade start.
The output task samples the same steady clock after processing commands.
Queue delays advance the fade before its first output. Devices do not
share an epoch. Measure physical output skew separately. Older receivers
can play the pulse but lack this timing behavior.

The main task waits for one transmit callback at a time. A missing callback
locks further sends until reset. A successful callback does not confirm
optical output. The manual steps use relative delays and have no synchronized
execution time.

### USB serial probe (macOS)

Keep CONTROLLER_PORT on the WCH bridge for flashing and diagnostics.
Use the S3 native USB Serial/JTAG connector for ADA commands. With one
cable, close the monitor with Ctrl+] and move the cable after flashing.
Run from the repository root using the actual native port shown by
`ls /dev/cu.*`. Only one program may own this port.

```sh
python3 tools/ada.py /dev/cu.usbmodem...
```

The Python 3.9+ CLI checks the link with a tagged echo before the prompt.
Only this handshake retries timeouts (six attempts of 500 ms each).
After Ready, enter `ping` and verify the six hex digits
against ADA-Maintenance-XXXXXX before entering `fade`, `cut` or `to`.
Allow three seconds between light commands. Enter `quit` to close.
For receiver activation and recovery see [SET-FADE](athom/SET-FADE.md).

The same input loop accepts bare USB commands and tagged requests.
A tag is @ followed by eight lowercase hex digits and one space before
the command. Lines end in CR, LF or CRLF. Empty lines, malformed tags
and lines over 32 bytes are discarded. Bare commands get the prefix ADA.

```text
@00000001 ping
@00000001 OK PONG ABCDEF
@00000002 fade
@00000002 OK SENT
@00000003 cut
@00000003 ERR COOLDOWN
```

Only one request may be outstanding. The probe ignores logs and unrelated
tags. On disconnect or timeout (4 s), reopen and ping again. Never replay
a light command automatically. A command may already have taken effect.
ERR DISCOVERY means discovery failed. ERR NO_TARGET requires
another ping. For ERR SEND check the link and reset the S3 if a transmit
callback was lost. ERR UNKNOWN indicates an unsupported command.

Times measure the full request and reply, including the discovery window,
follow-up delays and radio callbacks. OK SENT confirms that all sends
reported success at the sender. A receiver may still reject a command.
This diagnostic format makes no timing guarantees for show playback.

#### Serial latency

With the controller alone, enter `echo` for one local OK ECHO reply or
`bench` for 10 warm-ups and 1000 sequential echoes. No ping is needed.
For occasional triggers use `bench idle`. After 10 warm-ups, the CLI
waits a random 100-1000 ms before each of 100 timed requests. The wait
is excluded from the measurement. With 100 samples P99 is the second
largest observation. Repeat to assess rare outliers.
These commands leave the radio, peer selection and cooldown untouched.
The CLI times the entire request call, including tag generation and
reply validation. The measured frames have the same lengths as a fade
request and OK SENT. A timeout or error aborts the run without retries.
P95 and P99 use nearest rank. USB RTT excludes ESP-NOW and light output.

### Receivers

The breadboard uses station mode and the Athom receiver uses its maintenance
AP on channel 1. ESP-NOW traffic is unencrypted. Receivers filter groups
before queueing packets. The output task owns the light engine.

## Protocol

ADA packets have a four-byte header and a total size limit of 250 bytes.

| Bytes | Field |
|---|---|
| 0–1 | Packet ID, little-endian |
| 2 | Group ID |
| 3 | Command ID |

The controller uses PING, LIGHT_SET, LIGHT_FADE_TO and LIGHT_FADE_FROM_TO.
Only a matching positive PING response participates in discovery.

## Group Management

`groups::Membership` represents groups 1–255 using a
32-byte bitmap. Group-ID 0 addresses receivers regardless
of their group membership.

Group membership is stored in NVS (`receiver/groups`),
loaded during startup, and subsequently treated as read-only.

Irrelevant packets are discarded directly in the receive callback.

A configuration interface has not yet been implemented.

## Partition Table

The receiver uses a WLED-oriented partition table compatible
with 4 MiB flash devices.

| Partition |    Size |
| --------- | ------: |
| `nvs`     |  20 KiB |
| `otadata` |   8 KiB |
| `app0`    | 1.5 MiB |
| `app1`    | 1.5 MiB |
| `spiffs`  | 960 KiB |

The maximum application size is 1.5 MiB per OTA slot.

This layout accommodates the planned support for ESP32-C3-based
Athom WLED RGBW bulbs. Compatibility with their existing firmware
and bootloader has not yet been validated.

## Receiver Maintenance Mode

The receiver provides a standalone maintenance mode for firmware
updates and recovery.

It operates independently of the controller, external network
infrastructure, and computer applications.

### Activation

Power-cycle the receiver five times:

- Keep the first four power-on periods shorter than approximately
  three seconds.
- Leave the receiver powered on after the fifth power-on.
- Only power-on resets increment the persistent counter.

The counter is stored in NVS and reset after an uninterrupted
normal startup and the three-second power-cycle window.

The receiver starts a WPA2-protected Wi-Fi access point named
`ADA-Maintenance-XXXXXX` and provides an HTTP API at `192.168.4.1`.

NVS initialization or power-cycle registration failures also
trigger maintenance mode without automatically erasing NVS.

### HTTP API

| Method | Endpoint    | Description                               |
| ------ | ----------- | ----------------------------------------- |
| GET    | `/info`     | Device and firmware information           |
| POST   | `/update`   | Upload an application firmware binary     |
| POST   | `/rollback` | Invalidate current firmware and roll back |
| POST   | `/reboot`   | Restart the receiver                      |

### Usage

Connect to the receiver's maintenance access point before
executing the following commands.

Retrieve device information:

```sh
curl --fail-with-body http://192.168.4.1/info
```

Upload firmware:

```sh
curl --fail-with-body \
  -H 'Content-Type: application/octet-stream' \
  --data-binary @receiver/build/receiver.bin \
  http://192.168.4.1/update
```

Manually roll back:

```sh
curl --fail-with-body -X POST http://192.168.4.1/rollback
```

Restart:

```sh
curl --fail-with-body -X POST http://192.168.4.1/reboot
```

### Firmware Updates and Recovery

Firmware updates are written to the inactive OTA application
partition. The receiver automatically restarts after a
successful upload.

A newly installed firmware is confirmed after successful
initialization of either normal operation or deliberately
activated maintenance mode.

Firmware confirmation is skipped when maintenance mode is
entered due to a storage failure.

If an unconfirmed firmware restarts, a rollback-enabled
bootloader can automatically restore a previously bootable
application.

Manual rollback invalidates the currently running firmware.

An interrupted firmware upload leaves the active application
intact and allows subsequent upload attempts.

Rollback requires a compatible bootloader and another
bootable application.

## VS Code & Wokwi

Open `ada.code-workspace` and configure ESP-IDF and ESP-Clang locally.

The `.clangd` files associate each project with its corresponding
compilation database.

Build both projects before running the Wokwi simulation.
`diagram.json` and `wokwi.toml` define the combined simulation.

A Wokwi version supporting multiple microcontrollers is required.

## Development Status

- [x] ESP-NOW communication
- [x] GET PING / RESPONSE
- [x] Persistent group membership
- [x] Receive-side group filtering
- [x] OTA-compatible receiver partition table
- [x] Standalone receiver maintenance mode
- [x] Persistent power-cycle detection
- [x] HTTP firmware updates
- [x] Firmware confirmation
- [x] Automatic and manual rollback
- [x] Storage failure fallback
- [ ] Device types and hardware drivers
- [ ] OutputTask, GPTimer and fades
- [ ] SET, FADE, GET STATE / CONFIG / INFO
- [ ] Serial controller interface
- [ ] Device management and configuration
- [ ] Timeouts, retries and request matching
- [ ] Communication security
- [ ] System-wide time synchronization
- [ ] Live input processing
- [ ] Show scheduling and playback
- [ ] Computer application
- [ ] ESP32-C3 and Athom WLED migration

## Validation Status

Last updated: December 17, 2026.

### ESP-NOW and Group Management

Successfully tested on two physical ESP32-S3 devices:

- Broadcast PING and unicast RESPONSE
- NVS storage and loading of group membership
- Persistence across application flashing and power loss
- Group filtering, including Group-ID 0 and 255
- Startup with the custom partition table

### Maintenance and OTA

Successfully tested on ESP32-S3 using ESP-IDF 6.1.1:

- Normal startup
- Persistent power-cycle counter and counter reset
- Maintenance activation through five power-on events
- Standalone access point and HTTP API
- HTTP-triggered restart into normal operation
- OTA firmware upload and confirmation
- Manual rollback to a previous firmware
- Automatic rollback after restart before firmware confirmation
- Interrupted firmware upload and successful retry
- Maintenance fallback with a simulated NVS initialization failure
- Automatic rollback from an unconfirmed maintenance fallback

### Pending Validation

- ESP32-C3 compatibility
- WLED bootloader compatibility
- Bidirectional firmware migration between WLED and ADA
- Multi-receiver communication
- Latency and wireless load measurements
- Long-term reliability
