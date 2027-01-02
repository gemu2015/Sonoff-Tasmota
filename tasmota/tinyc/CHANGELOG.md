# TinyC Changelog

All notable changes to TinyC — firmware (`xdrv_124_tinyc*`), bytecode format and
the browser IDE — newest first. Test builds are published as the
[`testing` release](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing).

**Updating:** the IDE lives in the device filesystem (`/tinyc_ide.html.gz`) and is
**not** replaced by flashing firmware. After a firmware update run `TinyCIde` in the
console (or press "Update IDE" on `/tc`) and hard-reload the IDE page.

**Markers:** ⚠️ = behaviour change, compatibility note or important fix.
"ABI n" = syscall ABI revision, see the table below.

## Syscall ABI

Every `.tcb` carries the syscall ABI revision (`abi_rev`) it was compiled for. Since
ABI 21 (1.6.47) firmware **refuses** a `.tcb` with a newer `abi_rev` instead of
failing later on an unknown syscall or opcode. Since 1.6.49 the IDE compiles for the
ABI of the connected device: missing fusions are left out, a missing syscall aborts
compilation with its name. Most steps are pure appends — existing `.tcb` files keep
running.

| ABI | Firmware | Change |
|---|---|---|
| 37 | 1.6.91 | `webOn(n, "/url", 1)`: page with web password. Only programs that use the third argument need it |
| 36 | 1.6.88 | Raw BLE advertising: `bleAdvRaw(addr6, data, len, ms)` sends an ADV_NONCONN_IND from a chosen random address, `bleAdvBusy()` (581–582). Needs USE_TINYC_BLE and `BLEMode 1` (the continuous scan blocks the address change, rc=524) |
| 35 | 1.6.80 | Hardware pulse counter (ESP32 PCNT) with a glitch filter: `pcntBegin`, `pcntRead`, `pcntClear`, `pcntEnd` (577–580) |
| 34 | 1.6.78 | ESP-NOW: `espnowBegin`, `espnowKey`, `espnowPeer`, `espnowSend`, `espnowAvailable`, `espnowRecv`, `espnowRssi`, `espnowEnd` (569–576) |
| 33 | 1.6.76 | `sensorGetNaN`, `isNan` (567–568) |
| 32 | 1.6.68 | FTP client (syscalls 556–566) |
| 31 | 1.6.67 | `serialReadArray` (555) |
| 30 | 1.6.67 | USB host for FTDI adapters, `usb*` (546–554) |
| 29 | 1.6.66 | opcode `LLK_OP2_ST` (0xC2) |
| 28 | 1.6.64 | eleven syscalls accept packed `byte[]` correctly (stamped only when a `byte[]` is passed) |
| 27 | 1.6.62 | packed `int16[]` / `uint16[]`, opcodes 0xB6–0xC1 |
| 26 | 1.6.61 | `httpGet`, `httpPost`, `smlGetStr`, `tasmCmd` accept packed `byte[]` correctly (stamped only when a `byte[]` is passed) |
| 25 | 1.6.60 | `WebChartQ` (545); `WebChart` on a `byte[]` |
| 24 | 1.6.50 | `mqttPublish` with runtime strings and log level (544) |
| 21–23 | 1.6.47 | superinstructions 0xB0–0xB5; firmware refuses newer bytecode from here on |
| 20 | 1.6.46 | BLE "SPP" persistent GATT connection (535–543) |
| 19 | 1.6.46 | `lvglChartUpdateMode` (534) |
| 17–18 | 1.6.46 | Bluetooth Classic SPP (524–533) |
| 16 | 1.6.40 | `webCard` (521) |
| 15 | ≤ 1.6.39 | LVGL polyline, arc background/style, rotate (517–520) |
| 14 | ≤ 1.6.39 | LVGL canvas from PSRAM image slots (514–516) |
| 13 | ≤ 1.6.39 | `audioMicGain` (513) |
| 12 | ≤ 1.6.39 | `rsaEncrypt` (512) |
| 11 | ≤ 1.6.39 | `utcSecs` (511) |
| 10 | ≤ 1.6.39 | raw TLS client `tls*` (503–509), `base64Enc` (510) |
| 9 | ≤ 1.6.39 | `i2sDuplexBegin` (502) |
| 8 | ≤ 1.6.39 | ⚠️ `i2sBegin` gained a leading `mclk` argument (not a pure append) |
| 7 | ≤ 1.6.39 | I2S microphone (498–501) |
| 6 | ≤ 1.6.39 | LVGL lines (495–497) |
| 5 | ≤ 1.6.39 | `lvglImageScale` (494) |
| 4 | ≤ 1.6.39 | `lvglSetFont` (493) |
| 3 | ≤ 1.6.39 | `touchGet` (492) |
| 2 | ≤ 1.6.39 | `fcall` float BLIB call (371) |

The bytecode **format** is separate from the ABI: format v6 (self-describing header
with total size and `abi_rev`) arrived in 1.6.35; v2–v5 files still load.

---

## Unreleased

- **Example `obd2_logger.tc`: file numbers without gaps, milliseconds (mi-hol, #147).** A start that records nothing (USB power cut while cranking) no longer uses a file number, the console log names every new file (`obd: log file /obd_95.csv`), and the uptime column has milliseconds (`42.137`) ⚠️ also in the `#` rows. Firmware builds for the logger: Bluetooth without WiFi now after 8 s (`-DBLE_ESP32_NO_NETWORK_START_SEC=8`, was 30).
- ⚠️ **Firmware (ESP32): a program could stop right after its start with "Frame locals NULL" (Callback error 12).** `EverySecond()` and the other timer callbacks could run while the slot task was still cleaning up after `main()`. The fix of 10.12.2026 covered the web callbacks only. It depends on the speed of the file system: on an M5Stack Core2 with an SD card `obd2_logger.tc` failed in 2 of 5 starts, with the fix it ran in 10 of 10. The timer callbacks now wait until the start is finished.
- ⚠️ **Firmware (ESP32): a loss of power no longer switches autostart off (mi-hol, #147; agreed with Hans and Andreas).** When the supply failed within 30 s after a start, the boot loop protection took that for a crash and switched autostart off for all programs. Power-on and brownout no longer count; the log then says "Last start ended with a loss of power, autoexec stays on". After a crash or a watchdog reset the protection works as before, and four starts of less than 8 s each in a row still switch autostart off. This also covers a power cut in the first seconds, before a program runs, which the change in `obd2_logger.tc` below cannot. Tested on a C3 with simulated power cuts.
- **Fix: builds for the ESP8266 without TinyC failed with "'SemaphoreHandle_t' does not name a type" (found by Hans).** PlatformIO generated prototypes for two ESP32-only functions of the BLE code.
- **Firmware (ESP32): memory leak when a serial port is closed (found by Thomas, #151).** Every `serialBegin()` / `serialClose()` lost about 180 bytes, because `TasmotaSerial::end()` never freed the port object. A program that opens the port twice a minute used up the memory within hours. This also concerns the example `wmz.tc` and drivers that close and reopen their port.
- **`obd2_logger.tc`: autostart no longer gets lost when the power fails within 30 s after a start (mi-hol, #147).** Cranking the engine can cut the USB power; the boot loop protection took that for a crash and switched autostart off. The program now removes `/tinyc.boot.lock` itself when the last restart was a loss of power. After a crash the protection works as before. No new firmware needed. Both OBD2 guides: `FileLog 2` keeps the console log of a drive.
- **`obd2_logger.tc`: "adapter not in range" after stopping and starting the program (mi-hol, #147).** The program closed the Bluetooth link only when Tasmota restarted, not when it was stopped. A connected adapter does not advertise, so neither the next start nor `ble_scan` could see it. It now closes the link in `OnExit()` too. No new firmware needed.
- **`obd2_logger.tc`: the battery columns (`soc_pct` ... `power_W`) are written only for electric and hybrid cars (#147).** ⚠️ Log files of other cars have eight columns fewer. If the battery values are switched on later (`OBD EV 1`), a new file starts.
- **`ble_scan.tc`** starts `/ble_scan.out.txt` at once with one line, also when no device is received (#147).
- **`obd2_logger.tc`: web page while the adapter is away (mi-hol, #147).** The program tried to connect all the time, which blocked the web page for 5 s per try, and its block was missing during the pauses too. It now listens first and connects only when it hears the adapter. New status `adapter not in range`. No new firmware needed.
- ⚠️ **Firmware: crash of the BLE GATT server two minutes after its start.** `bleServerStart()` stopped the Bluetooth scan for good. The "no adverts for 120 s" watchdog then restarted Bluetooth, and the device crashed (`heap_caps_free` in `~NimBLEServer()`). The scan now goes on next to the server. After a restart of Bluetooth (watchdog, `BLEMode 0` / `BLEMode 2`) the server is built again by itself with its last values; a connected phone has to connect again. The watchdog no longer restarts Bluetooth while a phone is connected, or with `BLEMode 1` (no continuous scan) while the server runs. Tested on a C3.
- **Firmware: BLE connections to adapters that ask for the MTU themselves (#147).** `bleSppConnect()` and `bleGattDump()` failed with rc=2 although the link was up, because the MTU exchange was already done. This no longer counts as an error.
- **Firmware: BLE connection survives a BLE restart (#147).** After an automatic restart of Bluetooth every `bleSppConnect()` failed with rc=20 until the next reboot. An open connection now also keeps the "no adverts for 120 s" watchdog from restarting Bluetooth.
- **Firmware: shorter wait for a missing BLE peer (#147).** `bleSppConnect()` waited up to 30 s for a peer that is not there, and the web page and console stood still meanwhile; now it is 5 s. The OBD2 logger also makes longer pauses after nine failed tries. `bleGattDump()` no longer fails with "no client slot free" after a failed `bleSppConnect()`.
- **OBD2 logger / BLE scanner: result files named after the program (#147).** The logger writes the services of the adapter to `/obd2_logger.gatt.txt` (was `/obd_gatt.txt`), and only a real list; errors go to the log. `ble_scan` now writes the devices found to `/ble_scan.out.txt`.
- **Firmware: a web page that is cut off is now logged (#147).** When sending takes longer than the 8 second limit, the log says which page was dropped; until now it just stayed empty.
- **OBD2 guides: operation without phone and WiFi (#147).** Bluetooth starts only with a network unless the firmware is built with `-DBLE_ESP32_NO_NETWORK_START_SEC=30`; the guides wrongly said the logger worked without a network as it is.
- **`obd2_logger.tc`: adapter not found (mi-hol, #147).** The program set `BLEAddrFilter 3` only once in `main()`. At autostart Bluetooth is not running yet, the command was lost, and adapters with a random address stayed invisible. It is now repeated during the search until it is accepted, together with `BLEScan0 1` (active scan), because some adapters send their name only when asked.
- **`ble_scan.tc`** sets the same two options, shows the address type and also lists devices without a name; each device is printed once, and again when its name becomes known. Both OBD2 guides: `SSId2` and `Password2` as one `Backlog` line (#147).
- **Firmware: the WiFi page (`/wi`) stayed black with Bluetooth active (#147).** The WiFi scan takes about 9 seconds next to Bluetooth and used up the 8 second limit for sending a page, so the page was cut off. The scan no longer counts. The page still takes over 10 seconds with Bluetooth. Tested on a C3.
- **Firmware: second WiFi and restart without WiFi (#147).** With `SetOption56 1` the device now also finds the second WiFi when the first one disappears while running (ESP32). `WifiConfig 5` now waits without a restart; before it restarted after 100 failed attempts (about 27 minutes). Tested on a C3; `WifiConfig 4` still restarts.
- **OBD2 guide: WiFi advice corrected (#147).** Keep `WifiConfig 4` and `SetOption56 0`: with `WifiConfig 5` and `SetOption56 1` the second WiFi was not found when the first one disappeared, and the device restarted after 27 minutes all the same (tested on a C3). Also new: when autostart gets lost, and that the `.local` name needs mDNS in the firmware.
- **`obd2_logger.tc`: pending fault codes on their own (#147).** Mode 07 is asked for regularly, not only together with stored codes: a yellow box and a `#PENDING` row when the list changes; the main box is no longer green then. Answers with more than 2 codes (several CAN frames) are read now, they were dropped before. `OBD SIMLAMP 3` simulates it. Tested in the simulation only.
- **`obd2_logger.tc`, wishes of mi-hol (#147):** fields (PID, names, unit, scaling) from `/obd.cfg`, checked at the start with line number and cause; every log file starts with VIN, OBD protocol and vehicle type; coloured boxes for fault codes and connection on the web page; `OBD MILSTOP 1` stops the log when the fault lamp comes on. ⚠️ **Fix: a lit fault lamp could be missed** when several control units answered (only the last answer counted); the same for the list of supported PIDs. The file number now survives a power cut. Tested in the simulation only, not yet in a car.
- New example **`wmz.tc`** (Thomas, futschikato, #151): reads the heat meter Aquametro Ultrasonic D through its optical M-Bus port (Hichi WiFi v2, ESP32-C3), checks frame and checksum, eight values by MQTT, on the main page and in the SENSOR JSON.
- **Browser simulator: `sprintf` keeps width and flags** of integers and strings (found by Thomas, #151). `%04d` of 947 gave `947`, on the device it always was `0947`. New test `scripts/format_test.mjs`.
- `serialBegin` and `serialClose` log "opened" / "closed" at level DEBUG instead of INFO (#151). Warnings and errors stay visible.
- **SML family from ottelo (27.12.2026): `sml_pin_unlock` has a new option `KEEP=N`, one LED pulse every N seconds while the meter is unlocked, which keeps meters like the Easymeter Q3AA in the extended display (default off).** Taken over unchanged; the `.tcb` is 15 bytes smaller than his, which carries an extra version stamp.

## 1.6.92 — 2026-12-28

- ⚠️ **C3 and C6: `factory.bin` replaced on 29.12.2026, it carried an old safeboot.** The safeboot is the small system that installs updates. The one for the C3 was from March 2024 and could hang in a boot loop during an update, depending on the saved settings; the one for the C6 (April 2025) was replaced as a precaution, no fault is known. The firmware itself is unchanged. An update with `tinyc32c3.bin` does not replace the safeboot, so a C3 installed with an older `factory.bin` should get the new one before the next update: enter `OtaUrl http://ota.tasmota.com/tasmota32/release/tasmota32c3.bin` in the console, then `Upgrade 2`, wait up to 5 minutes until the device page shows "SAFEBOOT", and press "Restart" there. Afterwards `OtaUrl` points to the official Tasmota, so set your own address again. A C3 that already hangs needs USB: hold BOOT while plugging it in and write `tasmota32c3-safeboot.bin` (from the same address) to 0x10000.
- ⚠️ **Upstream merge: Tasmota 16.1.0.1, 164 upstream commits** (arendst/development, 27.12.2026). Platform espressif32 **2026.12.50** (before 2026.11.51), esp8266 2026.12.00. What matters here: with the current Xtensa compiler `delay()` could end in a boot loop, depending on the code layout of the build (fixed for the ESP32 and S3); Wi-Fi no longer loops forever on a connection without IP address; NTP no longer blocks on the ESP32; a lost Ethernet address is noticed and the W5500 clock can be set (`EthSpiFreq`); an ESP8266 OTA update is no longer damaged; an upload works again after an aborted one; many DS18x20 fixes. Security: memory errors in `/cm`, `SBuffer` and the JSON parser, HTML in BLE device names. Tested on an S3, a C3 and a classic ESP32 without PSRAM.
- ⚠️ **Web actions need a referer of the device itself.** Calls that switch or restart, e.g. `/?m=1&o=1`, `/?rst=` and the TinyC widgets (`sv=`), are ignored when they come from another web page or without a referer. Scripts and home automation that call such addresses need `SetOption128 1` or, better, use `/cm?cmnd=...`. The device pages and the IDE are not affected.
- ⚠️ **Compiler fix: a global variable named like a built-in constant** (found by Thomas, futschikato, #150). A global `r`, `w`, `a` (file modes) or e.g. `RED` was read as the constant instead of the variable, and a `float` array of that name lost its decimals (65.8 became 65.0). The variable wins now; `fileOpen(path, w)` still means the file mode. No firmware update needed: load the new IDE and compile again. `display_demo` was affected and is recompiled.
- New example **`ahoy_dtu.tc`** (Thomas, futschikato, #150): reads a Hoymiles inverter through an AhoyDTU (0.8 and 0.9), shows it on the main page and can forward it to ThingSpeak.
- ⚠️ **Rejoining a multicast group no longer leaves it first** (ESP32). `udp(9)` on the group that is already open, both UDP watchdogs and the short receive pause during a TLS request closed the socket and so sent an IGMP leave each time. Some access points then stop forwarding the group for other listeners too (reported by Andreas: up to 12 s without data on another ESP). The device now stays a member while the socket is rebuilt, and `udp(9)` and the watchdogs report the membership again. Stopping the last program that listens still leaves the group.
- **SMGW reader 1.4.1** (Andreas): monthly values of the gateway, quality of the readings, meter number and full logbook after login, tariff XML, pages with access data ask for the web password.
- New example **`meter_e320_inf.tc`**: enters the PIN of a Landis+Gyr E320 through the IR LED of the reading head and switches "InF" on, so that the meter sends the momentary power and decimals. Progress with countdown on the page, LED test, at most one long pulse per menu visit. Tested on a real meter.

## 1.6.91 — 2026-12-24

- **`webOn(n, "/url", 1)`: a page that asks for the web password** (ABI 37; idea by Andreas, agreed with Hans). The page is checked like Tasmota's own pages (web password, referer) before the script runs, on port 80 and on port 82, and it is sent without `Access-Control-Allow-Origin: *`, so foreign web pages cannot read it. Meant for pages with settings or access data. `webOn(n, "/url")` stays as it is: open and with CORS.
- ⚠️ **Fix: MQTT connection destroyed by commands from a slot task** (found and patched by Andreas, ESP32). `tasmCmd()`, `mqttPublish()`, `mqttSubscribe()`, `mqttUnsubscribe()` and writing `tasm_power` / `tasm_dimmer` from `TaskLoop()`, `main()` or a `spawnTask()` worker used the MQTT client at the same time as the loop task; the broker dropped the device with "malformed packet". These calls now run on the loop task and the slot task waits for the result (up to 2 s, then the old way with a log line). Each such call can therefore take as long as one pass of the main loop.
- ⚠️ **Fix: MQTT subscriptions are renewed on every reconnect.** They were sent on the first connection after boot only, so `OnMqttData()` stayed silent after the first broker restart. `OnMqttConnect()` now runs on every connect too, not just the first.
- **Fix: `spawnTask()` in `main()` failed now and then with "no active slot"** (Andreas), or searched the function in another slot. The pointer to the current slot was shared by all tasks; it is per task now, and `spawnTask()`, `killTask()` and `taskRunning()` take the slot from the calling program. `print()` output no longer lands in the buffer of another slot.
- **Fix: the port of `udp(0, port)` / `udp(9, group, port)` stays open no longer when its slot is stopped** while another slot uses UDP globals (Andreas). Packets that nobody read filled the receive buffers.
- **IDE: variables are coloured by type.** Text variables (`char` arrays) are green like string literals, numeric variables orange like numbers; struct members and `#define` constants too. The scope counts: `buf` may be text in one function and a number in the next. Struct variables, names from an `#include` file and unknown names stay plain, so typos stand out. IDE only, no firmware change.
- ⚠️ **Release images no longer contain built-in versions of the engines that exist as plugins** (Matter, PicoTTS, I2S audio). `tinyc32s3-matter.bin` is dropped: S3 users with Matter move to `tinyc32s3.bin` + `MATTERF_32.bin`; `docs/MATTER_PLUGIN.md` describes how to take the pairing along. The SML driver stays built in.
- ⚠️ **`tinyc32-p4-full`: speech now comes from the `PICOTTS_32r.bin` plugin**, the engine is no longer built in (142 KB smaller). A P4 that speaks (`I2STTS`) needs the plugin after this update; the voice files stay the same. Tested on a P4 (8 reference sentences, 0.25 s of computing per second of speech). The plugin also has no DC offset under the speech, the built-in engine did. See `docs/PICOTTS_PLUGIN.md`.
- **`webOn` pages also on port 82 (ESP32), and 10 instead of 7 endpoints** (Andreas, for the SMGW reader). An unknown address on port 82 is looked up in the `webOn` table and answered by the same handler as on port 80, so programs that poll no longer compete with the browser for port 80; scripts need no change. `TC_MAX_WEB_HANDLERS` is 10 now; a compile-time check ties the number to the list of handler functions.
- **PicoTTS plugin about twice as fast on a classic ESP32** (compact transforms, same voice files).
- **I2S audio plugin on the M5Stack Core2** (right slot, amplifier switched on), and `obd2_logger.tc` shows values on its display, speaks alerts (only with `OBD_AUDIO`) and drops the oldest log files when the file system fills up.
- **`device_scanner.tc`: columns for the access point and for devices that send UDP**; it learns how long each device is usually silent before it reports one.
- **SMGW reader 1.3.0** (Andreas): slot 3 reads the utility meter, slot 4 is the Home Manager 2.0.
- **SML family from ottelo (21.12.2026): the SML programs keep updating when `tasm_uptime` restarts at 0 after 49.7 days on firmware from before 21.12.2026 (issue #79).** Taken over unchanged (`eco_shelly_common.tc` and five SML programs); the six SML `.tcb` are 15 bytes smaller than his, which carry an extra version stamp.

## 1.6.90 — 2026-12-21

- ⚠️ **Fix: `tasm_uptime` no longer wraps after 49.7 days** (issue #148, mib1982). It was `millis() / 1000`, which restarts at 0 after 49.7 days and broke every `tasm_uptime - last < limit` check; it now returns `TasmotaGlobal.uptime`, a real seconds counter (same as `UptimeSec`). Checked on the S3 test board: 187, 188, 189 ... next to `UptimeSec` 193.
- **Fix: the update button (🔄) of a slot keeps the program where it lives** (issue #149, ottelo9). A program running from the plugin flash is replaced in the plugin flash, one from the file system in the file system (before it always went to the file system). The slot row carries the place in `data-p`; the upload row now wraps on a narrow screen, so "Choose file" fits on a phone. The tooltip with the file name hangs on the program name only (before, on a touch screen the tooltips of the whole line and of the 💾/⚡ symbol appeared on top of each other; suggestion from ottelo9).
- **Fix: `tinyc8266-4M` did not compile** (`TinyCDrvMainDone` used `TcSlot::main_done`, which exists on the ESP32 only; on the ESP8266 a loaded slot counts as past `main()`).
- ⚠️ **BLE notifications: `tc_ble_spp_sub` writes the notification descriptor (CCCD) with response.** Without it ELM327 BLE dongles (Vgate iCar Pro) never sent a byte back. This touches EVERY `bleSpp` device (Variograf and others); it has been checked against the ELM327 dongle only, other devices are not re-tested yet.
- **`obd2_logger.tc`: generic profile for any other car.** A car with an unknown VIN and engine PIDs gets profile 3 (standard values, fault codes, log) instead of being guessed as a Yaris; `OBD CAR GENERIC` sets it by hand. New howto `docs/OBD2_LOGGER.md` / `_DE.md` (setup, phone, adapting to another car).
- **`obd2_logger.tc`: Yaris XP210 hybrid battery values + BLE fix** (21.12.2026): on the Yaris the logger now reads the traction battery with four read-only mode-22 requests (7D2 221F5B state of charge, 7D2 221F9A pack voltage/current, 747 22182E 48 cell voltages, 747 221814 temperatures, DIDs from the OBDb Toyota-Yaris signal set, checked on a real XP210) and shows charge, pack V/A, power, temperature and the cell min/max/spread on the web page and in the CSV. The cell spread is the practical health indicator; no SOH value is known for this car. The values of a previous session (e.g. from the simulation) are cleared at every adapter init. `tc_ble_spp_sub` now writes the CCCD with response (ELM327 BLE dongles such as the Vgate iCar Pro sent no notifications otherwise); other `bleSpp` devices need a re-test.
- **`obd2_logger.tc`: vehicle profiles with automatic detection** (Hyundai Ioniq Electric and Toyota Yaris Hybrid, 18.12.2026): after the init the VIN is read (service 09 PID 02) and the first three characters pick the profile (KMH = Ioniq with the 7E4 battery values, VNK/JT/SB1/NMT = Yaris with PID 5B hybrid battery life); without a VIN answer it is guessed from the supported PIDs (no engine speed = electric). `OBD CAR AUTO|IONIQ|YARIS` overrides it, the log gets a `#CAR` row, a new CSV column `hybbat_pct`, a Vehicle row on the web page. The simulated adapter takes `SIMCAR` 1/2/0 (Ioniq, Yaris, no VIN).
- **New example `obd2_logger.tc`**: live values, fault codes and an SD-card log from an ELM327 OBD-II adapter (written for the BLE adapter Vgate iCar Pro on an ESP32-S3), shown on the web page for a phone browser. Runs against a built-in simulated adapter (`SIM 1`) until a real one is connected. For an electric car it also reads the battery controller (`ATSH7E4` + `220101`, multi-frame answer joined, state of charge, pack voltage/current/power, temperatures, cell voltages); ⚠️ those byte positions are from memory and not verified, `OBD RAW 7E4 220101` writes the raw bytes to `/obd_raw.txt` for checking them in the car. Read only: fault codes are never cleared.
- ⚠️ **Fix: reset about 7 s after every boot with WiFi switched off (`Wifi 0`) and no Ethernet** (found on the S3 test board while testing a logger that must run without any network, 17.12.2026). The lwIP TCP-PCB census (`tc_pcb_census`, every 10 s, also in the `httpGet` fast-fail diagnostic) called `tcpip_api_call()`; with no netif ever started the lwIP thread does not exist and the call posted to a NULL mailbox (`sys_mbox_post`, LoadProhibited, EXCVADDR 0). It now returns 0/0 at once while `network_down` is set. Decoded with addr2line against the matching ELF; checked on the board: `Wifi 0` plus restart, 60 s without a reset, the program kept logging to the SD card. With WiFi on but no access point in range (the car case) nothing was wrong.
- **`common/cfg.tc`: types `IP6`, `HOST`, `ADDR`, `PORT`, work buffers as `byte[]`, `cfgMaxSize()`** (asked for by Andreas for the module settings `/module/<id>/werte.txt` of the new HEMS). New types: `IP6` (IPv6 text form, 2..45 characters, at most one `::`, IPv4 tail like `::ffff:1.2.3.4` allowed, no zone, no brackets), `HOST` (RFC 1123 host name: labels of letters, digits and `-`, 1..63 each, 1..253 in all, no trailing dot; stricter than asked: the LAST label must not be all digits, so `256.1.1.1` is not a host name), `ADDR` (`IP4`, `IP6` or `HOST`), `PORT` (1..65535, digits only, no leading zero). The six work buffers (`cfg_line`, `cfg_v`, `cfg_k`, `cfg_wk`, `cfg_lab`, `cfg_wt`) are `byte[]` now: 672 bytes instead of about 2.7 KB in every slot that includes the file; the check functions take `byte[]` parameters to match (a packed array passed to a `char[]` parameter would be indexed with the wrong stride). The `val` array you pass in stays `char[]` and is only touched by string functions, so a `byte[]` works there too (checked on an ESP32-S3; the compiler warns about the mismatch). New `cfgMaxSize(n)`: a file bigger than `n` bytes is refused with the new error `CFG_E_SIZE` (-11, "file too large", no line number) before a byte is read, `0` = no limit (default). ⚠️ Programs that include `cfg.tc` now need firmware 1.6.89 (`byte[]` in the string functions); the ABI stamp makes an older firmware refuse them at load time. Self test `examples/cfg_test.tc`: 140 cases (46 before), 140/140 on an ESP32-S3; four deliberate faults in the library (port limit, all-digits rule of `HOST`, IPv6 group count, size limit one byte off) are each caught by the new cases.
- **New example `pan_tilt.tc`**: two hobby servos as a pan/tilt pair on GPIO 5 (PAN) and GPIO 6 (TILT) with hardware PWM at 50 Hz: one slider per axis, slow ramp, per-axis limits (TILT never below 1000 us), centre, sweep, a one-pass test run (`SrvTest`: PAN low/high/centre, then TILT) and a master switch; nothing moves until "Servos on". Run on an ESP32-S3 mini with real pan/tilt mechanics. The hardware requirements and the STL files of the mechanics are on Hackster.io (HUSKYLENS 2 Vision Tracker by Mukesh Sankhla, link in the program header).
- **`/tc_upload?dir=/module` stores the program in a folder** (request from Andreas, HEMS modules, 14.12.2026). Without `dir` everything is as before (main folder). The folder is created if it does not exist (several levels allowed); the `.pvs` follows the `.tcb`. Only a plain absolute folder name is accepted (letters, digits, `_ - .` and `/`; no `..`, no part starting with `.`, no empty part, at most 40 characters) - otherwise the upload is refused with HTTP 400 and the slot keeps its program. The protected-file list and the slot file name limit (64 on ESP32) apply to the full path. New: a folder field on the `/tc` upload form and in the IDE source (`idesrc/index.html`; the packed `tinyc_ide.html.gz` is rebuilt with the release), `tc_deploy.mjs --dir /module`.
- **SML eBUS sender (C6): arbitration timing, ACK timing, safeboot** (Andreas, measured on the heat pump bus, 15.12.2026): `EBA_SYN_SYM_US` is 4020 on the C6 (the UART reports a byte ~3990 us after its start edge; with 4167 the QQ started ~120 us before the window, now at 4319 us, level with the other masters), other chips keep 4167; `Sensor53 t<us>` changes it at run time (3500..4500, resets the `Sensor53 a` counters); `Sensor53 e1/e0/e` measures the edges on the RX pin (off by default). The master ACK/SYN after our telegram waits until the stop bit of the byte it answers is over (the ACK used to come 4032 us after the slave CRC's start bit, a stop bit of ~272 instead of 417 us). `tasmota.ino`: with `-DSAFEBOOT_EBUS_TX_IDLE_GPIO=<pin>` (and `-DSAFEBOOT_EBUS_TX_IDLE_LEVEL=0` for an inverted adapter) a safeboot image drives the TX pin to the idle level first thing, so flashing does not hold the bus occupied (example env in `platformio_override_sample.ini`). Host test `tools/ebus_arb_test`: new case J for the ACK wait (56 checks), mutation-checked. Compiled for the C6 with `USE_SML_EBUS_ARB`; the bus behaviour is Andreas's to confirm.
- **Interface for other drivers, second part** (Andreas, P4 test, 16.12.2026): `TinyCDrvFile(slot)` (configured file name), `TinyCDrvAutoexec(slot)` / `TinyCDrvSetAutoexec(slot, on)` (flag in the settings and in the loaded slot), `TinyCDrvError(slot)` (VM error text, `nullptr` = none), `TinyCShareCount()` and `TinyCShareEntry(i, ...)` (read-only walk over the share table, all three types, `false` for an empty entry or when the table was busy for 20 ms). Tested on an S3: file names and flags of all slots, `Bounds error` of a slot that ran into its array, integer, float and string entry of the share table, a bad slot number returns `""` / `false` / `nullptr`. Reference EN+DE (section "Interface for other drivers").
- **Stable interface for other drivers** (Andreas, xdrv_129/130): `TinyCDrvLoad(slot, path)`, `TinyCDrvStart(slot)`, `TinyCDrvMainDone(slot)`, `TinyCDrvActive(slot)`, `TinyCDrvSaveSettings()`, `TinyCShareSetInt(key, v)`, `TinyCShareGetInt(key, &v)`. They keep signature and meaning when TinyC changes inside; `TinyCLoadFile()`, `TinyCStartVM()`, `tc_slot_active()`, the share table and the slot struct stay internal.

- ⚠️ **`byte[]` now works in every syscall that takes a text or byte buffer** (report from Andreas, 14.12.2026, plus a sweep of the whole syscall table). A packed `byte[]` counts its capacity in BYTES and holds one byte per element, but 24 syscalls still stepped through it in int32 slots. Two kinds of damage: *reading* syscalls saw only every 4th byte (`responseCmnd` printed `Sf-e` for `Set-from-byte`; `shareSetStr`, `bcall`, `hkInit`, the request of `tcpTransact`, `usbWrite`/`sppWrite`, `bleTarget`/`bleSppTarget`/`bleGattDump`, `bleWriteStart`, `bleSppWrite`, `bleCharSet`/`bleNotify`, `spiTransfer`), and *writing* syscalls stored one int32 per byte, **running up to four times past the end of the array and silently overwriting the globals behind it** (`shareGetStr`, the reply of `tcpTransact`, `usbRead`/`sppRead`, `udp(4)`, `i2cReadBuf0`, `bleMac`, `bleMfg`, `bleResult`, `bleSppRead`, `bleCharRead`, `owSearch`, `fileRange`). All now go through the byte-aware helpers (`tc_ref_to_cstr`, `tc_cstr_to_ref`, `tc_ref_put_bytes`, `tc_chr_get`/`tc_chr_put`); `char[]` behaviour is unchanged. Self-test `examples/byte_syscalls_selftest.tc` (canary behind each buffer): before 0 of 4 pass, after 4 of 4 on an ESP32-S3.
- **`tcpTransact` also clamps the reply to the buffer** (it never did, even for `char[]`: a `resp_max` larger than the array overflowed it) and refuses a request longer than its buffer (-3). `bcall` and the BLE target/write calls likewise refuse a buffer that is too short instead of reading past it.
- ⚠️ **`spiTransfer` refuses 16/24-bit modes on a `byte[]`** (returns 0): such values do not fit one byte; use an `int[]` there.
- Not covered by the self-test (no hardware on the test board): `i2cReadBuf0`, `owSearch`, `bcall`, `hkInit`, USB, SPP, the BLE calls and `spiTransfer`; they use the same helpers and are verified by reading the code and by the compiler only.
- ⚠️ **Web UI stayed unreachable behind a fast-polling battery: the kept-alive connection is now given up after 200 ms of pause (was 1000 ms)** when a browser is waiting (`TC_KEEPALIVE_YIELD_AFTER`, still overridable with `-D`). A Solakon ONE in EcoTracker mode asks `/v1/json` so often that the pause never reached one second, so port 80 stayed taken (ottelo9/tasmota-sml-images#77). Measured by ottelo9 on the device with 200 ms: web UI reachable, release running (24 → 57 drops in 5 minutes); whether the battery regulates as well as before is still being checked. Storage systems that poll every 1–9 s are not affected. A peer that polls with pauses below 200 ms would still lock the browser out.

---

## 1.6.89 — 2026-12-13

- **ESP32-S31: several USB drives behind a hub.** The TinyUSB host of the Arduino core serves one mass storage device (`CFG_TUH_MSC 1`), so the 2nd and 3rd device come from an own class driver (`lib/libesp32/USBHostMSC_S31`, bulk-only, LUN 0). Drives are `/usb`, `/usb2`, `/usb3` in the order they appear; `UsbS31Info` lists them (`Drives`), `UsbS31Mount [n]`, `UsbS31Ls [n]`, `UsbS31Test [n]` take a drive number. ⚠️ The core's FatFs has two drive slots and the SD card takes one, so only **one** USB drive is mounted at a time: opening another drive in the file manager unmounts the first (about 3 s, the page waits). No copy between two USB drives (go through flash or SD). A card reader with several slots shows LUN 0 only.
- **File manager (Tasmota `/ufsd`):** all file systems side by side as buttons, the active one highlighted (before: one link to "the other").
- **TinyC file manager** (`filemanager.tc` / `.html`): tabs USB2 and USB3, waits while a drive is being mounted; `/usb3/` is a valid path for TinyC file calls and port-83 uploads.
- **Docs:** gallery page "Tools" with screenshots, `USB_HOST.md` section for the hub case.

---

## 1.6.88 — 2026-12-13

- **ESP32-S31 image `tinyc32s31`** (first test build; board ESP32-S31 CB V1.1, module WROOM-3 N16R16V, 16 MB flash, 16 MB OPI PSRAM, 320 MHz; platform espressif32 2026.11.60, ESP-IDF 6.1). Same TinyC feature set as the C5 build, without camera, Matter, HomeKit, LVGL and ESP-DL. Measured on hardware (10.–11.12.2026): the TinyC VM runs about 1.4 times faster than on an S3 (clock 320 against 240 MHz).
- ⚠️ **No plugin partition in the S31 layout:** run `chkpt a4` once on the device (adds the 256 KB `custom` partition, no re-flash needed) before loading `I2SAUDIO_32r.bin` on `/modu`. Tick the module and "Autostart plugins at boot".
- **Audio codec ES8389** (I2SAUDIO plugin, `CODEC 6`; `I2SAUDIO_32r.bin` is the RISC-V build for the S31): speaker (`I2SSay`, `I2SPlay`) and microphone (`I2SRec`, MP3 on SD/flash). The microphone starts with PGA +36.5 dB and ADC volume +24 dB. ⚠️ Fixes found on the way: the pin placeholder "none" was 49 in the plugin (a real pin on S31 and P4, it switched the input to PDM and gave broadband noise), it is 255 now; a failed recording start is reported, a write error stops the recording, a second stop no longer hangs; the RISC-V MP3 encoder no longer calls out of the plugin (`shine_abs_and_sign`). Pin setup by name: `s31_gpio_config.py`.
- **USB flash drive as `/usb`** on the S31 (TinyUSB host from the Arduino core, driver `xdrv_98_usb_s31_msc.ino`, mounts 5 s after boot; commands `UsbS31Info`, `UsbS31Mount`, `UsbS31Ls`, `UsbS31Test`). FAT only, about 2.6 MB/s read. File manager `/ufsd?dir=3`. The SD card (4-bit SDIO) works as well; after a soft reset it sometimes needs a power cycle to mount.
- **Bluetooth Classic (SPP) on the S31** (`USE_TINYC_SPP`, IDF 6.1 API): works with a special build (Bluedroid instead of NimBLE, custom SDK), costs about 130 KB of internal RAM even with PSRAM allocation. **Not in this release**; only the BLE build is shipped.
- **Raw BLE advertising** (ABI 36): `bleAdvRaw(addr6, data, len, ms)` and `bleAdvBusy()` (581-582).
- **ESP-SDR:** `SdrTx` sends GFSK frames through the S3 DAC, raw I/Q spectrum (`SdrSpec`, S3), native GM2.4G lamp driver (`USE_GM24G_LAMP`, six keys, no TinyC needed), C3 port (transmit only), SDR as plugin (`SDR_32.bin`).
- **PicoTTS plugin for RISC-V** (`_32r`, soft float) builds and passes the plugin audit (not shipped yet).
- **Plugin page:** a stored pin value >= pin count selects "-1" instead of GPIO 0.
- **SMGW reader 1.2.4 - 1.2.7** (Andreas): slot 0 1.1.7 waits up to 15 s for the gateway, gateways without feed-in, cost page with readings only in earlier years, green table buttons.
- `/tc` accepts the IDE's own port-82 Referer on `/tc_api` and `/tc_upload` (#146). Example `bench_s31_s3.tc` (VM and file system benchmark).

---

## 1.6.87 — 2026-12-03

- **Run a `.tcb` straight from plugin flash, optional** (03.12.2026, measured on C3 and S3):
- **New plugin data type `xtcb`** (`MODULE_TYPE_TCB`): a `.tcb` stored in the plugin partition (`custom`) behind a 128-byte header. No code, never initialised. `Plugin_find_data()` returns a pointer to the body; `tcbfind <name>` checks it byte by byte against the CRC in the header. Needs a plugin partition (`chkpt a<n>` or a layout with `custom`).
- **Loader looks in plugin flash first**, then in the file system. The VM runs the bytecode in place, no RAM copy: the heap keeps the program's size (55 KB `sml_chart_ct002.tcb` on the C3: 52 KB free from RAM, 107 KB free from flash). A file in the file system that differs from the flash copy (size or CRC32) wins, so a new upload is never shadowed by an old copy. The log says "from plugin flash" or "from file into RAM" / "from upload into RAM".
- ⚠️ **Speed:** S3 no measurable difference (`benchmark.tcb` 2315 ms RAM, 2311 ms flash); C3 about 5 % slower from flash (3724 ms → 3916 ms, 16 KB cache).
- ⚠️ **ESP32-S3 (Xtensa):** byte reads on the instruction mapping fault; `xtcb` bodies are read through the data alias (0x3C…) of the same pages. RISC-V (C3/C6/P4) reads the mapping directly.
- **Target is optional, default unchanged:** `TinyCFlash 0|1` (default 0 = file system, saved in `/tinyc.cfg` as `_toflash,1`). With 1, `/tc_upload` (IDE, `tc_deploy`, curl) stores the program as `xtcb` and loads it from there; `?flash=0|1` overrides per upload. The `/tc` page has a target selector for the upload form and for the repository download. If the plugin flash cannot take it (no partition, no room, name longer than 15 characters) the file system is used as before.
- **`tcb2plug.py`** (`tasmota/tinyc/utils`) wraps a `.tcb` into `NAME_32.bin` for the `/modu` plugin upload.
- **Long program names:** the module header holds 15 characters; 44 of 248 repository programs are longer and silently went to the file system. A longer name is now shortened the same way everywhere (first 10 characters + `~` + 4 hex digits of the CRC32 of the full name), in the upload, the loader, `TinyCToFlash` and `tcb2plug.py`.
- **Move an existing program:** `TinyCToFlash [slot]` / `TinyCToFs [slot]` and a button per slot row on `/tc` move the program between the file system and the plugin flash on the device, no PC needed; the slot is reloaded and restarted. Tested on the C3 both ways with a running slot.
- **`TinyCToFlash` / `TinyCToFs` restart an idle slot too:** a program whose `main()` has returned (callbacks, web handlers, commands only) has `s->running == false`, so it came back loaded but dead after the move (reported by Hans on the C3: `/pwr` answered "TinyC busy"). The slot is now restarted when it was started and not stopped (`s->started`), not only while `main()` is still running. Tested on the S31 with `sml_chart_eco_shelly.tcb`.
- **Slot row after the move:** name and version are read from the TLV header of the flash copy when the `.tcb` file is gone, so the row shows the plain name and version again and the repository update check no longer offers the version it already has (Hans).
- ⚠️ **Fix: callback running while the VM task still cleaned up after `main()`** (the real cause of Hans' "NULL locals" after `TinyCToFlash`): `main()` returning sets `vm.halted`, and the VM task then still runs `tc_free_all_frames()` and the persist restore without the slot mutex. A callback that took the mutex in that window (`EverySecond`, a web handler) ran on `frames[0]` while the task freed it: `NULL locals @ LOAD_LOCAL fp=0 ... fc=0`, `Callback error 12`, `crash.log ctx=EverySecond`. `tc_slot_dispatchable()` now also needs `main_done`, and the task sets `main_done` only after its clean-up. Reproduced on an S3 (about every second restart of a 41 KB program), see the test run in the commit message.
- **File manager (`/ufsd`):** a file over 256 KB uploaded in the USB view went to the SD card / flash instead of the stick (the page only knew the `/ffs/` prefix); `/usb/` and `/usb2/` are used now, and the current view is the default when the URL has no `dir=`. The SD/Flash switch is only offered with two different file systems (without an SD card both links showed the same flash). A stick that is pulled while the file manager shows it resets `dfsp`, so `UfsList` no longer walks a dead volume.
- Docs: `TinyCChkpt` only lists the table and packs `app0`; the plugin partition is added with the plugin driver's **`chkpt a<n>`** (not `TinyCChkpt a<n>`).
- `/tc` slot row in two lines (Hans): number and name on the first, a small grey second line with version, size and RAM. The symbol in front of the size (⚡ plugin flash, 💾 file system) is the link that moves the program (after a confirm), so the sixth button is gone and the row keeps five.
- Plugin page: an `xtcb` row has no init checkbox, only delete. Design and measurements: `ENTWURF_TCB_im_Plugin_Flash.md`.
- **RAM per slot** (03.12.2026): how much RAM a slot holds is shown in four places. The `TinyC` console command, the telemetry (`TinyC` / `TinyC<n>`) and the status row on the main page carry `"Ram"` (bytes): the slot structure, a RAM copy of the program, stack, globals, constants and heap. A program run from plugin flash adds no program copy, so the figure drops by its size (frame buffers cached for local variables are not counted: a close lower bound). The `TinyC VM Slots` panel prints it as `(<program> kB, RAM <n> kB)`, and the plugin menu shows it in the RAM column of an `xtcb` row.
- ⚠️ **Boot check no longer drops slots that live in plugin flash:** at start the loader checked each `/tinyc.cfg` entry against the file system and removed the entry of a program that exists only as `xtcb`, so such a slot did not come back after a reboot. The check now also looks in plugin flash. Found on the P4 (.118) and the C3 (.87) with callback-only slots.
- **Long-term test** (from 03.12.2026): .118 (ESP32-P4, energy slots) and .87 (ESP32-C3, 6 slots) run from plugin flash. .87 gained about 17 KB free heap after the conversion.

- **`pinMode(pin, 256 + flags)` sets the pad flags only** (02.12.2026, ESP32): 1 = open drain, 2 = pull-up, 4 = pull-down, the pin keeps its function. A serial TX becomes open-drain with `pinMode(tx, 257)` after `serialBegin` (half-duplex servo bus, RX and TX tied together, one pull-up); `serialClose` restores the pad. Wish of gemu for the STS3032 bus of the MuShibo robot. Built, not yet run on a device.

- **ESP-NOW wall button (ESP8266): reply and channel search; `gm24g_lamp.tc` answers button packets** (1.12.2026, measured on hardware). The ESP8266 sketch moved to `tools/espnow_button_esp8266/`. Finding: a UNICAST packet of an ESP8266 does not reach an ESP32 that is logged in to a router (0 of 20 in every role / power / PHY setting; with the ESP32 not logged in 20 of 20 and acknowledged), a broadcast arrives 20 of 20, and the ESP32's reply back to the ESP8266 arrives 20 of 20 - so the return channel works, the old note "the ESP8266 never sees the ACK" was imprecise. `gm24g_lamp.tc` now answers every valid button packet with `'A','C','K', counter` (unicast to the sender); the button (config option "Wait for reply", default on, new config version 0xB8) listens after each copy, stops at the first reply (normal press: one copy, about 45 ms awake instead of five copies / 125 ms) and, when the stored channel is silent, tries channels 1..13 and stores the one that answered, so a router channel change needs no new setting. Tested ESP8266 + ESP32-S3 (receiver logged in on channel 1, and logged out on channel 13: worst-case search about 1.05 s once). **Needs the new `gm24g_lamp.tcb` on the lamp controller (.156) - not loaded there yet; a button with "Wait for reply" on and a receiver that does not reply makes every press a full channel search (switch it off for such a receiver).**

- **Example `steuve.tc` v026** (meierchen006, 30.11.2026): a control contact (Shelly 1 on the control input of a device) no longer counts towards the rated power of the SteuVE (`EEBusCsMax`, v025): it only switches and consumes nothing itself. The controlled device can be given for a control contact (heat pump, air conditioner, wall box, storage; v026): display only, the control is unchanged. Stored in an existing persist variable, so the settings survive the update. `steuve.html` locks the rated power for a control contact and offers the choice of the controlled device. Running in the test net on both SteuVE since 29.11.2026.

- **SMGW reader 1.2.3** (Andreas, 01.12.2026; `docs/smgw/`): `smgw.html`: the button "Daten jetzt sichern" (FTP) no longer shows a green "fertig" after 30 s when the line above reports an error, the message follows the result (red "fehlgeschlagen" or green with the result text). `smgw_kosten.html` loads faster: the own values of older years (about 1.3 MB each, 8-9 s over port 82) come from the browser's IndexedDB in the background and are compared with the SD card at most once a day, which monthly files and whether the supplement file exist is remembered too (no more 9 single requests, mostly 404, at start); the running month reads "vorläufig, bis heute 15:00" instead of "bis gestern". Slots, guide and firmware unchanged.
- **Docs gallery: "Energy management"** (Andreas, 02.12.2026; `tinyc_docs/gallery/energy*.md`, `tinyc_docs/images/gallery/energy/`): new gallery category with EEBUS control box, SteuVE and SMGW reader (de/en, 16 screenshots from a test network, example values only); notice "for test and development only, not an approved control device" on top.

---

## 1.6.86 — 2026-11-29

- **Upstream merge (29.11.2026): Tasmota 16.0.0.7, 176 upstream commits** (arendst/development, 28.11.2026). Platform espressif32 **2026.11.51** (before 2026.09.50), esp8266 2026.11.00; PlatformIO Core 6.2.0 or newer is required. Upstream changes that matter here: the web server sends empty chunks only through `WSContentEnd()`, uploads check the web password and the file type before taking data, `handleClient()` runs only while the web server is on, the BearSSL GHASH is replaced by a Tasmota version, SML fixes (ESP8266 serial mode, memory leak when the serial mode is changed). The fork's own parts (send budget and loop watchdog feed, SD card expander and error log, SHIP/CBC ciphers for the EEBUS drivers, keep-alive handling) were carried over line by line.

- Camera page: fixed-size image box (aspect ratio from slot, width min(640px,96vw)) so the picture no longer collapses on stream gaps and no longer rescales when the slot-0 sensor text changes width.

- **`webcam_tinyc.tc`, AI-Thinker (`-DBOARD_AITHINKER`): the white flash LED as a night light** (28.11.2026). New "White LED" block on the Camera Setup page: Off / On / Automatic (dark = the "Light" value of the main page below a threshold, default 2500). It switches Tasmota's Relay1 (`Gpio4 224`, `PowerOnState 0`) through `tasm_power`, so the existing "Use flash LED" option keeps working and nothing touches GPIO4 with PWM (the camera clock is on LEDC). Automatic switches the LED off for 2 s every 2 minutes to read the ambient light again. On/off only, no dimming. Tested on an AI-Thinker ESP32-CAM: Off/On/Automatic switch the relay; Automatic in the dark not tested.

- **Audio plugin (I2SAUDIO) on a classic ESP32 with camera: fixed I2S port 1** (28.11.2026). esp32-camera drives I2S0 (DVP) and does not register it with the I2S driver, so `I2S_NUM_AUTO` picked port 0 and would have broken the picture. With `USE_TINYC_CAMERA` / `USE_WEBCAM` on the classic ESP32 the plugin host now takes port 1; other targets keep `I2S_NUM_AUTO`. If no channel can be allocated the driver logs `I2S: no channel on port N (err 0x..): port in use? audio not started` instead of staying silent. Tested on an AI-Thinker ESP32-CAM: plugin starts, camera keeps streaming; no audio hardware connected.

- **SML CRC mode (`=soC`): entries near the end of a telegram were never decoded** (Hans/ottelo, issue ottelo9/tasmota-sml-images#75, 27.11.2026). `sml_shift_in()` stopped scanning `sbsiz` + 8 bytes before the end sequence, so any entry that starts in the last ~56 bytes was skipped (on an Iskra MT691 the power 16.7.0, the last list entry; with `=soC` 1.8.0 and 2.8.0 were decoded, 16.7.0 never). The scan now runs up to the end sequence and the copy length is clamped per entry (the old `len--` shortened by one byte per hit and was never reset); the entry buffer is cleared before each copy so no bytes of the previous entry remain behind a short one. The same loop is in official Tasmota 16.0.0 (`xsns_53_sml.ino`). Taken over unchanged from Hans; not tested on a meter with CRC here.

---

## 1.6.85 — 2026-11-26

- **SML family from ottelo (25.11.2026): gas/water flow in `/pwr` and over MQTT (issue #111), CT002 no longer aborts charging because of a full Venus and warns when the phase search hangs, Eco/Shelly shows the "last request" info.** Taken over unchanged (`ct002_common.tc`, `eco_shelly_common.tc`, `sml_chart_common.tc`, `sml_descriptor.tc`, the six SML programs); all examples compile, the six `.tcb` differ from his by 2–15 bytes as before (his compiler, IDE 1.6.80, is older than our latest compiler commits).
- **Upload server (port 83): a short write is retried** up to four times (25 ms apart) before the upload is given up with "write failed" (a transient SD error was suspected, reported by Andreas). Logged as `TCC: upload write returned 0 ...`. Not reproduced on a device yet.
- Example `mpu9250_probe.tc`: reads WHO_AM_I and probes for a magnetometer (the "9 DOF" board turned out to be an MPU-6500).
- **EEBUS SteuVE firmware v043** (meierchen006, 26.11.2026): incoming writes checked against SPINE. A write to a function the SteuVE does not announce as writable gets errorNumber 6 instead of 0; discovery announces `write` with `partial`; a write without `partial`/`delete` is a full write (replaces everything: without `timePeriod` the limit has no end, without `isLimitActive` or `value` it is rejected); `delete` is only accepted on `timePeriod`, anything else gets errorNumber 8; `number`/`scale` are also read with blanks around the colon. Tested in the test net with Steuerbox v247: limit 8160 W for 120 s accepted, split to both gateways, released.
- **Example `steuve.tc` v024** (meierchen006, 26.11.2026): one consumer that does not answer no longer stops the others. After a restart with a device switched off, only the last unknown slot was probed (and the probe ran before the network was up), so the other slots stayed "no answer" until "Save". Now a slot keeps its known type without an answer, slots are probed in turn after 20 s uptime, and a slot that missed 3 rounds is only asked about once a minute (every timeout blocked the page and console for a few seconds). A Shelly 1 that was off at start is recognised as control contact again as soon as it answers. The consumer list is kept when updating from v012 or newer.
- **SteuVE guide and description updated to firmware v043 / script v024** (`docs/eebus_anleitungen/ANLEITUNG-SteuVE.pdf`, `info/xdrv_128_eebus_steuve.md`): fixed IP addresses for all consumers, firmware update with the safeboot layout ("Nicht genug Speicherplatz" → `/u4?u4=fct`), tests of 26.11.

## 1.6.84 — 2026-11-26

- **EEBUS SteuVE firmware v042** (meierchen006, 24.11.2026): dead connection slots of the same peer are cleared, one connected slot per peer; `steuve.html` prefers the connected slot (the page showed "not connected" after an HEMS restart although the heartbeat arrived).
- **EEBUS SteuVE firmware v041** (meierchen006, 24.11.2026): DeviceConfiguration keys as keyId → meaning pairs (up to 8 per entity; keyId ≥ 6 was not recognised); a release is never sent with value 0 W (nominal power instead). Both only in the built-in Steuerbox functions (`EEBusLpc` …); a SteuVE in role 3 does not write limits.
- **EEBUS Steuerbox v247** (meierchen006, 24.11.2026): the same three changes as SteuVE firmware v041/v042 (keyId pairs, never 0 W, dead connection slots cleared).
- **SteuVE guide and description updated to firmware v042** (`docs/eebus_anleitungen/ANLEITUNG-SteuVE.pdf`, `info/xdrv_128_eebus_steuve.md` with control contact, Shelly 1 and mandatory binding).
- **SMGW docs 1.2.2** (Andreas, 25.11.2026): guide with the one download `tinyc32s3-eth-smgw-dateien.zip` (the zip in this release carries it), connection sketch, notes on the IDE.
- **Push check: `pre_push_secrets.py` now works from a git worktree** (Andreas, 25.11.2026): it found neither `secrets.txt` nor `user_config_override.h` there and skipped the check. It now looks in the common `.git` and in the main working folder, and **stops the push when git itself fails** (e.g. exFAT without `safe.directory`) instead of letting it through.
- **New `scripts/check_push_full.py`** (Andreas): before a push it also checks author, committer, commit text, file names and the content of `.gz` / `.zip` / PDF streams against the same list, and lists images and PDFs to look at by hand. Read-only. See `scripts/PRE_PUSH_SECRETS.md`.

## 1.6.83 — 2026-11-24

- **⚠️ EEBUS Steuerbox v246 and SteuVE firmware v040** (Andreas, 23.11.2026; images `tinyc32s3-eth-guard` / `tinyc32s3-eth-steuve` rebuilt, `docs/EEBUS_ETHERNET.md`): checked against the LPC test specification V1.0.2, the SPINE test specification V1.1.0 and the SHIP test specification (not certified, some cases checked in code only). Steuerbox v244–v246: immediate reconnect when the grid comes back, every rejected limit goes to the operation log, SPINE per test specification (subscription/binding lists readable, NACK for a binding on NodeManagement or a wrong target, `useCaseAvailable` ignored, subscription delete with wildcards, error 9 → bind again, JSON with whitespace). SteuVE v037–v040: a limit is rejected while the script is not running (an ACK is a promise, LPC-IG), binding is mandatory, SHIP as in the Steuerbox v242, only the trusted Energy Guard may call, own reconnect when the Energy Guard ends a connection it opened. Tested on the Steuerbox against a real SMA Home Manager 2.0 (heat pump + wallbox): limit 8160 W read back as active after 3 s, heartbeat PT60S accepted, the limit expires after 120 s. The Home Manager logs 9912/9913 ("did not respond") although both devices applied the limit within 2–6 s. The SMA Home Manager splits the Steuerbox limit evenly by the number of EEBUS devices in its device list (here 3, including one that was registered but not connected): 8160 W / 3 = 2720 W per device. Remove unused EEBUS devices from the Home Manager, otherwise the real devices get less than needed.
- **Pages and script:** `steuerbox.html` with the operation log, `steuve.html` (22.11., with the control contact), `steuve.tc` v022; guides for the Steuerbox v246 and the SteuVE v040 in `docs/eebus_anleitungen/`.
- **⚠️ Update order for the SteuVE gateways:** a SteuVE now demands a binding for the failsafe values (DeviceConfiguration) as well. An Energy Guard above it must bind LoadControl **and** DeviceConfiguration, otherwise it gets error 9. A new gateway needs `EEBusCsTrust <SKI>` of the Energy Guard first, otherwise it does not let it in.
- **`tls_mini`: `TlsPeerCertDer()`** (+9 lines) gives the first 1024 bytes of the peer certificate of the last connect; needed by Steuerbox v242+ and SteuVE v038+ for the SKI check.
- **`xdrv_126`: forward declarations** of `EebusSrvAbbruch` / `EebusSrvHelloStart` (as in 128/129); without them `tinyc32s3-eth-guard` did not compile.
- **IDE: clear message after cancelling the web password prompt** (Andreas, 24.11.2026): after two cancels the Load / Upload buttons looked usable but the device answered 401 and nothing happened. The IDE now shows a banner "Kein Passwort eingegeben – Laden und Hochladen sind gesperrt" and asks again on the next try. IDE only: run `TinyCIde`, no firmware flash needed.
- **IDE: "Device requires a password" instead of "No device reachable"** (Andreas, 25.11.2026): with a web password and a cancelled prompt the status request got a 401 and the compile output claimed no device was reachable. IDE only.
- **IDE: opened via `smgw.local` (mDNS name) now counts as "served from the device"** (Andreas, 25.11.2026): the "✕ Close" button was hidden and the device field not locked unless the host was a numeric IP. IDE only.
- **IDE: the compile output says why no device was found** (Andreas, 25.11.2026): "No device address entered" when the Device IP field is empty (this was the real cause of the message after opening the IDE via `smgw.local`: the field stayed empty, so the ABI check never ran), "No device reachable at <address>" otherwise. IDE only.
- **`/tc_api?cmd=writefile` no longer cuts a file to 0 bytes when the request body did not arrive** (thc08, discussion #145, 25.11.2026): an empty body (big POST on a device with little free heap) left the file empty and the answer said ok. Now: 400 "empty body, file not changed" (`&empty=1` writes an empty file on purpose), 507 on a short write. **Needs a firmware flash.** The IDE compares the size the device reports with the bytes it sent and shows "Save FAILED" (it showed the editor length before); IDE only, run `TinyCIde`.
- **New image `tinyc32s3-eth-smgw`** (Andreas, 25.11.2026; Waveshare ESP32-S3-ETH, `docs/smgw/`): the SMGW reader ready to flash. SD card on SPI, mDNS `smgw.local`, web password notice on the main page, **no fixed LAN or Wi-Fi address (DHCP)**, no MQTT or location preset, **no FTP server**. Tested by Andreas on a fresh reader including a cold start after 3 minutes without power. Everything else for the reader (SD card files, slot scripts, guide 1.2.1, Excel sample) comes in **one download, `tinyc32s3-eth-smgw-dateien.zip`**. The device block and the env are kept in `docs/smgw/firmware/`.
- **`webcam_tinyc.tc`: frames per second on the main page and a shorter capture pause** (25.11.2026): rows "FPS (new frames)" (JPEG size changed, the real sensor frames) and "Captures/s"; `CAM_LOOP_DELAY` default 100 → 30 ms (XIAO 6.3 → 15.8 real stream fps; 20 ms once failed to start).

## 1.6.82 — 2026-11-23

- **SMGW reader 1.2.0** (Andreas, 23.11.2026, replaces 1.0.0; `docs/smgw/`): slot 0 1.1.6, slot 1 1.1.0, slot 2 1.1.1, both pages and the guide (52 pages) 1.2.0. Slot 0 1.1.6: gateway logbook messages are no longer cut at 230 characters (now up to 470, e.g. message 10165 in full); `smgw.html`: the list of the last 12 errors in the tab "Logbuch" can be folded. New: gateway logbook on a button press (`SMGWLogbuch`, tab "Logbuch"), login / logout switch on the pages (only with a web password), tariff variants, monthly advance payment per tariff sheet, charts with a scale, `SMGWTestTag` raw answer as `/smgw_testtag.secret`. ⚠️ Build the firmware new from `universal` 18.11.2026 or later with `#define TC_MAX_FILE_HANDLES 8` in the device block. Tested by Andreas under load on ports 82/83 (150 s, no hang).

IDE only (already on `universal`; run `TinyCIde`, no firmware flash needed):

- **⚠️ IDE compiler: `OnMqttData` was missing from the callback list** (mi-hol, discussion #144, 23.11.2026): the firmware looks callbacks up by NAME in the function table, but the compiler only wrote the names in `CALLBACK_NAMES`. A function `OnMqttData(char topic[], char payload[])` was compiled as a normal function and never called: `mqttSubscribe()` ran, messages arrived, nothing happened and no error was shown. Programs that use `OnMqttData` must be recompiled with the new IDE; the four SML examples that use it (`sml_ct002`, `sml_eco_shelly` and both chart versions) are rebuilt. Workaround with the old IDE: name the function in `taskRunning("OnMqttData")`.
- **IDE compiler warns about callbacks that are never called** (mi-hol, 23.11.2026): a function whose name starts with `On` or `Every` but is not a known callback gets a warning with the list of known names. Catches typos and a forgotten `CALLBACK_NAMES` entry. A helper function that happens to be called `OnFoo` gets the warning too and can ignore it.
- **Two examples fixed** that the new warning found: `guiton_display.tc` defined `OnUDP()` (the callback is `UdpCall`), `webui_watchdog.tc` defined `EveryMinute()` (there is no such callback, it now counts in `EverySecond`), so its heap and WebUI check never ran.

## 1.6.81 — 2026-11-22

- **⚠️ ESP32-S3: Matter is now a plugin in `tinyc32s3.bin`; `tinyc32s3-matter.bin` keeps it built in** (22.11.2026): the built-in Matter engine costs every S3 about 33 KB of static RAM, used or not. Measured on the same S3 build: static RAM 140,700 → 107,172 bytes (−33.5 KB, 42.9 % → 32.7 % of the 320 KB), flash −48 KB. `tinyc32s3.bin` is built with `-DUSE_MATTER_C_PLUGIN_ONLY` and the partition table `app3904k_fs11328k` (it has the 256 KB `custom` partition the plugin lives in); `MATTERF_32.bin` is the plugin, see `MATTER_PLUGIN.md`. ⚠️ **If you already run Matter on an S3 and update over the air, flash `tinyc32s3-matter.bin`** (Matter stays built in), or create the plugin partition once with `TinyCChkpt a` (formats the file system) and load the plugin.
- **⚠️ ESP32-S3: IDLE task stack 3072 bytes instead of 1024** (`CONFIG_FREERTOS_IDLE_TASK_STACKSIZE`, `custom_sdkconfig`; 22.11.2026): with 1024 bytes a burst of network and file traffic ends in `Stack canary watchpoint triggered (IDLE0)`. Found by Andreas on the EEBUS Steuerbox (S3 + W5500), reproduced on a plain S3 with Wi-Fi and no SD card (three parallel downloads on port 82 plus continuous uploads on port 83: 3 of 3 restarts with 1024, none in 120 s with 3072). `TinyCStack` does not show the spike. See `TinyC_Custom_Builds.md`.
- **mDNS: no crash after the Wi-Fi interface was rebuilt** (Andreas, 21.11.2026): mDNS caches the `esp_netif` pointer and refilled it while the interface was still alive, so after `WiFi.disconnect(true)` / `Wifi 0` the next connect crashed in `esp_netif_is_netif_up()` (about one rebuild in six). The cleanup now runs on every ESP32 build. Also: `Status 11` showed days of downtime after `Wifi 0` (`WifiDisable()` did not stamp `Wifi.last_event`).
- **Web widgets in several slots** (20.11.2026): `webToggle` / `webSlider` ids took the slot from a global (`tc_current_slot`) and could end up in the wrong slot; they now come from the VM that draws them.
- **Plugins on the S3: I2C bus 2** (19.11.2026): the plugin jump table's slot 1 pointed at bus 1 whenever `USE_I2C_BUS2` was not defined, so plugins never reached the second bus of a board with two (`MAX_I2C > 1`).
- **⚠️ A web password now protects uploads and port 83** (Andreas, 17.11.2026): with a password set, port 83 and the other upload ways ask for it (port 83 takes a token from `/tc_api?cmd=ultok`), so a script that uploads without logging in stops working.
- **⚠️ TinyC cameras: no hidden default board** (18.11.2026): `webcam_tinyc.tc` stops at an `#error` unless you name the board (`-DBOARD_DFROBOT`, `-DBOARD_WAVESHARE`, `-DBOARD_GOOUUU` or `-DBOARD_AITHINKER`, or `#define` it). A push without `-D` used to give the DFRobot pins and night vision on any board.
- **Waveshare ESP32-S3-CAM** (14.–19.11.2026): expander driver and pins for the camera script, audio codecs (ES8311 + ES7210) on either I2C bus, SD pins released.
- **File manager sorted; `TC_MAX_FILE_HANDLES` can be set** (Andreas, 18.11.2026): folders first, then files, alphabetical; a higher handle count raises the SD pool with it.
- **EEBUS** (Andreas, 15.–22.11.2026): SteuVE v033 (code v032: the ACK on a limit is a commitment, `EEBusCsReady` / `EEBusCsFail` / `EEBusCsQuelle`; fragmented WebSocket messages are reassembled), `steuve.tc` v021 with the contact type (Shelly 1, NC/NO), new pages and manuals, TLS send buffer 1024 (SHIP 9.2). The `eebus-eth` images are rebuilt separately.
- **Smaller:** `"Active"` next to `"Running"` in the TinyC command and sensor JSON; P4 Ethernet base MAC from the eFuse; `httpGet` diagnostics when the socket pool is full; `uDisplay` `:T` timing line no longer touches SPI colour panels; ESP32-C5 builds without the legacy `twai_*`; WAVE ROVER (ESP-NOW link, lidar page, floor sensors) and the ESP-NOW wall button for an ESP12 with guides.

## 1.6.80 — 2026-11-13

- **Hardware pulse counter in TinyC: `pcntBegin(unit, pinA, pinB, filter_ns)`, `pcntRead(unit)`, `pcntClear(unit)`, `pcntEnd(unit)`** (ABI 35, `USE_TINYC_PCNT`, ESP32 with PCNT; 13.11.2026): the ESP32's PCNT counts pulses in hardware (no interrupt, no VM time) and **ignores every pulse shorter than `filter_ns`** (hardware limit about 12 us); `pinB < 0` counts the rising edges of `pinA`, `pinB >= 0` decodes a quadrature encoder (x4, with a direction). The 16 bit counter is accumulated to 32 bit by the driver. The pins must be free in Tasmota (the `pinMode()` rule: `Gpio34 0`, not `Counter1`); the units of a slot are released when it is stopped or unloaded; ESP32-C3, ESP8266 and `-DTINYC_NO_PCNT` answer 0. **Why:** on the WAVE ROVER Tasmota's counters ran at full speed next to the motor PWM with the wheel held still (4826 / 8093 ticks in 3 s) and a millisecond debounce would also swallow the 2000..5000 real pulses per second. With `pcntBegin` and a 10 us filter the held wheel counts 172 ticks in 3 s instead of about 8000, both sides count the same at the same command (4399 / 4391), and the stall guard stops the rover about 0.8 s after the last tick of a blocked wheel. `examples/common/wheel_enc.tc` uses it (`ENC_PCNT 1`, falls back to Tasmota's counters), its default is now **1078 ticks per wheel revolution** (hand measured: 1031 / 1125; the estimate of 350 was three times too low).
- **Classic ESP32 `plain` build without Bluetooth: +36 KB internal heap** (13.11.2026): the stock Tasmota arduino-libs have `CONFIG_BT_ENABLED=y`, which keeps about 36 KB of internal DRAM reserved on a classic ESP32 even when Bluetooth is never used. Measured on a classic ESP32 without PSRAM (ESP32-D0WDQ6, 4 MB), about two minutes after boot, no programs: heap 102 -> **144 KB**, total internal heap 207 -> **245 KB**, largest free block 53 -> **110 592 B**; on the WAVE ROVER with `rover.tc` running 63 -> **100 KB** (largest block 98 304 B). Found with serafma (#142): the image of his 15.5.0 test build had a 251 KB internal heap and the same 110 592 B block, the Core (3.3.8) was the same as the official 15.5.0 (114 KB). `tinyc32-4M-plain` has no BLE / Bluetooth driver, so nothing is lost; builds with BLE (`USE_BLE_ESP32`, TinyC `ble*` / SPP syscalls) keep Bluetooth. Build recipe (local `platformio_override.ini`): `custom_sdkconfig = CONFIG_BT_ENABLED=n` plus `lib_ignore` `esp-nimble-cpp` / `NimBLE-Arduino`; the ESP32 SDK libs are rebuilt (about 4 minutes) and are shared by every classic ESP32 env, a classic env WITH Bluetooth rebuilds them again. ⚠️ **Since 1.6.80 the `tinyc32-4M-plain` image of the testing release is built this way**: it no longer contains Bluetooth. It had no Bluetooth driver anyway; a classic ESP32 build that needs BLE (`USE_BLE_ESP32`, TinyC `ble*` / SPP) has to be built with Bluetooth.

- **SMGW reader 1.0.0** (Andreas, 13.11.2026, replaces v016): after a full review of the guide against scripts, pages and firmware. Fixed: the first fetch started at the author's own first measuring day (now 01.01.2024, days without meter data are skipped), a tariff sheet that could not be read was replaced by example values on "Save" (now locked, backup `/smgw_tarif.bak` before every save), tariff windows counted the end time (now quarter hours, end exclusive), the October change of the clock (02:00-02:45 delivered twice; the day view showed too high a power), exchange prices left a gap after midnight, several statements in the guide (security, retention, CSV, references). All parts carry the same version; the files are now `slot0-smgw_1.0.0.tc`, `slot1-smgwweb_1.0.0.tc`, `slot2-smgwkosten_1.0.0.tc`, `ANLEITUNG-SMGW-Leser_1.0.0.pdf` (the old versions are gone); compiles with 1.6.78 or later. Tested only with a PPC gateway and a meter with consumption and feed-in.
- **SMGW reader finished: guide v016, `smgw.html` v069, `smgw_kosten.html` v044, `slot2-smgwkosten_v007`** (Andreas, 13.11.2026): the page title says "Smart Meter Gateway Leser"; the day chart, the table of quarter hours and the tiles "Höchste Leistung" show the whole quarter hour ("16:45 – 17:00 Uhr"); a new button "Als PDF drucken" on day, month, year and years (light view, one A4 page, with a header); the axis colours follow Hell/Dunkel. Guide v016 (41 pages): 3.1 "Den Leser wiederfinden" (`http://smgw.local/`, with the stumbling block of an old FRITZ!Box entry of the same name), the LAN socket of the reader is fixed to the gateway (the path "laptop on the LAN socket" is gone), new 5.1 "Dateien holen – woher, wohin" (which file goes where; on the SD card only the `.gz`, the firmware serves it first and takes the `.html` only when there is no `.gz`). `slot2-smgwkosten_v007.tc` replaces v006 and needs TinyC 1.6.78 or later; `slot0-smgw_v022` and `slot1-smgwweb_v009` are unchanged. No credentials, meter numbers or gateway IDs in the files.

## 1.6.79 — 2026-11-13

- **EEBUS Steuerbox and SteuVE pages: new tab "Status"** (Andreas, 12.11.2026): `steuerbox.html` and `steuve.html` get a read-only tab on the right, refreshed every minute: card "Gerät" (Status 1/2/4/5/11, UfsSize/UfsFree, TinyC on the SteuVE) and card "Kopplungen (EEBUS)" (EEBusStatus). WLAN name, MAC, host name and SKI are deliberately not shown. Only lines are added (steuerbox +71/-1, steuve +63); the driver files are unchanged. `steuerbox.html` runs on a real box since 09.11.; `steuve.html` runs on two SteuVEs in Andreas' test network since 12.11. (tab "Status": both cards fill).
- **The upload server (port 83) no longer keeps a task alive: 8 KB of RAM back** (ESP32): the raw-socket upload server (file manager, EEBUS / SMGW pages) ran a task with an 8192 B stack forever that polled the listener every 25 ms; measured on the WAVE ROVER its high-water mark was 1000 B. The main loop now polls the listener and starts a task for ONE connection, which ends with the upload (a fragmented heap that cannot give 8 KB contiguous answers `503 FAIL no memory for the upload task`). Checked with 8 kB and 300 kB uploads (checksums equal; a 1 MB file was refused with `no space`, the file system of the rover is 1.3 MB). The FreeRTOS tasks of a classic ESP32 TinyC build used 62 KB of stack, 30 % of the whole heap.
- **`TinyCStack` lists every FreeRTOS task** (`Tasks`: name, stack size in bytes, stack never used; `TaskStackTotal`) and **`TinyCHeap` the structure sizes** (`sizeof`: `TcSlot` 2104 B, `TcVM` 1824 B, `TINYC` 2732 B, one locals block 1024 B). Measured on a classic ESP32 without PSRAM: loopTask 12288 B (4356 B used), `tinyc_vm0` 12288 B (`TinyCStack <bytes>` sets it, 8192 saves 2-4 KB per slot, the default stays 12288), `tiT` 4608, `arduino_events` / `esp_timer` / `Tmr Svc` 4096 each.
- ⚠️ **Fixed: every start of a program leaked 1 KB of internal RAM** (IDE "Run", `TinyCRun`, reload, autostart): `tc_vm_load()` allocates `frames[0]` "for main()", and the entry code of the program then CALLs `main`, whose frame lands in `frames[frame_count]` = `frames[0]` again; `tc_frame_alloc()` overwrote the pointer and lost the first block (`TC_MAX_LOCALS` x 4 B = 1 KB). Found on the WAVE ROVER (classic ESP32, no PSRAM) with the phase markers of `-DTINYC_HEAP_DEBUG` plus a log of every frame block: the addresses of the lost block moved up by exactly 0x404 (1028 B) per start. Measured before: free heap -1 KB per load/run/unload cycle, 35 KB gone after 28 cycles with seven different programs (an empty program leaked as much as a large one), after: 8 cycles 92.2-92.4 KB, six other programs stable within 0.5 KB. This is the long-known "~1 KB per slot restart" decline of the free heap (every IDE reload cost memory until the next reboot; ESP8266 has the same code with a smaller frame). The frame slot now reuses a block it still owns (zeroed, exactly what a fresh `calloc` handed out before).
- **`TinyCTlsGueltig`: validity of the peer's TLS certificate** (Andreas, 11.11.2026, patch 0014): every smart meter gateway sends its TLS certificate when a connection is set up, and it holds the date by which the gateway has to be replaced (seven years after activation at PPC; TRuDI shows it as "Zertifikat der TLS-Verbindung"). `tls_mini` keeps the first 1024 bytes of the first certificate on the unverified path (`setInsecure`, fingerprint decoder) and parses serial number, validity (UTCTime / GeneralizedTime) and the subject CN (`BearSSL::TlsPeerCertInfo()`, no class field, the handshake is unchanged); the console command `TinyCTlsGueltig` (ESP32) answers `{"host","von","bis","zeit":"UTC","fuer","seriennr","seriennr_hex"}`, `fuer` only with the last 4 characters because every command answer lands in the log and the CN of a gateway is its device ID. Checked on test certificates (P-256, P-384, a date after 2050, cut off, garbage) and on an S3 against a real gateway: same values as TRuDI.
- **SMGW reader: tariff sheets per year, gateway certificate, guide v013** (Andreas, 11.11.2026): `smgw_kosten.html` v038 (one tariff sheet per calendar year with supplier, grid charges, levies, taxes and §14a; "Modul 1 / Modul 3 gilt ab"; module 3 windows in quarter hours with the end exclusive; a new tariff comparison with "Verbrauch aus" and a forecast row; the billing year shows the calculated §14a benefit; feed-in tariff tab; the current year loads first and finished months are cached in the browser), `smgw.html` v060 (status tab: validity of the gateway's TLS certificate), `slot0-smgw_v022.tc` (reads the certificate after the daily firmware fetch and writes `/smgw_gateway.json`, only the last 4 characters of the ID), `slot2-smgwkosten_v006.tc` (exchange prices kept for seven years instead of two), guide v013 (35 pages, new sections 9.5, 11.3, 11.5, 11.8 "So wird gerechnet"). The README now says that `webOn()` in slot 1 / 2 needs firmware after 03.11.2026. Slot 0 v022 needs `TinyCTlsGueltig`, without it only a log line.
- **PCA9685 servo driver and `arm_servos.tc`** (`examples/common/pca9685.tc`, `examples/arm_servos.tc`): pure TinyC driver for the 16-channel PCA9685 (50 Hz, 1500 us = servo centre, `pca_us`, `pca_off`, `pca_all_off`) and a six-joint arm program (slider per joint, slow ramp, per-joint limits, master switch). Checked on 12.11.2026 on an ESP32-S3 with a real chip: registers read back (prescaler 121, 1500 us = 0x133, the off bit works) and one servo on channel 0 swept 700..2300 us and back to centre, about 40 mA without load. Joints count 1..6 in the commands, PCA channels 0..15. The other five joints and the load of a real arm are not tested.
- **WAVE ROVER:** the 128x32 OLED shows the battery charge in percent (from the 3S pack voltage) and the IP on one page and the state on another (on a 1-bpp panel `dspColor(0xFFFF, ..)` draws nothing: colour 1 is used there); `rover.tc` frees the I2C addresses of its sensors when it is stopped or replaced, so a reload no longer ends with "Vbat 0" and no yaw.
- **Note for program authors:** `CleanUp()` runs only at a **restart**. When a program is stopped or replaced (IDE "Run", `TinyCRun`, unload) the callback is **`OnExit()`**: release I2C addresses (`I2cResetActive`), serial ports and the like there, otherwise the next start of the program cannot claim the address again.
- **`eebus-eth` release rebuilt** (12.11.2026): Steuerbox v233, SteuVE v030, settings ID 5002 (`-DEEBUS_ETH_HOLDER_5002`), the new pages with the "Status" tab.

## 1.6.78 — 2026-11-11

- ⚠️ **Fixed: stopping or reloading one slot no longer closes the UDP port and the serial ports of ANOTHER slot** (gemu2015/Sonoff-Tasmota#142, found by serafma): the general-purpose UDP port (`udp(0, port)`) belongs to the driver, and the unload path closed it whenever no other slot used UDP *globals*. `sml_eco_shelly.tc` in slot 0 binds once and never rebinds, so loading any program into slot 1 (the IDE stops the slot first) made its UDP calls time out while HTTP kept working; `tc_serial_close_all()` closed the serial ports of all slots on every unload (one handle array). The driver now records the slot that opened the UDP port / a serial handle (`udp_port_owner`, `tc_serial_owner[]`) and an unload closes only its own. Reproduced and checked on an ESP32-C3 with `examples/udp_slots_test_a.tc` (slot 0, UDP 5005 answers "pong") + `udp_slots_test_b.tc` (any second program, `SERIAL 1` opens a serial port): slot 1 loaded / reloaded while running / with a serial port / unloaded: 3 of 3 answered each time, unloading slot 0 still closes the port. Not tested: a real Modbus program in slot 0. Workaround on older firmware: start both programs by autostart (boot stops no slot) or restart slot 0 after every manual start of slot 1.
- ⚠️ **GPIO16 and GPIO17 are usable by a program on a classic ESP32 without PSRAM**: Tasmota paints them red on every classic ESP32 (PSRAM/flash pins of WROVER/PICO modules) and TinyC refused them ("Forbidden pin 17"). The WAVE ROVER's ESP32-WROOM-32UE has no PSRAM and drives its motor driver from IO17 (and the encoder B from IO16). `tc_pin_red()` frees the two pins when `FoundPSRAM()` is false (pin check and `gpio_init`). Other chips are unchanged.
- **WAVE ROVER on the real rover** (11.11.2026): runs on the original ESP32-WROOM-32UE (16 MB flash, no PSRAM) with `tinyc32-4M-plain`; the flash read/write works at 230400 baud (921600 and 460800 broke on the CP2102), I2C scan 0x0C / 0x3C / 0x42 / 0x6B, drive test on blocks. `docs/WAVE_ROVER.md` / `_DE.md` have the measured facts.
- **`common/wheel_enc.tc` + `rover.tc`: wheel encoders**: ticks, distance, speed and odometry per drive side from Tasmota's pulse counters (`Gpio34 352`, `Gpio27 353`; the counter driver is already in the build), a stall guard ("MOTOR STALL", off until `RoverEnc 1`) and the console commands `RoverEnc`, `RoverEncZero`, `RoverEncCal <mm>`, `RoverEncTpr`, `RoverEncSim`. Checked in the simulation on the rover board, not yet with real encoders.
- **`rover.tc` uses 2.8 KB less RAM** (measured: 16.1 KB -> 13.3 KB bytecode, free heap 47.3 -> 49.8 KB): the joystick page is the file `/rover.html` (upload `examples/rover.html` once, served with `webSendFile`; without it `/rover` is empty) and `ROVER_SIM` / `DSP_EXTRA` are `#if` switches. Measured: a second slot with a 4.8 KB program took 33 KB of free heap (48 -> 14 KB), so the rover stays in ONE slot.
- **`examples/cliff_test.tc`**: bench test of the four floor sensors behind the TCA9548A (no motors): live distances, min / max / good-bad counters, `CtLearn` proposes the window for `RoverCliff <min> <max>`. Not run on real sensors yet.
- **ESP8266 ESP-NOW wall button: proven on hardware** (`docs/espnow_button_esp8266/`): to the receiver's MAC an ESP8266 never sees the ESP32's ACK and the packets arrived only some of the time; as a broadcast every copy reports `status=0` and 11 of 11 presses arrived. Five copies 25 ms apart, `wifi_set_channel()` only works in promiscuous mode, the reset reason after a key press is 5 or 6. The READMEs list the findings; deep-sleep current measured at about 20 uA.

- **`espnow_switch_node.tc`**: an ESP-NOW node for a TOGGLE SWITCH (wall switch that stays in position): each flip wakes the node (`deepSleepGpio` with the opposite level), it sends the POSITION (closed = on, open = off) and sleeps again; a lost packet cannot leave lamp and switch out of step. Not yet run (needs a pin and a C3).
- **ESP-NOW wall button on a bare ESP8266** (`docs/espnow_button_esp8266/`): a simple Arduino sketch (button between RST and GND, `ESP.deepSleep(0)`, one packet per press, about 100-250 ms awake), README in EN and DE with wiring, supply and battery numbers; compiles with the PlatformIO ESP8266 core (not yet run on hardware). `gm24g_lamp.tc` ignores a second packet of the same button within 400 ms (bounce on a button that resets its chip).
- **`gm24g_lamp.tc` takes ESP-NOW packets from battery wall buttons** (11.11.2026): a packet `'B', button, action, counter` (action 0 = off, 1 = on, 2 = toggle; button 1 = all, 2..5 = zone 1..4) is handled like a key press of the remote control; repeated packets are ignored by the counter. Tested ESP32-C3 (.154) to the lamp controller (.156, ESP32-S3 mini): on / off / toggle / toggle, all four delivered in 2-17 ms, RSSI -66...-69 dBm, 360 radio frames sent. Row "ESP-NOW Taster" on the main page. Needs firmware with ESP-NOW (ABI 34).
- **ESP-NOW in TinyC** (ABI 34, `USE_TINYC_ESPNOW`, on by default on ESP32 TinyC builds except the ESP32-P4 (no `esp_now_*` there), `-DTINYC_NO_ESPNOW` leaves it out): `espnowBegin(channel)`, `espnowKey(key16)`, `espnowPeer(mac)`, `espnowSend(mac, data, len)`, `espnowAvailable()`, `espnowRecv(mac_out, data_out, max)`, `espnowRssi()`, `espnowEnd()` - connectionless 2.4 GHz packets of up to 250 bytes between ESPs by MAC address, without a router. A battery node (`WiFi 0`, `deepSleepGpio`) wakes on a key, sends one packet and sleeps again; the receiver (WiFi on, any channel) polls a ring that the WiFi-task callback fills. Idea and use case: gemu's battery wall buttons for the radio-controlled lamps (controller .156). Examples `espnow_receiver.tc`, `espnow_sender_test.tc` (round trip), `espnow_button_node.tc`. Not together with WizMote (xdrv_77) or TasMesh. Needs a firmware flash; new in the IDE compiler and the simulator (stubs). Header `include/xdrv_124_tinyc_espnow.h`. **Tested** (11.11.2026) between an ESP32-C3 and an ESP32-S3 on the home WiFi (channel 11): 74 of 74 packets delivered and answered, mean round trip 9 ms, RSSI -52...-62 dBm, with the receiver on Tasmota's default WiFi sleep; and a node with `WiFi 0` (no connection): `espnowBegin(11)` 19 ms, 20 of 20 packets delivered, 3 ms per send. Not yet tested: the deep-sleep wake on a key (`espnow_button_node.tc`) and encryption (`espnowKey`).
- **⚠️ Fixed: element read `pat[k]` of a string literal / `#define` string passed to a `char[]` parameter returned 0 on the device** (Andreas, 10.11.2026, found in his SMGW cost reader: `sucheText("unix_seconds")` found nothing on the device, the IDE simulator was right). `strlen` / `sprintf("%s")` already worked; only the element load through a const-pool reference was missing, in BOTH dispatch paths (`OP_LOAD_REF_ARR` in the switch and the direct-threaded loop; new helper `tc_const_ref_char`). Reads are served from the constant pool, the NUL is element `len`, beyond that 0; writes still fault. Test: `examples/const_ref_elem_test.tc` (8 of 8 on an ESP32-S3; on the old firmware 5 of 8 failed). **Needs a firmware flash**; until then pass a global `char[]` as Andreas did.
- **IDE simulator: `secsToTime` / `timeToSecs` use UTC like the firmware** (the simulator used the time zone of the PC, so absolute test values were off by 1-2 hours). Takes effect with the next IDE build.
- **`rover.tc` park mode** (`RoverPark 1|0`, `/rover_cmd?p=`, optional `PARK_AUTO_S`): motors refused, floor sensors / IMU / compass / display idle, loop sleeps, battery read every 5 s; a drive command wakes it and the floor sensors are tested again first. Tried in the simulation (ESP32-S3); the display switch-off was not seen on a display.
- **LD19 driver on a real lidar, ESP32-S3** (10.11.2026): the first run lost about 20 % of the packets and 7 % failed the CRC (one 512-byte read per 20 ms against 20 kB/s of data). `lid_poll()` now reads up to four blocks per call and the receive buffer is 4096 bytes: 5547 packets in 13 s, 0 CRC errors, 428 packets/s, all 360 bins; the page `lidar_scope.tc` shows the real scan. Pin 11 on the test board.
- **LD19 / STL-19P packet format checked on real data** (10.11.2026, STL-19P through a CP2102 adapter on a Mac): 1262 packets in 3 s, 0 CRC errors, 9.92 revolutions per second, all 360 one-degree bins filled. The lidar sends about 416 packets per second (5000 points/s, the LD19 data sheet says 4500), about 11 % more than the timing test in `wave_lidar_test.tc` assumed. The TinyC parser itself has not yet run with a real lidar on an ESP32.
- **`examples/rover.tc`: the whole WAVE ROVER in one TinyC slot** (motors + watchdog + battery guard + IMU/compass + four VL53L0X floor sensors behind a TCA9548A as staircase guard + joystick page + display with the Waveshare OLED lines), new include `common/vl53l0x_mux.tc`. Measured on a classic ESP32 (`tinyc32-4M-plain`): an empty TinyC slot costs about 9 KB of RAM, so one slot for everything instead of several. Safety logic and watchdog tested with `ROVER_SIM 1`; not tested on the rover and not with real sensors.
- **SMGW reader: optional electricity cost calculation** (Andreas, 10.11.2026): new `slot2-smgwkosten` v004 (day-ahead exchange prices DE-LU from energy-charts.info, source Bundesnetzagentur | SMARD.de, CC BY 4.0; one month per request, files `/smgw_boerse_YYYY-MM.txt`, no request while slot 0 polls the gateway) and the page `smgw_kosten.html` v020 (per quarter hour from the meter readings of slot 1: day, month, billing year, tariff comparison, section 14a module 1/3, feed-in tariff, "Print as PDF"); `smgw.html` v057 shows a page switch only when slot 2 answers; guide v011 with chapter 11. Voluntary: without slot 2 and the page nothing changes. Slot 0 v020 / slot 1 v009 unchanged.
- **SMGW reader slot0 v020, guide v009** (Andreas, 10.11.2026): `anmeldungOk` is also cleared when host, port or path of the gateway change (`SMGWHost` / `SMGWPort` / `SMGWPfad`), when the client certificate or key file changes (new `certPruefen()`: md5 of the certificate, size of the key) and when `gwId` changes, so a retry never follows a login that is not the same login any more (remark by gemu).
- **SMGW reader slot0 v017-v019, guide v008** (Andreas, 09.11.2026): v017 repeats the login only after a login has already worked with the current credentials (`anmeldungOk`; a wrong password never costs a second try, remark by gemu), v018/v019 shorten log lines that were cut at 127 characters (start line split in two, `atoi` fed 10 characters instead of the rest of the file). Guide v008 with table of contents and chapters on putting the page and the scripts on the device.
- **SMGW reader v016 / v009, guide v007** (Andreas, 09.11.2026): `slot0-smgw` v016 repeats a login once with a new connection when the gateway silently dropped a kept-alive connection (`anmeldenSicher()`; proven by the v015 diagnostic line), `slot1-smgwweb` v009 answers an empty HAN access completely (first setup on a new device was refused with "needs slot 1 v006"). Tested on a second board, Waveshare ESP32-S3-ETH (now the recommended one; the P4 stays a tested alternative). Guide v007 with the S3 chapter and a picture without a private address.
- **Lidar scope** (`examples/lidar_scope.tc`): standalone demo, a 360 degree distance display for an LD19 lidar as a web page of the ESP32 (`/lidar`, data as JSON on `/lidar_data`): dots or filled outline, auto range, rotate/mirror, freeze, hover readout. `#define LIDAR_SIM 1` runs a synthetic room without a sensor (tried in the browser against an ESP32-S3; not yet with a real lidar).

- **`TinyCTlsCert` without `USE_MQTT_CLIENT_CERT` says so** (Andreas, 09.11.2026, patch 0013, remark by gemu): in a build without the switch tls_mini never shows the certificate; the command used to load the files anyway and answer `"loaded":1`. Now it loads nothing and answers `{"loaded":0,"error":"needs USE_MQTT_CLIENT_CERT"}`. Builds with the switch (EEBUS) behave as before.
- **TLS client certificate for `tlsConnect()`: console command `TinyCTlsCert`** (Andreas, 08.11.2026, patch 0012): loads a certificate (DER as hex) and an EC key (P-256 / P-384) from two text files (`*.secret` allowed) that `tlsConnect()` shows when the server asks for one, for smart meter gateways that authenticate by certificate instead of a password. tls_mini: `br_ssl_client_set_single_ec()` is only called when a certificate was really set (before, a client without certificate sent an empty chain to a server that asked for one) and uses `br_ec_all_m15` so P-384 keys can sign (P-256 as before). **Only works with `USE_MQTT_CLIENT_CERT`** (+12 KB code; EEBUS builds have it). Built for `tinyc32s3`, `-eth-guard`, `-eth-steuve`; tested by Andreas only on the SMGW reader (Box/HEMS/SteuVE use the same code path, to be checked in his test net before the next build of them). Costs about 2.1 KB static RAM (the certificate buffer) in every ESP32 build.
- **SMGW reader** (Andreas, 08.11.2026): complete project under `docs/smgw/` - two TinyC slot programs (`slot0-smgw` v014 fetches the 15-minute meter readings of a smart meter gateway over its HAN interface: HTTPS + digest login, readings as text on the SD card, FTP backup; `slot1-smgwweb` v008 the web part), the page `smgw.html` v051 (day / month / year, CSV, Excel query, credentials tile) and the guide as PDF with HTML sources. Own use, own risk, tested only with a PPC gateway; see the notice at the top of the guide. Needs patches 0010 / 0011 (and 0012 for certificate login).
- **EEBUS Steuerbox page and guide** (Andreas, 08.11.2026): `steuerbox.html` (footer, "(Zählerstand der Anlage)" for the meter readings of the plant, not the utility meter) and the guide with new picture 7; six unused guide pictures removed.
- **`matter_home_bridge.tc`: ceiling lamp (Deckenlampe) as a Matter on/off light**: the new endpoint is added LAST (ids of the older accessories do not move, so Home keeps them and no re-pairing is needed); a command from Home goes over HTTP to the TinyC device `.156` (`gm24g_lamp.tc`, `LAMPTX 5` = all zones on, `LAMPTX 9` = all off, three tries, the answer must start with "sende"). The lamp has no feedback channel: Matter shows what Home commanded last, a press on the real remote is not seen. Running on `.122` since 08.11.2026 (8525 B; the previous 7841 B build was byte-identical to the repository source and is saved).
- ⚠️ **`tlsConnect()` offers ECDSA** (Andreas, 07.11.2026, patch 0011): `tc_tls->setRSAOnly(false)` after `setInsecure()` in `SYS_TLS_CONNECT`. tls_mini offers only ECDHE-RSA by default, so a server with an ECDSA certificate (a smart meter gateway) aborted the handshake at once (`HttpClientLight` always did it right). RSA servers behave as before. Tested by Andreas against a real PPC gateway (whole sessions with 166 KB pages, 281 days fetched).
- ⚠️ **Compiler: a `#define` string as an argument of a user function arrived EMPTY** (found by Andreas, fixed 08.11.2026): `scopy(t, START_TAG)` with `#define START_TAG "2026-01-30"`. The three user-call paths in `codegen.js` only recognised a string-literal node; a `#define` is an identifier. New check `isStringLiteralArg()`. `examples/define_string_arg_test.tc` (5 cases, simulator and ESP32-S3; fails 3 of 5 without the fix). `loudness_gauge.tc` changed (it passes `INTRO_WAV` to `play_wav()`). **The compiler lives in the IDE: it takes effect with the next `tinyc_ide.html.gz` (rebuilt at release).**
- **EEBUS: Steuerbox v233 / SteuVE v030 + tls_mini** (Andreas, 07.11.2026, taken over whole): tls_mini gets `setSendWaitMs()` / `sendStuck()` / `setLoopTimeout()` (a vanished peer no longer freezes the box for up to 30 s), limits per direction (§14a / §9), non-blocking send, faster reconnect (ping first), SKI everywhere case-insensitive, no more keep-alive ping task (it crashed the test box six times with v231/v232), strict number parsing, new pages `steuerbox.html` / `steuve.html` (served as `.html.gz` first when it is on the SD card) and new guides in `docs/eebus_anleitungen/`. Our own patch 0009 (SKI) is contained in it. Built here for `tinyc32s3`, `-eth-guard`, `-eth-steuve`; not run on a device here.
- **Lidar driver `common/ld19.tc`** (LDROBOT LD19 / STL-19P / D500, pure TinyC): packet sync, CRC8, one-degree bins, `lid_min(a0, a1)` sector minimum, revolution count. Demo `wave_lidar.tc`, self test with synthetic packets `wave_lidar_test.tc` (35 checks, nine mutations caught). **Measured timing** on an ESP32-S3: parsing 1.07 s of lidar data takes 238 ms (22 %, 19 % without CRC); the 2048-byte receive ring holds 116 ms, so it is not hard real time but a real load: use `TaskLoop()`. Not tested with a real lidar; on the WAVE ROVER board the lidar socket is a USB bridge, not wired to the ESP32. Details in `docs/WAVE_ROVER.md`.
- **Sensor drivers for the WAVE ROVER board** (pure TinyC, `examples/common/`): `ina219.tc` (battery voltage/current/power, with calibration), `qmi8658.tc` (accelerometer, gyroscope, temperature, gyro bias and integrated yaw), `ak09918.tc` (compass, hard-iron calibration, heading without any library call: TinyC has no `atan`, the IDE simulator not even `acos`). Demo `wave_rover_sensors.tc`; `wave_sensors_test.tc` checks the decoding without hardware (47 checks; passes in the simulator and on an ESP32-S3; twelve deliberate mutations of the drivers are caught). The I2C access itself is **not tested** (no rover yet). Details in `docs/WAVE_ROVER.md`.
- **WAVE ROVER (Waveshare) driven by TinyC**: `examples/wave_rover.tc` + `docs/WAVE_ROVER.md` (DE: `_DE.md`). Touch-joystick page `/rover` with a 300 ms dead-man watchdog (the Waveshare firmware waits 3 s), speed limit, battery guard (INA219 at 0x42) and the pin map of the ESP32 driver board (TB6612 on GPIO 25/26/21/17/22/23, I2C on 32/33) taken from the Waveshare source; how to save the original flash and flash `tinyc32-4M-plain`. Mixing and PWM mapping checked in the IDE simulator, **not yet run on the rover** (the rover had not arrived).
- **`common/cfg.tc`: one parser for `key=value` settings files** (idea and requirements by mi-hol, discussion #139; pure TinyC, no firmware change): `cfgGet` / `cfgGetT(path, key, type, val, vmax)` with `// comments`, quoted values (`""` = one quote), optional `KEY[TYPE]=` label, keys without ASCII case, any file size, lines up to 255 characters, UTF-8 check, error codes plus line number (`cfgErrLine()`). The program names the type (the file cannot switch the check off); first types `IP4` and `FTP-DIR` (RFC 2640). The whole file is checked on every call. Self test `examples/cfg_test.tc` (46 cases): 46/46 on an ESP32-S3 (.190) and in the IDE simulator; a deliberately wrong expectation and several mutations of the library are caught. ⚠️ The compiler turns `\xC3` in a string literal into the code point U+00C3 (two bytes), so a literal cannot make broken UTF-8; the test builds those bytes as numbers (the simulator keeps the raw byte and does not show the difference). The reference now also describes the `.secret` convention.
- **SML family from ottelo (02.11.2026): new `mqtt_push` and `sml_pin_unlock` programs, CT002 phase search and meter-reading counter limit, FTP backup also saves `tinyc.cfg` (`NAME=`, `ALL=1`) and has clearer names.** Taken over unchanged (13 shared files, the SML programs, `ftp_backup.tc`); all examples compile, the `.tcb` of the six SML programs are 15 bytes smaller than his (his compiler is older than our latest compiler commits).
- **Plugin build works again on the classic ESP32** (`build_plugin.py --cpu esp32`, e.g. `MATTERF_32.bin`): it failed since the merge of core 3.3.12 for two independent reasons. (1) The prebuilt classic-ESP32 libs have mbedtls SHA-512 off, but the Arduino `Update` library calls `mbedtls_sha512_*` ("undefined reference", every classic-ESP32 plugin, not only Matter): `plugin_host_stubs.cpp` now supplies weak do-nothing definitions, compiled only with `-Dplugin_host_build` (the host firmware of that env is never run). (2) The platform reinstalls the Arduino framework when another env has a custom sdkconfig (e.g. right after a `tinyc32s3` build) and wipes the linker patch `patch_linker_file.py` made just before (about 1200 "dangerous relocation" errors, in the worst case a silently wrong module): `build_plugin.py` now builds again when it sees `*** Reinstall Arduino framework ***`. Side effect to know: that reinstall also deletes `sdkconfig.tinyc32s3`, so the next `tinyc32s3` build recompiles the Arduino libs (about 7 min). Verified: `MATTERF_32.bin` 62,616 B, `blib_audit` clean (0 certain problems).
- **Matter event timestamp no longer jumps back after 49.7 days**: the `SystemTimestamp` of a Matter EventReport (Generic Switch button events) was the 32-bit `millis()`, which wraps; it is now a 64-bit uptime (`uptime_ms64()` in `matter_c.c` and the plugin copy `matter_c_c.h`, wrap counter in `g`, kept current by `matter_loop`). Checked against Tasmota PR #25234 (EpochTimestamp in seconds, attestation timestamp in Unix epoch): `matter_c` has neither error — it sends `SystemTimestamp` (system-ms) and attestation `timestamp` 0 (= no real-time clock). Host-tested the wrap logic; the firmware and the plugin were not rebuilt yet (run `blib_audit.py` after the next plugin build).
- **TLS buffers overridable** (Andreas, 06.11.2026, patch 0010): `TC_TLS_RX_BUF` (8192), `TC_TLS_TX_BUF` (1024) and `TC_TLS_IDLE_MS` (3000) of the raw TLS client (`tlsConnect`/`tlsRead`) are now `#ifndef`, so a device section of `user_config_override.h` can set them. A server that sends full 16 KB TLS records and ignores `max_fragment_length` (a smart meter gateway) needs `#define TC_TLS_RX_BUF 16709` (= `BR_SSL_BUFSIZE_INPUT`); costs about 8 KB more, only while a TLS connection is open. Defaults unchanged. Not built or tested on a device yet.
- **Two USB drives at once** (stick and card reader behind the hub): `UsbHostMount 1` mounts every attached mass storage device, the first free mount point is `/usb`, then `/usb2` (TinyC prefix `/usb2/`, file manager `/ufsd?dir=4`, `UfsMkdir`/`UfsRename` accept it). The answer of `UsbHostMount` lists both with `Dev`. Needs `CONFIG_FATFS_VOLUME_COUNT=4` and `CONFIG_VFS_MAX_COUNT=12` (libs rebuild) and, on the S3, no audio stick next to both drives (8 host channels). Tested on .190.
- **`/tc_api` asks for the web password**: when a web password is set, `/tc_api` (run/stop/status, readfile/writefile/deletefile) now requires it like `/tc_ui` and the file manager; the CORS preflight (OPTIONS) stays open. Without a password nothing changes.
- **Audio plugin records from the USB stick's microphone**: `UsbHostMicRoute 1` makes `I2Srec` and the mp3 stream (port 81) of the I2SAUDIO plugin read the stick
  instead of the I2S microphone (`tmod_i2s` receive side, `xdrv_123_plugins.ino`; the plugin binary is unchanged). Needs a valid `DIN` pin in
  `I2SAUDIO.cfg`; with a mounted stick the 8 host channels may be used up, then the plugin keeps the I2S microphone. See `docs/USB_HOST.md`.
- ⚠️ **Programs over 64 KB load** (Andreas, 03.11.2026, patch 0008): `tc_vm_load` took the size as 16 bit, so a `.tcb` above 65535 B
  (allowed: 128 KB) wrapped around and was refused as "Invalid binary". The code section is now addressed from its own start, the
  persist names from the file start (`vm->bin`). Two limits remain and are reported: the **code section** must stay under 65535 B
  (log line `code section … is over 65535 B`, IDE warning) and **header + constants + tables** must stay under 65535 B too (the
  IDE refuses to build such a file; the 16-bit size fields would wrap). Tested on an S3: 75,917 B program (code 53,890 B), persist
  names found, value kept over a restart.

## 1.6.77 — 2026-11-03

- **`webOn()` works in every slot**: the endpoint is answered by the slot that registered it, and the numbers of `webOn(n, url)`
  are per program (two slots may both use 1; seven endpoints in total, an eighth is dropped with a log line). Until now every
  endpoint called slot 0. Needed so SML scripts that must sit in slot 0 do not clash with web programs.
- **File manager** (`examples/filemanager.tc`): button "File Manager" on the main page, runs in any slot; new buttons **Rename**,
  **Edit** (text files up to 100 kB), **.pvs → CSV**. Console `UfsRename` now understands the prefixes `/ffs/`, `/sdfs/`, `/usb/`.
- `tcpConnect` on a client place that is still connected logs a warning (the places are shared by ALL slots, `tcpSelect` only
  chooses per program); `TinyCStack` shows the stack left in the two FreeRTOS idle tasks.

- **USB host for the ESP32-S3/S2** (`xdrv_99_usb_host.ino`, [docs/USB_HOST.md](docs/USB_HOST.md)): a USB flash drive becomes the
  FAT file system `/usb` (read, write, remount, reboot; tested on .186 and .190 with 3 MB files, checksums equal), a USB audio
  stick plays WAV, an FTDI adapter is the serial port. Several devices behind one hub (needs `CONFIG_USB_HOST_HUBS_SUPPORTED`).
  Switches `USE_USB_HOST`, `_MSC`, `_MSC_AUTOMOUNT`, `_AUDIO`, `_SERIAL`, `_AUTOSTART`; other chips are excluded at build time
  (P4 planned). ⚠️ With `USE_TINYC_USBSERIAL` the driver needs `USE_USB_HOST_SERIAL` (the TinyC `usb*` calls now run on this
  host; the old stand-alone FTDI code stays for builds without it). The automount waits 2.5 s and the mount tries three times:
  a drive attached while a hub still enumerates its other devices otherwise stayed dead.
- **USB audio stick: recording from its microphone input**: `i2sMicBegin(-1,-1,-1,-2,rate)` / `i2sMicRead` / `i2sMicLevel` / `i2sMicStop` (data pin -2 selects the stick), console `UsbHostMic`. Tested with the stick's line input fed from a Mac (silence level ~150, 1 kHz tone ~4600). ⚠️ The stick needs an explicit SET_INTERFACE 0 → streaming before it sends data; see `docs/USB_HOST.md`.
- **The S3 test image `tinyc32s3` now includes the USB host** (`USE_USB_HOST*`, hub support via `CONFIG_USB_HOST_HUBS_SUPPORTED`): +44 kB flash (2.87 → 2.92 MB of the 3.9 MB app partition). The host only starts with `UsbHost 1`, nothing changes for users who do not plug anything in. ⚠️ The first build of an S3 env after another sdkconfig rebuilds the shared Arduino libs (about 8 minutes).
- **USB audio stick as the output of `i2sBegin`/`i2sWrite`/`i2sStop`**: data pin **-2** selects the stick (`wav_player.tc` with
  `#define CODEC_USB`). The driver resamples to the stick's rate, `i2sWrite` blocks like the I2S DMA and `i2sStop` plays out the
  buffer. ⚠️ The OTG hardware has 8 host channels: with hub, FTDI, card reader, a mounted stick and the audio stick (nine) the
  audio claim fails with 0x106 — see `docs/USB_HOST.md`.
- **The audio plugin (`I2SAUDIO`) can play on the USB audio stick**: `UsbHostRoute 1` redirects its I2S output (MP3, web radio,
  TTS …) in `tmod_i2s` (`xdrv_123_plugins.ino`) while it plays, stereo and any rate; `UsbHostLevel` sets the volume. No plugin
  rebuild needed. See `docs/USB_HOST.md`.
- **TinyC path prefix `/usb/`** (`fileOpen("/usb/x.csv", 1)`), tested by a script writing, reading and deleting on the stick.
- **`UfsMkdir <prefix><path>`** creates a folder and its missing parents (prefixes `/ffs/`, `/sdfs/`, `/usb/`); a TinyC script
  with a computed name can use it through `tasmCmd` (`fileMkdir` takes only literals).
- **`examples/filemanager.tc` + `filemanager.html`**: two-pane file manager (Flash / SD / USB) with drag & drop copy and move
  between the file systems, upload from the computer, folders, delete (runs in any slot, see the first entries of this release).
- Port 83 upload: the free-space check follows the USB stick (it asked the SD card before).
- ⚠️ **Key and settings files stay inside** (Andreas, 31.10.–02.11.2026): port 82 download, port 83 upload and `/tc_api`
  readfile/writefile/deletefile refuse `eebus_key.der`, `tlskey`, `.settings*`, `.drvset*`, `.snsset*` and any name ending in
  **`.secret`** (a convention for credentials a project keeps in its own files); writing is also refused for `eebus_cert.der`,
  `eebus_peer.txt`, `eebus_cs_trust.txt`, `eebus_cs_typ.txt` and `eebus_cs.txt` (the SteuVE failsafe limit). Scripts are not
  affected. The block protects against accident and foreign web pages, not against a targeted attacker on the network.
  `/tc_api` on port 80 still answers without the web password (open question, agreed with Andreas to treat later).
- **TinyC upload keeps the old file** when it is aborted (received into `<path>.tmp`, swapped in at the end); if the rename fails
  the new file stays as `.tmp`. `/tc_upload` refuses protected names.
- **EEBUS: `/eebus_identity`** (xdrv_126/128) backs up and restores certificate and key behind the web password; a restore is
  refused (400) when the key does not load or is not the key of the certificate. SteuVE: `Bekannt` in `EEBusCs`,
  `EEBusCsPower unbekannt`.

## 1.6.76 — 2026-10-30

- **eBUS (SML): the slave's reply is checked before a telegram is decoded** (Andreas, 30.10.2026). Only
  the master part had a CRC check, but the measured value sits in the slave's reply, so a disturbed or
  missing reply was decoded as if it were valid (single-telegram outliers: 0, 96 °C air intake,
  9732 l/h). Now a reply with a wrong CRC, a NAK, a cut-off reply or no reply is dropped; broadcasts and
  master-master telegrams are exempt. A telegram without any reply (device scans) is logged at debug
  level only (`ebus slave crc error …`), the other drops at info level. Compiled and tested on the host
  with artificial telegrams; not run on an eBUS device yet.
- ℹ️ The `eebus-eth` release images (Ethernet/EEBUS) keep the older settings ID **5002**; this release uses
  4617. Flashing one over the other resets the settings.
- **`sensorGetNaN(path)` and `isNan(x)`** (ABI 33). `sensorGet` answers 0 for a missing value, and a
  slot that is busy at that moment leaves its `JsonCall` block out of the sensor JSON, so a script
  reading another slot's counter saw 0 (Andreas, HEMS, night 29./30.10.: battery counters read as 0,
  daily balance wrong). `sensorGetNaN` is the same lookup but answers NaN when the path is absent;
  `isNan(x)` tests it. `sensorGet` is unchanged. Needs a new IDE (`TinyCIde`) and ABI-33 firmware.
- ⚠️ A big upload (`/ufsu`, port 82, IDE download) stops the VM slots only when it writes to the
  internal flash; a write to the SD card leaves them running. The stop now logs the number of
  slots and the largest block (`TC: flash big-write …`).
- ⚠️ **`tcpSelect()` is now per VM, not one pointer for all slots** (Andreas, 29.10.2026). The selected outgoing TCP client used to live once in the driver state, so two slots that both talk TCP in their own tasks overwrote each other's selection: slot A's `tcpSelect(0)`, a wait for the reply, slot B's `tcpSelect(1)` in between, and A read from (or wrote to) B's connection. Now each VM (and each `spawnTask` worker) keeps its own selection. Behaviour change: a slot that never calls `tcpSelect` always uses client 0 (before it inherited whatever another slot had selected last). Test on an ESP32-S3: two slots, each writing 600 lines to its own client of a Mac server over 50 s: before 2 and 580 lines arrived (slot 0 nearly silent), after 598 and 597, no line on the wrong connection.
- **`TinyCLogName 1`: lines written with `addLog()` / `addLogLvl()` start with the program's `// @name:`** (mi-hol, #137). `TCC: [SML Chart Shelly] start …` instead of every script inventing its own identification string, so a log line can be linked to the running script (the same name the slot row and the repository list show). Off by default (a script that adds its own prefix would show both); saved in `/tinyc.cfg` as `_logname,1`, takes effect at once; build default `-DTINYC_LOG_NAME=1`. A program without `@name` stays unchanged. The prefix is read from the `.tcb` header in memory, so it costs nothing at load time.
- ⚠️ **Settings ID (`CFG_HOLDER`) is now 4617, the same as official Tasmota and ottelo's images** (mi-hol, #129). Our release builds carried 5002, ottelo's images 4617, so every switch between the two (and from official Tasmota) threw the saved settings away: default settings, Wi-Fi included, and a device that could not be reached any more. From this build on the settings are kept when you switch between them. **One last reset:** a device that runs a TinyC build up to 1.6.75 has the ID 5002 and starts with default settings when it gets this build for the first time (Wi-Fi included, open access point `sonoff-NNNN`, `http://192.168.4.1`), so make a backup first (`Backup Configuration`). The release text says so. The ID lives in the (untracked) `user_config_override.h` of the build tree, public builds from `my_user_config.h` always had 4617.

## 1.6.75 — 2026-10-27

- ⚠️ **Upstream merge: Tasmota 16.0.0.1 (arendst/development of 25.10.2026), Arduino core 3.3.12 / IDF 5.5.5, platform `espressif32 2026.09.50` (ESP8266: `2026.09.00`).** The fork now shares real Git history with upstream (merge base: the upstream state of 05.07.2026), so the next update is a plain `git merge arendst/development`. **Building needs PlatformIO Core ≥ 6.2.0** (6.1.19 reports "IncompatiblePlatform" with the new platform). 25 conflicts: the documents (`README.md`, `FIRMWARE.md`, `CHANGELOG.md`, `RELEASENOTES.md`, `TEMPLATES.md`, the PR template) keep our version, files we had deleted (`.clangd`, `.doc_for_ai/`, `.github/workflows/`) stay deleted, `sdkconfig.defaults` and `CMakeLists.txt` stay tracked (the Ethernet builds write them), the rest by hand: `tls_mini` (the EEBUS key block stays), `HttpClientLight.h` (`uint32_t` timeout from upstream + our TLS receive buffer), UDisplay (DSI `pushColors`: our rotation/byte-swap path with upstream's retry loop for the DMA2D semaphore), `xdrv_54_lvgl` (`start_lvgl()` returns `bool` like upstream), BLE (`xdrv_79`, `xsns_52`, `xsns_62`: upstream's target list plus `ESP32P4`; our GATT dump now asks `BLELogLevel[LOG_LEVEL_INFO]`, switch it on with `BLEDebug2 <loglevel>`, because upstream removed `BLEDebugMode`), `tasmota_lv_conf.h` (upstream's file with our three values: `LV_USE_SNAPSHOT 1`, `LV_DRAW_SW_SUPPORT_RGB565A8 1`, `LV_USE_FREETYPE 0`), `my_user_config.h`, `.gitignore`. ⚠️ `HandleUploadUFSLoop` (`/ufsu`) keeps our version WITHOUT upstream's new `WebAuthenticate()` check (this fork had dropped the privileged-access test there on purpose). Checked: every line this fork added since the merge base is still in the result (only the lines changed on purpose differ). Built: `tinyc32s3`, `tinyc32-4M`, `tasmota32p4-display`, `tinyc32s3-eth-guard`, `tinyc32s3-eth-steuve`, `dfrobot-ai-cam`; run on hardware: `tinyc32s3` on an ESP32-S3 (settings, WLAN, time kept, TinyC benchmark runs) and `dfrobot-ai-cam` on the DFR1154 (picture, script autostart, SD card, PicoTTS plugin speaks, restart). Not run on hardware: BLE, LVGL, the P4 display, a real Steuerbox. The EEBUS entries dated after 21.10. under 1.6.74 (Steuerbox v188 … v216, SteuVE v017 … v025, `tls_mini` per connection) are part of this release too.

## 1.6.74 — 2026-10-21

- **The repository drop-down now offers both sources by default** (mi-hol, #131). The default `TINYC_REPO_LIST` has our repository and ottelo's SmartMeter/PV/Emulator programs (the same two entries his images carry). Up to 1.6.73 it had one entry, and with one entry the `/tc` page shows no source drop-down: a device that was updated from ottelo's image lost the drop-down and his programs. Our repository stays preselected. Without flashing: a file `/tinyc_repos.cfg` with the two lines replaces the list (see the reference).
- ⚠️ **A program name of 27 or more characters could destroy the program (ESP32; Andreas, 15.10.2026).** The slot, `/tinyc.cfg`, the upload and the persist file each held the name in 32 bytes. The upload cut it to 31 characters and lost the `.tcb`, the persist file got no `.pvs` and ended up with the SAME path as the program, and the first `saveVars()` / slot stop wrote the persist data over the program (118 bytes became 14, then `Load failed: Invalid binary` after the next start); two long names with the same start also landed in one file. Now the four buffers are 64 bytes on the ESP32 (`TC_FILENAME_MAX`; ESP8266 stays at 32), an upload (or `TinyCRun`) with a name that still does not fit is **refused** with a clear message (HTTP 400, the slot keeps its program), and the persist name is always `<stem>.pvs` and can never be the program's own path. Reproduced on an ESP32-S3 (a program with a `persist` variable and names of 4, 26, 27 and 35 characters). Programs with a name of up to 26 characters were never affected.
- **Repository list, IDE list and slot rows show only the program NAME, no `(file)` any more** (agreed with ottelo, 17.10.2026; it undoes the "Name (file)" label of #128). The name says what the program is; the file name is the tooltip of a slot row. Without a name the file name is shown as before. The `/tc` page and the IDE list "Repo Examples" use the same label. If the repository's `index.json` has a `"version"` for the entry, the DATE follows the name in the repository list and in the IDE list, short and without the time (`SML Chart · 14.10.26`; ottelo's wish — the closed select is cut off on a phone); the full version is in the slot row.
- **Program version and an update button** (idea and format agreed with ottelo, 17.10.2026). A program can carry `// @version: YYYYMMDD_HHMM` (e.g. `20261017_1430`, set by hand when the program changes; date AND time, so two changes on one day differ). The compiler writes it as `.tcb` header TLV 3 (older firmware skips it), and `compile_examples.mjs` / ottelo's `build.html` write `"version"` into `index.json`. A slot row shows it behind the name as `17.10.26 14:30`, and when the repository's `index.json` lists the same file with a NEWER version the row gets a `🔄 17.10.26 14:30` button that asks and then runs "Download & Load" into the same slot (settings stay: the `.pvs` is name-keyed). "Newer" is a plain string compare, so a test build that is newer than the repository is never offered a downgrade; if one of the two versions is not in the `YYYYMMDD_HHMM` form (or the slot has none) it is "different" instead. No version in the repository, no button. Slot rows also show the size in whole kB now.
- **"Delete all" removes ALL `.tcb` files, not at most 16 per file system** (Andreas, 17.10.2026). It collected 16 names per pass and stopped; with more programs the rest stayed without a word. It now repeats until a pass finds nothing (measured on an ESP32-S3: 20 files before, 0 after).
- **The index file of a log (`.ind`) is found for paths with a dot in a folder name, and cannot overflow** (Andreas, 17.10.2026). `/sd/v1.2/log` became `/sd/v1.ind`, and a path without any dot got `.ind` appended with `strcat`, which overflowed the 128-byte buffer from 124 characters on. One helper (`tc_ind_path`) looks for the extension only behind the last `/` and appends with `strlcat`; both places (download, time filter) use it.
- **EEBUS (`USE_EEBUS_GUARD` / `USE_EEBUS_STEUVE`): `USE_MQTT_CLIENT_CERT` and a 24 KB stack are set automatically** (Andreas, 19.10.2026; confirmed by a forum user). Without `USE_MQTT_CLIENT_CERT` the TLS library never sends the device's own certificate and the HEMS aborts the handshake (`tls connect err=296`); with the 12 KB stack of the TinyC builds the device crashes while signing with ECDSA. `my_user_config.h` now sets both when one of the two drivers is defined. ⚠️ The EEBUS Ethernet images of the interim release `eebus-eth` built on 18.10. lack both: use the rebuilt ones.
- **SML over Modbus TCP: a late answer no longer lands in the wrong register** (Andreas, 18.10.2026). The transaction number was sent but never compared, so a meter that answered after the next request had been sent had its answer stored under the next register (a voltage as an energy counter). The answer is now decoded only when its transaction number matches the request; stale data is dropped before each request, and the MBAP length is no longer cut to 8 bits. Measured on four Shelly Pro 3EM over WLAN: 20 wrong values in 31 minutes before, 0 in 38 minutes after. Not tested: FC16 writes (`USE_BAT_CTRL`).
- **IDE update (`TinyCIde` / the Update IDE button) falls back to the flash file system when writing to the SD card is cut short, and says what really happened** (Andreas, 19.10.2026). On a fresh ESP32-S3-ETH with an almost empty SD card the update failed with "the partition is probably full" (the same text for every write error) and "The old IDE was kept" (added to every failure, even when there was no old IDE). Now: when the write to the user file system (the SD card) is cut short, the IDE is written to the flash file system instead (the `/ide` page looks there as well); "full" is only said when the free space really is too small, otherwise the message names the bytes on disk and the kB free; "The old IDE was kept" appears only when one is left (`"kept"` in the answer). ⚠️ The fallback itself is untested — it needs an SD card whose write is cut short; message and `kept` were checked on an ESP32-S3.
- **SML on the ESP8266: the serial config of a meter line (`m2`, `mN2`, `mE1` …) now reaches the software serial** (Tasmota #7004, @RaphaelSquair, 20.10.2026). The software-serial start was `meter_ss->begin(baud)`, so the `smode` the driver computed was dropped and software serial always ran 8N1; only the hardware UART got it. Now `begin(baud, smode)` is used: 8N2 for Modbus works on software serial. TasmotaSerial has no real parity: 8E1/8O1 are emulated with an extra stop bit, so a meter on software serial that used to "work" as 8N1 with such a setting may behave differently. Compiled for the ESP8266 (SML forced on, `SML_Decode` in the image); not run on a device.
- **`tasmDefer()` says so when it drops a command** (Andreas, 20.10.2026). There is only ONE waiting place for all slots, and every further call before the next 50 ms tick was dropped without a sign. It now writes an INFO line `TCC: deferred command dropped (one is still waiting): <cmd>`; reference and `CLAUDE.md` (anti-patterns 26 and 27) say so, and that a nested `tasmCmd()` inside `Command()` overwrites the command's own answer. The example `steuve` is v006 (`tasmDefer` + at most one message per second).
- **A new version of a script keeps its saved values (`.pvs`) when it comes under a new file name** (Andreas, 20.10.2026). The IDE names a locally loaded file `slot<N>-<name>`, so every new version (`slot0-steuve_v005.tcb` → `…_v006.tcb`) got a NEW, empty `.pvs` and all settings seemed lost. When a slot loads a file, the new one has no `.pvs` yet, the previous file of that slot has one, and BOTH programs carry the same `// @name:`, the old `.pvs` is copied as the starting point (the old one stays; log line `TCC: persist values taken over from …`). That is safe because a `.pvs` stores its values by variable name (PV3): new variables keep their default, dropped ones are ignored. A different `@name` never inherits. Tested on an ESP32-S3: v1 run twice (counter 2), v2 with the same `@name` starts at 3, a program with another `@name` starts at 1.
- **SML + Domoticz (`USE_DOMOTICZ`): the values are picked by UNIT, not by position** (ottelo, 20.10.2026). The hook at the end of `SML_Show()` took value lines 1..4 as energy, power, voltage and current, which fits almost no descriptor (usual order: 1 = power, 2 = import, 3 = export, then L1..L3): Domoticz got the power as energy, the import as power, the export as voltage. Now the first `W`/`kW` line is the power (kW × 1000), the first `kWh`/`MWh`/`Wh` line the import and the second the export (both in Wh like Tasmota's energy driver), the first `V` / `A` line voltage / current; only values already received from the meter. Sent once per teleperiod: `DZ_POWER_ENERGY` (power;import) and `DZ_P1_SMART_METER` (import;0;export;0;power), voltage and current when found, each only when its `DzSensorIdx` is set. ⚠️ It changes what Domoticz receives for anyone who relied on the old position-based mapping. Without `USE_DOMOTICZ` nothing changes. Tested by ottelo on an ESP32-C3 (MT175: `26714427.2;0;659262.9;0;180;0`, matches the main page); here compiled with Domoticz on an ESP32-S3.
- ⚠️ **An OTA update no longer wipes the heap arrays of persist variables** (ottelo, 20.10.2026: after a firmware update the charts of the SML programs were empty). OTA start stops every slot (`TinyCStopVM` saves the persist file and frees the heap), and then `FUNC_SAVE_BEFORE_RESTART` saved the loaded slots a second time: every persist array above 16 elements (chart day and week bars, curves) went out as zeros over the good file, while scalars and small arrays survived. That loop now skips slots that are already torn down, and `tc_persist_save()` refuses to write while a heap entry has no heap (log line `persist … not saved - heap array gone`). Checked on an ESP32-S3 with a test program (`persist int cnt; persist int big[40]`): three OTA runs in a row over the fixed firmware kept the array. ⚠️ The fix works in the firmware that is being REPLACED: the OTA that installs this version still runs the old code and can wipe the arrays once.
- **EEBUS Steuerbox v187 / SteuVE v016: direct Steuerbox ↔ SteuVE connection, IPv6, robust sending** (Andreas, 20.10.2026). A direct connection between the two broke after ~20 s and took the HEMS connection down with it: both sides sent their 3.6 KB discovery at the same moment and neither read, so the Steuerbox cut its frame (log: `WS-SENDEN UNVOLLSTAENDIG … bei Byte 3456 von 3622`) and the SteuVE lost the frame boundaries. Steuerbox: header + masked payload go out in ONE buffer / ONE `write()` instead of 64-byte records, a frame that goes out only partly marks the connection broken and tears it down cleanly (`EebusSendBroken`, keep-alive reconnects). SteuVE: reads while it waits to write (non-blocking `send`, own receive buffer, abort after 5 s WITHOUT progress). IPv6: `peer_ip` 46 characters (a heat pump called in over IPv6 and the address was cut at 16), the scan keeps the first IPv6 per device, `EEBusPeers` shows `"Ip6"`. Tested by Andreas against a HEMS (all three ways: Steuerbox ↔ HEMS, HEMS ↔ SteuVE, Steuerbox ↔ SteuVE direct); here only compiled and booted on an ESP32-S3.
- **`steuve` v007 (`@version 20261020_1321`) knows the common Shelly kinds, `steuve.html` has a TinyC and an IDE button** (Andreas, 20.10.2026). Gen2+ switches (Plus 1PM, Plus Plug S, Pro 1PM …) and Gen1 relays measure and switch; PM Mini Gen3, Pro EM / EM Gen3, Pro 3EM and Gen1 SHEM / SHEM-3 only measure and are never switched ("switchable" is taken out by the script). A device listed as a switch that answers without `output` is asked again.
- **TinyC says which file system it uses** (20.10.2026): at boot `TCC: user file system = SD card, flash as fallback` or `= flash`, and a `.pvs` that is not on the SD card but read from the flash copy logs `persist … not on the SD card - read from the FLASH file system`. Andreas found a SteuVE that started with the EMPTY flash copy of its `.pvs` although the SD card held the saved settings (two diverging copies), and a `steuerbox.html` on the SD card that was not found; if the SD card is not mounted at boot, the whole boot uses the flash. The line shows that at once.
- ⚠️ **Loading a script from the IDE now takes its saved values over, and a never-started program no longer overwrites the `.pvs`** (Andreas, 21.10.2026). The IDE loads through the upload, not through `TinyCLoadFile`, so the take-over of the entry above never ran there. Worse: an upload loads the new program WITHOUT reading its `.pvs`, the IDE then sends a stop before "run", and the stop saved the program's DEFAULT values over the `.pvs` (also over one just taken over; probably also when the same script is uploaded again under the same name). Now `TcSlot::started` is false after every load and true once `TinyCStartVM` has read the `.pvs`; a stop and the save before a restart write only when it is true (otherwise log line `TCC: persist not saved - <file> was loaded but never started`), and the upload calls `TinyCAdoptPersist` with the slot's previous file name. Measured by Andreas on the SteuVE: IDE load v009 → v010 with the same `@name` keeps the whole list, uploading the same version again keeps it, a `.pvs` copied by hand is no longer overwritten. Checked here on an ESP32-S3 through `/tc_upload` + stop + run like the IDE (`persist int cnt; persist int big[40]`): a new file name with the same `@name` carries the values over (1 → 2, array 7 → 14), uploading it again keeps them (3, 21). A program that ends with a VM error is not covered by `started`, but `tc_persist_save()` already refuses to write while a heap array has no heap. ⚠️ Someone who already had the fault finds an empty `.pvs` under the new name: delete it once by hand, the take-over never overwrites an existing `.pvs`.
- **`steuve` v010 (`@version 20261021_1027`) also reads and switches Tasmota devices with energy metering** (Andreas, 21.10.2026). A slot that does not answer as a Shelly is asked with `/cm?cmnd=Status`; relay count from `Status#Power`, measurement from `Status 10` (`StatusSNS#ENERGY#Power`). Types 7 = relay + measurement, 8 = measurement only (a meter), 9 = Tasmota without `ENERGY` (not usable); 8 and 9 are never switched. Switching is `Power0 On/Off` (all relays of a strip, which has one measuring circuit). An empty answer (HTTP API off) counts as unreachable, `WARNING` as "Tasmota: Passwort?". `steuve.html`: the tab "Shellys" is now "Verbraucher". Andreas measured three former Gosund plugs and four Shellys, and under load 210.1 W (Tasmota), 218.2 W (Shelly), 210 W (SteuVE). `CLAUDE.md` anti-pattern 28.
- **EEBUS Steuerbox v188 / SteuVE v017: an incoming connection is also matched to its SKI by the AccessMethods id** (Andreas, 21.10.2026). A heat pump (Daikin EKRHH, forum thread 263104) calls the box over IPv6 and has TWO IPv6 addresses (ULA and global); the scan keeps only the first, so the connection kept its pseudo-SKI (the address) and the page said "keine stehende Verbindung mit dieser SKI" (`EEBusLpc auto` in the console worked). New `EebusSrvSkiFromId()`: a connection without a real SKI is matched against the mDNS `id` of the found devices (log line `EBG: SRV <ip> ist SKI <ski> (ueber die Kennung <id>)`). Confirmed by the forum tester with his Daikin (the limit is written and the heat pump reacted); Andreas runs both on his own devices. ⚠️ The id comes from the peer's own AccessMethods message and the SKI is not checked against the TLS certificate (BearSSL-light does not give the peer certificate): a device on the LAN that sends the id of a trusted Energy Guard is treated as that device. Before, the mapping needed the same IP address. On the SteuVE the trust check (`EEBusCsTrust`) compares exactly this SKI, so such a claim would pass it. These are test devices; the missing certificate check is already known (discussed with Andreas for `xdrv_129`).
- ⚠️ **EEBUS Steuerbox v189 / SteuVE v020: no crash when a device announces only IPv6; the SteuVE trusts an Energy Guard only by its ADDRESS; `EEBusCsTrust` works without a restart** (Andreas, 21.10.2026). (1) `EebusShipConnect` took the target address from the mDNS IPv4 only; a device that announces only IPv6 gave an empty address, `fromString` failed and `EebusShipFree()` called `stop()` on a TLS client that never tried `connect()`: load access fault at address 0, restart (found by his HEMS branch in a test network; affects `EEBusConnect` by hand and the automatic reconnect, and is older than v188). Now the address is checked BEFORE the client is created; without IPv4 the IPv6 address is used (host header in `[]`); without any address there is no attempt (`EBG: kein Verbindungsversuch zu … - keine Adresse (mDNS)`). (2) SteuVE v018: an SKI that was found through the AccessMethods id (v017) does not count for the trust check (`ski_aus_id` on the slot, `EebusCsTrusted()` asks for an SKI that came from the address) — closes the gap of the v017 entry above for the SteuVE. An Energy Guard with several IPv6 addresses that calls over another one than the scan kept is therefore not recognised as trusted for now. (3) SteuVE v019: `EEBusCsTrust <ski>` looks for the new Energy Guard at once (reconnect plus a new mDNS announcement); `EEBusCsTrust 0` forgets the remembered partner if it was the old one. Tested by Andreas in a test network (Steuerbox v189, SteuVE v020 and his HEMS branch, no restart until the end; the SteuVE announced IPv4 in these runs, so the IPv6 fallback itself was not exercised) and on his own devices (v018/v019 at the energy manager, `EEBusCsTrust 0` → `hm`: controlled again after 8 s). The illustrated manuals follow v189 / v020.
- ⚠️ **EEBUS (Steuerbox, SteuVE): known design flaw — the peer's SKI is not taken from its certificate** (found by Andreas, 22.10.2026). All EEBUS drivers since the first version (31.07.) identify the peer by IP address and the mDNS list: an incoming connection (no client certificate is requested) is matched to a device by its address, and for a connection the device opens itself the SKI comes from the peer's own mDNS announcement. That is the common root of the problems of the last days: an incoming call while the list is still empty, a device that calls over IPv6 or over a second IPv6 address (the forum tester's Daikin heat pump; the id matching of v188/v017 was a workaround, and an id can be chosen freely, hence v018), an old address in the list. Security: the Steuerbox writes limits itself and obeys no caller; the SteuVE (and the HEMS) obey a trusted Energy Guard, and inside your own network whoever gets that device's address is treated as that device. Not reachable from outside; for a control chain under § 14a EnWG it still has to be closed. The fix — the SKI is taken from the certificate in the TLS handshake and the peer has to prove its key (BearSSL server: client certificate requested, `CertificateVerify` checked) — is built and tested by Andreas for the receiving side in a driver of his; the client side needs a small, `#ifdef`-guarded addition to `tls_mini`; the Steuerbox and the SteuVE follow. A connection without a client certificate must not count as trusted (SHIP requires mutual certificates). The workarounds through the id (v188/v017/v018) can go then.
- ⚠️ **EEBUS Steuerbox v193 / SteuVE v022: the peer's SKI now comes from its TLS certificate** (Andreas, 22.10.2026; closes the design flaw of the entry above). **Incoming** (a device calls us): the TLS server asks for a client certificate (BearSSL: one empty trust-anchor name, `BR_OPT_TOLERATE_NO_CLIENT_AUTH`), a small X.509 reader takes the EC key of the first certificate, SKI = SHA-1 over the uncompressed point (65 bytes), and `br_ssl_engine_set_ecdsa` makes BearSSL check the `CertificateVerify` signature, so a copied SKI is worthless. **Outgoing** (we call): `tls_mini` hands the peer's public key of the last TLS connection to the driver (`BearSSL::ShipPeerPubKey()`, the only change in `lib/lib_ssl/tls_mini`: a static buffer and a free function, everything behind `USE_EEBUS_GUARD/STEUVE/HEMS`, no class member, so a build without EEBUS stays unchanged), the driver forms the SKI and compares it with the mDNS list; a mismatch gives no connection. `EEBusStatus` shows `"SkiQuelle":"Zertifikat|Adresse|Fundliste"` per connection. **SteuVE:** trust (limits, failsafe, heartbeat, subscription) counts only when the trusted Energy Guard identified itself with a certificate; a connection without one is shown and matched but every write is refused (`vertraut nicht, kein Zertifikat`, errorNumber 7). Switch `EEBusCsStreng` (default 1; `0` only for tests with devices without a client certificate, not saved). A write to a limitId other than 1 is ignored and logged. Checked by Andreas: the SKI from the certificate of his energy manager equals its mDNS SKI in both directions (method 1 fits; the SubjectKeyIdentifier extension is not read yet); a lab chain HEMS ↔ SteuVE in both start orders and with both calling at once; the Steuerbox at the energy manager (limits under § 14a and § 9 accepted and handed on). The negative case (a caller without certificate) is shown in the source, not attacked live. ⚠️ A device that forms its SKI differently (not RFC 5280 method 1) would be refused as an outgoing peer. Built here for both Ethernet images and started on an ESP32-S3 (the Steuerbox answers `EEBusRole` and shows `SkiQuelle`, the SteuVE `EEBusCsStreng`=1); a TLS client with a self-made EC certificate completed the handshake against the SteuVE's SHIP port with and without a client certificate. Not run here: the SHIP link after the handshake with a certificate (the log line `weist sich mit Zertifikat aus`), the SteuVE as a caller against a device, Ethernet at the W5500, TLS against a real HEMS.
- **EEBUS Steuerbox v217** (Andreas, 28.10.2026). Without an SD card the operating log is no longer silently skipped: once per start (15 s after boot) the log line `EBG: Betriebslogbuch aus - keine SD-Karte` is written, and `EEBusStatus` has a new field `Betriebslogbuch` (`aktiv` / `aus - keine SD-Karte`). Nothing else changed (SteuVE stays v025). Tested by Andreas on his test Steuerbox with and without SD card; taken over here WITHOUT a build or a device run (file byte-equal to his attachment, LF).
- **EEBUS Steuerbox v216 / SteuVE v025, `tls_mini` per connection** (Andreas, 25./26.10.2026). `tls_mini`: the peer's public key is kept per connection (table of 8 slots, released in `_freeSSL`) instead of one static buffer, so a second TLS connection can no longer overwrite the key of the first. Steuerbox: up to 6 devices (HEMS and direct mixed, mode per connection); a command to a device without a standing connection is refused and logged; after a reconnect it sends its last limit or a release within 30 s (LPC-913), a refused limit is repeated every 60 s; the automatic rebuild takes a partner that is in the scan first (`EEBusAutoConn -<SKI>` removes one partner); a directly controlled device is dimmed exactly to its minimum power (BK6-22-300 Anl. 1 Ziff. 4.5.1, 4200 W); failsafe values are written on both paths; the server send path no longer blocks (a SteuVE that called first got no limit, mutual blocking while both sent their discovery); mDNS now announces the IPv4 address too (before: AAAA only, a device without IPv6 could not call). New: an operating log on the SD card only, `/betriebslogbuch/YYYY-MM.csv` (VDE FNN recommendation on Tenorziffer 2a BK6-22-300, 4.1.2.2 and connection monitoring; folder, columns and 30 months retention are our choice), without an SD card nothing is logged. SteuVE: after a restart it starts limited to the failsafe value and counts as controlled only after heartbeat AND a limit (LPC-901/902/916). New `steuerbox.html` / `steuve.html` and manuals (state 26.10.). Tested by Andreas in a test network (two SteuVE) and on his own plant with the Sunny Home Manager 2.0. Taken over here WITHOUT a build or a device run (files byte-equal to his attachments apart from the line ends, which follow the repository). Known open on his side: a first call of a SteuVE once ended with errno 104; a file uploaded to an SD card was back at the old state after power-off.
- **Illustrated manuals for the Steuerbox (v187) and the SteuVE (driver v016, script v010)** by Andreas (21.10.2026), German, as PDF and as HTML sources with the images (addresses, SKIs and identifiers blacked out): `tasmota/tinyc/docs/eebus_anleitungen/`, linked from `docs/EEBUS_ETHERNET.md`.
- **Repository list: `"ordered":true` and `{"sep":1}` in `index.json`** (ottelo, 12.10.2026). A repository with its own order keeps it (`"ordered":true` skips the sort), and `{"sep":1}` is a disabled separator line. Without `"ordered"` nothing changes: the list is sorted by its label and separators are dropped.
- ⚠️ **A `spawnTask` worker can use arrays again (ESP32).** Every array > 16 elements — locals included — lives in the slot's heap, but the worker VM had an empty private heap of its own, so any such array was a `BOUNDS heap[n] idx=0 size=0` error there (once even a reset), and no string longer than 16 characters could be handled. The worker now works on the **primary's heap** (`TcVM.heap_shared` / `heap_peer`; the primary refreshes the worker's view when its heap grows; the worker never allocates). Found and fixed by ottelo (12.10.2026, an FTP upload in a worker). Tried on an ESP32-S3 (`examples/worker_arrays_test.tc`): a local `char[240]`, a 15 s worker with `delay()` next to commands and web renders, 30 runs in a row, stop / eject / reload / reset with a worker running. A worker and a callback that use the same array share the buffer. Before this fix: use `TaskLoop()` for jobs that need buffers.

## 1.6.73 — 2026-10-08

- ⚠️ **Updating from official Tasmota (or any firmware with another settings ID) resets the settings, Wi-Fi included — make a backup first (`Backup Configuration`).** Official Tasmota uses `CFG_HOLDER` 4617, our builds 5002. The device then starts with default settings and, without Wi-Fi, opens an open access point named like `sonoff-1234` (`sonoff` is our builds' default topic, plus four digits; `http://192.168.4.1`): enter the Wi-Fi again. Until 1.6.72 such a device kept loading its old `/.settings.lkg` file on every boot — Wi-Fi survived, but no changed setting did (Rolf, 05.10.2026); the last-known-good copy is now only used when it carries the compiled holder.
- **`/tcrepo` ("Run IDE from repo": the IDE is read from GitHub, nothing is stored on the device) is on by default** in every build. It was only set by some of our own environments, so a build from the repository and the ESP8266 build did not serve it. `-DTINYC_NO_REPO_IDE` leaves it out (ESP8266: +4.2 KB).
- **New: `common/net_watchdog.tc`** — restarts a device whose network stack hangs (a Matter node on an ESP32-C6 hung for hours with script and display running while HTTP and Matter were dead) and keeps a small black box file (`/bb1.txt`, `/bb2.txt`, 10–20 hours, the restart reason once per start). `matter_home_bridge.tc` uses it and now sends the lamp's commands over HTTP (answered, repeated).
- **New examples: `zeitschaltuhr.tc`** (a timer that works as a state controller: after a power cut or reboot every relay is put into the state the timers say it should have now; 8 timers, sunrise/sunset, random window, weekdays, weekly plan) and **`sensor_log87.tc`** (one CSV line every two minutes with every sensor of a sensor box, kept on the device's flash and appended to the NAS). **`energy_dashboard.tc`**: month chart and table show the real date instead of 0..30 / 1..31.
- **Example lists: one label and one order everywhere** (mi-hol, #128). The `/tc` Repository box showed "name (file.tcb)" sorted by file name, the IDE list "Repo Examples" only the bare file name, so an example could not be found by the name the other list showed. Both now show **"Plain name (file)"** and sort by that label; the IDE reads the names from `bytecode/index.json` (bare file name when offline), and the 22 examples that had no `// @name:` got one. The IDE part arrives with `TinyCIde` + a hard reload, the `/tc` part needs this firmware.
- **New: `common/nas_backup.tc` and the example `nas_log_upload.tc` — move files (Tasmota `FileLog` logs, CSV, …) to the NAS over FTP and free the space** (mi-hol, discussion #126). `nb_logs()` uploads every log file Tasmota has finished with (size unchanged since the previous call) under a unique name and deletes it locally; `nb_put()` / `nb_move()` do the same for any file. Same `/ftp.cfg` as `ftp_log.tc`. Tried on an ESP32-S3 against a FRITZ!NAS.
- **`energy_backup.tc`: the source URL is now an optional fifth line of `/ftp.cfg`** (mi-hol). Without it the old default applies, so nothing changes for existing setups.
- **`energy_backup.tc` checks its source address before it starts** (mi-hol, #128): `http://host[:port]/path/` only. A typo such as `http://host/:82/ufs/` (slash before the port, copy and paste) is refused with a message in the "Energie-Backup" row instead of sending a request to port 80 of that host.
- **SML family from ottelo (07.10.2026): new PV switch (`pv_switch_common.tc`), CT003 Bluetooth fix, and for a B2500 the lowest "step" is raised to 80 W (PR #89, Gronkdalonka).** A configured "step" of e.g. 40 W could keep a B2500 battery from ever restarting after the feed-in had switched off, because its minimum output is 80 W. Taken over unchanged (`ct002_common.tc`, `ui_common.tc`, `sml_chart_common.tc`, `sml_descriptor.tc`, `sml_modbus_common.tc`, the six programs; `pv_switch_common.tc` is new).
- **SML family from ottelo (05.10.2026): the CT002 limit is now applied to all phases, not only phase D (PR #88, Gronkdalonka); `sml_ct002` and `sml_chart_ct002` added with `.tc` and `.tcb`.** Taken over unchanged (`ct002_common.tc` and the two programs); all 214 examples compile and the `.tcb` are bit-identical to his.
- **SML family from ottelo (04.10.2026): the meter selection says "meter" instead of "repo" and the list is sorted by manufacturer.** Taken over unchanged (`sml_descriptor.tc` and the six programs); all 214 examples compile and the six `.tcb` are bit-identical to his.

## 1.6.72 — 2026-10-04

- **Repo pulldowns: an entry can be selectable without a file (`"keep": 1`)** (ottelo). Since 1.6.71 an entry with an empty `filename` is a disabled heading, so "no meter from the list — I write `/sml_meter.def` myself" could no longer be chosen. An entry with an empty `filename` and `"keep": 1` is selectable and downloads nothing, only its key is stored (TinyC `webRepoPulldown()` and the Scripter SML pulldown). Without `keep` nothing changes; old firmware ignores the field.
- ⚠️ **Scripter `udp(1)`: one byte was written past the receive buffer** (ottelo, reported by next145). The datagram was read with the full buffer size and then terminated with `packet[len] = 0`: a datagram of `max_ssize` bytes or more wrote one byte onto the stack, and a read error (-1) one byte before the buffer. Now one byte less is read and an error counts as an empty packet.
- ⚠️ **`tasmCmd(char[] …)` / `tasmDefer(char[])` with a command built at run time** (ottelo). The command buffer was 128 bytes, so every command was cut at 127 characters, and the command was read as `int32` slots even from a packed `byte[]` (four characters per "character": garbage). Both now go through the byte-aware string reader: 511 characters on ESP32 (255 on ESP8266, `tasmDefer` 255), a longer command is logged as cut, and the answer is written into a `byte[]` correctly. Checked on a device with a 199-character command from a `char[]` and from a `byte[]`: the log shows it complete.
- ⚠️ **`tasmCmd()` returned 0 bytes for EVERY command since the last Tasmota core update.** The core's `XdrvRulesProcess()` ends with `ResponseClear()`, so `ResponseData()` is empty the moment `ExecuteCommand()` returns; the answer was published (MQTT, console) but never reached the script. `tasmCmd` now reads the answer the way Tasmota's own `/cm` handler does — from the log buffer (temporary log level, the `RESULT` line since the call) — for the literal form and the `char[]`/`byte[]` form alike; several answers are merged into one object as `/cm` does. Checked on an ESP32-S3: `Hostname` → `{"Hostname":"devkit-s3"}` into a `char[]` and a `byte[]`, an unknown command → `{"Command":"Unknown","Input":"…"}`.
- **Scripter (ESP8266): Marstek CT002 registration page `/ctreg`** (ottelo / next145). Build with `-DUSE_SCRIPT_CT002_REGISTRATION` (ESP8266 + web server only; nothing changes for any other build). Log in with the Marstek e-mail and password (hashed at once, never stored), reuse an existing HME-4 of the account or create one, so the CT002 emulator script can be used by the batteries. Header `tasmota/include/xdrv_10_ct002_registration.h`, four hooks in `xdrv_10_scripter.ino`.
- ⚠️ **Matter: live reports are sent as the device's own exchange — Apple Home stops re-subscribing every 44 s.** Subscription and event reports were sent as if they were responses (Initiator flag clear, the closed Subscribe request's exchange id). Apple acknowledged them at the transport layer but never passed them on, so the subscription looked silent and, 44 s later (MaxInterval 30 s + margin), it subscribed again on a new session. The stale sessions piled up (16 on a single ESP32-C6, 1 KB report each every 5 s), until the device froze — it surfaced after an iPadOS/HomePod update. Live and event reports now carry the Initiator flag and a new exchange id, and the controller's StatusResponse is read: a rejection (e.g. InvalidSubscription) drops that subscription. After the fix: one session, no re-subscription in 5½ minutes, the controller answers every report.
- **Matter: dead sessions are evicted by what the controller sent, not by our own reports.** A session's age was taken from our last report, which every report refreshed, so nothing ever aged out. Sessions now count as dead after 90 s (or twice the report interval) of silence from the controller; a new session of the same node replaces stale ones after 60 s; a full table evicts the longest-silent session.
- **Matter: our acknowledgement of the controller's StatusResponse now carries the right Initiator flag.** The ack to a reply on an exchange the device started went out with the flag clear, the controller did not match it and repeated its StatusResponse four times after every report. Now one reply per report. The same fix and the two above are in the `MATTERF` plugins too (they carry their own copy of the engine, so the first 1.6.72 plugin files did not have them).
- ⚠️ **Matter: Home showed the wrong state of a lamp — three engine/firmware bugs.** (1) Every attribute report carried `DataVersion = 1`; a controller may treat a report with a version it already holds as "nothing new". The version now starts at a random value per boot and changes with the data. (2) Boolean attributes (OnOff) went out as a TLV unsigned integer instead of a TLV boolean, which a controller decoding the attribute as bool rejects. (3) The firmware answered OnOff of endpoint 1 with the state of the device's own relay 1. In a script whose endpoint 1 is a light (`matter_home_bridge.tc`) Home therefore showed the state of the bridge's relay, never the state of the lamp. Endpoint 1 now mirrors relay 1 only while it is a plug (`MATTER_PLUG` or no script model); a light declared by a script owns its OnOff.
- **`matter_home_bridge.tc` reports the REAL state of the lamp back to Matter.** The lamp is asked over HTTP every 4 s (one `HSBColor` request returns the whole light state) and Power / Dimmer / HSB are mirrored into the Matter attributes. For 10 s after a command from Home the answer is ignored; a lamp that still disagrees is logged. The status page shows the real lamp state next to the Matter state.
- **Person detection no longer fails every other time (`person detect error -4`).** The motion detector decodes the camera slot in the main loop every 500 ms, the person detector decodes it in the VM task; run at the same time, `jpg2rgb565()` failed in about every second person check. The two decodes now take turns (the person check waits, the motion sample is skipped while the decoder is busy). Measured on a DFR1154 with a script that only ran `camControl(21)` in a loop: motion on 27 of 50 failed before, 0 of 75 after; with motion off it was 0 of 50 already.
- **SML program family updated from ottelo (03.10.2026).** `sml_ct002` / `sml_chart_ct002`: new commands `CTOFFSET [W]` and `CTLIMIT [W]`, a `ct_maxdc` option; `sml_eco_shelly` / `sml_chart_eco_shelly`: the PV emulator's offset can be changed at run time (`PVEmuOffset [W]`, RAM only; Save keeps it) and appears as a Home Assistant number entity (new `common/ha_discovery.tc`), the live value is shown next to the field. `sml_descriptor`: a descriptor with only power and import no longer reports its power as export (the driver answers an index past the last value with 1). `sml_chart_common`: the "Feed-in" row only with feed-in on. The six `.tcb` from our compiler are bit-identical to his.
- **DFRobot AI CAM build: 72 KB smaller.** `user_config_override_dfrobot.h` now switches off the GPIO viewer, the light driver (and everything that forces it back on: PWM dimmer, Tuya MCU, Arilux RF, AC zero-cross dimmer) and the Hue/WeMo emulation — the board has no use for them. 2 771 904 → 2 699 344 B, static RAM −1.2 KB; camera, TinyC, speech and ESP-DL stay.
- **Camera script: `Sleep 0` against gaps in the picture** (`webcam_tinyc.tc`). Tasmota's default `Sleep 50` also puts the WiFi radio into modem sleep: a web request took ~140 ms instead of ~45 ms (AI-Thinker ESP32-CAM and DFR1154 alike), and the main loop, which serves the MJPEG stream, stalled for 1.0-1.7 s now and then. The script now sets `Sleep 0` when the camera starts. Measured on the AI-Thinker at VGA over 60 s: before 7.6 frames/s and nine gaps up to 1.5 s, after 8.8 frames/s and two gaps of 0.4-0.5 s (those are the motion detector's JPEG decode in the main loop; without motion detection 10 frames/s and no gap). Redeploy the script, or run `Sleep 0` by hand.
- **TinyC camera page in Safari** reads the MJPEG stream itself (`fetch`, one connection, full frame rate) instead of one request per picture, with the single images as fallback; `/tc_cam.jpg` waits up to 100 ms for a frame being written instead of answering 503 (a whole second of freeze in Safari on a classic ESP32-CAM). The stream server sends `Access-Control-Allow-Origin: *`.

## 1.6.71 — 2026-10-02

- **Text to speech as a plugin: `PICOTTS_32.bin`.** `I2STTS` no longer needs a firmware built with `-DTINYC_TTS` (125 KB of flash): the SVOX Pico engine runs from the plugin, the task, text queue and voice buffers stay in the firmware, and the unchanged `I2SAUDIO` plugin uses it through the same jump table entries. Tested on an S3: German and English (all eight test sentences render exactly the sample count of the reference), switching languages back and forth without a leak. Guide: `docs/PICOTTS_PLUGIN.md`. ⚠️ The engine reads memory it never wrote — the firmware now zeroes its arena (this also applies to the built-in engine). One function of the engine had to be compiled at `-O0` because the Xtensa toolchain miscompiles it at `-Os` (see `tasmota/Plugins/picotts/test/README.md`).
- **`chkpt aN` accepts up to 8** (512 KB plugin partition, was 4): I2SAUDIO + PICOTTS + Matter do not fit into 256 KB.
- ⚠️ **Replacing a plugin by one of the same size failed with `flash slot memory error`**: the sector count was rounded up twice, so a plugin never fit a hole of exactly its own size. Fixed in `Module_CheckFree`.
- **DFRobot AI CAM (DFR1154): complete build guide** (`tasmota/tinyc/dfrobot/ANLEITUNG.md`, German) with ready-made `platformio_override_dfrobot.ini` and `user_config_override_dfrobot.h` — both files are in `.gitignore`, so a fresh clone had no TinyC switches at all. Checked from a fresh clone with only those two files: firmware (camera, person detection, USB console) and the audio plugin both build. The audio plugin `I2SAUDIO_32.bin` is attached to the release now (the built-in I2S audio is off in these builds; the plugin must be loaded AND "Autostart plugins at boot" ticked, or audio does nothing).
- **Repo pulldowns keep a stable key** (ottelo, via gemu): `webRepoPulldown()` and the Scripter `smlpd()` stored the POSITION of the chosen entry, so inserting a meter anywhere but at the end of `smartmeter.json` made every existing device show the wrong name. An entry may now carry an optional integer `"id"`: the key is the `id` when present, else the position (JSON without `id` behaves exactly as before; old firmware ignores `id`). The stored value, the preselection and the download lookup all use the key. An entry with an empty `filename` is now disabled in the TinyC pulldown too (as the Scripter always did). Checked on a device with an out-of-order list: preselect by key, the download takes the entry with that `id`, a heading downloads nothing.
- **Line charts with one value per day get a weekday tick on every point** (gemu2015/Sonoff-Tasmota#125). The ticks sat at midnight, the START of a day, so the first day (today, index 0) never got a name and, in the evening, the first point looked like it belonged to the next day: weather.tcb's line charts began at "Mi" on a Tuesday while the columns below said "Di". A series stepping about one day (23–25 h) now has its ticks on the points, labelled with each point's own weekday — the rule the column charts always used. Hourly and shorter series keep the midnight ticks.
- ⚠️ **MP3 recordings to SD had a constant tone near 5.5 kHz (`I2SAUDIO_32.bin`).** The plugin's float port of the Shine encoder scaled the polyphase filter coefficients by 2.147483647e9 instead of 2.147483647 (`0x7fffffff * 1e-9`), 1e9 too big, so nearly every coefficient saturated. The raw I2S stream (audio bridge to the Mac) was always clean; only the MP3 path was broken. 4–8 kHz level in a quiet-room recording: about 100 dB before, about 50 dB after (the raw stream's level). Plugin-only fix (the firmware is the same as before): replace `I2SAUDIO_32.bin` on the device (`deiniz`, `unlink`, upload, restart), the firmware is unchanged.

## 1.6.70 — 2026-09-29

- ⚠️ **A click on ▶ / ■ / ↻ / ⏏ / A on the console page no longer repeats itself** (gemu2015/Sonoff-Tasmota#123). The buttons are a GET form, so a click left `/tc?slot=1&cmd=run` in the address bar and the history, and every reload of that address ran the command again: a browser that reloads a background tab when you switch back to it (Chrome's memory saver) restarted the slot on every window change, and so did back/forward. Commands are now answered with a redirect to a plain `/tc` (POST/redirect/GET). Scripts that call `/tc?cmd=…` still work — the command runs, the answer is a 303.
- ⚠️ **The same for the Matter page `/mt`:** a reload of `/mt?unbind=1` removed the device from all Matter controllers again, `/mt?bind=1` reopened the pairing window. Both redirect to a plain `/mt` now.

- ⚠️ **Matter is built in only on the S3 now.** The built-in engine takes about 33 KB of static RAM on every device, whether it ever uses Matter or not. The C3, C6 and P4 test builds are plugin-only (`-DUSE_MATTER_C_PLUGIN_ONLY`) and load Matter as `MATTERF_32r.bin`; the S3 keeps the engine and can use `MATTERF_32.bin` instead. Both plugin files and a step-by-step guide (`docs/MATTER_PLUGIN.md`, `_DE.md`) are attached to the release. ⚠️ Creating the plugin partition formats the file system — scripts and an existing pairing have to be saved first. Tick "Autostart plugins at boot" so the plugin gets its 71 KB at boot.
- ⚠️ **"Autostart plugins at boot" is saved now** (`/plugins.auto` in the file system). The checkbox used to flip the Option A7 flag only in RAM — it was rebuilt from the GPIO configuration at boot, so the tick was lost at the next restart unless a GPIO was set to Option A 7. Without the file Option A7 still works as before; the flag itself is no longer touched (Tasmota also reads it as "Shelly Pro"). The P4 test build had no Matter at all before (its env never set `TINYC_MATTER`).
- ⚠️ **Strings are no longer cut silently** (gemu2015/Sonoff-Tasmota#116): every place that clamps a string now logs it once per script load — `TCC: /sml_chart.tcb: syscall 354 cut a string at 383 of 430 chars: "var g=google.visualizati..."`. Covers `strcpy`/`strcat` into a too-small array and the fixed buffers inside syscalls (URLs, payloads, paths, labels, …). The start of the string names the culprit.
- **`TinyCStrict 1`** turns such a cut into an error: the script halts with "String truncated" (error 14) and a `TCC: HALT (TinyCStrict)` line. Off by default and after every restart — meant for development (suggested by @mi-hol in #116).
- ⚠️ **Small arrays are now bounded too.** A global or local array that is not on the heap (up to 16 elements) was passed to syscalls without its size: `strcpy`, `strcat`, `sprintf` and every other writer stopped only at the end of ALL globals (or of the frame) and overwrote the neighbouring variables — `strcpy` of 49 chars into a `char[10]` changed the next `float` and `int`. The compiler now puts the array's end into the reference; the firmware clamps there (and logs it, see above). Indexing through an array parameter past that end now fails with "Bounds error" instead of writing into a neighbour. Older `.tcb` behave as before; older firmware ignores the new bits, so no ABI step. Recompiling changes the bytecode of every script with small arrays.
- ⚠️ **`WebChartJS()` has no length limit any more.** It copied the snippet into 384 bytes and dropped the rest: ottelo's 4 h chart lost its tail, the browser got a syntax error and the default chart was drawn instead — with nothing in any log. The snippet is now streamed.
- Compiler: `strcpy` followed by `strcat`s of string literals into a fixed `char[]`/`byte[]` is added up and warns when it does not fit (`'g' needs 10 chars but holds 9`). Found two real cuts in the examples: `heatpump_map_full.tc` (the changed-row class lost its closing quote) and `pool_pump.tc` (the fixed nonce lost its last byte).
- Matter plugin on S3 boards with OPI PSRAM (`CONFIG_SPIRAM_XIP_FROM_PSRAM`): the plugin is entered only from the loop task. Flash writes (saving a pairing) stall only the writing task there, and plugin code running in another task at that moment crashed with IllegalInstruction. Calls from other tasks are handed over (`MtrHandover` in the `TinyC` status).
- Examples: ottelo's SML family, state 2026-09-28 (chart snippet, day/week/month/year values of the Bezug/Einspeisung JSON).

## 1.6.69 — 2026-09-27

- ⚠️ **`chkpt r` / `chkpt d` could brick the device:** removing the plugin partition left the old MD5 entry of the partition table standing behind the new one. The bootloader rejects a table with two MD5 entries ("Only one MD5 checksum is allowed") and the device boot-loops. Fixed; hit two ESP32-C3. A device already caught in the loop needs its partition table rewritten over serial (`esptool write-flash 0x8000 partitions.bin`).
- **Matter as a binary plugin** (`MATTERF_32.bin` / `MATTERF_32r.bin`, 57–61 KB): at boot TinyC Matter uses the plugin when it is loaded, otherwise the built-in engine — both can be present. `-DUSE_MATTER_C_PLUGIN_ONLY` builds a firmware without the built-in engine. Runs on ESPs without PSRAM (tested on a C3). Sizes and trade-offs: "Built-in or as a plugin" in the Matter chapter of the reference.
- Plugins: the RAM shown by `mdir` and on the plugin page now includes what a module allocated itself (MATTERF: 12 B → 71 332 B).

## 1.6.68 — 2026-09-22

- **FTP client** (ABI 32, syscalls 556–566) — one session per device: `ftpOpen(host, user, pw)` / `ftpClose()`; `ftpPut(remote, local, mode)` sends a file, `ftpPutStr(remote, data, mode)` a `char[]`/`byte[]` buffer (`mode` 0 = replace, 1 = append); `ftpGet` / `ftpGetStr` fetch into a file or buffer; `ftpList`, `ftpSize`, `ftpDelete`, `ftpMkdir`, `ftpRename`. A dropped idle link is reopened on the next call; every step is bounded. Tested against a home router and `utils/ftp_testserver.py`. Examples: `examples/ftp_log.tc`, `examples/ftp_browse.tc`. Use the box's IP rather than `fritz.box` (over IPv6 the box refuses PASV).
- ⚠️ **Deadlock fixed:** `httpGet`, `httpPost`, `mailSend` (and the FTP calls) called from `main()` in a script that also has a `TaskLoop()` blocked the device for good (web and syslog dead until power cycle). All four sites now check the mutex owner.
- Compiler: `usb*` and `serialReadArray` now stamp the correct ABI (was 26), so older firmware refuses such a `.tcb` with the ABI message.
- `ftpList` on an empty directory returns 0 (FRITZ!Box answers "550 No files found").
- New chapter "FTP Client" in both references.

## 1.6.67 — 2026-09-17

Catch-up test build: the GitHub testing release had stayed at 1.6.59 while the firmware reached 1.6.66. This build ships all of it (see below) plus:

- **ESP32 as USB host** for an FTDI serial adapter (ABI 30; S3/S2, `USE_TINYC_USBSERIAL`, custom build): `usbInit`, `usbState`, `usbOpen`, `usbAvailable`, `usbRead`, `usbWrite`, `usbClose`, `usbDeinit`, `usbInfo`. Measured 22.3 kB/s = 97 % of 230400 Bd.
- **`serialReadArray(h, buf, max)`** (ABI 31): a whole block from a serial port in one syscall. `serialWriteBytes` no longer drops everything silently when `len > 256`.
- **Fix:** unloading one slot tore down the TCP server of another slot.
- Two serial locks: closing can no longer hang; a pin cannot be assigned twice.
- Repository selection by drop-down on `/tc` (one base URL serves bytecode, examples, IDE self-update and `/tcrepo`).
- Webcam: motion detection by pixel difference (`camControl 16/17`), person detection (`camControl 21/22`, ESP-DL, S3 custom build), several camera fixes.
- `mdnsRegister()` no longer crashes when Tasmota's mDNS is off.
- ⚠️ ABI 31: a `.tcb` using `usb*` or `serialReadArray` is refused by older firmware — update firmware **and** IDE together.

## 1.6.66 — 2026-09-03

- One more superinstruction, `LLK_OP2_ST` (0xC2), for `x = y OP (z OP k)` — the integer benchmark loop is down from 13 to 8 opcodes. Verified against the unfused form on 5,600 cases.
- Superinstructions now report the error position, and `% 0` says "Modulo by zero".

## 1.6.65 — 2026-08-30

- **The `sprintf` `%s` family no longer truncates silently** at 255 characters — it logs `sprintf: %s cut at 255 of N chars -- use strcat() for long strings`. The limit itself stays.
- **`mdnsRegister()` removes old services first** — a script switching what it emulates (EcoTracker ↔ Shelly) no longer advertises both. Tasmota's own `_http._tcp` advert is restored.

## 1.6.64 — 2026-08-27

- ⚠️ **Eleven more syscalls wrote int32 slots into a packed `byte[]`** (up to four times past its end): `webArg`, `webParse`, `jsonStr`, `fileReadDir`, `fileGetStr`, `smlRead`, `pluginQuery`, `tlsReadLine`, `tlsRead`, `pwlStr`, `sppScan`. The compiler stamps ABI 28 when a `byte[]` reaches one of them.
- Program pickers show a plain name and info link from `// @name:` / `// @info:` in the source.
- A kept-alive HTTP connection can no longer block the web server for hours.

## 1.6.63 — 2026-08-26

- ⚠️ **`webText()` writes back again** for buffers larger than 16 elements — it used to overwrite the script's first global variables instead.
- A string literal may be passed to a `byte[]` parameter.
- Syntax highlighters know `do`, `struct`, `enum`, `typedef`, `const`, `static`, `persist`, `watch`, `global`, `byte`, `int16`, `uint16`.

## 1.6.62 — 2026-08-26

- **Packed 16-bit arrays:** `int16[]` / `uint16[]` (aliases `int16_t`/`short`, `uint16_t`/`ushort`) — half the RAM of `int[]`, usable everywhere `int[]` is (locals, globals, heap, struct fields, parameters, `persist`).
- Fixes: `sortArray` on packed arrays; disassembler entries for the byte opcodes.

## 1.6.61 — 2026-08-25

- ⚠️ **Six `byte[]` write paths fixed** (`httpGet`, `httpPost`, `smlGetStr`, `tasmCmd`, `fileWrite`, `fileRead`) — they wrote past the end of a packed array (ABI 26 when a `byte[]` is passed).
- The SML examples' text buffers moved to `byte[]` (up to −53 % RAM).
- Intraday column charts label the x axis by time span instead of point count.

## 1.6.60 — 2026-08-25

- **Chart memory:** `WebChart` accepts a packed `byte[]`; **`WebChartQ(scale, offset)`** (syscall 545) maps raw 0..255 values for the next series. Chart data on the wire is about 60 % smaller.
- A `WebChart` on a `byte[]` stamps ABI 25 (older firmware would read garbage).

## 1.6.59 — 2026-08-24

- Documentation release; firmware identical to 1.6.58. Packed byte arrays documented; the German reference caught up with the English one; all 453 builtins documented in both.

## 1.6.58 — 2026-08-24

- **Packed `byte[]` arrays complete:** all string functions (`strcpy`, `strcat`, `sprintf`, `strToken`, `strSub`, `strReplace`, `strlen`, `strcmp`, `strFind` …), `%s`, `webSend`, `mqttPublish`, `persist byte[]`, byte fields in structs. `byte[]` is a full drop-in for `char[]` at a quarter of the RAM. 62 on-device self-tests (`examples/byte_array_suite.tc`).
- Charts default to card width; CSV export button.
- **`/tcrepo`:** install an example from the repo onto the device without the IDE on the device.
- More robust uploads (self-retry, clean failure on low heap).
- `mqttPublish` with runtime topic and silent publishing; TLS fails cleanly on handshake errors.
- Two fork-local options: `MQTT_RETRY_CEILING_SECS` and `WIFI_RETRY_RESTART_COUNT`.

## 1.6.57 — 2026-08-24

- Byte-oriented syscalls accept `byte[]` (crypto, hex/base64, binary file I/O, TCP/UDP, serial, I²C, TWAI).

## 1.6.56 — 2026-08-24

- **Packed byte arrays:** `byte buf[1024]` takes 1024 bytes instead of 4096 (eight new opcodes 0xA8–0xAF). `byte` is a type name, not a keyword. Details in `docs/BYTE_ARRAYS.md`.

## 1.6.55 — 2026-08-19

- Chart layout: charts, buttons and tables share one centred width that fits phones (`class='tcc'` for scripts with their own Google Charts divs).

## 1.6.54 — 2026-08-19

- Charts without `WebChartSize` fill the card width instead of a fixed 960 px; `WebChartSize(0, h)` requests card width explicitly.
- Main-page buttons from `webPageLabel()` disappear when the slot stops (mi-hol, discussion #118).
- Console button to **unload** a slot (frees bytecode and VM memory).
- The IDE's `#include` resolver falls back to the repo (`examples/`, then `examples/common/`).
- **`/tcrepo`** page served from flash (`USE_TINYC_REPO_IDE`).

## 1.6.53 — 2026-08-18

- **Fix:** unloading a slot did not free the VM heap (leaked once per upload until reboot).

## 1.6.52 — 2026-08-18

- An upload whose loader runs out of memory retries by itself, loading from the file.

## 1.6.51 — 2026-08-18

- ⚠️ **MQTT syscalls were compiled out of every build** (gated on the long-gone `USE_MQTT`); `mqttPublish` always returned −1. Fixed.
- New error `TC_ERR_OUT_OF_MEMORY` instead of a misleading "Stack overflow".
- An upload unloads the target slot immediately.

## 1.6.50 — 2026-08-18

- **`mqttPublish(topic, value, level)`** with runtime strings and a log level (ABI 24, syscall 544) — level 0 publishes silently.
- `WebChart` state is reset for every response, including `webOn` handlers.

## 1.6.49 — 2026-08-10

- **The IDE compiles for the connected device's ABI:** fusions the device does not know are left out (still correct, just slower); a syscall the device lacks aborts compilation with its name.

## 1.6.48 — 2026-08-09

- **IDE hotfix:** the 1.6.47 IDE crashed while compiling almost any script (a typo in the disassembler case for the new superinstructions). Reported by mi-hol (#115). Firmware and bytecode unchanged; only the IDE needs updating (`TinyCIde`).

## 1.6.47 — 2026-08-09

- **Faster VM on ESP32:** direct-threaded dispatch (2.4–3× per opcode), reused frame locals (a call costs 2.8 µs instead of 11.8 µs) and six superinstructions for the most common patterns (`i++`, `x = y OP z`, loop heads). Overall benchmark 3353 → 2433 ms (Berry on the same chip: 3592 ms).
- **Fix:** raw web responses (Scripter-style `won` handlers with their own headers) were closed before sending anything unless the Tasmota web UI happened to be open — the 8 s send budget is now anchored per request.
- `TC_HEAPLOG` also builds on ESP32 (only with `-DTINYC_HEAP_DEBUG`).
- ⚠️ **ABI 20 → 23:** newly compiled `.tcb` files do not run on older firmware. Since ABI 21 the loader **refuses** a `.tcb` with a newer ABI instead of failing later on an unknown opcode. Flash first, then update the IDE, then recompile.

## 1.6.46 — 2026-08-08

- **Fix:** `WebCall` / `WebPage` / `JsonCall` skipped a slot whose `TaskLoop` was busy — the script's whole block was missing from about half of all page loads. Page rendering now waits for a usable window (at most 400 ms per page); remaining skips are counted (`WebSkip` in the `TinyC` console output).
- **Compiler:** `#if NAME` evaluates the macro's value (`#define SIM 0` / `#if SIM` was true).
- **BLE "SPP"** — a persistent GATT connection (ABI 20): `bleSppTarget`, `bleSppConnect`, `bleSppState`, `bleSppSub`, `bleSppAvailable`, `bleSppRead`, `bleSppWrite` (split at the ATT MTU), `bleSppClose`, `bleGattDump`. 128-bit UUIDs as strings. Needs `USE_TINYC_BLE`.
- **Bluetooth Classic SPP** (ABI 17/18): `sppInit` … `sppScan`, `sppDeinit` — classic ESP32 only, with `USE_TINYC_SPP`.
- `lvglChartUpdateMode` (ABI 19): circular chart updates redraw one column instead of the whole chart.
- ⚠️ ABI 16 → 20. Existing `.tcb` files keep running.

## 1.6.45 — 2026-08-01

- **Three silent failures fixed:**
  - A string literal passed through a `char[]` function parameter produced no output in `webSend`, `responseAppend`, `mailBody` and the other streaming calls.
  - `tcbtn()` lost a button's inner HTML and inline colour after the first click.
  - Compiler: a string ternary as an argument (`f(c ? "a" : "b")`) compiled but did nothing at run time (about 79 syscalls affected). The call is now split into two complete calls — this part works with the new IDE even on older firmware.

## 1.6.44 — 2026-07-26

- **`fileRename(from, to)`** (syscalls 522/523): never overwrites an existing target and refuses to move between file systems.
- Browser simulator fix: it died with a `ReferenceError` on the first syscall without an earlier numeric case (e.g. any program using `fileWrite`).
- ⚠️ The IDE lives in the device filesystem (`/tinyc_ide.html.gz`) and is **not** replaced by a firmware flash — run `TinyCIde` in the console after updating.

## 1.6.43 — 2026-07-13

- **Persist overhaul:** `.pvs` entries are keyed by name (PV3). Adding, reordering or resizing persist variables no longer wipes saved state; old files upgrade automatically. Cap raised 64 → 128 on ESP32 with a loud error when exceeded (was silent truncation). Persisted **arrays** now really restore across reload and reboot.
- `spawnTask` workers run on their own VM context (default on ESP32; opt out with `USE_TINYC_NO_WORKER_VM`) — fixes frame corruption under concurrent network I/O.
- **Fixes:** a cross-slot file-handle race; large `/ufsu` uploads (moved off the loop task); download/upload and camera servers start on Ethernet-only devices; aborted uploads delete the partial file.
- Multi-series `WebChart` legend on top; `TC_LV_MAX` 128 → 256.

## 1.6.42 — 2026-06-27

- ⚠️ **Heap-corruption fix:** the idle shrink of the VM heap could move it while live absolute pointers referenced it (use-after-free, boot loops). Disabled.
- Callback argument buffers are reserved per slot at load time ("Event callback heap alloc failed" after hours of uptime).
- **ESP8266 runs again** (hardware watchdog in output programs fixed).
- Control-panel scripts render inline on the main page; a bare `WebUI()` no longer adds an empty "TinyC UI" button.

## 1.6.41 — 2026-06-25

- Repo index and `.tcb` downloads on `/tc` moved to the browser (a synchronous TLS fetch on the loop task wedged the device for minutes).
- A slow client can no longer wedge the web server permanently (self-recovering ~8 s cap).
- Deferred commands (`tasmDefer`, `audioPlay`, TTS, `sendmail`) now run from event-driven slots.
- LVGL on renderer-based displays (RA8876); `WebChart` puts the newest sample at the right edge; several crash fixes (Scripter `?sv=`, `freeUart` on C3/C6).

## 1.6.40 — 2026-06-23

- **`webCard(n)`** (syscall 521, ABI 16): each script's main-page output gets its own frame; `webCard(0)` opts out.
- Guard against a TLS call before WiFi is up; widget writes routed to the rendering slot.

## 1.6.39 — 2026-06-19

- Roll-up test release: main-loop wedge fix for `httpGet` / `httpPost` / `sendMail`, ~120 KB internal RAM back on S3 + PSRAM (share table), bounded connects to dead IPs, raw TLS client, `rsaEncrypt()`, `utcSecs()`, audio (full-duplex I2S, WAV player, microphone), on-device LVGL GUI, P4 MIPI camera, BLE GATT, IDE/firmware ABI mismatch warning. ESP8266 custom builds run basic programs again.

## 1.6.38 — 2026-06-05

- **Two-phase autoexec boot:** every slot's `main()` runs before any `TaskLoop` starts, so late slots are no longer starved before they reach `addCommand()`.

## 1.6.37 — 2026-06-04

- The registered command prefix is stored in `/tinyc.cfg` and restored even when `main()` did not reach `addCommand()`; autoexec loads slots one after another.

## 1.6.36 — 2026-06-04

- The command prefix survives a worker stop/resume; a per-second self-heal re-registers it ("commands return Unknown until slot restart").

## 1.6.35 — 2026-06-04

- **`.tcb` format v6:** self-describing header with total size and syscall-ABI revision. The loader detects truncated uploads and warns when a script was compiled with a stale IDE. v2–v5 files still load; v6 files are rejected by older firmware.

## 1.6.34 — 2026-06-03

- A TinyC command whose slot is busy answers `{"Command":"Busy"}` instead of `Unknown`.

## 1.6.33 — 2026-06-02

- **Compiler fix:** a float variable whose name matched a built-in `#define` (`r`, `w`, `a`, colours, `MATTER_*` …) was printed as garbage by `sprintf("%f")` / `addLog`.
- New example `sml_custom_line.tc`.

## 1.6.32 — 2026-06-01

- **`fastMux(flag, time, buf, len)`** (syscall 427): hardware-timer GPIO multiplexer for LED matrices and 7-segment displays (port of Scripter's `ESP32_FAST_MUX`; classic ESP32 and S3, `USE_TINYC_FAST_MUX`).

## 1.6.31 — 2026-05-31

- **Custom HTML controls:** `varIdx(var)` (424) returns a global's index for hand-built `<button>`/`<input>` elements; `webButtonV` / `webSliderV` (425/426) take runtime labels.

## 1.6.30 — 2026-05-31

- **JSON on any buffer:** `jsonNum(buf, "a#b#c")` and `jsonStr(buf, "a#b#c", dst)` (syscalls 422/423), e.g. on an `httpGet` response.

## 1.6.29 — 2026-05-31

- **`httpGet` reads the body itself** (with de-chunking) and retries up to 3 times — fixes empty bodies from slow ESP8266 peers on busy devices. POST is not retried.

## 1.6.28 — 2026-05-31

- **IDE self-update:** console command `TinyCIde [url]` and an "Update IDE" button on `/tc` replace `/tinyc_ide.html.gz` from the repo.

## 1.6.27 — 2026-05-30

- **Matter with Alexa:** lights and plugs commission and work as direct nodes. Alexa rejects a node that mixes actuators and sensors — split them into two nodes (the mixed bridge still works with Apple and Google).

## 1.6.26 — 2026-05-28

- **Matter:** Google Nest pairing fixed (IM TimedRequest is answered).

## 1.6.25 — 2026-05-27

- **Matter:** mandatory `SAT` added to the operational mDNS record (Google Nest failed after CASE).

## 1.6.24 — 2026-05-27

- **Matter:** hourly reboot of a large bridge on ESP32-C6 fixed (per-packet log in the UDP callback overflowed the AsyncTCP stack).

## 1.6.23 — 2026-05-26

- **Fix:** a slot writing 60 `shareSetFloat`/s could stall the HTTP server for minutes on a single-core C3. Share readers now use a 50 ms try-lock (default value on timeout), `FUNC_COMMAND` a 200 ms deadline instead of waiting forever.

## 1.6.22 — 2026-05-26

- `WebChart` tooltips and axis labels use the language's decimal separator (`D_DECIMAL_SEPARATOR`); the SML chart editor is locale-aware.

## 1.6.21 — 2026-05-26

- New route **`/cedit`** serves the SML chart editor from the device filesystem, so it can load and save `/sml_chart.bin` in place. Requested by mi-hol (discussion #83).

## 1.6.20 — 2026-05-25

- **Fix:** a polling `spawnTask` worker exited silently at its first `delay()` when UDP globals were injected into the VM it had borrowed ("no values fetched" with `PWL_DIRECT_GLOBALS`).

## 1.6.19 — 2026-05-25

- **Fix:** UDP-global reception blocked the loop task for the whole duration of a TLS request in a `spawnTask` worker, which corrupted the heap (Exception 29 in LwIP). Reception now uses a non-blocking try-lock and drops the value when the VM is busy.

## 1.6.18 — 2026-05-25

- ⚠️ **`fileWriteArray` / `fileReadArray` store floats as readable tab-separated text** (like Scripter's `fwa`/`fra`). New signature `fileWriteArray(arr, handle, count [, append [, decimals]])` / `fileReadArray(arr, handle [, count])` — `count` is now explicit. The integer variant is gone (use `fileWriteBin`/`fileReadBin`); arrays of any size work.

## 1.6.17 — 2026-05-25

- **Fix:** uploading a large file (≥ 16 KB) to internal flash via the file manager hard-hung a dual-core node running a VM. Running VMs are now stopped for the duration of the write and restarted afterwards.

## 1.6.16 — 2026-05-24

- ⚠️ **Matter commissioning fix** on newlib-nano builds (e.g. `tinyc32s3`, `tinyc32c3`): the 64-bit node id in the DNS-SD name came out as garbage, so controllers never connected.
- `matterSet` / `matterSetFloat` only send a report when the value actually changed.

## 1.6.15 — 2026-05-24

- **`matterName(ep, "label")`** (syscall 408): names individual Matter endpoints (the node becomes a bridge). Already paired nodes must be removed and re-added to pick up the names.

## 1.6.14 — 2026-05-19

- ⚠️ **DMX now uses RMT instead of a UART:** `dmxInit(gpio)` takes one argument; all UARTs stay free for SML, Modbus and serial.

## 1.6.13 — 2026-05-18

- `dmxInit(uart, rx, tx)` (syscall 397) — replaced by the RMT version in 1.6.14.

## 1.6.12 — 2026-05-18

- **`dmxWrite(channel, value)`** (syscall 396): TX-only DMX512, e.g. for surplus-power heater dimmers; refreshed at ~20 Hz, all channels to zero after 30 s without writes.

## 1.6.11 — 2026-05-18

- **Fix:** a commanded `Restart` or OTA was mistaken for a boot loop and disabled autoexec. Crash loops (panic, watchdog, brownout) are still detected.

## 1.6.10 — 2026-05-17

- WebOn / WebUI pages no longer return a spurious 503 "TinyC not ready" while a slot is briefly busy (waits up to `TC_WEBON_HALTED_WAIT_MS`, default 1.5 s).
- **Persist safety net:** a `.pvs` file that no longer matches the program layout is renamed to `.pvs.bak` instead of being deleted.

## 1.6.9 — 2026-05-16

- `responseCmnd(buf)` no longer truncates silently at 255 characters: the limit is `TC_RESPONSE_MAX` (ESP32 512, ESP8266 256) and truncation is logged.

## 1.6.8 — 2026-05-15

- **Fix:** WebUI widget writes (checkbox, button, slider) went to slot 0 even when the page belonged to another slot.

## 1.6.7 — 2026-05-15

- `webButton` is now a momentary action button (optional `"Idle|Active"` confirmation text); new **`webToggle(var, "On|Off")`** (syscall 394) for a latching on/off button.

## 1.6.6 — 2026-05-15

- ⚠️ **`udp(10, mcast_ip)` fixed:** leaving a multicast group now really stops the packets (socket-level drop membership, then plain unicast on the same port). Works on ESP32 and ESP8266.
- The share table is placed in PSRAM when available.
- `shareSet*` failures (table full, string too long) are logged with a hint instead of being dropped silently.

## 1.6.5 — 2026-05-14

- ESP8266 build fix for `udp(10, …)` (superseded by 1.6.6).

## 1.6.4 — 2026-05-14

- The main-phase mutex change from 1.6.3 was **rolled back**: it caused Modbus-TCP disconnect storms in production.

## 1.6.3 — 2026-05-13

- `main()` executed under the slot's VM mutex (rolled back in 1.6.4).

## 1.6.2 — 2026-05-13

- **`shareDump()`** (syscall 352): logs every live share-table entry.

## 1.6.1 — 2026-05-13

- **`udp(10, mcast_ip)`**: leave a multicast group (fixed in 1.6.6).

## 1.6.0 — 2026-05-08

- **`tcpTransact(req, req_len, resp, resp_max, timeout_ms)`** (syscall 351): write a request and wait for the reply in one call — Modbus-TCP helpers in `examples/modbus_lib.tc` use it.

## 1.5.3 — 2026-05-08

- **Binary libraries (BLIB):** plugins of type `MODULE_TYPE_BLIB` export native functions that scripts call with `bcall("name", buf, len)` (syscall 370). Reference plugin with `mb_crc16`, `crc32`, `crc8_dallas`; example `examples/blib_crc_demo.tc`.

## 1.5.2 — 2026-05-07

- **`#include "file.tc"`** in the IDE compiler: includes are fetched from the device filesystem, recursively, each file only once. Firmware unchanged. Example library: `examples/modbus_lib.tc`.

## 1.5.1 — 2026-05-07

- **TCP client tuning** (syscalls 348–350): `tcpKeepalive(idle, intvl, count)` (fixes SMA Tripower / SolarEdge idle disconnects after 60 s), `tcpNoDelay(on)`, `tcpDisconnectReason()` (0..5: never, connected, peer closed, timeout, network, user closed).
- `TC_TCP_CLI_SLOTS` raised 4 → 8 (override with `-DTC_TCP_CLI_SLOTS=N`).
- ⚠️ **Fix:** the AES/HMAC/SHA/hex buffers from 1.3.20 were switch-case locals in `tc_vm_step`, which inflated every callback's stack by ~5 KB and overflowed into the heap (crashes in WiFi RX). They are now heap-allocated.
- ⚠️ **Fix:** multi-slot deadlock on startup / first nav button — the halted pre-check before the JsonCall/WebCall fan-out is restored.

## 1.5.0 — 2026-05-06

- **String operations** (syscalls 302–308), in place on `char[]` buffers: `strReplace`, `strStartsWith`, `strEndsWith`, `strContains` (literal needles), `strToUpper`, `strToLower`, `strTrim`.

## 1.4.3 — 2026-05-06

- **Reference parameters:** `void swap(int& a, int& b)` — scalar pass-by-reference for locals and globals, including compound assignment. No new opcodes (reuses the array-reference machinery).

## 1.4.2 — 2026-05-06

- **Function pointers as struct fields:** `struct CmdEntry { char name[12]; cmd_handler handler; }` and `cmds[i].handler(args)` — dispatch tables.

## 1.4.1 — 2026-05-06

- **Function pointers:** `typedef int (*cmp_fn)(int, int);`, assign a named function, call indirectly; works for locals, globals and parameters. New opcode `OP_CALL_INDIRECT` (0x56).

## 1.4.0 — 2026-05-06

- **Structs by value:** `struct Tag { int x; float y; char name[16]; }` — locals, globals, `persist`, positional initializers, arrays of structs, nested structs, whole-struct assignment, structs as parameters and return values, `sizeof(Tag)`. Compiler-only; the VM is unchanged.
- Known limitation: the persist layout hash does not include field names — reordering fields does not invalidate an existing `.pvs`.

## 1.3.38 — 2026-05-05

- **2D arrays:** `char/int/float buf[N][M]`, element access, row passing to `char[]`/`int[]`/`float[]` parameters, `sprintf("%s", buf[i])`, `strcpy`/`strcat`/`strcmp` on rows. Compiler-only.

## 1.3.37 — 2026-05-04

- **Binary array file I/O** (syscalls 286/287): `fileReadBin(handle, arr, count)` / `fileWriteBin(handle, arr, count)` — e.g. chart history that survives a `persist` layout change.

## 1.3.31 – 1.3.36 — 2026-05-03

- **New `BootInit()` callback** (1.3.31): runs once per VM run after `main()` returns and after all Tasmota drivers are initialized — the place for `serialBegin`, `i2cBegin`, `spiBegin` (equivalent of Scripter's `>BS`). 1.3.32–1.3.34 fixed its gating (per slot, works with `TaskLoop`, uptime gate).
- **Autoexec start moved** from `FUNC_INIT` to the first `FUNC_LOOP` (1.3.35) and additionally waits for `TC_AUTOEXEC_MIN_UPTIME` (default 3 s, 1.3.36). `serialBegin` in `main()` no longer receives zero bytes after a cold boot — the old `delay(15000)` workaround is no longer needed.

## 1.3.23 – 1.3.30 — 2026-05-01 … 2026-05-03

- **`pwlRequest` accepts a runtime `char[]`** (1.3.23): Powerwall credentials can be read from a config file instead of being compiled in.
- `pwlRequest("@R")` (1.3.27): resets the TLS session without a reboot.
- 1.3.24–1.3.29 tried several connect/handshake timeout caps; Tesla's switch to ECDSA certificates (4–5 s handshakes) made them abort valid connections. **1.3.30 returns to the Scripter pattern** (no extra caps); recovery is left to the script-side circuit breaker in `examples/powerwall.tc`.

## 1.3.22 — 2026-05-01

- **Fix:** `sprintf` printed `%%` literally when it stood next to a float format (`"85 %% (12.98 kWh)"`).

## 1.3.21 — 2026-05-01

- **UDP `global` send side heals itself:** a failed multicast `endPacket()` now re-binds the socket (throttled to every 5 s) instead of silencing all broadcasts of the slot until restart.

## 1.3.20 — 2026-04-26

- **Symmetric crypto** (syscalls 360–365, ESP32 via mbedtls): `aesEcb`, `aesCbc` (AES-128, in place), `hmacSha256`, `sha256`, `hex2bin`, `bin2hex`. First user: Tuya local protocol v3.3 (`examples/pool_pump.tc`).

## 1.3.19 — 2026-04-25

- **Cross-VM share table** (syscalls 340–347, `share*`): two slots exchange named scalars and strings (32 entries).
- `TC_MAX_PROGRAM` 64 KB → 128 KB; program and constants fall back to PSRAM when DRAM is short.
- **Compiler fixes:** syscall ids ≥ 256 were truncated to 8 bits in four places (`strcmp(arr, "literal")` returned NaN bits); float-returning builtins are now recognised from the symbol table (`sprintf("%.2f", shareGetFloat(…))`).

## 1.3.18 — 2026-04-25

- Constant pool cap raised 512 → 1024 on ESP32 (`#ifndef`-gated).

## 1.3.17 — 2026-04-24

- **Diagnostics:** `TC_ERR_BOUNDS` now logs index, bound and PC; a stack-balance check on every return reports SP leaks at the first leaking frame; the compiler warns on implicit float → int narrowing.

## 1.3.14 – 1.3.16 — 2026-04-24

- **SML mini-scripter:** `spin`/`spinm` opcodes for IR reading heads, native `for … next` loops, and actionable error messages instead of "unknown statement". Coverage of ottelo's SML script collection rose to 103 of 104 meters.

## 1.3.13 — 2026-04-23

- **Fix:** callback dispatchers (Command, OnMqttData, TouchButton, HomeKitWrite) leaked one stack slot per call — stack overflow after ~240 calls. New `vmStackDepth()` (syscall 283).

## 1.1.1 — 2026-04-22

- Upload allocator honours the `?fsz=N` hint instead of always requesting 64 KB (fragmented heaps rejected uploads).
- Variadic `addLog` (compile-time only).

## 1.1.0 — 2026-03-16

- Unified `sprintf` / `sprintfAppend`; the VM pauses automatically during uploads.

## 1.0.0 — 2026-03-13

- First versioned release.

---

Versions 1.2.x and 1.3.0–1.3.12 predate the per-version notes in the firmware
header and are not listed individually.
