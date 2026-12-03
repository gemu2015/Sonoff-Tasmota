# Entwurf: TinyC-Bytecode (.tcb) aus dem Plugin-Flash ausführen

Stand 03.12.2026, nur Entwurf, im Code ist nichts geändert. Auslöser: große `.tcb` auf dem C3, wo der RAM knapp ist.

## 1. Idee

Der TinyC-Lader sucht den Namen eines Skripts **zuerst im Plugin-Flash**. Findet er dort einen Eintrag vom Typ `xtcb` mit diesem Namen, läuft die VM direkt auf dem gemappten Flash (XIP), ohne den Code ins RAM zu kopieren. Findet er nichts (oder gibt es keine `custom`-Partition), läuft alles **wie bisher aus dem Dateisystem**. Das Dateisystem bleibt Rückfall, ohne Änderung für alle anderen Boards.

## 2. Ausgangslage (gemessen am Code)

- `TinyCLoadFile()` (`xdrv_124_tinyc.ino:2527`) liest die ganze Datei per `malloc` in `s->program` (bei PSRAM Fallback), `tc_vm_load()` (`xdrv_124_tinyc_vm.h:20152`) setzt `vm->bin` und `vm->code` auf diesen Puffer. Der Puffer bleibt, solange das Skript läuft.
- Zusätzlich kopiert `tc_vm_load` alle String-Konstanten nach `const_data` und baut `constants[]` (12 Byte je Eintrag).
- Der Upload-Pfad (`xdrv_124_tinyc.ino` ca. 4343–4515) hält einen zweiten vollen Puffer (`upload_buf`). Das war Hans' OOM auf dem C3.
- Die VM liest `vm->bin` und `vm->code` **nur über `TC_READ_BYTE()`** (`xdrv_124_tinyc_vm.h:508–519`, Hot-Loop Zeile 21639 ff.). Es gibt keine Schreibzugriffe auf den Code. Das Makro `USE_TINYC_FLASH_EXEC` existiert, wird aber nirgends gesetzt und hat keinen Lader.
- Messung der größten Dateien in `tasmota/tinyc/bytecode/`:

| Datei | Dateigröße | Code | Strings (RAM-Kopie) | Konstantentabelle |
|---|---|---|---|---|
| `sml_chart_ct002.tcb` | 55 KB | ca. 34,6 KB | 18 KB | ca. 9 KB |
| `sml_ct002.tcb` | 39 KB | ca. 24,8 KB | 12,6 KB | ca. 6,6 KB |
| `rover.tcb` | 23 KB | ca. 19 KB | 3,4 KB | ca. 2,8 KB |

  `sml_chart_ct002.tcb` braucht heute etwa 84 KB RAM, mit Stufe 1 etwa 29 KB.

## 3. Warum das Plugin-Flash

`xdrv_123_plugins.ino` hat schon:
- Partition `custom` (Typ `app`, Subtyp `test`), beim Start komplett gemappt (`Setplugins()`, Zeile 3673 ff.).
- Upload sektorweise in den Flash (`Module_upload*`, ab Zeile 5495), Slots, Ersetzen nach Namen, Löschen, Verzeichnis (`mdir`).
- Kopf-Sektor je Modul (`ESP32_PLUGIN_HSIZE` = 4 KB), Typenliste `mod_types` (Zeile 4139: `xsns|xlgt|xnrg|xdrv|xblb`).

Ein Datenblock braucht weder Jump-Table noch Relokation, ist also einfacher als ein Code-Plugin.

## 4. Stufe 1: altes `.tcb` als Plugin-Typ `xtcb`

### 4.1 Plugin-Seite (`xdrv_123_plugins.ino`)
1. Neuer Typ `xtcb` in `mod_types`. Verzeichnis (`mdir`) zeigt Name, Größe, Typ. Keine Funktionstabelle, kein Aufruf.
2. Upload: Nutzdaten ab Offset 4 KB hinter dem Kopf. Kopf trägt Name (ohne Pfad und `.tcb`), Größe, CRC32 der Nutzdaten und Format-Version. Keine Architekturprüfung.
3. Neue Funktion `Plugin_find_data(const char *name, const uint8_t **ptr, uint32_t *size, uint32_t *crc)`. Sie liefert einen Zeiger in die Partition. Auf Xtensa **zweites Mapping der Partition als DATA** (`ESP_PARTITION_MMAP_DATA`), weil Byte-Zugriffe auf das INST-Mapping dort nicht erlaubt sind. Auf dem C3 (RISC-V) testen, ob das INST-Mapping reicht.
4. Beim Löschen oder Ersetzen eines `xtcb`: laufende Slots, die auf diesen Zeiger zeigen, vorher stoppen (Rückruf an TinyC).

### 4.2 TinyC-Seite (`xdrv_124_tinyc.ino`, `xdrv_124_tinyc_vm.h`)
1. Neues Feld `bool program_in_flash` in `TcSlot`. Ist es gesetzt, gehört `s->program` dem Flash und wird **nie** freigegeben.
2. `TinyCLoadFile()` (Zeile 2527): Pfad auf den reinen Dateinamen kürzen, `Plugin_find_data()` aufrufen. Treffer → `s->program = ptr`, `program_in_flash = true`, `tc_vm_load()` direkt, kein `malloc`, kein Datei-Lesen. Kein Treffer → bisheriger Pfad.
3. An allen Freigabestellen `if (s->program_in_flash) { s->program = nullptr; … }` statt `free()`: `xdrv_124_tinyc.ino` Zeilen 2140, 2568, 2604, 2623, 4361, 4425, 4495, 4512 und `xdrv_124_tinyc_vm.h:2482`.
4. `USE_TINYC_FLASH_EXEC` einschalten (nur für Boards mit Plugin-Partition).
5. Upload-Pfad: große `.tcb` können direkt in den Plugin-Flash gestreamt werden. Der zweite volle Puffer (`upload_buf`) entfällt dann.

### 4.3 Vorrang und Veralten
- Reihenfolge: Plugin-Flash zuerst, sonst Dateisystem.
- **Gefahr:** `tc_deploy` lädt eine neue Fassung ins Dateisystem, im Flash liegt noch die alte. Lösung (eine von beiden wählen): `tc_deploy` löscht vorher den gleichen Namen im Plugin-Flash, **oder** der Lader vergleicht CRC/Größe mit der Datei und nimmt bei Abweichung die Datei. Ich empfehle die zweite, weil sie auch bei manuellem Hochladen schützt.
- `TinyCStat` und die Slot-Anzeige im Web zeigen die Quelle ("flash" oder "fs").

### 4.4 Optional: automatisches Hochstufen
Beim Laden kopiert der Lader Dateien ab einer Grenze (z. B. 16 KB) in den Plugin-Flash, wenn ein Platz frei ist, und startet dann von dort. Der Arbeitsablauf bleibt wie heute. Löschen und Schreiben nur bei geänderter CRC. Beim allerersten Laden braucht es einmal den vollen RAM-Puffer.

## 5. Stufe 2: neues Format "tinycprog"

Nach der Messung aus Stufe 1. Ziel: auch die Strings und die Konstantentabelle im Flash, damit der RAM auf Globals, Stack und Frames sinkt (bei der 55-KB-Datei von 29 KB auf 3 bis 5 KB).
- Strings 4-Byte-ausgerichtet und nullterminiert, Konstantentabelle fertig im Flash (Offsets statt Zeigern).
- Compiler/IDE-Ausgabe und Lader lesen beide Formate. Das alte `.tcb` bleibt gültig.
- **Achtung:** Zeiger in den Flash dürfen nicht an DMA-Treiber (Display, I2S) oder Interrupt-Code gehen. Betroffene Syscalls prüfen und dort bei Bedarf in einen RAM-Puffer kopieren.

## 6. Voraussetzungen und Grenzen

- **Partition:** Die Plugin-Partition (`custom`) lässt sich auf jedem ESP32 jederzeit mit `TinyCChkpt a4` (oder `a8`) anlegen und wieder löschen oder neu packen, auch auf dem C3, ohne seriellen Flash und ohne neue Partitionstabelle (Korrektur 03.12.2026, gemu; vorher stand hier ein neues Layout sei nötig). ⚠️ `chkpt` formatiert dabei das Dateisystem: Programme und Einstellungen vorher sichern. Bei einer SD-Karte als Nutzer-Dateisystem betrifft es nur den Flash-Teil. Gerade beim C3 geht die Partition zu Lasten von spiffs, 128 bis 256 KB reichen.
- **Geschwindigkeit:** C3-Cache nur 16 KB. Vor dem Einbau auf dem C3 messen (50-ms-Takt, Sprünge in kalte Bereiche).
- **Flash-Schreibzugriffe:** Solange die VM im Task läuft, ist das Sperren des Caches beim Schreiben unkritisch. Prüfen, ob Interrupt-Callbacks im VM-Pfad existieren.
- **Mehrere Skripte:** Die Partition ist auch für Code-Plugins gedacht. Die Größe muss für beides reichen.
- **Hans:** Der Lader und das Format berühren Kern und IDE. Vorher mit Hans abstimmen (Ziel: keine Unterschiede in den Overlay-Dateien). Da alles nur Zusatzweg ist, bleibt das Verhalten ohne Plugin-Partition unverändert.

## 7. Tests

1. `sml_chart_ct002.tcb` auf einem C3 mit `custom`-Partition: RAM (`TinyCStat`, Heap vor und nach dem Laden), erster Aufruf, Laufzeit eines Zyklus.
2. Gleiches Skript aus dem Dateisystem als Vergleich (Heap, Zyklus).
3. Alte Kopie im Flash und neue Datei im Dateisystem: richtige Fassung läuft.
4. Plugin löschen oder ersetzen, solange das Skript läuft.
5. Neustart und Autostart aus dem Flash.
6. Board ohne `custom`-Partition: Verhalten unverändert.
7. Xtensa (ESP32, S3): DATA-Mapping, Byte-Zugriff.

## 8. Reihenfolge der Arbeit

1. Auf einem C3-Testboard die Plugin-Partition mit `chkpt a4` anlegen (kein eigenes Layout nötig).
2. Messung der heutigen RAM-Belegung.
3. Plugin-Typ `xtcb` und `Plugin_find_data()`.
4. Lader (`TinyCLoadFile`) und `program_in_flash` an allen Freigabestellen.
5. Vorrang (CRC) und Anzeige der Quelle.
6. Upload direkt in den Flash.
7. Messung, dann Entscheidung über Stufe 2.

Geschätzter Aufwand: Stufe 1 etwa 1 bis 2 Tage, Stufe 2 etwa 3 bis 5 Tage zusätzlich.

## 9. Stand 03.12.2026: Stufe 1 läuft, Messwerte

Gebaut: Typ `xtcb` (`MODULE_TYPE_TCB`), `Plugin_find_data()`, `tcbfind <name>` (CRC-Test, Byte-Zugriff), `tcb2plug.py`, Lader sucht zuerst im Plugin-Flash (`program_in_flash`, `tc_program_free()`), Datei im Dateisystem mit anderer Größe/CRC32 schlägt den Flash-Eintrag. Log: "from plugin flash" bzw. "from file into RAM".

- **Xtensa:** das zweite DATA-Mapping liefert auf dem S3 wieder die 0x42-Adresse (Byte-Zugriff = LoadStoreError). Lösung: Alias 0x3C000000 + Offset. Auf dem C3 reicht das Mapping direkt.
- **Geschwindigkeit `benchmark.tcb`:** S3 (.39) RAM 2315 ms, Flash 2311/2307 ms (kein Unterschied). C3 (.154) RAM 3724 ms, Flash 3916/3920 ms (ca. 5 % langsamer).
- **Freies RAM C3, `sml_chart_ct002.tcb` (55 KB), ohne Matter:** Start 179 KB frei; aus dem RAM 52 KB (−127 KB), aus dem Flash 107 KB (−72 KB). Gewinn 55 KB = Programmgröße. Der Rest (72 KB) sind Strings, Konstantentabelle, Globals und Stack, das ist das Ziel von Stufe 2.

## 10. Gebaut 03.12.2026: Ziel Plugin-Flash ist optional

- Einstellung `TinyCFlash 0|1` (Standard 0 = Dateisystem wie bisher), gespeichert in `/tinyc.cfg` als `_toflash,1` (nur wenn an).
- `/tc_upload` (IDE, `tc_deploy`, curl) folgt der Einstellung; `?flash=0|1` überschreibt sie. Das Upload-Formular auf `/tc` hat dazu eine Auswahl "File system / Plugin flash", vorbelegt mit der Einstellung.
- Plugin-Flash gewählt: Slot wird gestoppt, `Plugin_store_data()` schreibt den Rumpf zuerst und den Kopf zuletzt, eine gleichnamige Datei im Dateisystem wird gelöscht, dann lädt `TinyCLoadFile()` von dort. Geht es nicht (keine Partition, kein Platz, Name > 15 Zeichen), wird wie sonst ins Dateisystem gespeichert.
- Getestet C3 (.154) und S3 (.39). Im Plugin-Menü zeigt `xtcb` keinen Init-Haken, nur Löschen.
- Offen: Knopf "In Plugin-Flash legen" für bereits vorhandene Dateien, Option in der IDE-Oberfläche selbst, automatisches Hochstufen.
- Nachtrag 03.12.2026 (Dauertest auf .118, P4, fünf Slots im Plugin-Flash):
  - `TinyCToFlash [slot]` / `TinyCToFs [slot]` und der Slot-Knopf sind gebaut (Commit 6f6650d31), der oben genannte offene Knopf ist damit erledigt.
  - ⚠️ Fehler gefunden und behoben (90aae903b): beim Booten verwarf der Lader Slot-Einträge als "is gone", wenn die `.tcb`-Datei nicht mehr im Dateisystem lag, obwohl das Programm im Plugin-Flash stand. Folge: nach jedem Neustart waren alle Slots leer. Jetzt zählt ein Treffer im Plugin-Flash als vorhanden; geprüft durch Neustart, alle fünf Slots starten selbst.
  - RAM je Slot (`tc_slot_ram()`): Feld `Ram` im `TinyC`-Befehl und in der Telemetrie, "(14kB, RAM 21kB)" im Panel "TinyC VM Slots", und die RAM-Spalte des Plugin-Menüs für `xtcb`-Einträge (af8a5684a, 7976c0f82). Frame-Puffer für lokale Variablen sind nicht gezählt.
  - Messung P4 (PSRAM): interner Heap im Plugin-Modus unverändert, PSRAM etwa 40 kB mehr frei. Der Gewinn für den internen RAM zeigt sich auf Geräten ohne PSRAM, siehe die Messung für den C3 oben.
  - ESP8266: kein Plugin-Modus für Programme, der Flash ist dort nur über Lesefunktionen lesbar (Hinweis gemu).
