# TinyC — C-Scripting für Tasmota

TinyC ist ein C-Subset-Compiler und eine VM, die auf ESP32/ESP8266 als Tasmota-Treiber `XDRV_124` läuft. C-Code im Browser-IDE schreiben, zu Bytecode kompilieren, hochladen und ausführen — kein Firmware-Rebuild nötig.

> **Aktuelle Firmware: v1.6.92** — vorgebaute `.bin` / `.factory.bin` für ESP32 / ESP32-S3 / ESP32-C3 / ESP32-C6 / ESP8266 sowie das passende `tinyc_ide.html.gz` hängen an jedem Release.
>
> * [**Alle Releases**](https://github.com/gemu2015/Sonoff-Tasmota/releases) — je Bau ein eigenes `v<version>`-Release. Wer das Repository beobachtet (*Custom → Releases*), wird über neue benachrichtigt.
> * [`testing`](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing) — ein rollender Zeiger, der immer die neuesten Dateien trägt, für gleichbleibende Download-Adressen. Er wird absichtlich wiederverwendet und löst deshalb **keine** Release-Benachrichtigung aus.
>
> Jede Version steht in [**CHANGELOG.md**](CHANGELOG.md) (englisch), samt Tabelle der Syscall-ABI (welche Firmware eine `.tcb` braucht).

## Was ist neu (v1.6.29 – v1.6.92)

Die Highlights; Einzelheiten je Version in [CHANGELOG.md](CHANGELOG.md).

- **1.6.92:** Upstream-Merge **Tasmota 16.1.0.1** (164 Commits, Plattform espressif32 2026.12.50) mit einer Korrektur für eine mögliche Bootschleife in `delay()` und mehreren Sicherheitskorrekturen; ⚠️ Schaltaufrufe wie `/?m=1&o=1` brauchen einen Referer des Geräts oder `SetOption128 1`; ⚠️ Compiler-Korrektur: globale Variablen namens `r`, `w`, `a`, `RED` ... werden nicht mehr als Konstante gelesen (neu übersetzen); beim erneuten Beitritt wird eine Multicast-Gruppe nicht mehr zuerst verlassen; SMGW-Leser 1.4.1; Beispiele `ahoy_dtu.tc` und `meter_e320_inf.tc`.
- **1.6.91:** **MQTT aus Slot-Tasks** zerstört die Verbindung nicht mehr, Abos kommen nach jeder Neuverbindung wieder; `spawnTask()` in `main()` startet zuverlässig; **`webOn(n, "/url", 1)`** verlangt das Web-Passwort (ABI 37); `webOn`-Seiten auch auf Port 82, 10 statt 7; ⚠️ kein Image hat Matter, Sprache oder I2S-Audio noch fest eingebaut, alles kommt als Plugin.
- **1.6.90:** **OBD2-Logger** liest am Toyota Yaris Hybrid (XP210) die Antriebsbatterie (Ladestand, Pack-Spannung und -Strom, 48 Zellspannungen, Temperaturen), allgemeines Profil für jedes andere Auto, Howto `docs/OBD2_LOGGER_DE.md`; ⚠️ BLE-Benachrichtigungen werden mit Antwort angemeldet (ELM327-BLE-Adapter antworten sonst nie, betrifft alle `bleSpp`-Geräte); `tasm_uptime` läuft nicht mehr nach 49,7 Tagen über (#148); der Aktualisieren-Knopf eines Slots behält den Ort des Programms (#149).
- **1.6.89:** **ESP32-S31: mehrere USB-Laufwerke am Hub** (Stick + Kartenleser als `/usb`, `/usb2`, `/usb3`, eigener MSC-Treiber; wegen der zwei FatFs-Plätze ist immer nur eines eingehängt, Wechsel über den Reiter im Dateimanager). Dateimanager (Tasmota und TinyC): alle Quellen nebeneinander, aktive markiert; TinyC-Dateimanager mit USB2/USB3. Neue Galerie-Seite „Werkzeuge“.
- **1.6.88:** erstes Image für den **ESP32-S31** (`tinyc32s31`, 16 MB, 320 MHz): Audio-Codec ES8389 (I2SAUDIO-Plugin `I2SAUDIO_32r.bin`, Mikrofon und Lautsprecher), USB-Stick als `/usb`, SD-Karte, Bluetooth Classic (SPP) nur in einem eigenen Bau; Kamera und USB-Audio fehlen noch. Dazu rohes BLE-Advertising (`bleAdvRaw`, ABI 36) und der SDR-Sender (GM2.4G-Lampe) für S3/C3.
- **1.6.87:** ein `.tcb` kann **direkt aus dem Plugin-Flash laufen** (Plugin-Typ `xtcb`, `TinyCFlash 1`, `TinyCToFlash` / `TinyCToFs`, ein Knopf je Slot auf `/tc`): keine RAM-Kopie, der Heap behält die Programmgröße (C3: 52 KB frei aus dem RAM, 107 KB aus dem Flash; S3 gleich schnell, C3 etwa 5 % langsamer). Braucht eine Plugin-Partition (`chkpt a<n>`, jederzeit). Der RAM je Slot steht im `TinyC`-Befehl (`Ram`), in der Telemetrie, auf der Hauptseite und im Plugin-Menü. ⚠️ Slots, deren Programm im Plugin-Flash liegt, überstehen jetzt einen Neustart (Boot-Prüfung korrigiert).
- **1.6.86:** Upstream-Merge **Tasmota 16.0.0.7** (176 Commits, Plattform espressif32 2026.11.51, PlatformIO Core 6.2.0 oder neuer), Kameraseite mit Bildbox fester Größe, die weiße Blitz-LED der AI-Thinker als Nachtlicht (`webcam_tinyc.tc`), das Audio-Plugin auf einem klassischen ESP32 mit Kamera nimmt I2S-Port 1, der SML-CRC-Modus (`=soC`) überspringt Einträge am Telegrammende nicht mehr (Hans/ottelo).
- **1.6.85:** SML-Familie von ottelo (Gas-/Wasserdurchfluss in `/pwr` und per MQTT, CT002-Korrekturen), der Upload-Server (Port 83) wiederholt einen kurzen Schreibvorgang, EEBUS-SteuVE-Firmware v043 (eingehende Schreibzugriffe gegen SPINE geprüft) und `steuve.tc` v024, Beispiel `mpu9250_probe.tc`.
- **1.6.84:** EEBUS-SteuVE-Firmware v041/v042 und Steuerbox v247 (keyId-Paare, nie eine Freigabe mit 0 W, tote Verbindungs-Slots werden geräumt), SMGW-Doku 1.2.2, die Push-Prüfung `pre_push_secrets.py` läuft aus einem Git-Worktree, neu `scripts/check_push_full.py`.
- **1.6.83:** ⚠️ EEBUS-Steuerbox v246 und SteuVE-Firmware v040, gegen die LPC-/SPINE-/SHIP-Testspezifikationen geprüft (eine SteuVE verlangt jetzt auch ein Binding für DeviceConfiguration: Update-Reihenfolge im Changelog), `tls_mini` `TlsPeerCertDer()`, IDE-Meldungen bei abgebrochenem Web-Passwort und bei `smgw.local`, `/tc_api?cmd=writefile` kürzt eine Datei bei leerem Body nicht mehr auf 0 Bytes, neues Image `tinyc32s3-eth-smgw`, FPS-Zeilen der Kamera.
- **1.6.82:** SMGW-Leser 1.2.0 (Gateway-Logbuch, Login-Schalter, Tarifvarianten), ⚠️ IDE-Compiler: `OnMqttData` fehlte in der Callback-Liste (Programme, die es nutzen, neu übersetzen), Warnung für Callbacks, die nie aufgerufen werden.
- **1.6.81:** ⚠️ ESP32-S3: **Matter ist ein Plugin** in `tinyc32s3.bin` (-33,5 KB statischer RAM; `tinyc32s3-matter.bin` hat es eingebaut), ⚠️ S3-IDLE-Task-Stack 3072 statt 1024 (kein `Stack canary (IDLE0)` mehr unter Last), mDNS stürzt nach dem Neuaufbau der WLAN-Schnittstelle nicht mehr ab, ⚠️ ein Web-Passwort schützt jetzt Uploads und Port 83, ⚠️ TinyC-Kameras brauchen die Angabe des Boards (`-DBOARD_...`), Waveshare ESP32-S3-CAM, EEBUS-SteuVE v033.
- **1.6.80:** das `plain`-Image für den klassischen ESP32 wird **ohne Bluetooth im SDK** gebaut: **+36 KB internen Heap** (102 -> 144 KB frei nach dem Start; mit serafma gefunden, #142), ein **Hardware-Impulszähler** `pcntBegin` / `pcntRead` / `pcntClear` / `pcntEnd` mit Glitchfilter (ABI 35, für verrauschte Radgeber), der SMGW-Leser fertig (Anleitung v016, Seite v069), der WAVE ROVER mit Getriebe-Gebermotoren (1078 Ticks je Umdrehung).
- **1.6.79:** der Upload-Server hält keinen 8-KB-Task mehr am Leben (mehr freier RAM im Ruhezustand), ⚠️ jeder Programmstart verliert kein 1 KB RAM mehr, `TinyCStack` / `TinyCHeap` zeigen Tasks und Strukturgrößen, `TinyCTlsGueltig` (Zertifikatsgültigkeit für Smart-Meter-Gateways), PCA9685-Servotreiber, EEBUS-Seiten mit Reiter "Status", neu gebaute `eebus-eth`-Images.
- **1.6.78:** UDP-Port und serielle Schnittstellen werden nicht mehr geschlossen, wenn ein ANDERER Slot geladen oder angehalten wird (#142), ESP-NOW für Batterietaster und Pakete zwischen Geräten (ABI 34), GPIO16/17 ohne PSRAM nutzbar, WAVE ROVER am echten Rover (Radgeber, Joystick-Seite als Datei), SMGW-Leser und EEBUS-Updates von Andreas, `TinyCTlsCert`, Programme über 64 KB, LD19-Lidar-Treiber, Elementlesen eines Textes über einen `char[]`-Parameter — siehe [CHANGELOG.md](CHANGELOG.md).
- **1.6.77:** USB-Host auf dem ESP32-S3 (USB-Stick als `/usb`, USB-Audio-Stick für Wiedergabe und Mikrofon, FTDI, Hub), TinyC-Dateimanager (Flash/SD/USB, Drag and Drop, Umbenennen, Bearbeiten, `.pvs` → CSV, läuft in jedem Slot mit Knopf auf der Hauptseite), `webOn()` wird vom registrierenden Slot beantwortet, `.secret`-Dateien bleiben im Gerät, EEBUS-Identität sichern — siehe [CHANGELOG.md](CHANGELOG.md).
- **1.6.76:** `sensorGetNaN()` / `isNan()` (fehlender Sensorwert ist NaN statt 0), große Uploads halten die Slots nur noch beim Schreiben in den Flash an, eBUS-Slave-Antworten werden per CRC geprüft, `tcpSelect()` je Slot — siehe [CHANGELOG.md](CHANGELOG.md).
- **Upstream-Merge: Tasmota 16.0.0.1 (1.6.75)** — der Fork ist mit arendst/development vom 25.10.2026 zusammengeführt (Arduino-Core 3.3.12, IDF 5.5.5, Plattform 2026.09.50) und teilt jetzt echte Git-Historie mit Upstream. Zum Bauen ist PlatformIO Core ≥ 6.2.0 nötig. Ebenfalls dabei: EEBUS Steuerbox v216 / SteuVE v025 (Betriebslogbuch auf der SD, SKI aus dem Zertifikat, mDNS mit IPv4), Einzelheiten im [CHANGELOG.md](CHANGELOG.md).
- **Programmversionen mit Update-Knopf, EEBUS, sicherere Dateien (1.6.74)** — ein Programm kann `// @version: YYYYMMDD_HHMM` tragen; die Slot-Zeile zeigt sie und bietet ein 🔄-Update, wenn das Repository eine neuere hat, und die Repository-Liste zeigt `Name · Datum` (Idee und Format von ottelo). Eine neue Fassung eines Skripts unter neuem Dateinamen behält ihre gespeicherten Werte (gleicher `@name`). ⚠️ Ein OTA-Update löscht die Heap-Arrays der persist-Variablen nicht mehr (die Diagramme), Dateinamen bis 58 Zeichen sind auf dem ESP32 sicher (längere wurden gekürzt und konnten das Programm zerstören), das IDE-Update fällt auf den Flash zurück, wenn die SD-Karte das Schreiben abbricht, und `tasmDefer` meldet ein verworfenes Kommando. Die EEBUS-Steuerbox (`xdrv_126`) und die steuerbare Verbrauchseinrichtung SteuVE (`xdrv_128`) von Andreas sind dabei, mit fertigen Images für ESP32-S3 + Ethernet (W5500); SML bekam die Modbus-TCP-Transaktionsnummer (Andreas) und Domoticz-Werte nach Einheit (ottelo).
- **Dateien aufs NAS, überall dieselben Beispielnamen (1.6.73)** — `common/nas_backup.tc` verschiebt Logdateien und CSVs auf eine FRITZ!NAS und gibt den Platz frei (`nas_log_upload.tc` macht das für Tasmotas `FileLog`); die `/tc`-Seite und das IDE zeigen jedes Beispiel unter demselben Namen und in derselben Reihenfolge; `/tcrepo` (IDE aus dem Repo) ist standardmäßig an.
- **Matter und Apple Home laufen wieder stabil (1.6.72)** — nach einem iPadOS-/HomePod-Update hat Apple alle 44 s neu abonniert, die Sitzungen häuften sich, bis das Gerät einfror; Live-Berichte gehen jetzt als eigener Austausch hinaus, tote Sitzungen werden verworfen. Die Matter-Plugins müssen neu geladen werden (S3: neue Firmware).
- **`tasmCmd` liefert die Antwort wieder (1.6.72)** — seit dem letzten Tasmota-Kern-Update kamen 0 Byte zurück, und ein zur Laufzeit gebauter Befehl wurde bei 127 Zeichen gekürzt und aus einem `byte[]` falsch gelesen.
- **Kamera (1.6.72)** — die Personenerkennung scheitert nicht mehr bei jeder zweiten Prüfung (Bewegungs- und Personenerkennung zerlegten das JPEG gleichzeitig); `Sleep 0` im Kameraskript beseitigt die Lücken von 1–1,7 s im Strom; Safari liest den Strom selbst. DFRobot-Bau 72 KB kleiner.
- **SML-Familie und CT002 (1.6.72, von ottelo)** — `CTOFFSET` / `CTLIMIT`, ein im Betrieb änderbarer PV-Emulator-Offset mit Home-Assistant-Anbindung und die Marstek-CT002-Anmeldeseite für den ESP8266-Scripter.
- **Sprachausgabe als Plugin (1.6.71)** — `PICOTTS_32.bin` gibt `I2STTS` eine Stimme, ohne dass die Firmware eigens gebaut werden muss (Deutsch, Englisch und vier weitere Sprachen); `chkpt a8` schafft Platz für Audio-, Sprach- und Matter-Plugin zusammen (`docs/PICOTTS_PLUGIN_DE.md`).
- **Strings werden nicht mehr still gekürzt (1.6.70)** — jede Kürzung steht im Log, kleine Arrays können ihre Nachbarn nicht mehr überschreiben, `WebChartJS` hat keine Längengrenze, und `TinyCStrict 1` hält ein Skript bei einer Kürzung an. **Matter** ist auf jedem Chip ein Plugin (S3 seit 1.6.81, nach 1.6.90 gibt es keine Variante mit eingebautem Matter mehr) (`docs/MATTER_PLUGIN_DE.md`).
- **FTP-Client (1.6.68)** — `ftpOpen` / `ftpPut` / `ftpPutStr` (ersetzen oder anhängen) / `ftpGet` / `ftpList` / … — z. B. führt ein Logger seine Tabelle auf dem FRITZ!NAS. Siehe `examples/ftp_log.tc`, `examples/ftp_browse.tc`.
- **ESP32 als USB-Host (1.6.67)** — eine serielle Verbindung zu einem Gerät mit eingebautem FTDI (S3/S2, Custom Build); `serialReadArray` liest einen ganzen Block in einem Aufruf.
- **Gepackte Arrays (1.6.56 – 1.6.62)** — `byte[]` braucht ein Viertel des Speichers von `char[]` und ersetzt es vollständig (alle String-Funktionen, `%s`, `persist`, Struct-Felder); `int16[]` / `uint16[]` brauchen die Hälfte von `int[]`. `WebChartQ` speist Diagramme aus `byte[]`.
- **Schnellere VM (1.6.47, 1.6.66)** — direkt gefädelte Ausführung und Superinstruktionen; die Benchmark-Suite läuft jetzt schneller als Berry auf demselben Chip.
- **Versionen sicher mischen (1.6.47, 1.6.49)** — die Firmware weist Bytecode ab, der neuer ist als sie selbst, und die IDE übersetzt für die ABI des verbundenen Geräts.
- **Persist-Überarbeitung (1.6.43)** — Einträge sind nach Namen geschlüsselt: neue oder umsortierte `persist`-Variablen löschen die gespeicherten Werte nicht mehr, und gespeicherte Arrays kommen zuverlässig zurück.
- **Bluetooth (1.6.46)** — eine bleibende BLE-GATT-Verbindung (`bleSpp*`) und Bluetooth Classic SPP (`spp*`, klassischer ESP32).
- **Beispiele direkt aus dem Repo (1.6.54 – 1.6.67)** — `/tcrepo` installiert ein Beispiel ohne IDE auf dem Gerät; das Repository ist auf `/tc` wählbar.
- **Webseiten und Diagramme (1.6.40 – 1.6.55)** — jedes Skript bekommt auf der Hauptseite einen eigenen Rahmen (`webCard`); Diagramme passen sich der Kartenbreite und dem Telefon an.
- **MQTT (1.6.50, 1.6.51)** — `mqttPublish` mit Laufzeit-Zeichenketten und stillem Senden; vor 1.6.51 waren die MQTT-Syscalls in jedem Build ausgeschnitten.
- **Stabilität** — unter anderem: eine Verklemmung, wenn `httpGet`/`httpPost`/`mailSend` aus `main()` neben einem `TaskLoop()` liefen (1.6.68), Heap-Beschädigung durch das Schrumpfen des Leerlauf-Heaps (1.6.42), Skriptblöcke, die in jedem zweiten Seitenaufbau fehlten (1.6.46), Heap, der beim Entladen eines Slots nicht zurückkam (1.6.53).

## Früher — Was war neu in v1.6.28

- **IDE aus der Konsole aktualisieren** — neuer Befehl `TinyCIde` + ein **Update-IDE**-Button in der TinyC-Konsole (`/tc`) laden das aktuelle `tinyc_ide.html.gz` aus dem Repository und ersetzen die auf dem Gerät ausgelieferte IDE — ohne Dateimanager. Siehe [IDE aus der Konsole aktualisieren](#ide-aus-der-konsole-aktualisieren-ohne-dateimanager).
- **Matter in reinem C (`matter_c`)** — ein von Grund auf neuer Matter-1.4-Stack (kein Berry, kein HomeKit): das Gerät wird in einem `.tc`-Script definiert (`matterAdd` / `matterSetFloat` / `matterName`), gekoppelt wird über die `/mt`-Webseite. Sensoren, Steckdosen, Lampen (inkl. RGB/CCT), Energiezähler, Luftqualität. **Funktioniert mit Apple Home, Google Home UND Amazon Alexa** — inkl. der vollen gemischten Bridge (Aktoren + Sensoren) auf einem Knoten. Siehe `examples/matter_*.tc`.
- **ESP32-S3-Mini-Unterstützung** — Build für das S3-Modul mit 4 MB Flash / 2 MB **Quad-PSRAM** (z. B. Lolin/Wemos S3 Mini, Chip ESP32-S3FH4R2); ein kompakter Dual-Core-Matter-Host. Siehe [TinyC_Custom_Builds.md](TinyC_Custom_Builds.md).
- **Bluetooth-LE-Scripting** (`USE_TINYC_BLE`) — `bleScan` + GATT-Client (`bleTarget` / `bleReadStart` / …); liest z. B. eine Etekcity-ESF37-Körperfettwaage. Siehe `examples/ble_scan.tc`.
- **eBUS-Active-Master** (`USE_SML_EBUS_MASTER`, xsns_53) — nicht-gebroadcastete eBUS-Werte via `smlWrite` abfragen, Arbitrierung vom Adapter erledigt.
- **Tasmota Workbench** — das Begleit-Tool für Mac/Windows/Linux (`utils/tasmota_workbench/`): serieller + UDP-Syslog-Monitor, LAN-Gerätescanner mit **Sensor- und Relais/Lampen-Erkennung pro Gerät**, OTA-Flasher und Multicast-Share-Monitor.

## Früher — Was war neu in v1.6.14

- **DMX512-TX via RMT** — `dmxInit(gpio)` (ein GPIO, kein UART belegt). Der Frame wird als `rmt_symbol_word_t[]` aufgebaut und über `rmt_new_tx_channel` + Copy-Encoder mit 1 MHz hardware-getaktet ausgegeben (BREAK/MAB/250 kBaud, kein Busy-Wait). Alle UARTs bleiben frei für SML/Modbus/`tc_serial`. 30-Sekunden-Watchdog zwingt auf Null, damit ein Heizstab-Dimmer sicher abschalten kann. Siehe `examples/dmx_dimmer_panel.tc`.
- **Boot-Loop-False-Positive-Fix (1.6.11)** — schnelle `Restart 1`-Folgen markieren die vier Slots nicht mehr fälschlich als `autoexec=0`. Echte PANIC/WDT/BROWNOUT-Loops lösen die Schutzlogik weiterhin aus.
- **Persist-`.pvs.bak`-Sicherheitsnetz (1.6.10)** — jeder erfolgreiche Persist-Schreibvorgang behält den vorherigen Stand als `slot-N_<name>.pvs.bak`; ein einfaches `cp` stellt einen layout-hash-gelöschten Zustand ohne JSON-Restore wieder her.
- **WebOn/WebUI-Halted-Wait-Fix (1.6.10)** — `webOn()`-Callbacks liefern keinen spuriosen `503` mehr, wenn die VM während des Page-Pollings auf dem anderen Core kurz angehalten ist.
- **IDE injiziert `TC_RELEASE` + `TC_MAX_HEAP` automatisch** — `bundle.py` liest beide beim Bundeln aus `xdrv_124_tinyc_vm.h`, sodass Banner-Version und Heap-Warnschwelle immer zur Firmware passen. Das Heap-Budget ist jetzt eine *Warnung*, kein harter Block — das Gerät entscheidet.
- **Neues Beispiel: `persist_array_file`** — Script-verwaltete Binär-Persistenz via `fileReadBin` / `fileWriteBin` für Puffer, die größer sind als das `persist`-Slot-Budget. (Für menschenlesbare Textspeicherung `fileReadArray` / `fileWriteArray` verwenden — diese lesen/schreiben **Float**-Werte als TAB-getrennte CSV.)
- **`serial_monitor`-Utility — große Überarbeitung** — Windows- und Linux-Unterstützung, OTA-Flasher (LAN-Scan -> `OtaUrl` + `Upgrade`), serieller esptool-Flasher mit `--no-stub`-Fallback, ESP32-Partitionstabelle in der Gerätekarte, isolierte esptool-Installation. Liegt unter `tasmota/tinyc/utils/serial_monitor/`.

## Tasmota mit TinyC bauen

In `user_config_override.h` hinzufügen:

```c
#define USE_TINYC           // TinyC VM aktivieren (XDRV_124)
#define USE_TINYC_IDE       // Browser-IDE aktivieren (benoetigt USE_UFILESYS)
```

## Schnellstart

1. `tinyc_ide.html.gz` auf das Flash-Dateisystem des Geräts hochladen (Konsolen > Dateisystem verwalten, oder `http://<geraete-ip>/ufsd`)
2. Die **TinyC-Konsole** unter `http://<geraete-ip>/tc` öffnen und **Open IDE** klicken (die IDE wird auf einem Hintergrund-Task ausgeliefert, Port 82 auf ESP32)
3. Code schreiben, **Ctrl+Enter** zum Kompilieren, **Ctrl+Shift+Enter** zum Ausführen

Die TinyC-Konsole (`/tc`) ist die Steuerseite pro Gerät — VM-Slots, Bytecode laden/hochladen und die IDE-Buttons:

<img src="docs/img/tinyc_console.png" alt="TinyC-Konsole" width="330">

### IDE aus der Konsole aktualisieren (ohne Dateimanager)

Sobald die IDE auf dem Gerät liegt, lässt sie sich direkt aus der **TinyC-Konsole** auf den neuesten Repo-Stand aktualisieren — ohne Dateimanager, ohne PC. **Update IDE** klicken, oder:

```
TinyCIde            # neuestes tinyc_ide.html.gz aus dem Repo holen
TinyCIde <url>      # …oder von einer bestimmten URL (z. B. ein Branch-Build)
```

Es lädt `tinyc_ide.html.gz`, prüft es (gzip-Magic + Größe) und ersetzt die ausgelieferte IDE atomar — ein fehlgeschlagener Download behält die alte. (Der ~190-KB-Schreibvorgang pausiert laufende Scripts kurz.)

Die Browser-IDE selbst — Editor, Kompilieren/Ausführen, Disassembly/AST/Hex/VM-State-Ansichten und die Geräteleiste (IP · Slot · Upload · Run-on-Device):

![TinyC-Browser-IDE](docs/img/tinyc_ide.png)

## Sprache

Standard-C-Subset: `int`, `float`, `char`, `void`, `bool` Datentypen. Kontrollfluss mit `if/else`, `while`, `for`, `switch/case`, `break`, `continue`. Funktionen, 1D- und 2D-Arrays (`char buf[N][M]`, `int grid[R][C]`, `float coef[R][C]` — automatische Heap-Promotion über 16 Elementen), Structs, `#define`-Präprozessor, `// Zeile` und `/* Block */` Kommentare. Keine Pointer.

## Tasmota-Integration

Callbacks werden automatisch aus Tasmotas Hauptschleife aufgerufen:

| Callback | Wann | Verwendung |
|---|---|---|
| `EveryLoop()` | Jede Hauptschleife (~1-5ms) | Ultraschnelles Polling, Bit-Banging |
| `Every50ms()` | Alle 50ms | Schnelle I/O, Funk-Polling |
| `EverySecond()` | Jede Sekunde | Sensor-Abfrage, Status-Updates |
| `JsonCall()` | MQTT-Telemetrie | JSON anfügen via `responseAppend()` |
| `WebCall()` | Web-Seiten-Aktualisierung | Sensor-Zeilen via `webSend()` |
| `WebPage()` | Seitenaufruf (einmalig) | Charts, eigenes HTML |
| `UdpCall()` | UDP-Paket empfangen | Gerätekommunikation |
| `TaskLoop()` | FreeRTOS-Task (ESP32) | Hintergrundschleife mit `delay()` |
| `TouchButton(btn, val)` | Touch-Ereignis | GFX-Button/Slider-Touch-Callback |
| `HomeKitWrite(dev, var, val)` | HomeKit-Schreibzugriff | Lichter, Schalter, Steckdosen aus Apple Home steuern |
| `MatterInvoke(ep, cluster, cmd)` | Matter-Befehl | Controller-Befehle (OnOff/Level/Color) auf eigenen Matter-Endpunkten verarbeiten |
| `Command(char cmd[])` | Eigener Konsolenbefehl | Registrierte Präfix-Befehle verarbeiten (z. B. MP3Play) |
| `OnExit()` | Skript-Stopp | Serielle Ports schließen, Ressourcen freigeben |

`main()` wird zuerst ausgeführt (in einem FreeRTOS-Task auf ESP32, mit voller `delay()`-Unterstützung). Nach Rückkehr von `main()` bleiben Globale erhalten und Callbacks werden aktiviert. Wenn `TaskLoop()` definiert ist, läuft es unabhängig vom Haupt-Thread weiter.

## Eingebaute Funktionen

**GPIO:** `pinMode`, `digitalWrite`, `digitalRead`, `analogRead`, `analogWrite`, `gpioInit`
**Timing:** `delay`, `delayMicroseconds`, `millis`, `micros`
**Timer:** `timerStart`, `timerDone`, `timerStop`, `timerRemaining`
**Seriell:** `serialBegin`, `serialPrint`, `serialPrintInt`, `serialPrintFloat`, `serialPrintln`, `serialRead`, `serialAvailable`
**Mathe:** `abs`, `min`, `max`, `map`, `random`, `sqrt`, `sin`, `cos`
**Strings:** `strlen`, `strcpy`, `strcat`, `strcmp`, `printString`, `printStr`, `strToken`, `strSub`, `strFind`
**Format:** `sprintf`, `sprintfAppend` (Typ automatisch erkannt; alt: `sprintfInt`, `sprintfFloat`, `sprintfStr`, `sprintfAppendInt`, `sprintfAppendFloat`, `sprintfAppendStr`)
**I2C:** `i2cRead8`, `i2cWrite8`, `i2cRead`, `i2cWrite`, `i2cExists`, `i2cRead0`, `i2cWrite0`
**SPI:** `spiInit`, `spiSetCS`, `spiTransfer`
**Dateien:** `fileOpen`, `fileClose`, `fileRead`, `fileWrite`, `fileExists`, `fileDelete`, `fileSize`
**Tasmota:** `tasmCmd`, `sensorGet`, `sensorGetNaN`, `isNan`, `responseAppend`, `webSend`, `webFlush`, `addLog`, `addLogLevel`, `addCommand`, `responseCmnd`
**HTTP:** `httpGet`, `httpPost`, `httpHeader`
**FTP:** `ftpOpen`, `ftpClose`, `ftpPut`, `ftpPutStr`, `ftpGet`, `ftpGetStr`, `ftpList`, `ftpSize`, `ftpDelete`, `ftpMkdir`, `ftpRename` — Dateien auf einem FTP-Server (FRITZ!NAS …): schreiben oder anhängen, lesen, auflisten, verwalten
**UDP:** `udpRecv`, `udpReady`, `udpSendArray`, `udpRecvArray`, `udp` (allgemein, Modi 0-7) — skalare `global` Floats senden automatisch bei Zuweisung
**Display:** `dspText`, `dspClear`, `dspPos`, `dspFont`, `dspSize`, `dspColor`, `dspDraw`, `dspPad`, `dspPixel`, `dspLine`, `dspRect`, `dspFillRect`, `dspCircle`, `dspFillCircle`, `dspHLine`, `dspVLine`, `dspRoundRect`, `dspFillRoundRect`, `dspTriangle`, `dspFillTriangle`, `dspDim`, `dspOnOff`, `dspUpdate`, `dspPicture`, `dspWidth`, `dspHeight`, `dspTextWidth`, `dspTextHeight`
**Bildspeicher:** `dspLoadImage`, `dspPushImageRect`, `dspImageWidth`, `dspImageHeight`, `dspImgText`, `dspLoadImageFromCam`, `dspImgTextBurn`, `dspImageToCam` — PSRAM-Bildslots für flimmerfreies Compositing + Cam ↔ Bild Brücke zum Einbrennen von Zeitstempeln/Labels in JPEG-Aufnahmen
**Touch-Buttons:** `dspButton`, `dspTButton`, `dspPButton`, `dspSlider`, `dspButtonState`, `touchButton`
**Audio:** `audioVol`, `audioPlay`, `audioSay`
**WebUI:** `webButton`, `webToggle`, `webSlider`, `webCheckbox`, `webText`, `webNumber`, `webPulldown`, `webRadio`, `webTime`, `webPageLabel`, `webPage`, `webSendFile`, `webOn`, `webHandler`, `webArg`
**SML:** `smlGet`, `smlGetStr`, `smlGetV`, `smlWrite`, `smlRead`, `smlSetBaud`, `smlSetWStr`, `smlSetOptions`, `smlCopy`, `smlApplyPins`, `smlScripterLoad`
**mDNS:** `mdnsRegister`
**System:** `tasm_wifi`, `tasm_mqttcon`, `tasm_teleperiod`, `tasm_uptime`, `tasm_heap`, `tasm_pheap`, `tasm_maxblock`, `tasm_frag`, `tasm_power`, `tasm_dimmer`, `tasm_temp`, `tasm_hum`, `tasm_hour`, `tasm_minute`, `tasm_second`, `tasm_year`, `tasm_month`, `tasm_day`, `tasm_wday`, `tasm_cw`, `tasm_sunrise`, `tasm_sunset`, `tasm_time`
**HomeKit:** `hkSetCode`, `hkAdd`, `hkVar`, `hkReady`, `hkStart`, `hkReset`, `hkStop` + Callback `HomeKitWrite(dev, var, val)`
**Matter (ESP32, `USE_MATTER_C`):** `matterReset`, `matterAdd`, `matterCluster`, `matterAttr`, `matterSet`, `matterGet`, `matterStart` + Callback `MatterInvoke(ep, cluster, cmd)` — Matter-Endpunkte (Steckdose, Licht, Sensoren) per Skript deklarieren; die reine C-Engine `matter_c` übernimmt Commissioning + Interaction Model. Schließt HomeKit aus (gleicher Build-Slot). Siehe `examples/matter_plug.tc`, `matter_rgb.tc`
**USB-Host seriell (ESP32-S3/S2, `USE_TINYC_USBSERIAL`):** `usbInit`, `usbState`, `usbOpen(baud)`, `usbAvailable`, `usbRead`, `usbWrite`, `usbClose`, `usbDeinit`, `usbInfo` — der ESP32 als USB-**Host** für einen FT232R: erreicht die serielle Schnittstelle eines Geräts, dessen FTDI fest eingebaut ist. In `TaskLoop()` pumpen; gemessen 22,3 kB/s = 97 % der Leitung bei 230.400 Bd. Siehe `examples/usb_variolab_tcp.tc`
**LED-Streifen:** `setPixels(array, len, offset)` — WS2812/NeoPixel-Streifen; `rgbLed(gpio, 0xRRGGBB)` — einzelne On-Board-WS2812
**I2S-Audio:** `i2sBegin(bclk, lrclk, dout, rate)`, `i2sWrite(pcm, frames)`, `i2sStop` — rohe PCM-Ausgabe (z. B. WAV-Wiedergabe mit `fileReadPCM16`)
**DMX512 (ESP32 via RMT):** `dmxInit(gpio)`, `dmxWrite(channel, value)` — TX-only, hardware-getakteter BREAK/MAB/250 kBaud 8N2, 16 Slots (`TC_DMX_SLOTS`), 30 s All-Zero-Watchdog. Kein UART belegt
**Debug:** `print`, `dumpVM`

## Vordefinierte Konstanten

**Farben (RGB565):** 16 Farben ohne `#define` verfügbar: `BLACK`, `WHITE`, `RED`, `GREEN`, `BLUE`, `YELLOW`, `CYAN`, `MAGENTA`, `ORANGE`, `PURPLE`, `GREY`, `DARKGREY`, `LIGHTGREY`, `DARKGREEN`, `NAVY`, `MAROON`, `OLIVE`

**HomeKit-Typen:** `HK_TEMPERATURE`, `HK_HUMIDITY`, `HK_LIGHT_SENSOR`, `HK_BATTERY`, `HK_CONTACT`, `HK_SWITCH`, `HK_OUTLET`, `HK_LIGHT`

**Datei-Modi:** `r` (Lesen), `w` (Schreiben), `a` (Anhängen) — für `fileOpen()`

**1-Wire:** `owSetPin`, `owReset`, `owWrite`, `owRead`, `owWriteBit`, `owReadBit`, `owSearchReset`, `owSearch`
**TCP:** `tcpServer`, `tcpClose`, `tcpAvailable`, `tcpRead`, `tcpWrite`, `tcpReadArray`, `tcpWriteArray`, `tcpConnect`, `tcpDisconnect`, `tcpConnected`, `tcpSelect` (4 parallele Client-Slots)
**MQTT:** `mqttSubscribe`, `mqttUnsubscribe`, `mqttPublish` + `OnMqttData(topic, payload)` Callback (10 Abos, `#` Präfix-Wildcard)
**Dynamische Tasks (ESP32):** `spawnTask`, `killTask`, `taskRunning` — bis zu 4 parallele benannte FreeRTOS-Tasks, die den VM-Zustand des Aufrufers teilen (einmalige verzögerte Jobs, parallele Downloader, tötbare Worker)
**Cross-VM Share (ESP32):** `shareSetInt`/`shareGetInt`, `shareSetFloat`/`shareGetFloat`, `shareSetStr`/`shareGetStr`, `shareHas`, `shareDelete` — 32-Einträge-Tabelle (treiber-global, Mutex-geschützt) zum Austausch von Skalaren/Strings zwischen TinyC-Slots, wenn ein Programm auf zwei Slots aufgeteilt werden muss. Lesezugriff auf fehlende Schlüssel liefert `0`/`0.0`/`""` ohne Fehler
**Tiefschlaf:** `deepSleep`, `deepSleepGpio`, `wakeupCause`
**E-Mail:** `mailBody`, `mailAttach`, `mailSend`
**Persist:** `persist` Schlüsselwort für automatisch gespeicherte Variablen, `saveVars` für manuelles Speichern
**Watch:** `watch` Schlüsselwort für Änderungserkennung, `changed`, `delta`, `written`, `snapshot`
**HomeKit:** `hkSetCode`, `hkAdd`, `hkVar`, `hkReady`, `hkStart`, `hkReset`, `hkStop` + Callback `HomeKitWrite(dev, var, val)`
**Matter (ESP32, `USE_MATTER_C`):** `matterReset`, `matterAdd`, `matterCluster`, `matterAttr`, `matterSet`, `matterGet`, `matterStart` + Callback `MatterInvoke(ep, cluster, cmd)` — Matter-Endpunkte (Steckdose, Licht, Sensoren) per Skript deklarieren; die reine C-Engine `matter_c` übernimmt Commissioning + Interaction Model. Schließt HomeKit aus (gleicher Build-Slot). Siehe `examples/matter_plug.tc`, `matter_rgb.tc`
**LED-Streifen:** `setPixels(array, len, offset)` — WS2812/NeoPixel-Streifen; `rgbLed(gpio, 0xRRGGBB)` — einzelne On-Board-WS2812
**I2S-Audio:** `i2sBegin(bclk, lrclk, dout, rate)`, `i2sWrite(pcm, frames)`, `i2sStop` — rohe PCM-Ausgabe (z. B. WAV-Wiedergabe mit `fileReadPCM16`)
**DMX512 (ESP32 via RMT):** `dmxInit(gpio)`, `dmxWrite(channel, value)` — TX-only, hardware-getakteter BREAK/MAB/250 kBaud 8N2, 16 Slots (`TC_DMX_SLOTS`), 30 s All-Zero-Watchdog. Kein UART belegt
**Debug:** `print`, `dumpVM`

## Tasmota-Befehle

| Befehl | Beschreibung |
|---|---|
| `TinyC` | VM-Status anzeigen (alle Slots) |
| `TinyCRun [s] [/f]` | Slot s starten (Standard 0), optional /f laden |
| `TinyCStop [s]` | Slot s stoppen (Standard 0) |
| `TinyCReset [s]` | Slot s zurücksetzen (Standard 0) |
| `TinyCExec <n>` | Instruktionen pro Tick setzen (Standard 1000) |
| `TinyCInfo 0\|1` | VM-Statuszeilen auf Hauptseite ein-/ausblenden |
| `TinyCIde [url]` | Browser-IDE aus dem Repo (oder einer URL) aktualisieren — ersetzt `/tinyc_ide.html.gz`, kein Dateimanager nötig (benötigt `USE_UFILESYS`) |
| `TinyCChkpt` | Partitionstabelle anzeigen (nur ESP32) |
| `TinyCChkpt p` | App-Partition automatisch verkleinern, Dateisystem vergrößern. **Achtung: Dateisystem wird formatiert!** |
| `TinyCChkpt p <KB>` | App-Partition auf bestimmte Größe in KB setzen |

REST-API: `http://<ip>/tc_api?cmd=run`, `cmd=stop`, `cmd=status` (mit `slot=` Parameter)

## VM-Limits

| Ressource | ESP8266 | ESP32 |
|---|---|---|
| Stack-Tiefe | 64 | 256 |
| Aufruf-Frames | 8 | 32 |
| Globale | 64 | 512 |
| Konstanten | 64 | 1024 |
| Konst.-Daten | 512 B | dynamisch (DRAM, fällt auf PSRAM zurück) |
| Code-Größe | 4 KB | 128 KB (DRAM, fällt auf PSRAM zurück) |
| Heap | 8 KB | 64 KB |
| Heap-Handles | 8 | 128 |

> **ESP8266-Einschränkung:** Der ESP8266 hat sehr wenig RAM (~40 KB freier Heap). TinyC funktioniert für einfache Skripte (Sensoren lesen, MQTT, einfache Automatisierung), aber Programme mit Heap-Arrays, WS2812-LED-Streifen oder IR zusammen mit der Tasmota-Web-Oberfläche führen zu Instabilität wegen Speicherknappheit. Für alles über triviale Skripte hinaus ESP32, ESP32-S3 oder ESP32-C3 verwenden.

## Beispiele

Siehe [`examples/`](examples/) für 250+ vollständige Programme. **Die ganze Liste, nach Gruppen, mit je einem Satz Erklärung: [docs/EXAMPLES.md](docs/EXAMPLES.md)** (englisch). Highlights:

**I2C-Sensoren:**
- **bme280** / **bmp280** / **bmx280** — Bosch Umweltsensoren (Temperatur, Feuchte, Druck)
- **sht31** — Temperatur/Feuchte (Dual-Bus-Scan, Adress-Claiming)
- **scd30** — CO2-Sensor mit Auto-Kalibrierung
- **sgp30** — VOC/eCO2 Luftqualität
- **sps30** — Feinstaubsensor
- **vl53l0x** — Laser Time-of-Flight Abstandsmessung (VLMode/VLBudget/VLStatus Befehle)
- **mlx90614** — Infrarot-Thermometer (berührungslos)
- **tcs34725** — RGB-Farbsensor
- **veml6075** — UV-Index-Sensor
- **ltr308** — Umgebungslichtsensor
- **ads1115** — 16-Bit ADC
- **lcd_i2c** — HD44780 LCD mit Konsolenbefehlen

**Display:**
- **display_demo** — Sensor-Dashboard für ILI9488
- **sunton_display** / **guiton_display** — Sunton/Guition Board-Demos
- **epaper29** — E-Paper 2.9" Treiber
- **text_on_image** — Flimmerfreies Text-Compositing auf JPEG-Hintergründen
- **analog_clock** — Analoguhr mit Datumsanzeige
- **lcd_chart** / **live_chart** / **chart_types** — Verschiedene Chart-Stile
- **touch_buttons** — GFX Touch-Button/Slider Demo

**Protokolle & Hardware:**
- **bresser** / **bresser_chart** — CC1101 868 MHz Wetterstation-Empfänger
- **onewire** — 1-Wire Bus: DS18B20 + DS2406/DS2413/DS2408, GPIO und DS2480B Modi
- **max31855** — SPI Thermoelement-Leser
- **dysv17f** — DY-SV17F MP3-Player (seriell TX, Konsolenbefehle)
- **camera** / **webcam** — ESP32-Kamera-Treiber

**Energie & Automatisierung:**
- **core2_energy** — M5Stack Core2 Energiemonitor mit Shelly 3EM
- **ecotracker** — Energieerfassung mit Tageszählern
- **powerwall** — Tesla Powerwall API

**Web & Kommunikation:**
- **web_buttons** / **web_handler** / **webui_demo** — Eigene Web-Oberflächen
- **homekit_demo** / **homekit_office** — Apple HomeKit Integration
- **matter_plug** — Matter On/Off-Steckdose (Relais) über die reine C-Engine `matter_c`
- **matter_rgb** — Matter Dual-Endpunkt: On/Off-Steckdose + Extended Color Light auf On-Board-WS2812 (HSV→RGB)
- **udp** — Multicast-Datenaustausch zwischen Geräten

**Grundlagen:**
- **blink**, **callbacks**, **benchmark**, **fibonacci**, **sort**, **strings**, **file_io**, **sensor_read**, **editor**, **watch_demo**

## Smart Meter, PV und EEBUS — Seiten unserer Mitentwickler

**Smart Meter und PV (SML) — ottelo.** Fertige SML-Programme und Images mit ausführlichen Anleitungen (DE/EN):
[Übersicht](https://ottelo9.github.io/tasmota-sml-script/) · [SML](https://ottelo9.github.io/tasmota-sml-script/sml/) · [Marstek CT002](https://ottelo9.github.io/tasmota-sml-script/ct002/) ·
[EcoTracker / Shelly](https://ottelo9.github.io/tasmota-sml-script/eco_shelly/) · [DFRobot-Kamera](https://ottelo9.github.io/tasmota-sml-script/cam_dfr1154/).
Programme: [tasmota-sml-script](https://github.com/ottelo9/tasmota-sml-script) — auch in der Repository-Box der
`/tc`-Seite wählbar. Firmware-Images: [tasmota-sml-images](https://github.com/ottelo9/tasmota-sml-images).

**EEBUS (Steuerbox und SteuVE) — Andreas (meierchen006).** Ein Tasmota-Gerät als Steuerbox nach § 14a EnWG / § 9 EEG
(`xdrv_126`) oder als steuerbare Verbrauchseinrichtung / SteuVE (`xdrv_128`, mit dem TinyC-Skript `steuve`) für
ein HEMS (Energiemanagementsystem). Fertige Images für ESP32-S3 + Ethernet (W5500): [Release `testing`](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing), `tinyc32s3-eth-*`; Anleitung
[`docs/EEBUS_ETHERNET.md`](docs/EEBUS_ETHERNET.md); Beschreibung der SteuVE
[`xdrv_128_eebus_steuve.md`](../../info/xdrv_128_eebus_steuve.md); **Testgeräte, nicht zertifiziert** — sie dienen dazu, die EEBUS-Kommunikation mit einem HEMS (Energiemanagementsystem) zu prüfen, und
ersetzen weder die Steuerbox des Messstellenbetreibers noch ein geprüftes Gerät nach § 14a EnWG; Diskussion im
[photovoltaikforum-Thread](https://www.photovoltaikforum.com/thread/263104-eebus-steuerbox-simulator-auf-tasmota-basis/).

## VS Code Unterstützung

Die `vscode-tinyc` Erweiterung für `.tc` Syntax-Highlighting installieren mit voller TinyC-Schlüsselwort-, Builtin- und Callback-Färbung. Nach `~/.vscode/extensions/tinyc-1.0.0` kopieren oder verlinken.

## Referenz

Vollständige Sprachspezifikation: [TinyC_Reference.md](TinyC_Reference.md) | [Deutsche Version](TinyC_Reference_DE.md)
