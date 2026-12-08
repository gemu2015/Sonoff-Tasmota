/*
  xdrv_127_espsdr.ino - Spectrum snapshots from the ESP32-S3 radio (no Wi-Fi modem), driver for TinyC

  Based on ESP-SDR (https://github.com/ESPARGOS/esp-sdr), GPL-3.0-or-later. The register sequence, bank
  addresses and the alternate-LO plan are taken from its main/targets/esp32s3/receiver.c and main/common/rx_lo.h.

  SPDX-License-Identifier: GPL-3.0-or-later

  EXPERIMENTAL, only built with -DUSE_ESP_SDR (never in a standard image), ESP32-S3 only.

  Commands:
    SdrSpec <MHz>        one snapshot spectrum, 256 bins (dB, relative), 80 MS/s, centered on <MHz>
    SdrInfo              capture parameters and the reserved SRAM window

  How it works: the radio's "dump engine" copies baseband I/Q words (I 10 bit | Q 10 bit << 10) into a fixed
  SRAM window at 0x3fcd0000. Only SDR_SAMPLES words are written; that window is kept out of the heap. While the
  engine runs, the whole 128 KiB SRAM block around it is unreadable, so the second CPU is stalled and the
  capture runs from a task whose stack is static (outside that block). DMA that lands in the block during the
  ~0.1 ms capture (a Wi-Fi frame) is lost.
  WARNING: the radio is retuned for the snapshot; Wi-Fi is put back on its channel afterwards, but a frame or
  two may be lost.
*/

#ifdef ESP32
#ifdef USE_ESP_SDR
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32S3 || CONFIG_IDF_TARGET_ESP32C3

#define XDRV_127              127

#include <math.h>
#include "soc/soc.h"
#include "esp_rom_sys.h"
#include "esp_wifi.h"
#if CONFIG_IDF_TARGET_ESP32S3
#include "esp_ipc_isr.h"
#endif
#include "heap_memory_layout.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#define SDR_SAMPLES           4096u                 // 16 KiB of the dump window are overwritten
#define SDR_FFT_N             256u
#define SDR_WARMUP            2u                    // discarded captures after each retune
#if CONFIG_IDF_TARGET_ESP32S3
#define SDR_WINDOW_BASE       0x3fcd0000u           // DRAM address of the dump aperture (S3)
#define SDR_OWNER_REG         0x600c101cu
#define SDR_OWNER_VAL         4u                    // owner bit 2: block 0x3fcc0000
#define SDR_BLOCK_LO          0x3fcc0000u           // 128 KiB block owned by the engine: no stack/static data in [LO, HI)
#define SDR_BLOCK_HI          0x3fce0000u
#define SDR_CORE              1
#define SDR_DUAL_CORE         1
#else   // ESP32-C3: ESP-SDR how.md, bits 0..2 = 128 KiB blocks from 0x3fc80000, bit 3 = upper 64 KiB half
#define SDR_WINDOW_BASE       0x3fcb0000u
#define SDR_OWNER_REG         0x600c1020u
#define SDR_OWNER_VAL         10u                   // bit 1 | bit 3: block 0x3fca0000, upper half
#define SDR_BLOCK_LO          0x3fca0000u
#define SDR_BLOCK_HI          0x3fcc0000u
#define SDR_CORE              0
#define SDR_DUAL_CORE         0
#endif
#if CONFIG_IDF_TARGET_ESP32S3
#define SDR_SPECTRUM          1                     // receive path (capture + FFT + SdrSpec): S3 only, the C3 build is transmit only
#endif
#ifndef SDR_SPECTRUM
#define SDR_SPECTRUM          0
#endif
#define SDR_DUMP_CTRL         0x60033d5cu
#define SDR_DUMP_LANES        0x60033d90u

// interrupts off on this core, other core stalled (S3 only)
#if CONFIG_IDF_TARGET_ESP32S3
#define SDR_IRQ_OFF()         XTOS_SET_INTLEVEL(XCHAL_EXCM_LEVEL)
#define SDR_IRQ_ON(ps)        XTOS_RESTORE_INTLEVEL(ps)
#define SDR_STALL()           esp_ipc_isr_stall_other_cpu()
#define SDR_UNSTALL()         esp_ipc_isr_release_other_cpu()
#else
#define SDR_IRQ_OFF()         portSET_INTERRUPT_MASK_FROM_ISR()
#define SDR_IRQ_ON(ps)        portCLEAR_INTERRUPT_MASK_FROM_ISR(ps)
#define SDR_STALL()           do {} while (0)
#define SDR_UNSTALL()         do {} while (0)
#endif

// keep the capture window (DRAM and its IRAM alias) out of the heap
#define SDR_TX_MAX            8192u                 // longest transmit burst in samples (40 MS/s: 205 us)

// Runtime reservation (experiment for the plugin variant): run in a static constructor, before anything else allocates, grab
// the DRAM window by carving a pad block in front of it. Keeps the window out of the heap without a build-time reservation.
#include "esp_heap_caps.h"
#if CONFIG_IDF_TARGET_ESP32S3
static void *SdrWinBlk = nullptr;
#else
static void *SdrWinBlk = (void *)1;                  // reserved at build time, never freed
#endif
static uint32_t SdrWinInfo[4] = {0, 0, 0, 1};                       // blk start, blk size, pad size, result (1 = window covered)

#if CONFIG_IDF_TARGET_ESP32S3
__attribute__((constructor(150))) static void SdrEarlyReserve(void) {
  const uint32_t T = SDR_WINDOW_BASE, W = SDR_TX_MAX * 4u;
  uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  uint8_t *probe = (uint8_t *)heap_caps_malloc(32, caps);
  if (!probe) return;
  uint32_t a = (uint32_t)probe;
  heap_caps_free(probe);
  if (a + 4096 >= T) { SdrWinInfo[3] = 2; return; }
  uint32_t slack = 512;
  for (int attempt = 0; attempt < 5; attempt++) {
    uint32_t pad = T - a - slack;
    void *padp = heap_caps_malloc(pad, caps);
    SdrWinInfo[2] = pad;
    if (!padp) { SdrWinInfo[3] = 3; return; }
    void *w = heap_caps_malloc(W + 2048, caps);
    heap_caps_free(padp);
    SdrWinInfo[0] = (uint32_t)w; SdrWinInfo[1] = W + 2048;
    if (w && (uint32_t)w <= T && (uint32_t)w + W + 2048 >= T + W) { SdrWinBlk = w; SdrWinInfo[3] = 1; return; }
    if (w) heap_caps_free(w);
    if (!w) { SdrWinInfo[3] = 5; return; }
    if ((uint32_t)w > T) slack += ((uint32_t)w - T) + 256; else slack = slack > 256 ? slack - 256 : 0;
    SdrWinInfo[3] = 4;
  }
}

#else
// C3: fixed build-time reservation of the window (the runtime carving did not land on the address here)
// the engine owns the whole 128 KiB block while it runs (the CPU loses it, DMA writes into it are lost): nothing else may live there
SOC_RESERVE_MEMORY_REGION(SDR_BLOCK_LO, SDR_BLOCK_HI, tc_sdr_dump);
#endif

extern "C" {
void force_tx_gain(unsigned, unsigned, unsigned);   // librftest.a
void force_txon_mode(unsigned, unsigned, unsigned);
void stop_tx_tone(unsigned);
void set_chanfreq(unsigned, unsigned);
void set_rf_freq_offset(unsigned, unsigned, int);
void rom_pbus_workmode(void);
void rom_pbus_xpd_rx_on(unsigned);
void rom_pbus_xpd_tx_on(unsigned);
void rom_set_rxclk_en(unsigned);
#if CONFIG_IDF_TARGET_ESP32S3
unsigned rom_chip_i2c_readReg(unsigned, unsigned, unsigned);
void rom_chip_i2c_writeReg(unsigned, unsigned, unsigned, unsigned);
#endif
}

static volatile uint32_t *const SdrIq = (volatile uint32_t *)SDR_WINDOW_BASE;

#if SDR_SPECTRUM
static unsigned SdrCapN = SDR_SAMPLES;   // words of the next capture
#endif
static uint32_t SdrDbg = 0;   // SdrDbg <mask>: 1 skip tuning, 2 skip restore, 4 skip set_channel in restore, 8 skip CPU stall, 16 skip tx_on

struct {
  TaskHandle_t task = nullptr;
  SemaphoreHandle_t req = nullptr;
  SemaphoreHandle_t done = nullptr;
  unsigned mhz = 2437;
  int op = 0;                     // 0 spectrum, 1 transmit frame(s), 2 carrier, 10.. primitives for the plugin (SdrHostCall)
  uint32_t p[2] = {0, 0};         // arguments of a primitive
  int32_t ret = 0;                // result of a primitive
  SemaphoreHandle_t lock = nullptr;
  int err = 0;                    // 0 ok, 1 timeout, 2 stack in capture block, 3 no data
  uint32_t capture_us = 0;
#if SDR_SPECTRUM
  float db[SDR_FFT_N];
#endif
} SdrCtx;

static StackType_t SdrStack[4096];
static StaticTask_t SdrTcb;

// --- tuning (alternate LO for 1842..2209 MHz, plain channel tuning on Wi-Fi channels) ---------------------

static bool SdrLoSelect(bool alternate) {
#if !CONFIG_IDF_TARGET_ESP32S3
  (void)alternate; return false;
#else
  unsigned old = rom_chip_i2c_readReg(0x65, 1, 0);
  unsigned value = (old & ~0x10u) | (alternate ? 0x10u : 0u);
  if (value != old) rom_chip_i2c_writeReg(0x65, 1, 0, value);
  return value != old;
#endif
}

#if SDR_SPECTRUM
static void SdrTune(unsigned mhz) {
  bool alternate = mhz >= 1842 && mhz < 2210;
  unsigned khz = mhz * (alternate ? 1200u : 1000u);
  unsigned lo_mhz = khz / 1000u;
  int offset_khz = (int)(khz % 1000u);
  bool channel = ((mhz >= 2412 && mhz <= 2472 && (mhz - 2412) % 5 == 0) || mhz == 2484);
  SdrLoSelect(false);
  set_chanfreq(channel ? mhz : 2412, 0);
  if (!channel) set_rf_freq_offset(0, lo_mhz, offset_khz);
  stop_tx_tone(1);
  rom_pbus_workmode();
  rom_pbus_xpd_rx_on(1);               // TX stays powered: Wi-Fi must keep its link (ESP-SDR switches it off)
  rom_set_rxclk_en(1);
  SdrLoSelect(alternate);
  esp_rom_delay_us(3000);
}

#endif

static void SdrRestoreWifi(void) {
  SdrLoSelect(false);
  if (!(SdrDbg & 16)) rom_pbus_xpd_tx_on(1);
  if (SdrDbg & 4) return;
  uint8_t ch = 1;
  wifi_second_chan_t sec = WIFI_SECOND_CHAN_NONE;
  esp_wifi_get_channel(&ch, &sec);
  // esp_wifi_set_channel() does not retune the radio of a connected station: put the PLL back directly
  set_chanfreq(ch == 14 ? 2484u : 2407u + 5u * ch, 0);
  rom_pbus_workmode();
  rom_set_rxclk_en(1);
}

#if SDR_SPECTRUM
// --- capture ---------------------------------------------------------------------------------------------

static bool SdrCapture(void) {
  uint32_t sp = (uint32_t)__builtin_frame_address(0);
  if (sp >= SDR_BLOCK_LO && sp < SDR_BLOCK_HI) { SdrCtx.err = 2; return false; }
  for (unsigned j = 0; j < SdrCapN; j++) SdrIq[j] = 0xa5a0055au;
  bool done = false;
  uint32_t t0 = 0;
  if (!(SdrDbg & 8)) SDR_STALL();       // the other core must not touch the block
  uint32_t ps = SDR_IRQ_OFF();       // mask interrupts on this core
  uint32_t owner = REG_READ(SDR_OWNER_REG);
  t0 = esp_rom_get_cpu_ticks_per_us() ? (uint32_t)esp_timer_get_time() : 0;
  REG_WRITE(SDR_DUMP_CTRL, 0);
  REG_WRITE(SDR_DUMP_LANES, 0u | (1u << 6) | (2u << 12) | (3u << 18));
  REG_WRITE(SDR_OWNER_REG, (owner & ~15u) | SDR_OWNER_VAL);
  uint32_t ctrl = 0x80000000u | SdrCapN;                   // 80 MS/s
  REG_WRITE(SDR_DUMP_CTRL, ctrl);
  REG_WRITE(SDR_DUMP_CTRL, ctrl | (1u << 19));
  REG_WRITE(SDR_DUMP_CTRL, ctrl);
  uint32_t guard = 0;
  while (!(REG_READ(SDR_DUMP_CTRL) & (1u << 18)) && ++guard < 4000000u) {}
  done = (REG_READ(SDR_DUMP_CTRL) & (1u << 18)) != 0;
  REG_WRITE(SDR_DUMP_CTRL, 0);
  REG_WRITE(SDR_OWNER_REG, owner);
  SDR_IRQ_ON(ps);
  if (!(SdrDbg & 8)) SDR_UNSTALL();
  SdrCtx.capture_us = (uint32_t)esp_timer_get_time() - t0;
  if (!done) { SdrCtx.err = 1; return false; }
  for (unsigned j = 0; j < SdrCapN; j++) if (SdrIq[j] == 0xa5a0055au) { SdrCtx.err = 3; return false; }
  return true;
}

// --- FFT: 256 points, Hann, power average over all full frames ------------------------------------------

static void SdrFft(float *re, float *im) {
  const unsigned n = SDR_FFT_N;
  for (unsigned i = 1, j = 0; i < n; i++) {
    unsigned bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (unsigned len = 2; len <= n; len <<= 1) {
    float ang = -2.0f * (float)M_PI / (float)len;
    float wr = cosf(ang), wi = sinf(ang);
    for (unsigned i = 0; i < n; i += len) {
      float cr = 1.0f, ci = 0.0f;
      for (unsigned k = 0; k < len / 2; k++) {
        unsigned a = i + k, b = i + k + len / 2;
        float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr; im[a] += ti;
        float nr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr; cr = nr;
      }
    }
  }
}

static inline int SdrSext10(uint32_t v) { v &= 0x3ffu; return (v & 0x200u) ? (int)v - 1024 : (int)v; }

static void SdrCompute(void) {
  static float re[SDR_FFT_N], im[SDR_FFT_N], win[SDR_FFT_N], acc[SDR_FFT_N];
  static bool init = false;
  if (!init) {
    for (unsigned i = 0; i < SDR_FFT_N; i++) win[i] = 0.5f - 0.5f * cosf(2.0f * (float)M_PI * i / (SDR_FFT_N - 1));
    init = true;
  }
  memset(acc, 0, sizeof(acc));
  unsigned frames = SDR_SAMPLES / SDR_FFT_N;
  for (unsigned f = 0; f < frames; f++) {
    for (unsigned i = 0; i < SDR_FFT_N; i++) {
      uint32_t w = SdrIq[f * SDR_FFT_N + i];
      re[i] = (float)SdrSext10(w) * win[i];
      im[i] = (float)SdrSext10(w >> 10) * win[i];
    }
    SdrFft(re, im);
    for (unsigned i = 0; i < SDR_FFT_N; i++) acc[i] += re[i] * re[i] + im[i] * im[i];
  }
  for (unsigned k = 0; k < SDR_FFT_N; k++) {                 // fftshift: bin 0 = lowest frequency
    float p = acc[(k + SDR_FFT_N / 2) % SDR_FFT_N] / (float)frames;
    SdrCtx.db[k] = 10.0f * log10f(p + 1e-3f);
  }
}

#endif  // SDR_SPECTRUM

// --- transmit: GFSK frames through the DAC of the dump engine (ESP-SDR on Zephyr, esp_sdr_tx*.c, gfsk_mod.c) ----------
// All parameters of the waveform and of the radio are runtime values (SdrTxCfg), so they can be tuned from TinyC.

#define SDR_DAC_REG           0x60033d64u
#define SDR_TX_SPS            40u                   // 40 MS/s DAC rate, 1 Msym/s

struct {
  int if_khz = 4000;        // LO = channel - IF (the carrier sits +IF above the LO in the DAC words)
  int dev_khz = 160;        // peak deviation
  int bt_x100 = 50;         // Gaussian BT * 100
  int amp = 300;            // digital amplitude, of 511
  int gain = 10;            // power step 0 (weakest) .. 17
  int corr_khz = 0;         // LO correction (crystal error)
  int pad = 8;              // idle symbols before and after the frame (carrier at IF, ramped)
  int reps = 1;             // frames per call
  int gap_us = 1000;        // pause between frames
  uint32_t samples = 0;     // last burst length
  uint32_t played = 0;
  int err = 0;
} SdrTx;

// vendor power ladder (strongest first), from esp_sdr_tx.c: gain memory index, baseband code
static const struct { uint8_t gain; uint16_t bb; } SdrLadder[18] = {
  {127, 0x0a0}, {127, 0x020}, {127, 0x100}, {127, 0x080}, {127, 0x000}, {111, 0x000}, {95, 0x000}, {107, 0x000},
  {119, 0x000}, {87, 0x000}, {115, 0x000}, {82, 0x000}, {81, 0x000}, {49, 0x000}, {48, 0x000}, {32, 0x000},
  {16, 0x000}, {0, 0x000} };

static uint8_t SdrBits[256];      // symbols of the next frame, one per byte (0/1)
static unsigned SdrNBits = 0;

static inline uint32_t SdrWord(int i, int q) { return ((uint32_t)i & 0x3ffu) | (((uint32_t)q & 0x3ffu) << 10); }

// fill the bank with the burst: pad idle symbols, the bits (Gaussian-filtered FSK), pad idle symbols; cw = plain carrier
static unsigned SdrTxFill(bool cw) {
  const int SPS = SDR_TX_SPS;
  unsigned nsym = cw ? (SDR_TX_MAX / SPS) : (unsigned)SdrTx.pad * 2 + SdrNBits;
  if (nsym * SPS > SDR_TX_MAX) nsym = SDR_TX_MAX / SPS;
  unsigned n = nsym * SPS;
  // Gaussian pulse of one symbol, three symbols long: h[d] = sum_{j=-20..19} gn(d-j)
  static float h[3 * SDR_TX_SPS];
  float sigma = sqrtf(logf(2.0f)) / (2.0f * (float)M_PI * (SdrTx.bt_x100 / 100.0f)) * SPS;
  float gsum = 0;
  for (int x = -80; x <= 80; x++) gsum += expf(-(float)(x * x) / (2.0f * sigma * sigma));
  for (int d = -60; d < 60; d++) {
    float a = 0;
    for (int j = -20; j < 20; j++) { int x = d - j; a += expf(-(float)(x * x) / (2.0f * sigma * sigma)); }
    h[d + 60] = a / gsum;
  }
  float amp = (float)SdrTx.amp;
  float w_if = 2.0f * (float)M_PI * (float)SdrTx.if_khz * 1000.0f / 40e6f;
  float w_dev = 2.0f * (float)M_PI * (float)SdrTx.dev_khz * 1000.0f / 40e6f;
  volatile float *fr = (volatile float *)SdrIq;           // frequency track lives in the bank first (no big static arrays: the engine block is unreadable)
  for (unsigned i = 0; i < n; i++) fr[i] = 0.0f;
  if (!cw) {
    for (unsigned k = 0; k < SdrNBits; k++) {
      float b = SdrBits[k] ? 1.0f : -1.0f;
      int c = (int)((SdrTx.pad + k) * SPS + SPS / 2);          // centre sample of the symbol
      for (int d = -60; d < 60; d++) {
        int idx = c + d;
        if (idx >= 0 && idx < (int)n) fr[idx] += b * h[d + 60];
      }
    }
  }
  float ph = 0;
  unsigned ramp = 2 * SPS;
  for (unsigned i = 0; i < n; i++) {
    float fi = fr[i];
    float a = amp;
    if (!cw) {
      if (i < ramp) a *= 0.5f - 0.5f * cosf((float)M_PI * i / ramp);
      else if (i >= n - ramp) a *= 0.5f - 0.5f * cosf((float)M_PI * (n - 1 - i) / ramp);
    }
    SdrIq[i] = SdrWord((int)lroundf(a * cosf(ph)), (int)lroundf(a * sinf(ph)));
    ph += w_if + w_dev * fi;
    if (ph > 2.0f * (float)M_PI) ph -= 2.0f * (float)M_PI;
  }
  return n;
}

static bool SdrTxPlay(unsigned n) {
  bool done = false;
  SDR_STALL();
  uint32_t ps = SDR_IRQ_OFF();
  uint32_t owner = REG_READ(SDR_OWNER_REG);
  REG_WRITE(SDR_DUMP_CTRL, 0);
  REG_WRITE(SDR_OWNER_REG, (owner & ~15u) | SDR_OWNER_VAL);
  uint32_t ctrl = 0x80000000u | (n & 0x3fffu);               // 40 MS/s: rate bit 15 clear
  REG_WRITE(SDR_DAC_REG, 0);
  REG_WRITE(SDR_DAC_REG, ctrl);
  REG_WRITE(SDR_DAC_REG, ctrl | (1u << 19));
  REG_WRITE(SDR_DAC_REG, ctrl);
  uint32_t guard = 0;
  while (!(REG_READ(SDR_DAC_REG) & (1u << 18)) && ++guard < 2000000u) {}
  done = (REG_READ(SDR_DAC_REG) & (1u << 18)) != 0;
  REG_WRITE(SDR_DAC_REG, 0);
  REG_WRITE(SDR_OWNER_REG, owner);
  SDR_IRQ_ON(ps);
  SDR_UNSTALL();
  return done;
}

static void SdrTxTuneKhz(int lo_khz, int gain) {
  SdrLoSelect(false);
  set_chanfreq(2412, 0);
  set_rf_freq_offset(0, (unsigned)(lo_khz / 1000), lo_khz % 1000);
  rom_pbus_workmode();
  rom_pbus_xpd_rx_on(0);
  rom_pbus_xpd_tx_on(1);
  int g = gain < 0 ? 0 : (gain > 17 ? 17 : gain);
  force_tx_gain(SdrLadder[17 - g].gain, SdrLadder[17 - g].bb, 0);
  force_txon_mode(1, 0, 0);
  esp_rom_delay_us(3000);
}

static void SdrTxTune(unsigned mhz) { SdrTxTuneKhz((int)mhz * 1000 - SdrTx.if_khz + SdrTx.corr_khz, SdrTx.gain); }

static void SdrTxEnd(void) {
  force_txon_mode(0, 0, 0);
  rom_pbus_workmode();
  rom_pbus_xpd_rx_on(1);
  SdrRestoreWifi();
}

static void SdrTxRun(bool cw) {
  SdrTx.err = 0; SdrTx.played = 0;
  unsigned n = SdrTxFill(cw);
  SdrTx.samples = n;
  if (n < 64) { SdrTx.err = 4; return; }
  SdrTxTune(SdrCtx.mhz);
  if (cw) {                                                   // carrier: retrigger for SdrCtx.reps milliseconds
    uint32_t t0 = (uint32_t)(esp_timer_get_time() / 1000);
    while ((uint32_t)(esp_timer_get_time() / 1000) - t0 < (uint32_t)SdrTx.reps) {
      if (!SdrTxPlay(n)) { SdrTx.err = 1; break; }
      SdrTx.played++;
    }
  } else {
    for (int r = 0; r < SdrTx.reps; r++) {
      if (!SdrTxPlay(n)) { SdrTx.err = 1; break; }
      SdrTx.played++;
      if (r + 1 < SdrTx.reps) esp_rom_delay_us(SdrTx.gap_us);
    }
  }
  SdrTxEnd();
}

static void SdrTask(void *) {
  for (;;) {
    xSemaphoreTake(SdrCtx.req, portMAX_DELAY);
    SdrCtx.err = 0;
    if (SdrCtx.op >= 10) {                                   // primitives driven by the SDR plugin (parameters in SdrCtx.p)
      SdrCtx.ret = 0;
      switch (SdrCtx.op) {
#if SDR_SPECTRUM
        case 10: SdrTune(SdrCtx.p[0]); break;
        case 11: SdrCapN = SdrCtx.p[0] > SDR_TX_MAX ? SDR_TX_MAX : SdrCtx.p[0]; SdrCtx.ret = SdrCapture() ? 0 : (SdrCtx.err ? SdrCtx.err : 1); break;
#endif
        case 12: SdrRestoreWifi(); break;
        case 13: SdrTxTuneKhz((int)SdrCtx.p[0], (int)SdrCtx.p[1]); break;
        case 14: SdrCtx.ret = SdrTxPlay(SdrCtx.p[0]) ? 0 : 1; break;
        case 15: SdrTxEnd(); break;
      }
      xSemaphoreGive(SdrCtx.done); continue;
    }
    if (SdrCtx.op) { SdrTxRun(SdrCtx.op == 2); xSemaphoreGive(SdrCtx.done); continue; }
#if SDR_SPECTRUM
    if (!(SdrDbg & 1)) SdrTune(SdrCtx.mhz);
    // the first captures after a retune are not settled yet (AGC): discard them
    for (unsigned w = 0; w < SDR_WARMUP; w++) { SdrCapture(); esp_rom_delay_us(300); }
    bool ok = SdrCapture();
    if (!(SdrDbg & 2)) SdrRestoreWifi();
    if (ok) SdrCompute();
#endif
    xSemaphoreGive(SdrCtx.done);
  }
}

static bool SdrEnsureTask(void) {
  if (SdrCtx.task) return true;
  uint32_t lo = (uint32_t)SdrStack, hi = lo + sizeof(SdrStack);
  if (hi > SDR_BLOCK_LO && lo < SDR_BLOCK_HI) return false;    // static stack must not sit in the block
  SdrCtx.req = xSemaphoreCreateBinary();
  SdrCtx.done = xSemaphoreCreateBinary();
  SdrCtx.task = xTaskCreateStaticPinnedToCore(SdrTask, "sdr", sizeof(SdrStack) / sizeof(StackType_t), nullptr, 5,
                                              SdrStack, &SdrTcb, SDR_CORE);
  return SdrCtx.task != nullptr;
}

// --- commands ----------------------------------------------------------------------------------------------


// --- host side of the SDR plugin: a few hardware primitives behind jt[219] (tmod_ext_call sel 19) --------------
// op 0 window address (0 = not reserved), 1 info (reserve result), 10 tune RX (MHz), 11 capture n words, 12 restore Wi-Fi,
// 13 tune TX (LO kHz, gain 0..17), 14 play n words, 15 end TX. Everything that touches the engine's 128 KiB block runs on the
// task with the static stack, with the other CPU stalled and interrupts masked; the plugin only produces/consumes the samples.
int32_t SdrHostCall(uint32_t op, uint32_t b, uint32_t c) {
  if (op == 0) return SdrWinBlk ? (int32_t)SDR_WINDOW_BASE : 0;
  if (op == 1) return (int32_t)SdrWinInfo[3];
  if (op < 10 || !SdrWinBlk || !SdrEnsureTask()) return -1;
  if (!SdrCtx.lock) SdrCtx.lock = xSemaphoreCreateMutex();
  xSemaphoreTake(SdrCtx.lock, portMAX_DELAY);
  SdrCtx.op = (int)op; SdrCtx.p[0] = b; SdrCtx.p[1] = c;
  xSemaphoreTake(SdrCtx.done, 0);
  xSemaphoreGive(SdrCtx.req);
  int32_t r = (xSemaphoreTake(SdrCtx.done, pdMS_TO_TICKS(5000)) == pdTRUE) ? SdrCtx.ret : -2;
  SdrCtx.op = 0;
  xSemaphoreGive(SdrCtx.lock);
  return r;
}

// the window is only kept when a plugin may need it: /sdr.cfg exists (or the built-in commands are compiled in)
static void SdrWindowRelease(void) {
#ifdef USE_ESP_SDR_NO_CMDS
#if CONFIG_IDF_TARGET_ESP32S3
  if (SdrWinBlk && !TfsFileExists("/sdr.cfg")) { heap_caps_free(SdrWinBlk); SdrWinBlk = nullptr; SdrWinInfo[3] = 6; }
#endif
#endif
}

#ifndef USE_ESP_SDR_NO_CMDS
#ifdef USE_GM24G_LAMP
const char kEspSdrCommands[] PROGMEM = "Sdr|" "Spec|" "Info|" "Dbg|" "Tx|" "TxCfg|" "TxCw|" "LampKey|" "LampId";
void (* const EspSdrCommand[])(void) PROGMEM = { &CmndSdrSpec, &CmndSdrInfo, &CmndSdrDbg, &CmndSdrTx, &CmndSdrTxCfg, &CmndSdrTxCw, &CmndSdrLampKey, &CmndSdrLampId };
#else
const char kEspSdrCommands[] PROGMEM = "Sdr|" "Spec|" "Info|" "Dbg|" "Tx|" "TxCfg|" "TxCw";
void (* const EspSdrCommand[])(void) PROGMEM = { &CmndSdrSpec, &CmndSdrInfo, &CmndSdrDbg, &CmndSdrTx, &CmndSdrTxCfg, &CmndSdrTxCw };
#endif


static void SdrTxCfgJson(const char *name) {
  Response_P(PSTR("{\"%s\":{\"IfKHz\":%d,\"DevKHz\":%d,\"BT\":%d,\"Amp\":%d,\"Gain\":%d,\"CorrKHz\":%d,\"Pad\":%d,\"Reps\":%d,\"GapUs\":%d,"
                  "\"Samples\":%u,\"Played\":%u,\"Err\":%d}}"),
             name, SdrTx.if_khz, SdrTx.dev_khz, SdrTx.bt_x100, SdrTx.amp, SdrTx.gain, SdrTx.corr_khz, SdrTx.pad, SdrTx.reps,
             SdrTx.gap_us, SdrTx.samples, SdrTx.played, SdrTx.err);
}

// SdrTxCfg <if_kHz>,<dev_kHz>,<BT*100>,<amp>,<gain 0..17>,<corr_kHz>,<pad>,<gap_us>   (omitted/empty fields keep their value)
void CmndSdrTxCfg(void) {
  if (XdrvMailbox.data_len) {
    int *f[8] = { &SdrTx.if_khz, &SdrTx.dev_khz, &SdrTx.bt_x100, &SdrTx.amp, &SdrTx.gain, &SdrTx.corr_khz, &SdrTx.pad, &SdrTx.gap_us };
    char *p = XdrvMailbox.data;
    for (int i = 0; i < 8 && p; i++) {
      char *c = strchr(p, ',');
      if (c) *c = 0;
      if (*p) *f[i] = atoi(p);
      p = c ? c + 1 : nullptr;
    }
    if (SdrTx.amp < 1) SdrTx.amp = 1;
    if (SdrTx.amp > 511) SdrTx.amp = 511;
    if (SdrTx.bt_x100 < 20) SdrTx.bt_x100 = 20;
    if (SdrTx.pad < 0) SdrTx.pad = 0;
    if (SdrTx.pad > 40) SdrTx.pad = 40;
  }
  SdrTxCfgJson("SdrTxCfg");
}

static bool SdrTxStart(int op, unsigned mhz) {
  if (mhz < 1900 || mhz > 2700) { ResponseCmndError(); return false; }
  if (!SdrEnsureTask()) { ResponseCmndChar_P(PSTR("StackInBlock")); return false; }
  SdrCtx.mhz = mhz; SdrCtx.op = op;
  xSemaphoreTake(SdrCtx.done, 0);
  xSemaphoreGive(SdrCtx.req);
  bool ok = xSemaphoreTake(SdrCtx.done, pdMS_TO_TICKS(5000)) == pdTRUE;
  SdrCtx.op = 0;
  if (!ok) SdrTx.err = 9;
  return true;
}

// SdrTx <MHz>,<hex air bytes>[,<reps>]   frame as it goes on the air, MSB of each byte first
void CmndSdrTx(void) {
  char *c = strchr(XdrvMailbox.data, ',');
  if (!XdrvMailbox.data_len || !c) { ResponseCmndError(); return; }
  *c++ = 0;
  unsigned mhz = atoi(XdrvMailbox.data);
  SdrNBits = 0;
  for (; c[0] && c[1] && SdrNBits + 8 <= sizeof(SdrBits); c += 2) {
    char t[3] = { c[0], c[1], 0 };
    char *e; unsigned v = strtoul(t, &e, 16);
    if (*e) break;
    for (int b = 7; b >= 0; b--) SdrBits[SdrNBits++] = (v >> b) & 1;
    if (c[2] == ',') { SdrTx.reps = atoi(c + 3); break; }
  }
  if (!SdrNBits) { ResponseCmndError(); return; }
  if (SdrTx.reps < 1) SdrTx.reps = 1;
  if (SdrTx.reps > 50) SdrTx.reps = 50;
  if (SdrTxStart(1, mhz)) SdrTxCfgJson("SdrTx");
}

// SdrTxCw <MHz>,<ms>   unmodulated carrier at channel (the DAC tone sits at +IF: tune the receiver there)
void CmndSdrTxCw(void) {
  char *c = strchr(XdrvMailbox.data, ',');
  unsigned mhz = atoi(XdrvMailbox.data);
  int ms = c ? atoi(c + 1) : 100;
  if (ms < 1) ms = 1;
  if (ms > 2000) ms = 2000;
  SdrTx.reps = ms;
  if (SdrTxStart(2, mhz)) SdrTxCfgJson("SdrTxCw");
  SdrTx.reps = 1;
}

void CmndSdrDbg(void) {
  if (XdrvMailbox.data_len) SdrDbg = XdrvMailbox.payload;
  Response_P(PSTR("{\"SdrDbg\":%u}"), SdrDbg);
}

void CmndSdrInfo(void) {
  Response_P(PSTR("{\"SdrInfo\":{\"Window\":\"0x%08x\",\"Samples\":%u,\"Bins\":%u,\"Rate\":80000000,\"StackOK\":%d,"
                  "\"Resv\":{\"Blk\":\"0x%08x\",\"Size\":%u,\"Pad\":%u,\"Res\":%u}}}"),
             SDR_WINDOW_BASE, SDR_SAMPLES, SDR_FFT_N, SdrEnsureTask(), SdrWinInfo[0], SdrWinInfo[1], SdrWinInfo[2], SdrWinInfo[3]);
}

void CmndSdrSpec(void) {
#if !SDR_SPECTRUM
  ResponseCmndChar_P(PSTR("NotOnThisChip"));
#else
  unsigned mhz = XdrvMailbox.payload;
  if (mhz < 100 || mhz > 6000) { ResponseCmndError(); return; }
  if (!SdrEnsureTask()) { ResponseCmndChar_P(PSTR("StackInBlock")); return; }
  SdrCtx.mhz = mhz;
  xSemaphoreTake(SdrCtx.done, 0);
  xSemaphoreGive(SdrCtx.req);
  if (xSemaphoreTake(SdrCtx.done, pdMS_TO_TICKS(3000)) != pdTRUE || SdrCtx.err) {
    Response_P(PSTR("{\"SdrSpec\":{\"Error\":%d}}"), SdrCtx.err ? SdrCtx.err : 9);
    return;
  }
  Response_P(PSTR("{\"SdrSpec\":{\"MHz\":%u,\"Rate\":80000000,\"Us\":%u,\"dB\":["), mhz, SdrCtx.capture_us);
  for (unsigned k = 0; k < SDR_FFT_N; k++) ResponseAppend_P(PSTR("%s%d"), k ? "," : "", (int)lroundf(SdrCtx.db[k]));
  ResponseAppend_P(PSTR("]}}"));
#endif
}

#endif  // USE_ESP_SDR_NO_CMDS


#ifdef USE_GM24G_LAMP
// --- GM2.4G ceiling lamp (LT8900 protocol) sent through the SDR engine, no TinyC needed ------------------------------------------
// Keys: 5 on-all, 9 off-all, 0xC brighter, 4 darker, 0xE warm, 0xF cold (zones: 8/B 1, D/3 2, 7/A 3, 2/6 4).
// Frame (air bytes): 55 55 55 55 | 8A 85 5A AA | bitrev(07,i1,i2,i3,zone,cmd,seq,sum) | CRC16/CCITT (init 0) over those 8 bytes.
// A key press = 3 channels x (10 frames, then 40 frames with the repeat bit), one burst per 50 ms tick so the main loop never blocks long.
static uint8_t LampId[3] = { 0x5A, 0x4B, 0x07 };
static uint8_t LampSeq = 1;
static int8_t  LampPend = -1;        // key waiting to be sent
static uint8_t LampNib = 0;          // key being sent
static uint8_t LampStep = 6;         // 0..5 bursts of the current key, 6 = idle
static uint32_t LampTotal = 0;

static uint8_t LampRev(uint8_t b) { uint8_t r = 0; for (int i = 0; i < 8; i++) r = (r << 1) | ((b >> i) & 1); return r; }

static uint8_t LampZone(uint8_t n) {
  switch (n) { case 0x8: case 0xB: return 1; case 0xD: case 0x3: return 2; case 0x7: case 0xA: return 3; case 0x2: case 0x6: return 4; }
  return 0;
}

static void LampFrame(uint8_t nib, uint8_t flag) {
  uint8_t cc = (nib & 0x0F) | (flag ? 0x10 : 0);
  uint8_t z = LampZone(nib);
  uint8_t sum = (uint8_t)(0x07 + LampId[0] + LampId[1] + LampId[2] + z + cc + LampSeq);
  uint8_t a[18] = { 0x55, 0x55, 0x55, 0x55, 0x8A, 0x85, 0x5A, 0xAA };
  uint8_t p[8] = { 0x07, LampId[0], LampId[1], LampId[2], z, cc, LampSeq, sum };
  uint16_t crc = 0;
  for (int i = 0; i < 8; i++) {
    a[8 + i] = LampRev(p[i]);
    crc ^= (uint16_t)a[8 + i] << 8;
    for (int b = 0; b < 8; b++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  a[16] = crc >> 8; a[17] = crc & 0xFF;
  SdrNBits = 0;
  for (int i = 0; i < 18; i++) for (int b = 7; b >= 0; b--) SdrBits[SdrNBits++] = (a[i] >> b) & 1;
}

static void LampTick(void) {                                  // called every 50 ms
  if (LampStep >= 6) {
    if (LampPend < 0) return;
    LampNib = LampPend & 0x0F; LampPend = -1; LampStep = 0;
  }
  static const uint16_t mhz[3] = { 2441, 2406, 2476 };
  uint8_t c = LampStep >> 1, flag = LampStep & 1;
  LampFrame(LampNib, flag);
  SdrTx.reps = flag ? 40 : 10;
  if (SdrTxStart(1, mhz[c])) LampTotal += SdrTx.reps;
  if (++LampStep >= 6) {
    LampSeq++;
    AddLog(LOG_LEVEL_INFO, PSTR("LMP: key %X sent (err %d)"), LampNib, SdrTx.err);
  }
}

// SdrLampKey <nibble 0..15>   (decimal or 0x hex)
void CmndSdrLampKey(void) {
  if (!XdrvMailbox.data_len) { ResponseCmndError(); return; }
  LampPend = (int8_t)(strtol(XdrvMailbox.data, nullptr, 0) & 0x0F);
  ResponseCmndChar_P(PSTR("queued"));
}

// SdrLampId <i1>,<i2>,<i3>   remote ID bytes (hex like 5A,4B,07 or decimal)
void CmndSdrLampId(void) {
  if (XdrvMailbox.data_len) {
    char *p = XdrvMailbox.data;
    for (int i = 0; i < 3 && p; i++) {
      char *c = strchr(p, ',');
      if (c) *c = 0;
      if (*p) LampId[i] = (uint8_t)strtol(p, nullptr, 16);
      p = c ? c + 1 : nullptr;
    }
  }
  Response_P(PSTR("{\"SdrLampId\":\"%02X,%02X,%02X\",\"Sent\":%u}"), LampId[0], LampId[1], LampId[2], (unsigned)LampTotal);
}

#ifdef USE_WEBSERVER
static void LampHandle(void) {
  if (!HttpCheckPriviledgedAccess()) { return; }
  if (Webserver->hasArg(F("k"))) { LampPend = (int8_t)(Webserver->arg(F("k")).toInt() & 0x0F); }
  WSContentBegin(200, CT_PLAIN);
  WSContentSend_P(PSTR("ok"));
  WSContentEnd();
}

static void LampButton(int nib, const char *txt) {
  WSContentSend_P(PSTR("<button style='width:32%%;margin:1px' onclick=\"fetch('/lamp?k=%d')\">%s</button>"), nib, txt);
}

static void LampWebMain(void) {
  WSContentSend_P(PSTR("<p style='text-align:center'>"));
  LampButton(0x5, PSTR("Ein"));
  LampButton(0x9, PSTR("Aus"));
  LampButton(0xC, PSTR("heller"));
  LampButton(0x4, PSTR("dunkler"));
  LampButton(0xE, PSTR("warm"));
  LampButton(0xF, PSTR("kalt"));
  WSContentSend_P(PSTR("</p>"));
}
#endif  // USE_WEBSERVER
#endif  // USE_GM24G_LAMP

bool Xdrv127(uint32_t function) {
  bool result = false;
  switch (function) {
#ifndef USE_ESP_SDR_NO_CMDS
    case FUNC_COMMAND:
      result = DecodeCommand(kEspSdrCommands, EspSdrCommand);
      break;
#endif
    case FUNC_INIT:
      SdrWindowRelease();
      break;
#ifdef USE_GM24G_LAMP
    case FUNC_EVERY_50_MSECOND:
      LampTick();
      break;
#ifdef USE_WEBSERVER
    case FUNC_WEB_ADD_HANDLER:
      WebServer_on(PSTR("/lamp"), LampHandle);
      break;
    case FUNC_WEB_ADD_MAIN_BUTTON:
      LampWebMain();
      break;
#endif
#endif
    case FUNC_ACTIVE:
      result = true;
      break;
  }
  return result;
}

#endif  // CONFIG_IDF_TARGET_ESP32S3 || CONFIG_IDF_TARGET_ESP32C3
#endif  // USE_ESP_SDR
#endif  // ESP32
