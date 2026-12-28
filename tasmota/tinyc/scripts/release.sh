#!/bin/bash
# release.sh — build the 4 standard TinyC firmware binaries, bundle the IDE,
# and update the GitHub "testing" pre-release on gemu2015/Sonoff-Tasmota.
#
# Designed so a release is one command:
#
#   ./release.sh                          # build all + bundle IDE + update release notes + upload
#   ./release.sh --skip-build             # reuse existing bins in $TASMOTA_ROOT/build_output/firmware
#   ./release.sh --skip-upload            # build + bundle only, leave GitHub alone
#   ./release.sh --skip-doccheck          # release even though check_docs.mjs found something
#   ./release.sh --dry-run                # show what would happen, do nothing
#   ./release.sh --notes /path/to/x.md    # use this file as the new "Changes in vX.Y.Z" section
#                                         # instead of the CHANGELOG.md entry
#
# Release notes come from tasmota/tinyc/CHANGELOG.md (gemu2015/Sonoff-Tasmota#122):
# the entry "## X.Y.Z — date" for the version in TC_RELEASE becomes "Changes in
# vX.Y.Z", followed by the four previous entries and a link to the full file. No
# entry → the release stops. The body is rebuilt from the CHANGELOG every time,
# so the GitHub text can no longer drift from it.
#
# Requirements: pio, gh (logged in), node, python3, gzip.

set -euo pipefail

# ─────────── Configuration ───────────────────────────────────────────────────
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
# After the May-2026 in-tree relocation, the canonical layout is:
#   tasmota/tinyc/scripts/release.sh   ← $SCRIPT_DIR
#   tasmota/tinyc/                     ← $TINYC_DIR (TinyC_Reference*.md, tinyc_ide.html.gz, examples/, …)
#   tasmota/tinyc/idesrc/              ← $IDE_SRC_DIR (bundle.py, src/, index.html)
#   <repo-root>                        ← $TASMOTA_ROOT
TINYC_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
IDE_SRC_DIR="$TINYC_DIR/idesrc"
TASMOTA_ROOT="${TASMOTA_ROOT:-$(cd "$TINYC_DIR/../.." && pwd)}"
TC_RELEASE_HEADER="$TASMOTA_ROOT/tasmota/include/xdrv_124_tinyc_vm.h"
RELEASE_REPO="${RELEASE_REPO:-gemu2015/Sonoff-Tasmota}"
RELEASE_TAG="${RELEASE_TAG:-testing}"
# Branch (or commit) the rolling tag is moved to on every release. GitHub sorts
# releases by the date of the tagged commit, so a tag left on an old commit put
# the newest test build below older ones ("May 8", mi-hol 27.09.2026).
RELEASE_TARGET="${RELEASE_TARGET:-$(git -C "$(dirname "$0")" rev-parse --abbrev-ref HEAD 2>/dev/null || echo universal)}"
CHANGELOG="$TINYC_DIR/CHANGELOG.md"
CHANGELOG_URL="https://github.com/$RELEASE_REPO/blob/universal/tasmota/tinyc/CHANGELOG.md"
PREV_ENTRIES=4          # older CHANGELOG entries shown below the current one

# Standard firmware targets (env name in platformio_override.ini). The ESP32
# targets now ship with Matter (USE_MATTER_C) — at ~57 kB it fits where HomeKit
# (~156 kB) did not, so testers can pair over Apple Home / Google / Alexa.
# ESP8266 ships again as of 1.6.42: the output-program HWDT — tc_syscall scratch
# buffers overflowing the loop-task stack — is fixed (buffers moved to heap, 53cd18108),
# so a lean ESP8266 build (env tinyc8266-4M) runs basic TinyC programs again. It is
# RAM+flash bound (no Matter / LVGL / camera) and ships .bin + .bin.gz only — no
# .factory.bin (ESP8266 has no separate safeboot/factory image; the .bin is the full one).
STD_TARGETS=(
  tinyc32-4M-plain # ESP32 4MB classic WROOM — plain (no Matter / no camera / no HomeKit)
  # tinyc32-4M-cam # ESP32 4MB WROVER + PSRAM — Matter + camera. EXCLUDED: the
  #                # Matter+camera build overflows internal DRAM (dram0_0_seg by
  #                # ~2 KB as of 1.6.58); not shippable on the 4M WROVER until
  #                # something big moves out of DRAM. Re-enable when it links.
  tinyc32s3-plugin # ESP32-S3 16MB flash, Matter as plugin only (ships as tinyc32s3.bin, see asset_name); camera + LVGL + USB host with hub support
  tinyc32c3        # ESP32-C3           (Matter as plugin only)
  tinyc32c6        # ESP32-C6           (Matter as plugin only)
  tinyc32-p4-full  # ESP32-P4 16MB+PSRAM — FULL: DSI display + LVGL, MIPI camera, audio; Matter as plugin only
  tinyc8266-4M     # ESP8266 4MB — lean (no Matter / LVGL / camera); HWDT fix, runs basic programs
  tinyc32s3-eth-guard   # ESP32-S3 16MB + Ethernet (W5500) + EEBUS Steuerbox (xdrv_126), for Andreas' users (docs/EEBUS_ETHERNET.md)
  tinyc32s3-eth-steuve  # same with the SteuVE driver (xdrv_128); the two drivers exclude each other
  tinyc32s3-eth-smgw    # ESP32-S3 16MB + Ethernet (W5500) + SD for the SMGW reader (Andreas, docs/smgw/); no EEBUS driver, no FTP server
  tinyc32s31       # ESP32-S31 16MB + OPI PSRAM (first image 1.6.88); built with its own platform in an isolated PlatformIO core, see pio_cmd
)

# The S31 needs platform espressif32 2026.11.60 (IDF 6.1), which must not share a core directory with the other platforms
# (it replaces their packages). It has its own core and venv, set up like the C5 build.
pio_cmd() {
  case "$1" in
    tinyc32s31) echo "PLATFORMIO_CORE_DIR=$HOME/pio_c5_core $HOME/pio_c5_venv/bin/pio" ;;
    *)          echo "pio" ;;
  esac
}

# Build environment -> name of the shipped file. No release image has an engine built in that exists as a plugin (Matter, PicoTTS, I2S audio;
# 23.12.2026). The local environment tinyc32s3 still has Matter built in (other local environments extend it) and is NOT released.
asset_name() {
  case "$1" in
    tinyc32s3-plugin) echo tinyc32s3 ;;
    tinyc32s3)        die "tinyc32s3 has Matter built in, release tinyc32s3-plugin" ;;
    *)                echo "$1" ;;
  esac
}

# ─────────── Argument parsing ────────────────────────────────────────────────
SKIP_BUILD=false
SKIP_UPLOAD=false
SKIP_DOCCHECK=false
DRY_RUN=false
NOTES_FILE=""
VERSION_OVERRIDE=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --skip-build)   SKIP_BUILD=true; shift ;;
    --skip-upload)  SKIP_UPLOAD=true; shift ;;
    --skip-doccheck) SKIP_DOCCHECK=true; shift ;;
    --dry-run)      DRY_RUN=true; shift ;;
    --notes)        NOTES_FILE="$2"; shift 2 ;;
    --version)      VERSION_OVERRIDE="$2"; shift 2 ;;
    -h|--help)
      sed -n '2,/^set -e/p' "$0" | sed 's/^# \?//; s/^#//'
      exit 0 ;;
    *)
      echo "Unknown arg: $1" >&2
      echo "Use --help for usage." >&2
      exit 2 ;;
  esac
done

# ─────────── Helpers ─────────────────────────────────────────────────────────
log()  { printf '\033[1;36m[release]\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m[release]\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31m[release]\033[0m %s\n' "$*" >&2; exit 1; }
run()  {
  if $DRY_RUN; then
    printf '\033[2m[dry-run]\033[0m %s\n' "$*"
  else
    eval "$@"
  fi
}

# Extract firmware version from xdrv_124_tinyc_vm.h `#define TC_RELEASE "x.y.z"`
# (single source of truth for the firmware build the testers flash). The legacy
# IDE-side TINYC_RELEASE in idesrc/src/opcodes.js follows a separate counter and
# is not what users see in the device banner — bundle.py auto-injects TC_RELEASE
# into the IDE at bundle time, so both stay in sync.
extract_version() {
  if [[ -n "$VERSION_OVERRIDE" ]]; then
    echo "$VERSION_OVERRIDE"
    return
  fi
  [[ -f "$TC_RELEASE_HEADER" ]] || die "TC_RELEASE header not found: $TC_RELEASE_HEADER"
  grep -E '^[[:space:]]*#define[[:space:]]+TC_RELEASE\b' "$TC_RELEASE_HEADER" \
    | head -1 \
    | sed -E 's|^[^"]*"([^"]+)".*|\1|'
}

# CHANGELOG.md: version numbers of all single-version entries, newest first
changelog_versions() {
  awk '/^## [0-9]+\.[0-9]+\.[0-9]+ — / { print $2 }' "$CHANGELOG"
}

# CHANGELOG.md entry of version $1 as a release-notes section:
# "### Changes in vX.Y.Z (date):" + its bullets. Prints nothing if absent.
changelog_section() {
  awk -v v="$1" '
    /^## / || /^---/ { if (inside) exit }
    /^## / && $2 == v && $3 == "—" { inside = 1; printf "### Changes in v%s (%s):\n", v, $4; next }
    # drop the blank lines around the entry, keep the ones inside it
    inside && /^[[:space:]]*$/ { if (text) blank++; next }
    inside { while (blank > 0) { print ""; blank-- } print; text = 1 }
  ' "$CHANGELOG"
}

VERSION="$(extract_version)"
[[ -n "$VERSION" ]] || die "Could not extract TINYC_RELEASE from src/opcodes.js"
TODAY="$(date +%F)"

log "Release version: v$VERSION  ($TODAY)"
log "Target repo:     $RELEASE_REPO  (tag: $RELEASE_TAG)"
log "Tasmota root:    $TASMOTA_ROOT"

# ─────────── Sanity checks ───────────────────────────────────────────────────
[[ -d "$TASMOTA_ROOT" ]] || die "TASMOTA_ROOT does not exist: $TASMOTA_ROOT"
[[ -d "$TINYC_DIR" ]]    || die "TINYC_DIR does not exist: $TINYC_DIR"

if ! $SKIP_BUILD; then
  command -v pio >/dev/null || die "pio (PlatformIO) not in PATH"
fi
if ! $SKIP_UPLOAD; then
  command -v gh >/dev/null || die "gh (GitHub CLI) not in PATH"
  if ! $DRY_RUN; then
    gh auth status >/dev/null 2>&1 || die "gh is not authenticated — run 'gh auth login'"
  fi
fi

FW_DIR="$TASMOTA_ROOT/build_output/firmware"
STAGE_DIR="/tmp/tinyc_release_v${VERSION}"

# ─────────── Check the reference tables ──────────────────────────────────────
# The VM-limits table drifted from the #defines for several releases, and the
# "Differences from Standard C" table called two shipped features unsupported —
# nobody reads a 6000-line reference front to back, so nothing caught it. This
# does, in well under a second. Deliberately BEFORE the firmware build: a doc
# problem should cost seconds, not a full pio run.
# Fatal by design — shipping a reference that contradicts the firmware is worse
# than a late release. Override with --skip-doccheck when a finding is known and
# the release cannot wait.
if $DRY_RUN; then
  printf '\033[2m[dry-run]\033[0m node %s\n' "$TINYC_DIR/scripts/check_docs.mjs"
elif $SKIP_DOCCHECK; then
  warn "Skipping reference-table check (--skip-doccheck)"
else
  command -v node >/dev/null || die "node not in PATH (needed to check the reference tables)"
  log "Checking reference tables against the chapters, the #defines and each other…"
  node "$TINYC_DIR/scripts/check_docs.mjs" \
    || die "check_docs.mjs found inconsistencies (above) — fix them, or pass --skip-doccheck"
  # The README version line went stale for 22 releases (1.6.46 while shipping
  # 1.6.68, #122). Both READMEs must name the version being released.
  for readme in README.md README_DE.md; do
    grep -q "v$VERSION\*\*" "$TINYC_DIR/$readme" \
      || die "$readme does not name v$VERSION in its 'Current firmware' line — update it, or pass --skip-doccheck"
  done
fi

# ─────────── Recompile TinyC examples + regenerate the download index ────────
# Keep bytecode/*.tcb fresh (current compiler/ABI) and bytecode/index.txt — the
# repo download list the device fetches — complete, so a release never ships
# stale or missing example binaries. Cheap; runs every time, honors --dry-run.
if $DRY_RUN; then
  printf '\033[2m[dry-run]\033[0m node %s\n' "$TINYC_DIR/scripts/compile_examples.mjs"
else
  command -v node >/dev/null || die "node not in PATH (needed to compile TinyC examples)"
  log "Recompiling TinyC examples + regenerating bytecode/index.txt…"
  node "$TINYC_DIR/scripts/compile_examples.mjs" || die "compile_examples.mjs failed"
  if command -v git >/dev/null && \
     [[ -n "$(git -C "$TASMOTA_ROOT" status --porcelain tasmota/tinyc/bytecode 2>/dev/null)" ]]; then
    log "  NOTE: bytecode/ changed — commit the refreshed .tcb + index.txt so devices fetch them."
  fi
fi

# ─────────── Build firmware ──────────────────────────────────────────────────
if $SKIP_BUILD; then
  log "Skipping build (--skip-build) — reusing $FW_DIR"
else
  log "Building ${#STD_TARGETS[@]} firmware targets sequentially…"
  cd "$TASMOTA_ROOT"
  for env in "${STD_TARGETS[@]}"; do
    log "  → $env"
    if $DRY_RUN; then
      printf '\033[2m[dry-run]\033[0m pio run -e %s\n' "$env"
    else
      # PlatformIO writes a final summary line; tail keeps the log readable.
      PIO="$(pio_cmd "$env")"
      if ! eval "$PIO run -e '$env'" 2>&1 | tail -8; then
        # After custom_sdkconfig rebuilt the Arduino libraries (or the platform package was refreshed) the first run can fail
        # (checkprogsize, "has been removed"); a second run passes. Try once more before giving up.
        warn "Build failed for env $env — trying once more"
        if ! eval "$PIO run -e '$env'" 2>&1 | tail -8; then
          die "Build failed for env $env — see output above"
        fi
      fi
    fi
  done
fi

# ─────────── Bundle IDE ──────────────────────────────────────────────────────
log "Bundling IDE (tinyc_ide.html.gz)…"
# bundle.py chdirs to its own directory (idesrc/) and writes both
# tinyc_ide.html and tinyc_ide.html.gz there, then copies the .gz up to
# tasmota/tinyc/ so it ends up next to the docs and README. We invoke it
# directly to avoid the bundle.sh wrapper assuming a flat layout.
run "python3 '$IDE_SRC_DIR/bundle.py' --gzip | tail -8"

IDE_GZ="$TINYC_DIR/tinyc_ide.html.gz"
[[ -f "$IDE_GZ" ]] || $DRY_RUN || die "IDE bundle missing: $IDE_GZ"

# ─────────── Stage assets ────────────────────────────────────────────────────
log "Staging assets in $STAGE_DIR"
run "rm -rf '$STAGE_DIR'"
run "mkdir -p '$STAGE_DIR'"

for env in "${STD_TARGETS[@]}"; do
  src="$FW_DIR/${env}.bin"
  [[ -f "$src" ]] || $DRY_RUN || die "Missing $src"
  if [[ "$env" == tinyc8266* ]]; then
    # ESP8266: ship .bin (OTA / esptool) + .bin.gz (compressed OTA). No .factory.bin —
    # ESP8266 has no separate safeboot/factory image; the .bin is the full one.
    run "cp '$src' '$STAGE_DIR/'"
    [[ -f "${src}.gz" ]] && run "cp '${src}.gz' '$STAGE_DIR/'"
  else
    # ESP32 family: ship .bin (OTA) + .factory.bin (esptool / web installer)
    [[ -f "${src%.bin}.factory.bin" ]] || $DRY_RUN || die "Missing ${src%.bin}.factory.bin"
    asset="$(asset_name "$env")"
    run "cp '$src' '$STAGE_DIR/${asset}.bin'"
    run "cp '${src%.bin}.factory.bin' '$STAGE_DIR/${asset}.factory.bin'"
  fi
done

# Matter only as a plugin, in every image (the engine costs ~33 KB of static RAM, used or not): S3/C3/C6/P4 load
# MATTERF. _32 = Xtensa (S3), _32r = RISC-V (C3, C6 and P4 — the P4 accepts the
# soft-float module). Built by tasmota/Plugins/build_plugin.py, audited there.
PLUGIN_DIR="$FW_DIR/Plugins/ESP32"
# I2SAUDIO_32 is the audio plugin (module 42: audioPlay/audioSay/i2s*, mic level). In this
# firmware the built-in I2S audio is OFF (USE_BINPLUGINS), so audio I/O needs this plugin.
# PICOTTS_32 / _32r (P4, S31) is the text-to-speech engine (SVOX Pico) as a plugin: spoken text (I2STTS) needs it unless the
# firmware was built with -DTINYC_TTS. Docs: docs/PICOTTS_PLUGIN.md.
for plg in TENSILICA/MATTERF_32.bin RISC/MATTERF_32r.bin TENSILICA/I2SAUDIO_32.bin TENSILICA/PICOTTS_32.bin RISC/PICOTTS_32r.bin; do
  [[ -f "$PLUGIN_DIR/$plg" ]] || $DRY_RUN \
    || die "Missing $PLUGIN_DIR/$plg — build it: python3 tasmota/Plugins/build_plugin.py --plugin USE_MATTER_FULL_MOD --cpu esp32 / esp32_riscv"
  run "cp '$PLUGIN_DIR/$plg' '$STAGE_DIR/'"
done

# S31 audio plugin (RISC-V, hard float; build: tasmota/Plugins/build_plugin.py --plugin USE_I2S_MOD --cpu esp32_riscv --force)
[[ -f "$PLUGIN_DIR/RISC/I2SAUDIO_32r.bin" ]] || $DRY_RUN || die "Missing $PLUGIN_DIR/RISC/I2SAUDIO_32r.bin"
run "cp '$PLUGIN_DIR/RISC/I2SAUDIO_32r.bin' '$STAGE_DIR/'"

# IDE + docs
run "cp '$IDE_GZ' '$STAGE_DIR/'"
run "cp '$TINYC_DIR/docs/MATTER_PLUGIN.md'    '$STAGE_DIR/'"
run "cp '$TINYC_DIR/docs/PICOTTS_PLUGIN.md'   '$STAGE_DIR/'"
run "cp '$TINYC_DIR/docs/PICOTTS_PLUGIN_DE.md' '$STAGE_DIR/'"
run "cp '$TINYC_DIR/docs/MATTER_PLUGIN_DE.md' '$STAGE_DIR/'"
run "cp '$TINYC_DIR/TinyC_Reference.md'    '$STAGE_DIR/'"
run "cp '$TINYC_DIR/TinyC_Reference_DE.md' '$STAGE_DIR/'"
# SMGW reader (tinyc32s3-eth-smgw): ONE zip with every file the user needs besides the image (Andreas, 25.11.2026), so nothing
# is downloaded one by one and Windows cannot append ".txt" to a .tc. Folder "1-SD-Karte" goes onto the SD card as it is
# (names without version), "2-TinyC-IDE-Slots" is loaded into slots 0..4 through the IDE.
SMGW_DOCS="$TINYC_DIR/docs/smgw"
SMGW_ZIP_DIR="$STAGE_DIR/_smgw_zip/SMGW-Dateien"
run "mkdir -p '$SMGW_ZIP_DIR/1-SD-Karte' '$SMGW_ZIP_DIR/2-TinyC-IDE-Slots'"
run "cp '$SMGW_DOCS/smgw.html.gz' '$SMGW_DOCS/smgw_kosten.html.gz' '$SMGW_DOCS/smgw_evu.html.gz' '$SMGW_DOCS/smgw_hm.html.gz' '$IDE_GZ' '$SMGW_ZIP_DIR/1-SD-Karte/'"
run "cp '$SMGW_DOCS'/slot0-smgw_*.tc '$SMGW_DOCS'/slot1-smgwweb_*.tc '$SMGW_DOCS'/slot2-smgwkosten_*.tc '$SMGW_DOCS'/slot3-smgw_evu_*.tc '$SMGW_DOCS'/slot4-smgw_hm_*.tc '$SMGW_ZIP_DIR/2-TinyC-IDE-Slots/'"
run "cp '$SMGW_DOCS'/VERSION-*.txt '$SMGW_DOCS/README.md' '$SMGW_DOCS'/ANLEITUNG-SMGW-Leser_*.pdf '$SMGW_DOCS'/Muster-15min-Werte_*.xlsx '$SMGW_ZIP_DIR/'"
run "(cd '$STAGE_DIR/_smgw_zip' && zip -q -r '$STAGE_DIR/tinyc32s3-eth-smgw-dateien.zip' SMGW-Dateien)"
run "rm -rf '$STAGE_DIR/_smgw_zip'"
# EEBUS images (tinyc32s3-eth-*): the pages the drivers read from the file system, the guide and the SteuVE description
run "cp '$TINYC_DIR/docs/EEBUS_ETHERNET.md' '$STAGE_DIR/'"
run "cp '$TASMOTA_ROOT/tasmota/tasmota_xdrv_driver/steuerbox.html' '$STAGE_DIR/'"
run "cp '$TASMOTA_ROOT/tasmota/tasmota_xdrv_driver/steuve.html' '$STAGE_DIR/'"
run "cp '$TASMOTA_ROOT/info/xdrv_128_eebus_steuve.md' '$STAGE_DIR/'"
# ESP-NOW wall button for an ESP12 (bare ESP8266, Arduino sketch, own PlatformIO project in tools/espnow_button_esp8266): the binary
# is built here (unless --skip-build, then the last build is taken) and shipped with the wiring / first-start guides (EN/DE).
BTN_DIR="$TASMOTA_ROOT/tools/espnow_button_esp8266"
if ! $SKIP_BUILD && ! $DRY_RUN; then
  log "Building the ESP-NOW button (ESP8266 sketch)"
  ( cd "$BTN_DIR" && pio run -e esp01_1m 2>&1 | tail -3 ) || die "ESP-NOW button build failed"
fi
if [[ -f "$BTN_DIR/.pio/build/esp01_1m/firmware.bin" ]] || $DRY_RUN; then
  run "cp '$BTN_DIR/.pio/build/esp01_1m/firmware.bin' '$STAGE_DIR/espnow_button_esp8266.bin'"
  run "cp '$BTN_DIR/ESPNOW_BUTTON_ESP12.md' '$BTN_DIR/ESPNOW_BUTTON_ESP12_DE.md' '$STAGE_DIR/'"
else
  warn "ESP-NOW button binary not found ($BTN_DIR/.pio/build/esp01_1m/firmware.bin): not in this release"
fi
# File manager: the page goes to /filemanager.html on the file system, the program (any slot) is started with TinyCRun
run "cp '$TINYC_DIR/examples/filemanager.html' '$STAGE_DIR/'"
run "cp '$TINYC_DIR/bytecode/filemanager.tcb' '$STAGE_DIR/'"

# ─────────── Build release notes ─────────────────────────────────────────────
# Local only (files under $STAGE_DIR), so this also runs with --dry-run.
mkdir -p "$STAGE_DIR"
NEW_SECTION="$STAGE_DIR/_new_section.md"
COMBINED_NOTES="$STAGE_DIR/_release_body.md"

if [[ -n "$NOTES_FILE" ]]; then
  [[ -f "$NOTES_FILE" ]] || die "Notes file not found: $NOTES_FILE"
  cp "$NOTES_FILE" "$NEW_SECTION"
  log "Release notes: $NOTES_FILE (--notes)"
else
  [[ -f "$CHANGELOG" ]] || die "CHANGELOG not found: $CHANGELOG"
  changelog_section "$VERSION" > "$NEW_SECTION"
  [[ -s "$NEW_SECTION" ]] \
    || die "CHANGELOG.md has no entry '## $VERSION — <date>' — add it (tinyc/CLAUDE.md §12), or pass --notes"
  log "Release notes: CHANGELOG.md entry for $VERSION"
fi

# Header (fixed text), the current entry, the previous ones, then the link.
cat > "$COMBINED_NOTES" <<HEADER
## TinyC Test Firmware v$VERSION — $TODAY

**For testers only** — may contain experimental features.

### Included targets:
| File | Description |
|------|-------------|
| \`tinyc32-4M-plain.bin\` / \`.factory.bin\` | ESP32 4MB classic WROOM — plain (no Matter / no camera) |
| \`tinyc32s3.bin\` / \`.factory.bin\` | ESP32-S3 — Matter as a **plugin** (about 33 KB more RAM) + camera + **LVGL** GUI + **USB host** on the OTG socket (flash drive as \`/usb\`, USB audio stick, FTDI, behind a hub; see \`USB_HOST.md\`). Partition table with the \`custom\` plugin partition |
| \`tinyc32c3.bin\` / \`.factory.bin\` | ESP32-C3 — Matter as plugin |
| \`tinyc32c6.bin\` / \`.factory.bin\` | ESP32-C6 — Matter as plugin |
| \`tinyc32-p4-full.bin\` / \`.factory.bin\` | ESP32-P4 16MB+PSRAM — **FULL**: DSI display + **LVGL**, MIPI camera, audio; Matter as plugin |
| \`tinyc8266-4M.bin\` / \`.bin.gz\` | **ESP8266** 4MB — lean (no Matter / LVGL / camera); runs basic TinyC programs (HWDT fix). Flash the \`.bin\` (OTA/esptool); no \`.factory.bin\` |
| \`tinyc32s3-eth-guard.bin\` / \`.factory.bin\` | **EEBUS Steuerbox** on an ESP32-S3 16MB with **Ethernet (W5500)**, e.g. Waveshare ESP32-S3-ETH — no camera / Matter / LVGL. Page \`steuerbox.html\` goes into the file system. See \`EEBUS_ETHERNET.md\` |
| \`tinyc32s3-eth-steuve.bin\` / \`.factory.bin\` | **EEBUS SteuVE** (controllable consumer), same hardware; page \`steuve.html\`. The two EEBUS drivers exclude each other, hence two images |
| \`tinyc32s3-eth-smgw.bin\` / \`.factory.bin\` | **SMGW reader** (smart meter gateway over the HAN socket) on the Waveshare ESP32-S3-ETH: SD card (SPI), web password note on the main page, mDNS \`smgw.local\`. **No fixed LAN or Wi-Fi address** (DHCP): connect over Wi-Fi first, then set the LAN address for your gateway on the reader page (tab settings) or with \`EthIPAddress\`. No MQTT or location preset, **no FTP server**. Scripts and pages: everything in one download, \`tinyc32s3-eth-smgw-dateien.zip\` (SD card folder, slot scripts, guide), see \`docs/smgw/\` README |
| \`tinyc32s31.bin\` / \`.factory.bin\` | **ESP32-S31** (16 MB flash + OPI PSRAM, 320 MHz), first test image: ES8389 audio codec (plugin \`I2SAUDIO_32r.bin\`), USB flash drive as \`/usb\`, SD card, BLE; no camera yet. The layout has no plugin partition: run \`chkpt a4\` once before loading the plugin |
| \`EEBUS_ETHERNET.md\`, \`steuerbox.html\`, \`steuve.html\`, \`xdrv_128_eebus_steuve.md\` | Guide (EN/DE), the two pages, SteuVE description |
| \`MATTERF_32.bin\` / \`MATTERF_32r.bin\` | Matter plugin — \`_32\` for the S3, \`_32r\` for C3 / C6 / P4 |
| \`I2SAUDIO_32r.bin\` | Audio plugin for the ESP32-S31 (ES8389 codec) and ESP32-P4 (RISC-V); same installation as \`I2SAUDIO_32.bin\` |
| \`I2SAUDIO_32.bin\` | Audio plugin (S3/ESP32): audio I/O needs it, the built-in I2S audio is off in these builds. Load like the Matter plugin, tick "Autostart plugins at boot" — see tasmota/tinyc/dfrobot/ANLEITUNG.md |
| \`PICOTTS_32.bin\` | Text-to-speech plugin (S3/ESP32): \`I2STTS\` speaks with it, no special firmware needed. Needs \`I2SAUDIO_32.bin\` and the voice files, see PICOTTS_PLUGIN.md |
| \`PICOTTS_32r.bin\` | Text-to-speech plugin for the ESP32-P4 and ESP32-S31 (RISC-V). ⚠️ The P4 firmware no longer has the speech engine built in. Needs \`I2SAUDIO_32r.bin\` |
| \`MATTER_PLUGIN.md\` / \`_DE.md\` | How to install the Matter plugin, EN/DE |
| \`PICOTTS_PLUGIN.md\` / \`_DE.md\` | How to install the speech plugin, EN/DE |
| \`espnow_button_esp8266.bin\`, \`ESPNOW_BUTTON_ESP12.md\` / \`_DE.md\` | **ESP-NOW wall button** for a bare ESP-12 (ESP8266, Arduino sketch, not Tasmota): receiver, channel and button code are entered on a web form (config mode, captive portal), one file for every button. Wiring, flashing (\`esptool ... write-flash --flash-mode dout 0x0\`) and first start in the guide. Receiver: \`gm24g_lamp.tc\` |
| \`tinyc_ide.html.gz\` | Browser IDE (upload to filesystem) |
| \`filemanager.html\`, \`filemanager.tcb\` | File manager (Flash / SD / USB, rename, edit, \`.pvs\` → CSV): put both on the file system, \`TinyCRun 1 /filemanager.tcb\` (any slot), button "File Manager" on the main page. Needs this release's firmware |
| \`TinyC_Reference.md\` / \`_DE.md\` | Documentation EN/DE |

**Matter** (Apple Home / Google / Alexa): the S3 (\`tinyc32s3.bin\`), C3, C6 and P4
builds load it as a plugin (\`MATTERF_32.bin\` for the S3, \`MATTERF_32r.bin\` for the
others), no image has it built in: the engine would cost every device about 33 KB of
RAM, used or not. ⚠️ \`tinyc32s3-matter.bin\` (S3 with Matter built in) is no longer
released; \`MATTER_PLUGIN.md\` describes the change without pairing again. Installing the plugin
formats the file system; follow \`MATTER_PLUGIN.md\` step by step. After that a
script defines the device (see \`matter_*.tc\` examples); open pairing from the
\`/mt\` web page (Bind) and add the QR in your controller app.

### How to flash:
- OTA: Firmware Upgrade → Upload \`.bin\` file
- ⚠️ **Settings ID:** builds after 1.6.75 use the same ID (4617) as official Tasmota and ottelo's images, so the settings are KEPT when you switch between them. TinyC builds up to 1.6.75 carry the ID 5002. **Coming from a build with another ID** (ours up to 1.6.75, or another fork) the saved settings do not fit, so the device starts with **default settings, Wi-Fi included**, and without Wi-Fi it opens an open access point named like \`sonoff-1234\` (\`sonoff\` is our builds' default topic, plus four digits; \`http://192.168.4.1\`): enter the Wi-Fi again. Make a backup first (\`Backup Configuration\`). On an ESP32 the first upload goes into Safeboot, where the same file has to be uploaded a second time — wait until it is done, that page shows no progress.
- Factory install: Use \`.factory.bin\` with esptool or web installer
- Upload \`tinyc_ide.html.gz\` via Tasmota file manager (Consoles → Manage File System),
  or run \`TinyCIde\` in the console — a firmware flash does **not** replace the IDE

HEADER
cat "$NEW_SECTION" >> "$COMBINED_NOTES"
echo "" >> "$COMBINED_NOTES"

n=0
for v in $(changelog_versions | awk -v cur="$VERSION" 'seen { print } $0 == cur { seen = 1 }'); do
  [[ $n -lt $PREV_ENTRIES ]] || break
  changelog_section "$v" >> "$COMBINED_NOTES"
  echo "" >> "$COMBINED_NOTES"
  n=$((n + 1))
done
echo "**All versions and the syscall-ABI table:** [CHANGELOG.md]($CHANGELOG_URL)" >> "$COMBINED_NOTES"

log "Release body: $COMBINED_NOTES ($(wc -c < "$COMBINED_NOTES" | tr -d ' ') bytes, $n older entries)"

# ─────────── Upload to GitHub ────────────────────────────────────────────────
if $SKIP_UPLOAD; then
  log "Skipping upload (--skip-upload). Staged artifacts in $STAGE_DIR"
  exit 0
fi

log "Recreating GitHub release '$RELEASE_TAG' on $RELEASE_REPO (tag -> $RELEASE_TARGET) …"

# Dedupe by basename — `*.bin.gz` and `*.gz` would otherwise both match the
# ESP8266 .gz and GitHub 404s on the second upload.
# (Plain string list — macOS ships bash 3.2, no associative arrays.)
SEEN_LIST=" "
UPLOAD_ASSETS=()
for f in "$STAGE_DIR"/*.bin "$STAGE_DIR"/*.bin.gz "$STAGE_DIR"/*.gz "$STAGE_DIR"/*.md "$STAGE_DIR"/*.html "$STAGE_DIR"/*.zip "$STAGE_DIR"/*.tcb; do   # *.html: steuerbox.html / steuve.html (EEBUS images)
  [[ -f "$f" ]] || continue
  base="$(basename "$f")"
  case "$base" in
    _*) continue ;;            # internal helper files (_stub.md, _release_body.md, …)
  esac
  case "$SEEN_LIST" in
    *" $base "*) continue ;;
  esac
  SEEN_LIST="$SEEN_LIST$base "
  UPLOAD_ASSETS+=("$f")
done

# An empty array trips `set -u` in macOS bash 3.2 on the loop below — which is
# exactly what a --dry-run looks like (nothing is staged). Stop cleanly instead.
if [[ ${#UPLOAD_ASSETS[@]} -eq 0 ]]; then
  $DRY_RUN && { log "Dry run: nothing staged — stopping before the upload."; exit 0; }
  die "No assets staged in $STAGE_DIR"
fi

# No home WLAN credentials in anything public: a locally built safeboot in
# variants/tasmota/ carries them into every factory image (1.6.46–1.6.68 did).
CREDS_HEADER="$TASMOTA_ROOT/tasmota/user_config_override.h"
if [[ -f "$CREDS_HEADER" ]]; then
  log "Scanning staged binaries for WLAN credentials, MQTT broker and location…"
  /usr/bin/python3 "$TINYC_DIR/scripts/creds_scan.py" "$CREDS_HEADER" "$STAGE_DIR" \
    || die "Private values in a staged binary (above) — NOT uploading. WLAN: usually a local
         variants/tasmota/*-safeboot.bin: move it away, rebuild, and the official one is fetched."
else
  warn "No $CREDS_HEADER — credential scan skipped"
fi

log "Uploading ${#UPLOAD_ASSETS[@]} asset(s):"
for f in "${UPLOAD_ASSETS[@]}"; do printf '         %s\n' "$(basename "$f")"; done

# The tag must point at a commit GitHub has: the target branch has to be pushed.
if ! $DRY_RUN; then
  gh api "repos/$RELEASE_REPO/commits/$RELEASE_TARGET" --jq .sha >/dev/null 2>&1 \
    || die "Target '$RELEASE_TARGET' not found on $RELEASE_REPO — push it first (or set RELEASE_TARGET)"
fi

# Delete and create instead of upload --clobber + edit: only a new release moves
# the tag, and with it the date GitHub shows and sorts by. The download URLs
# (/releases/download/$RELEASE_TAG/<file>) stay the same; while the upload runs
# the files are briefly unavailable.
run "gh release delete '$RELEASE_TAG' -R '$RELEASE_REPO' --yes --cleanup-tag 2>/dev/null || true"
run "gh release create '$RELEASE_TAG' -R '$RELEASE_REPO' \
       --target '$RELEASE_TARGET' --prerelease \
       --title 'TinyC Test Build v$VERSION' \
       --notes-file '$COMBINED_NOTES' \
       ${UPLOAD_ASSETS[@]@Q}"

log "Done. https://github.com/$RELEASE_REPO/releases/tag/$RELEASE_TAG"
