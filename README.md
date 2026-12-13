# ADA

ESP-NOW-basiertes, verteiltes Steuerungssystem mit einem zentralen Controller und mehreren Receivern zur Steuerung unterschiedlicher Geräte.

## Entwicklungsumgebung

- ESP-IDF 6.1.1, C++, FreeRTOS
- ESP32-S3 N16R8 (16 MiB Flash, 8 MiB PSRAM)
- VS Code, clangd, Wokwi
- ESP32-C3 als zukünftige Zielplattform

## Projektstruktur

```text
ada/
├── components/
│   ├── esp_raii/    # FreeRTOS-Ressourcen
│   ├── espnow/      # ESP-NOW-Kommunikation
│   ├── groups/      # Persistente Gruppenmitgliedschaften
│   └── protocol/    # Binäres Kommunikationsprotokoll
├── controller/
└── receiver/
```

Controller und Receiver sind eigenständige ESP-IDF-Projekte mit gemeinsamen Komponenten und getrennten Build- und SDK-Konfigurationen.

## Build & Flash

Aus dem Repository-Root im ESP-IDF-Terminal:

```sh
idf.py -C receiver build
idf.py -C controller build

idf.py -C receiver -p PORT flash monitor
idf.py -C controller -p PORT flash monitor
```

Nur die Anwendung aktualisieren, ohne die Partitionstabelle zu überschreiben:

```sh
idf.py -C receiver -p PORT app-flash monitor
```

Konfigurationsänderungen mit `idf.py -C <project> save-defconfig` in den jeweiligen `sdkconfig.defaults` sichern.

## Architektur

- ESP-NOW im Station-Modus auf Kanal 1
- Maximale Paketgröße: 250 Bytes
- Task-basierte Paketverarbeitung mit typsicheren FreeRTOS-Queues
- Sendesynchronisation über Task-Notifications
- Controller: ApplicationTask und SendTask
- Receiver: ApplicationTask mit vorgelagerter Gruppenfilterung
- Kommunikation derzeit unverschlüsselt

## Protokoll

Binärer Header mit drei Bytes:

| Byte | Bits 7–4         | Bits 3–0    |
| ---- | ---------------- | ----------- |
| 0    | Packet-ID        | Packet-Type |
| 1    | Group-ID (8 Bit) |             |
| 2    | Device-Type      | Subtype     |

Pakettypen: `GET`, `SET`, `FADE`, `RESPONSE`.

Derzeit sind GET PING und die entsprechende RESPONSE implementiert.

## Gruppenverwaltung

`groups::Membership` verwaltet die Gruppen 1–255 in einem 32-Byte-Array. Group-ID 0 kennzeichnet Pakete ohne Gruppenbeschränkung.

Die Mitgliedschaften werden im NVS (`receiver/groups`) gespeichert, beim Start geladen und anschließend ausschließlich gelesen. Nicht relevante Pakete werden bereits im Empfangs-Callback verworfen.

Eine Konfigurationsschnittstelle ist noch nicht implementiert.

## Partitionierung & OTA

Der Receiver verwendet eine an WLED orientierte, 4-MiB-kompatible Partitionstabelle:

| Partition |   Größe |
| --------- | ------: |
| `nvs`     |  20 KiB |
| `otadata` |   8 KiB |
| `app0`    | 1,5 MiB |
| `app1`    | 1,5 MiB |
| `spiffs`  | 960 KiB |

Das Firmware-Größenlimit berücksichtigt die geplante Unterstützung von ESP32-C3-basierten Athom-WLED-RGBW-Lampen.

OTA-fähige Partitionierung ist vorhanden. OTA, Recovery und Rollback sind noch nicht implementiert.

## VS Code & Wokwi

`ada.code-workspace` öffnen und ESP-IDF sowie ESP-Clang lokal konfigurieren. `.clangd` ordnet die Build-Datenbanken den jeweiligen Projekten zu.

Für Wokwi zunächst beide Projekte bauen. `diagram.json` und `wokwi.toml` konfigurieren die gemeinsame Simulation. Eine Wokwi-Version mit Multi-MCU-Unterstützung ist erforderlich.

## Entwicklungsstand

- [x] ESP-NOW-Kommunikation
- [x] GET PING / RESPONSE
- [x] Persistente Gruppenmitgliedschaften
- [x] Gruppenfilterung
- [x] OTA-fähige Receiver-Partitionierung
- [ ] OTA, Recovery und Rollback
- [ ] Gerätetypen und Hardwaretreiber
- [ ] OutputTask, GPTimer und Fades
- [ ] SET, FADE, GET STATE / CONFIG / INFO
- [ ] Serielle Controller-Schnittstelle
- [ ] Geräteverwaltung und Konfiguration
- [ ] Timeouts, Retries und Request-Matching
- [ ] Kommunikationssicherheit
- [ ] ESP32-C3 und Athom-WLED-Migration

## Prüfstatus

Stand: 13. Dezember 2026.

Auf zwei physischen ESP32-S3 erfolgreich getestet:

- Broadcast-PING und Unicast-RESPONSE
- NVS-Speicherung und Laden von Gruppenmitgliedschaften
- Persistenz nach App-Flash und Stromunterbrechung
- Gruppenfilterung einschließlich Group-ID 0 und 255
- Start mit benutzerdefinierter Partitionstabelle

OTA-, Mehrgeräte-, Last- und Langzeittests stehen aus.
