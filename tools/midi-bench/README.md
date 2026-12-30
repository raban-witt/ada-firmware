# ADA · P7.0e · MIDI-Latenz

Der S3 misst pro Impuls vom Aufruf von `tud_midi_packet_write` bis zur Rückkehr
von `UsbMidi::Read()` mit der erwarteten Note. Das ist eine Rundreise mit einer
Uhr. Weder der Startbefehl des Mac noch der Rücktransport des Ergebnisses
gehören zur Messdauer. Der S3 sendet keine Lichtbefehle und startet kein WLAN.
Die Birne kann ausgeschaltet bleiben.

## Einmalig vorbereiten

Im ADA-Repository auf dem Mac mit ESP-IDF-Shell, Apple Command Line Tools,
macOS 11 oder neuer und dem Stand P7.0d.5 arbeiten. Die Datei Makefile.local
muss CONTROLLER_PORT (UART-Adapter) und CONTROLLER_MAC enthalten. UART-Monitor
vor dem Flashen schließen. Für die Messung den nativen USB-Port verbinden.
Du kannst das Kabel nach dem Flashen umstecken. Im Live-Set eine Arbeitskopie
verwenden, vor A Live und andere MIDI-Router schließen.

```bash
b=./tools/midi-bench/bench
"$b" test
"$b" flash
"$b" list
```

`test` prüft das gemeinsame Protokoll und baut auf dem Mac das CoreMIDI-Programm.
`build` erstellt optional nur die Benchmark-Firmware. `flash` baut selbst und
flasht nach dem bestehenden MAC-Check nur die App. Dafür werden die Projektdateien
in ein frisches Unterverzeichnis von tools/midi-bench/build/work kopiert.
Nur dort wird main.cpp ersetzt. Das Board läuft bis zum Zurückflashen als
Messgerät. Die MAC-Prüfung verwendet das bereits vorhandene tools/check_board.py.
Die Messsoftware selbst ist C++ und Bash.

`list` muss einen Eingang und Ausgang desselben ADA-Geräts zeigen. Bei mehr als
einem Treffer nur einen Controller anschließen. Falls der Gerätename anders ist,
einen eindeutigen Ausschnitt aus der Ausgabe wählen, z. B.
`export ADA_MIDI_NAME='ADA Controller'`. Die Suche unterscheidet Groß- und
Kleinschreibung. Nur das vorgesehene Testgerät auswählen.

## A · CoreMIDI-Echo

```bash
"$b" A 5
"$b" A
```

Das Mac-Programm antwortet im CoreMIDI-Empfangs-Callback. Keine virtuelle
MIDI-Verbindung einrichten. Für den kurzen Test sind 5/5 Antworten zu erwarten.
Erst dann 500 messen. Alle Läufe haben zusätzlich zehn Aufwärmimpulse.

## B · Live-Durchleitung

1. Live öffnen. In der Arbeitskopie 44,1 kHz und 128 Samples wählen. Quantisierung
   global auf None. Andere MIDI-Router, Clock Sync und die Computer-MIDI-Tastatur
   ausschalten. SFX und Atmosphären stoppen, Audioausgabe vorsichtshalber leise.
2. Unter Einstellungen → Tempo & MIDI für ADA Controller den Eingang Track
   einschalten, Remote und Sync ausschalten. Am Ausgang Track einschalten,
   Sync und Remote ausschalten.
3. Neue, leere MIDI-Spur ohne Instrument oder Effekt anlegen. MIDI From =
   ADA Controller, darunter **Ch. 16**. Monitor = **In**. MIDI To =
   ADA Controller, darunter **Ch. 14**. Keine weiteren Spuren mit Monitor In
   auf diesem Eingang. ADA Signals für die Basismessung auf No Output stellen.
4. Transport für B und C laufen lassen. Keine Clips manuell starten.

```bash
"$b" B 5
"$b" B
```

Der S3 akzeptiert für B nur den Rückweg auf Kanal 14. Damit kann das reine
Echo von A kein B-Ergebnis vortäuschen. Die Testspur danach löschen oder
Monitor auf Off stellen und MIDI To auf No Output setzen.

## C · Live-Clip-Start

1. Für den ADA-Eingang Track aus und Remote an. Am Ausgang Track an lassen.
   Die Testspur B muss deaktiviert sein. ADA Cues wie bisher an ADA Controller
   Ch. 2 senden, ADA Prepare an Ch. 3. Max-Device aktiv, Editor geschlossen.
   Für alle C-Läufe die übrigen Einstellungen gleich lassen.
2. Zwei einzelne Clips auf ADA Cues verwenden. 01 Warmweiß enthält Note 60
   (C3), 02 Blau Fade Note 61 (C♯3), jeweils eine Note ab 1.1.1 mit Velocity
   über null. Keine Clip- oder Szenen-Follow-Action, Loop aus, Launch-Modus
   Trigger, Launch-Quantisierung None bzw. Global bei globalem None.
3. Cmd+M. Den **Startknopf des ersten Clips** anklicken. Ins Terminal wechseln
   und `"$b" learn1` ausführen. In Live muss Kanal 16, Note 96 (C6) stehen.
   Zweiten Clip-Start anklicken, `"$b" learn2` ausführen. Erwartet wird
   Kanal 16, Note 97 (C♯6). Keine Szene und keine Notenspanne zuweisen.
   Diese zwei Befehle senden jeweils eine einzelne Lernnote ohne Messbericht.
4. Cmd+M beendet das Mapping. Alle Clips stoppen, Transport starten.
   Während der Messung weder andere Cues auslösen noch Settings ändern.

```bash
"$b" C128 5
"$b" C128
# Jetzt in Live 256 Samples einstellen, Audio-Engine kurz stabilisieren lassen.
"$b" C256
# Jetzt in Live 512 Samples einstellen.
"$b" C512
"$b" report
```

Die Modusnamen sind Beschriftungen. Das Skript kann Lives tatsächliche
Puffergröße nicht prüfen oder ändern. Bei C wechseln die beiden Clips
automatisch. Die MIDI-Meldungen für Prepare werden vom S3 ignoriert.
Ein zusätzlicher Kontrolllauf mit ausgeschaltetem Max-Device und identischer
Puffergröße ist optional. Bei einer Änderung der Blockgröße B nur mit dem
C-Lauf derselben Blockgröße vergleichen.

## Ergebnisse und Interpretation

Pro Lauf ca. zwei Minuten. Die CSV-Dateien liegen unter
`tools/midi-bench/build/results/`. `report` fasst auch ältere und kurze
Dateien einzeln zusammen. Optional Dateipfade relativ zum Repository angeben.
Nur abgeschlossene 500er-Läufe vergleichen. Abgebrochene CSV-Dateien können
Teilergebnisse enthalten. Für die gemeinsame Auswertung genügen zunächst
die fünf Konsolensummen mit Modus und tatsächlicher Puffergröße.

- A enthält beide USB-Wege, TinyUSB, Aufwecken des S3-Tasks und CoreMIDI-Echo.
- B ersetzt das Echo durch Lives Monitoring. B minus A schätzt den zusätzlichen
  Aufwand dieser Route bei gleicher Last.
- C ersetzt das Monitoring durch Remote-Mapping und Clip-Start. C128 minus B
  schätzt die Differenz der beiden Live-Routen. Die Wege unterscheiden sich auch
  bei der Kanalzuordnung und beim Ableton-Scheduling.
- Median, p95, p99 und Maximum in ms vergleichen. Perzentile beziehen sich
  auf gültige Antworten. Die Differenz zweier p95 ist keine p95 einer
  Einzellatenz. Verluste gesondert beurteilen. Die CSV enthält Mikrosekunden.
- Die RTT nicht halbieren. Die Laufzeit einer Mac-Taste, der hörbare Audio-Start,
  Funkversand, die LED und der normale Application-Loop unter Funklast fehlen.
  Die Messung rekonstruiert keine einseitige Latenz und keine Audio-Licht-Differenz.

## Fehlerdiagnose

- Keine S3-Antwort beim Ping → richtige Firmware, natives USB, Endpoints prüfen.
- Timeout bei A → Live schließen. Bei B → Monitor In und Kanäle 16 auf 14.
  Bei C → Remote, Clip-Zuordnung, Kanäle, Quantisierung und Notenstart prüfen.
- wrong_note → unerwartete Note auf dem Messkanal. Lauf bricht ab. Andere
  Note-On-Quellen auf diesem Kanal ausschalten. tx_error → S3 konnte die
  Triggernote nicht einreihen. USB-Verbindung prüfen.
- 500 ms Antwortfrist, keine Trigger-Wiederholung. Ein Timeout im Warm-up,
  drei direkt aufeinanderfolgende Mess-Timeouts, eine falsche Note oder ein
  fehlender Bericht stoppen den Lauf. Nach einzelnem Timeout zusätzliche Pause.
  Die alternierenden Noten erlauben keine eindeutige Erkennung von Antworten,
  die um mehrere Impulse verspätet eintreffen.
- Die zufälligen Pausen liegen bei 175–275 ms nach jeder Antwort (Seed 42).
  Es gibt immer nur eine offene Messung. Kanal 15 ist für CC-Steuerung und
  Berichte reserviert. Live darf diesen Kanal nicht zurückschleifen.
- Abbruch per Ctrl+C. Ein beim S3 bereits laufender Impuls kann noch enden.

## Rückkehr zum Showbetrieb

Live schließen, ggf. den UART-Port wieder verbinden und aus der ESP-IDF-Shell:

```bash
make flash-controller
```

Das stellt die normale Firmware aus dem aktuellen Projektstand wieder her.
Danach wieder das normale Live-Set öffnen und MIDI-Port-Einstellungen
zurückstellen. Die temporären Arbeitskopien unter build/work können dann
entfernt werden. Ergebnisse zuvor außerhalb von build sichern, falls gewünscht.
