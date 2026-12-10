// ============================================================================
// picotts_softfloat.h - the engine's float type for the soft-float RISC-V plugin (_32r: C3, C6, S31)
// ============================================================================
// Why: a BinPlugin runs at another address than it was linked at. On soft-float RISC-V every float
// operation is a libgcc call (__mulsf3, __fixsfsi, __gtsf2 ...) that the plugin host resolves to the C3
// ROM, and every float constant is loaded from the host .rodata (blib_audit ROM / PTR-FW). Both are wrong
// in the running firmware. Defining the libgcc names in the module does not help: the C3 ROM linker
// script assigns them, and with LTO the calls are only created at link time.
//
// So the engine's float type (picopal_single / picopal_double, see picopal.h) is this class here:
//   + - * /         through the firmware jump table (jt[43] add, jt[41] sub, jt[40] mul, jt[39] div),
//                   bit patterns in integer registers (USE_PLUGIN_FLOAT_BITS on hard-float firmware)
//   compare, int <-> float conversion, negation, constants: plain integer code on the bit pattern
// A float literal becomes its bit pattern at compile time (constexpr), i.e. an integer immediate.
// Xtensa (with FPU) and the hard-float P4 plugin (_32p) keep `float` and never include this file.
//
// Copyright (C) 2026  Gerhard Mutz / claude  -  GPL v3 (Tasmota's license)
// ============================================================================
#ifndef PICOTTS_SOFTFLOAT_H
#define PICOTTS_SOFTFLOAT_H

#include <stdint.h>
#include <type_traits>

#define PSF_INL  __attribute__((always_inline)) inline

// ---- integer algorithms (constexpr: folded for constants, plain integer code otherwise) ----------------
PSF_INL constexpr uint32_t psf_clz(uint32_t u) {      // no __builtin_clz: without Zbb that is __clzsi2 (libgcc)
  uint32_t n = 0;
  if (!(u & 0xFFFF0000u)) { n += 16; u <<= 16; }
  if (!(u & 0xFF000000u)) { n += 8;  u <<= 8; }
  if (!(u & 0xF0000000u)) { n += 4;  u <<= 4; }
  if (!(u & 0xC0000000u)) { n += 2;  u <<= 2; }
  if (!(u & 0x80000000u)) { n += 1; }
  return n;
}
// unsigned magnitude + sign bit -> float bits, round to nearest even
PSF_INL constexpr uint32_t psf_from_mag(uint32_t u, uint32_t sign) {
  if (u == 0) { return sign; }
  int32_t e = 31 - (int32_t)psf_clz(u);
  uint32_t m = 0;
  if (e <= 23) {
    m = u << (23 - e);
  } else {
    int32_t sh = e - 23;
    uint32_t rem = u & ((1u << sh) - 1);
    uint32_t half = 1u << (sh - 1);
    m = u >> sh;
    if (rem > half || (rem == half && (m & 1))) {
      m++;
      if (m == (1u << 24)) { m >>= 1; e++; }
    }
  }
  return sign | ((uint32_t)(e + 127) << 23) | (m & 0x7FFFFFu);
}
PSF_INL constexpr uint32_t psf_from_i32(int32_t i) {
  return (i < 0) ? psf_from_mag(0u - (uint32_t)i, 0x80000000u) : psf_from_mag((uint32_t)i, 0);
}
// float bits -> magnitude, truncated toward zero; saturates at 0xFFFFFFFF (NaN too)
PSF_INL constexpr uint32_t psf_mag(uint32_t b) {
  uint32_t a = b & 0x7FFFFFFFu;
  int32_t e = (int32_t)(a >> 23) - 127;
  if (e < 0) { return 0; }
  if (e > 31) { return 0xFFFFFFFFu; }
  uint32_t m = (a & 0x7FFFFFu) | 0x800000u;
  return (e >= 23) ? (m << (e - 23)) : (m >> (23 - e));
}
PSF_INL constexpr int32_t psf_to_i32(uint32_t b) {
  uint32_t v = psf_mag(b);
  if (v > 0x7FFFFFFFu) { return (b & 0x80000000u) ? INT32_MIN : INT32_MAX; }
  return (b & 0x80000000u) ? -(int32_t)v : (int32_t)v;
}
PSF_INL constexpr uint32_t psf_to_u32(uint32_t b) { return (b & 0x80000000u) ? 0 : psf_mag(b); }
// -1 a<b, 0 equal (+0 == -0), 1 a>b, 2 unordered (NaN)
PSF_INL constexpr int32_t psf_cmp(uint32_t x, uint32_t y) {
  if ((x & 0x7FFFFFFFu) > 0x7F800000u || (y & 0x7FFFFFFFu) > 0x7F800000u) { return 2; }
  if (((x | y) & 0x7FFFFFFFu) == 0) { return 0; }
  int32_t kx = (x & 0x80000000u) ? -(int32_t)(x & 0x7FFFFFFFu) : (int32_t)x;
  int32_t ky = (y & 0x80000000u) ? -(int32_t)(y & 0x7FFFFFFFu) : (int32_t)y;
  return (kx < ky) ? -1 : (kx > ky) ? 1 : 0;
}

// the out-of-line copies (in the module) for values that are not known at compile time
MODULE_PART static uint32_t psf_rt_from_i32(int32_t i) { return psf_from_i32(i); }
MODULE_PART static uint32_t psf_rt_from_u32(uint32_t u) { return psf_from_mag(u, 0); }
MODULE_PART static int32_t  psf_rt_to_i32(uint32_t b) { return psf_to_i32(b); }
MODULE_PART static uint32_t psf_rt_to_u32(uint32_t b) { return psf_to_u32(b); }
MODULE_PART static int32_t  psf_rt_cmp(uint32_t x, uint32_t y) { return psf_cmp(x, y); }

typedef uint32_t (*psf_op2_t)(uint32_t, uint32_t);
#define PSF_JT(n) ((psf_op2_t)(gettbl()->jt[n]))

struct pico_sf {
  uint32_t b;

  pico_sf() = default;                                  // like float: uninitialised, trivial
  PSF_INL constexpr pico_sf(uint32_t v, int) : b(v) {}  // from a bit pattern
  PSF_INL constexpr pico_sf(float f) : b(__builtin_bit_cast(uint32_t, f)) {}   // literal: folds to an immediate
  template <typename T, typename std::enable_if<std::is_integral<T>::value, int>::type = 0>
  PSF_INL constexpr pico_sf(T i) : b(0) {
    if (std::is_signed<T>::value) {
      b = __builtin_constant_p(i) ? psf_from_i32((int32_t)i) : psf_rt_from_i32((int32_t)i);
    } else {
      b = __builtin_constant_p(i) ? psf_from_mag((uint32_t)i, 0) : psf_rt_from_u32((uint32_t)i);
    }
  }

  template <typename T, typename std::enable_if<std::is_integral<T>::value, int>::type = 0>
  PSF_INL constexpr operator T() const {
    if (std::is_same<T, bool>::value) { return (b & 0x7FFFFFFFu) != 0; }
    if (std::is_signed<T>::value) { return (T)(__builtin_constant_p(b) ? psf_to_i32(b) : psf_rt_to_i32(b)); }
    return (T)(__builtin_constant_p(b) ? psf_to_u32(b) : psf_rt_to_u32(b));
  }
  PSF_INL constexpr operator float() const { return __builtin_bit_cast(float, b); }   // for the jump table macros

  PSF_INL pico_sf operator-() const { return pico_sf(b ^ 0x80000000u, 0); }
  PSF_INL pico_sf operator+() const { return pico_sf(b, 0); }   // (no *this: module_defines.h #defines `this`)
};
static_assert(sizeof(pico_sf) == 4 && std::is_trivially_copyable<pico_sf>::value, "pico_sf must be a plain 32 bit value");

PSF_INL pico_sf psf_add(pico_sf a, pico_sf c) { return pico_sf(PSF_JT(43)(a.b, c.b), 0); }
PSF_INL pico_sf psf_sub(pico_sf a, pico_sf c) { return pico_sf(PSF_JT(41)(a.b, c.b), 0); }
PSF_INL pico_sf psf_mul(pico_sf a, pico_sf c) { return pico_sf(PSF_JT(40)(a.b, c.b), 0); }
PSF_INL pico_sf psf_div(pico_sf a, pico_sf c) { return pico_sf(PSF_JT(39)(a.b, c.b), 0); }
PSF_INL int32_t psf_c(pico_sf a, pico_sf c) {
  return (__builtin_constant_p(a.b) && __builtin_constant_p(c.b)) ? psf_cmp(a.b, c.b) : psf_rt_cmp(a.b, c.b);
}

// both operands pico_sf, or one of them an arithmetic value (int, float literal): no built-in candidate
// can win, so mixed expressions never fall back to native float/int arithmetic
template <typename T> struct psf_ok { static const bool v = std::is_arithmetic<T>::value || std::is_same<T, pico_sf>::value; };
#define PSF_BIN(OP, FN) \
  PSF_INL pico_sf operator OP(pico_sf a, pico_sf c) { return FN(a, c); } \
  template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0> \
  PSF_INL pico_sf operator OP(pico_sf a, T c) { return FN(a, pico_sf(c)); } \
  template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0> \
  PSF_INL pico_sf operator OP(T a, pico_sf c) { return FN(pico_sf(a), c); } \
  PSF_INL pico_sf &operator OP##=(pico_sf &a, pico_sf c) { a = FN(a, c); return a; } \
  template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0> \
  PSF_INL pico_sf &operator OP##=(pico_sf &a, T c) { a = FN(a, pico_sf(c)); return a; }
PSF_BIN(+, psf_add)
PSF_BIN(-, psf_sub)
PSF_BIN(*, psf_mul)
PSF_BIN(/, psf_div)
#undef PSF_BIN

// an integer variable on the left: `i += f` -> the result converted back like the native expression
#define PSF_IBIN(OP, FN) \
  template <typename T, typename std::enable_if<std::is_integral<T>::value, int>::type = 0> \
  PSF_INL T &operator OP##=(T &a, pico_sf c) { a = (T)FN(pico_sf(a), c); return a; }
PSF_IBIN(+, psf_add)
PSF_IBIN(-, psf_sub)
PSF_IBIN(*, psf_mul)
PSF_IBIN(/, psf_div)
#undef PSF_IBIN

#define PSF_CMP(OP, EXPR) \
  PSF_INL bool operator OP(pico_sf a, pico_sf c) { int32_t r = psf_c(a, c); return EXPR; } \
  template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0> \
  PSF_INL bool operator OP(pico_sf a, T x) { int32_t r = psf_c(a, pico_sf(x)); return EXPR; } \
  template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0> \
  PSF_INL bool operator OP(T x, pico_sf c) { int32_t r = psf_c(pico_sf(x), c); return EXPR; }
PSF_CMP(<,  r == -1)
PSF_CMP(>,  r == 1)
PSF_CMP(<=, r == -1 || r == 0)
PSF_CMP(>=, r == 1 || r == 0)
PSF_CMP(==, r == 0)
PSF_CMP(!=, r != 0)
#undef PSF_CMP

#endif  // PICOTTS_SOFTFLOAT_H
