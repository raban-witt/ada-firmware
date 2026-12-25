# P5.2.6.4b · Athom-Ausgabeprofil

Die Test-App verwendet 13 Bit. Ihre Einzelimpulse bleiben auf 1/256 der
Periode begrenzt (32 von 8192 Takten). Die Zeitgrenzen bleiben erhalten.
Das Board wählt für die kommende Receiver-Integration mit
`board::ReceiverProfile` das Referenzprofil. In 4b wird es auf dem Host
getestet. Der reguläre Receiver verwendet weiterhin das Breadboard.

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

Die Grenzwerte gelten für vollständige Frames. Vor Hardwarebetrieb muss
der Treiber beim Gruppenwechsel zuerst die alte Gruppe nachweislich
abschalten. Auch beim Weißwechsel die sinkenden Kanäle vor den steigenden
übernehmen. Die wirksame Übernahme am PWM-Periodenrand und Fehler beim
Schreiben berücksichtigen. Keine Erhöhung nach fehlgeschlagener Absenkung.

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
