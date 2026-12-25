# P5.2.6.6 · Athom LB10-12W mit Migration in app1

Diese Inbetriebnahme gilt nur für die bereits untersuchte Birne.
Der vorhandene Bootloader und die Partitionstabelle bleiben erhalten.

| Slot | Offset | Größe | Image |
|---|---|---|---|
| app0 | 0x10000 | 0x180000 | bisher ada_athom_test, danach ada_athom_rx |
| app1 | 0x190000 | 0x180000 | ada_migration |

## 1. Lokal prüfen

Im Repository-Root im ESP-IDF-Terminal ausführen.

```sh
make check && make athom-c3
image=receiver/build-athom-c3/ada_athom_rx.bin
wc -c "$image"
esptool image-info "$image"
```

Erwartet werden 137 Tests, Projekt `ada_athom_rx`, ESP32-C3, 4 MB, DIO,
80 MHz, gültige Prüfsumme und gültiger Validierungshash. Die Anwendung
darf höchstens 1.572.864 Bytes belegen. Nur das neu gebaute App-Image
verwenden. Der frühere Build aus P5.2.6.5 hat denselben Projektnamen.

Der Receiver verwendet `migration/password.local.hpp` wie die Test-App.
Fehlt die Datei, die ursprüngliche lokale Kopie wiederherstellen.
Das Passwort und alle Images mit diesem Passwort privat halten.
Die Aktionsheader dienen der bewussten Auswahl einer Aktion. Wer Zugang
zum AP hat, kann die HTTP-Befehle ausführen.

## 2. Ausgangszustand kontrollieren

S3-Controller ausschalten. Mit dem bekannten Wartungs-AP der Birne verbinden.

```sh
base=http://192.168.4.1
curl -fsS --max-time 10 "$base/info"
```

Falls noch `ada_athom_test READY, next: ada_migration` gemeldet wird,
die Test-App über ihren eigenen Endpunkt verlassen.

```sh
curl -fsS --max-time 10 -H 'X-ADA-Action: return' -d '' "$base/test"
```

Nach dem erneuten Verbinden wieder `/info` abfragen. Vor dem Upload muss
die Migration in app1 laufen. Erwartet werden app1 mit `[running]`,
`Other OTA slot: app0`, die obigen Größen und Adressen sowie
`ada_athom_test` in app0. Bei Abweichungen hier anhalten.

## 3. Einmaliger Wechsel aus der Test-App

Der Upload ersetzt app0. Ein abgebrochener Schreibvorgang kann die
Test-App in app0 unbrauchbar machen. Die Versorgung während der
Übertragung stabil halten. Bei Timeout vor jeder weiteren Aktion erst
den laufenden Slot prüfen. Kein automatischer Wiederholungsversuch.

```sh
curl -fS --max-time 180 -H 'X-ADA-Action: overwrite-other-slot' \
  -H 'Content-Type: application/octet-stream' \
  --data-binary @"$image" "$base/update"
```

Nach dem Neustart wieder mit dem AP verbinden.

```sh
curl -fsS --max-time 10 "$base/info"
```

Die Birne soll dunkel bleiben. Die erwartete Antwort lautet wie folgt.

```text
ada_athom_rx READY, next: ada_migration, radio: off
```

`radio: off` bezieht sich auf ESP-NOW. Der Wartungs-AP ist aktiv.
Bei `LOCKED` keine Lichtbefehle senden. Die Antwort festhalten.
Bei `next: unknown` ist die Rückkehr nicht bestätigt.

## 4. Rückkehr nachweisen

Nur bei der erwarteten READY-Antwort den Rückweg prüfen.

```sh
curl -fsS --max-time 10 -H 'X-ADA-Action: return-to-migration' \
  -d '' "$base/return"
```

Erneut mit dem AP verbinden und `/info` abrufen. Nun muss app1 mit
`ada_migration` laufen und app0 das Projekt `ada_athom_rx` enthalten.
Damit ist der Test beendet. Für P5.2.6.7 in der Migration bleiben.

## Bootverhalten und Grenzen

Vor der Initialisierung der Ausgänge prüft der Receiver beide Slots und
den Projektnamen der Migration. Das ESP-IDF validiert beim Setzen der
Boot-Partition das Image in app1. Anschließend prüft der Receiver die
Boot-Auswahl erneut. Er schreibt dabei OTA-Metadaten. Beide App-Images
bleiben unverändert. Ist der Rückweg bestätigt und die Initialisierung
des AP oder HTTP-Servers schlägt fehl, fordert der Receiver einen
Neustart an. Bei unbekannter Boot-Auswahl wird keine Neustartschleife
ausgelöst. Vor der ersten erfolgreichen Auswahl von app1 gibt es keine
garantierte Rückkehr. Das Rollback-Verhalten des installierten
Bootloaders ist nicht nachgewiesen.

Der Athom-Receiver bietet keinen Upload an. Seine Route `POST /return`
startet die ausgewählte Migration. Auf der Migration hat dieselbe Route
eine andere Bedeutung. Dort startet `boot-other-slot` das bereits
vorhandene Image in app0 ohne Upload. Vor jedem Wechsel `/info` prüfen.

Erst für den späteren Lichttest startet `POST /start` mit leerem Body und
dem Aktionsheader `X-ADA-Action: start-receiver` den regulären Empfänger
einmalig. Der AP bleibt auf Kanal 1 aktiv. ESP-NOW nutzt seine
AP-Schnittstelle. SET und Fade können dann dauerhaft Licht einschalten.
Eine unterbrochene HTTP-Verbindung schaltet den Empfänger nicht ab.
Ein Neustart nach bestätigter Boot-Auswahl führt wieder zu app1.

Die beiden Breadboard-Varianten behalten ihren bisherigen Startpfad
einschließlich der Erkennung mehrerer Einschaltvorgänge.
