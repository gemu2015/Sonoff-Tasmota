# OBD2 logger with TinyC (ELM327 over Bluetooth LE)

An ESP32 in the car reads live values and fault codes from a Bluetooth LE ELM327 adapter, shows them on a web page in the
phone's browser and writes a CSV log. For two cars it also reads the traction battery (cell voltages, pack voltage and
current, temperatures). Program: `examples/obd2_logger.tc`. Deutsch: [OBD2_LOGGER_DE.md](OBD2_LOGGER_DE.md).

> **What has been tested, and what has not**
> - Toyota Yaris Hybrid (XP210, 2020+) with a Vgate iCar Pro BLE adapter and an ESP32-S3: **tested on the real car, but
>   parked** (garage, engine idling). Standard values and the battery values work.
> - Phone hotspot as the WiFi of the ESP32: tested with an iPhone.
> - **Not tested:** driving, Android (the steps below are the usual ones), the Hyundai Ioniq Electric profile (its byte
>   positions come from memory of community lists and are unverified), adapters other than the Vgate iCar Pro.
> - Classic Bluetooth ELM327 adapters (the cheap "Bluetooth 3.0" ones) do **not** work with this program, only BLE ones.

The program is **read-only**: it sends the standard requests (modes 01, 03, 07, 09), and for the battery a few read
requests (service 22). It never clears fault codes and never writes to the car.

## 1. What you need

| Part | Notes |
|---|---|
| ESP32 with BLE | tested on an **ESP32-S3**, firmware environment `tinyc32s3-ble`. **ESP32-C6**: test image `tinyc32c6-ble.bin` in the `testing` release, runs on a C6 in the simulation and while searching for the adapter (114 KB free), not yet tested in a car |
| **not** an ESP32-C3 | its RAM is not enough for the logger together with Bluetooth: measured 9 KB free while searching for the adapter, then the device hangs. On the C3 only the simulation works |
| SD card (optional) | for the log files; without a card they go to the internal flash, roughly 0.3 MB per hour |
| BLE OBD-II adapter | tested: Vgate iCar Pro "Bluetooth 4.0" (appears as "IOS-Vlink" / "vlink"). It must be **BLE**, not Classic and not WiFi |
| 5 V supply for the ESP32 | a 12 V to USB car charger. The adapter takes its power from the OBD socket |
| Phone | iPhone or Android, only the browser and the hotspot are needed |

## 2. Firmware

Build and flash the environment **`tinyc32s3-ble`** (TinyC plus the BLE driver):

```bash
pio run -e tinyc32s3-ble
python3 tasmota/tinyc/utils/ota_flash.py <ip> --env tinyc32s3-ble     # after the first USB flash
```

- The firmware must contain the commit **"obd2_logger reads the Yaris XP210 hybrid battery; BLE notify fix"**. Without
  the fix (`tc_ble_spp_sub` writes the notification descriptor with response) an ELM327 BLE adapter stays silent: the
  program writes, but nothing comes back. Until a release contains it, build from the repository.
- If the build stops with a missing `tc_cam_slot`, add `-DUSE_TINYC_ESPDL` to `build_unflags` of the environment in your
  `platformio_override.ini` (the S3 BLE build has no camera).

Settings in the Tasmota console, once:

```
SetOption55 1               # mDNS: the device answers as <hostname>.local
Hostname obd                # any name without spaces
SSId1 <home WiFi>           # optional, for updates at home
Password1 <password>
Backlog SSId2 <phone hotspot>; Password2 <password>       # see chapter 5
WifiConfig 4                # default: changes between the two WiFis by itself, see below
SetOption56 0               # default, see below
```

**Two WiFis:** keep the defaults `WifiConfig 4` and `SetOption56 0`. When the active WiFi disappears, the device then changes to the
other one by itself, in the test after about 20 seconds. Do not use `WifiConfig 5` with `SetOption56 1` (an earlier version of this
guide recommended it): in the test the second WiFi was only found at the start, not when the first one disappeared later on.

**Restart without WiFi:** after 100 failed attempts Tasmota restarts, in the test after 27 minutes. With autostart the logger then goes on
in a new file. With firmware from 30.12.2026 on, `WifiConfig 5` waits without a restart; that fits when only **one** WiFi is set.
(Tested on an ESP32-C3, not in the car.)

**Autostart gets lost** when the device is reset within the first 30 seconds after a start: the boot loop protection switches it off for
every program, writes `/tinyc.bootloop` and says so in the log at every start. Cranking the engine can do that, because it may cut the USB
power for a moment. Firmware from 01.01.2027 on no longer lets a loss of power count; after a crash the protection still works. With older
firmware the logger covers this only if it was already running when the power failed. Four starts
of less than 8 seconds each in a row still switch autostart off. Deleting `/tinyc.bootloop` is not enough: switch autostart on again on the
TinyC page.

**Log of a drive:** `FileLog 2` writes the console to `/log01`, `/log02` ... from the first second after a start. Afterwards set
`FileLog 0`, because these files take room away from the CSV files. They contain the WiFi name and IP addresses.

**`.local` name:** it needs mDNS in the firmware. The test image `tinyc32c6-ble.bin` has it since 30.12.2026 (not yet tried on a
device); with the older one use the address.

## 3. Load the program and try it on the bench

Open the TinyC IDE of the device (`http://<ip>/tc`), take the example **OBD2 Logger (ELM327)**, compile it, upload it to
slot 0 and switch **autostart** on. Or from a shell:

```bash
bash tasmota/tinyc/scripts/push_tcb.sh tasmota/tinyc/examples/obd2_logger.tc <ip> 0
curl "http://<ip>/tc_api?cmd=autoexec&slot=0&value=1"
```

The program starts in **simulation** (`SIM 1`): the main page of the device shows the values of an imaginary Hyundai Ioniq.
That proves the chain (parser, page, log file) without a car. `OBD SIM 0` switches to the real adapter and stays after a
restart.

## 4. Connect the real adapter

1. Plug the adapter into the OBD socket, **ignition on** (for a hybrid or electric car: READY). Close every other app
   that talks to the adapter (Car Scanner, Torque ...): a BLE adapter takes **one** connection.
2. Console: `OBD SIM 0`.
3. The program scans by itself (20 s scan, 20 s pause) for an advert whose name contains *Link, iCar, OBD, ELM* or *Vgate*
   and stores its address. After about a minute the main page shows `OBD adapter: connected`, the vehicle (by VIN) and
   the values.
4. The program accepts random addresses and asks devices for their name (`BLEAddrFilter 3`, `BLEScan0 1`), because the
   iCar Pro has no name in its normal advert. If the scan still does not find the adapter, give the address by hand:
   stop the logger (both programs share one scan), start `examples/ble_scan.tc` with and without the adapter powered
   and compare the lists, then start the logger again and enter
   `OBD MAC aa:bb:cc:dd:ee:ff 1` (the last digit is the address type, 1 = random; the scanner shows it as `type=`).
5. If it connects but nothing comes back, the adapter uses other UUIDs. After three failed attempts the program writes
   the adapter's services to `/obd2_logger.gatt.txt`. Put the right ones into `OBD_SVC`, `OBD_NOTIFY`, `OBD_WRITE` at the top of
   the program (iCar Pro: `18f0`, `2af0`, `2af1`; other ELM327 BLE adapters often use `fff0`/`fff1`/`fff2` or a
   single `ffe0`/`ffe1`). `examples/ble_gatt_explore.tc` lists them too.

## 5. Set up the phone

The ESP32 joins the **phone's hotspot** (the car has no WiFi), so the phone reaches the page at any time. Tasmota's own
access-point mode is no replacement: it only shows the WiFi setup page and ends after about three minutes.

**iPhone**
1. Settings → Personal Hotspot: switch on, **Maximize Compatibility ON** (the ESP32 needs 2.4 GHz).
2. In the Tasmota console: `Backlog SSId2 <name of the iPhone>; Password2 <hotspot password>`. The name is the iPhone's name,
   spelling exactly as shown (spaces are fine).
3. Keep the Personal Hotspot screen open the first time, otherwise the ESP32 reports "AP does not answer (timeout)".
4. Open `http://<hostname>.local` in Safari (works with `SetOption55 1`). The device may get a different address after a
   restart, so use the name.

**Android** (the usual steps, not tested here)
1. Settings → Hotspot: switch on, band **2.4 GHz** (not 5 GHz), switch off "turn off automatically when no device is
   connected".
2. `Backlog SSId2 <hotspot name>; Password2 <password>` in the Tasmota console.
3. Open the page in Chrome. The `.local` name may not resolve on Android; then take the address from the hotspot's list of
   connected devices (`http://192.168.x.y`).

**Both:** add the page to the home screen (iOS Share → Add to Home Screen, Chrome ⋮ → Add to Home screen) for one tap.
Operate it when parked or let a passenger do it.

### Without phone and WiFi

The logger needs no network on the road, but **Bluetooth normally starts only once there is a network**. Build the firmware with
`-DBLE_ESP32_NO_NETWORK_START_SEC=8` in the `build_flags`: Bluetooth then starts 8 seconds after power-on without WiFi, too.
Tested without WiFi on an M5Stack Core2 (Bluetooth scan and clock, without an adapter and not in the car).

- Set only the home WiFi as `SSId1`, leave `SSId2` empty, and use `WifiConfig 5` (see chapter 2).
- On the road the logger writes the CSV, at home you fetch the files over the home WiFi.
- The search for the adapter starts after 8 seconds at the earliest, connecting takes about 10 seconds more. Cranking itself is
  missing in the log when the USB port of the car cuts the power then (the console log shows "power on reset").
- Without a display nothing is shown on the road. The M5Stack Core2 shows the values on its screen and also keeps the time
  (built-in clock); on devices without a clock the uptime counts, see chapter 6.

## 6. Using it

The main page of the device shows (rows appear when the car supports the value):

| Row | Meaning |
|---|---|
| Box *Fault codes* | **green** no code, **yellow** code stored but lamp off, **red** the car has switched the fault lamp on, grey not connected. OBD does not tell how serious a code is; the ABS and airbag lamps are not part of it |
| Box *OBD connection* | **green** connected, **yellow** simulator, **red** not connected |
| Boxes *VIN*, *Vehicle type* | the type (Combustion, EV, Hybrid) only appears if the car reports it (PID 51) or its profile is known |
| Vehicle profile, OBD protocol | which profile is used, and the protocol the adapter found |
| Engine speed, Vehicle speed, Coolant, Engine load, Throttle, Intake pressure, Intake air, Battery, Oil temperature, Fuel level, Outside, Fuel rate | the standard values |
| Hybrid battery | standard PID 5B, only the charge level |
| Battery charge / power, Pack, Battery temperature, Cells | traction battery (Yaris, Ioniq): charge, power, voltage and current, temperature, lowest ... highest cell voltage and the difference |
| Log | rows written, errors, file name |

Buttons: **Logging on/off**, **Read fault codes** (modes 03 and 07; if several control units report more than two codes each, only the first one is read completely),
**Set time from phone**.

**The clock** is wrong (1970) after every start without network, unless the device has a built-in clock like the M5Stack Core2. The first column of the log is therefore the **uptime**;
*Set time from phone* sets the clock and writes a `#TIME` row (uptime and clock) so the earlier rows can be corrected.

**Log files**: `/obd_<number>.csv`, one row per second while connected and logging is on. Every start that records something gets a
new number, also when the file gets big (at most 1 MB). The console log then shows `obd: log file /obd_<number>.csv`. Fetch them with the file manager of the device (`http://<ip>/ufsd`). Special rows start with `#`. Every file begins with
`#CAR` (profile, source, VIN) and `#OBD` (protocol number, protocol, vehicle type), then the column names; `#DTC`, `#PENDING`, `#MIL` and `#TIME` are events.
**Remove the VIN before you publish a log**, it identifies the car.

| Column | Unit |
|---|---|
| `uptime_s`, `time` | uptime in s with milliseconds (`42.137`, time of writing), clock |
| `rpm`, `speed_kmh`, `coolant_C`, `load_pct`, `throttle_pct`, `map_kpa`, `intake_C` | |
| `volt_mV` | 12 V system, mV |
| `oil_C`, `fuel_pct`, `ambient_C`, `fuel_rate_cL_h` | fuel rate in 0.01 L/h |
| `hybbat_pct` | PID 5B |
| `soc_pct`, `pack_dA`, `pack_dV`, `tmax_C`, `tmin_C`, `cellmax_mV`, `cellmin_mV`, `power_W` | traction battery: current in 0.1 A, voltage in 0.1 V. The sign of the current is not verified. Only electric and hybrid cars (`OBD EV 1`) have these columns |

**Pending codes** are faults the car has seen but not confirmed yet, e.g. occasional ones; the lamp stays off. The logger asks for
them regularly (mode 07), shows them in a yellow box of their own and writes a `#PENDING` row whenever the list changes (an empty
list: they are gone). A code that is stored as well is only shown as stored. They do not trigger `MILSTOP` or an alert.

**Kept over a restart:** `MILSTOP`, `SIM`, `CAR`, `EV`, `DISPLAY` and `ALERT`. Not kept: `SIMLAMP` and `DBG`.

**Stop at the fault lamp:** after `OBD MILSTOP 1` the log stops when the lamp comes on. The fault codes are read first and written
as `#DTC` and `#MIL`, so the rows before the fault are not overwritten. Switch logging on again with the button; it then goes
on although the lamp is still on. `OBD MILSTOP 0` (default) keeps logging.

Console commands: `OBD STATUS`, `OBD CFG [NEW]`, `OBD MILSTOP 0|1`, `OBD SIMLAMP 0|1|2|3` (simulated fault: none, code stored, lamp on, pending codes only), `OBD DTC`, `OBD TIMEMARK`, `OBD SIM 0|1`, `OBD FIND` (forget the stored adapter),
`OBD MAC <address> [type]`, `OBD CAR AUTO|IONIQ|YARIS|GENERIC`, `OBD EV 1|0` (battery requests on/off),
`OBD DBG 1|0` (log every request and answer in the console), `OBD RAW <header> <request>`, `OBD DISPLAY 0|1`,
`OBD ALERT 0|1|2|TEST [1..5]`.

### Your own fields: `/obd.cfg`

Which standard PIDs are read, what they are called and how they are scaled can be changed without touching the program.
`OBD CFG NEW` writes `/obd.cfg` with the built-in fields; edit it with the file manager, then restart the program. Without the
file the built-in fields are used. One line per field, `#` starts a comment:

```
# PID;CSV name;web name;unit;bytes;mul;div;add;decimals
0C;rpm;Engine speed;rpm;2;1;4;0
05;coolant_C;Coolant;C;1;1;1;-40
42;volt_mV;Battery;V;2;1;1;0;3
```

- **value = raw * mul / div + add**, whole numbers. `raw` is the first byte (`bytes` 1) or the first two (`bytes` 2) of the answer.
- The CSV gets that whole number; `decimals` (0 to 3, may be left out) only sets the point on the web page: 13800 with 3 shows `13.800 V`.
- PID: two hex digits, 02 to 5F. At most 20 fields. CSV name up to 15, web name up to 19, unit up to 7 characters.
- The first two lines are read most often, so put the fast values there.
- The display and the coolant alert use PIDs 0C, 0D, 05, 04, 2F and 42. Without them in the file those values are missing there.

The file is checked **once at the start**: number format, duplicate PIDs and CSV names, limits, forbidden characters. If anything is
wrong the built-in fields are used, and the page shows the first error with its line number (`OBD CFG` too, the console log has
all of them). Once connected, PIDs the car does not support are listed on the page; that is a hint, not an error.

### Log space (wrap-around)

Every 30 s the program checks the free room of the file system it writes to (SD card if there is one, otherwise the flash).
Below **1/16 of the file system** (24 KB to 512 KB) it deletes the **oldest** log files first (`/obd_<number>.csv`, lowest number first) until there is room
again. If only the current file is left it is dropped and a new one is started. If the file system is still full after
that (something else fills it) logging **pauses** and the page and the display say *LOG FULL*; nothing is written into a
full file system. The web page shows the free room and how many old files were removed. The size of
one file adapts too: 1/8 of the file system, less if other files take the room, at most 1 MB. So it also works on a small internal
flash. The upper limits are `LOG_MAX_KB` (1024) and `LOG_MIN_FREE_KB` (512) at the top of the program.

### Display and sound (M5Stack Core2)

A device with a screen shows the most important values by itself, no setup in the program: for an electric or hybrid car the
battery charge, power, pack voltage and current, temperatures, cell spread, speed and the fault codes; for any other car
speed, engine speed, coolant, load, fuel and the 12 V voltage. The title bar shows the car and `LIVE` or `SIM`; the last
line is the log state and turns **red** if the log cannot be written (SD card not found, file system full). A device without
a display draws nothing (`dspWidth()` is 0). `OBD DISPLAY 0` switches the screen off, `OBD DISPLAY 1` on again.

The program can also warn by **sound**. This part is **not compiled in** by default, because most devices have no audio. If yours
has the audio plugin (`I2SAUDIO`) and a speaker, remove the `//` in front of `#define OBD_AUDIO` in `obd2_logger.tc` and compile it
yourself; without it `OBD ALERT` only answers *no sound in this build*. Then: `OBD ALERT 1` speaks one short phrase (`I2SSay`:
*check engine*, *battery low*, *battery warning*, *engine hot*, *adapter lost*), `OBD ALERT 2` plays an MP3 file per
warning: `/obd_mil.mp3` (fault), `/obd_soc.mp3` (battery low), `/obd_bat.mp3` (battery values), `/obd_hot.mp3` (coolant),
`/obd_lost.mp3` (adapter lost). Record them yourself in your language and put them on the SD card (mono, 44.1 kHz, a few seconds).
A missing file is replaced by `/alarm.mp3`, and without that the phrase is spoken.
`OBD ALERT 0` is silent (default), `OBD ALERT TEST 1` to `TEST 5` play each warning once. A warning is given when the lamp or a fault code
appears, the traction battery is below 20 % or above 50 C or its cells are more than 150 mV apart, the coolant is above
110 C, or the adapter is lost after 30 s connected. Each warning is spoken once until it has gone away, at least 10 s apart.
The limits are `ALERT_*` at the top of the program.

**Sound on the Core2:** install the `I2SAUDIO` plugin, but put its pin file `/I2SAUDIO.cfg` on the **internal flash** file system
*before* the first `iniz 1` (open the flash directory with `/ufsd?dir=2`, then upload; the SD card is not searched). It must say
`DOUT,2`, `BCK,12`, `WS,0` and `DIN/PDD,255`, `PDC,255`, `MC,255`, `APWR,255`. Without it the plugin uses its default pins GPIO 16/17,
which are the PSRAM lines of the Core2: the device crashes at once. `display.ini` belongs on the flash for the same reason. Tick
*autostart* on the plugin page, otherwise the plugin is not started after a reboot and the alerts stay silent.

## 7. Adapt it to your car

### A. Any car: nothing to do

With an unknown VIN the car gets the **generic profile** (3): all standard values, fault codes and the log work on every
OBD-II car. The values the car does not report are simply not shown.

### B. Extra values (battery, ...): add a profile

Manufacturer values are not standard. The program has two profiles as examples (Yaris: working, Ioniq: unverified). To add
your car:

**1. Find the requests.** The open signal sets of the OBDb project list them per model, for example
`github.com/OBDb/Toyota-Yaris`, file `signalsets/v3/default.json`. An entry looks like this (shortened):

```json
{ "hdr": "747", "rax": "74F", "cmd": {"22": "182E"},
  "signals": [ { "id": "YARIS_HVBAT_C01_V",
                 "fmt": { "len": 16, "mul": 5, "div": 65535, "unit": "volts" } } ] }
```

`hdr` is the address you ask, `rax` the one that answers, `cmd` the service with its identifier. Signals marked
`"dbg": true` are not confirmed, and `filter.from` gives the first model year.

**2. Try the request on your car** (ignition on, read-only):

```
OBD RAW 747 22182E
```

The answer is appended to `/obd_raw.txt` after a few seconds (`http://<ip>/ufsd`):

```
856 2026-12-21T15:08:47 747 22182E : 104 bytes: 62 18 2E B9 0B B8 FB ...
```

`62 18 2E` is the positive answer (service + 0x40, then the identifier), the data follows. A negative answer is
`7F <service> <code>`: `31` = identifier not known to this ECU, `11`/`12` = service not supported, `22` = conditions not
right (try with the car READY or driving), `33` = locked. **0 bytes** means nobody answered: wrong `hdr`, or the ECU
sleeps.

**3. Decode it.** With the OBDb format a value is `raw * mul / div + add`, where `raw` is `len` bits starting at bit `bix`,
counted from the first data byte after the three header bytes `62 hh ll` (big-endian, `"sign": true` means two's
complement). Example, the first cell above: `B9 0B` = 47371, times 5, divided by 65535 = 3.614 V. Check one value against
the dashboard or a second tool before you trust the formula.

**4. Put it into the program.** All in `obd2_logger.tc`:

- Copy `yarisDecode()` to `mycarDecode()` and decode your answers into `evVal[]` (below). TinyC integers are 32 bit:
  multiply first, divide last, and watch for overflow (`raw * 19531` still fits for 16-bit `raw`).
- In `evDecode()` call it for your profile (`if (veh == 4) { mycarDecode(); return; }`).
- In `pollStep()` add your requests to the block `if (veh == 2) { ... }` that picks the next request, one per round.
- In `vinDone()` add the first characters of your VIN (the manufacturer code) and the profile number; in `setVeh()` make
  sure `evOn` is 1 for it; in `WebCall()` give it a name.

`evVal[]` is what the web page and the CSV already show, so your values appear without further work:

| `evVal[]` | meaning |
|---|---|
| 0 | state of charge, % |
| 1 | pack current, 0.1 A |
| 2 | pack voltage, 0.1 V |
| 3, 4 | temperature highest, lowest, °C |
| 5, 6 | cell voltage highest, lowest, mV |
| 7 | power, W (voltage times current) |

For more or different values add a row in `WebCall()` and a column in `EverySecond()` and `logOpen()`.

**5. Never write to the car.** `OBD RAW` sends whatever you type. Use only read requests. Services that change something
(2E, 2F, 31, 11, 14, 04, ...) do not belong here.

**What was learned on the Yaris**
- Several ECUs answer a request sent without a header (`7DF`), so a reply can have up to four lines. For a manufacturer
  request the program switches to the one ECU (`ATSH<hdr>`), asks, and restores `ATSH7DF`.
- Older Toyotas (e.g. Yaris III) answer in service **21**; the Yaris XP210 answers in service **22** and says "not
  supported" to the old requests.
- The battery of the Yaris XP210 has 48 cells in series. The **difference between the highest and the lowest cell voltage**
  (here 5 mV) is the practical health indicator; a state-of-health value is not available for this car.

## 8. Problems

| Symptom | Cause / remedy |
|---|---|
| `searching for the adapter...` | no name match or out of range. Give the address: `OBD MAC ...`. Close other apps that hold the adapter. Place the ESP32 near the adapter |
| `adapter not in range` | the address is stored, but the adapter does not send: it has no power, is too far away, or a phone app is connected to it. The logger connects by itself as soon as it hears the adapter. Another adapter: `OBD FIND` |
| `connecting...` for long | adapter found, car does not answer: ignition off or the car is asleep. `UNABLE TO CONNECT` in the debug log means the same |
| connected, but no data | firmware without the notify fix, or other UUIDs (chapter 4, point 5). `OBD DBG 1` shows what is sent and received |
| `bleGattDump: no client slot free` | NimBLE allows two clients and the logger holds them; switch to `OBD SIM 1`, restart, then use the GATT tool |
| the page does not load | hotspot: *Maximize Compatibility* on, hotspot screen open the first time; use the `.local` name or the current address |
| time 1970 in the log | use *Set time from phone*, or evaluate the `uptime_s` column |
| battery values missing | the profile is not the right one (`OBD CAR YARIS`), or the car is not READY |
| a value stays at an old number | values are cleared at every adapter start; if one stays, the car did not answer that request |

Leave the adapter out of the socket when the car stands for weeks: it draws a little current all the time.
