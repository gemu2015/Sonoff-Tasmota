# TinyC — C Scripting for Tasmota

TinyC is a C-subset compiler and VM that runs on ESP32/ESP8266 as Tasmota driver `XDRV_124`. Write C code in the browser IDE, compile to bytecode, upload and run — no firmware rebuild needed.

> **Current firmware: v1.6.92** — pre-built `.bin` / `.factory.bin` for ESP32 / ESP32-S3 / ESP32-C3 / ESP32-C6 / ESP8266 and the matching `tinyc_ide.html.gz` are attached to every release.
>
> * [**All releases**](https://github.com/gemu2015/Sonoff-Tasmota/releases) — one `v<version>` release per build. Watch the repository (*Custom → Releases*) to be notified when a new one appears.
> * [`testing`](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing) — a rolling tag that always carries the newest assets, for stable download URLs. It is deliberately reused, so it never fires a release notification.
>
> Every version is listed in [**CHANGELOG.md**](CHANGELOG.md), including the syscall-ABI table (which firmware a `.tcb` needs).

## What's new (v1.6.29 – v1.6.92)

The highlights; details per version in [CHANGELOG.md](CHANGELOG.md).

- **1.6.92:** upstream merge **Tasmota 16.1.0.1** (164 commits, platform espressif32 2026.12.50) with a fix for a possible boot loop in `delay()` and several security fixes; ⚠️ web actions such as `/?m=1&o=1` need a referer of the device or `SetOption128 1`; ⚠️ compiler fix: global variables named `r`, `w`, `a`, `RED` ... are no longer read as constants (recompile); a rejoined multicast group is not left first; SMGW reader 1.4.1; examples `ahoy_dtu.tc` and `meter_e320_inf.tc`.
- **1.6.91:** **MQTT from slot tasks** no longer breaks the connection, subscriptions are renewed on every reconnect; `spawnTask()` in `main()` starts reliably; **`webOn(n, "/url", 1)`** asks for the web password (ABI 37); `webOn` pages also on port 82, 10 instead of 7; ⚠️ no image has Matter, speech or I2S audio built in any more, all of them are plugins.
- **1.6.87:** a `.tcb` can **run straight from plugin flash** (plugin type `xtcb`, `TinyCFlash 1`, `TinyCToFlash` / `TinyCToFs`, button per slot on `/tc`): no RAM copy, the heap keeps the program's size (C3: 52 KB free from RAM, 107 KB from flash; S3 the same speed, C3 about 5 % slower). Needs a plugin partition (`chkpt a<n>`, any time). The RAM each slot holds is shown in the `TinyC` command (`Ram`), in telemetry, on the main page and in the plugin menu. ⚠️ Slots whose program lives in plugin flash now survive a reboot (boot check fix).
- **1.6.86:** upstream merge **Tasmota 16.0.0.7** (176 commits, platform espressif32 2026.11.51, PlatformIO Core 6.2.0 or newer), camera page with a fixed-size image box, the white flash LED of the AI-Thinker as a night light (`webcam_tinyc.tc`), audio plugin on a classic ESP32 with camera uses I2S port 1, SML CRC mode (`=soC`) no longer skips entries near the end of a telegram (Hans/ottelo).
- **1.6.85:** SML family from ottelo (gas/water flow in `/pwr` and over MQTT, CT002 fixes), the upload server (port 83) retries a short write, EEBUS SteuVE firmware v043 (incoming writes checked against SPINE) and `steuve.tc` v024, example `mpu9250_probe.tc`.
- **1.6.84:** EEBUS SteuVE firmware v041/v042 and Steuerbox v247 (keyId pairs, never a release with 0 W, dead connection slots cleared), SMGW docs 1.2.2, the push check `pre_push_secrets.py` works from a git worktree and the new `scripts/check_push_full.py`.
- **1.6.83:** ⚠️ EEBUS Steuerbox v246 and SteuVE firmware v040 checked against the LPC/SPINE/SHIP test specifications (SteuVE now demands a binding for DeviceConfiguration: update order in the changelog), `tls_mini` `TlsPeerCertDer()`, IDE messages for a cancelled web password and for `smgw.local`, `/tc_api?cmd=writefile` no longer cuts a file to 0 bytes on an empty body, new image `tinyc32s3-eth-smgw`, camera FPS rows.
- **1.6.82:** SMGW reader 1.2.0 (gateway logbook, login switch, tariff variants), ⚠️ IDE compiler: `OnMqttData` was missing from the callback list (recompile programs that use it), a warning for callbacks that are never called.
- **1.6.81:** ⚠️ ESP32-S3: **Matter is a plugin** in `tinyc32s3.bin` (-33.5 KB static RAM; `tinyc32s3-matter.bin` keeps it built in), ⚠️ S3 IDLE task stack 3072 instead of 1024 (no more `Stack canary (IDLE0)` under load), mDNS no longer crashes after the Wi-Fi interface was rebuilt, ⚠️ a web password now protects uploads and port 83, ⚠️ TinyC cameras need the board named (`-DBOARD_...`), Waveshare ESP32-S3-CAM, EEBUS SteuVE v033.
- **1.6.80:** the classic ESP32 `plain` image is built **without Bluetooth in the SDK: +36 KB internal heap** (102 -> 144 KB free after boot; found with serafma, #142), a **hardware pulse counter** `pcntBegin` / `pcntRead` / `pcntClear` / `pcntEnd` with a glitch filter (ABI 35, for noisy wheel encoders), the SMGW reader finished (guide v016, page v069), the WAVE ROVER with geared encoder motors (1078 ticks per revolution).
- **1.6.79:** the upload server no longer keeps an 8 KB task alive (more free RAM at idle), ⚠️ every program start no longer leaks 1 KB of RAM, `TinyCStack` / `TinyCHeap` show tasks and structure sizes, `TinyCTlsGueltig` (certificate validity for smart meter gateways), PCA9685 servo driver, EEBUS pages with a "Status" tab, rebuilt `eebus-eth` images.
- **1.6.78:** UDP port and serial ports are no longer closed when ANOTHER slot is loaded or stopped (#142), ESP-NOW for battery buttons and device-to-device packets (ABI 34), GPIO16/17 usable without PSRAM, WAVE ROVER on the real rover (wheel encoders, joystick page as a file), SMGW reader and EEBUS updates from Andreas, `TinyCTlsCert`, programs over 64 KB, LD19 lidar driver, element read of a string literal through a `char[]` parameter — see [CHANGELOG.md](CHANGELOG.md).
- **1.6.77:** USB host on the ESP32-S3 (USB stick as `/usb`, USB audio stick for playback and microphone, FTDI, hub), TinyC file manager (Flash/SD/USB, drag & drop, rename, edit, `.pvs` → CSV, runs in any slot with a main-page button), `webOn()` answered by the registering slot, `.secret` files stay inside, EEBUS identity backup — see [CHANGELOG.md](CHANGELOG.md).
- **1.6.76:** `sensorGetNaN()` / `isNan()` (a missing sensor value is NaN, not 0), big uploads stop the slots only when writing to the flash, eBUS slave replies are CRC-checked, `tcpSelect()` per slot — see [CHANGELOG.md](CHANGELOG.md).
- **Upstream merge: Tasmota 16.0.0.1 (1.6.75)** — the fork is merged with arendst/development of 25.10.2026 (Arduino core 3.3.12, IDF 5.5.5, platform 2026.09.50) and now shares real Git history with upstream. Building needs PlatformIO Core ≥ 6.2.0. Also in this release: EEBUS Steuerbox v216 / SteuVE v025 (operating log on the SD card, certificate-based SKI, mDNS with IPv4), details in [CHANGELOG.md](CHANGELOG.md).
- **Program versions with an update button, EEBUS, safer files (1.6.74)** — a program can carry `// @version: YYYYMMDD_HHMM`; a slot row shows it and offers a 🔄 update when the repository has a newer one, and the repository list shows `Name · date` (idea and format from ottelo). A new version of a script that comes under a new file name keeps its saved values (same `@name`). ⚠️ An OTA update no longer wipes the heap arrays of persist variables (the charts), file names up to 58 characters are safe on the ESP32 (longer ones were cut and could destroy the program), the IDE update falls back to the flash when the SD card cuts the write short, and `tasmDefer` logs a dropped command. The EEBUS Steuerbox (`xdrv_126`) and the controllable consumer SteuVE (`xdrv_128`) by Andreas are in, with ready-made ESP32-S3 + Ethernet (W5500) images; SML got the Modbus-TCP transaction number (Andreas) and Domoticz values picked by unit (ottelo).
- **Files to the NAS, the same example names everywhere (1.6.73)** — `common/nas_backup.tc` moves log files and CSVs to a FRITZ!NAS and frees the space (`nas_log_upload.tc` does it for Tasmota's `FileLog`); the `/tc` page and the IDE list every example under the same name and in the same order; `/tcrepo` (IDE from the repo) is on by default.
- **Matter and Apple Home are stable again (1.6.72)** — after an iPadOS/HomePod update Apple re-subscribed every 44 s and the sessions piled up until the device froze; live reports now go out as the device's own exchange and dead sessions are dropped. The Matter plugins need to be reloaded to get it (S3: new firmware).
- **`tasmCmd` returns the answer again (1.6.72)** — it had returned 0 bytes since the last Tasmota core update, and a command built at run time was cut at 127 characters and read wrongly from a `byte[]`.
- **Camera (1.6.72)** — person detection no longer fails every second time (the motion detector and the person detector decoded the JPEG at the same time); `Sleep 0` in the camera script removes the 1–1.7 s gaps in the stream; Safari reads the stream itself. DFRobot build 72 KB smaller.
- **SML family and CT002 (1.6.72, from ottelo)** — `CTOFFSET` / `CTLIMIT`, a PV emulator offset that can be changed at run time and shows up in Home Assistant, and the Marstek CT002 registration page for the ESP8266 Scripter.
- **Text to speech as a plugin (1.6.71)** — `PICOTTS_32.bin` gives `I2STTS` a voice without a special firmware build (German, English and four more languages); `chkpt a8` makes room for the audio, speech and Matter plugins together (`docs/PICOTTS_PLUGIN.md`).
- **Strings are no longer cut silently (1.6.70)** — every cut is logged, small arrays can no longer overwrite their neighbours, `WebChartJS` has no length limit, and `TinyCStrict 1` halts a script on a cut. **Matter** is a plugin on every chip (S3 since 1.6.81, no built-in variant any more after 1.6.90) (`docs/MATTER_PLUGIN.md`).
- **FTP client (1.6.68)** — `ftpOpen` / `ftpPut` / `ftpPutStr` (replace or append) / `ftpGet` / `ftpList` / … — e.g. a logger keeps its table on a FRITZ!NAS. See `examples/ftp_log.tc`, `examples/ftp_browse.tc`.
- **ESP32 as USB host (1.6.67)** — a serial link to a device with a built-in FTDI (S3/S2, custom build); `serialReadArray` reads a whole block in one call.
- **Packed arrays (1.6.56 – 1.6.62)** — `byte[]` takes a quarter of the RAM of `char[]` and is a full drop-in for it (all string functions, `%s`, `persist`, struct fields); `int16[]` / `uint16[]` take half the RAM of `int[]`. `WebChartQ` feeds charts from `byte[]`.
- **Faster VM (1.6.47, 1.6.66)** — direct-threaded dispatch and superinstructions; the benchmark suite now runs faster than Berry on the same chip.
- **Safe version mixing (1.6.47, 1.6.49)** — firmware refuses bytecode that is newer than itself, and the IDE compiles for the ABI of the connected device.
- **Persist overhaul (1.6.43)** — entries are keyed by name: adding or reordering `persist` variables no longer wipes saved state, and persisted arrays restore reliably.
- **Bluetooth (1.6.46)** — a persistent BLE GATT connection (`bleSpp*`) and Bluetooth Classic SPP (`spp*`, classic ESP32).
- **Examples straight from the repo (1.6.54 – 1.6.67)** — `/tcrepo` installs an example without an IDE on the device; the repository is selectable on `/tc`.
- **Web pages and charts (1.6.40 – 1.6.55)** — each script gets its own frame on the main page (`webCard`); charts fit the card width and phones.
- **MQTT (1.6.50, 1.6.51)** — `mqttPublish` with runtime strings and silent publishing; the MQTT syscalls had been compiled out of every build before 1.6.51.
- **Stability** — among others: a deadlock when `httpGet`/`httpPost`/`mailSend` ran from `main()` next to a `TaskLoop()` (1.6.68), heap corruption from the idle heap shrink (1.6.42), script blocks missing from half of all page loads (1.6.46), heap not freed on slot unload (1.6.53).

## Earlier — What's new in v1.6.28

- **Update the IDE from the console** — new `TinyCIde` command + an **Update IDE** button on the TinyC Console (`/tc`) fetch the latest `tinyc_ide.html.gz` from the repository and replace the served IDE on the device — no file manager needed. See [Updating the IDE from the console](#updating-the-ide-from-the-console-no-file-manager).
- **Matter, pure-C (`matter_c`)** — a from-scratch Matter 1.4 stack (no Berry, no HomeKit): define the device in a `.tc` script (`matterAdd` / `matterSetFloat` / `matterName`) and pair from the `/mt` web page. Sensors, plugs, lights (incl. RGB/CCT), power meter, air quality. **Works on Apple Home, Google Home AND Amazon Alexa** — including the full mixed actuators+sensors bridge on one node. See `examples/matter_*.tc`.
- **ESP32-S3 Mini support** — a build for the 4 MB-flash / 2 MB **quad-PSRAM** S3 module (e.g. Lolin/Wemos S3 Mini, chip ESP32-S3FH4R2); a compact dual-core Matter host. See [TinyC_Custom_Builds.md](TinyC_Custom_Builds.md).
- **Bluetooth LE scripting** (`USE_TINYC_BLE`) — `bleScan` + a GATT client (`bleTarget` / `bleReadStart` / …); reads e.g. an Etekcity ESF37 body-composition scale. See `examples/ble_scan.tc`.
- **eBUS active master** (`USE_SML_EBUS_MASTER`, xsns_53) — query non-broadcast eBUS values via `smlWrite`, with adapter-delegated arbitration.
- **Tasmota Workbench** — the Mac/Windows/Linux companion tool (`utils/tasmota_workbench/`): a serial + UDP-syslog monitor, a LAN device scanner with **per-device sensor + relay/lamp detection**, an OTA flasher, and a multicast-share monitor.

## Earlier — What's new in v1.6.14

- **DMX512 TX via RMT** — `dmxInit(gpio)` (single GPIO, no UART consumed). Frame built as `rmt_symbol_word_t[]` and pushed through `rmt_new_tx_channel` + copy encoder at 1 MHz — hardware-clocked BREAK/MAB/250 kbaud, no busy-wait, all UARTs stay free for SML/Modbus/`tc_serial`. 30 s watchdog forces all-zero so a dimmer can safe-off. See `examples/dmx_dimmer_panel.tc`.
- **Boot-loop false-positive fix (1.6.11)** — rapid back-to-back `Restart 1`s no longer leave the four slots marked `autoexec=0`. Real PANIC/WDT/BROWNOUT loops still trip the protection.
- **Persist `.pvs.bak` safety net (1.6.10)** — every successful persist save keeps the previous snapshot as `slot-N_<name>.pvs.bak`; one `cp` recovers a layout-hash-wiped state without JSON-restore.
- **WebOn / WebUI halted-wait fix (1.6.10)** — `webOn()` callbacks no longer return spurious `503` if the VM is momentarily halted on the other core during a page poll.
- **IDE auto-injects `TC_RELEASE` + `TC_MAX_HEAP`** — `bundle.py` reads them from `xdrv_124_tinyc_vm.h` at bundle time, so banner version + heap-warning threshold always match the firmware. Heap budget is now a *warning*, not a hard block (device is the gate).
- **New example: `persist_array_file`** — script-managed binary persistence via `fileReadBin` / `fileWriteBin` for buffers larger than the `persist` keyword's per-slot budget. (For human-readable text storage use `fileReadArray` / `fileWriteArray`, which read/write **float** values as TAB-separated CSV.)
- **`serial_monitor` utility rewrite** — Windows + Linux support, OTA flasher (LAN scan → `OtaUrl` + `Upgrade`), serial esptool flasher with `--no-stub` fallback, ESP32 partition-table view, isolated esptool install. Lives under `tasmota/tinyc/utils/serial_monitor/`.

## Key Advantages

- **Portable bytecode** — compile once in the browser, run the same binary on ESP32, ESP32-S3, ESP32-C3, or ESP8266. No recompilation needed per target.
- **No on-device compiler** — compilation happens in the browser IDE, so no parser/codegen ships in firmware. The bytecode interpreter loop itself is tiny, but the full shipped TinyC subsystem (VM + ~70 syscalls + web widgets + browser-IDE serving + hardware/HomeKit/camera bridges) is **≈196 KB flash** on a 4 MB ESP32 build (hand-measured) — still far smaller than embedding a compiler, but budget for it on tight 4 MB targets.
- **Compact binary upload** — bytecode is smaller than source text, reducing upload time and filesystem usage.
- **Instant execution** — uploaded bytecode runs immediately, no parsing or compilation step on the device.
- **Familiar C syntax** — no new language to learn. Standard C subset with `int`, `float`, arrays, functions, `for`/`while`/`if` — anyone who knows C can write TinyC.
- **10× faster than text interpreters** — the bytecode VM with direct-threaded dispatch executes significantly faster than script engines that re-parse source text on every statement.
- **True background tasks** — `TaskLoop()` runs in a dedicated FreeRTOS task (ESP32) with full `delay()` support. Long-running loops, sensor polling, and protocol handling never block the main Tasmota loop. Other script engines share the main loop and cannot use blocking delays without stalling WiFi, MQTT, and the web server.

## Building Tasmota with TinyC

Add the following to your `user_config_override.h`:

```c
#define USE_TINYC           // Enable TinyC VM (XDRV_124)
#define USE_TINYC_IDE       // Enable self-hosted browser IDE (requires USE_UFILESYS)
```

`USE_TINYC` enables the VM and console commands. `USE_TINYC_IDE` adds the `/tinyc_ide.html` endpoint that serves the IDE directly from flash — requires a filesystem-enabled build (`USE_UFILESYS`).

After compiling and flashing Tasmota, upload the IDE file to the device filesystem:

1. Grab `tinyc_ide.html.gz` from the [`testing` release](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing) (or run `bash bundle.sh` to build it)
2. Upload `tinyc_ide.html.gz` to the device via **Consoles > Manage File System** (or `http://<device-ip>/ufsd`)
3. Open the **TinyC Console** at `http://<device-ip>/tc` and click **Open IDE** (the IDE is served on a background task, port 82 on ESP32)
4. Write code, press **Ctrl+Enter** to compile, **Ctrl+Shift+Enter** to run

The TinyC Console (`/tc`) is the per-device control page — VM slots, load/upload bytecode, and the IDE buttons:

<img src="docs/img/tinyc_console.png" alt="TinyC Console" width="330">

### Updating the IDE from the console (no file manager)

Once the IDE is on the device you can update it to the latest repo build straight from the **TinyC Console** — no file manager, no PC. Click **Update IDE**, or run:

```
TinyCIde            # fetch the latest tinyc_ide.html.gz from the repo
TinyCIde <url>      # …or from a specific URL (e.g. a branch / self-hosted build)
```

It downloads `tinyc_ide.html.gz`, validates it (gzip magic + size), then atomically replaces the served IDE — a failed or truncated download keeps the old one. (The ~190 KB write briefly pauses running scripts.)

The browser IDE itself — editor, compile/run, disassembly / AST / hex / VM-state views, and the device bar (IP · slot · upload · run-on-device):

![TinyC browser IDE](docs/img/tinyc_ide.png)

## Language

Standard C subset: `int`, `float`, `char`, `void`, `bool` types. Control flow with `if/else`, `while`, `for`, `switch/case`, `break`, `continue`. Functions, 1D and 2D arrays (`char buf[N][M]`, `int grid[R][C]`, `float coef[R][C]` — auto-promoted to heap above 16 elements), structs, `#define` preprocessor, `// line` and `/* block */` comments. No pointers.

## Tasmota Integration

Callbacks run automatically from Tasmota's main loop:

| Callback | When | Use |
|---|---|---|
| `EveryLoop()` | Every main loop (~1-5ms) | Ultra-fast polling, bit-banging |
| `Every50ms()` | Every 50ms | Fast I/O, radio polling |
| `EverySecond()` | Every 1s | Sensor polling, status updates |
| `JsonCall()` | MQTT telemetry | Append JSON via `responseAppend()` |
| `WebCall()` | Web page refresh | Add sensor rows via `webSend()` |
| `WebPage()` | Page load (once) | Charts, custom HTML |
| `UdpCall()` | UDP packet received | Inter-device communication |
| `TaskLoop()` | FreeRTOS task (ESP32) | Background loop with `delay()` support |
| `TouchButton(btn, val)` | Touch event | GFX button/slider touch callback |
| `HomeKitWrite(dev, var, val)` | HomeKit write | Control lights, switches, outlets from Apple Home |
| `MatterInvoke(ep, cluster, cmd)` | Matter command | Handle controller commands (OnOff/Level/Color) on your Matter endpoints |
| `Command(char cmd[])` | Custom console command | Handle registered prefix commands (e.g., MP3Play) |
| `OnExit()` | Script stop | Close serial ports, release resources |

`main()` runs first (in a FreeRTOS task on ESP32, with full `delay()` support). After `main()` returns, globals persist and callbacks activate. If `TaskLoop()` is defined, it continues running in the same task independently of the main thread.

## Built-in Functions

**GPIO:** `pinMode`, `digitalWrite`, `digitalRead`, `analogRead`, `analogWrite`, `gpioInit`
**Timing:** `delay`, `delayMicroseconds`, `millis`, `micros`
**Timers:** `timerStart`, `timerDone`, `timerStop`, `timerRemaining`
**Serial:** `serialBegin`, `serialPrint`, `serialPrintInt`, `serialPrintFloat`, `serialPrintln`, `serialRead`, `serialAvailable`
**1-Wire:** `owSetPin`, `owReset`, `owWrite`, `owRead`, `owWriteBit`, `owReadBit`, `owSearchReset`, `owSearch`
**Math:** `abs`, `min`, `max`, `map`, `random`, `sqrt`, `sin`, `cos`, `floor`, `ceil`, `round`
**Strings:** `strlen`, `strcpy`, `strcat`, `strcmp`, `printString`, `printStr`, `strToken`, `strSub`, `strFind`
**Format:** `sprintf`, `sprintfAppend` (auto-detect type; legacy: `sprintfInt`, `sprintfFloat`, `sprintfStr`, `sprintfAppendInt`, `sprintfAppendFloat`, `sprintfAppendStr`)
**I2C:** `i2cRead8`, `i2cWrite8`, `i2cRead`, `i2cWrite`, `i2cExists`, `i2cRead0`, `i2cWrite0`, `i2cSetDevice`, `i2cSetActiveFound`
**SPI:** `spiInit`, `spiSetCS`, `spiTransfer`
**Files:** `fileOpen`, `fileClose`, `fileRead`, `fileWrite`, `fileExists`, `fileDelete`, `fileSize`, `fileFormat`, `fileMkdir`, `fileRmdir`, `fileReadArray`, `fileWriteArray`, `fileLog`, `fileDownload`, `fileGetStr`, `fileExtract`, `fileExtractFast`, `fsInfo`
**Time:** `timeStamp`, `timeConvert`, `timeOffset`, `timeToSecs`, `secsToTime`
**Tasmota:** `tasmCmd`, `sensorGet`, `sensorGetNaN`, `isNan`, `responseAppend`, `webSend`, `webFlush`, `addLog`, `addLogLevel`, `addCommand`, `responseCmnd`
**HTTP:** `httpGet`, `httpPost`, `httpHeader`
**FTP:** `ftpOpen`, `ftpClose`, `ftpPut`, `ftpPutStr`, `ftpGet`, `ftpGetStr`, `ftpList`, `ftpSize`, `ftpDelete`, `ftpMkdir`, `ftpRename` — files on an FTP server (FRITZ!NAS …): write or append, read, list, manage
**TCP:** `tcpServer`, `tcpClose`, `tcpAvailable`, `tcpRead`, `tcpWrite`, `tcpReadArray`, `tcpWriteArray`, `tcpConnect`, `tcpDisconnect`, `tcpConnected`, `tcpSelect` (4 parallel client slots)
**MQTT:** `mqttSubscribe`, `mqttUnsubscribe`, `mqttPublish` + `OnMqttData(topic, payload)` callback (10 subs, `#` prefix wildcard)
**Dynamic tasks (ESP32):** `spawnTask`, `killTask`, `taskRunning` — up to 4 concurrent named FreeRTOS tasks sharing the caller's VM state (one-shot delayed jobs, parallel downloaders, killable workers)
**Cross-VM share (ESP32):** `shareSetInt`/`shareGetInt`, `shareSetFloat`/`shareGetFloat`, `shareSetStr`/`shareGetStr`, `shareHas`, `shareDelete` — 32-key driver-global table for sharing scalars/strings between TinyC slots when one program is split across two slots. Mutex-protected. Missing-key reads return `0`/`0.0`/`""`
**UDP:** `udpRecv`, `udpReady`, `udpSendArray`, `udpRecvArray`, `udp` (general-purpose, modes 0-7) — scalar `global` floats auto-broadcast on assignment
**Display:** `dspText`, `dspClear`, `dspPos`, `dspFont`, `dspSize`, `dspColor`, `dspDraw`, `dspPad`, `dspPixel`, `dspLine`, `dspRect`, `dspFillRect`, `dspCircle`, `dspFillCircle`, `dspHLine`, `dspVLine`, `dspRoundRect`, `dspFillRoundRect`, `dspTriangle`, `dspFillTriangle`, `dspDim`, `dspOnOff`, `dspUpdate`, `dspPicture`, `dspWidth`, `dspHeight`, `dspTextWidth`, `dspTextHeight`
**Image Store:** `dspLoadImage`, `dspPushImageRect`, `dspImageWidth`, `dspImageHeight`, `dspImgText`, `dspLoadImageFromCam`, `dspImgTextBurn`, `dspImageToCam` — PSRAM image slots for flicker-free compositing + cam ↔ image bridge for burning timestamps/labels into JPEG captures
**Touch Buttons:** `dspButton`, `dspTButton`, `dspPButton`, `dspSlider`, `dspButtonState`, `touchButton`
**Audio:** `audioVol`, `audioPlay`, `audioSay`
**Deep Sleep:** `deepSleep`, `deepSleepGpio`, `wakeupCause`
**Email:** `mailBody`, `mailAttach`, `mailSend`
**Persist:** `persist` keyword for auto-saved variables, `saveVars` for manual save
**Watch:** `watch` keyword for change detection, `changed`, `delta`, `written`, `snapshot` intrinsics
**WebUI:** `webButton`, `webToggle`, `webSlider`, `webCheckbox`, `webText`, `webNumber`, `webPulldown`, `webRadio`, `webTime`, `webPageLabel`, `webPage`, `webSendFile`, `webOn`, `webHandler`, `webArg`
**SML:** `smlGet`, `smlGetStr`, `smlGetV`, `smlWrite`, `smlRead`, `smlSetBaud`, `smlSetWStr`, `smlSetOptions`, `smlCopy`, `smlApplyPins`, `smlScripterLoad`
**mDNS:** `mdnsRegister`
**System:** `tasm_wifi`, `tasm_mqttcon`, `tasm_teleperiod`, `tasm_uptime`, `tasm_heap`, `tasm_pheap`, `tasm_maxblock`, `tasm_frag`, `tasm_power`, `tasm_dimmer`, `tasm_temp`, `tasm_hum`, `tasm_hour`, `tasm_minute`, `tasm_second`, `tasm_year`, `tasm_month`, `tasm_day`, `tasm_wday`, `tasm_cw`, `tasm_sunrise`, `tasm_sunset`, `tasm_time`
**HomeKit:** `hkSetCode`, `hkAdd`, `hkVar`, `hkReady`, `hkStart`, `hkReset`, `hkStop` + `HomeKitWrite(dev, var, val)` callback
**Matter (ESP32, `USE_MATTER_C`):** `matterReset`, `matterAdd`, `matterCluster`, `matterAttr`, `matterSet`, `matterGet`, `matterStart` + `MatterInvoke(ep, cluster, cmd)` callback — declare Matter endpoints (plug, light, sensors) from a script; the pure-C `matter_c` engine handles commissioning + the Interaction Model. Mutually exclusive with HomeKit (same build slot). See `examples/matter_plug.tc`, `matter_rgb.tc`
**Bluetooth LE (ESP32, `USE_TINYC_BLE`):** scan — `bleScan`, `bleScanStop`, `bleNext`, `bleMac`, `bleAddrType`, `bleRssi`, `bleName`, `bleMfg`; GATT client — `bleTarget`, `bleReadStart`, `bleWriteStart`, `bleDone`, `bleResult`. Built on the common-BLE driver (`USE_BLE_ESP32`, ≈+292 KB flash); non-blocking (poll in `TaskLoop`); auto-enables BLE (no `SetOption115`). See `examples/ble_scan.tc`
**USB host serial (ESP32-S3/S2, `USE_TINYC_USBSERIAL`):** `usbInit`, `usbState`, `usbOpen(baud)`, `usbAvailable`, `usbRead`, `usbWrite`, `usbClose`, `usbDeinit`, `usbInfo` — the ESP32 as USB **host** for an FT232R adapter: reaches the UART of a device whose FTDI is soldered in. Pump in `TaskLoop()`. See `examples/usb_variolab_tcp.tc`
**LED Strip:** `setPixels(array, len, offset)` — WS2812/NeoPixel strip; `rgbLed(gpio, 0xRRGGBB)` — single on-board WS2812
**I2S Audio:** `i2sBegin(bclk, lrclk, dout, rate)`, `i2sWrite(pcm, frames)`, `i2sStop` — raw PCM streaming (e.g. WAV playback with `fileReadPCM16`)
**DMX512 (ESP32 via RMT):** `dmxInit(gpio)`, `dmxWrite(channel, value)` — TX-only, hardware-clocked BREAK/MAB/250 kbaud 8N2, 16 slots default (`TC_DMX_SLOTS`), 30 s all-zero watchdog. No UART consumed
**Debug:** `print`, `dumpVM`

## Predefined Constants

**Colors (RGB565):** 16 colors available without `#define`: `BLACK`, `WHITE`, `RED`, `GREEN`, `BLUE`, `YELLOW`, `CYAN`, `MAGENTA`, `ORANGE`, `PURPLE`, `GREY`, `DARKGREY`, `LIGHTGREY`, `DARKGREEN`, `NAVY`, `MAROON`, `OLIVE`

**HomeKit Types:** `HK_TEMPERATURE`, `HK_HUMIDITY`, `HK_LIGHT_SENSOR`, `HK_BATTERY`, `HK_CONTACT`, `HK_SWITCH`, `HK_OUTLET`, `HK_LIGHT`

**File Modes:** `r` (read), `w` (write), `a` (append) — for `fileOpen()`

## Tasmota Commands

| Command | Description |
|---|---|
| `TinyC` | Show VM status (all slots) |
| `TinyCRun [s] [/f]` | Run slot s (default 0), optionally load /f first |
| `TinyCStop [s]` | Stop slot s (default 0) |
| `TinyCReset [s]` | Reset slot s (default 0) |
| `TinyCExec <n>` | Set instructions per tick (default 1000) |
| `TinyCInfo 0\|1` | Show/hide VM status rows on main page |
| `TinyCIde [url]` | Update the browser IDE from the repo (or a given URL) — downloads + atomically replaces `/tinyc_ide.html.gz`, no file manager needed (needs `USE_UFILESYS`) |
| `TinyCChkpt` | Show partition table (ESP32 only) |
| `TinyCChkpt p` | Auto-resize app partition to fit firmware, expand filesystem. **Warning: filesystem is formatted!** |
| `TinyCChkpt p <KB>` | Set app partition to specific size in KB |

REST API: `http://<ip>/tc_api?cmd=run`, `cmd=stop`, `cmd=status` (with `slot=` parameter)

File Download Server (port 82, ESP32): `http://<ip>:82/ufs/<filename>` — supports `@from_to` time-range filter

## VM Limits

| Resource | ESP8266 | ESP32 |
|---|---|---|
| Stack depth | 64 | 256 |
| Call frames | 8 | 32 |
| Globals | 64 | 512 |
| Constants | 64 | 1024 |
| Const data | 512 B | dynamic (DRAM, spills to PSRAM) |
| Code size | 4 KB | 128 KB (DRAM, spills to PSRAM) |
| Heap | 8 KB | 64 KB |
| Heap handles | 8 | 128 |

> **ESP8266 limitation:** The ESP8266 has very limited RAM (~40 KB free heap). TinyC works for simple scripts (sensor reading, MQTT, basic automation), but programs using heap arrays, WS2812 LED strips, or IR together with the Tasmota web UI will cause instability due to memory pressure. For anything beyond trivial scripts, use ESP32, ESP32-S3, or ESP32-C3.

## Examples

See [`examples/`](examples/) for 250+ complete working programs. **The full list, grouped, with a one-line explanation of each: [docs/EXAMPLES.md](docs/EXAMPLES.md).** Highlights:

> **Run one straight from the repo, without the IDE on the device:** every build
> (unless it is built with `TINYC_NO_REPO_IDE`) serves `/tcrepo` — a ~6.5 KB page that lists the repo's
> examples, pulls the compiler out of the repo into your browser
> (`tinyc_ide.html.gz`, gunzipped there), compiles, uploads the `.tcb` and starts
> the slot. Nothing but that page lives on the device, and it always compiles with
> whatever the repo currently ships. It has to be served *by the device*: a page on
> an https site cannot talk to a plain-http LAN device at all — browsers block that
> as mixed content before any CORS header is read.

> The `#include` building blocks (`sml_chart_common.tc`, `sml_descriptor.tc`,
> `modbus_lib.tc`, …) live in [`examples/common/`](examples/common/). They have no
> `main()` and are never loaded on their own — the compiler pulls them in by bare
> filename, so `#include "sml_chart_common.tc"` stays as it is. In the on-device IDE,
> load that folder once with **Incl**.

**I2C Sensors:**
- **bme280** / **bmp280** / **bmx280** — Bosch environmental sensors (temperature, humidity, pressure)
- **sht31** — Temperature/humidity (dual-bus scan, address claiming)
- **scd30** — CO2 sensor with auto-calibration
- **sgp30** — VOC/eCO2 air quality
- **sps30** — Particulate matter sensor
- **vl53l0x** — Laser time-of-flight distance (VLMode/VLBudget/VLStatus commands)
- **mlx90614** — Infrared non-contact thermometer
- **tcs34725** — RGB color sensor
- **veml6075** — UV index sensor
- **ltr308** — Ambient light sensor
- **ads1115** — 16-bit ADC
- **ccs811** — eCO2/TVOC
- **lcd_i2c** — HD44780 LCD with console commands

**Display:**
- **display_demo** — Sensor dashboard for ILI9488
- **sunton_display** / **guiton_display** — Sunton/Guition board demos
- **epaper29** — E-paper 2.9" driver
- **text_on_image** — Flicker-free text compositing on JPEG backgrounds
- **analog_clock** — Analog clock with date overlay
- **lcd_chart** / **live_chart** / **chart_types** — Various chart styles
- **touch_buttons** — GFX touch button/slider demo
- **multipage_demo** — Multi-page display navigation

**Protocols & Hardware:**
- **dmx_dimmer_panel** — DMX512 TX via RMT, `@getfreepins` pin pulldown + channel/value sliders
- **bresser** / **bresser_chart** — CC1101 868 MHz weather station receiver
- **onewire** — 1-Wire bus: DS18B20 + DS2406/DS2413/DS2408, GPIO and DS2480B modes
- **max31855** — SPI thermocouple reader
- **dysv17f** — DY-SV17F MP3 player (serial TX, console commands)
- **ld2410** — mmWave presence sensor
- **camera** / **webcam** / **webcam_tinyc** — ESP32 camera drivers
- **ble_scan** — BLE advertisement scanner + device-filter template (`USE_TINYC_BLE`)
- **sml_ebus** — Smart Meter Language / eBUS

**Smart meter (SML) — ottelo's family, one program per setup:**
- **sml_simple** — meter only, smallest program
- **sml_chart** — + charts and tables on their own page, feed-in switchable
- Meters with no export register (Bezugszähler): switch on the **Bezugszähler**
  option in any of these programs — the feed-in total is then integrated from
  negative power (`sml_export()`). The separate `sml_chart_bezug` is gone
  (25.09.2026).
- **sml_eco_shelly** / **sml_chart_eco_shelly** — + emulator for PV batteries:
  EcoTracker, Shelly Pro 3EM, Pro EM50 or EM Gen3
- **sml_ct002** / **sml_chart_ct002** — + Marstek CT002/CT003 emulator
- Modbus-TCP is built into every one of them. The emulator variants must run in
  **slot 0** — their HTTP endpoints are `webOn` handlers, and Tasmota hands those
  to slot 0. Docs: <https://ottelo9.github.io/tasmota-sml-script/>
- **The settings are SHARED across the family**, in `/tc_options.cfg` beside the
  programs. A `.pvs` is named after its `.tcb`, so swapping one program for
  another used to start from defaults — no meter, no pins, no language, and
  day/month/year totals measured from zero. The file is read once at start and
  written a second after a Save; keys a program has never heard of are carried
  through untouched, so running `sml_simple` for a while does not throw the
  emulator's settings away. Chart DATA stays in the `.pvs`, where it belongs to
  one program.
- **`webOn` handler numbers are family-wide, not per program.** Tasmota
  registers a `webOn` URL and never unregisters it, so after loading a different
  `.tcb` without a reboot the old binding still wins. One URL therefore keeps one
  number everywhere: 1, 2, 3, 5, 6 eco_shelly · 4 ct002 (`/ctreg`) · 7 `/pwr`.

**Energy & Automation:**
- **core2_energy** — M5Stack Core2 energy monitor with Shelly 3EM
- **ecotracker** — Energy tracking with daily counters
- **powerwall** — Tesla Powerwall API integration

**Web & Communication:**
- **web_buttons** / **web_handler** / **webui_demo** / **webcall_demo** — Custom web interfaces
- **homekit_demo** / **homekit_office** — Apple HomeKit integration
- **matter_plug** — Matter On/Off smart plug (relay) via the pure-C `matter_c` engine
- **matter_rgb** — Matter dual endpoint: On/Off plug + Extended Color Light on an on-board WS2812 (HSV→RGB)
- **udp** — Multicast data sharing between devices

**Basics:**
- **blink**, **callbacks**, **benchmark**, **fibonacci**, **sort**, **strings**, **file_io**, **sensor_read**, **editor**, **watch_demo**

## Smart meters, PV and EEBUS — pages from our contributors

**Smart meters and PV (SML) — ottelo.** Ready-made SML programs and images with detailed guides (EN/DE):
[overview](https://ottelo9.github.io/tasmota-sml-script/) · [SML](https://ottelo9.github.io/tasmota-sml-script/sml/) · [Marstek CT002](https://ottelo9.github.io/tasmota-sml-script/ct002/) ·
[EcoTracker / Shelly](https://ottelo9.github.io/tasmota-sml-script/eco_shelly/) · [DFRobot camera](https://ottelo9.github.io/tasmota-sml-script/cam_dfr1154/).
Programs: [tasmota-sml-script](https://github.com/ottelo9/tasmota-sml-script) — also selectable in the repository box of the
`/tc` page. Firmware images: [tasmota-sml-images](https://github.com/ottelo9/tasmota-sml-images).

**EEBUS (Steuerbox and SteuVE) — Andreas (meierchen006).** A Tasmota device as § 14a EnWG / § 9 EEG Steuerbox
(`xdrv_126`) or as controllable consumer / SteuVE (`xdrv_128`, with the TinyC script `steuve`) for a HEMS (home energy management system).
Ready-made ESP32-S3 + Ethernet (W5500) images: [release `testing`](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing), `tinyc32s3-eth-*`; setup guide
[`docs/EEBUS_ETHERNET.md`](docs/EEBUS_ETHERNET.md); SteuVE description
[`xdrv_128_eebus_steuve.md`](../../info/xdrv_128_eebus_steuve.md); **Test devices, not certified** — they exist to test EEBUS communication with a HEMS (home energy management system) and replace neither the grid
operator's Steuerbox nor a tested device under § 14a EnWG; discussion in the
[photovoltaikforum thread](https://www.photovoltaikforum.com/thread/263104-eebus-steuerbox-simulator-auf-tasmota-basis/).

## VS Code Support

Install the `vscode-tinyc` extension for `.tc` syntax highlighting with full TinyC keyword, builtin, and callback coloring. Copy or symlink to `~/.vscode/extensions/tinyc-1.0.0`.

## Reference

Full language specification: [TinyC_Reference.md](TinyC_Reference.md)
