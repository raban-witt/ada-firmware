# ADA · Migration auf dem ESP32-C3

Die App startet den Wartungs-AP und HTTP-Server. Sie initialisiert weder LEDC
noch ESP-NOW, nutzt keinen Einschaltzähler und schreibt keine Lampenprofile.
Der elektrische Zustand der Pins beim Booten hängt weiterhin vom Board ab.

## Build auf dem Mac

Im ESP-IDF-Terminal im ADA-Projektverzeichnis ausführen.

```sh
make migration-c3
make check
```

Der erste Befehl erzeugt ein lokales, zufälliges WPA2-Passwort in
`migration/password.local.hpp` und zeigt die Größe der App in Bytes an.
Das Passwort bleibt auch bei einem neuen Build erhalten. Die Datei und die
fertige Firmware vertraulich behandeln. Das Passwort ist im Image enthalten.
Der zweite Befehl prüft die bisherigen Builds einschließlich des Receivers.
Die Migration ist bewusst ein separates Build-Ziel.

## Vor dem Wechsel von WLED

* WLED-Konfiguration und Presets sichern. Das sichert den Usermod nicht.
* Die lokale Build-Partitionstabelle ist keine Messung der Lampe. Die im
  Gerät vorhandenen Partitionen und der Bootloader bleiben bei App-OTA
  bestehen. Die App muss in den freien OTA-Slot passen.
* Vor dem ersten Upload die Imagegröße, die verfügbare Evidenz zur
  Partitionierung und den Wiederherstellungsweg prüfen. Wenn die neue App
  nicht bootet oder das WLAN ausfällt, ist keine Rückkehr über HTTP möglich.
  Ein automatischer Rollback ist mit unbekanntem Bootloader ungewiss.
* Nur die App `migration/build/ada_migration.bin` kommt für einen WLED-Upload
  infrage. Keine Bootloader-, Partitions- oder zusammengeführten Images hochladen.
  Kein serielles Flashen an der netzbetriebenen Lampe.

## Nach erfolgreichem Start

Mit `ADA-Maintenance-XXXXXX` verbinden. Das Passwort steht zwischen den
Anführungszeichen in der lokalen Headerdatei. Der AP erlaubt einen Client.
Die HTTP-Endpunkte haben keine eigene Anmeldung. Die Aktionsheader dienen
als Schutz gegen versehentliche Aufrufe. Das Gerät nur lokal benutzen.

Zuerst über die Gateway-Adresse des neuen AP die Übersicht abrufen.
Hier wird die Standardadresse des ESP-IDF-AP verwendet.

```sh
curl -fsS --max-time 10 http://192.168.4.1/info
```

Die Ausgabe zeigt die per Flash-ID ermittelte Größe und die vom ESP-IDF
erkannten Partitionen. Typ, Subtyp und Offset sind hexadezimal, Größen in
Bytes. Der laufende Slot ist markiert. Projektname, Version und IDF-Version
stammen aus App-Metadaten. Ein Name allein beweist keine Bootfähigkeit.

Bei genau zwei OTA-Slots und laufendem OTA-Image kann der andere,
unverschlüsselte App-Slot lokal gesichert werden. Prüfe zuerst, welcher Slot
das ist. Das folgende Beispiel legt auf dem Mac ein neues privates Verzeichnis
an und liest den Slot zweimal. Enthalten sein können Zugangsdaten.

```sh
(
  set -eu
  umask 077
  dir=$(mktemp -d "$HOME/ADA-backup.XXXXXXXX")
  echo "$dir"
  for copy in 1 2; do
    curl -fsS --max-time 180 -H 'X-ADA-Action: backup' \
      http://192.168.4.1/backup -o "$dir/slot-$copy.bin"
  done
  cmp "$dir/slot-1.bin" "$dir/slot-2.bin"
  wc -c "$dir/slot-1.bin"
  shasum -a 256 "$dir/slot-1.bin"
)
```

Die Bytezahl muss mit der Größe des anderen Slots in `/info` übereinstimmen.
Der Dump enthält den gesamten App-Slot einschließlich Auffüllbytes. Er ist
kein geprüftes OTA-Image und enthält weder Bootloader noch Partitionstabelle,
NVS oder Dateisystem. Die Sicherung ist erst nach dem ersten Start möglich.

## Rückkehr oder späteres Update

Nur bei eindeutig identifiziertem anderem Slot ausführen. Die folgenden
Optionen sind Alternativen. Es gibt keinen automatischen Wechsel per Timer.

* **Rückkehr** wählt den anderen Slot über die Imageprüfung von ESP-IDF und
  startet neu. Die Migration bleibt dabei auf dem Gerät. Wenn bereits ein
  Upload gestartet wurde, kann der andere Slot überschrieben sein.

```sh
curl -fsS -X POST -H 'X-ADA-Action: boot-other-slot' \
  http://192.168.4.1/return
```

* **Update** nutzt den bestehenden ADA-Upload. Dieser Schritt kann WLED schon
  beim Beginn des Schreibens löschen, selbst wenn der Upload später abbricht.
  Erst nach gesicherter Rückkehrstrategie und mit einer für diese Lampe
  geprüften Firmware verwenden. Das bisherige Breadboard-Image ist ungeeignet.
  Vor dem Schreiben wird die Migration bei ausstehender Prüfung bestätigt.

```sh
curl -fsS -H 'X-ADA-Action: overwrite-other-slot' \
  -H 'Content-Type: application/octet-stream' --data-binary @GEPRUEFTE-APP.bin \
  http://192.168.4.1/update
```

Nach dem Wechsel gelten die WLAN-Einstellungen der neu gestarteten Firmware.
