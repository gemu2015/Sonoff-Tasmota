/*
  dual_format_compat.h — shared boilerplate for dual-format plugin/native
  driver source files.

  Each "dual-format" driver source compiles to either a Tasmota
  BinPlugin (.bin loaded by xdrv_123_plugins.ino) OR a native xsns_*
  driver linked into the firmware, picked by the BUILD_AS_PLUGIN
  flag. The plugin idioms (I2C_* macros via jumptable, float wrappers,
  MODULE_DESCRIPTOR etc.) and the native idioms (Wire.* directly,
  Xsns<NN> dispatcher) are bridged by the macros below — driver core
  code (Sht3xRead, Bme280Read, …) is written ONCE and works in both
  modes thanks to this compat layer.

  Usage in a dual-format driver source
  ------------------------------------
    #include "tasmota_options.h"
    #include "dual_format_compat.h"   // ← BUILD_AS_PLUGIN now defined

    // Per-plugin gate (replace XYZ with the plugin's MOD name)
    #if BUILD_AS_PLUGIN
    #  ifdef USE_XYZ_DUAL_MOD
    #    define _XYZ_DUAL_ENABLED 1
    #  endif
    #else
    #  if defined(USE_I2C) && defined(USE_XYZ_DUAL) \
          && defined(XYZ_DUAL_NATIVE_INCLUDE)
    #    define _XYZ_DUAL_ENABLED 1
    #  endif
    #endif

    #ifdef _XYZ_DUAL_ENABLED
    // ... driver code ...
    #endif

  The native shim file at tasmota/tasmota_xsns_sensor/xsns_NN_xyz_dual.ino
  is what makes the file's native form actually contribute to the
  firmware build. Without the shim's `XYZ_DUAL_NATIVE_INCLUDE` define,
  the .cpp under Plugins/ stays inert when PIO compiles it standalone
  — which prevents duplicate-symbol link errors.

  The plugin's USE_<NAME>_DUAL_MOD gate is the side build_plugin.py
  picks up (it greps Plugins/*.cpp for `#ifdef USE_..._MOD`). The
  native USE_<NAME>_DUAL gate sits in a device block of
  user_config_override.h.

  ┌──────────────────────────────────────────────────────────────────┐
  │  PLUGIN RULES  —  things you cannot do in plugin-mode code       │
  └──────────────────────────────────────────────────────────────────┘

  The plugin .bin is a relocatable blob loaded into flash by the
  plugin loader (xdrv_123_plugins.ino). The loader copies the
  rodata + text sections to flash and patches a small set of fixup
  pointers, but does NOT run the C runtime startup that would
  initialise function-static `.data` from a `.data.init` source
  template. So:

  RULE 1 — `static` storage is forbidden in code that runs in plugin
  mode. This includes function-scope `static const T arr[] = {…};`
  and function-scope `static T var = …;`. Their initialiser is
  emitted as a memcpy from a `.data.init`/`.rodata.init` source
  segment that the loader doesn't relocate, so reads come back as
  zeroes or garbage. Init silently fails — Init returns -1 (no
  match) or, worse, the chip-id check coincidentally passes on
  garbage and the driver later misbehaves.

  Workaround: hold the data in a local stack variable initialised
  PER ELEMENT (`uint8_t addrs[2]; addrs[0] = 0x76; addrs[1] = 0x77;`)
  or move it into MODULE_MEMORY and assign from Init. Stack-array
  literal initialisers (`uint8_t cmd[2] = {0x20, 0x03};`) often get
  inlined as direct stores by the optimiser and may work, but are
  not guaranteed — prefer the explicit per-element form.

  RULE 2 — File-scope `static` declarations are also forbidden in
  the plugin-mode block. Native-mode blocks (under `#else  // native`)
  routinely use `static <state_t> *<name>_state = nullptr;` — that's
  fine, it's only compiled into the firmware, never the plugin.

  RULE 3 — File-scope `const T arr[] PROGMEM = {…};` does work in
  plugin mode (the rodata section IS loaded). FLTC-style scaling
  constants and PROGMEM strings are safe.

  See xsns_09_bmp_dual.cpp commit history for the canonical bug
  example: a function-scope `static const uint8_t kBmeAddrs[] =
  {0x76, 0x77};` made Init_BME silently return -1 in plugin mode
  while working perfectly in native mode.
*/

#ifndef DUAL_FORMAT_COMPAT_H
#define DUAL_FORMAT_COMPAT_H

// --------------------------------------------------------------------
// Build-mode detection — caller can override with -DBUILD_AS_PLUGIN
// --------------------------------------------------------------------
//
// Each dual-format driver provides a `USE_<NAME>_DUAL_MOD` gate
// (plugin) and a `USE_<NAME>_DUAL` gate (native). The mode picked
// here is decided BEFORE any of those plugin-specific gates run,
// so we can't auto-detect from them — caller must set
// BUILD_AS_PLUGIN explicitly OR rely on each driver's own
// `#ifndef BUILD_AS_PLUGIN` block (which inspects USE_<NAME>_DUAL_MOD
// directly).
//
// Default: assume native unless caller said otherwise. Drivers
// that want plugin-mode auto-detection must do their own
// `#ifndef BUILD_AS_PLUGIN ... #endif` BEFORE including this file
// (or AFTER — both work).
#ifndef BUILD_AS_PLUGIN
#  define BUILD_AS_PLUGIN 0
#endif

// --------------------------------------------------------------------
// Plugin-mode includes (only when BUILD_AS_PLUGIN==1)
// --------------------------------------------------------------------
#if BUILD_AS_PLUGIN
#  include "module.h"
#  include "module_defines.h"
#endif

// Wire / TwoWire pulled in unconditionally — the native compat shim
// below declares a `TwoWire *_dual_wire` for two-bus support, and
// even in plugin mode the file may be compiled standalone without
// the .cpp body being active. Wire.h is cheap and always available.
#include <Wire.h>

// --------------------------------------------------------------------
// Native-mode compat shim — maps plugin idioms to native equivalents.
//
// ALL macros below are conditional on !BUILD_AS_PLUGIN. In plugin
// mode the originals (defined in module_defines.h) take effect.
// --------------------------------------------------------------------
#if !BUILD_AS_PLUGIN

// I2C — plugin's I2C_* macros route through jrequestFrom / jWire
// jumptable wrappers using the per-instance `mem->xWire` pointer
// (swapped between &Wire and &Wire1 by I2C_SETWIRE). Native must
// mirror that — a hardcoded `Wire.…` would silently break two-bus
// boards (the loop probes bus 1 via I2cSetDevice but reads via
// Wire == bus 0, sensor never replies, driver concludes "not present").
//
// Native solution: a file-static TwoWire pointer that I2C_SETWIRE(bus)
// flips between &Wire and &Wire1, and ALL low-level I2C macros
// dereference. ESP8266 only has one TwoWire (Wire) so we collapse
// to single-bus there.
//
// Each dual-format driver source ends up with its OWN copy of
// `_dual_wire` (because `static` at file scope inside this header
// is per-TU — and dual drivers are individual TUs in plugin mode,
// or merged into tasmota.ino.cpp via the .ino shims in native mode).
// In the merged-TU case all dual drivers share one `_dual_wire`,
// which is the desired behavior — the most-recent I2C_SETWIRE wins
// for the next access, exactly like the plugin's `mem->xWire` does
// per-instance (each plugin slot has its own MODULE_MEMORY).
#  ifdef ESP32
static TwoWire *_dual_wire = &Wire;
#    define I2C_SETWIRE(bus)                  do { _dual_wire = ((bus) == 1 ? &Wire1 : &Wire); } while (0)
#  else
static TwoWire *_dual_wire = &Wire;
#    define I2C_SETWIRE(bus)                  do { (void)(bus); } while (0)
#  endif

// In plugin mode `TWIp` is defined in module_defines.h to either
// `SWI2C_VARS` (software I2C path) or `TwoWire` (hardware I2C path).
// In native mode neither is set up, but unified MODULE_MEMORY structs
// may still declare a `TWIp *xWire;` field (unused here). Alias to
// `TwoWire` so the field has a valid type; the field itself stays
// unread in native.
typedef TwoWire TWIp;
#  define I2C_beginTransmission(addr)         _dual_wire->beginTransmission((uint8_t)(addr))
#  define I2C_write(b)                        _dual_wire->write((uint8_t)(b))
#  define I2C_endTransmission(stop)           _dual_wire->endTransmission((bool)(stop))
#  define I2C_requestFrom(addr, n)            _dual_wire->requestFrom((uint8_t)(addr), (uint8_t)(n))
#  define I2C_read()                          _dual_wire->read()
#  define I2C_available()                     _dual_wire->available()
// Higher-level I2C helpers — plugin's `I2C_Read8(addr, reg)` and
// `I2C_write8(addr, reg, val)` route through tasmota helper jumptable
// entries. Native uses the equivalent Tasmota helpers I2cRead8 /
// I2cWrite8 (defined globally in support_legacy_cores.ino).
//
// Tasmota's I2cRead8/I2cWrite8 take an explicit bus arg in their
// 3-arg form — we read the current `_dual_wire` to pick which bus
// matches our last I2C_SETWIRE.
#  ifdef ESP32
#    define _DUAL_BUS_ARG                     (_dual_wire == &Wire1 ? 1 : 0)
#    define _DUAL_WIRE_FOR(bus)               ((bus) == 1 ? &Wire1 : &Wire)
#  else
#    define _DUAL_BUS_ARG                     0
#    define _DUAL_WIRE_FOR(bus)               (&Wire)
#  endif
#  define I2C_Read8(addr, reg)                I2cRead8((addr), (reg), _DUAL_BUS_ARG)
#  define I2C_write8(addr, reg, val)          I2cWrite8((addr), (reg), (val), _DUAL_BUS_ARG)
// 16-bit I2C helpers — plugin's `I2C_Read16(addr, reg, bus)` /
// `I2C_Write16(addr, reg, val, bus)` / `I2C_ValidRead16(*data, addr,
// reg, bus)` route through Tasmota's bus-aware I2cRead16/I2cWrite16/
// I2cValidRead16 helpers. Driver code typically passes a literal `0`
// for the bus arg (legacy single-bus assumption); we override that
// with `_DUAL_BUS_ARG` so the active bus from the last I2C_SETWIRE
// is used regardless of what the call site says — the source can
// stay identical between modes.
#  define I2C_Read16(addr, reg, bus)          I2cRead16((addr), (reg), _DUAL_BUS_ARG)
#  define I2C_Write16(addr, reg, val, bus)    I2cWrite16((addr), (reg), (val), _DUAL_BUS_ARG)
#  define I2C_ValidRead16(data, addr, reg, bus) I2cValidRead16((data), (addr), (reg), _DUAL_BUS_ARG)

// Multi-bus selection — Tasmota's MAX_I2C_Busses is set to 2 on
// ESP32 (both Wire and Wire1 are available) and 1 on ESP8266.
// Drivers iterate `for (bus = 0; bus < MAX_I2C_Busses; bus++)` to
// probe both buses for their device.
#  ifndef MAX_I2C_Busses
#    ifdef ESP32
#      define MAX_I2C_Busses                  2
#    else
#      define MAX_I2C_Busses                  1
#    endif
#  endif
#  define I2C_SetDevice(addr, bus)            I2cSetDevice((addr), (bus))
#  define I2C_SetActiveFound(addr, name, bus) I2cSetActiveFound((addr), (name), (bus))
#  define I2C_ResetActive(addr, bus)          I2cResetActive((addr), (bus))

// TasmotaSerial — plugin's NewTS/beginTS/writeTS/etc route through
// jt[53..64,88]. Native: instantiate TasmotaSerial directly via
// `new`, store the pointer as `void*` (matches the plugin's opaque
// handle type), and cast on each call. Argument shapes match the
// plugin macros so call sites in driver code stay identical.
//
// Note: drivers that hold a `void *ts` and call these macros must
// `#include <TasmotaSerial.h>` themselves before this header (or
// arrange for it to be in scope via their .ino shim's transitive
// includes), since we only forward-declare the class here to avoid
// pulling the heavy header into every dual driver.
class TasmotaSerial;
#  define NewTS(rpin, tpin)                   ((void *)(new TasmotaSerial((int)(rpin), (int)(tpin))))
#  define beginTS(ts, baud)                   (((TasmotaSerial *)(ts))->begin((uint32_t)(baud)))
#  define flushTS(ts)                         (((TasmotaSerial *)(ts))->flush())
#  define writeTS(ts, buf, n)                 (((TasmotaSerial *)(ts))->write((const uint8_t *)(buf), (size_t)(n)))
#  define readTS(ts, buf, n)                  (((TasmotaSerial *)(ts))->read((char *)(buf), (size_t)(n)))
#  define availableTS(ts)                     (((TasmotaSerial *)(ts))->available())
#  define availTS(ts)                         (((TasmotaSerial *)(ts))->available())
#  define bwriteTS(ts, val)                   (((TasmotaSerial *)(ts))->write((uint8_t)(val)))
#  define readbTS(ts)                         (((TasmotaSerial *)(ts))->read())
#  define hardwareSerial(ts)                  (((TasmotaSerial *)(ts))->hardwareSerial())
#  define deleteTS(ts)                        do { delete ((TasmotaSerial *)(ts)); } while (0)

// Misc helpers used by drivers — plugin's `iscale(val, max_out, max_in)`
// scales `val` from 0..max_in to 0..max_out, equivalent to Tasmota's
// changeUIntScale(val, 0, max_in, 0, max_out).
#  define iscale(val, max_out, max_in) \
       ((uint32_t)changeUIntScale((uint32_t)(val), 0, (uint32_t)(max_in), 0, (uint32_t)(max_out)))

// `trimm` is the plugin's name for Tasmota's `tm_trim` (defined
// in xdrv_123_plugins.ino — leading/trailing whitespace stripper,
// returns the trimmed pointer in-place). Plain C++ linkage to
// match the Tasmota-side definition (no `extern "C"`).
#  define trimm(s)                            tm_trim((char *)(s))
char *tm_trim(char *s);

// Float math — plugin routes through jumptable (jt[39..43]); native
// uses native operators. Expression-equivalent so the call sites in
// the driver code don't change.
//
// Bare names (`tofloat`, `fdiv`, `fdiff` …) and j-prefixed names
// (`jtofloat`, `jfdiv`, `jfdiff`, `jfadd`, `jfmul`, `jfscale`) are
// both used across drivers — the plugin's module_defines.h aliases
// them to the same jumptable wrappers. We mirror that here.
#  define tofloat(x)                          ((float)(x))
#  define fdiv(a, b)                          ((float)(a) / (float)(b))
#  define fdiff(a, b)                         ((float)(a) - (float)(b))
// iseq — plugin's `tmod_iseq(float)` returns `val == 0.0`. Used by
// drivers as a sentinel-zero check (e.g. "have we seen a real RSSI
// value yet?"). Native: same expression inline.
#  define iseq(x)                             ((float)(x) == 0.0f)
#  define jNAN                                NAN
#  define jtofloat(x)                         ((float)(x))
#  define jfdiv(a, b)                         ((float)(a) / (float)(b))
#  define jfdiff(a, b)                        ((float)(a) - (float)(b))
#  define jfmul(a, b)                         ((float)(a) * (float)(b))
#  define jfadd(a, b)                         ((float)(a) + (float)(b))
// jfscale(x, mul, sub) ≡ x * mul - sub (used in HTU21 etc.)
#  define jfscale(x, mul, sub)                (((float)(x) * (float)(mul)) - (float)(sub))
#  define fscale(x, mul, sub)                 (((float)(x) * (float)(mul)) - (float)(sub))
// Float comparison wrappers from the plugin: jgtsf2 (>), jltsf2 (<),
// jeqsf2 (==). Native: just use C operators.
#  define jgtsf2(a, b)                        ((float)(a) >  (float)(b))
#  define jltsf2(a, b)                        ((float)(a) <  (float)(b))
#  define jeqsf2(a, b)                        ((float)(a) == (float)(b))
// Float→uint32 conversion (plugin: jt[83] / __fixunssfsi).
#  define fixunssfsi(x)                       ((uint32_t)(float)(x))

// Bare-name aliases used by some driver-core headers (VL53L0X_c.h
// uses `udivsi3`, `ltsf2`, `gtsf2`, `fmul`, `floatunsisf`,
// `FPC_0`). Plugin's module_defines.h #defines these to `j*` /
// `tmod_*` jumptable wrappers; mirror them here.
#  define ltsf2(a, b)                         ((float)(a) <  (float)(b))
#  define gtsf2(a, b)                         ((float)(a) >  (float)(b))
#  define eqsf2(a, b)                         ((float)(a) == (float)(b))
#  define fmul(a, b)                          ((float)(a) * (float)(b))
#  define fadd(a, b)                          ((float)(a) + (float)(b))
#  define floatunsisf(x)                      ((float)(uint32_t)(x))
#  define floatsisf(x)                        ((float)(int32_t)(x))
#  define udivsi3(a, b)                       ((uint32_t)(a) / (uint32_t)(b))
// FP_CONST PROGMEM-array slot aliases used by some drivers; plugin
// resolves them via jfl_const(). Drivers that use `FPC_0` etc. should
// either define their own FP_CONST[] with a matching layout, or use
// inline literals — we map FPC_0 to literal 0.0f for safety.
#  ifndef FPC_0
#    define FPC_0                             (0.0f)
#  endif

// MOD_RESULT — plugin uses this typedef for mod_func_execute's return
// type. Maps to int32_t in module_defines.h:573. Native: same int32_t.
// Predefining it here means the plugin source's `MOD_RESULT result`
// works in native too (no per-driver branching needed).
#  define MOD_RESULT                          int32_t

// Float-constant access — plugin uses FP_CONST[idx] via PROGMEM
// + GETDCONSTP indirection. Native: direct array index. Each driver
// provides its own FP_CONST[] array.
#  define FLTC(idx)                           (FP_CONST[(idx)])

// Module-system markers — plugin-only. Native expansions are empty
// (NOT `do { } while (0)`) so call sites without trailing `;` work.
//
// Plugin-side definitions of these are in module_defines.h:
//   ALLOCMEM allocates a heap MODULE_MEMORY via jcalloc, returns -1 on OOM
//   RETMEM   frees the heap MODULE_MEMORY
//   SETREGS  / STGLOB stash mt/jt/mp pointers
//
// Native equivalents for ALLOCMEM/RETMEM are PER-DRIVER (each
// driver has its own state struct + pointer name). They're defined
// inside the driver source after declaring the state struct.
// SETREGS/SETMINREGS/STGLOB are no-ops in native (no register-stash needed).
#  define SETREGS                             /* empty */
#  define SETMINREGS                          /* empty */
#  define STGLOB                              /* empty */

// PROGMEM / GSTR — plugin's GSTR resolves a PROGMEM string via
// EXEC_OFFSET (the BinPlugin loader's relocation offset). Native:
// the literal IS at PROGMEM directly, no offset needed.
#  define GSTR(s)                             (s)

// EXEC_OFFSET — plugin runtime relocation offset (the address the
// BinPlugin loader mapped the .plugin.mod_part section to). Native
// has no relocation, so it's always 0. Used by drivers that index
// PROGMEM tables with `&TABLE[EXEC_OFFSET + i]` or compute a base
// pointer with `(uint32_t)&LABEL + EXEC_OFFSET`.
#  define EXEC_OFFSET                         0

// VTABLE — declare a constant function-pointer array in PROGMEM.
// Plugin and native use the same syntax, so just mirror it here.
#  define VTABLE(A)                           void (*const A[])(void) PROGMEM

// SETWIRE — plugin alias that flips `mem->xWire` between Wire and
// Wire1. Native: route through the bus-aware I2C_SETWIRE shim.
#  define SETWIRE(bus)                        I2C_SETWIRE(bus)

// Fast / direct GPIO — talks directly to the GPIO matrix registers
// (GPIO.in / GPIO.out_w1ts / GPIO.out_w1tc on ESP32, GPI/GPOC/GPOS
// on ESP8266) with no Arduino-level overhead. The plugin's
// directRead/directWriteLow/etc. route through a jumptable to
// Tasmota's IRAM-attributed implementations; native uses the same
// pattern as the TasmotaOneWire library (lib/lib_basic/
// TasmotaOneWire-2.3.3/OneWire.cpp:175+) — `static inline
// __attribute__((always_inline))` helpers per-TU so each dual
// driver gets its own inlined copy at zero call overhead and
// without depending on USE_BINPLUGINS being enabled.
//
// API takes a raw pin number on ESP32 (GPIO matrix is by index),
// a 1<<pin bitmask on ESP8266 (legacy 8266 GPIO).
#  ifdef ESP32
#    if ESP_IDF_VERSION_MAJOR >= 5
#      include "soc/gpio_periph.h"
#      include "soc/gpio_struct.h"          // GPIO (gpio_dev_t): not pulled in by gpio_periph.h on the S31
#    endif
static inline __attribute__((always_inline))
uint32_t directRead(uint32_t pin) {
#    if CONFIG_IDF_TARGET_ESP32S31
  // S31: 62 pins in three 32 bit words (in / in1 / in2), all registers are unions with .val
  return (pin < 32) ? ((GPIO.in.val >> pin) & 0x1)
       : (pin < 64) ? ((GPIO.in1.val >> (pin - 32)) & 0x1)
                    : ((GPIO.in2.val >> (pin - 64)) & 0x1);
#    elif SOC_GPIO_PIN_COUNT <= 32 || CONFIG_IDF_TARGET_ESP32P4
  return (GPIO.in.val >> pin) & 0x1;
#    else
  return (pin < 32) ? ((GPIO.in >> pin) & 0x1)
                    : ((GPIO.in1.val >> (pin - 32)) & 0x1);
#    endif
}
static inline __attribute__((always_inline))
void directWriteLow(uint32_t pin) {
#    if CONFIG_IDF_TARGET_ESP32S31
  if (pin < 32)      { GPIO.out_w1tc.val  = ((uint32_t)1 << pin); }
  else if (pin < 64) { GPIO.out1_w1tc.val = ((uint32_t)1 << (pin - 32)); }
  else               { GPIO.out2_w1tc.val = ((uint32_t)1 << (pin - 64)); }
#    elif SOC_GPIO_PIN_COUNT <= 32 || CONFIG_IDF_TARGET_ESP32P4
  GPIO.out_w1tc.val = ((uint32_t)1 << pin);
#    else
  if (pin < 32) { GPIO.out_w1tc = ((uint32_t)1 << pin); }
  else          { GPIO.out1_w1tc.val = ((uint32_t)1 << (pin - 32)); }
#    endif
}
static inline __attribute__((always_inline))
void directWriteHigh(uint32_t pin) {
#    if CONFIG_IDF_TARGET_ESP32S31
  if (pin < 32)      { GPIO.out_w1ts.val  = ((uint32_t)1 << pin); }
  else if (pin < 64) { GPIO.out1_w1ts.val = ((uint32_t)1 << (pin - 32)); }
  else               { GPIO.out2_w1ts.val = ((uint32_t)1 << (pin - 64)); }
#    elif SOC_GPIO_PIN_COUNT <= 32 || CONFIG_IDF_TARGET_ESP32P4
  GPIO.out_w1ts.val = ((uint32_t)1 << pin);
#    else
  if (pin < 32) { GPIO.out_w1ts = ((uint32_t)1 << pin); }
  else          { GPIO.out1_w1ts.val = ((uint32_t)1 << (pin - 32)); }
#    endif
}
static inline __attribute__((always_inline))
void directModeInput(uint32_t pin)  { pinMode((uint8_t)pin, INPUT);  }
static inline __attribute__((always_inline))
void directModeOutput(uint32_t pin) { pinMode((uint8_t)pin, OUTPUT); }
#  else  // ESP8266
static inline __attribute__((always_inline))
bool directRead(uint32_t pin) {
  uint32_t mask = (1UL << pin);
  if (mask > 0x8000) { return GP16I & 0x01; }
  return (GPI & mask) ? true : false;
}
static inline __attribute__((always_inline))
void directWriteLow(uint32_t pin) {
  uint32_t mask = (1UL << pin);
  if (mask > 0x8000) { GP16O &= ~1; } else { GPOC = mask; }
}
static inline __attribute__((always_inline))
void directWriteHigh(uint32_t pin) {
  uint32_t mask = (1UL << pin);
  if (mask > 0x8000) { GP16O |= 1;  } else { GPOS = mask; }
}
static inline __attribute__((always_inline))
void directModeInput(uint32_t pin)  { pinMode((uint8_t)pin, INPUT);  }
static inline __attribute__((always_inline))
void directModeOutput(uint32_t pin) { pinMode((uint8_t)pin, OUTPUT); }
#  endif

// PROGMEM float-array access — plugin uses GFLT to apply EXEC_OFFSET
// to a const-float-array pointer (e.g. `*GFLT(&UVA_RESPONSIVITY[i])`).
// Native: array is directly readable as flash-mapped data, just
// pass the address through.
#  define GFLT(addr)                          (addr)

// Module-decl macros — plugin-only. Native: empty so the plugin
// descriptor block can be written ONCE without an `#if BUILD_AS_PLUGIN`
// gate. The whole block:
//
//   PUSH_OPTIONS
//   MODULE_DESCRIPTOR("NAME", TYPE, REV, ...)
//   MODULE_PART int32_t my_fn1(void);
//   MODULE_PART void    my_fn2(int x);
//   ...
//   MODULE_END
//   PULL_OPTIONS
//
// in native mode reduces to: nothing, nothing, plain forward decls,
// nothing, nothing. Plugin mode generates the FLASH_MODULE descriptor
// + section-attributed function decls in the .plugin.mod_part section.
//
// MODULE_DESCRIPTOR / MODULE_DESCRIPTOR6 / _8 / _10 are variadic
// no-ops so any descriptor signature absorbs cleanly. The plugin
// loader walks from MODULE_DESCRIPTOR to MODULE_END to find every
// MODULE_PART decl — they MUST appear inside that block in source
// order, which means dual drivers should NOT split the block with
// any `#if`-gated wrapper around it.
#  define PUSH_OPTIONS                        /* empty */
#  define PULL_OPTIONS                        /* empty */
#  define MODULE_PART                         /* empty */
#  define MODULE_END                          /* empty */
#  define MODULE_DESCRIPTOR(...)              /* empty */
#  define MODULE_DESCRIPTOR6(...)             /* empty */
#  define MODULE_DESCRIPTOR8(...)             /* empty */
#  define MODULE_DESCRIPTOR10(...)            /* empty */

// Sensor-name lookup — plugin's `Plugin_Get_SensorNames(buf, id)`
// fetches a display name from the BinPlugin runtime keyed on a
// numeric sensor-type ID. Native: rewrite as a pure conditional-
// expression macro returning a string literal directly.
//
// Why not a static inline function? The compat header is included
// at the very top of every dual-format driver, BEFORE Arduino.h /
// strcpy_P / PSTR / uint32_t are pulled in. A static-inline body
// that uses any of those breaks any dual driver that ends up
// compiled with BUILD_AS_PLUGIN=0 (because !BUILD_AS_PLUGIN drops
// the `#include "module.h"` that would have brought them in).
// The conditional-expression form below has no body to parse — it
// resolves entirely in the preprocessor / constant-fold phase.
//
// `buf` is unused (the macro returns a string literal directly).
// Call sites pass `s1` as a placeholder for ABI compatibility with
// the plugin form's char-buffer-fill semantic; in native it's
// silently elided.
#  ifndef iD_TEMPERATURE
#    define iD_TEMPERATURE                    1
#    define iD_PRESSURE                       2
#    define iD_HUMIDITY                       3
#    define iD_ABSOLUTE_HUMIDITY               4
#    define iD_DEWPOINT                       5
#    define iD_ILLUMINANCE                    6
#    define iD_DISTANCE                       7
#    define iD_ECO2                           8
#    define iD_TVOC                           9
#    define Plugin_Get_SensorNames(buf, id)                     \
       (((id) == iD_TEMPERATURE)        ? "Temperature"   :     \
        ((id) == iD_PRESSURE)           ? "Pressure"      :     \
        ((id) == iD_HUMIDITY)           ? "Humidity"      :     \
        ((id) == iD_ABSOLUTE_HUMIDITY)  ? "Abs.Humid"     :     \
        ((id) == iD_DEWPOINT)           ? "DewPoint"      :     \
        ((id) == iD_ILLUMINANCE)        ? "Illuminance"   :     \
        ((id) == iD_DISTANCE)           ? "Distance"      :     \
        ((id) == iD_ECO2)               ? "eCO2"          :     \
        ((id) == iD_TVOC)               ? "TVOC"          :     \
                                          "Sensor")
#  endif

// ICONST — plugin uses this for integer constants accessed via
// PROGMEM (similar to FLTC). Native: integers are inline literals,
// no PROGMEM detour needed. Just pass the value through.
#  define ICONST(x)                           (x)

// Integer division — plugin uses tmod__udivsi3 (jt[174-ish]) for
// unsigned int32 division. Native: hardware /.
#  define tmod__udivsi3(a, b)                 ((uint32_t)(a) / (uint32_t)(b))

// 64-bit multiply / float→uint conversion / float multiply —
// plugin's `tmod__muldi3 / tmod__fixunssfsi / tmod__mulsf3` route
// through softfloat / softint jumptable wrappers (jt[82], jt[83],
// jfmul). Native: hardware ops.
#  define tmod__muldi3(a, b)                  ((int64_t)(a) * (int64_t)(b))
#  define tmod__fixunssfsi(x)                 ((uint32_t)(float)(x))
#  define tmod__mulsf3(a, b)                  ((float)(a) * (float)(b))
#  define tmod__umodsi3(a, b)                 ((uint32_t)(a) % (uint32_t)(b))

// TasmotaGlobal access — plugin uses pointer (`->`); native uses
// member-access (`.`). Drivers that touch TasmotaGlobal in shared
// code should `#if BUILD_AS_PLUGIN`-branch the access (see
// xsns_14_sht3x_dual.cpp's SHT3X_Show for an example).

#endif  // !BUILD_AS_PLUGIN

// --------------------------------------------------------------------
// Bus-pointer helper (mode-independent). Some chip-driver classes
// (e.g. Adafruit_TCS34725) accept a `TwoWire *` to pin themselves
// to a specific I2C bus. `_DUAL_WIRE_FOR(bus)` resolves to &Wire or
// &Wire1 by index — works in plugin AND native mode. ESP8266 only
// has &Wire so it always returns that.
// Plugin mode: `&Wire` would be the address of the plugin-host
// firmware's object, not the running firmware's — take the bus
// objects from the jumptable (jt[0] = &Wire, jt[1] = &Wire1).
// --------------------------------------------------------------------
#ifndef _DUAL_WIRE_FOR
#  if BUILD_AS_PLUGIN
#    define _DUAL_WIRE_FOR(bus)               ((bus) == 1 ? jWire1 : jWire)
#  elif defined(ESP32)
#    define _DUAL_WIRE_FOR(bus)               ((bus) == 1 ? &Wire1 : &Wire)
#  else
#    define _DUAL_WIRE_FOR(bus)               (&Wire)
#  endif
#endif

// --------------------------------------------------------------------
// Per-driver heap-state allocator macros.
//
// `DUAL_ALLOCMEM(name)` and `DUAL_RETMEM(name)` mirror plugin's
// `ALLOCMEM` / `RETMEM` semantics for the native side. `name` is the
// stem used for the state struct and pointer:
//
//   typedef struct { … } sht3x_state_t;
//   static sht3x_state_t *sht3x_state = nullptr;
//   DUAL_ALLOCMEM(sht3x);   // expands to lazy-calloc + return -1 on OOM
//   DUAL_RETMEM(sht3x);     // expands to free + null-out
//
// Each call ends in `;` so call sites with or without trailing `;`
// both compile. Use these inside a per-driver `#if !BUILD_AS_PLUGIN`
// block to bind ALLOCMEM/RETMEM to the right state.
// --------------------------------------------------------------------
#if !BUILD_AS_PLUGIN
#  define DUAL_ALLOCMEM(name) \
       if (!name##_state) name##_state = (name##_state_t *)calloc(1, sizeof(name##_state_t)); \
       if (!name##_state) return -1;
#  define DUAL_RETMEM(name) \
       if (name##_state) { free(name##_state); name##_state = nullptr; }
#endif

#endif  // DUAL_FORMAT_COMPAT_H
