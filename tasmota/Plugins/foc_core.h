/*
  foc_core.h - MuShibo two-wheel robot: FOC (voltage torque mode) + IMU filter + LQR balance, platform independent (27.11.2026).

  Port of the original wl_pro_robot.ino (simpleFOC + MPU6050_tockn), without Arduino/simpleFOC. The same file is used
    - on the Mac for the host test (-DFOC_HOST, libm), and
    - inside the plugin (xblib_06_foc.cpp, floats only via fdiv/sinf/cosf/float_i32/ui32_float macros of the plugin ABI).
  Plugin rules kept here: NO float literals in the code (every constant comes from FOC_K_LIST / FOC_P_LIST, copied into RAM once by
  foc_init() with 32 bit word reads, because the plugin tables live in the instruction bus mapped flash), division only through FDIV,
  int<->float only through I2F/F2U, no double, no 64 bit, no libgcc helpers.

  Parameters and telemetry share one float array x[], index = enum X_*. TinyC writes/reads it with fcall("foc_set", idx, value) and
  fcall("foc_get", idx, 0). Documentation of the indices: software/FIRMWARE_KONZEPT.md.

  Copyright (C) 2026  Gerhard Mutz / claude   GPL v3
*/
#ifndef FOC_CORE_H
#define FOC_CORE_H

#include <stdint.h>

#define FOC_INL static inline __attribute__((always_inline))   /* plugin: functions outside MODULE_PART would land in the host firmware */
#ifdef FOC_HOST
#include <math.h>
#include <string.h>
#define FOC_JT
#define FOC_JT_SAVE
#define FOC_JT_RESTORE
#define FDIV(a, b)  ((a) / (b))
#define FSIN(a)     sinf(a)
#define FCOS(a)     cosf(a)
#define I2F(i)      ((float)(i))
#define F2U(f)      ((uint32_t)(f))
#else
#define FOC_JT_SAVE    void (* const *jt_keep)() = f->jt;
#define FOC_JT_RESTORE f->jt = jt_keep;
#define FOC_JT      void (* const *jt)() = f->jt;      /* the plugin macros (fdiv, sinf, float_i32, ...) need `jt` in scope */
#define FDIV(a, b)  fdiv((a), (b))
#define FSIN(a)     jsinf(a)
#define FCOS(a)     jcosf(a)
#define I2F(i)      float_i32((int32_t)(i))
#define F2U(f)      ui32_float(f)
#endif

// ---------------------------------------------------------------- constants (index K_*, value) ---
#define FOC_K_LIST(X) \
  X(ZERO, 0.0f)        X(ONE, 1.0f)         X(HALF, 0.5f)        X(TWO, 2.0f)         X(PI, 3.14159265f) \
  X(TWOPI, 6.2831853f) X(PI2, 1.5707963f)   X(PI32, 4.7123890f)  X(SQ32, 0.8660254f)  X(DEG, 57.295780f) \
  X(INV16384, 0.000061035156f) X(INV655, 0.015267176f) X(ENC, 0.0015339808f) X(E6, 0.000001f) X(M65535, 65535.0f) \
  X(A1, 0.9998660f)    X(A3, -0.3302995f)   X(A5, 0.1801410f)    X(A7, -0.0851330f)   X(A9, 0.0208351f) \
  X(TFVEL, 0.01f)      X(P1, 0.1f)          X(N15, 15.0f)        X(N10, 10.0f)        X(N50, 50.0f) \
  X(N5, 5.0f)          X(N4, 4.0f)          X(N8, 8.0f)          X(N256, 256.0f)      X(C2048, 2048.0f) \
  X(C4096, 4096.0f)    X(E3, 0.001f)        X(P7, 0.7f)          X(P6, 0.6f)          X(N64, 64.0f) \
  X(N50H, 50.0f)       X(N005, 0.05f)       X(N02, 0.02f)        X(N200, 200.0f)      X(N05S, 0.5f)
#define KV_ENUM(n, v) K_##n,
#define KV_VAL(n, v)  v,
enum { FOC_K_LIST(KV_ENUM) K_N };

// ---------------------------------------------------------------- parameters/telemetry: x[] index, default ---
#define FOC_P_LIST(X) \
  X(KA, 1.0f)      X(KG, 0.06f)     X(KD, 0.5f)      X(KS, 0.7f)      X(KYA, 1.0f)     X(KYG, 0.04f) \
  X(KUP, 1.0f)     X(KUI, 15.0f)    X(KZ, 0.002f)    X(ANG0, -2.25f)  X(TFJOY, 0.2f)   X(TFZ, 0.1f) \
  X(VLIM, 1.0f)    X(VSUP, 8.0f)    X(VALIGN, 1.0f)  X(PP, 7.0f)      X(FALL, 25.0f)   X(RECOV, 10.0f) \
  X(RECOVS, 0.4f)  X(GC, 0.98f)     X(DIR1, 0.0f)    X(DIR2, 0.0f)    X(ZEL1, 0.0f)    X(ZEL2, 0.0f) \
  X(CMD, 0.0f)     X(JOYX, 0.0f)    X(JOYY, 0.0f)    X(HEIGHT, 32.0f) X(HB, 0.0f)      X(HBTO, 0.5f) \
  X(HAUTO, 1.0f)   X(ALIGNED, 0.0f) X(SIM, 0.0f)     X(SAX, 0.0f)     X(SAY, 0.0f)     X(SAZ, 16384.0f) \
  X(SGX, 0.0f)     X(SGY, 0.0f)     X(SGZ, 0.0f)     X(SE1, 0.0f)     X(SE2, 0.0f)     X(GOX, 0.0f) \
  X(GOY, 0.0f)     X(GOZ, 0.0f)     X(JUMP, 0.0f)    X(SPD, 0.0f)     X(R1, 0.0f)      X(R2, 0.0f) \
  X(R3, 0.0f)      X(R4, 0.0f)      X(R5, 0.0f) \
  /* telemetry (read only) */ \
  X(T_STATE, 0.0f) X(T_ANGLE, 0.0f) X(T_GYRO, 0.0f)  X(T_ROLL, 0.0f)  X(T_YAWG, 0.0f)  X(T_DIST, 0.0f) \
  X(T_SPEED, 0.0f) X(T_UQ1, 0.0f)   X(T_UQ2, 0.0f)   X(T_ZERO, 0.0f)  X(T_DT, 0.0f)    X(T_DTMAX, 0.0f) \
  X(T_ITER, 0.0f)  X(T_FAULT, 0.0f) X(T_SH1, 0.0f)   X(T_SH2, 0.0f)   X(T_PPE1, 0.0f)  X(T_PPE2, 0.0f) \
  X(T_YAW, 0.0f)   X(T_VEL1, 0.0f)  X(T_VEL2, 0.0f)  X(T_EL1, 0.0f)   X(T_EL2, 0.0f)   X(T_UCTL, 0.0f) X(T_STEP, 0.0f) X(T_STEPMAX, 0.0f) \
  /* ToF emergency brake (27.11.2026): TOFEN bit0 front, bit1 rear; distances in mm */ \
  X(TOFEN, 0.0f)   X(TOFSTOP, 150.0f) X(TOFSLOW, 400.0f) X(TOFBRK, 30.0f) X(TOFTILT, 10.0f) X(TOFSIGN, 1.0f) \
  X(STOF, 8190.0f) X(STOB, 8190.0f)   X(T_TOFF, 0.0f)    X(T_TOFB, 0.0f)  X(T_TOFACT, 0.0f) X(T_TOFINIT, 0.0f) \
  /* bench test with ONE leg: MASK bit0 = motor 1, bit1 = motor 2 (3 = both + IMU, normal). MASK != 3: align only, no run, IMU ignored */ \
  X(MASK, 3.0f) \
  /* torque test of the motors in MASK (cmd 4): q-axis volts, limited by VLIM, max 3 s, needs DIR/ZEL (an alignment) and a running heartbeat */ \
  X(TEST1, 0.0f) \
  /* align: seconds for ONE electrical turn forward (and again back); 1.0 = original; slower turn = rotor follows cogging better (03.12.2026) */ \
  X(TALIGN, 1.0f) \
  /* 1 = MASK 3 without IMU: align + torque test of both motors on the bench (RUN stays refused) (03.12.2026) */ \
  X(NOIMU, 0.0f)
#define PV_ENUM(n, v) X_##n,
#define PV_VAL(n, v)  v,
enum { FOC_P_LIST(PV_ENUM) X_N };

enum { S_OFF = 0, S_ALIGN = 1, S_RUN = 2, S_FALLEN = 3, S_FAULT = 4, S_CAL = 5, S_TEST = 6 };
enum { FT_ENC = 1, FT_IMU = 2, FT_NOTALIGNED = 4, FT_HB = 8, FT_NOMOVE = 16, FT_PP = 32, FT_TOF = 64 };

typedef struct {
  uint16_t enc[2];        // AS5600 raw angle 0..4095
  int16_t  imu[7];        // ax ay az temp gx gy gz (raw)
  uint8_t  enc_ok;        // bit0 / bit1: encoder 1/2 read ok
  uint8_t  imu_ok;
  uint16_t tof[2];        // VL53L0X distance in mm, [0] front, [1] rear
  uint8_t  tof_ok;        // bit0 / bit1: a fresh valid reading exists
} FOC_IN;

typedef struct {
#ifdef FOC_HOST
  void *jt;
#else
  void (* const *jt)();          // plugin jump table, set by the plugin after foc_init()
#endif
  float x[X_N];
  float K[K_N];
  uint16_t duty[2][3];    // 0..65535
  uint8_t  enable[2];     // 1 = outputs released, 0 = brake (all low)
  // IMU
  float angX, angY, angZ, gyX, gyY, gyZ;
  uint8_t imu_init;
  // encoders
  int32_t acc[2];         // unwrapped raw counts
  uint16_t prev[2];
  uint8_t  enc_init[2];
  float sh[2], vel[2];
  // filters / pid state
  float lpf_joy, lpf_zero, u_int, u_err_prev, spd_last, speed_prev;
  float dist_zero, yaw_total, yaw_prev_z, uncontrol_t;
  uint8_t uncontrol, stopflag, started, dist_init;
  float joyx_last, joyy_last;
  // state machine
  uint8_t state, aligned;
  float t_state;
  float al_mid[2], al_end[2];
  float hb_age, hb_last;
  uint8_t fault_lat;
  // gyro calibration
  int32_t cal_n; float cal_s[3];
  // electrical angle used at the last output (for telemetry)
  float uq[2];
  float tof[2]; uint8_t tof_ok;     // latest ToF distances (mm) and validity
} FOC;

FOC_INL float foc_abs(float a, const FOC *f) { return a < f->K[K_ZERO] ? -a : a; }
FOC_INL float foc_clamp(float a, float lim, const FOC *f) {
  if (a > lim) return lim;
  if (a < -lim) return -lim;
  (void)f;
  return a;
}

// ---------------------------------------------------------------- init ---
// ktab / ptab: word readable tables (host: the arrays, plugin: PROGMEM address + EXEC_OFFSET). Copies with 32 bit reads.
FOC_INL void foc_copyf(float *dst, const uint32_t *src, int n) {
  for (int i = 0; i < n; i++) {
    uint32_t w = ((const volatile uint32_t *)src)[i];
    uint32_t *d = (uint32_t *)&dst[i];
    *d = w;
  }
}
FOC_INL void foc_init(FOC *f, const uint32_t *ktab, const uint32_t *ptab) {
  uint8_t *p = (uint8_t *)f;
  FOC_JT_SAVE
  for (uint32_t i = 0; i < (uint32_t)sizeof(FOC); i++) p[i] = 0;
  FOC_JT_RESTORE
  foc_copyf(f->K, ktab, K_N);
  foc_copyf(f->x, ptab, X_N);
  f->state = S_OFF;
}

// ---------------------------------------------------------------- math helpers ---
// atan2 in radians (polynomial, error < 2e-5)
FOC_INL float foc_atan2(const FOC *f, float y, float x) {
  FOC_JT
  const float *K = f->K;
  float ax = foc_abs(x, f), ay = foc_abs(y, f), z, r, z2;
  int swap = 0;
  if (ax < K[K_E6] && ay < K[K_E6]) return K[K_ZERO];
  if (ay > ax) { z = FDIV(ax, ay); swap = 1; } else { z = FDIV(ay, ax); }
  z2 = z * z;
  r = z * (K[K_A1] + z2 * (K[K_A3] + z2 * (K[K_A5] + z2 * (K[K_A7] + z2 * K[K_A9]))));
  if (swap) r = K[K_PI2] - r;
  if (x < K[K_ZERO]) r = K[K_PI] - r;
  if (y < K[K_ZERO]) r = -r;
  return r;
}

FOC_INL float foc_norm(const FOC *f, float a) {
  while (a < f->K[K_ZERO]) a += f->K[K_TWOPI];
  while (a >= f->K[K_TWOPI]) a -= f->K[K_TWOPI];
  return a;
}

// simpleFOC low pass: y = a*y + (1-a)*x, a = Tf/(Tf+dt)
FOC_INL float foc_lpf(const FOC *f, float *y, float x, float tf, float dt) {
  FOC_JT
  float a = FDIV(tf, tf + dt);
  *y = a * (*y) + (f->K[K_ONE] - a) * x;
  return *y;
}

// ---------------------------------------------------------------- sensors ---
FOC_INL void foc_imu(FOC *f, const int16_t r[7], float dt) {
  FOC_JT
  const float *K = f->K;
  float ax = I2F(r[0]) * K[K_INV16384], ay = I2F(r[1]) * K[K_INV16384], az = I2F(r[2]) * K[K_INV16384];
  float gx = I2F(r[4]) * K[K_INV655], gy = I2F(r[5]) * K[K_INV655], gz = I2F(r[6]) * K[K_INV655];
  float offx = f->x[X_GOX] * K[K_INV655], offy = f->x[X_GOY] * K[K_INV655], offz = f->x[X_GOZ] * K[K_INV655];
  float aax, aay, gc = f->x[X_GC];
  gx -= offx; gy -= offy; gz -= offz;
  aax = foc_atan2(f, ay, az + foc_abs(ax, f)) * K[K_DEG];
  aay = -foc_atan2(f, ax, az + foc_abs(ay, f)) * K[K_DEG];
  if (!f->imu_init) { f->angX = aax; f->angY = aay; f->angZ = K[K_ZERO]; f->imu_init = 1; }
  else {
    f->angX = gc * (f->angX + gx * dt) + (K[K_ONE] - gc) * aax;
    f->angY = gc * (f->angY + gy * dt) + (K[K_ONE] - gc) * aay;
    f->angZ = f->angZ + gz * dt;
  }
  f->gyX = gx; f->gyY = gy; f->gyZ = gz;
}

FOC_INL void foc_enc(FOC *f, int m, uint16_t raw, float dt) {
  FOC_JT
  const float *K = f->K;
  int32_t d;
  float dir = f->x[m ? X_DIR2 : X_DIR1], v;
  if (dir == K[K_ZERO]) dir = K[K_ONE];                  // direction unknown (before alignment): use +1
  if (!f->enc_init[m]) { f->enc_init[m] = 1; f->prev[m] = raw; }
  d = (int32_t)raw - (int32_t)f->prev[m];
  if (d > 2047) d -= 4096; else if (d < -2048) d += 4096;
  f->prev[m] = raw;
  f->acc[m] += d;
  f->sh[m] = dir * I2F(f->acc[m]) * K[K_ENC];
  if (dt > K[K_ZERO]) {
    v = FDIV(dir * I2F(d) * K[K_ENC], dt);
    foc_lpf(f, &f->vel[m], v, K[K_TFVEL], dt);
  }
}

// mechanical angle 0..2pi from the raw count and electrical angle (simpleFOC: normalize(dir*pp*mech - zero))
FOC_INL float foc_el(FOC *f, int m, float dir, float zel) {
  FOC_JT
  float mech = I2F(f->prev[m]) * f->K[K_ENC];
  return foc_norm(f, dir * f->x[X_PP] * mech - zel);
}

// ---------------------------------------------------------------- FOC output (SinePWM, inverse Park) ---
FOC_INL void foc_phase(FOC *f, int m, float uq, float ud, float el) {
  FOC_JT
  const float *K = f->K;
  float vs = f->x[X_VSUP], c = vs * K[K_HALF], ca, sa, ua, ub, uc, al, be, inv;
  float lim = f->x[X_VLIM];
  uint16_t *d = f->duty[m];
  uq = foc_clamp(uq, lim, f);
  ud = foc_clamp(ud, lim, f);
  el = foc_norm(f, el);
  ca = FCOS(el); sa = FSIN(el);
  al = ca * ud - sa * uq;
  be = sa * ud + ca * uq;
  ua = al + c;
  ub = -K[K_HALF] * al + K[K_SQ32] * be + c;
  uc = -K[K_HALF] * al - K[K_SQ32] * be + c;
  inv = FDIV(K[K_ONE], vs);
  ua = foc_clamp(ua * inv - K[K_HALF], K[K_HALF], f) + K[K_HALF];   // 0..1
  ub = foc_clamp(ub * inv - K[K_HALF], K[K_HALF], f) + K[K_HALF];
  uc = foc_clamp(uc * inv - K[K_HALF], K[K_HALF], f) + K[K_HALF];
  d[0] = (uint16_t)F2U(ua * K[K_M65535]);
  d[1] = (uint16_t)F2U(ub * K[K_M65535]);
  d[2] = (uint16_t)F2U(uc * K[K_M65535]);
}

FOC_INL void foc_zero_out(FOC *f, int m) {
  FOC_JT          // zero torque: 50 % on all phases
  const float *K = f->K;
  uint16_t h = (uint16_t)F2U(K[K_HALF] * K[K_M65535]);
  f->duty[m][0] = h; f->duty[m][1] = h; f->duty[m][2] = h;
}

// ---------------------------------------------------------------- simpleFOC PID (P, I trapezoid, limit) ---
FOC_INL float foc_pid_p(const FOC *f, float p, float err, float lim) { return foc_clamp(p * err, lim, f); }

FOC_INL float foc_pid_u(FOC *f, float err, float dt) {
  const float *K = f->K;
  float ti = f->u_int + f->x[X_KUI] * dt * K[K_HALF] * (err + f->u_err_prev), out;
  ti = foc_clamp(ti, K[K_N8], f);
  out = foc_clamp(f->x[X_KUP] * err + ti, K[K_N8], f);
  f->u_int = ti; f->u_err_prev = err;
  return out;
}

// ---------------------------------------------------------------- ToF emergency brake ---
// Works on the joystick command: forward = joy * TOFSIGN > 0. Between TOFSLOW and TOFSTOP the command towards the obstacle is scaled
// down linearly to zero; below TOFSTOP the robot is pushed AWAY with up to TOFBRK joystick units (a balancing robot cannot simply stop).
// Ignored while the body leans more than TOFTILT degrees (the sensor sees the floor then).
FOC_INL float foc_tof_joy(FOC *f, float joy) {
  FOC_JT
  const float *K = f->K;
  float *x = f->x;
  float sign = x[X_TOFSIGN], jf = joy * sign, stop = x[X_TOFSTOP], slow = x[X_TOFSLOW], brk = x[X_TOFBRK], r, d;
  uint32_t en = F2U(x[X_TOFEN]), act = 0;
  if (en == 0 || foc_abs(f->angY, f) > x[X_TOFTILT]) { x[X_T_TOFACT] = K[K_ZERO]; return joy; }
  if ((en & 1) && (f->tof_ok & 1)) {                       // front
    d = f->tof[0];
    if (d < slow) {
      if (slow > stop) { r = FDIV(d - stop, slow - stop); if (r < K[K_ZERO]) r = K[K_ZERO]; if (r > K[K_ONE]) r = K[K_ONE]; }
      else r = d > stop ? K[K_ONE] : K[K_ZERO];
      if (jf > K[K_ZERO]) jf = jf * r;
      if (d < stop) jf -= brk * FDIV(stop - d, stop);
      act |= 1;
    }
  }
  if ((en & 2) && (f->tof_ok & 2)) {                       // rear
    d = f->tof[1];
    if (d < slow) {
      if (slow > stop) { r = FDIV(d - stop, slow - stop); if (r < K[K_ZERO]) r = K[K_ZERO]; if (r > K[K_ONE]) r = K[K_ONE]; }
      else r = d > stop ? K[K_ONE] : K[K_ZERO];
      if (jf < K[K_ZERO]) jf = jf * r;
      if (d < stop) jf += brk * FDIV(stop - d, stop);
      act |= 2;
    }
  }
  x[X_T_TOFACT] = I2F((int)act);
  return jf * sign;
}

// ---------------------------------------------------------------- balance (port of lqr_balance_loop + yaw_loop) ---
FOC_INL void foc_balance(FOC *f, float dt, float *t1, float *t2) {
  const float *K = f->K;
  float *x = f->x;
  float dist = -K[K_HALF] * (f->sh[0] + f->sh[1]);
  float speed = -K[K_HALF] * (f->vel[0] + f->vel[1]);
  float ang = f->angY, gyro = f->gyY;
  float a_c, g_c, d_c, s_c, u, joyy = foc_tof_joy(f, x[X_JOYY]), joyx = x[X_JOYX], dz, ks = x[X_KS], yaw_c, yaw;
  int wheels_off;

  if (!f->dist_init) { f->dist_zero = dist; f->dist_init = 1; }
  a_c = foc_pid_p(f, x[X_KA], ang - x[X_ANG0], K[K_N8]);
  g_c = foc_pid_p(f, x[X_KG], gyro, K[K_N8]);

  if (joyy != K[K_ZERO]) { f->dist_zero = dist; f->u_err_prev = K[K_ZERO]; }
  if ((f->joyx_last != K[K_ZERO] && joyx == K[K_ZERO]) || (f->joyy_last != K[K_ZERO] && joyy == K[K_ZERO])) f->stopflag = 1;
  if (f->stopflag == 1 && foc_abs(speed, f) < K[K_N05S]) { f->dist_zero = dist; f->stopflag = 0; }
  if (foc_abs(speed, f) > K[K_N15]) f->dist_zero = dist;
  f->joyx_last = joyx; f->joyy_last = joyy;

  if (x[X_HAUTO] != K[K_ZERO]) {                          // pid_speed.P by body height (original: <50: 0.7, <64: 0.6, else 0.5)
    if (x[X_HEIGHT] < K[K_N50H]) ks = K[K_P7]; else if (x[X_HEIGHT] < K[K_N64]) ks = K[K_P6]; else ks = K[K_HALF];
    x[X_KS] = ks;
  }
  d_c = foc_pid_p(f, x[X_KD], dist - f->dist_zero, K[K_N8]);
  foc_lpf(f, &f->lpf_joy, joyy, x[X_TFJOY], dt);
  s_c = foc_pid_p(f, ks, speed - K[K_P1] * f->lpf_joy, K[K_N8]);

  wheels_off = (foc_abs(speed - f->speed_prev, f) > K[K_N10]) || foc_abs(speed, f) > K[K_N50] || x[X_JUMP] != K[K_ZERO];
  f->speed_prev = speed;
  if (wheels_off) { f->dist_zero = dist; u = a_c + g_c; f->u_err_prev = K[K_ZERO]; }
  else u = a_c + g_c + d_c + s_c;

  if (foc_abs(u, f) < K[K_N5] && joyy == K[K_ZERO] && foc_abs(d_c, f) < K[K_N4] && x[X_JUMP] == K[K_ZERO]) {
    u = foc_pid_u(f, u, dt);
    foc_lpf(f, &f->lpf_zero, d_c, x[X_TFZ], dt);
    x[X_ANG0] -= foc_pid_p(f, x[X_KZ], f->lpf_zero, K[K_N4]);
  } else f->u_err_prev = K[K_ZERO];

  // yaw: total = integral of the z gyro + joystick x
  f->yaw_total += f->gyZ * dt + joyx * dt;
  yaw_c = foc_pid_p(f, x[X_KYA], f->yaw_total, K[K_N8]);
  yaw = yaw_c + foc_pid_p(f, x[X_KYG], f->gyZ, K[K_N8]);

  *t1 = -K[K_HALF] * (u + yaw);
  *t2 = -K[K_HALF] * (u - yaw);
  x[X_T_DIST] = dist; x[X_T_SPEED] = speed; x[X_T_UCTL] = u; x[X_T_YAW] = f->yaw_total;
  (void)dz;
}

// ---------------------------------------------------------------- state machine ---
// One call per control iteration. Fills duty[][] and enable[]; the platform layer writes them to MCPWM.
FOC_INL void foc_step(FOC *f, const FOC_IN *in, float dt) {
  FOC_JT
  const float *K = f->K;
  float *x = f->x;
  int m, cmd = (int)0;
  float t1 = K[K_ZERO], t2 = K[K_ZERO], el, c = x[X_CMD];
  uint32_t flt = (uint32_t)F2U(x[X_T_FAULT]);
  uint32_t mask = (uint32_t)F2U(x[X_MASK]) & 3;
  if (mask == 0) mask = 3;

  // sensors (a motor outside MASK is not read and is no fault)
  if (in->imu_ok) foc_imu(f, in->imu, dt); else if (mask == 3 && x[X_NOIMU] == K[K_ZERO]) flt |= FT_IMU;
  for (m = 0; m < 2; m++) {
    if (!(mask & (1 << m))) continue;
    if (in->enc_ok & (1 << m)) foc_enc(f, m, in->enc[m], dt); else flt |= FT_ENC;
  }
  f->tof_ok = in->tof_ok;
  f->tof[0] = I2F(in->tof[0]); f->tof[1] = I2F(in->tof[1]);
  x[X_T_TOFF] = (in->tof_ok & 1) ? f->tof[0] : K[K_ZERO];
  x[X_T_TOFB] = (in->tof_ok & 2) ? f->tof[1] : K[K_ZERO];
  { uint32_t en = F2U(x[X_TOFEN]); if (((en & 1) && !(in->tof_ok & 1)) || ((en & 2) && !(in->tof_ok & 2))) flt |= FT_TOF; }
  x[X_T_ANGLE] = f->angY; x[X_T_GYRO] = f->gyY; x[X_T_ROLL] = f->angX; x[X_T_YAWG] = f->gyZ;
  x[X_T_SH1] = f->sh[0]; x[X_T_SH2] = f->sh[1]; x[X_T_VEL1] = f->vel[0]; x[X_T_VEL2] = f->vel[1];

  // command decode: 0 off, 1 align, 2 run, 3 gyro calibration
  if (c < K[K_HALF]) cmd = 0; else if (c < K[K_ONE] + K[K_HALF]) cmd = 1; else if (c < K[K_TWO] + K[K_HALF]) cmd = 2; else if (c < K[K_TWO] + K[K_TWO] - K[K_HALF]) cmd = 3; else cmd = 4;
  if (x[X_ALIGNED] != K[K_ZERO]) f->aligned = 1;

  // heartbeat (only while running)
  if (x[X_HB] != f->hb_last) { f->hb_last = x[X_HB]; f->hb_age = K[K_ZERO]; } else f->hb_age += dt;

  if (f->state == S_FAULT) { if (cmd == 0) f->state = S_OFF; }          // fault bits stay latched until the next command
  else if (cmd == 0 && f->state != S_OFF) { f->state = S_OFF; }
  else if (f->state == S_OFF) {
    if (cmd == 1) { f->state = S_ALIGN; f->t_state = K[K_ZERO]; f->aligned = 0; x[X_ALIGNED] = K[K_ZERO]; flt = 0; }
    else if (cmd == 4) {                                                   // torque test: needs an alignment (DIR / ZEL of every motor in MASK)
      if ((((mask & 1) && x[X_DIR1] == K[K_ZERO]) || ((mask & 2) && x[X_DIR2] == K[K_ZERO]))) { flt |= FT_NOTALIGNED; f->state = S_FAULT; }
      else { f->state = S_TEST; f->t_state = K[K_ZERO]; f->hb_age = K[K_ZERO]; flt = 0; }
    }
    else if (cmd == 3) { f->state = S_CAL; f->cal_n = 0; f->cal_s[0] = f->cal_s[1] = f->cal_s[2] = K[K_ZERO]; }
    else if (cmd == 2) {
      if (!f->aligned) { flt |= FT_NOTALIGNED; f->state = S_FAULT; }
      else if (mask == 3 && in->imu_ok && in->enc_ok == 3) {
        f->state = S_RUN; f->dist_init = 0; f->uncontrol = 0; f->u_int = K[K_ZERO]; f->u_err_prev = K[K_ZERO];
        f->yaw_total = K[K_ZERO]; f->hb_age = K[K_ZERO]; flt = 0;
      } else { flt |= FT_ENC; f->state = S_FAULT; }
    }
  }
  else if ((f->state == S_ALIGN || f->state == S_CAL) && cmd == 2) { f->state = S_OFF; }
  else if (f->state == S_TEST && cmd != 4) { f->state = S_OFF; }

  // run the state
  if (f->state == S_CAL) {
    f->cal_s[0] += I2F(in->imu[4]); f->cal_s[1] += I2F(in->imu[5]); f->cal_s[2] += I2F(in->imu[6]); f->cal_n++;
    if (f->cal_n >= 200) {
      float inv = FDIV(K[K_ONE], I2F(f->cal_n));
      x[X_GOX] = f->cal_s[0] * inv; x[X_GOY] = f->cal_s[1] * inv; x[X_GOZ] = f->cal_s[2] * inv;
      f->state = S_OFF; x[X_CMD] = K[K_ZERO]; f->imu_init = 0;
    }
  }
  else if (f->state == S_TEST) {
    // torque test: q-axis voltage TEST1 (limited by VLIM) on the motors in MASK. Stops by itself after 3 s or when the heartbeat stops.
    f->t_state += dt;
    if (f->t_state > K[K_TWO] + K[K_ONE] || (x[X_HBTO] > K[K_ZERO] && f->hb_age > x[X_HBTO])) { f->state = S_OFF; x[X_CMD] = K[K_ZERO]; if (f->hb_age > x[X_HBTO]) flt |= FT_HB; }
    else {
      for (m = 0; m < 2; m++) {
        if (mask & (1 << m)) {
          float uq = foc_clamp(x[X_TEST1], x[X_VLIM], f);
          el = foc_el(f, m, x[m ? X_DIR2 : X_DIR1], x[m ? X_ZEL2 : X_ZEL1]);
          x[m ? X_T_EL2 : X_T_EL1] = el;
          foc_phase(f, m, uq, K[K_ZERO], el);
          x[m ? X_T_UQ2 : X_T_UQ1] = uq;
          f->enable[m] = 1;
        } else foc_zero_out(f, m);
      }
    }
  }
  else if (f->state == S_ALIGN) {
    // simpleFOC initFOC: hold 3pi/2 (0.7 s), one electrical turn forward (1 s), back (1 s), hold (0.7 s). Direction from the
    // mechanical movement, zero electric angle from the final hold. Both motors in parallel.
    float t = f->t_state, ang_el, v = x[X_VALIGN];
    float ta = x[X_TALIGN] < K[K_N05S] * K[K_HALF] ? K[K_ONE] : x[X_TALIGN];   // seconds per electrical turn, < 0.25 s -> 1.0 (original)
    float h1 = K[K_N05S] + K[K_N02] * K[K_N10];            // 0.7 s  (0.5 + 0.2)
    if (t < h1) ang_el = K[K_PI32];
    else if (t < h1 + ta) ang_el = K[K_PI32] + K[K_TWOPI] * FDIV(t - h1, ta);
    else if (t < h1 + ta + ta) ang_el = K[K_PI32] + K[K_TWOPI] * (K[K_ONE] - FDIV(t - h1 - ta, ta));
    else ang_el = K[K_PI32];
    for (m = 0; m < 2; m++) { if (mask & (1 << m)) foc_phase(f, m, v, K[K_ZERO], ang_el); else foc_zero_out(f, m); }   // uq = v (not ud): the field vector then points at ang_el + pi/2, the rotor d-axis locks there and ZEL matches foc_el (simpleFOC convention)
    if (f->t_state < h1 && f->t_state + dt >= h1) { f->al_mid[0] = I2F(f->acc[0]); f->al_mid[1] = I2F(f->acc[1]); }
    if (f->t_state < h1 + ta && f->t_state + dt >= h1 + ta) { f->al_end[0] = I2F(f->acc[0]); f->al_end[1] = I2F(f->acc[1]); }
    f->t_state += dt;
    if (f->t_state >= h1 + ta + ta + h1) {
      uint32_t ok = 1;
      for (m = 0; m < 2; m++) {
        float mv = (f->al_end[m] - f->al_mid[m]) * K[K_ENC];      // mechanical movement of one electrical turn, signed rad
        float dir = mv > K[K_ZERO] ? K[K_ONE] : -K[K_ONE], amv = foc_abs(mv, f), mech;
        if (!(mask & (1 << m))) continue;
        if (amv < K[K_E3] * K[K_N5]) { flt |= FT_NOMOVE; ok = 0; continue; }       // < 0.005 rad: the rotor did not move
        x[m ? X_T_PPE2 : X_T_PPE1] = FDIV(K[K_TWOPI], amv);                       // pole pairs estimate
        if (foc_abs(FDIV(K[K_TWOPI], amv) - x[X_PP], f) > K[K_HALF]) flt |= FT_PP;
        mech = I2F(f->prev[m]) * K[K_ENC];
        x[m ? X_DIR2 : X_DIR1] = dir;
        x[m ? X_ZEL2 : X_ZEL1] = foc_norm(f, dir * x[X_PP] * mech);
      }
      if (ok && mask != 3) { f->state = S_OFF; x[X_CMD] = K[K_ZERO]; }     // one-leg bench test: DIR/ZEL/PPE of that motor are set, but the robot stays NOT aligned (no run)
      else if (ok) { f->aligned = 1; x[X_ALIGNED] = K[K_ONE]; f->state = S_OFF; x[X_CMD] = K[K_ZERO]; for (m = 0; m < 2; m++) { f->acc[m] = 0; } }
      else { f->state = S_FAULT; f->enable[0] = f->enable[1] = 0; }
    }
    for (m = 0; m < 2; m++) f->enable[m] = (mask & (1 << m)) ? 1 : 0;
  }
  else if (f->state == S_RUN || f->state == S_FALLEN) {
    float ang = foc_abs(f->angY, f);
    if (x[X_HBTO] > K[K_ZERO] && f->hb_age > x[X_HBTO]) { f->state = S_OFF; flt |= FT_HB; x[X_CMD] = K[K_ZERO]; }
    else {
      foc_balance(f, dt, &t1, &t2);
      if (ang > x[X_FALL]) f->uncontrol = 1;
      if (f->uncontrol) {                                  // fallen: zero torque, restart after 'RECOVS' seconds below 'RECOV' deg
        if (ang < x[X_RECOV]) f->uncontrol_t += dt;
        if (f->uncontrol_t > x[X_RECOVS]) { f->uncontrol = 0; f->uncontrol_t = K[K_ZERO]; }
        t1 = K[K_ZERO]; t2 = K[K_ZERO]; f->state = S_FALLEN;
        f->dist_init = 0; f->u_err_prev = K[K_ZERO];
      } else f->state = S_RUN;
      f->uq[0] = foc_clamp(t1, x[X_VLIM], f); f->uq[1] = foc_clamp(t2, x[X_VLIM], f);
      x[X_T_UQ1] = f->uq[0]; x[X_T_UQ2] = f->uq[1];
      for (m = 0; m < 2; m++) {
        float dir = x[m ? X_DIR2 : X_DIR1];
        el = foc_el(f, m, dir, x[m ? X_ZEL2 : X_ZEL1]);
        x[m ? X_T_EL2 : X_T_EL1] = el;
        foc_phase(f, m, f->uq[m], K[K_ZERO], el);
        f->enable[m] = 1;
      }
    }
  }
  if (f->state == S_OFF || f->state == S_FAULT || f->state == S_CAL) {
    f->enable[0] = f->enable[1] = 0;
    for (m = 0; m < 2; m++) foc_zero_out(f, m);
  }
  // sensor faults while the motors run: stop
  if ((f->state == S_RUN || f->state == S_FALLEN || f->state == S_ALIGN || f->state == S_TEST) && ((mask == 3 && !in->imu_ok && x[X_NOIMU] == K[K_ZERO]) || (in->enc_ok & mask) != mask)) { f->state = S_FAULT; f->enable[0] = f->enable[1] = 0; }   // stays until CMD = 0
  x[X_T_STATE] = I2F((int)f->state);
  x[X_T_FAULT] = I2F((int)flt);
  x[X_T_DT] = dt;
  x[X_T_ITER] = x[X_T_ITER] + K[K_ONE];
  x[X_T_ZERO] = x[X_ANG0];
}

#endif  // FOC_CORE_H
