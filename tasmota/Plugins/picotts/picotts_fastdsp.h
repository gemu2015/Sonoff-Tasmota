// ============================================================================
// picotts_fastdsp.h - compact transforms for the PicoTTS BinPlugin
// ============================================================================
// Replaces lib/libesp32_div/pico/lib/picofftsg.c (Ooura's unrolled FFT, 14 KB of machine code).
// The plugin runs from memory mapped flash. On a classic ESP32 one 32 byte cache line costs up to 960
// cycles to fetch (flash at dio/40 MHz, measured), and the unrolled code does not survive in the cache
// from one 4 ms frame to the next: a transform that needs 48 000 cycles from a warm cache took 249 000
// in the running engine. Small loops matter more here than few multiplications.
//
// Same definitions as the originals (checked against them and against the textbook sums on the host,
// picotts/test/README.md), with full 32 bit twiddle factors instead of 15 bit products.
//
// Copyright (C) 2026  Gerhard Mutz / claude  -  GPL v3 (Tasmota's license)
// ============================================================================
#ifndef PICOTTS_FASTDSP_H
#define PICOTTS_FASTDSP_H

#include "engine/picofftsg.h"

#define PICO_SIN_LEN   320                 // sin(2*pi*i/256) for i = 0..319: cos(i) = sin(i + 64)
#define PICO_DCT_N     128
#define PICO_DCT_IN    25                  // PICODSP_CEPORDER: the other inputs are always zero

// first quarter of the sine, Q31
#define PICO_SIN_QUARTER_INIT \
  0x00000000, 0x03242ABF, 0x0647D97C, 0x096A9049, 0x0C8BD35E, 0x0FAB272B, 0x12C8106F, 0x15E21445, \
  0x18F8B83C, 0x1C0B826A, 0x1F19F97B, 0x2223A4C5, 0x25280C5E, 0x2826B928, 0x2B1F34EB, 0x2E110A62, \
  0x30FBC54D, 0x33DEF287, 0x36BA2014, 0x398CDD32, 0x3C56BA70, 0x3F1749B8, 0x41CE1E65, 0x447ACD50, \
  0x471CECE7, 0x49B41533, 0x4C3FDFF4, 0x4EBFE8A5, 0x5133CC94, 0x539B2AF0, 0x55F5A4D2, 0x5842DD54, \
  0x5A82799A, 0x5CB420E0, 0x5ED77C8A, 0x60EC3830, 0x62F201AC, 0x64E88926, 0x66CF8120, 0x68A69E81, \
  0x6A6D98A4, 0x6C242960, 0x6DCA0D14, 0x6F5F02B2, 0x70E2CBC6, 0x72552C85, 0x73B5EBD1, 0x7504D345, \
  0x7641AF3D, 0x776C4EDB, 0x78848414, 0x798A23B1, 0x7A7D055B, 0x7B5D039E, 0x7C29FBEE, 0x7CE3CEB2, \
  0x7D8A5F40, 0x7E1D93EA, 0x7E9D55FC, 0x7F0991C4, 0x7F62368F, 0x7FA736B4, 0x7FD8878E, 0x7FF62182, \
  0x7FFFFFFF

// quarter -> full table; `sin_tab` is in the module memory
MODULE_PART void pico_sin_expand(int32_t *tab) {     // tab[0..64] holds the first quarter
  for (int32_t i = 1; i < 64; i++) { tab[64 + i] = tab[64 - i]; }
  for (int32_t i = 128; i < PICO_SIN_LEN; i++) { tab[i] = (i < 256) ? -tab[i - 128] : tab[i - 256]; }
}

#define PICO_MULQ31(a, w)  ((int32_t)(((int64_t)(a) * (w)) >> 32) * 2)

// in place complex FFT of 4^3 * 2 = 128 points, exponent sign +, not scaled. re/im pairs.
MODULE_PART static void pico_cfft128(int32_t *a) {
  const int32_t *s = PICO_MEM->sin_tab;
  int32_t i, j, k, m;
  for (i = 1, j = 0; i < 128; i++) {                   // bit reversal
    for (k = 64; j & k; k >>= 1) { j ^= k; }
    j ^= k;
    if (i < j) {
      int32_t t = a[2 * i]; a[2 * i] = a[2 * j]; a[2 * j] = t;
      t = a[2 * i + 1]; a[2 * i + 1] = a[2 * j + 1]; a[2 * j + 1] = t;
    }
  }
  for (i = 0; i < 256; i += 4) {                       // 64 butterflies of 2 points
    int32_t r = a[i + 2], q = a[i + 3];
    a[i + 2] = a[i] - r; a[i + 3] = a[i + 1] - q;
    a[i] += r; a[i + 1] += q;
  }
  for (m = 2; m < 128; m <<= 2) {                      // three radix 4 stages, m = 2, 8, 32
    int32_t step = 64 / m;                             // twiddle index of one step, 256 = full circle
    for (k = 0; k < m; k++) {
      int32_t w = k * step;
      int32_t s1 = s[w], c1 = s[w + 64], s2 = s[2 * w], c2 = s[2 * w + 64], s3 = s[3 * w], c3 = s[3 * w + 64];
      int32_t *p = a + 2 * k, *e = a + 256;
      int32_t d = 2 * m;
      do {
        int32_t *p1 = p + d, *p2 = p1 + d, *p3 = p2 + d;
        int32_t xr, xi, ar, ai, br, bi, cr, ci;
        // bit reversed order: block 1 carries w^2, block 2 w^1, block 3 w^3
        if (k) {
          xr = p1[0]; xi = p1[1];
          ar = PICO_MULQ31(xr, c2) - PICO_MULQ31(xi, s2); ai = PICO_MULQ31(xr, s2) + PICO_MULQ31(xi, c2);
          xr = p2[0]; xi = p2[1];
          br = PICO_MULQ31(xr, c1) - PICO_MULQ31(xi, s1); bi = PICO_MULQ31(xr, s1) + PICO_MULQ31(xi, c1);
          xr = p3[0]; xi = p3[1];
          cr = PICO_MULQ31(xr, c3) - PICO_MULQ31(xi, s3); ci = PICO_MULQ31(xr, s3) + PICO_MULQ31(xi, c3);
        } else {
          ar = p1[0]; ai = p1[1]; br = p2[0]; bi = p2[1]; cr = p3[0]; ci = p3[1];
        }
        int32_t ur = p[0] + ar, ui = p[1] + ai, vr = p[0] - ar, vi = p[1] - ai;
        xr = br + cr; xi = bi + ci; br -= cr; bi -= ci;
        p[0] = ur + xr;  p[1] = ui + xi;
        p2[0] = ur - xr; p2[1] = ui - xi;
        p1[0] = vr - bi; p1[1] = vi + br;              // + i * (b - c)
        p3[0] = vr + bi; p3[1] = vi - br;
        p = p3 + d;
      } while (p < e);
    }
  }
}

// inverse real transform of n = 256 points (the only call in the engine: n = 256, isgn = -1).
// in: a[0] = R[0], a[1] = R[128], a[2j], a[2j+1] = R[j], I[j]
// out: a[k] = (R[0] + (-1)^k R[128]) / 2 + sum over j = 1..127 of R[j] cos(2 pi jk/256) + I[j] sin(2 pi jk/256)
MODULE_PART void rdft(picoos_int32 n, picoos_int32 isgn, PICOFFTSG_FFTTYPE *a) {
  const int32_t *s = PICO_MEM->sin_tab;
  int32_t r = a[0] >> 1, q = a[1] >> 1;
  a[0] = r + q; a[1] = r - q;
  for (int32_t j = 1; j < 64; j++) {
    int32_t *p = a + 2 * j, *t = a + 256 - 2 * j;
    // X[j] = R - iI; E = X[j] + conj X[128-j], O = X[j] - conj X[128-j], P = w O
    int32_t pr = p[0] >> 1, pi = p[1] >> 1, tr = t[0] >> 1, ti = t[1] >> 1;
    int32_t er = pr + tr, ei = ti - pi, dr = pr - tr, di = -pi - ti;
    int32_t c = s[j + 64], w = s[j];
    int32_t xr = PICO_MULQ31(dr, c) - PICO_MULQ31(di, w), xi = PICO_MULQ31(dr, w) + PICO_MULQ31(di, c);
    p[0] = er - xi; p[1] = ei + xr;                    // (E + iP) / 2
    t[0] = er + xi; t[1] = xr - ei;                    // conj(E - iP) / 2
  }
  pico_cfft128(a);
}

// cosine transform: a[k] = sum over j of a[j] cos(pi jk/128), k = 0..128. Only the first 25 inputs are
// used, so the direct sum (even and odd j give k and 128-k together) beats a transform in code and time.
MODULE_PART void dfct_nmf(picoos_int32 n, picoos_int32 *a) {
  const int32_t *s = PICO_MEM->sin_tab + 64;
  int32_t c[PICO_DCT_IN];
  int32_t j, k;
  for (j = 0; j < PICO_DCT_IN; j++) { c[j] = a[j]; }
  for (k = 0; k <= PICO_DCT_N / 2; k++) {
    int32_t even = c[0] >> 1, odd = 0;
    uint32_t w = 0;
    for (j = 1; j < PICO_DCT_IN; j += 2) {
      w = (w + k) & 255; odd += (int32_t)(((int64_t)c[j] * s[w]) >> 32);
      w = (w + k) & 255; even += (int32_t)(((int64_t)c[j + 1] * s[w]) >> 32);
    }
    a[k] = (even + odd) * 2;
    a[PICO_DCT_N - k] = (even - odd) * 2;
  }
}

// unchanged from picofftsg.c: normalise the impulse response and return its energy measure
MODULE_PART picoos_single norm_result(picoos_int32 m2, PICOFFTSG_FFTTYPE *tmpX, PICOFFTSG_FFTTYPE *norm_window) {
  int32_t E = 0;
  for (int32_t i = 0; i < m2; i++) {
    int32_t x = tmpX[i];
    int32_t v = (norm_window[i] >> 18) * ((x > 0) ? x >> 11 : -((-x) >> 11));
    tmpX[i] = v;
    int32_t b = (v >= 0 ? v : -v) >> 18;
    E += b * b;
  }
  if (E > 0) { return PICO_FDIV((picoos_single)PICO_SQRTF(PICO_FDIV((picoos_single)E, PICO_FK(16.0f))), (picoos_single)m2); }
  return PICO_FK(0.0f);
}

#endif  // PICOTTS_FASTDSP_H
