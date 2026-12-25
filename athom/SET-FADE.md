# P5.2.6.7 · SET und Fades über den S3

Für den Test bleibt auf der LB10-12W der Receiver aus P5.2.6.6 in app0.
In app1 läuft zunächst die Migration. Nur der S3 erhält ein neues Image.
Alle anderen Controller und Empfänger ausschalten.

## 1. S3 vorbereiten

```sh
make check
make flash-controller-athom
make monitor-controller-athom
```

Der Flash-Befehl verwendet die bekannten Controller-Einstellungen und
prüft die MAC-Adresse. Das Testprogramm startet ohne Funkkommando.
Im Monitor erscheint `Ready. Type ping, fade, cut or to, then Enter.`
Bei abweichender Meldung die Birne in der Migration lassen.

Das normale Controller-Image sendet beim Neustart automatisch ein
dauerhaftes rotes SET mit Helligkeit 8192. Dieses Image erst wieder
flashen, wenn die Birne zurück in der Migration ist.

## 2. Receiver ohne Upload starten

In einem zweiten Terminal am Wartungs-AP prüfen.

```sh
base=http://192.168.4.1
curl -fsS --max-time 10 "$base/info"
```

Nur bei app1 `ada_migration [running]` und app0 `ada_athom_rx` den
vorhandenen Receiver für einen Start auswählen.

```sh
curl -fsS --max-time 10 -H 'X-ADA-Action: boot-other-slot' -d '' "$base/return"
```

Nach dem erneuten Verbinden mit dem AP nochmals `/info` abfragen. Nur bei
`ada_athom_rx READY, next: ada_migration, radio: off` und dunkler Birne
fortfahren.

```sh
curl -fsS --max-time 10 -H 'X-ADA-Action: start-receiver' -d '' "$base/start"
```

Erwartet wird `ada_athom_rx RUNNING, next: ada_migration, radio: on`.
Der AP bleibt aktiv. Bei unerwartetem Licht den Test abbrechen und die
Versorgung der Birne ausschalten. Der Receiver selbst akzeptiert jetzt
auch andere gültige Funkbefehle ohne automatische Zeitbegrenzung.

## 3. Funkstrecke und Licht prüfen

Im S3-Monitor jeweils eine Zeile in Kleinbuchstaben eingeben und mit
Enter abschicken. Die Eingabe wird eventuell nicht angezeigt.

1. `ping` sendet einen Broadcast und sammelt etwa 600 ms lang Antworten.
   Bei keiner oder mehreren erkannten Quellen bleiben Lichtbefehle gesperrt.
   Die sechs Hexziffern hinter `PING OK` müssen mit dem Ende des Namens
   `ADA-Maintenance-XXXXXX` übereinstimmen. Sonst abbrechen.
2. `fade` sendet ein LIGHT_FADE_FROM_TO an diese MAC-Adresse. Erwartet
   wird ein schwacher roter Impuls mit linearem Ausblenden über 500 ms.
3. `cut` startet denselben Fade und sendet nach etwa 150 ms LIGHT_SET auf
   aus. Der Impuls soll deutlich früher und abrupt enden.
4. `to` startet denselben Fade und sendet nach etwa 150 ms LIGHT_FADE_TO
   auf aus mit 150 ms Dauer. Erwartet wird ein verkürztes Ausblenden.

Zwischen den Lichtbefehlen mindestens drei Sekunden warten und jedes
Ergebnis einzeln beurteilen. Keine Schleife. Die 32 von 8192 PWM-Takten
am Anfang entsprechen dem Tastgrad aus der Test-App. Der erste Fade
enthält sein eigenes dunkles Endziel. Verlorene Folgepakete können
deshalb wie ein normaler 500-ms-Fade aussehen. Eine Sendebestätigung
belegt keine optische Ausführung. Bei unklarem Verlauf die Helligkeit
nicht erhöhen. Optional mit Zeitlupenvideo vergleichen.

## 4. Zurück zur Migration

```sh
curl -fsS --max-time 10 -H 'X-ADA-Action: return-to-migration' -d '' "$base/return"
```

Nach dem erneuten Verbinden mit dem AP über `/info` app1 als laufende
Migration bestätigen. Erst danach bei Bedarf den Monitor schließen
(Ctrl+]) und mit `make flash-controller` das normale S3-Image herstellen.
