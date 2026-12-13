# ADA – zwei ESP-IDF-Projekte

Vorgesehene Umgebung: ESP-IDF 6.1.1, ESP32-S3 für beide Projekte. Kein CMakeLists.txt im Repository-Root erforderlich.

## Build

In einem ESP-IDF-Terminal mit aktivierter Toolchain aus dem Repository-Root:

```sh
idf.py -C receiver build
idf.py -C controller build
```

Die Projekte erzeugen getrennte Build-Verzeichnisse. Der Controller ist nur ein Gerüst; der Receiver enthält weiterhin den ursprünglichen Blinky auf GPIO4. Keine ESP-NOW-Kommunikation implementiert.

Das bisherige receiver/sdkconfig ist erhalten. Die neuen sdkconfig.defaults enthalten nur Target und Flashgröße (2 MB, wie im Original). Bitte mit `idf.py -C receiver save-defconfig` die tatsächlich benötigten Konfigurationsabweichungen sichern und prüfen, bevor sdkconfig gelöscht wird. Die Defaults werden beim Erzeugen einer neuen sdkconfig angewendet. MINIMAL_BUILD ist optional; bei fehlenden benötigten Komponenten die Abhängigkeiten ergänzen oder die Option entfernen.

## VS Code

`ada.code-workspace` öffnen. ESP-IDF-Version und ESP-Clang lokal über die ESP-IDF-Erweiterung auswählen; in den mitgelieferten Einstellungen gibt es keine maschinenspezifischen Pfade. Falls die Erweiterung beim Konfigurieren für ESP-Clang wieder ein globales `--compile-commands-dir=...` einträgt, dieses Argument entfernen. `.clangd` wählt pro Dateipfad die Build-Datenbank aus. Gemeinsame Dateien werden in der Receiver-Konfiguration analysiert; bei abweichenden Konfigurationen im jeweils anderen Build erneut prüfen. Beide Projekte zuerst bauen oder reconfigure ausführen. Für Wokwi den Repository-Root ggf. in einem separaten VS-Code-Fenster öffnen.

## Wokwi

Beide Firmware-Builds zuerst ausführen. Wokwi für VS Code ab Version 5.0 mit Unterstützung mehrerer Boards erforderlich. Die Part-IDs aus diagram.json stimmen mit den beiden MCU-Einträgen überein. Kein Test der Simulation oder ESP-NOW-Kommunikation durchgeführt.

## Gruppenverwaltung

Aktive und gespeicherte, erst nach Neustart aktive Mitgliedschaften werden getrennt gehalten. Join/Leave/Clear arbeiten auf der zuletzt erfolgreich gespeicherten Konfiguration. ForEach/accepts bleiben auf der aktiven Konfiguration. Änderungen müssen vom Aufrufer serialisiert werden. Vor dem Aufruf von GroupMembershipManager::Init() muss die Anwendung die NVS-Partition mit nvs_flash_init() initialisieren. Der Blinky verwendet den Manager noch nicht. NVS-Namespace und Blobformat wurden bewusst beibehalten; eine spätere stabile byteweise Serialisierung würde eine Migrationsentscheidung erfordern.

## Prüfstatus

Statische Prüfung und Host-Test der Gruppenlogik mit simuliertem Storage; kein echter ESP-IDF-Build, Flashen, VS-Code- oder Wokwi-Lauf in der Prüfumgebung möglich.
