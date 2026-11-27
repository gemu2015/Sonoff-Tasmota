/*
  xblib_06_foc.cpp - MuShibo two-wheel robot: FOC + IMU + balance as a BLIB plugin (27.11.2026, NOT tested with hardware).

  The control law is in foc_core.h (host-tested). This file is the platform layer: one high priority task (core 1, ~1 kHz) reads the
  AS5600 encoders and the MPU6050 over I2C, runs foc_step() and writes the six PWM channels per motor through the firmware helper
  (jt[219] ext_call 13..18, MCPWM with dead time and software brake).

  TinyC interface (blib registry):
    bcall("foc_start", buf, 20)   buf: [0..5] motor 1 pins UH UL VH VL WH WL, [6..11] motor 2 pins, [12] I2C bus encoder 1, [13] bus encoder 2,
                                        [14] bus IMU, [15] PWM kHz, [16] dead time in 10 ns, [17] I2C clock in 100 kHz, [18] MPU address (0 = 0x68),
                                        [19] AS5600 address (0 = 0x36)
                                  returns 1 = started, <0 error (-1 args, -2 pwm motor 1, -3 pwm motor 2, -4 already running)
    bcall("foc_stop", buf, 1)     stops the task, all outputs low
    fcall("foc_set", idx, value)  write parameter x[idx], returns value      (idx = X_* in foc_core.h)
    fcall("foc_get", idx, 0.0)    read parameter/telemetry x[idx]
  Command: set X_CMD = 1 align, 2 run, 3 gyro calibration, 0 off. Keep X_HB changing (heartbeat) while running.
  SIM: X_SIM = 1 takes IMU/encoder values from X_SAX..X_SGZ / X_SE1, X_SE2 instead of I2C (test without hardware).

  Copyright (C) 2026  Gerhard Mutz / claude   GPL v3
*/

#include "tasmota_options.h"

#ifdef USE_FOC_BLIB_MOD

#define XBLIB_06  1

#include "module.h"
#include "module_defines.h"
#include "foc_core.h"

PUSH_OPTIONS

typedef struct {
  FOC foc;                       // all control state, ~650 bytes
  MCPWM_CFG cfg[2];              // MUST be in RAM
  uint32_t h[2];                 // MCPWM handles
  volatile uint32_t run, exited;
  uint8_t bus_e[2], bus_imu, as_addr, mpu_addr;
  uint8_t last_en[2];
  uint8_t i2c_fail_e[2], i2c_fail_imu;
} MODULE_MEMORY;

MODULE_DESCRIPTOR("FOC", MODULE_TYPE_BLIB, 1<<16|5,
                  "", 0, "", 0, "", 0, "", 0)

// all constants / defaults as float tables in PROGMEM (read by word through EXEC_OFFSET in foc_init)
static const float FOC_KT[] PROGMEM = { FOC_K_LIST(KV_VAL) };
static const float FOC_PT[] PROGMEM = { FOC_P_LIST(PV_VAL) };
static const uint32_t foc_const[] PROGMEM = { 6144, 100000, 400000, 1000000, 20000 };   // [0] task stack bytes, [1..3] I2C clocks, [4] default PWM Hz
static const char tname[] PROGMEM = "FOC";

MODULE_PART void    foc_task(void *p);
MODULE_PART int     foc_start(uint8_t *buf, int len);
MODULE_PART int     foc_stop(uint8_t *buf, int len);
MODULE_PART float   foc_set(float a, float b);
MODULE_PART float   foc_get(float a, float b);
MODULE_PART int32_t mod_func_execute(uint32_t sel);

MODULE_END

// signed float -> int (the jt conversion is unsigned only)
FOC_INL int32_t foc_f2i(const FOC *f, float v) {
  FOC_JT
  float z = f->K[K_ZERO];
  if (v < z) return -(int32_t)ui32_float(-v);
  return (int32_t)ui32_float(v);
}

void foc_task(void *p) {
  SETREGS
  FOC *f = &mem->foc;
  FOC_IN in;
  uint32_t last = jMicros(), now, dtu, i, t0, cpu;
  uint8_t en;
  float dt, dtmax = f->K[K_ZERO];
  uint8_t buf[16];
  uint32_t raw;
  while (mem->run) {
    now = jMicros();
    dtu = now - last;
    last = now;
    if (dtu == 0) dtu = 1;
    dt = I2F(dtu) * f->K[K_E6];
    if (dt > dtmax) dtmax = dt;
    f->x[X_T_DTMAX] = dtmax;
    for (i = 0; i < sizeof(in); i++) ((uint8_t*)&in)[i] = 0;
    if (f->x[X_SIM] != f->K[K_ZERO]) {
      in.imu_ok = 1; in.enc_ok = 3;
      in.imu[0] = (int16_t)foc_f2i(f, f->x[X_SAX]); in.imu[1] = (int16_t)foc_f2i(f, f->x[X_SAY]); in.imu[2] = (int16_t)foc_f2i(f, f->x[X_SAZ]);
      in.imu[4] = (int16_t)foc_f2i(f, f->x[X_SGX]); in.imu[5] = (int16_t)foc_f2i(f, f->x[X_SGY]); in.imu[6] = (int16_t)foc_f2i(f, f->x[X_SGZ]);
      in.enc[0] = (uint16_t)foc_f2i(f, f->x[X_SE1]); in.enc[1] = (uint16_t)foc_f2i(f, f->x[X_SE2]);
    } else {
      for (i = 0; i < 2; i++) {
        uint16_t r16 = 0;
        if (jI2cValidRead16(&r16, mem->as_addr, 0x0C, mem->bus_e[i])) {
          raw = r16;
          in.enc[i] = (uint16_t)((raw << 20) >> 20);               // 12 bit
          in.enc_ok |= (1 << i);
          mem->i2c_fail_e[i] = 0;
        } else if (mem->i2c_fail_e[i] < 100) mem->i2c_fail_e[i]++;
        if (mem->i2c_fail_e[i] < 3 && !(in.enc_ok & (1 << i))) {   // keep the last value for up to 2 failed reads
          in.enc[i] = f->prev[i]; in.enc_ok |= (1 << i);
        }
      }
      jI2cWrite0(mem->mpu_addr, 0x3B, mem->bus_imu);
      if (jI2cReadBuffer0(mem->mpu_addr, buf, 14, mem->bus_imu)) {
        for (i = 0; i < 7; i++) in.imu[i] = (int16_t)((buf[2*i] << 8) | buf[2*i+1]);
        in.imu_ok = 1;
        mem->i2c_fail_imu = 0;
      } else if (mem->i2c_fail_imu < 100) mem->i2c_fail_imu++;
      if (mem->i2c_fail_imu < 3 && !in.imu_ok) in.imu_ok = 1;      // keep the filter state for up to 2 failed reads
    }
    t0 = jMicros();
    foc_step(f, &in, dt);
    for (i = 0; i < 2; i++) {
      if (mem->h[i]) {
        jMcpwmDuty(mem->h[i], f->duty[i][0], f->duty[i][1], f->duty[i][2]);
        en = f->enable[i];
        if (en != mem->last_en[i]) { jMcpwmEnable(mem->h[i], en); mem->last_en[i] = en; }
      }
    }
    cpu = jMicros() - t0;                                       // compute + PWM write time of this iteration (without I2C)
    f->x[X_T_STEP] = I2F(cpu);
    if (I2F(cpu) > f->x[X_T_STEPMAX]) f->x[X_T_STEPMAX] = I2F(cpu);
    delay(1);
  }
  for (i = 0; i < 2; i++) {
    if (mem->h[i]) { jMcpwmEnable(mem->h[i], 0); jMcpwmDelete(mem->h[i]); mem->h[i] = 0; }
  }
  mem->exited = 1;
  vTaskDelete(0);
}

int foc_start(uint8_t *buf, int len) {
  SETREGS
  FOC *f = &mem->foc;
  uint32_t i, k;
  const uint32_t *uicp = (const uint32_t *) ((uint8_t *)foc_const + EXEC_OFFSET);
  if (len < 20) return -1;
  if (mem->run) return -4;
  foc_init(f, (const uint32_t *)((uint8_t *)FOC_KT + EXEC_OFFSET), (const uint32_t *)((uint8_t *)FOC_PT + EXEC_OFFSET));
  for (k = 0; k < 2; k++) {
    for (i = 0; i < 6; i++) mem->cfg[k].pin[i] = buf[6*k + i];
    mem->cfg[k].unit = k;
    mem->cfg[k].freq_hz = buf[15] ? (uint32_t)buf[15] * 1000 : uicp[4];
    mem->cfg[k].dead_ns = (buf[16] ? buf[16] : 50) * 10;
    mem->h[k] = jMcpwmSetup(&mem->cfg[k]);
    if (!mem->h[k]) {
      if (k) { jMcpwmDelete(mem->h[0]); mem->h[0] = 0; }
      return -2 - (int)k;
    }
    mem->last_en[k] = 0;
  }
  mem->bus_e[0] = buf[12]; mem->bus_e[1] = buf[13]; mem->bus_imu = buf[14];
  mem->mpu_addr = buf[18] ? buf[18] : 0x68;
  mem->as_addr = buf[19] ? buf[19] : 0x36;
  mem->i2c_fail_e[0] = mem->i2c_fail_e[1] = mem->i2c_fail_imu = 0;
  f->jt = jt;
  if (buf[17]) {                                              // 1 = 100 kHz, 4 = 400 kHz, 10 = 1 MHz
    uint32_t hz = buf[17] >= 10 ? uicp[3] : (buf[17] >= 4 ? uicp[2] : uicp[1]);
    jI2cSetClock(buf[12], hz);
    if (buf[13] != buf[12]) jI2cSetClock(buf[13], hz);
    if (buf[14] != buf[12] && buf[14] != buf[13]) jI2cSetClock(buf[14], hz);
  }
  // MPU6050 wake up, low pass, gyro +-500 dps, accel +-2 g
  jI2cWrite8Bus(mem->mpu_addr, 0x6B, 0x01, mem->bus_imu);
  delay(50);
  jI2cWrite8Bus(mem->mpu_addr, 0x1A, 0x03, mem->bus_imu);
  jI2cWrite8Bus(mem->mpu_addr, 0x1B, 0x08, mem->bus_imu);
  jI2cWrite8Bus(mem->mpu_addr, 0x1C, 0x00, mem->bus_imu);
  mem->exited = 0;
  mem->run = 1;
  TASKPARS tp;
  tp.pvTaskCode = GVOID(foc_task);
  tp.constpcName = GSTR(tname);
  tp.usStackDepth = uicp[0];
  tp.constpvParameters = nullptr;
  tp.uxPriority = 10;
  tp.constpvCreatedTask = nullptr;
  tp.xCoreID = 1;
  xTaskCreatePinnedToCore(&tp);
  return 1;
}

int foc_stop(uint8_t *buf, int len) {
  SETREGS
  mem->run = 0;
  for (int i = 0; i < 50 && !mem->exited; i++) delay(2);
  return (int)mem->exited;
}

float foc_set(float a, float b) {
  SETREGS
  int32_t i = foc_f2i(&mem->foc, a);
  if (i >= 0 && i < (int32_t)X_N) mem->foc.x[i] = b;
  return b;
}

float foc_get(float a, float b) {
  SETREGS
  int32_t i = foc_f2i(&mem->foc, a);
  if (i >= 0 && i < (int32_t)X_N) return mem->foc.x[i];
  return b;
}

static const char NAME_START[] PROGMEM = "foc_start";
static const char NAME_STOP[]  PROGMEM = "foc_stop";
static const char NAME_SET[]   PROGMEM = "foc_set";
static const char NAME_GET[]   PROGMEM = "foc_get";

const TC_EXPORT BLIB_EXPORTS[] PROGMEM = {
  { NAME_START, (void *)foc_start, 2, TC_RET_INT,   { TC_ARG_BUF,   TC_ARG_INT,   TC_ARG_END } },
  { NAME_STOP,  (void *)foc_stop,  2, TC_RET_INT,   { TC_ARG_BUF,   TC_ARG_INT,   TC_ARG_END } },
  { NAME_SET,   (void *)foc_set,   2, TC_RET_FLOAT, { TC_ARG_FLOAT, TC_ARG_FLOAT, TC_ARG_END } },
  { NAME_GET,   (void *)foc_get,   2, TC_RET_FLOAT, { TC_ARG_FLOAT, TC_ARG_FLOAT, TC_ARG_END } },
  { NULL, NULL, 0, 0, { 0 } }
};

int32_t mod_func_execute(uint32_t sel) {
  if (sel == pFUNC_INIT) {
    ALLOCMEM
    initialized = 1;
    return 1;
  }
  if (sel == pFUNC_GET_TINYC_EXPORTS) {
    return (int32_t)(uintptr_t)&BLIB_EXPORTS[0];
  }
  return 0;
}

PULL_OPTIONS

#endif  // USE_FOC_BLIB_MOD
