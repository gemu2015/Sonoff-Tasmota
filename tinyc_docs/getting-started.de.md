---
hide:
  - navigation
---

# Erste Schritte

Diese Seite führt in vier Schritten vom Board zum ersten laufenden Programm. Sie brauchen ein Board mit ESP32 oder ESP8266, für ein neues Board ein USB-Kabel, und einen Rechner mit Browser.

## 1. Firmware aufspielen

Die passende Datei für Ihren Chip steht auf der Seite [Downloads](releases.md).

=== "Neues Board (USB-Kabel)"

    1. Laden Sie die `.factory.bin` für Ihren Chip herunter. Beim ESP8266 nehmen Sie die `.bin`.
    2. Schließen Sie das Board per USB an und schreiben Sie die Datei mit `esptool` an die Adresse `0x0`:

        ```bash
        esptool.py write_flash 0x0 tinyc32s3.factory.bin
        ```

    3. Starten Sie das Board neu. Es öffnet ein WLAN mit dem Namen `tasmota-…`. Verbinden Sie sich damit und tragen Sie Ihre WLAN-Daten ein.

    !!! danger "Das löscht das Board"
        Eine `.factory.bin` ersetzt alles auf dem Chip, auch Einstellungen und Dateien.

=== "Tasmota läuft schon"

    1. Öffnen Sie die Tasmota-**Konsole** Ihres Geräts.
    2. Geben Sie die Adresse der `.bin` für Ihren Chip ein und starten Sie das Update:

        ```
        OtaUrl https://github.com/gemu2015/Sonoff-Tasmota/releases/download/testing/tinyc32s3.bin
        Upgrade 1
        ```

    3. Warten Sie, bis das Gerät neu gestartet ist.

    Ihre Einstellungen bleiben erhalten. Nehmen Sie hier die `.bin`, nie die `.factory.bin`.

Sie können die Firmware auch [selbst bauen](custom-builds.md).

## 2. IDE laden

Die IDE ist eine Datei auf dem Gerät. In der Firmware ist sie nicht enthalten.

1. Öffnen Sie die Tasmota-**Konsole**.
2. Geben Sie `TinyCIde` ein. Das Gerät lädt die IDE aus dem Internet.
3. Öffnen Sie `http://<geraete-ip>/tinyc_ide.html` im Browser.

Wiederholen Sie das nach jedem Firmware-Update, damit IDE und Firmware zusammenpassen. Laden Sie danach die Browserseite ohne Zwischenspeicher neu.

??? tip "Das Gerät hat keinen Internetzugang"
    Laden Sie `tinyc_ide.html.gz` von der [Release-Seite](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing). In Tasmota laden Sie die Datei unter **Werkzeuge → Dateisystem verwalten** in den Hauptordner hoch.

## 3. Das erste Programm starten

1. Drücken Sie in der IDE **Neu** und geben Sie dieses Programm ein:

    ```c
    int main() {
        addLog("Hallo aus TinyC!");
        return 0;                 // danach starten die Callbacks
    }

    void EverySecond() {
        char buf[64];
        sprintf(buf, "Laufzeit %d s", tasm_uptime);
        addLog(buf);
    }
    ```

2. Prüfen Sie, ob im Feld **Geräte-IP** die Adresse Ihres Geräts steht.
3. Wählen Sie **Slot 0**.
4. Drücken Sie **Auf Gerät**. Die IDE übersetzt das Programm, lädt es hoch und startet es.
5. Öffnen Sie die Tasmota-**Konsole**. Dort erscheint jede Sekunde eine neue Zeile.

**Was hier passiert:** `main()` läuft einmal beim Start. Danach ruft Tasmota jede Sekunde `EverySecond()` auf. Solche Funktionen heißen [Callbacks](reference/callbacks.md). Es gibt weitere, zum Beispiel für Webseiten und MQTT.

!!! tip "Ohne Gerät testen"
    **Ausführen** (++ctrl+shift+enter++) startet das Programm im Browser. Pins und Sensoren werden dort nur nachgebildet.

## 4. Bei jedem Einschalten starten

1. Öffnen Sie die TinyC-Konsole unter `http://<geraete-ip>/tc`.
2. Drücken Sie in der Zeile Ihres Programms auf **A**. Das Programm startet ab jetzt bei jedem Einschalten.

## Die TinyC-Konsole

Die Seite `/tc` verwaltet die Programme auf dem Gerät.

<div class="tc-side" markdown>

![TinyC-Konsole](images/console.png)

<div markdown>

**TinyC VM Slots** zeigt eine Zeile je geladenem Programm. Der Punkt ist grün, solange das Programm aktiv ist, und orange, wenn es geladen, aber angehalten ist. Unter dem Namen stehen Programmgröße und belegter Arbeitsspeicher.

| Knopf | Wirkung |
|---|---|
| ▶ | Starten |
| ■ | Anhalten |
| ↻ | Programm zurücksetzen, es bleibt geladen |
| ⏏ | Programm aus dem Slot entfernen |
| **A** | Beim Einschalten automatisch starten |

**Load Program** lädt eine `.tcb`, die schon auf dem Gerät liegt. **Delete All .tcb** löscht alle übersetzten Programme.

**Repository** holt ein fertiges Beispiel aus dem Internet und lädt es in einen Slot.

**Upload Program** lädt eine `.tcb` von Ihrem Rechner hoch.

**TinyC IDE** öffnet oder aktualisiert die IDE. **Run IDE from repo** öffnet sie direkt aus dem Internet, ohne Datei auf dem Gerät.

**Display Mirror** zeigt das angeschlossene Display im Browser.

</div>
</div>

*File system* oder *Plugin flash* bestimmt den Speicherort. Aus dem Plugin-Flash braucht ein Programm weniger Arbeitsspeicher. Das Gerät muss dafür eine Plugin-Partition haben, siehe [Slots und Grenzen](reference/runtime.md).

## Die IDE

![TinyC-IDE](images/ide-de.png){ loading=lazy }

| Knopf | Wirkung |
|---|---|
| **Neu**, **Öffnen**, **Speichern** | Neues Programm, oder eine `.tc`-Datei auf Ihrem Rechner öffnen und speichern |
| **Inkl** | Einen Ordner mit Dateien für `#include` laden |
| **Beispiel laden…** | In die IDE eingebaute Beispiele |
| **Repo Examples…** | Alle Beispiele aus dem Internet |
| **Kompilieren** (++ctrl+enter++) | Prüfen und übersetzen |
| **.tcb speichern** | Das übersetzte Programm auf Ihrem Rechner speichern |
| **Ausführen** (++ctrl+shift+enter++) | Im Browser ausführen |
| **Hochladen** | Übersetzen und auf das Gerät laden, ohne zu starten |
| **Auf Gerät** | Übersetzen, hochladen und starten |
| **Gerätedateien…** | Eine Textdatei vom Gerät im Editor öffnen |
| **Datei speichern** | Den Text des Editors als Datei auf dem Gerät speichern |

Das Feld **/ (folder)** ist für das Hochladen in einen Unterordner. Für den Hauptordner lassen Sie es leer. Der Reiter **SML Descriptor** enthält die Beschreibung eines Stromzählers. Die Sprache stellen Sie rechts oben um.

## Wenn etwas nicht klappt

| Was Sie sehen | Ursache und Abhilfe |
|---|---|
| `Undefined function: …` | Die IDE ist älter als die Firmware. Geben Sie `TinyCIde` ein und laden Sie die Seite ohne Zwischenspeicher neu. |
| Das Gerät lehnt das Programm ab | Das Programm ist neuer als die Firmware. Aktualisieren Sie erst die Firmware, dann die IDE, und übersetzen Sie neu. |
| Keine Ausgabe in der Konsole | Prüfen Sie auf `/tc`, ob der Punkt grün ist. `main()` muss mit `return` enden, sonst starten die Callbacks nicht. |
| Das Board startet nach dem Flashen nicht | Das Image passt nicht zur Flashgröße. Nehmen Sie die Datei für Ihr Board von der Seite [Downloads](releases.md). |

## Wie es weitergeht

- [Beispiele](examples/index.md): ein Programm für Ihren Sensor oder Ihr Display suchen und anpassen.
- [Callbacks](reference/callbacks.md): was Tasmota in Ihrem Programm aufrufen kann.
- [Funktionsindex A–Z](reference/functions.md): eine Funktion nachschlagen.
