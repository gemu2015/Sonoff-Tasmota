# Werkzeuge — Dateimanager

Hilfsseiten, die auf dem Gerät selbst laufen. Alle Bilder entstanden auf einem
ESP32-S31-Board mit USB-Hub (Stick und Kartenleser) und dem TinyC-Dateimanager
der Version 1.6.88.

## TinyC-Dateimanager

Zwei Fenster nebeneinander, jedes mit eigener Quelle: **Flash**, **SD**, **USB**,
**USB2** und **USB3** (nur die Dateisysteme, die wirklich da sind). Eine Zeile
auf die andere Seite ziehen kopiert sie (Umschalt = verschieben), Dateien vom
Rechner auf ein Fenster ziehen lädt sie hoch, Zeilen aus der Seite ziehen lädt
sie herunter. Ordner werden rekursiv kopiert. Neu, Umbenennen, Bearbeiten
(Textdateien bis 100 kB), `.pvs` → CSV, Laden, Löschen und Hochladen wirken auf
die markierten Zeilen.

- Braucht `filemanager.html` im Flash-Dateisystem und das Skript
  `filemanager.tcb` (in einem beliebigen Slot); die Seite ist dann
  `http://<Gerät>/fm`, dazu ein Knopf auf der Hauptseite.
- Skript und Seite: `tasmota/tinyc/examples/filemanager.tc` und `filemanager.html`

### Flash und USB-Stick

Links der Flash des Geräts, rechts das erste USB-Laufwerk. Beim Kopieren zeigt
ein Fortschrittsbalken die schon übertragene Größe.

![Dateimanager, Flash und USB](../images/gallery/tools/filemanager-1-usb.png){ loading=lazy }

### Zweites USB-Laufwerk (Kartenleser am Hub)

Ein Hub mit Stick und Kartenleser ergibt zwei Laufwerke, `/usb` und `/usb2`.

!!! note "ESP32-S31: ein USB-Laufwerk zur Zeit"
    Die Dateisystem-Bibliothek des S31-Cores hat zwei Laufwerksplätze und die
    SD-Karte belegt einen, deshalb ist immer nur **ein** USB-Laufwerk
    eingehängt. Wer den Reiter eines anderen Laufwerks öffnet, hängt das erste
    aus und das neue ein (etwa 3 Sekunden, die Seite wartet darauf). Kopieren
    **zwischen zwei USB-Laufwerken** geht deshalb nicht; über Flash oder SD
    kopieren. Auf dem ESP32-S3 laufen zwei Laufwerke gleichzeitig.

![Dateimanager, Flash und USB2](../images/gallery/tools/filemanager-2-usb2.png){ loading=lazy }

## Tasmota-Dateimanager: alle Quellen auf einen Blick

Die Standardseite *Dateisystem verwalten* (`/ufsd`) zeigt jedes Dateisystem als
Knopf, das aktive ist hervorgehoben. Vorher schaltete ein einzelner Link auf „das
andere“ um.

![Tasmota-Dateimanager mit Quellen-Knöpfen](../images/gallery/tools/filemanager-3-quellen.png){ loading=lazy }
