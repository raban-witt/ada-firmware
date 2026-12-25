# P5.2.6.5 · Athom-Ausgabeprofil

Die Test-App verwendet 13 Bit. Ihre Einzelimpulse bleiben auf 1/256 der
Periode begrenzt (32 von 8192 Takten). Die Zeitgrenzen bleiben erhalten.
Das neue Build-Ziel `make receiver-athom-c3` setzt
`ADA_RECEIVER_BOARD=athom` und verwendet ein eigenes Build-Verzeichnis
mit eigener sdkconfig. Die beiden bisherigen Receiver-Ziele verwenden
weiterhin das Breadboard. Eine unbekannte Variante oder Athom auf einem
anderen Chip als dem C3 bricht die Konfiguration ab.

Pinbelegung und Profile liegen in `components/athom_board`.
Die Test-App verwendet `PulseProfile`. Der reguläre Athom-Receiver
wählt über `board::ReceiverProfile` das `ReferenceProfile`. Eine einmalige
SET-Anforderung kann dort dauerhaft Licht einschalten. Die Test-App
und die Migration bleiben separate Images.

`light_pwm::Timer<Bits>` leitet die ganzzahlige LEDC-Zielfrequenz aus
80.000.000 Hz geteilt durch 2^Bits ab. Bei Teiler 1 ergeben sich für Athom
9765,625 Hz (13 Bit, Sollwert 9765) und für das Breadboard 4882,8125 Hz
(14 Bit, Sollwert 4882). Der Treiber behält LEDC_AUTO_CLK bei. Für beide
Kombinationen wird auf C3 und S3 die 80-MHz-Quelle benötigt.

## Ausgangswerte

[Athom 12W RGBCW](https://github.com/athom-tech/esp32-configs/blob/main/athom-rgbcw-light.yaml)
und [ESPHome RGBWW](https://esphome.io/components/light/rgbww/) liefern die
Referenz für die Grenzen. Eine identische Leistungselektronik der vorhandenen
LB10-12W ist bisher nicht bestätigt.

| Einstellung | Wert |
|---|---|
| LEDC-Zielfrequenz | 9765 Hz |
| ADA-Auflösung bei 80 MHz | 13 Bit |
| R, G, B | jeweils 0 bis 8191 |
| Warmweiß und Kaltweiß | zusammen höchstens 7781 |
| Reihenfolge | R, G, B, WW, KW auf GPIO 6, 7, 5, 4, 3 |
| Weißverteilung | ADA linear von 3000 bis 6500 K |

Die 95 % werden auf den gesamten Weißwert angewendet, bevor ADA ihn
aufteilt. Die Kelvinwerte bezeichnen Software-Endpunkte. Das Profil
übernimmt die Ausgangsgrenzen, ohne die ESPHome-Farbverarbeitung oder
Gammakurve nachzubilden.

## Integration in P5.2.6.5

Der Treiber übernimmt Timerfrequenz und Auflösung gemeinsam aus dem Profil.
Er ruft pro vollständigem Zustand nach Interpolation einmal
`ReceiverProfile::Apply(state)` auf. Die fünf Ergebnisse sind fertige
LEDC-Dutys. Keine zweite Skalierung und keine Rückkopplung in die Engine.

ADA hat keinen expliziten RGB-/Weißmodus. Bei gleichzeitig angefordertem
RGB und Weiß liefert das Profil fünf Nullen. Das gilt auch für kleine
Restwerte in einem partiellen SET. Ein Wechsel muss die alte Gruppe
explizit löschen. Für einen Fade zwischen RGB und Weiß zunächst auf null
ausblenden und dann die neue Gruppe einblenden. Bei direkter Interpolation
wären die gemischten Zwischenzustände dunkel.

Vor einer Erhöhung schreibt `athom::Sequence` zuerst das kanalweise
Minimum aus altem und neuem Frame, sofern ein Kanal sinkt. Bei einem
Gruppenwechsel ist dieser Zwischenzustand dunkel. Beim Wechsel der
Farbtemperatur sinkt zuerst der bisher stärker angesteuerte Weißkanal.

Nach jeder Absenkung wartet der Output-Task mit `esp_timer_get_time()`
eine aufgerundete PWM-Periode plus eine Mikrosekunde (104 µs). Das gilt
auch für ein separates AUS unmittelbar vor dem nächsten Befehl. Die
Wartezeit ist aktiv und belegt bei 500 Absenkungen pro Sekunde etwa
5,2 % einer CPU ohne weiteren Treiberaufwand. Es gibt keine optische
Rückmeldung. Die Umschaltung ist noch an der Hardware zu prüfen.

Bei einem Schreibfehler wird ein Null-Frame angefordert und der Fehler
weitergegeben. Misslingt auch das Abschalten, bleibt die Ausgabe
unbekannt. Vor jeder erneuten Erhöhung muss ein Null-Frame erfolgreich
geschrieben und die Wartezeit eingehalten werden. Ein Hardwaredefekt
kann das Abschalten trotzdem verhindern.

## Späteres Messprofil

Ein zweites Profil mit derselben Schnittstelle kann
`athom::detail::RequestedDuties(state)` vor der Gruppensperre verwenden.
Die Kanalobergrenzen bleiben erhalten. Keine ungeprüften Gewichte oder
voreingestellte Freigabe für Mischbetrieb. Der Shelly Plug dient zur
Kalibrierung außerhalb der Show. Der Receiver braucht keine Verbindung
zum Messgerät.

1. Hardwareversion, Netzspannung, Messgerät, Firmware und PWM-Einstellungen
   dokumentieren. Wirkleistung bei ausgeschalteten LEDs und aktivem Funk
   wiederholt als Grundlast P0 erfassen.
2. Innerhalb bestätigter Betriebsgrenzen für jeden Kanal mehrere stabile
   Stützstellen messen. Jeweils Duty, Wirkleistung, Streuung, Messdauer
   und thermischen Zustand festhalten. Pro Kanal die zusätzliche Leistung
   über P0 bestimmen. WW und KW separat behandeln.
3. Das Modell P0 + Summe der fünf Kanalbeiträge an unabhängigen Messpunkten
   prüfen. Mit freigegebenen RGB- und Weißkombinationen beginnen. Bei
   Nichtlinearität Kennlinien statt konstanter Gewichte verwenden.
4. Ein belastbares Budget und eine Reserve aus Herstellergrenzen,
   Messunsicherheit und Abweichungen des Modells ableiten. Die
   Steckdosenmessung allein belegt weder LED-Spitzenstrom noch thermische
   Sicherheit. Die Nennleistung ist kein kalibriertes Budget.
5. Erst nach separater Validierung des Mischbetriebs die Gruppensperre
   für das geprüfte Profil ersetzen. Den größten gemeinsamen Faktor
   zwischen 0 und 1 bestimmen, der das Budget einhält. Alle fünf Dutys
   mit demselben Faktor abrunden und die Endwerte erneut prüfen.
   Bei ungültigen Messdaten zum Referenzprofil zurückkehren, sofern es
   für die Hardware freigegeben ist, andernfalls dunkel bleiben.

Grenztests für das Messprofil umfassen Grundlast oberhalb des Budgets,
fehlende Daten, monotone Kennlinien, Rundung, Gruppenwechsel und
Verhältnistreue. Protokoll, Showdaten und Light Engine bleiben unverändert.
