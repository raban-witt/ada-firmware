# ADA

An ESP-NOW-based distributed control system consisting of a central
controller and multiple receivers for controlling various types of devices.

## Development Environment

- ESP-IDF 6.1.1, C++, FreeRTOS
- ESP32-S3 N16R8 (16 MiB flash, 8 MiB PSRAM)
- VS Code, clangd, Wokwi
- ESP32-C3 as a future target platform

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

During normal operation:

- ESP-NOW in station mode on channel 1
- Maximum packet size: 250 bytes
- Task-based packet processing using type-safe FreeRTOS queues
- Transmission synchronization through task notifications
- Controller: ApplicationTask and SendTask
- Receiver: ApplicationTask with receive-side group filtering
- Unencrypted ESP-NOW communication

The receiver additionally supports a standalone maintenance mode
for firmware updates and recovery.

## Protocol

Three-byte binary packet header:

| Byte | Bits 7–4         | Bits 3–0    |
| ---- | ---------------- | ----------- |
| 0    | Packet-ID        | Packet-Type |
| 1    | Group-ID (8 bit) |             |
| 2    | Device-Type      | Subtype     |

Packet types: `GET`, `SET`, `FADE`, `RESPONSE`.

Currently, GET PING and its corresponding RESPONSE are implemented.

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
