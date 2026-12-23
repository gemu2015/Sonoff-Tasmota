# TinyC — AI Assistant Primer

**Read this file first when helping a user write `.tc` code.**
It's a compressed entry point; the deep language spec is
[`TinyC_Reference.md`](./TinyC_Reference.md) (~4,200 lines), and real code
examples live in [`examples/`](./examples/).

This document is maintained for AI assistants. It deliberately omits tutorials,
install steps and marketing — just the sharp edges, current idioms and what not
to do. Keep it under ~300 lines; index-style entries, detail elsewhere.

---

## 1. Mental model (read once)

TinyC is a C-subset compiled to bytecode that runs on a stack VM inside the
Tasmota firmware (driver `XDRV_124`). ESP32 supports up to 6 concurrent VM slots;
ESP8266 is a subset with tighter limits.

- `int main()` runs once in a FreeRTOS task; `delay()` blocks for real here.
- After `main()` returns (or halts), **globals and heap persist**.
- Tasmota then calls your **callbacks** (`EverySecond`, `Command`, `WebUI`, …)
  on its own schedule. Callbacks run synchronously with an instruction budget;
  **`delay()` in a callback is wrong** — use `TaskLoop()` or `spawnTask()`.
- Preprocessor: `#define` **plus conditional compilation** — `#if` / `#ifdef` / `#ifndef`
  / `#else` / `#endif` all work (e.g. `#define SEED 1` then `#if SEED ... #endif`). No
  pointers, no dynamic linking. Strings are `char[]` buffers you `strcpy`/`strcmp`/`strcat` by name.

## 2. Minimum working skeleton

```c
int counter = 0;

void EverySecond() {
    counter = counter + 1;
}

void Command(char cmd[]) {
    char resp[64];
    if (strcmp(cmd, "SHOW") == 0) {
        sprintf(resp, "counter=%d", counter);
        responseCmnd(resp);
    } else {
        responseCmnd("unknown");   // ← every branch must call responseCmnd
    }
}

int main() {
    addCommand("MY");              // registers "MYSHOW" console command
    return 0;
}
```

Anything that omits `responseCmnd()` on a `Command()` branch (including the
fallthrough `else`) causes Tasmota to emit `{"Command":"Error",...}` instead of
the intended response. This is the #1 mistake; always check.

---

## 3. Where things live

| Purpose | File |
|---|---|
| Language reference (types, operators, syntax, every built-in) | `TinyC_Reference.md` |
| Short examples by topic | `examples/*.tc` |
| `#include` building blocks (no `main()`, never loaded on their own) | `examples/common/*.tc` |
| IDE (browser-based compiler + flasher) | `tinyc_ide.html.gz` (served from device) |
| Batch build in the browser (Chrome/Edge, no Node) | `build.html` |
| Repo example → slot, no IDE on the device (on by default; `-DTINYC_NO_REPO_IDE` leaves it out) | `/tcrepo` ← `../include/xdrv_124_tinyc_repoide.h` |
| VM + syscall implementations (contributors only) | `../include/xdrv_124_tinyc_vm.h` |
| Driver glue: task, file, HTTP handlers | `../tasmota_xdrv_driver/xdrv_124_tinyc.ino` |

For users, everything happens in the IDE. `.tc` → compile → `.tcb` → upload →
`TinyCRun /file.tcb` in the console. Autoexec: write filename to `/tinyc.cfg`;
clear with `UfsDelete /tinyc.cfg`.

---

## 4. Current feature baseline (as of 2026-04)

Things that changed recently and invalidate older examples or forum advice:

- **Neural networks on the S3** (`-DUSE_TINYC_ESPDL`, +759 KB flash). ESP-DL's
  inference core is vendored as a PlatformIO library, NOT as an IDF component —
  Tasmota links a precompiled arduino-esp32, so `idf_component.yml` does nothing
  in a PIO build. Models are runtime FILES, never linked in. `camControl(21)`
  detects, `camControl(22)` reads the result. ⚠️ ~470 ms per run, so call it
  from `TaskLoop()`, never `EverySecond()`; the idiom is cheap motion detection
  as the trigger and the net as the confirmation. See TinyC_Reference.md
  "Person detection" and `lib/libesp32_dl/README.md`.

- **⚠️ A packed array passed to a differently-typed array PARAMETER is the
  quietest bug in this language.** The packing rides on the reference, so every
  string syscall inside the callee still reads it right — but a direct `dst[i]`
  compiles from the PARAMETER's declared type and walks the storage with the
  wrong stride: reads land on every 4th byte, writes clobber three neighbours.
  Two shipped helpers in `ct002_common.tc` had exactly this (`ctTok`,
  `ctUrlMail` — `char[]` params fed `byte[]` by every caller) and showed nothing
  but occasional wrong characters. The compiler now WARNS on the mismatch; when
  you convert an array to `byte[]`/`int16[]`, convert the parameters it flows
  into in the same commit.
- **Packed 16-bit arrays** (ABI 27) — `int16[]` / `uint16[]` store two elements
  per int32 slot, i.e. `(n+1)/2` slots. Aliases: `int16_t`/`short`,
  `uint16_t`/`ushort`. The middle option between `int[]` and `byte[]`: half the
  RAM of an `int[]` at the FULL resolution of a reading, so unlike `byte[]` it
  needs no `WebChartQ()` scale/offset to be meaningful. A 1441-sample ring is
  2.8 KB against 5.6 KB (float) or 1.4 KB (byte). Works everywhere an `int[]`
  does: local, global, heap, struct field, function parameter, `persist`.
  `WebChart` and `sortArray` read them directly; the STRING family deliberately
  does not — 16 bit is a numeric type, use `byte[]` for text.
  ⚠️ A **scalar** `int16 x;` is a full slot doing 32-bit arithmetic (like a
  scalar `char` always has); the packing belongs to the ARRAY. `sizeof(int16)`
  is 1, in slots. Needs firmware ABI 27, stamped automatically.
  See `docs/INT16_ARRAYS.md`, `examples/int16_array_suite.tc`.

- **`bcall("name", buf, len)` syscall** — invoke native functions exported
  by a `MODULE_TYPE_BLIB` binary library plugin. Phase-1 ABI is locked to
  `(BUF, INT) → INT` — matches the CRC primitives in the first reference
  blib (`xblib_01_crc.cpp`: `mb_crc16` / `crc32` / `crc8_dallas`). The
  blib is uploaded as a relocatable `.bin` to the device's plugin
  partition and `iniz`'d once; from then on the names are callable from
  any TinyC slot at full native speed (no per-blib firmware glue).
  String literal name → `constArgs[0]`; runtime char[] buffer → `strArgs[1]`.
  Sim stub returns `-1` so standalone-IDE runs don't crash. See
  `examples/blib_crc_demo.tc` for a working three-CRC demo.
  Use it for: tight inner loops (CRC, FFT, DSP), crypto we don't already
  wrap, codec primitives, large LUTs that don't belong in script bytecode.
  Don't use it for: anything that talks to Tasmota lifecycle (`Command`,
  `WebUI`, `OnMqttData`, `persist`, `watch`/`share`) or that you'd want
  to iterate without a flash cycle. Phase-1 dispatcher is in
  `xdrv_124_tinyc_vm.h`; widening to other arg shapes (float, multi-arg,
  `TC_ARG_REF` out-params) is a small surgical patch when the next blib
  needs them.
- **String ops** (1.5.0) — 7 new built-ins for in-place char[] manipulation
  with literal-needle args:
    `int n = strReplace(buf, "old", "new")` — find/replace all, returns count
    `if (strStartsWith(buf, "MBUS"))` / `strEndsWith(buf, ".tcb")` /
    `strContains(buf, "<error>")` — 1/0 prefix/suffix/substring tests
    `strToUpper(buf)` / `strToLower(buf)` — in-place ASCII case
    `int n = strTrim(buf)` — in-place whitespace strip, returns new length
  All literal-needle (string-literal arg). Runtime-needle variants
  intentionally not in v1 — uncommon in practice. See
  `examples/test_strings_v15.tc`.
- **Reference parameters** (1.4.3) — `void swap(int& a, int& b)` declares
  scalar pass-by-reference params (int, float, char). Callee reads/writes
  through the ref, mutations visible to the caller. Multi-out
  (`void parse(int x, int& lo, int& hi)`), in-place compound (`n += 5` on
  a ref param), and globals-as-ref-args all work. Caller arg must be a
  plain Identifier of a local or global; array elements / struct fields
  / heap-arrays yield a clear compile error. **Zero new VM opcodes** —
  reuses ADDR_LOCAL/ADDR_GLOBAL + LOAD_REF_ARR/STORE_REF_ARR (already in
  the VM for `int arr[]` array refs); scalar refs are "array refs always
  at index 0". See `examples/test_refparams_v1.tc`.
- **Function pointers** (1.4.1, struct fields in 1.4.2) —
  `typedef int (*cmp_fn)(int, int);` declares a fn-ptr type;
  `cmp_fn fn;` is a variable; `fn = my_function;` assigns the bare
  function name (no `&`); `fn(a, b)` calls indirectly. Works for locals,
  globals, function parameters, **and struct fields** — `cmds[i].handler(args)`
  routes through `OP_CALL_INDIRECT 0x56` cleanly. The dispatch-table-as-array-of-
  struct pattern works fully. Out of scope: inline `void (*p)(int)` without
  typedef, fn-ptr comparison `==/!=`, returning fn-ptrs from functions. See
  `examples/test_fnptrs_v1.tc` and `test_fnptrs_v2.tc`.
- **Structs by value** (1.4.0) — `struct Tag { int x; float y; char name[16]; }`
  defines a record type. Field access via `.` (`p.x`, `s.label`, `r.tl.x` for
  nested), positional initializer (`Point p = {1, 2}`), array of struct
  (`WriteLog wlog[16]`), whole-struct assignment (`b = a` between matching
  tags) including array↔var both directions, struct as function parameter
  (by value, the callee gets a copy), struct as return value, `sizeof(Tag)`
  returns slot count at compile time. Uses existing 1D-array opcodes — VM
  unchanged. Heap-promotion follows existing rules: structs of ≤16 slots
  stack, arrays of struct >16 total slots auto-heap. Char-array field
  patterns work: `strcpy(s.label, "x")`, `sprintf(buf, "%s", s.label)`,
  `strcat`, `strcmp`. Nested struct field offsets correctly count inner
  struct slots (no off-by-N). Persist'd struct globals work but the v1 hash
  doesn't include field-name lists — silently reordering fields within a
  struct decl after persist data exists won't invalidate `.pvs`. Workaround:
  add+remove a field (which DOES invalidate) or delete `.pvs` manually.
  Out of v1: self-referential structs (needs pointers), 2D-array fields,
  struct equality `a==b`, designated initializers, function-pointer fields.
- **2D arrays** (1.3.38) — `char buf[N][M]`, `int grid[R][C]`, `float coef[R][C]`.
  Element access `arr[i][j]`, write `arr[i][j] = …`, row passing `func(arr[i])`
  to 1D array params, `strcpy/strcat/strcmp` on rows, `sprintf("%s", arr[i])`
  for 2D char. Pure compiler change — VM unchanged (flattens to existing
  1D heap-array opcodes via `i*cols + j`; row refs use `ADDR_HEAP_OFF`).
  Row passing requires heap storage (auto-promoted at >16 total elements,
  so any practical 2D qualifies). 3D+ not supported. Initialisers for 2D
  literals (`int m[2][3] = {{1,2,3},{4,5,6}}`) not accepted yet — initialise
  in `main()` instead.
- **Race-free autoexec start** (1.3.36) — autoexec slot main() now spawns
  on a FUNC_LOOP iteration once `TasmotaGlobal.uptime ≥ 3 s` (override:
  `-DTC_AUTOEXEC_MIN_UPTIME=N`). Previously main() spawned during FUNC_INIT
  and raced Tasmota's own driver init + Wi-Fi/RF coex bring-up — `serialBegin`
  there would silently fail to receive bytes. With the deferral, **plain
  `serialBegin` in `main()` works with no delay**, the same as in any
  in-tree Tasmota driver. Removes the historical `delay(15000)` workaround.
  An optional `BootInit()` callback also exists (fires after main returns)
  for users who prefer to keep main lean — but it's no longer needed for
  correctness.
- **Variadic `sprintf`** — `sprintf(buf, "x=%d t=%.1f s=%s", x, t, name)` works
  (compiler splits the format at compile time). Do **not** copy the older
  `sprintfInt + strcat` chaining idiom into new code.
- **`char name[] = "literal"`** — size auto-inferred from the literal; no
  explicit size, no separate `strcpy` init. Older examples use
  `char name[32]; strcpy(name, "...");` — that still works but isn't needed.
- **`persist`** — layout auto-resets on flash rebuild (v2 `.pvs` format,
  FNV-1a hash). Users no longer need `UfsDelete /*.pvs` after adding/removing
  persist vars. If advice says they do, it's stale.
  - ⚠️ **"auto-resets" means ALL persist values revert to declaration
    defaults, not just the changed ones.** Adding/removing/reordering ANY
    `persist` variable invalidates the *entire* `.pvs` (the FNV-1a hash is
    over the whole layout). On next boot every persisted value — IPs,
    calibration, months of accumulated stats — is back to its code default.
    Treat any persist-layout change as a **full-restore event**: back up
    `.pvs` / all relevant settings (Tasmota config backup) *before* the
    flash. The graceful no-`UfsDelete` behaviour is about not corrupting,
    not about preserving old values.
- **`spawnTask("Name")` / `killTask` / `taskRunning`** — user-defined functions
  can run as dedicated FreeRTOS tasks (ESP32, max 4). Task name must be a
  string literal matching a user function in the same `.tc`.
- **Canvas API** (`imgCreate` / `imgBeginDraw` / `imgEndDraw`) — offscreen
  RGB565 buffer in PSRAM; all `dsp*` primitives redirect to the canvas when
  active. See `examples/voltmeter.tc`.
- **`delay()` inside the mini-scripter** `>F`/`>S` sections is supported
  with a 1 s cap — different subsystem, not relevant to most users.
- **Cross-VM `share*` API** — `shareSetInt/GetInt/SetFloat/GetFloat/SetStr/GetStr/Has/Delete`
  let multiple TinyC slots share named scalars/strings (driver-global table,
  mutex-protected). Use this when a single program outgrows
  `TC_MAX_PROGRAM` (128 KB) and needs to be split across two slots without
  going through MQTT or the filesystem. Keys are short string literals;
  missing-key reads return `0` / `0.0` / `""`. Caps: 32 keys, 16 char key,
  64 char string value (override via `TC_SHARE_*` defines).
  - **`TC_SHARE_MAX` is a global cap across ALL slots combined**, not
    per-slot. In multi-slot setups (4-6 slots × 5-10 shares each) the
    default 32 is reached fast. As of 1.6.6 a full table no longer fails
    silently: each rejected `shareSet*` logs at INFO
    `TCC: shareSetInt("key")=val failed — table full (N/32). Raise
    TC_SHARE_MAX in user_config_override.h.` (one line per failing call).
    From outside, a silently-capped share looks like `shareGetInt("key")`
    constantly returning `0`. Workaround: `#define TC_SHARE_MAX 48` in
    `user_config_override.h` + rebuild. DRAM cost per added slot ≈
    `1 + TC_SHARE_STR_LEN` bytes.
- **PSRAM-backed bytecode** — `.tcb` and the constant string pool are
  allocated in internal DRAM first; on OOM they automatically spill to
  PSRAM (ESP32 only). Small programs stay fast; very large ones still load.
  `TC_MAX_PROGRAM` raised from 64 KB → 128 KB.
- **Symmetric crypto syscalls** — `aesEcb` (AES-128-ECB single block, in-place),
  `aesCbc` (AES-128-CBC, key+iv 16 B, len multiple of 16), `hmacSha256`,
  `sha256`, `hex2bin` / `bin2hex`. ESP32-only via mbedtls (no extra flash
  cost — already linked for HTTPS / MQTT-TLS); ESP8266 stubs return 0. All
  operate in-place on TinyC `char[]` buffers (1 byte per int32 slot).
  Motivating use case: Tuya v3.3 local protocol → `examples/pool_pump.tc`.
  Limits: AES-CBC stack-allocates ≤ 4 KB; HMAC/SHA bounded at 1024 B key /
  4 KB data per call. AES-GCM / ECDH not exposed yet (Tuya v3.4 needs both).
- **Watch + webButton/webSlider works end-to-end** — historically broken:
  `watch int x; webSlider(x, ...);` updated `x` on slider drag but
  `written(x)` stayed false because the URL handler raw-wrote `globals[idx]`,
  bypassing `STORE_WATCH`. Fixed: VM scans bytecode at load for
  `STORE_WATCH` opcodes, builds `watch_indices[]`; `?sv=N_V` (and any
  future out-of-band bridge) goes through `tc_global_write_with_watch()`
  which mirrors the shadow + written-flag updates. So the natural pattern
  `if (written(slider_var)) { dispatch(); snapshot(slider_var); }` now fires
  correctly. `TC_MAX_WATCH = 16` watched globals per VM slot.

- **`webButton` is a momentary action button, not a toggle** — it no
  longer appends `: ON`/`: OFF` to the label (that suffix was confusing
  for the dominant "do something" use case). On click it still pulses
  the bound var (toggle scripts keep working) and briefly shows a
  confirmation on the button itself for ~2.5 s, then reverts. Opt into
  custom confirmation text with an `"Idle|Active"` label:
  `webButton(do_init, "Zaehler initialisieren|initialisiert")`. No `|`
  → generic `✓`. The `|` split is purely server-side rendering — no API
  / compiler change, fully backward compatible (no existing label uses
  `|`). True-toggle UIs that need a visible ON/OFF state should show it
  via a separate `webText`/label — or use `webToggle` (below).
- **`webToggle(var, "Label")` — latching on/off button** (syscall 394).
  The stateful counterpart to the now-momentary `webButton`: a
  full-width button that is **green when the bound var != 0, grey when
  0**, no ON/OFF text suffix. Click flips the var 0↔1. Use this for
  lights, pump-enable, mode switches — anything where the user must see
  current state at a glance. Optional per-state label/emoji via an
  `"On text|Off text"` label: `webToggle(light, "💡 An|🌙 Aus")` shows
  "💡 An" (green) when on, "🌙 Aus" (grey) when off. No `|` → same text
  both states, colour only. `webCheckbox` still exists for a classic
  checkbox; `webToggle` is the button-styled equivalent that matches the
  push-button aesthetic.

- **BLE "SPP" — a persistent GATT client** (2026-08-05, `bleSppTarget`/`bleSppConnect`/
  `bleSppState`/`bleSppSub`/`bleSppAvailable`/`bleSppRead`/`bleSppWrite`/`bleSppClose`,
  plus `bleGattDump` for discovery). The existing GATT client (`bleTarget`/`bleReadStart`/
  `bleWriteStart`/`bleDone`/`bleResult`) connects, does exactly one read/write/notify-wait,
  and **disconnects** — confirmed by reading `BLETaskRunTaskDoneOperation()` in
  `xdrv_79_esp32_ble.ino`, which calls `pClient->disconnect()` unconditionally after every
  operation. Correct for a device that wakes, reports, and sleeps (a scale); wrong for a
  continuous stream — a BlueRadios/Nordic-UART-style peripheral would lose the link before
  a second sample could ever notify. `bleSpp*` is a second, independent `NimBLEClient` with
  its own notify ring buffer, added entirely in the TinyC-owned `xdrv_79_tinyc_ble_glue.ino`
  — it never touches the existing op queue, so the scale/MI32/EQ3 consumers are unaffected.
  It also takes service/characteristic UUIDs as **string literals** (16-bit `"180a"` or full
  128-bit), unlike the one-shot family's int16-only `svc16`/`chr16` — a proprietary
  UART-style service is essentially always 128-bit, which int16 cannot address at all.
  `bleGattDump(macbuf, addrtype, outbuf)` is the one-shot companion: connect, list every
  service+characteristic+property (R/W/w/N/I) as text, disconnect — run this FIRST against
  an unknown device, there is no datasheet lookup for a proprietary UUID.
  ⭐ **Verified on real hardware** (2026-08-05, `.39`) against a BlueRadios dual module: connect
  → `bleSppSub(BRSP_TX)` → `bleSppWrite(BRSP_MODE, 1)` → `bleSppWrite(BRSP_RX, "VS\r")` → the
  device's answer arrived as 48 bytes in four notification chunks, and `bleSppState()` still
  returned 1 afterwards. A second simultaneous NimBLE connection alongside `BLE_ESP32`'s own
  background scan caused no trouble (if it ever does, raise `CONFIG_BT_NIMBLE_MAX_CONNECTIONS`).
  ⚠️ **Connecting needs a far better link than scanning.** A peer heard at −88…−94 dBm refused
  every connect; the one at −63 dBm worked first try. Both report a reason now via
  `getLastError()` (rc=13 `BLE_HS_ETIMEOUT` = peer never answered). Probe an unknown device
  with `ble_gatt_explore.tc` first — a proprietary UUID has no datasheet lookup. ABI 20.

The VM-limits table in `TinyC_Reference.md` / `_DE.md` was audited cell by cell
against the source in 1.6.60 and now matches it — treat it as current, not as
the historically understated version. What moved: ESP32 heap 32 KB → **64 KB**
(`TC_MAX_HEAP`, 16384 slots × 4 B, overridable in `user_config_override.h`),
heap handles 32 → **128**, globals 256 → **512**, ESP8266 constant pool 32 →
**64**. Two rows were wrong in kind, not just in value: the single "instruction
limit 1M" is really `TC_CALLBACK_MAX_INSTR` per callback (20k/200k) plus
`TC_INSTR_PER_TICK` slicing for `main()` (500/1000, `TinyCExec <n>`), and "GPIO
pins 40" is `MAX_GPIO_PIN` from Tasmota's template and therefore per chip
(C3 22, C6 31, S3 49, P4 55, classic ESP32 40, ESP8266 18).

- **Firmware flash footprint of the TinyC subsystem ≈ 196 KB** (hand-measured
  on `tinyc32-4M`, 1.6.8). This is the *whole* `xdrv_124` driver (VM + ~70
  syscalls + web widgets + browser-IDE serving + HW/HomeKit/camera bridges),
  NOT the bare interpreter loop — the old README "~12 KB" claim was the
  interpreter only and was corrected. On the 4 MB ESP32 (`app1856k`, 1856 KB
  ceiling) TinyC is the single largest optional subsystem, bigger than
  HomeKit (≈152 KB). Consequence: **HomeKit ships only in S3/16 MB builds**;
  4 MB envs force-drop `-DTINYC_HOMEKIT`. `USE_TINYC` is currently *not*
  cleanly removable (unguarded couplings in xdrv_55_touch — fixed — and
  xdrv_01_2_webserver_esp32_mail `WcGetPicstore` — open). See
  `TinyC_Custom_Builds.md` → Flash Budget for the full measured table.

---

## 5. Callbacks — recognised names only

Define a function with one of these exact names and Tasmota will call it —
no registration needed. Full table in `TinyC_Reference.md §Callback Functions`.

Common:
`EveryLoop`, `Every50ms`, `Every100ms`, `EverySecond` — periodic ticks.
`BootInit` — optional convenience callback, fires once after main() returns. Since 1.3.36 the runtime defers autoexec spawn until Tasmota is fully up, so plain `serialBegin` in `main()` works race-free — `BootInit` is not required for correctness, just a place to put hardware init separately from main if you prefer that style. For "WiFi got an IP" semantics use `OnWifiConnect` / `OnInit`.
`Command(char cmd[])` — custom console command; requires `addCommand("PFX")` in `main`.
`JsonCall` — append to MQTT telemetry (use `responseAppend`).
`WebUI`, `WebCall`, `WebPage`, `WebOn` — custom web UI / REST endpoints.
`TaskLoop` — background loop in own task; `delay()` works here.
`OnMqttConnect`, `OnMqttData(topic, payload)` — MQTT.
`TouchButton(btn, val)`, `HomeKitWrite(dev, var, val)` — UI / HomeKit events.
`OnExit`, `CleanUp` — teardown.

Rule of thumb: **ticks don't `delay()`**. If you need to wait, set state in
a tick and act on it next tick, or use `spawnTask`.

---

## 6. Syscall index by domain

One-liner per group — full signatures in `TinyC_Reference.md §Built-in Functions`.

| Domain | Key calls |
|---|---|
| Zeichenketten nebeneinander | ⭐ `"a" "b"` wird verschmolzen, wie in C — im LEXER, gilt also auch in `char g[] = "a" "b"`. Damit passen lange `sprintf`-Formate und die `{s}…{m}…{e}`-Zeilen von `WebCall()` in lesbare Zeilen. ⚠️ Vorher brach der Parser mit `Expected RPAREN but got STRING_LITERAL` ab, und zwar an der ZWEITEN Zeichenkette — eine Zeile neben der Ursache. Wer aus C kommt, tappt da zuverlässig hinein (gemu 12.09.2026). |
| Output | `addLog("fmt %d %s", a, b)` (variadic), `sprintf`, `responseCmnd`, `responseAppend`, `webSend` |
| WebUI kopflos nachsehen | ⭐ **`curl 'http://<ip>/?m=1'`** liefert genau den Block, den die Hauptseite selbst pollt — also das, was `WebCall()` per `webSend` erzeugt hat, samt `{s}…{m}…{e}`-Zeilen unter einem `slot N`-Rahmen. ⚠️ NICHT `/sn`, nicht `/ay`, nicht `/status` — die gibt es nicht bzw. sie zeigen etwas anderes, und der Irrtum kostet jedes Mal mehrere Versuche. Die Adresse steht im Seitenquelltext selbst (`x.open('GET','.?m=1'`), wenn sie sich je ändert. |
| GPIO | `pinMode`, `digitalRead`, `digitalWrite`, `analogRead`, `dacWrite` |
| Time | `millis`, `delay`, `timeStamp(buf)` (local `"YYYY-MM-DDTHH:MM:SS"` — read HH at buf[11..12], MM at buf[14..15]), `timeToSecs`, `secsToTime`, `utcSecs`. NB: there is no `tasm_hour()` builtin; `atoi(buf+N)` is rejected (string fns need a plain array var) — index chars instead |
| Timers | `timerSet`, `timerCancel` (software) |
| Serial | `serialBegin(rx, tx, baud, cfg, buf)` returns slot 0..2; `serialRead(slot)`, `serialWrite(slot, str)`, `serialAvailable(slot)` (multi-port API; slot is first arg). ⭐ **`serialReadArray(slot, arr, n)` reads a whole BLOCK in one syscall** — `serialRead()` costs one syscall per byte, measured at 95,969/s on an ESP32-S3, i.e. a quarter of the VM just to fetch 230,400 baud. `arr` may be `int[]` or `byte[]`. ⚠️ `serialWriteBytes()` wrote NOTHING for `len > 256` until 2026-09-13 — silently; it now chunks. |
| I²C | `i2cRead8`, `i2cWrite8`, `i2cReadBuf`, `i2cWriteBuf`, `i2cScan` |
| SPI | `spiInit`, `spiTransfer`, `spiSetCs` |
| 1-Wire | `owReset`, `owRead`, `owWrite`, `owSearch` |
| Files | `fileOpen`, `fileRead`, `fileWrite`, `fileClose`, `fileDelete`, `fileRename`, `fileSize`, `fileReadBin`/`fileWriteBin`. Prefixes `/ffs/` flash, `/sdfs/` SD, **`/usb/` USB stick** (needs the USB host driver, `docs/USB_HOST.md`). ⚠️ `fileSize`/`fileMkdir`/`fileRmdir`/`fileRename` take string LITERALS only (compile error for a `char[]`): measure with `fileSeek(h,0,2)`+`fileTell(h)`, make folders with `tasmCmd("UfsMkdir …")`. ⚠️ `webSendFile("/x.html")` wants NO prefix. |
| HTTP | `httpGet`, `httpPost`, `httpHeader` |
| FTP | One session per device: `ftpOpen(host, user, pw)` / `ftpClose()`; then `ftpPut(remote, local, mode)` (file), `ftpPutStr(remote, data, mode)` (char[]), `mode` 0 = replace, 1 = APPEND; `ftpGet(remote, local)`, `ftpGetStr(remote, buf)`, `ftpList(dir, buf)` (names, one per line, returns count), `ftpSize`, `ftpDelete`, `ftpMkdir`, `ftpRename(from, to)`. Returns bytes/0 or -1…-10 (-10 = no session). Blocking: call from `main()` or `TaskLoop()`, never from `EverySecond` (mutex held for the whole transfer) and not from a `spawnTask` worker when the data lives in a `char[]` (own VM, own heap). Fritzbox: FTP enabled under Heimnetz → Speicher, internal storage `/FRITZ/mediabox/…`, use the box's IP (name → IPv6 → PASV refused; EPSV fallback exists), the DLNA media server is read-only |
| ESP-NOW (ESP32 family, `USE_TINYC_ESPNOW`) | `espnowBegin(channel)` (0 = keep the channel of a connected WiFi), `espnowKey(key16)`, `espnowPeer(mac)`, `espnowSend(mac, data, len)` (1 = the peer ACKed, waits up to 100 ms), `espnowAvailable()`, `espnowRecv(mac_out, data_out, max)`, `espnowRssi()`, `espnowEnd()`. Connectionless 250-byte packets by MAC, no router: a battery node with `WiFi 0` + `deepSleepGpio` wakes, sends once, sleeps (~50 ms awake). ⚠️ ESP-NOW rides on the WiFi channel: a node that does not connect must be told the receiver's channel (fix it in the router). ⚠️ Autostart waits 3 s before `main()` by default: build a node with `-DTC_AUTOEXEC_MIN_UPTIME=0`. Not together with WizMote / TasMesh. Examples `espnow_*.tc`. |
| Hardware pulse counter (ESP32 with PCNT, `USE_TINYC_PCNT`) | `pcntBegin(unit, pinA, pinB, filter_ns)` (`pinB < 0` one channel, else quadrature x4; spikes shorter than `filter_ns` are ignored, hardware limit about 12 us), `pcntRead(unit)` (32 bit), `pcntClear(unit)`, `pcntEnd(unit)`. The pins must be FREE in Tasmota (`Gpio34 0`, not Counter1). ABI 35. | `xdrv_124_tinyc_pcnt.h` |
| TCP | `tcpConnect`, `tcpRead`, `tcpWrite`, `tcpAvailable`, `tcpSelect` (slot 0..3); tuning: `tcpKeepalive`, `tcpNoDelay`, `tcpTransact`, `tcpDisconnectReason` |
| UDP (Scripter globalvars) | `udpSend(name, val)`, `udpRecv(name)`, `udpReady(name)`, `udpRecvArray(name, arr, max)`. ⚠️ "Some `global` values never arrive" → console **`TinyCUdp`** first: per name `rx`/`inj` + totals. Since 2026-09-23 the ESP32 receives over a plain lwIP socket: on a P4 (core 3.3.8, Ethernet+WiFi) the NetworkUDP socket built at boot sat at 4 of ~1400 datagrams per 30 s until rebuilt; rebuilt fresh it managed ~80 % of the plain socket (`TinyCUdp 1`/`0` switches for A/B). Root cause of the boot state still open — slot count proved irrelevant. A slot on the SAME device does not receive its own broadcast (use `shareSetFloat`). |
| UDP (general) | `udp(N, args…)` dispatcher: 0=open, 1=read, 2=reply, 3=send-to-url, 9=join-mcast, 10=igmp-leave, etc. (see Reference.md §General-Purpose UDP) |
| MQTT | `mqttSubscribe`, `mqttUnsubscribe`, `mqttPublish` (literals, runtime char[], optional log level — 0 = silent). ⚠️ NO `USE_MQTT` guard — that define died in Tasmota 3.1.13 (2017) and gating on it removed MQTT from every build |
| mDNS | `mdnsAdvertise` |
| Display | `dspText`, `dspPixel`, `dspLine`, `dspRect`, `dspCircle`, `dspColor`, `dspUpdate` (e-paper only) |
| Image bridge | `dspLoadImageFromCam(cam) → img_slot`, `dspImgTextBurn(slot, x, y, color, w, align, text)`, `dspImageToCam(img, cam, quality)` |
| Canvas | `imgCreate`, `imgBeginDraw`, `imgEndDraw`, `imgClear`, `imgBlit`, `imgFlush`, `dspPushImageRect` |
| TinyUI widgets | `uiTheme`, `uiScreen`, `uiClearScreen`, `uiLabel`, `uiLabelSet`, `uiProgress`, `uiProgressSet`, `uiGauge`, `uiCheckbox`, `uiButton`, `uiIcon` |
| WebChart (Google) | `WebChart`, `WebChartSize`, `WebChartTimeBase`, `WebChartJS`. ⚠️ `ymin`/`ymax` are runtime floats and all-or-nothing (`ymin >= ymax` = auto-scale) — for "start at zero, top automatic" use `WebChartJS("o.vAxis.viewWindow={min:0}")` after the `WebChart()`. ⚠️ `WebChartSize` is ONE setting per page render, not per script: it carries from slot to slot in slot order, so a script that omits it inherits the previous slot's width instead of the default. Call it explicitly (width `0` = full container width) in every chart script. Since 1.6.54 the default is full width × 300 px (was a fixed 960 px, wider than a phone viewport). Do NOT wrap chart blocks in `margin-left:-30px` any more — that old centering trick was for fixed widths and now pushes the chart off the left edge. |
| Web raw HTTP | `webRawMode`, `webRawWrite`, `webKeepAlive` (for clients that expect specific headers / persistent sockets — EcoTracker, Jackery, etc.) |
| Audio | `i2sBegin`, `i2sWrite`, `i2sStop`, `fileReadPCM16` |
| Camera | `camControl(sel, p1, p2)` (multiplexed: 0=init, 10=capture, 11=save-to-file, 12=free, 13=deinit, …) |
| SML | `smlGet`, `smlGetStr`, `smlWrite`, `smlRead`, `smlSetOpt`, `smlApplyPins`, `smlScripterLoad` |
| Sensor JSON | `sensorGet("ENERGY#Power")` parses live Tasmota SensorJSON |
| WS2812 LEDs | `setPixels(arr, count, pin)` |
| HomeKit | `hkAdd`, `hkVar`, `hkReady`, `hkStart`, `hkInit`, `hkStop`, `hkReset`, `hkSetCode`, `HomeKitWrite` callback |
| Tasks (ESP32) | `spawnTask("Name"[, stackKB])`, `killTask`, `taskRunning` |
| Crypto (ESP32) | `aesEcb` (AES-128-ECB, 1 block), `aesCbc`, `hmacSha256`, `sha256`, `hex2bin` / `bin2hex` |
| Bluetooth Classic / SPP (**original ESP32 only**, `USE_TINYC_SPP`) | `sppInit`, `sppConnect(addr, channel)`, `sppState` (3=open, 4=last connect failed), `sppAvailable`, `sppRead`, `sppWrite`, `sppClose`, **`sppDeinit`** (gives ~48 KB back), `sppScan`. A serial link to any Classic device; the protocol lives in the SCRIPT. ⚠️ `TaskLoop()` only — a `spawnTask` worker has no arrays. ⚠️ Tear the stack down between reads, or the next slot restart fails with a misleading "Stack overflow". S3/C3/C6/P4 are BLE-only. |
| BLE raw advertising / broadcast (ESP32/S3/C3/C6, `USE_TINYC_BLE`, ABI 36) | `bleAdvRaw(addr6, data, len, ms)` broadcasts up to 31 B of raw AD as an `ADV_NONCONN_IND` from a random address for `ms` ms (0 = stop), `bleAdvBusy()` 1 while on air. ⚠️ needs `BLEMode 1` (the default continuous scan refuses the address change, `rc=524`) + `SetOption115 1`. Sequence packets via `Every50ms()`+`bleAdvBusy()`. Example `ble_lamp_replay.tc` replays two HF1630E ceiling-lamp remotes (lamp ignores the rolling counter; each remote bound to its own lamp). |
| BLE "SPP" — persistent GATT connection (ESP32/S3/C3/C6, `USE_TINYC_BLE`) | `bleSppTarget(macbuf, addrtype, "svc-uuid")`, `bleSppConnect()` (BLOCKS, `TaskLoop()` only), `bleSppState()`, `bleSppSub("notify-uuid")`, `bleSppAvailable()`, `bleSppRead(buf, max)`, `bleSppWrite("chr-uuid", buf, len)` (keeps the link up), `bleSppClose()`, `bleGattDump(macbuf, addrtype, outbuf)` (one-shot: list every service+characteristic+property — run this FIRST, proprietary UUIDs have no datasheet lookup). Unlike `bleTarget`/`bleReadStart`/`bleWriteStart` (one connect→op→disconnect cycle per call, fine for a scale that wakes and sleeps), this stays connected for a continuous stream — the case a BlueRadios/Nordic-UART-style peripheral needs. UUIDs are string literals (16-bit or full 128-bit); the one-shot family's `svc16`/`chr16` are int16-only and cannot reach a proprietary 128-bit service at all. ⭐ Verified 2026-08-05 against a BlueRadios (BRSP) module: connect → subscribe → set data mode → write `"VS\r"` → reply in 4 chunks, link still up afterwards. ⚠️ Connecting needs a far stronger link than scanning: −88 dBm refused every attempt, −63 dBm worked first try. Probe an unknown device with `bleGattDump` first. |
| USB-Host seriell — FTDI am OTG-Buchse (**S3/S2 only**, `USE_TINYC_USBSERIAL`) | `usbInit()` (1 = Host laeuft), `usbState()` (0=aus 1=bereit 2=FTDI erkannt 3=offen 4=Fehler), `usbOpen(baud)`, `usbAvailable()`, `usbRead(buf, max)`, `usbWrite(buf, n)`, `usbClose()`, `usbDeinit()` (Stapel ab, RAM zurueck), `usbInfo(sel)` (0=vid 1=pid 2=rx 3=tx 4=verlorene Bytes). Der ESP32 ist hier der HOST: ein Geraet mit fest eingebautem FTDI (VarioLab!), an dessen UART man sonst nicht herankommt, wird zur seriellen Schnittstelle. Nur FT232R/FT232RL (0403:6001) — FTDI ist herstellerspezifisch, nicht CDC. ⚠️ **Jedes IN-Paket des FTDI beginnt mit ZWEI Statusbytes** (Modem + Leitung), die der Treiber abschneidet — wer selbst am Treiber baut, vergisst das und bekommt alle 62 Byte zwei Muellbytes ins Protokoll. ⚠️ Der Host muss VBUS liefern; meldet sich nichts an, dort zuerst messen. ⚠️ In `TaskLoop()` pumpen, nicht in einem Callback — 23 kB/s klemmen sonst Tasmotas Hauptschleife. ⭐ **Durchsatz hängt an der USB-Ereignisrunde, nicht an der Leitung.** Die Rückrufe der Übertragungen werden in DERSELBEN Aufgabe abgefertigt wie die Bibliotheksereignisse; wer dort blockierend wartet, bekommt je Runde nur ab, was gerade fertig ist. Am 12.09.2026 gegen ein echtes VarioLab gemessen: mit `usb_host_lib_handle_events(50 ms)` genau 4 IN × 62 B je Runde = **4,96 kB/s** empfangen und 1 OUT × 64 B = **1,2 kB/s** gesendet — beides Rechenergebnisse der Runde, auf das Byte. Die Leitung trägt 23 kB/s. Also `usb_host_lib_handle_events(0, …)` und das Warten dem Klienten-Handler überlassen (An- und Abstecken sind Sekunden auseinander, Übertragungen Millisekunden). **Danach gemessen: 22.349 B/s gesendet = 97 % der Leitung, 262.144 von 262.144 Byte, 0 verloren**; empfangen 18,5 kB/s aus dem VarioLab (soviel schickt es mit der schwersten brauchbaren .def), zweimal 15 s mit 0 verloren. ⚠️ Dabei fiel das Nächste auf: mit 2048 Byte Ring gingen bei 17,7 kB/s **3 Byte** verloren — in diesem Protokoll ist das ein verschobener Satz, kein fehlender Wert. Der Ring ist jetzt 16 kB (0,7 s Vorrat statt 89 ms), das Skript liest 1024 statt 256 Byte je Durchgang. ⚠️ Die IN-Puffer müssen **64 Byte** bleiben: der FTDI legt seine zwei Statusbytes vor JEDES 64-Byte-Paket, ein grösserer Puffer sammelte mehrere und der Treiber schnitte nur die ersten zwei ab. Mehr Durchsatz kommt über mehr gleichzeitige Übertragungen (`TC_USB_IN_N`), nicht über grössere. Beispiel: `examples/usb_variolab_tcp.tc` (TCP-Bruecke, uVariotest spricht ueber Port 2000 mit dem Geraet). |
| TWAI / CAN (ESP32) | `twaiBegin(rx, tx, kbits, mode)`, `twaiSend`, `twaiRecv`, `twaiAvailable`, `twaiStatus`, `twaiFilter`, `twaiEnd` |
| Persist | `persist` decl, `saveVars()` |
| Watch | `watch` decl, `changed`, `delta`, `written`, `snapshot` |
| Cross-VM share | `shareSetInt/GetInt`, `shareSetFloat/GetFloat`, `shareSetStr/GetStr`, `shareHas`, `shareDelete`, `shareDump` (diagnostic) — string-literal keys |
| Tasmota commands | `tasmCmd("Cmd")`, `tasmDefer("Cmd")` (queue for main task), `tasmInfo(sel, buf)` |
| Diagnostics | `dumpVM()`, `vmStackDepth()` |
| Binary libs (BLIB) | `bcall("name", buf, len)` → int — call a native function exported by a `MODULE_TYPE_BLIB` plugin (e.g. `xblib_01_crc`'s `mb_crc16`, `crc32`, `crc8_dallas`). Name is a string literal; phase-1 ABI is `(BUF, INT) → INT` only. |

---

## 7. Anti-patterns (silent breaks — AI, do not do these)

1. **`delay()` in a tick callback** — stalls the Tasmota main loop. Ticks run
   with an instruction budget; if you need to wait, use state + next tick, or
   `TaskLoop`/`spawnTask`.
2. **Missing `responseCmnd()` in a `Command()` branch** — including the
   `else`/unknown-subcommand path. Tasmota will emit
   `{"Command":"Error",...}` even though your code ran.
3. **Comparing strings with `==`** — use `strcmp(a, b) == 0`. `a == b` compares
   buffer addresses, which are rarely equal.
4. **`dspUpdate()` on an RGB / TFT panel** — only e-paper needs an explicit
   flush. On RGB panels it wastes time or corrupts the display.
5. **Separate `dspPos` + `dspPad` + `dspDraw`** when rendering a padded value —
   pad bleeds over adjacent labels. Use inline
   `sprintfFloat(buf, "[Ci%dx%dy%dp-7]%.1f", color, x, y, val); dspText(buf);`.
6. **Task stack too small** — default 5 KB handles `addLog`-only workers; HTTP
   clients need 6–8 KB; TLS + JSON parsing needs 16 KB. Below 3 KB crashes in
   `vprintf`. `spawnTask("Name", 8)` to size up.
7. **Using a non-literal task name** — `spawnTask(someVar)` won't compile;
   the name is resolved at compile time to a function in the same `.tc`.
8. **Telling the user to `UfsDelete /x.pvs`** after a persist-layout change —
   obsolete since v2 `.pvs` (auto-resets on mismatch). Only legacy `PV`-magic
   files need it (once, on first boot of new firmware).
9. **Assuming a 240-element array is stack-allocated** — the auto-heap
   threshold is **16 elements**. Arrays larger than 16 silently move to a
   heap handle. Fine for correctness; just be aware that ~128 such live heap
   arrays (`TC_MAX_HEAP_HANDLES`, ESP32) is the ceiling.
10. **`TinyCRun file.tcb` without leading slash** — needs `/file.tcb`.
11. **Enabling SML on a device that still has a Scripter `>S` section** —
    Rule1 bit 0 gates BOTH the SML driver AND Scripter execution, so the
    moment you flip SML on, any leftover ottelo-style chart script will
    start emitting its own `setOnLoadCallback` / chart HTML alongside your
    TinyC `WebPage()`. Result: collided chart targets, last `drawChart`
    wins, page renders as a mess. When porting Scripter → TinyC, clear the
    Scripter source via IDE *Tools → Edit Script* before activating SML.
    See `TinyC_Reference.md §Smart Meter (SML)` for the full callout.
13. **Telling a user their firmware is too old when the compiler says `Undefined function: <name>`** —
    check the IDE first. The browser IDE is a FILE on the device FS (`/tinyc_ide.html.gz`), not part
    of the firmware image; flashing does **not** replace it. A device on new firmware still serves the
    old IDE, which doesn't know the new syscall — the error looks like a missing feature but is a
    stale compiler. Fix: `TinyCIde` in the console, then hard-reload the page. (Hit teletapi on
    `fileRename` right after 1.6.44 shipped.)
12. **Blocking in `main()` (a `while(1)` loop) while consuming `global` UDP vars** —
    the firmware injects received UDP values into `global` vars between callbacks, so a
    `main()` that never returns leaves every `global` stuck at its init value (`0`). The
    gauge/chart silently reads zeros. Build the UI in `main()`, **`return`**, and do the
    periodic live work in `EverySecond()` / `TaskLoop()`. (A self-contained `while(1)`
    animation in `main()` with no globals is fine — `music_fft` does it — the trap is
    specifically blocking main *and* relying on `global` vars to update.)
14. **Putting a `webOn` REST endpoint in any slot but slot 0 — on firmware up to 1.6.76 only.**
    `webOn()` registered the URL slot-blind and the dispatcher `HandleTinyCWebOn()` called
    **`Tinyc->slots[0]`** unconditionally: an endpoint registered from slot 1 was reachable but
    invoked slot 0's `WebOn()` — no error, no log. ⭐ Since 03.11.2026 the table entry remembers the
    registering slot (`web_handler_slot[]`) and the program's own number (`web_handler_num[]`,
    what `webHandler()` returns), so every slot may use `webOn(1, …)`; the table holds 10
    endpoints in total (7 before 23.12.2026; one more is dropped with a log line). Tested on .190: `web_handler.tc` in
    slot 0 and `filemanager.tc` in slot 1, both `webOn(1, …)`. On older firmware merge the two
    programs via `#include`. Symptom decoder: *"TinyC not ready"* = slot 0 empty/errored;
    *"TinyC busy — reloading in 1 s ..."* = slot 0 loaded but its VM stayed non-halted for
    `TC_WEBON_HALTED_WAIT_MS` (1500 ms), i.e. a callback is hogging the VM.
15. **Retrying `mdnsRegister()` until it returns 0** — it returns `-1` whenever
    `MDNS.begin()` fails, which is routine when Tasmota's own `USE_DISCOVERY` already holds
    the responder. A `if (mdnsRegister(...) == 0)` retry loop in `EverySecond` therefore
    calls a blocking network-stack function every second forever, which keeps the VM
    non-halted and makes every `webOn` request serve the busy page. Register **once**,
    ignore the return value (`ecotracker_shelly_emu.tc` is the correct pattern; this was
    the root cause of issue #100 in `ecotracker.tc`).
18. **Doing pixel maths in `WebPage()`/`WebUI()` without resetting Tasmota's stylesheet** —
    it sets `div { padding:5px; box-sizing:content-box }` and `button { line-height:38.4px }`.
    A `<div style='width:158px'>` therefore renders **168px** wide, and absolutely
    positioned children resolve against the *padding* box, so every `left:`/`top:` you
    computed is off by 5px. In a button shorter than ~38px the label starts ~12px down and
    overhangs the bottom edge. Both look like arithmetic errors in your own code. Emit one
    scoped reset instead of patching each element — inline properties still win, so
    deliberate exceptions survive:
    ```c
    webSend("<style>#mypanel div{box-sizing:border-box;padding:0}");
    webSend("#mypanel button{box-sizing:border-box;line-height:1;margin:0;");
    webSend("display:inline-flex;align-items:center;justify-content:center}</style>");
    ```
    Verify by *measuring in a browser* (`getBoundingClientRect`), not by imagining the
    result — a hand-drawn preview will unconsciously render what you intended.
    Cost two rounds on the GM2.4G lamp panel.
19. **Using `tcbtn()` for a button that shows STATE** — `WebPage()` renders only on a full
    page load; the periodic ajax refresh replaces just the `WebCall()` sensor block. A
    server-side variable change therefore never reaches a `WebPage()` button's colour, so a
    selector button stays stuck on its initial state however often it is clicked. Either
    put the state in a `WebCall()` row (that block *does* refresh), or give the button its
    own handler that recolours client-side after calling `seva(v,i)`.
17. **Passing a string LITERAL through a `char[]` parameter into a streaming syscall**
    (`webSend`, `responseAppend`, `mailBody`) — on firmware built before 2026-07-28 the
    call emits **nothing at all**, silently. `tc_stream_ref()` opened with
    `tc_resolve_ref()`, which returns `nullptr` for const-pool refs by design.
    ```c
    void row(char css[]) { webSend(css); }
    row("position:absolute;left:57px;");   // → empty output, no error
    ```
    Tell-tale: `sprintf(buf, "%s", param)` with the *same* parameter works fine — so the
    value is there, the streaming path drops it. Cost a debugging round on the GM2.4G lamp
    panel, where it looked like broken CSS (every absolutely-positioned element stacked at
    the default spot). Fixed in `tc_stream_ref()`; **needs a flash**. Until then, format
    numbers with `sprintf` instead of handing strings down. Same root cause as the
    string-ternary bug fixed the same day in `codegen.js` (that one is compiler-side and
    works on shipped firmware).
20. **Using ANY array inside a `spawnTask` worker (ESP32) on firmware up to 1.6.73** — a worker
    runs on its OWN `TcVM` (`USE_TINYC_WORKER_VM`, default-on). Every array > 16 elements lives
    in the slot's heap, locals included, and the heap blocks are allocated by the LOADER in the
    PRIMARY VM. Until 1.6.73 the worker had an empty private heap, so in it every such array had
    size 0 and the first access died (once even with a reset):
    ```
    TCC: BOUNDS heap[0] idx=0 size=0 pc=370
    ```
    ⭐ **Fixed after 1.6.73** (ottelo found and fixed it, 12.10.2026, `char cfg[240]` in an FTP
    upload worker): the worker works on the PRIMARY's heap (`TcVM.heap_shared` / `heap_peer`,
    the `tc_heap_alloc` wrapper refreshes the worker's view when the primary's heap grows,
    `tc_worker_heap_unlink()` under `vm_mutex` before the worker is freed). The worker never
    allocates itself. Tested on an ESP32-S3: local `char[240]`, a 15 s worker with `delay()` next
    to commands and web renders, 30 runs in a row, stop / eject / reload / reset with a worker
    running — see `examples/worker_arrays_test.tc`. Limits: a worker and a callback that use the
    SAME array share the buffer (as TaskLoop and callbacks always did); a worker that outlives a
    slot stop by more than the 2 s wait loses its heap view (BOUNDS error, no crash).
    **On firmware up to 1.6.73: if the job needs buffers AND waiting, use `TaskLoop()`, not
    `spawnTask()`** — it runs on the primary VM with all arrays present and `delay()` allowed.

21. **Adding a syscall that takes a `char[]` without `strArgs` in `codegen.js`** — the
    buffer is then passed **by value instead of by reference**. The call compiles, runs,
    and fails with runtime error 9 **without** the usual `TCC: BOUNDS` line, which makes
    it look like a firmware bug. Every buffer-taking builtin needs
    `strArgs: [i], intArgs: [j, …]` (compare `sha256`, `hex2bin`). Hit all three of
    `sppRead` / `sppWrite` / `sppScan` on 2026-08-03.

16. **Assuming a duplicate function name is a compile error** — it is not. `codegen.js`
    keeps functions in a `Map` and `.set()` overwrites, so the **later** definition wins and
    the earlier one becomes dead code, silently. Matters most for `#include` building
    blocks that define a callback: if the host file also defines it, the include's version
    loses (the include sits above). Give such blocks an opt-out
    (`#define ECO_NO_WEBON` in `ecotracker_emu.tc`).

22. **Writing a column-0 function in ANY `.ino` whose parameters name a type declared
    late in the build** (NimBLE, LVGL, any library type included from inside a driver
    `.ino`) — PlatformIO concatenates every `.ino` into one `.cpp` and hoists
    auto-generated prototypes to the position of the **first function definition in the
    combined file**, i.e. inside `tasmota.ino`, thousands of lines above that library's
    `#include`. The error points at a line number that doesn't exist in the real file:
    ```
    tasmota.ino:4363: error: variable or field 'tc_spp_notify_cb' declared void
    tasmota.ino:4363: error: 'NimBLERemoteCharacteristic' was not declared in this scope
    ```
    (`tasmota.ino` is 894 lines long — 4363 is the injected prototype block.)
    **The scanner runs on raw text and ignores `#ifdef`**, so one such function inside
    an `#if defined(USE_TINYC_BLE)` block breaks **every** environment, including the
    ones that never enable it. Three things make `PROTOTYPE_RE`
    (`platformio/builder/tools/pioino.py`) skip a function:
    1. an explicit forward declaration of the *same text* ending in `;` — Tasmota's
       usual idiom, e.g. `xdrv_79_esp32_ble.ino:382` for `BLEGenNotifyCB`. ⚠️ Matched
       on text, so renaming a parameter silently re-enables the hoist;
    2. a `:` anywhere in the parameter list — the arg pattern is
       `[a-z_,.*&\[\]\s\d]*`, no colon. This is why `BLE_ESP32::`-typed callbacks in
       that file have always been safe. Luck, not design;
    3. not being at column 0 — the regex is `^`-anchored with `re.M`, so class members
       and **lambdas** are never scanned.
    Prefer (3) for new code: keep NimBLE/LVGL types out of column-0 signatures, put the
    callback in as a lambda at its call site, and delegate to a helper whose parameters
    are primitive. Nothing an innocent later edit can undo. Cost the first BLE-SPP
    build on 2026-08-05; the fix is documented at the top of
    `xdrv_79_tinyc_ble_glue.ino`.

23. **Reading a missing `WebCall`/`WebPage` block as a browser or network problem** — until
    2026-08-07 the main-page render tested `s->vm.halted` **unlocked and with zero wait**
    and simply `continue`d on false. A slot whose `TaskLoop()` does work plus `delay(10)`
    is non-halted for roughly half of every iteration, so **half of all page renders
    dropped that slot's whole block** — no sensor row, no canvas, no log line, no error.
    Rolf measured it on `max30102.tc` (2026-08-07): `WebCall` 11/12, `WebPage` 4/8, while
    the script's own `/pulse` **`webOn` endpoint delivered 25/25 on the same device in the
    same minute** — because that path *waits* (`TC_WEBON_HALTED_WAIT_MS`, 1500 ms). That
    contrast is the diagnostic: if `webOn` is reliable and `WebCall`/`WebPage` flicker, it
    is VM contention, not the network. Raising `delay(10)` → `delay(30)` took the canvas
    from 4/8 to 11/12, which confirms it but is no fix (33 Hz ECG).
    **Fixed in firmware** (verified on `.39`, 2026-08-07 — **needs a flash**): the render
    waits for the slot's next dispatchable window and retries **under the mutex**, bounded
    by a 400 ms budget for the whole page. Measured after the fix, 20/20 on all three
    endpoints in both the flat and the deep case, latency unchanged at ~0.1 s. A slot
    that genuinely hogs the VM (1500 ms of work per iteration) still loses its block —
    correctly, it cannot be rendered without stalling the page that long — but the page
    returns in ~0.5 s and `TinyC` reports `"WebSkip":13` instead of staying silent.
    Three things that took a measurement each and are easy to get wrong again:
    * **Wait on `tc_slot_dispatchable()`, never on `vm.halted` alone.** A `TaskLoop`
      parked at a `delay()` **one function deep** *is* halted, with the mutex free —
      `frame_count` is 2, and the reentrancy gate refuses the dispatch a few lines later.
      A halted-only wait therefore returns "ready" instantly and buys nothing: measured
      WebCall 0/20, WebPage 2/20, and even the 1500 ms `webOn` wait 0/20. Waiting on the
      wrong predicate is indistinguishable from not waiting.
    * **Retry under the mutex, don't take-once.** The usable window can be one tick wide;
      between an unlocked check and the take, the loop starts its next iteration and the
      race is lost almost every time. Decide while holding the mutex. For the same reason
      the `webOn` wait polls at `delay(2)` — the old `delay(20)` stepped over the window.
    * **Don't count a skip for a callback the script doesn't define.** Most scripts define
      one or two of `WebCall`/`WebPage`/`WebUI`/`JsonCall`; counting the rest made
      `WebSkip` climb to 26 while every real endpoint delivered 20/20. A counter that
      cries wolf sends the next person hunting a loss that never happened.

    Still the better architecture regardless: a heavy drawing program belongs in a
    **`webOn` endpoint**, not in `WebPage()` — fetched on its own instead of holding up
    the page, with only a small loader on the main page.

24. **Adding a VM opcode and touching only the interpreter** — a new opcode needs **four**
    entries, and three of the four fail *silently*:
    * a handler in `tc_vm_step()` (the switch path),
    * a handler **and** a dispatch-table slot in `tc_vm_run_slice_ex()` (the direct-threaded
      path — since 2026-08-08 this is the one that actually runs on ESP32),
    * the operand length in the firmware's **load-time bytecode scanner** (it walks the code
      to collect `STORE_WATCH` targets; an unknown length puts it out of step and it starts
      reading operand bytes as opcodes),
    * the same operand length in the IDE **disassembler** (`idesrc/src/vm.js`) — the omission
      that produced the stray `??? (0xNN)` lines for `SYSCALL2`. ⚠️ It happened AGAIN and went
      unnoticed for two days: the eight `byte[]` opcodes (0xA8–0xAF) never got a disassembler
      entry, so every listing after a byte access ran out of step. Found 2026-08-26 while
      adding the 16-bit block; both are entered now.
    Plus, if the opcode is emitted by the compiler, the executor in the IDE **simulator** or
    the Run button and the device disagree about what a program does.
    ⚠️ The dispatch table is sized `[0x100]` on purpose. It used to be `[0xA6]` while opcodes
    already reached `0xA7`, so the initialiser wrote one past the end and any opcode ≥ 0xA6
    read past it and jumped through whatever followed — the `? :` null-guard only covers
    indices *inside* the array.
    ⚠️ **Opcode numbers are append-only forever**, like the syscall table: a `.tcb` in the
    field encodes them. And bump `TC_SYSCALL_ABI` + `SYSCALL_ABI` together — the loader now
    **refuses** bytecode whose `abi_rev` is newer than the firmware (an older one loads
    normally, without a warning; the ABI is append-only). Without that refusal a fused opcode dies with
    `Unknown opcode` deep inside a running loop instead of at load time.

25. **Assuming a `#define` is a literal in the AST** — it is not. A `#define` stays an
    **Identifier** and is only resolved in codegen via `this.defines`; use `constIntOf()`.
    This bit the superinstruction peephole: `while (i < 100000)` fused, `#define N 100000;
    while (i < N)` did not, because the operand check saw "Identifier", failed the local
    lookup and *returned* instead of falling through to the constant path. The optimisation
    would have shown up in every benchmark and almost never in real scripts — scripts name
    their bounds (`KURVE_N`, `ABTASTRATE`). A local of the same name legitimately shadows the
    define, so that case must still fall through to a variable read.

26. **Calling `tasmCmd()` inside `Command()` before `responseCmnd()`** — the nested command writes its OWN response and
    overwrites the one you are about to give: the caller (a web page, MQTT) gets `{}` instead of your `{"X":"ok"}`.
    Found by Andreas in `steuve.tc` (19.10.2026: "Nicht alles gespeichert: Prio 1: {}" although the data had been saved).
    Either note what is due and do it in `EverySecond()` / `TaskLoop()` (outside the command), or send it with `tasmDefer()`.

27. **Calling `tasmDefer()` several times in a row** — there is ONE waiting place for ALL slots (`Tinyc->deferred_cmd`);
    while a command waits for the next 50 ms tick, every further `tasmDefer` is dropped (before 20.10.2026 without any
    sign, since then an INFO log line `deferred command dropped`). A page that saves four rows with four commands loses
    three. Note what is due and send at most one command per second yourself (`steuve.tc` v006: `nennNeu` + `EverySecond()`).
    Even then another script on the same device can occupy the place in the same tick.

28. **Reading a value from NESTED JSON with a bare key** — `jsonStr(resp, "Power", …)` only finds the top level. A Tasmota
    `Status` answer is `{"Status":{"Power":…}}`: ask for the path with `#` (`"Status#Power"`, `"StatusSNS#ENERGY#Power"`).
    Found by Andreas in `steuve.tc` v008 (21.10.2026): the relay count stayed empty and the device was not recognised.

29. **`strSub` (and every string function) ends at the first NUL byte of its SOURCE** — a `char[]` that holds several strings at a fixed
    distance (`g[0..11]` = "first", `g[12..17]` = "Second") gives `strSub(dst, g, 12, 6)` → **empty**, because "first" ends the string at index 5.
    Found by Andreas in the SMGW reader (07.11.2026: only the first of 96 values per day had a value). Copy such fields character by
    character (`dst[k] = g[12 + k]`), or give every string its own array.
30. **A `#define` string as an argument of YOUR OWN function arrived EMPTY — fixed 08.11.2026 in the compiler** (`scopy(t, START_TAG)` with
    `#define START_TAG "2026-01-30"`; a literal worked, `sprintf("%s", START_TAG)` worked, `tlsConnect(GW_HOST, 443)` worked). The user-call paths wanted a
    string-literal NODE, a `#define` is an identifier. **Needs the new IDE** (the compiler runs in `tinyc_ide.html.gz`; rebuilt at the next release): with an
    older IDE pass a global `char[]` or the literal. `examples/define_string_arg_test.tc` checks it (5 cases). `loudness_gauge.tc` (`play_wav(INTRO_WAV)`) had the bug.

31. **Reading an ELEMENT of a string literal / `#define` string passed to your own `char[]` parameter returned 0 on the device until 11.11.2026** (`sucheText("unix_seconds")` with `pat[k]`; `strlen` and `sprintf("%s")` worked, the IDE simulator was right). Fixed in `OP_LOAD_REF_ARR` (both dispatch paths, `tc_const_ref_char`) - **needs the new firmware**; on older firmware fill a global `char[]` with `sprintf` first. `examples/const_ref_elem_test.tc` checks it (8 cases). Cost Andreas a debugging round on the SMGW cost reader.

Tooling note: `legacy_misc/compile_cli.js` calls `compile()` **without** a getFile
resolver, so `#include` lines are silently ignored — it cannot verify files like
`sml_chart.tc`. Run `resolveIncludes(src, getFile)` from `idesrc/src/preprocessor.js`
first, then `compile()`.

---

## 8. Idiom cookbook

### Read a sensor and display a value (RGB panel, inline positioning)
```c
void EverySecond() {
    float t = sensorGet("ANALOG#Temperature1");
    char buf[64];
    sprintfFloat(buf, "[f2s1Ci3x350y300p6]%.1f C", t);
    dspText(buf);
}
```
*E-paper variant:* wrap with `dspUpdate()` at the end. See `examples/epaper29.tc`.

### HTTP GET in a background task (reports back via shared global)
```c
char url[]  = "https://example.com/api/status";
char body[2048];
int  dl_state = 0;          // 0 idle, 1 ok, -1 fail

void Downloader() {
    int rc = httpGet(url, body);
    dl_state = (rc > 0) ? 1 : -1;
}

void EverySecond() {
    if (dl_state == 1) { addLog("got body"); dl_state = 0; }
}

void Command(char cmd[]) {
    if (strcmp(cmd, "GO") == 0) {
        if (taskRunning("Downloader")) { responseCmnd("busy"); return; }
        spawnTask("Downloader", 8);      // 8 KB for TLS
        responseCmnd("fetching");
    } else {
        responseCmnd("?");
    }
}
```
See `examples/spawn_tasks.tc` for the full pattern (blink / download / heartbeat).

### Persist a counter across reboots
```c
persist int  bootCount = 0;
persist float totalKwh = 0.0;

int main() {
    bootCount = bootCount + 1;   // auto-loaded from /yourfile.pvs
    saveVars();                  // auto on TinyCStop; manual for safety
    return 0;
}
```
Remove `persist` from a var and re-flash → old file is silently discarded
(FNV-1a layout hash mismatch). No user action needed.

### Receive a Tasmota console command with arguments
```c
void Command(char cmd[]) {
    // cmd is the suffix after your registered prefix, e.g. "MY" prefix +
    // user types "MYSET 42"  → cmd = "SET 42"
    // (08.11.2026: strncmp / atoi(cmd + 4) do not exist in TinyC - "Undefined function"; use strStartsWith + strSub + strToInt)
    char num[16];
    if (strStartsWith(cmd, "SET ")) {
        strSub(num, cmd, 4, 0);          // everything after "SET "
        int v = strToInt(num);
        // …
        responseCmnd("ok");
    } else {
        responseCmnd("unknown");
    }
}
int main() { addCommand("MY"); return 0; }
```

### A live curve in the web UI that does not stutter

Drawing when the data arrives makes the frame rate equal the fetch rate, and every
variation in network latency shows as a jerk. Separate the two:

```c
// Server: hand out only what is NEW since the client's last sequence number
void WebOn() {
    if (webHandler() != 1) { return; }
    int seit = 0; char a[16];
    if (webArg("seit", a) > 0) { seit = strToInt(a); }
    int neu = folge - seit;
    if (neu < 0 || neu > RING_N) { neu = RING_N; }   // wrapped, or client was away
    sprintf(buf, "%d,%d|", folge, neu);
    webSend(buf);
    // … emit the last `neu` values, oldest first …
}
```

```js
// Client: fetch into a buffer, draw from it on requestAnimationFrame
function pull(){ fetch('/data?seit='+sq).then(...)
    .finally(()=>setTimeout(pull,250)); }   // ⚠️ NOT setInterval — see below
pull(); requestAnimationFrame(draw);

function draw(now){
  rp += dt * SAMPLE_RATE / 1000;            // read pointer follows the clock
  var fi = Math.floor(rp), fr = rp - fi;    // ⚠️ keep the FRACTION
  for (var i=0;i<n;i++) { px = (i - fr) * W / N; … }   // sub-sample scrolling
}
```

Two things look optional and are not — both were found only on a device:

* **`setTimeout` after the response, never `setInterval`.** setInterval fires whether
  or not the previous answer arrived. One slow reply — and an ESP under load gives
  plenty — leaves two requests in flight with the *same* sequence number, both append
  their slice, and the buffer holds the same stretch of time twice. The curve jumps
  backwards. Chaining also caps concurrency at one connection.
* **Draw with the fractional part of the read pointer.** At 2 px per sample and 100
  samples/s against ~60 fps, not every frame gets a new sample: starting at
  `Math.floor(rp)` makes the trace stand still for a frame and then jump 2 px. It
  looks like jitter and only becomes visible once everything else is smooth.

Ease the rate by at most ±2 % when the buffer runs ahead or behind; ±15 % reads as a
visible tempo change and the loop starts hunting.

Payload drops with it — an incremental fetch is tens of bytes where a full buffer is
hundreds, and that connection churn is not free (`CONFIG_LWIP_MAX_SOCKETS=16`).
`core2_energy.tc` gets the same effect from `chartjs-plugin-streaming`, which is the
better choice when one point per fetch is enough; at 100 Hz it is not.
See `examples/max30102.tc`, which also carries a `SIMULATION` mode so the whole chain
can be built and tested with no sensor attached.

### Change detection (watch)
```c
watch float power;
void EverySecond() {
    power = sensorGet("ENERGY#Power");
    if (changed(power)) {
        addLogF("power changed by %.1f", delta(power));
        snapshot(power);
    }
}
```

### MQTT: subscribe and react
```c
int main() {
    mqttSubscribe("cmnd/room/light");
    return 0;
}
void OnMqttData(char topic[], char payload[]) {
    if (strcmp(payload, "ON") == 0)  digitalWrite(12, 1);
    if (strcmp(payload, "OFF") == 0) digitalWrite(12, 0);
}
```

### Slot-restart cleanup (close TCP/UDP sockets cleanly before main() reruns)

When a slot is stopped and restarted (via `TinyCStop`/`TinyCRun`, or via IDE
"Run" after edit), any persistent TCP clients or UDP sockets the script
opened are still held by lwIP at the moment main() runs again. The script
will happily call `tcpConnect()` / `udpBegin()` again, but the peer (e.g.
a Modbus-TCP slave at a battery BMU) may still see a half-open session
from the previous run and refuse the new one until its own timeout fires —
typically 30 s of pointless errors at slot startup.

`CleanUp()` is a recognised callback that fires once when the slot is
asked to stop, before the VM tears down. Use it to release sockets:

```c
void CleanUp() {
    // Close any TCP-client slot you opened
    if (mb_slot >= 0) {
        tcpSelect(mb_slot);
        tcpDisconnect();
    }
    // Drop UDP-multicast membership and close the socket cleanly
    udp(0, 9522);
}
```

After this lands, the next slot run sees a clean socket table and can
reconnect immediately. Verified live on Andreas's Bat3 setup (BMU + SMA
inverter Modbus-TCP, 11.5 h with `byd_err = 0`) on 14.05./15.05.

---

## 9. Example index (grouped)

The complete list with a one-line explanation per program is generated into [`docs/EXAMPLES.md`](docs/EXAMPLES.md) (`node scripts/gen_examples_doc.mjs`, CI checks it is current). The grouped names below are the short version.

**GPIO / basic** — `blink.tc`, `sensor_read.tc`, `fibonacci.tc`
**Sensors (I²C)** — `bme280.tc`, `bmp280.tc`, `scd30.tc`, `sht31.tc`, `ccs811.tc`, `sgp30.tc`, `ltr308.tc`, `veml6075.tc`, `tcs34725.tc`, `vl53l0x.tc`, `ads1115.tc`, `max31855.tc`, `mlx90614.tc`, `sps30.tc`, `ld2410.tc`
**Sensors (other)** — `onewire.tc` (DS18B20), `bresser_chart.tc` (weather)
**BLE (ESP32)** — `ble_scan.tc` (scan + GATT), `esf37_scale.tc` / `esf37_probe.tc` (Etekcity ESF37 body-comp scale), `esf37_speak.tc` (scale → German TTS), `ble_gatt_explore.tc` (list an unknown device's services/characteristics/UUIDs — run first), `ble_spp_probe.tc` (persistent-connection probe, carries the real BlueRadios/BRSP UUIDs — verified against gemu's ECG device)
**Bluetooth Classic / SPP (original ESP32)** — `spp_scan.tc` (does inquiry find anything?), `spp_connect.tc` (which layer does a connection die at?), `sma_sunnyboy.tc` (SMAdata2+ over SPP: an SMA inverter's two MPPT trackers)
**Display** — `display_demo.tc`, `lcd_i2c.tc`, `lcd_chart.tc`, `chart.tc`, `chart_types.tc`, `epaper29.tc`, `sunton_display.tc`, `guiton_display.tc`, `analog_clock.tc`, `voltmeter.tc` (canvas), `text_on_image.tc`, `watch_demo.tc`
**LEDs** — `ledbar.tc`
**Touch / UI** — `touch_buttons.tc`, `tinyui_demo.tc`, `tinyui_dashboard.tc`, `multipage_demo.tc`
**Web** — `web_buttons.tc`, `web_handler.tc`, `webcall_demo.tc`, `webui_demo.tc`, `filemanager.tc` + `filemanager.html` (two-pane file manager Flash/SD/USB, drag & drop, `/fm`; slot 0 only)
**Network** — `udp.tc`, `live_chart.tc`, `ftp_log.tc` (readings → NAS), `nas_log_upload.tc` (FileLog files → NAS, library `common/nas_backup.tc`)
**Audio** — `wav_player.tc` (I²S + WM8960)
**Camera (ESP32)** — `camera.tc`, `webcam.tc`, `webcam_tinyc.tc`, `snap_with_timestamp.tc`
**Power / energy** — `powerwall.tc` (Tesla), `sma_speedwire.tc`, `core2_energy.tc`
**SML smart meter** — `sml_ebus.tc`; **meter emulators** `ecotracker.tc` (everHome EcoTracker) + `ecotracker_shelly_emu.tc` (EcoTracker + Shelly Pro 3EM — feeds PV batteries Jackery / NOAH / Marstek for zero-feed-in)
**Tasks / concurrency (ESP32)** — `spawn_tasks.tc`, `callbacks.tc`, `callback_test.tc`
**Cross-VM share (ESP32)** — `share_writer.tc` (slot 0 EverySecond writer) + `share_reader.tc` (slot 1 Command reader)
**Binary libs (BLIB)** — `blib_crc_demo.tc` (calls `mb_crc16` / `crc32` / `crc8_dallas` exported by the `xblib_01_crc` plugin)
**HomeKit (ESP32)** — `homekit_demo.tc`, `homekit_office.tc`
**Strings / sort** — `strings.tc`, `sort.tc`, `file_io.tc`
**2D arrays** — `test_2d.tc` (char 2D), `test_2d_phase2.tc` (int + float 2D + sprintf %s)
**Structs** — `structs_demo.tc` (real-world wlog-ring + sizeof + struct return), `test_structs_v1.tc` (smoke tests across all v1 patterns)
**Function pointers** — `test_fnptrs_v1.tc` (typedef'd fn-ptrs as locals, globals, parameters, dispatch-by-id), `test_fnptrs_v2.tc` (fn-ptrs as struct fields → dispatch table)
**Reference parameters** — `test_refparams_v1.tc` (swap, multi-out, compound `n += 5`, globals as refs)
**String ops** — `test_strings_v15.tc` (replace/starts/ends/contains/upper/lower/trim with grow+shrink edge cases)
**Benchmarks / diag** — `benchmark.tc`, `crash_test.tc`, `sizeof_demo.tc`

When a user asks for X, prefer to start from the closest example and adapt —
faster and less bug-prone than synthesising from the reference.

---

## 10. Upload / iterate

IDE workflow (most users): write `.tc` → Compile → Upload → Run. Log window
shows compile errors and runtime `addLog` output.

CLI / direct (less common):
- Upload `.tcb` with multipart form: `curl -F "file=@my.tcb" http://<ip>/upload`.
  **Not** `--data-binary` — that raw (non-multipart) path used to reboot the
  device (Exception 28 at HandleTinyCUpload; the "camera regression"). Since
  2026-08-24 it's guarded (`TasmotaWebServer::hasUploadCtx()`) and returns a
  clean 400 instead of crashing, but multipart is still required to actually
  upload — the browser IDE, `tc_deploy`, and `curl -F` all use it.
- Console: `TinyCStop 0` to stop slot 0, `TinyCRun /my.tcb` to start, `TinyCStatus`.
- Autoexec on boot: write filename to `/tinyc.cfg` (IDE does this via checkbox).

Persist files live next to the `.tcb` as `<name>.pvs`.

**Reclaim flash for FS on safeboot devices**: `TinyCChkpt` shows the
partition table; `TinyCChkpt p` repacks — shrinks `app0` to fit the
current sketch + 192 KB headroom, gives all freed flash to `spiffs`.
Common use: 16 MB device flashed with a generic `app0=3008 KB` slot
where the sketch is actually only 1.5 MB — packing returns the rest
to the filesystem. Refuses if there's no `safeboot` partition (no
recovery path) or if the requested app size is smaller than the
running sketch (would brick on next OTA). **Wipes LittleFS** as a
side effect — back up `Settings.json` and any user files first.
`TinyCChkpt p 2880` to set an explicit KB size instead of auto.

---

## 11. Known gaps / "don't retry"

- **`SYS_FILE_WRITE_STR`** — compiler emits the opcode but VM has no handler
  yet (`TC_ERR_BAD_SYSCALL` at runtime). Track upstream; don't generate code
  that relies on it.
- **`SYS_STRCONCAT` (259)** — same shape: IDE emits the opcode when a script
  uses `"a" + "b"` (string-`+` concat), but firmware has no case-handler for
  ID 259 → `TC_ERR_BAD_SYSCALL`. Avoid string-`+`; use `strcpy` + `strcat`
  (or `sprintf` for variadic builds) instead.
- **DFRobot OV3660 camera horizontal stripes** — cause measured 05.09.2026
  (was "unsolved, 10+ hrs"): the board's IR LEDs inject a ripple (~8-row
  period) that HIGH AGC GAIN makes visible. Stripe std 4.4 at 21x gain vs 2.4
  at 2x gain with 3-frame exposure, same brightness. Keep the gain ceiling
  <= 16x (`camControl(9,18,0x100)`, RAW value on OV3660) and let night-mode
  frame insertion do the work; see `webcam_tinyc.tc`, `nacht_anwenden()`.
  The old "banding filter" fix set 0x3A00 bit 2 = NIGHT MODE, not the band
  filter (bit 5, already on) — it slowed the frame rate and fixed nothing.
- **Callback-dispatch integer cache** — attempted and reverted (broke PAUSED
  handler); if tempted to optimise, read `MEMORY.md §TinyC Performance
  Optimization` in the maintainer's notes first.

---

## 12. Meta

- **Release rule:** every `TC_RELEASE` bump gets an entry in [`CHANGELOG.md`](CHANGELOG.md)
  (newest first: a few bullets, ⚠️ for anything that changes behaviour or compatibility),
  and every `TC_SYSCALL_ABI` bump a row in its ABI table. The release text on GitHub is
  taken from that entry. The comments on both `#define`s in `xdrv_124_tinyc_vm.h` stay
  one line — they used to carry the whole history (11 000 and 19 000 characters on one
  line, gemu2015/Sonoff-Tasmota#122). Update the version line in `README.md` /
  `README_DE.md` with each testing release.
- Update rule: when a feature ships that invalidates older examples or forum
  advice, add a one-liner in §4 and, if it's an anti-pattern-shaped change,
  in §7. Move detail to topic docs, keep this file ≤ ~300 lines.
- This file complements `TinyC_Reference.md` — do not duplicate tables; point
  into it. Only put here what belongs in an AI assistant's working memory.
