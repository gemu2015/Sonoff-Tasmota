/*
  xblib_07_sdr.cpp - ESP32-S3 software radio as a BLIB plugin: spectrum (FFT) and GFSK frames for the DAC (08.12.2026)

  Based on ESP-SDR (https://github.com/ESPARGOS/esp-sdr) and ESP-SDR on Zephyr (https://github.com/cyber-murmel/esp-sdr-zephyr),
  GPL-3.0-or-later. The hardware part (tune, capture, play: the radio's dump engine makes its 128 KiB SRAM block unreadable while it
  runs) stays in the firmware, xdrv_127_espsdr.ino, behind jt[219] ext_call 19. This plugin makes and reads the samples and
  holds the parameters, so the waveform, the FFT and the whole sequencing (TinyC) can be changed without a firmware flash.

  Needs a firmware built with -DUSE_ESP_SDR (S3 only) and a file /sdr.cfg on the device (otherwise the firmware gives the
  reserved DRAM window back at boot).

  TinyC interface (blib registry; every buffer is bytes, integers little endian):
    bcall("sdr_op",  buf, 9)    buf: [0] op, [1..4] a, [5..8] b          -> host primitive (see SdrHostCall), returns its result
                                  op 0 window address (0 = not reserved), 1 reserve result, 10 tune RX (a = MHz), 11 capture (a = words),
                                  12 restore Wi-Fi, 13 tune TX (a = LO kHz, b = gain 0..17), 14 play (a = words), 15 end TX
    bcall("sdr_cfg", buf, 20)   buf: five int32: IF kHz, deviation kHz, BT*100, amplitude (1..511), idle symbols before/after a frame
    bcall("sdr_gfsk", buf, n)   buf: n air bytes, MSB first -> GFSK burst into the window, returns its length in samples (40 MS/s)
    bcall("sdr_fft", buf, 256)  buf[0] = number of 256 word frames in the window (max 32) -> buf[0..255] = dB + 50 (0..255), mirrored: bin 128 = centre

  Copyright (C) 2026  gemu / claude   GPL v3
*/

#include "tasmota_options.h"

#ifdef USE_SDR_BLIB_MOD

#define XBLIB_07  1

#include "module.h"
#include "module_defines.h"

PUSH_OPTIONS

#define SPS    40          // samples per symbol (40 MS/s DAC, 1 Msym/s)
#define NF     256         // FFT points

typedef struct {
  int32_t cfg[5];          // IF kHz, deviation kHz, BT*100, amplitude, idle symbols
  float g[160];            // Gaussian samples
  float h[120];            // frequency pulse of one symbol, three symbols long
  float re[NF], im[NF], wn[NF], acc[NF];
} MODULE_MEMORY;

MODULE_DESCRIPTOR("SDR", MODULE_TYPE_BLIB, 1<<16|5,
                  "", 0, "", 0, "", 0, "", 0)

// float constants (read by word through EXEC_OFFSET): index in SK_*
static const float SDRK[] PROGMEM = {
  6.28318531f,    // 0 2 pi
  3.14159265f,    // 1 pi
  0.5f,           // 2
  1.0f,           // 3
  1.0e-3f,        // 4
  4.34294482f,    // 5 10 / ln 10
  530.020727f,    // 6 sqrt(ln 2) / (2 pi) * 40 * 100
  1.57079633e-4f, // 7 2 pi / 40000
  512.5f,         // 8 rounding offset for signed values
  50.5f,          // 9 dB offset + rounding
  255.0f,         // 10
  -1.0f           // 11
};
#define SK_2PI 0
#define SK_PI 1
#define SK_HALF 2
#define SK_ONE 3
#define SK_EPS 4
#define SK_DB 5
#define SK_SIG 6
#define SK_W 7
#define SK_RND 8
#define SK_DBO 9
#define SK_255 10
#define SK_M1 11
#define KF(i) ({ volatile uint32_t _t = ((const volatile uint32_t*)((const char*)SDRK + EXEC_OFFSET))[i]; float _f; __builtin_memcpy(&_f, (void*)&_t, 4); _f; })

MODULE_PART int     sdr_op(uint8_t *buf, int len);
MODULE_PART int     sdr_cfg(uint8_t *buf, int len);
MODULE_PART int     sdr_gfsk(uint8_t *buf, int len);
MODULE_PART int     sdr_fft(uint8_t *buf, int len);
MODULE_PART int32_t mod_func_execute(uint32_t sel);

MODULE_END

static inline __attribute__((always_inline)) int32_t rd32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24)); }

// ---------------------------------------------------------------------------------------------------------- host primitives
int sdr_op(uint8_t *buf, int len) {
  SETREGS
  if (len < 9) return -1;
  return (int)jEXT(19, (uint32_t)buf[0], (uint32_t)rd32(buf + 1), (uint32_t)rd32(buf + 5));
}

int sdr_cfg(uint8_t *buf, int len) {
  SETREGS
  int i;
  if (!mem || len < 20) return -1;
  for (i = 0; i < 5; i++) mem->cfg[i] = rd32(buf + 4 * i);
  if (mem->cfg[2] < 20) mem->cfg[2] = 20;
  if (mem->cfg[3] < 1) mem->cfg[3] = 1;
  if (mem->cfg[3] > 511) mem->cfg[3] = 511;
  if (mem->cfg[4] < 0) mem->cfg[4] = 0;
  if (mem->cfg[4] > 40) mem->cfg[4] = 40;
  return 0;
}

// ---------------------------------------------------------------------------------------------------------------- GFSK
// Gaussian filtered FSK: the frequency track is the bit sequence (+1/-1) convolved with the frequency pulse; the phase is its
// integral plus the IF. The track is built in the window itself (no big arrays), then turned into I/Q words in place.
int sdr_gfsk(uint8_t *buf, int len) {
  SETREGS
  int i, j, d, k, x, nb, nsym, n, pad, ramp;
  uint32_t win;
  volatile uint32_t *iq;
  volatile float *fr;
  float sigma, sig2, half, inv, gsum, a, ph, w_if, w_dev, amp, fi, iramp, c, s, zero, k2pi, krnd, kw, t;
  if (!mem || len < 1) return -1;
  win = (uint32_t)jEXT(19, 0, 0, 0);
  if (!win) return -2;
  iq = (volatile uint32_t *)win;
  fr = (volatile float *)win;
  pad = mem->cfg[4];
  nb = len * 8;
  nsym = pad * 2 + nb;
  n = nsym * SPS;
  if ((n >> 13) != 0) return -3;            // more than 8192 samples
  zero = float_i32(0);
  half = KF(SK_HALF);
  k2pi = KF(SK_2PI);
  krnd = KF(SK_RND);
  // Gaussian pulse (all float arithmetic through the library helpers)
  sigma = fdiv(KF(SK_SIG), float_i32(mem->cfg[2]));
  sig2 = fmul(sigma, sigma);
  inv = fdiv(half, sig2);
  gsum = zero;
  for (x = -80; x < 80; x++) {
    mem->g[x + 80] = jexpf(fmul(float_i32(-(x * x)), inv));
    gsum = fadd(gsum, mem->g[x + 80]);
  }
  for (d = -60; d < 60; d++) {
    a = zero;
    for (j = -20; j < 20; j++) {
      x = d - j;
      if (x >= -80 && x < 80) a = fadd(a, mem->g[x + 80]);
    }
    mem->h[d + 60] = fdiv(a, gsum);
  }
  for (i = 0; i < n; i++) fr[i] = zero;
  for (k = 0; k < nb; k++) {
    int bit = (buf[k >> 3] >> (7 - (k & 7))) & 1;
    int c0 = (pad + k) * SPS + SPS / 2;
    for (d = -60; d < 60; d++) {
      int idx = c0 + d;
      if (idx >= 0 && idx < n) {
        t = fr[idx];
        if (bit) t = fadd(t, mem->h[d + 60]);
        else     t = fdiff(t, mem->h[d + 60]);
        fr[idx] = t;
      }
    }
  }
  kw = KF(SK_W);
  w_if = fmul(float_i32(mem->cfg[0]), kw);
  w_dev = fmul(float_i32(mem->cfg[1]), kw);
  amp = float_i32(mem->cfg[3]);
  ramp = 2 * SPS;
  iramp = fdiv(KF(SK_PI), float_i32(ramp));
  ph = zero;
  for (i = 0; i < n; i++) {
    fi = fr[i];
    a = amp;
    if (i < ramp) {
      t = fmul(half, jcosf(fmul(iramp, float_i32(i))));
      a = fmul(a, fdiff(half, t));
    } else if (i >= n - ramp) {
      t = fmul(half, jcosf(fmul(iramp, float_i32(n - 1 - i))));
      a = fmul(a, fdiff(half, t));
    }
    c = jcosf(ph);
    s = jsinf(ph);
    {
      int32_t vi = (int32_t)ui32_float(fadd(fmul(a, c), krnd)) - 512;
      int32_t vq = (int32_t)ui32_float(fadd(fmul(a, s), krnd)) - 512;
      iq[i] = ((uint32_t)vi & 0x3ff) | (((uint32_t)vq & 0x3ff) << 10);
    }
    ph = fadd(fadd(ph, w_if), fmul(w_dev, fi));
    if (jgtsf2(ph, k2pi)) ph = fdiff(ph, k2pi);
  }
  return n;
}

// ------------------------------------------------------------------------------------------------------------------- FFT
static inline __attribute__((always_inline)) int sext10(uint32_t v) { v &= 0x3ff; return (v & 0x200) ? (int)v - 1024 : (int)v; }

int sdr_fft(uint8_t *buf, int len) {
  SETREGS
  int fm, nfr, i, j, bit, l, k, a, b, ii, ln;
  uint32_t win;
  volatile uint32_t *iq;
  float zero, ang, wr, wi, cr, ci, tr, ti, nr, p, v, half, k2pi, kone, km1, kdb, kdbo, keps, k255;
  if (!mem || len < NF) return -1;
  win = (uint32_t)jEXT(19, 0, 0, 0);
  if (!win) return -2;
  iq = (volatile uint32_t *)win;
  nfr = buf[0];
  if (nfr < 1) nfr = 1;
  if (nfr > 32) nfr = 32;
  zero = float_i32(0);
  half = KF(SK_HALF);
  k2pi = KF(SK_2PI);
  kone = KF(SK_ONE);
  km1 = KF(SK_M1);
  ang = fdiv(k2pi, float_i32(NF - 1));
  for (i = 0; i < NF; i++) {
    mem->wn[i] = fdiff(half, fmul(half, jcosf(fmul(ang, float_i32(i)))));
    mem->acc[i] = zero;
  }
  for (fm = 0; fm < nfr; fm++) {
    for (i = 0; i < NF; i++) {
      uint32_t w = iq[fm * NF + i];
      mem->re[i] = fmul(float_i32(sext10(w)), mem->wn[i]);
      mem->im[i] = fmul(float_i32(sext10(w >> 10)), mem->wn[i]);
    }
    for (i = 1, j = 0; i < NF; i++) {                       // bit reversal
      bit = NF >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) {
        tr = mem->re[i]; mem->re[i] = mem->re[j]; mem->re[j] = tr;
        tr = mem->im[i]; mem->im[i] = mem->im[j]; mem->im[j] = tr;
      }
    }
    for (ln = 2; ln <= NF; ln <<= 1) {
      ang = fdiv(fmul(km1, k2pi), float_i32(ln));
      wr = jcosf(ang); wi = jsinf(ang);
      for (ii = 0; ii < NF; ii += ln) {
        cr = kone; ci = zero;
        for (k = 0; k < ln / 2; k++) {
          a = ii + k; b = ii + k + ln / 2;
          tr = fdiff(fmul(mem->re[b], cr), fmul(mem->im[b], ci));
          ti = fadd(fmul(mem->re[b], ci), fmul(mem->im[b], cr));
          mem->re[b] = fdiff(mem->re[a], tr); mem->im[b] = fdiff(mem->im[a], ti);
          mem->re[a] = fadd(mem->re[a], tr);  mem->im[a] = fadd(mem->im[a], ti);
          nr = fdiff(fmul(cr, wr), fmul(ci, wi));
          ci = fadd(fmul(cr, wi), fmul(ci, wr)); cr = nr;
        }
      }
    }
    for (i = 0; i < NF; i++) mem->acc[i] = fadd(mem->acc[i], fadd(fmul(mem->re[i], mem->re[i]), fmul(mem->im[i], mem->im[i])));
  }
  kdb = KF(SK_DB); kdbo = KF(SK_DBO); keps = KF(SK_EPS); k255 = KF(SK_255);
  for (l = 0; l < NF; l++) {                                // fftshift, dB + 50
    p = fdiv(mem->acc[(l + NF / 2) % NF], float_i32(nfr));
    v = fadd(fmul(kdb, jlogf(fadd(p, keps))), kdbo);
    if (jltsf2(v, zero)) buf[l] = 0;
    else if (jgtsf2(v, k255)) buf[l] = 255;
    else buf[l] = (uint8_t)ui32_float(v);
  }
  return nfr;
}

// ------------------------------------------------------------------------------------------------------- exports + dispatch
static const char NAME_OP[]   PROGMEM = "sdr_op";
static const char NAME_CFG[]  PROGMEM = "sdr_cfg";
static const char NAME_GFSK[] PROGMEM = "sdr_gfsk";
static const char NAME_FFT[]  PROGMEM = "sdr_fft";

const TC_EXPORT BLIB_EXPORTS[] PROGMEM = {
  { NAME_OP,   (void *)sdr_op,   2, TC_RET_INT, { TC_ARG_BUF,    TC_ARG_INT, TC_ARG_END } },
  { NAME_CFG,  (void *)sdr_cfg,  2, TC_RET_INT, { TC_ARG_BUF,    TC_ARG_INT, TC_ARG_END } },
  { NAME_GFSK, (void *)sdr_gfsk, 2, TC_RET_INT, { TC_ARG_BUF,    TC_ARG_INT, TC_ARG_END } },
  { NAME_FFT,  (void *)sdr_fft,  2, TC_RET_INT, { TC_ARG_BUF_RW, TC_ARG_INT, TC_ARG_END } },
  { NULL, NULL, 0, 0, { 0 } }
};

int32_t mod_func_execute(uint32_t sel) {
  if (sel == pFUNC_INIT) {
    ALLOCMEM
    mem->cfg[0] = 4000; mem->cfg[1] = 160; mem->cfg[2] = 50; mem->cfg[3] = 300; mem->cfg[4] = 8;
    initialized = 1;
    return 1;
  }
  if (sel == pFUNC_DEINIT) {
    SETREGS
    RETMEM
    initialized = 0;
    return 0;
  }
  if (sel == pFUNC_GET_TINYC_EXPORTS) {
    return (int32_t)(uintptr_t)&BLIB_EXPORTS[0];
  }
  return 0;
}

PULL_OPTIONS

#endif  // USE_SDR_BLIB_MOD
