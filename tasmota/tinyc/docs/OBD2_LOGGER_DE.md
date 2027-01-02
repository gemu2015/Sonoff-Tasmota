# OBD2-Logger mit TinyC (ELM327 über Bluetooth LE)

Ein ESP32 im Auto liest Livewerte und Fehlercodes aus einem Bluetooth-LE-ELM327-Adapter, zeigt sie auf einer Webseite im
Browser des Handys und schreibt ein CSV-Protokoll. Bei zwei Fahrzeugen liest er auch die Antriebsbatterie (Zellspannungen,
Pack-Spannung und -Strom, Temperaturen). Programm: `examples/obd2_logger.tc`. English: [OBD2_LOGGER.md](OBD2_LOGGER.md).

> **Was getestet ist und was nicht**
> - Toyota Yaris Hybrid (XP210, ab 2020) mit einem Vgate iCar Pro BLE und einem ESP32-S3: **am echten Auto getestet, aber
>   im Stand** (Garage, Motor im Leerlauf). Standardwerte und Batteriewerte laufen.
> - Handy-Hotspot als WLAN des ESP32: mit einem iPhone getestet.
> - **Nicht getestet:** Fahrt, Android (die Schritte unten sind die üblichen), das Profil Hyundai Ioniq Elektro (seine
>   Bytepositionen stammen aus der Erinnerung an Community-Listen und sind nicht überprüft), andere Adapter als der
>   Vgate iCar Pro.
> - Bluetooth-Classic-Adapter (die billigen „Bluetooth 3.0") gehen mit diesem Programm **nicht**, nur BLE-Adapter.

Das Programm **liest nur**: es sendet die Standardabfragen (Dienste 01, 03, 07, 09) und für die Batterie einige
Leseabfragen (Dienst 22). Es löscht nie Fehlercodes und schreibt nie ins Auto.

## 1. Was man braucht

| Teil | Hinweis |
|---|---|
| ESP32 mit BLE | getestet auf einem **ESP32-S3**, Firmware-Umgebung `tinyc32s3-ble`. **ESP32-C6**: Testimage `tinyc32c6-ble.bin` im Release `testing`, läuft auf einem C6 im Simulator und bei der Adaptersuche (114 KB frei), am Auto noch nicht getestet |
| **kein** ESP32-C3 | sein RAM reicht für den Logger zusammen mit Bluetooth nicht: gemessen 9 KB frei bei der Adaptersuche, danach hängt das Gerät. Auf dem C3 läuft nur die Simulation |
| SD-Karte (optional) | für die Protokolldateien; ohne Karte landen sie im internen Flash, etwa 0,3 MB pro Stunde |
| BLE-OBD-II-Adapter | getestet: Vgate iCar Pro „Bluetooth 4.0" (meldet sich als „IOS-Vlink" / „vlink"). Er muss **BLE** sein, nicht Classic und nicht WLAN |
| 5-V-Versorgung für den ESP32 | ein 12-V-auf-USB-Ladegerät fürs Auto. Der Adapter bekommt seinen Strom aus der OBD-Buchse |
| Handy | iPhone oder Android, gebraucht werden nur der Browser und der Hotspot |

## 2. Firmware

Die Umgebung **`tinyc32s3-ble`** bauen und flashen (TinyC plus BLE-Treiber):

```bash
pio run -e tinyc32s3-ble
python3 tasmota/tinyc/utils/ota_flash.py <ip> --env tinyc32s3-ble     # nach dem ersten Flash per USB
```

- Die Firmware muss den Commit **„obd2_logger reads the Yaris XP210 hybrid battery; BLE notify fix"** enthalten. Ohne die
  Korrektur (`tc_ble_spp_sub` schreibt den Benachrichtigungs-Deskriptor mit Antwort) bleibt ein ELM327-BLE-Adapter stumm:
  das Programm schreibt, aber es kommt nichts zurück. Bis ein Release das enthält, aus dem Repository bauen.
- Bricht der Bau mit fehlendem `tc_cam_slot` ab, `-DUSE_TINYC_ESPDL` in `build_unflags` der Umgebung in der eigenen
  `platformio_override.ini` eintragen (der S3-BLE-Bau hat keine Kamera).

Einstellungen in der Tasmota-Konsole, einmalig:

```
SetOption55 1               # mDNS: das Gerät meldet sich als <Hostname>.local
Hostname obd                # beliebiger Name ohne Leerzeichen
SSId1 <Heim-WLAN>           # optional, für Updates zuhause
Password1 <Passwort>
Backlog SSId2 <Handy-Hotspot>; Password2 <Passwort>       # siehe Kapitel 5
WifiConfig 4                # Voreinstellung: wechselt selbst zwischen beiden WLANs, siehe unten
SetOption56 0               # Voreinstellung, siehe unten
```

**Zwei WLANs:** die Voreinstellungen `WifiConfig 4` und `SetOption56 0` behalten. Verschwindet das aktive WLAN, wechselt das Gerät
dann selbst zum anderen, im Test nach etwa 20 Sekunden. `WifiConfig 5` mit `SetOption56 1` nicht benutzen (eine frühere Fassung
dieser Anleitung hat das empfohlen): Im Test wurde das zweite WLAN damit nur beim Start gefunden, nicht wenn das erste später
verschwindet.

**Neustart ohne WLAN:** Nach 100 Fehlversuchen startet Tasmota neu, im Test nach 27 Minuten. Mit Autostart macht der Logger danach
in einer neuen Datei weiter. Mit Firmware ab dem 30.12.2026 wartet `WifiConfig 5` ohne Neustart; das passt, wenn nur **ein** WLAN
eingetragen ist. (Getestet auf einem ESP32-C3, nicht im Auto.)

**Der Autostart geht verloren,** wenn das Gerät in den ersten 30 Sekunden nach einem Start zurückgesetzt wird: Der Schutz gegen
Bootschleifen schaltet ihn für alle Programme ab, schreibt `/tinyc.bootloop` und meldet das bei jedem Start im Log. Das kann beim Anlassen
passieren, weil dabei der USB-Strom kurz ausfallen kann. Firmware ab dem 01.01.2027 lässt einen Stromausfall nicht mehr zählen; nach
einem Absturz greift der Schutz weiterhin. Mit älterer Firmware fängt der Logger das nur ab, wenn er beim Ausfall schon lief. Vier Starts von jeweils unter 8 Sekunden hintereinander schalten den Autostart immer noch ab.
`/tinyc.bootloop` zu löschen reicht nicht: den Autostart auf der TinyC-Seite wieder einschalten.

**Log einer Fahrt:** `FileLog 2` schreibt die Konsole ab der ersten Sekunde nach dem Start in `/log01`, `/log02` usw. Danach `FileLog 0`
eingeben, denn diese Dateien nehmen den CSV-Dateien Platz weg. Sie enthalten WLAN-Name und IP-Adressen.

**Name mit `.local`:** Dafür braucht die Firmware mDNS. Das Testimage `tinyc32c6-ble.bin` enthält es seit dem 30.12.2026 (noch auf
keinem Gerät ausprobiert), mit dem älteren die Adresse benutzen.

## 3. Programm laden und am Tisch ausprobieren

Die IDE des Geräts öffnen (`http://<ip>/tc`), das Beispiel **OBD2 Logger (ELM327)** nehmen, übersetzen, in Slot 0 laden und
**Autostart** einschalten. Oder in der Shell:

```bash
bash tasmota/tinyc/scripts/push_tcb.sh tasmota/tinyc/examples/obd2_logger.tc <ip> 0
curl "http://<ip>/tc_api?cmd=autoexec&slot=0&value=1"
```

Das Programm startet in der **Simulation** (`SIM 1`): die Hauptseite des Geräts zeigt die Werte eines erfundenen Hyundai
Ioniq. Das beweist die Kette (Auswertung, Seite, Protokolldatei) ohne Auto. `OBD SIM 0` schaltet auf den echten Adapter und
bleibt nach einem Neustart erhalten.

## 4. Den echten Adapter verbinden

1. Adapter in die OBD-Buchse stecken, **Zündung an** (bei Hybrid oder Elektro: READY). Alle anderen Apps schließen, die mit
   dem Adapter sprechen (Car Scanner, Torque ...): ein BLE-Adapter nimmt **eine** Verbindung an.
2. Konsole: `OBD SIM 0`.
3. Das Programm sucht selbst (20 s suchen, 20 s Pause) nach einer Meldung, deren Name *Link, iCar, OBD, ELM* oder *Vgate*
   enthält, und merkt sich die Adresse. Nach etwa einer Minute zeigt die Hauptseite `OBD adapter: connected`, das Fahrzeug
   (nach VIN) und die Werte.
4. Das Programm nimmt Zufallsadressen an und fragt die Geräte nach ihrem Namen (`BLEAddrFilter 3`, `BLEScan0 1`), denn der
   iCar Pro hat keinen Namen in seiner normalen Meldung. Findet die Suche den Adapter trotzdem nicht, die Adresse von Hand
   geben: den Logger stoppen (beide Programme teilen sich eine Suche), `examples/ble_scan.tc` mit und ohne Strom am Adapter
   starten und die Listen vergleichen, dann den Logger wieder starten und eingeben:
   `OBD MAC aa:bb:cc:dd:ee:ff 1` (die letzte Ziffer ist der Adresstyp, 1 = zufällig; der Scanner zeigt ihn als `type=`).
5. Verbindet er, aber es kommt nichts zurück, nutzt der Adapter andere UUIDs. Nach drei Fehlversuchen schreibt das Programm
   die Dienste des Adapters nach `/obd2_logger.gatt.txt`. Die richtigen in `OBD_SVC`, `OBD_NOTIFY`, `OBD_WRITE` am Anfang des
   Programms eintragen (iCar Pro: `18f0`, `2af0`, `2af1`; andere ELM327-BLE-Adapter nehmen oft `fff0`/`fff1`/`fff2` oder
   ein einzelnes `ffe0`/`ffe1`). `examples/ble_gatt_explore.tc` listet sie ebenfalls auf.

## 5. Das Handy einrichten

Der ESP32 meldet sich im **Hotspot des Handys** an (das Auto hat kein WLAN), das Handy erreicht die Seite also jederzeit.
Der eigene Zugangspunkt von Tasmota ersetzt das nicht: er zeigt nur die WLAN-Einrichtungsseite und endet nach etwa drei
Minuten.

**iPhone**
1. Einstellungen → Persönlicher Hotspot: einschalten, **„Kompatibilität maximieren" AN** (der ESP32 braucht 2,4 GHz).
2. In der Tasmota-Konsole: `Backlog SSId2 <Name des iPhones>; Password2 <Hotspot-Passwort>`. Der Name ist der Name des iPhones,
   genau so geschrieben wie angezeigt (Leerzeichen sind erlaubt).
3. Beim ersten Mal den Bildschirm „Persönlicher Hotspot" offen lassen, sonst meldet der ESP32 „AP antwortet nicht (timeout)".
4. In Safari `http://<Hostname>.local` öffnen (geht mit `SetOption55 1`). Das Gerät kann nach einem Neustart eine andere
   Adresse bekommen, darum den Namen benutzen.

**Android** (die üblichen Schritte, hier nicht getestet)
1. Einstellungen → Hotspot: einschalten, Band **2,4 GHz** (nicht 5 GHz), „automatisch ausschalten, wenn kein Gerät
   verbunden ist" ausschalten.
2. `Backlog SSId2 <Hotspot-Name>; Password2 <Passwort>` in der Tasmota-Konsole.
3. Die Seite in Chrome öffnen. Der Name `.local` wird unter Android unter Umständen nicht aufgelöst; dann die Adresse aus der
   Liste der verbundenen Geräte des Hotspots nehmen (`http://192.168.x.y`).

**Beide:** die Seite auf den Startbildschirm legen (iOS: Teilen → Zum Home-Bildschirm, Chrome: ⋮ → Zum Startbildschirm
hinzufügen), dann reicht ein Fingertipp. Bedienen im Stand, oder den Beifahrer bedienen lassen.

### Ganz ohne Handy und WLAN

Der Logger braucht unterwegs kein Netz, aber **Bluetooth startet sonst erst, wenn ein Netz da ist**. Dafür die Firmware mit
`-DBLE_ESP32_NO_NETWORK_START_SEC=8` in den `build_flags` bauen: dann startet Bluetooth 8 Sekunden nach dem Einschalten auch ohne
WLAN. Auf einem M5Stack Core2 ohne WLAN getestet (Bluetooth-Suche und Uhr, ohne Adapter und nicht im Auto).

- Nur das Heim-WLAN als `SSId1` eintragen, `SSId2` leer lassen, dazu `WifiConfig 5` (siehe Kapitel 2).
- Unterwegs schreibt der Logger das CSV, zu Hause holt man die Dateien über das Heim-WLAN ab.
- Der Adapter wird frühestens nach 8 Sekunden gesucht, das Verbinden dauert noch einmal etwa 10 Sekunden. Das Anlassen selbst
  fehlt im Protokoll, wenn der USB-Anschluss des Autos dabei den Strom abschaltet (im Log steht dann „power on reset“).
- Ohne Display gibt es unterwegs keine Anzeige. Der M5Stack Core2 zeigt die Werte auf seinem Bildschirm und behält auch die
  Uhrzeit (eingebaute Uhr); bei Geräten ohne Uhr gilt die Laufzeit, siehe Kapitel 6.

## 6. Benutzung

Die Hauptseite des Geräts zeigt (Zeilen erscheinen, wenn das Auto den Wert meldet):

| Zeile | Bedeutung |
|---|---|
| Kasten *Fault codes* | **grün** kein Code, **gelb** Code gespeichert, Lampe aus, **rot** das Auto hat die Motorlampe eingeschaltet, grau nicht verbunden. Wie schwer ein Fehler ist, sagt OBD nicht; ABS- und Airbag-Lampe gehören nicht dazu |
| Kasten *OBD connection* | **grün** verbunden, **gelb** Simulator, **rot** nicht verbunden |
| Kästen *VIN*, *Vehicle type* | die Art (Combustion, EV, Hybrid) erscheint nur, wenn das Auto sie meldet (PID 51) oder das Profil bekannt ist |
| Vehicle profile, OBD protocol | welches Profil benutzt wird und welches Protokoll der Adapter gefunden hat |
| Engine speed, Vehicle speed, Coolant, Engine load, Throttle, Intake pressure, Intake air, Battery, Oil temperature, Fuel level, Outside, Fuel rate | die Standardwerte |
| Hybrid battery | Standard-PID 5B, nur der Ladestand |
| Battery charge / power, Pack, Battery temperature, Cells | Antriebsbatterie (Yaris, Ioniq): Ladestand, Leistung, Spannung und Strom, Temperatur, niedrigste ... höchste Zellspannung und die Differenz |
| Log | geschriebene Zeilen, Fehler, Dateiname |

Knöpfe: **Logging on/off**, **Read fault codes** (Dienste 03 und 07; melden mehrere Steuergeräte je mehr als
zwei Codes, wird nur das erste vollständig gelesen), **Set time from phone**.

**Die Uhr** geht nach jedem Start ohne Netz falsch (1970), außer das Gerät hat eine eingebaute Uhr wie der M5Stack Core2. Die erste Spalte des Protokolls ist darum die **Laufzeit
(Uptime)**; *Set time from phone* stellt die Uhr und schreibt eine `#TIME`-Zeile (Uptime und Uhr), damit sich die früheren
Zeilen nachträglich korrigieren lassen.

**Protokolldateien**: `/obd_<Nummer>.csv`, eine Zeile pro Sekunde, solange verbunden und Logging an ist. Jeder Start, bei dem etwas aufgezeichnet wird, bekommt eine neue Nummer, ebenso wenn die Datei groß wird (höchstens 1 MB). Im Konsolenlog steht dann `obd: log file /obd_<Nummer>.csv`. Abholen mit dem
Dateimanager des Geräts (`http://<ip>/ufsd`). Besondere Zeilen beginnen mit `#`. Jede Datei beginnt mit
`#CAR` (Profil, Quelle, VIN) und `#OBD` (Protokollnummer, Protokoll, Fahrzeugart), danach kommen die Spaltennamen; `#DTC`, `#PENDING`, `#MIL` und `#TIME` sind Ereignisse.
**Die VIN entfernen, bevor ein Log veröffentlicht wird**, sie kennzeichnet das Auto.

| Spalte | Einheit |
|---|---|
| `uptime_s`, `time` | Laufzeit in s mit Millisekunden (`42.137`, Zeitpunkt des Schreibens), Uhr |
| `rpm`, `speed_kmh`, `coolant_C`, `load_pct`, `throttle_pct`, `map_kpa`, `intake_C` | |
| `volt_mV` | 12-V-Bordnetz, mV |
| `oil_C`, `fuel_pct`, `ambient_C`, `fuel_rate_cL_h` | Verbrauch in 0,01 L/h |
| `hybbat_pct` | PID 5B |
| `soc_pct`, `pack_dA`, `pack_dV`, `tmax_C`, `tmin_C`, `cellmax_mV`, `cellmin_mV`, `power_W` | Antriebsbatterie: Strom in 0,1 A, Spannung in 0,1 V. Das Vorzeichen des Stroms ist nicht überprüft. Diese Spalten gibt es nur bei Elektro- und Hybridautos (`OBD EV 1`) |

**Vorläufige Codes** sind Fehler, die das Auto gesehen, aber noch nicht bestätigt hat, zum Beispiel gelegentliche; die Lampe bleibt
aus. Der Logger fragt sie regelmäßig ab (Dienst 07), zeigt sie in einem eigenen gelben Kasten und schreibt eine `#PENDING`-Zeile,
sobald sich die Liste ändert (leere Liste: sie sind weg). Ein Code, der auch gespeichert ist, erscheint nur dort. Vorläufige Codes
lösen weder `MILSTOP` noch einen Alarm aus.

**Bleibt nach einem Neustart erhalten:** `MILSTOP`, `SIM`, `CAR`, `EV`, `DISPLAY` und `ALERT`. Nicht erhalten: `SIMLAMP` und `DBG`.

**Stopp bei der Motorlampe:** nach `OBD MILSTOP 1` hält das Log an, sobald die Lampe angeht. Vorher werden die Fehlercodes gelesen
und als `#DTC` und `#MIL` geschrieben, die Zeilen vor dem Fehler werden so nicht überschrieben. Mit dem Knopf geht es weiter,
auch wenn die Lampe noch an ist. `OBD MILSTOP 0` (Voreinstellung) protokolliert weiter.

Konsolenbefehle: `OBD STATUS`, `OBD CFG [NEW]`, `OBD MILSTOP 0|1`, `OBD SIMLAMP 0|1|2|3` (simulierter Fehler: keiner, Code gespeichert, Lampe an, nur vorläufige Codes), `OBD DTC`, `OBD TIMEMARK`, `OBD SIM 0|1`, `OBD FIND` (gemerkten Adapter vergessen),
`OBD MAC <Adresse> [Typ]`, `OBD CAR AUTO|IONIQ|YARIS|GENERIC`, `OBD EV 1|0` (Batterieabfragen an/aus),
`OBD DBG 1|0` (jede Abfrage und Antwort in der Konsole protokollieren), `OBD RAW <Header> <Abfrage>`, `OBD DISPLAY 0|1`,
`OBD ALERT 0|1|2|TEST [1..5]`.

### Eigene Felder: `/obd.cfg`

Welche Standard-PIDs gelesen werden, wie sie heißen und wie sie umgerechnet werden, lässt sich ändern, ohne das Programm anzufassen.
`OBD CFG NEW` schreibt `/obd.cfg` mit den eingebauten Feldern; im Dateimanager bearbeiten, dann das Programm neu starten. Ohne die
Datei gelten die eingebauten Felder. Eine Zeile pro Feld, `#` beginnt einen Kommentar:

```
# PID;CSV name;web name;unit;bytes;mul;div;add;decimals
0C;rpm;Engine speed;rpm;2;1;4;0
05;coolant_C;Coolant;C;1;1;1;-40
42;volt_mV;Battery;V;2;1;1;0;3
```

- **Wert = Rohwert * mul / div + add**, ganze Zahlen. Der Rohwert ist das erste Byte (`bytes` 1) oder die ersten zwei (`bytes` 2) der Antwort.
- Ins CSV kommt diese ganze Zahl; `decimals` (0 bis 3, darf fehlen) setzt nur das Komma auf der Webseite: 13800 mit 3 zeigt `13.800 V`.
- PID: zwei Hexziffern, 02 bis 5F. Höchstens 20 Felder. CSV-Name bis 15, Web-Name bis 19, Einheit bis 7 Zeichen.
- Die ersten beiden Zeilen werden am häufigsten gelesen, dort gehören die schnellen Werte hin.
- Display und Kühlmittelwarnung benutzen die PIDs 0C, 0D, 05, 04, 2F und 42. Fehlen sie in der Datei, fehlen die Werte dort.

Geprüft wird **einmal beim Start**: Zahlenformat, doppelte PIDs und CSV-Namen, Grenzen, verbotene Zeichen. Stimmt etwas nicht, gelten
die eingebauten Felder, und die Seite zeigt den ersten Fehler mit Zeilennummer (`OBD CFG` auch, alle stehen im Konsolenlog). Nach dem
Verbinden zeigt die Seite die PIDs, die das Auto nicht unterstützt; das ist ein Hinweis, kein Fehler.

### Speicherplatz im Log (Wrap-Around)

Alle 30 s prüft das Programm den freien Platz des Dateisystems, auf das es schreibt (SD-Karte, falls vorhanden, sonst der
Flash). Unter **1/16 des Dateisystems** (24 KB bis 512 KB) löscht es die **ältesten** Protokolldateien zuerst (`/obd_<Nummer>.csv`, kleinste Nummer zuerst), bis
wieder Platz ist. Bleibt nur die aktuelle Datei übrig, wird sie verworfen und eine neue begonnen. Ist das Dateisystem danach
immer noch voll (etwas anderes füllt es), **pausiert** das Logging, die Seite und das Display zeigen *LOG FULL*; in ein volles
Dateisystem wird nichts geschrieben. Die Webseite zeigt den freien Platz und wie viele alte Dateien entfernt wurden. Die Grenzen
sind `LOG_MAX_KB` (1024) und `LOG_MIN_FREE_KB` (512) am Anfang des Programms; das sind Obergrenzen.
Eine Datei wird höchstens 1/8 des Dateisystems groß, weniger, wenn andere Dateien den Platz belegen. So geht es auch auf einem
kleinen internen Flash.

### Display und Ton (M5Stack Core2)

Ein Gerät mit Bildschirm zeigt die wichtigsten Werte von selbst, ohne Einstellung im Programm: bei einem Elektro- oder
Hybridauto Ladezustand, Leistung, Packspannung und -strom, Temperaturen, Zellstreuung, Geschwindigkeit und Fehlercodes; bei
jedem anderen Auto Geschwindigkeit, Drehzahl, Kühlmittel, Last, Tank und die 12-V-Spannung. Die Titelzeile zeigt das Auto und
`LIVE` oder `SIM`; die letzte Zeile ist der Log-Zustand und wird **rot**, wenn das Log nicht geschrieben werden kann (SD-Karte
nicht erkannt, Dateisystem voll). Ein Gerät ohne Display zeichnet nichts (`dspWidth()` ist 0). `OBD DISPLAY 0` schaltet den
Bildschirm ab, `OBD DISPLAY 1` wieder an.

Das Programm kann auch per **Ton** warnen. Dieser Teil ist ab Werk **nicht einkompiliert**, weil die meisten Geräte keinen Ton
haben. Wer das Audio-Plugin (`I2SAUDIO`) und einen Lautsprecher hat, entfernt in `obd2_logger.tc` das `//` vor `#define OBD_AUDIO`
und übersetzt selbst; ohne das antwortet `OBD ALERT` nur *no sound in this build*. Dann gilt: `OBD ALERT 1` spricht einen kurzen Satz
(`I2SSay`: *check engine*, *battery low*, *battery warning*, *engine hot*, *adapter lost*), `OBD ALERT 2` spielt je
Warnung eine MP3-Datei: `/obd_mil.mp3` (Fehler), `/obd_soc.mp3` (Ladestand niedrig), `/obd_bat.mp3` (Batteriewerte), `/obd_hot.mp3`
(Kühlmittel), `/obd_lost.mp3` (Adapter weg). Die Dateien selbst in der eigenen Sprache aufnehmen und auf die SD-Karte legen (mono,
44,1 kHz, wenige Sekunden). Fehlt eine, kommt `/alarm.mp3`, und ohne diese der gesprochene Satz. `OBD ALERT 0` ist stumm (Voreinstellung), `OBD ALERT TEST 1` bis `TEST 5` spielen jede Warnung einmal. Gewarnt wird, wenn die Lampe oder
ein Fehlercode erscheint, die Antriebsbatterie unter 20 % oder über 50 C liegt oder ihre Zellen mehr als 150 mV auseinander
liegen, das Kühlmittel über 110 C steigt oder der Adapter nach 30 s Verbindung verloren geht. Jede Warnung wird einmal
gesprochen, bis sie verschwunden ist, mindestens 10 s Abstand. Die Grenzen sind `ALERT_*` am Anfang des Programms.

**Ton auf dem Core2:** das Plugin `I2SAUDIO` installieren, seine Pin-Datei `/I2SAUDIO.cfg` aber *vor* dem ersten `iniz 1` auf das
**interne Flash**-Dateisystem legen (mit `/ufsd?dir=2` das Flash-Verzeichnis öffnen, dann hochladen; auf der SD-Karte wird nicht
gesucht). Darin muss stehen: `DOUT,2`, `BCK,12`, `WS,0` sowie `DIN/PDD,255`, `PDC,255`, `MC,255`, `APWR,255`. Fehlt sie, nimmt das
Plugin seine Vorgabe-Pins GPIO 16/17, und das sind beim Core2 die PSRAM-Leitungen: das Gerät stürzt sofort ab. Auch `display.ini`
gehört auf das Flash. Auf der Plugin-Seite *Autostart* ankreuzen, sonst startet das Plugin nach einem Neustart nicht und die Alarme
bleiben stumm.

## 7. An das eigene Auto anpassen

### A. Jedes Auto: nichts zu tun

Bei unbekannter VIN bekommt das Auto das **allgemeine Profil** (3): alle Standardwerte, Fehlercodes und das Protokoll
laufen an jedem OBD-II-Auto. Werte, die das Auto nicht meldet, werden einfach nicht angezeigt.

### B. Zusatzwerte (Batterie, ...): ein Profil ergänzen

Herstellerwerte sind nicht genormt. Das Programm hat zwei Profile als Beispiel (Yaris: läuft, Ioniq: ungeprüft). So kommt
das eigene Auto dazu:

**1. Die Abfragen finden.** Die offenen Signallisten des Projekts OBDb führen sie je Modell auf, zum Beispiel
`github.com/OBDb/Toyota-Yaris`, Datei `signalsets/v3/default.json`. Ein Eintrag sieht so aus (gekürzt):

```json
{ "hdr": "747", "rax": "74F", "cmd": {"22": "182E"},
  "signals": [ { "id": "YARIS_HVBAT_C01_V",
                 "fmt": { "len": 16, "mul": 5, "div": 65535, "unit": "volts" } } ] }
```

`hdr` ist die Adresse, die man fragt, `rax` die, die antwortet, `cmd` der Dienst mit seiner Kennung. Signale mit
`"dbg": true` sind nicht bestätigt, `filter.from` nennt das erste Modelljahr.

**2. Die Abfrage am eigenen Auto ausprobieren** (Zündung an, nur lesend):

```
OBD RAW 747 22182E
```

Die Antwort steht nach einigen Sekunden in `/obd_raw.txt` (`http://<ip>/ufsd`):

```
856 2026-12-21T15:08:47 747 22182E : 104 bytes: 62 18 2E B9 0B B8 FB ...
```

`62 18 2E` ist die positive Antwort (Dienst + 0x40, dann die Kennung), danach kommen die Daten. Eine negative Antwort heißt
`7F <Dienst> <Code>`: `31` = Kennung diesem Steuergerät unbekannt, `11`/`12` = Dienst nicht unterstützt, `22` = Bedingungen
nicht erfüllt (mit dem Auto im Zustand READY oder fahrend versuchen), `33` = gesperrt. **0 Bytes** heißt: keiner hat
geantwortet, also falscher `hdr` oder das Steuergerät schläft.

**3. Entschlüsseln.** Mit dem OBDb-Format ist ein Wert `roh * mul / div + add`, wobei `roh` aus `len` Bits ab Bit `bix`
besteht, gezählt ab dem ersten Datenbyte nach den drei Kopfbytes `62 hh ll` (Big-Endian, `"sign": true` heißt
Zweierkomplement). Beispiel, die erste Zelle oben: `B9 0B` = 47371, mal 5, geteilt durch 65535 = 3,614 V. Einen Wert gegen
das Kombiinstrument oder ein zweites Werkzeug prüfen, bevor man der Formel traut.

**4. Ins Programm eintragen.** Alles in `obd2_logger.tc`:

- `yarisDecode()` nach `mycarDecode()` kopieren und die eigenen Antworten in `evVal[]` (unten) entschlüsseln. TinyC-Ganzzahlen
  haben 32 Bit: erst multiplizieren, zuletzt teilen, auf Überlauf achten (`roh * 19531` passt bei 16-Bit-`roh` noch).
- In `evDecode()` für das eigene Profil aufrufen (`if (veh == 4) { mycarDecode(); return; }`).
- In `pollStep()` die eigenen Abfragen in den Block `if (veh == 2) { ... }` eintragen, der die nächste Abfrage wählt, eine je
  Runde.
- In `vinDone()` die ersten Zeichen der eigenen VIN (den Herstellercode) und die Profilnummer ergänzen; in `setVeh()`
  sicherstellen, dass `evOn` dafür 1 ist; in `WebCall()` einen Namen vergeben.

`evVal[]` ist das, was Webseite und CSV schon anzeigen, die Werte erscheinen also ohne weitere Arbeit:

| `evVal[]` | Bedeutung |
|---|---|
| 0 | Ladestand, % |
| 1 | Pack-Strom, 0,1 A |
| 2 | Pack-Spannung, 0,1 V |
| 3, 4 | Temperatur höchste, niedrigste, °C |
| 5, 6 | Zellspannung höchste, niedrigste, mV |
| 7 | Leistung, W (Spannung mal Strom) |

Für mehr oder andere Werte eine Zeile in `WebCall()` und eine Spalte in `EverySecond()` und `logOpen()` ergänzen.

**5. Nie ins Auto schreiben.** `OBD RAW` sendet, was man eintippt. Nur Leseabfragen benutzen. Dienste, die etwas ändern
(2E, 2F, 31, 11, 14, 04, ...), gehören nicht hierher.

**Was am Yaris gelernt wurde**
- Auf eine Abfrage ohne Header (`7DF`) antworten mehrere Steuergeräte, eine Antwort kann also bis zu vier Zeilen haben. Für
  eine Herstellerabfrage schaltet das Programm auf das eine Steuergerät um (`ATSH<hdr>`), fragt und stellt `ATSH7DF` wieder
  her.
- Ältere Toyotas (z. B. Yaris III) antworten im Dienst **21**; der Yaris XP210 antwortet im Dienst **22** und meldet auf die
  alten Abfragen „nicht unterstützt".
- Die Batterie des Yaris XP210 hat 48 Zellen in Reihe. Die **Differenz zwischen höchster und niedrigster Zellspannung** (hier
  5 mV) ist der praktische Gesundheitsanzeiger; einen State-of-Health-Wert gibt es für dieses Auto nicht.

## 8. Probleme

| Anzeichen | Ursache / Abhilfe |
|---|---|
| `searching for the adapter...` | kein Namenstreffer oder außer Reichweite. Die Adresse geben: `OBD MAC ...`. Andere Apps schließen, die den Adapter halten. Den ESP32 nah an den Adapter legen |
| `adapter not in range` | Die Adresse ist gespeichert, aber der Adapter sendet nicht: Er hat keinen Strom, ist zu weit weg oder mit einer Handy-App verbunden. Der Logger verbindet sich von selbst, sobald er ihn hört. Anderer Adapter: `OBD FIND` |
| lange `connecting...` | Adapter gefunden, das Auto antwortet nicht: Zündung aus oder das Auto schläft. `UNABLE TO CONNECT` im Debug-Protokoll bedeutet dasselbe |
| verbunden, aber keine Daten | Firmware ohne die Benachrichtigungs-Korrektur, oder andere UUIDs (Kapitel 4, Punkt 5). `OBD DBG 1` zeigt, was gesendet und empfangen wird |
| `bleGattDump: no client slot free` | NimBLE erlaubt zwei Clients, und der Logger hält sie; auf `OBD SIM 1` stellen, neu starten, dann das GATT-Werkzeug benutzen |
| die Seite lädt nicht | Hotspot: *Kompatibilität maximieren* an, beim ersten Mal den Hotspot-Bildschirm offen lassen; den `.local`-Namen oder die aktuelle Adresse benutzen |
| Zeit 1970 im Protokoll | *Set time from phone* benutzen, oder die Spalte `uptime_s` auswerten |
| Batteriewerte fehlen | das Profil stimmt nicht (`OBD CAR YARIS`), oder das Auto ist nicht READY |
| ein Wert bleibt auf einer alten Zahl | die Werte werden bei jedem Adapterstart gelöscht; bleibt einer stehen, hat das Auto diese Abfrage nicht beantwortet |

Den Adapter aus der Buchse nehmen, wenn das Auto wochenlang steht: er zieht dauernd etwas Strom.
