# ADA · LB10-12W · P5.2.6.4a

Dieses eigenständige ESP32-C3-Projekt dient der Inbetriebnahme. Die
Test-App und der reguläre Receiver verwenden dieselbe Pinbelegung.
Das Projekt verwendet den ADA-PWM-Treiber und das bestehende Wartungs-WLAN.
Es gibt keine automatische Lichtsequenz und keinen Upload-Endpunkt im Test.

## P5.2.6.4b · Ausgabeprofil für den Receiver

[Referenzprofil und spätere Leistungsmessung](OUTPUT.md)

Die Test-App verwendet nun 13 Bit und denselben maximalen Tastgrad wie in 4a.
Für die Änderung des Profils in 4b ist kein Upload erforderlich.

## P5.2.6.5 · Separater Receiver-Build

`make receiver-athom-c3` baut den regulären ESP32-C3-Receiver mit dem
Referenzprofil in `receiver/build-athom-c3/ada_athom_rx.bin`. Das Ziel
ist in `make check` enthalten und zeigt die Dateigröße separat an.
`make size` bleibt für die drei bisherigen Images vergleichbar.

**Dieses Receiver-Image in P5.2.6.5 noch nicht hochladen.**
Es verarbeitet echte SET- und Fade-Befehle ohne Impulsabschaltung.
Das Wartungspasswort ist noch ein Platzhalter. Die Integration von
Wartungszugang und Rückkehr zur Migration folgt in P5.2.6.6.

Die folgenden Schritte gelten ausschließlich für die Test-App aus 4a.

## 1. Bauen und prüfen

Im ESP-IDF-Terminal im ADA-Projektverzeichnis ausführen.

```sh
make athom-c3
make check
esptool image-info athom/build/ada_athom_test.bin
```

Der Build verwendet das bestehende lokale Passwort aus
`migration/password.local.hpp`. Bei fehlender Datei das bisherige Passwort
wiederherstellen. Die Binärdatei enthält das Passwort und bleibt privat.
Erwartet werden 131 registrierte Tests, davon sechs für den Kanalwechsel.
Im Image-Report Projekt `ada_athom_test`, ESP32-C3, korrekte Prüfsumme und
gültigen Hash prüfen. Die Datei darf höchstens 1.572.864 Bytes groß sein.

## 2. Slot prüfen und bewusst wechseln

Die zwei geprüften WLED-Kopien extern behalten. Mit dem Wartungs-AP verbinden.
Sicherstellen, dass die Birne vor Ort jederzeit abgeschaltet werden kann.

```sh
curl -fsS --max-time 10 http://192.168.4.1/info
```

Nur für die untersuchte Birne mit laufender `ada_migration` in app1
(0x190000) und WLED in app0 (0x10000), beide je 0x180000 Bytes.
Bei Abweichungen abbrechen. Die nächste Aktion überschreibt app0 bereits beim
Schreiben. Die WLED-Kopien sind kein vollständiges Flash-Backup.
Vor dem ersten erfolgreichen Start der Test-App gibt es keine garantierte
automatische Rückkehr. Während der Übertragung die Versorgung nicht trennen.

```sh
curl -fS --max-time 180 -H 'X-ADA-Action: overwrite-other-slot' \
  -H 'Content-Type: application/octet-stream' \
  --data-binary @athom/build/ada_athom_test.bin http://192.168.4.1/update
```

Nach dem Neustart erneut mit demselben AP verbinden und den Status prüfen.

```sh
curl -fsS --max-time 10 http://192.168.4.1/info
```

Erwartet wird `ada_athom_test READY, next: ada_migration, radio: on`.
Die Test-App prüft die Adressen und die App-Kennung, wählt vor dem WLAN-Start
app1 für den nächsten Boot und liest die Bootauswahl zurück. Erst danach
sind Impulse möglich. Bei LOCKED oder einer unerwarteten Antwort keine
Tests senden. Bei radio: off sind nur die lokalen Kanaltests verfügbar.
Der SoftAP darf nur einem vertrauenswürdigen Client zugänglich sein.
Die Aktionsheader sind keine Benutzerauthentifizierung.

## 3. Einzelausgänge prüfen

Die Zuordnung folgt dem Einzelkanaltest an der vorhandenen LB10-12W.
Voraussetzung ist nicht invertierte PWM (Low = aus) auf allen fünf Kanälen.
Beim ersten Test initialisiert der Treiber alle fünf Ausgänge mit Duty 0.
Ein dunkler Start ohne LEDC beweist die Polarität nicht. Bei unbekannter
oder invertierter Ansteuerung vor Lichttests die Zuordnung mit Athom klären.

Jeden Befehl einzeln ausführen und die Beobachtung notieren. Keine Schleife.
Jeweils mindestens zwei Sekunden nach dem Ende des Impulses warten.
Nur bei erwarteter Farbe und anschließender Dunkelheit fortfahren.
Bei unerwarteter Helligkeit, mehreren aktiven Kanälen oder Dauerlicht
die Versorgung ausschalten. Bei ausbleibendem Licht den Duty nicht erhöhen.

```sh
pulse() {
  curl -sS --max-time 30 -X POST -H "X-ADA-Action: $1" \
    -d '' http://192.168.4.1/test
}
```

| Befehl | GPIO | Erwartung | Beobachtung |
|---|---:|---|---|
| `pulse red` | 6 | Rot | |
| `pulse green` | 7 | Grün | |
| `pulse blue` | 5 | Blau | |
| `pulse white3` | 3 | Kälteres Weiß, 6500-K-Endpunkt im Code | |
| `pulse white4` | 4 | Wärmeres Weiß, 3000-K-Endpunkt im Code | |

Der Weißvergleich bestätigt nur die Richtung. Die tatsächliche Farbtemperatur
lässt sich so nicht messen. Bei vertauschten Weißkanälen Zuordnung im
Athom-Profil korrigieren. Das Breadboard-Profil bleibt unverändert.

Der Test erlaubt genau einen von fünf PWM-Werten ungleich null, höchstens
32 von 8192 Takten (ca. 0,39 % bei rund 9,766 kHz). Nach ca. 500 ms schreibt er
Nullen. Ein zusätzlicher Softwaretimer fordert nach einer Sekunde einen
Neustart an, falls die Abschaltung hängt. Das ist keine elektrische
Schutzeinrichtung. Die Begrenzung ist ein Testwert, keine Herstellerfreigabe
für Dauerlast. Keine Mischlast und keine Ermittlung einer Belastungsgrenze.

## 4. Funkstrecke

Nur nach erfolgreichem Rot-Test. Andere Receiver ausschalten, weil der
vorhandene S3-Test an alle sendet. S3 mit Controller-Firmware bereithalten.

```sh
pulse radio
```

Innerhalb von 20 Sekunden den S3-Controller neu starten. Der HTTP-Aufruf
wartet währenddessen. Der Empfänger verwendet ESP-NOW am SoftAP auf Kanal 1.
Er akzeptiert genau PING 0xABCD und danach den bekannten roten LIGHT_SET
0xABCE vom selben Absender. Die Pakethelligkeit wird nicht übernommen.
Pro Aufruf ist maximal ein begrenzter Rotimpuls möglich. Alte Pakete,
abweichende Befehle oder ein Timeout führen zu keinem Impuls.
Die Paketfolge ist unverschlüsselt und dient nur dem lokalen Test.
Ein Abbruch von curl widerruft ein bereits gestartetes Zeitfenster nicht.

Hinweg über sichtbaren Impuls und HTTP-Antwort prüfen. Für den Rückweg
im Controller-Log zusätzlich auf `Response received (ID: 43981, status: 0xF0)`
achten. Das prüft noch keinen regulären Receiver-Dauerbetrieb.

## 5. Zur Migration zurückkehren

Nach READY genügt ein Neustart, z. B. mit folgendem Befehl.

```sh
pulse return
```

Anschließend neu verbinden und `/info` überprüfen. Es soll wieder
`ada_migration` in app1 laufen. Den Test bei Bedarf aus der Migration mit
`POST /return` und dem Header `X-ADA-Action: boot-other-slot` erneut starten,
aber nur wenn app0 laut Übersicht weiterhin `ada_athom_test` enthält.
