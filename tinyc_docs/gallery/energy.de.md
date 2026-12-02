# Energiemanagement — EEBUS und Smart Meter Gateway

Drei Geräte rund um die Steuerung nach § 14a EnWG und die amtlichen
Zählerwerte, gebaut mit Tasmota und TinyC auf einem ESP32-S3 mit
Ethernet.

!!! warning "Nur für Test und Entwicklung"
    Steuerbox und SteuVE sind Werkzeuge für Test und Entwicklung. Sie sind
    keine zugelassenen Steuergeräte und ersetzen nicht die Steuerbox des
    Netzbetreibers. Die Nutzung geschieht auf eigene Verantwortung.

Alle Bilder stammen aus einem Testnetz. Adressen, Kennungen und Werte
sind durch Beispielwerte ersetzt.

---

## EEBUS-Steuerbox

Die Steuerbox spielt die Steuerbox des Netzbetreibers nach (FNN-Steuerbox).
Sie spricht EEBUS (SHIP/SPINE) und schickt Begrenzungen an ein
Energiemanagementsystem oder direkt an eine steuerbare
Verbrauchseinrichtung, etwa Wärmepumpe oder Wallbox.

- § 14a EnWG: Begrenzung des Bezugs (Anwendungsfall LPC)
- § 9 EEG: Begrenzung der Einspeisung (Anwendungsfall LPP)
- bis zu 6 Verbindungen, Kennung (SKI) immer aus dem Zertifikat
- schreibt bei jeder Verbindung die Failsafe-Werte. Den Failsafe-Bezug
  P<sub>min</sub> berechnet sie nach BK6-22-300 Anl. 1 Ziff. 4.5.2.
- liest die Messwerte am Netzanschlusspunkt (MGCP)
- Betriebslogbuch auf der SD-Karte, je Monat eine CSV-Datei, 30 Monate

**Hardware**: ESP32-S3 mit Ethernet (W5500) und SD-Karte.
**Software**: Tasmota-Treiber `xdrv_126` mit eigener Bedienseite.
Anleitung: `tasmota/tinyc/docs/eebus_anleitungen/ANLEITUNG-EEBUS-Steuerbox.pdf`.

### Übersicht

Gefundene EEBUS-Geräte, Kopplung über SKI oder QR-Code, belegte
Verbindungen mit letztem Ergebnis.

![Steuerbox Übersicht](../images/gallery/energy/steuerbox-1-uebersicht.png){ loading=lazy }

### Eigene Kennung

SKI, Seriennummer und Zertifikat. Das Zertifikat lässt sich sichern und
zurückspielen.

![Steuerbox eigene Kennung](../images/gallery/energy/steuerbox-2-eigene-kennung.png){ loading=lazy }

### Steuern nach § 14a und § 9

Grenzwert und Dauer setzen oder aufheben. Darunter stehen der Rechner für
P<sub>min</sub> und die Failsafe-Werte, die die Anlage zurückmeldet.

![Steuerbox § 14a](../images/gallery/energy/steuerbox-3-steuern-14a.png){ loading=lazy }

### Messwerte am Netzanschlusspunkt (MGCP)

Leistung, Zählerstände, Ströme, Spannungen und Frequenz am
Netzanschlusspunkt. Welche Werte hier stehen, hängt vom
Energiemanagementsystem ab: Die Steuerbox zeigt, was es liefert.
Größen, die es nicht liefert, stehen als „wird nicht geliefert“ da. Im
Testnetz lieferte das Energiemanagementsystem bei der Aufnahme keine
Werte, deshalb stehen hier Striche. Darunter die Struktur der Gegenstelle (Actors, Use Cases,
Entities, Features).

![Steuerbox Messwerte MGCP](../images/gallery/energy/steuerbox-4-messwerte-mgcp.png){ loading=lazy }

### Betriebslogbuch

Jede Vorgabe mit Bestätigung oder Ablehnung, Failsafe-Werte, Verbindungen
und Kommunikationsstörungen.

![Steuerbox Betriebslogbuch](../images/gallery/energy/steuerbox-5-betriebslogbuch.png){ loading=lazy }

---

## SteuVE — EEBUS-Gateway für steuerbare Verbrauchseinrichtungen

Die SteuVE macht Geräte ohne EEBUS steuerbar. Nach außen meldet sie sich
als steuerbare Verbrauchseinrichtung (LPC) beim Energiemanagementsystem
oder direkt bei der Steuerbox. Kommt eine Begrenzung, schaltet sie die
eingetragenen Verbraucher nach Priorität ab, bis die Summe unter der
Grenze liegt.

- bis zu 4 Verbraucher (Shelly oder Tasmota), Messgerät oder Schalter
- Steuerkontakt für Geräte mit eigenem Steuereingang (Wärmepumpe,
  Klimaanlage, Wallbox, Speicher), z. B. SG Ready, nur über den
  potenzialfreien Kontakt eines Shelly 1 oder Shelly 1 Mini
- gestaffelte Rückkehr, je Verbraucher 60 s, frühestens nach 5 min
- Failsafe nach Herzschlag-Ausfall, autonom ohne Energiemanagementsystem
- Melder mit LED-Ring (grün frei, gelb begrenzt, rot Failsafe)
- Testprofile (Fake) zum Prüfen ohne echte Geräte
- Protokoll während jeder Begrenzung, 2 Jahre auf der SD-Karte

**Hardware**: ESP32-S3 mit Ethernet (W5500) und SD-Karte.
**Software**: Tasmota-Treiber `xdrv_128` und TinyC-Skript `steuve.tc`
für die Verbraucher.
Anleitung: `tasmota/tinyc/docs/eebus_anleitungen/ANLEITUNG-SteuVE.pdf`.

### Übersicht

Die Kette vom Netzbetreiber bis zu den Verbrauchern, darunter jeder
Verbraucher mit Leistung und Zustand.

Im Bild hängt die SteuVE hinter einem Energiemanagementsystem (HEMS), das
die Vorgabe der Steuerbox verteilt. Ein HEMS ist aber nicht nötig: Die
SteuVE kann auch direkt mit der Steuerbox verbunden werden und empfängt
die EEBUS-Vorgabe dann ohne Umweg (Direktsteuerung). Die Kette lautet
dann Netzbetreiber → Steuerbox → SteuVE → Verbraucher.

![SteuVE Übersicht](../images/gallery/energy/steuve-1-uebersicht.png){ loading=lazy }

### EEBUS

Welchem Gerät die SteuVE gehorcht. Nur ein vertrautes Gerät darf
Grenzen schreiben.

![SteuVE EEBUS](../images/gallery/energy/steuve-2-eebus.png){ loading=lazy }

### Verbraucher

Priorität, Adresse, Nennleistung, abschaltbar oder nur gemessen,
Steuerkontakt.

Der **Steuerkontakt** ist für steuerbare Verbrauchseinrichtungen ohne
EEBUS gedacht, die aber einen Steuereingang haben, etwa einen
SG-Ready-Kontakt oder den Netzbetreiber-Eingang einer Wärmepumpe. Die
SteuVE übersetzt das EEBUS-Signal in einen Schaltkontakt: Kommt eine
Begrenzung über EEBUS, schaltet sie über ein Relais diesen Eingang. So
bekommt auch ein Gerät ohne EEBUS die Begrenzung mit. Die SteuVE schaltet
das Gerät dabei nicht selbst ab, es drosselt sich über seinen
Steuereingang selbst.
Der Steuerkontakt hat keine eigene Nennleistung. Rechts wählt man,
welche steuerbare Verbrauchseinrichtung am Kontakt hängt.

!!! danger "Nur potenzialfreier Kontakt: Shelly 1 oder Shelly 1 Mini"
    Für den Steuerkontakt nur einen Shelly 1 oder Shelly 1 Mini mit
    potenzialfreiem Kontakt verwenden. Kein Shelly mit Messeinrichtung
    (PM-Ausführungen), denn deren Ausgang führt Netzspannung und würde den Steuereingang des
    Geräts beschädigen.

- **NO** (normal offen): Der Kontakt ist im Normalbetrieb offen und
  schließt bei einer Begrenzung (Relais ein).
- **NC** (normal geschlossen): Der Kontakt ist im Normalbetrieb
  geschlossen und öffnet bei einer Begrenzung (Relais aus).
- Die Anzeige darunter zeigt den Zustand jetzt. Im Bild steht
  **OPEN**: Der NO-Kontakt ist offen, also keine Begrenzung.

![SteuVE Verbraucher](../images/gallery/energy/steuve-3-verbraucher.png){ loading=lazy }

### Meldungen

Verbindung, Herzschlag-Zähler und die letzte Vorgabe. Darunter jede
EEBUS-Nachricht zwischen SteuVE und Energiemanagementsystem, neueste oben.

![SteuVE Meldungen](../images/gallery/energy/steuve-4-meldungen.png){ loading=lazy }

### Protokoll

Während jeder Begrenzung und 10 min danach eine Zeile je Minute:
Zustand, Grenze, Summe der Verbraucher und was abgeschaltet ist. Als
Nachweis 2 Jahre auf der SD-Karte.

![SteuVE Protokoll](../images/gallery/energy/steuve-5-protokoll.png){ loading=lazy }

### Test und Einstellungen

Eine Grenze simulieren, ohne dass eine Steuerbox angeschlossen ist.
Daneben die Kenndaten und die Zustände.

![SteuVE Test](../images/gallery/energy/steuve-6-test-einstellungen.png){ loading=lazy }

---

## Smart-Meter-Gateway-Leser

Der Leser holt über die HAN-Schnittstelle des Smart Meter Gateways die
amtlichen 15-Minuten-Zählerstände (Bezug 1.8.0, Einspeisung 2.8.0), per
HTTPS mit Anmeldung. Er speichert sie auf der SD-Karte und zeigt sie als
Tag, Monat, Jahr und Jahre. Die Kostenseite rechnet daraus die
Stromrechnung nach, mit den Modulen nach § 14a.

- Abruf im Takt. Beim ersten Abruf holt er alles, was das Gateway
  gespeichert hat, ab 01.01.2024.
- höchste Viertelstunden-Leistung je Tag und je Jahr
- Logbuch des Gateways auf Knopfdruck, Kennungen unkenntlich
- Export als CSV und für Excel, auf Wunsch tägliche Sicherung per FTP
- Kosten je Monat und Abrechnungsjahr, Tarifvergleich, Börsenpreise
  (SMARD über energy-charts.info)

**Hardware**: ESP32-S3 mit Ethernet und SD-Karte, am HAN-Anschluss des
Gateways.
**Software**: TinyC-Skripte mit eigenen Webseiten.
Anleitung: `tasmota/tinyc/docs/smgw/ANLEITUNG-SMGW-Leser_1.2.2.pdf`.

### Tag

Viertelstunden-Leistung eines Tages mit Bezug und Einspeisung.

![SMGW-Leser Tag](../images/gallery/energy/smgw-1-tag.png){ loading=lazy }

### Monat

Energie je Tag im Monat, hier ein ganzer November, dazu die Tage mit dem
höchsten Bezug und der höchsten Einspeisung.

![SMGW-Leser Monat](../images/gallery/energy/smgw-2-monat.png){ loading=lazy }

### Jahr

Energie je Monat, dazu die Monate mit dem höchsten Bezug und der höchsten
Einspeisung.

![SMGW-Leser Jahr](../images/gallery/energy/smgw-3-jahr.png){ loading=lazy }

### Stromkosten — Monat

Nachgerechnete Monatsrechnung für November aus den Zählerständen und den
eingetragenen Preisen.

![Stromkosten Monat](../images/gallery/energy/smgw-4-kosten-monat.png){ loading=lazy }

### Stromkosten — Abrechnungsjahr

Alle Monate des Abrechnungsjahres, Abschläge und voraussichtliches
Guthaben, Vorteil durch § 14a Modul 1 und 3.

![Stromkosten Jahr](../images/gallery/energy/smgw-5-kosten-jahr.png){ loading=lazy }
