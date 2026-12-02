/*
  xblib_06_foc.cpp - MuShibo two-wheel robot: FOC + IMU + balance as a BLIB plugin (27.11.2026, NOT tested with hardware).

  The control law is in foc_core.h (host-tested). This file is the platform layer: one high priority task (core 1, ~1 kHz) reads the
  AS5600 encoders and the MPU6050 over I2C, runs foc_step() and writes the six PWM channels per motor through the firmware helper
  (jt[219] ext_call 13..18, MCPWM with dead time and software brake).

  TinyC interface (blib registry):
    bcall("foc_start", buf, 20)   buf: [0..5] motor 1 pins UH UL VH VL WH WL, [6..11] motor 2 pins, [12] I2C bus encoder 1, [13] bus encoder 2,
                                        [14] bus IMU, [15] PWM kHz, [16] dead time in 10 ns, [17] I2C clock in 100 kHz, [18] MPU address (0 = 0x68),
                                        [19] AS5600 address (0 = 0x36)
                                        [20] front ToF bus + 1 (0 = none), [21] rear ToF bus + 1 (0 = none)   (VL53L0X, address 0x29, needs len >= 22)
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
  uint8_t bus, addr, stopv, ready;   // ready: 0 = not used, 1 = ranging, 2 = init failed, 3 = not found
  uint16_t dist;
  uint32_t ms;                       // time of the last valid reading
} VLX;

typedef struct {
  VLX vlx[2];                    // front, rear VL53L0X
  uint32_t kcount;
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

MODULE_PART int     vlx_init(VLX *t);
MODULE_PART int     vlx_cal(VLX *t, uint8_t vhv);
MODULE_PART void    vlx_start(VLX *t);
MODULE_PART int     vlx_read(VLX *t);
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

// ---------------------------------------------------------------------------------------------------------------- VL53L0X
// Straight port of the init sequence of the repo driver (VL53L0X_c.h, from Pololu/ST), WITHOUT the timing budget recalculation (the sensor keeps its
// default 33 ms budget) and without floats. NOT tested on hardware (27.11.2026). Every register access is one I2C transaction of the host helpers.
#define VW(r, v)  jI2cWrite8Bus(t->addr, (r), (v), t->bus)
#define VR(r)     jI2cRead8Bus(t->addr, (r), t->bus)
#define VR16(r)   jI2cRead16(t->addr, (r), t->bus)

// reference calibration step: vhv = 0x40 (VHV) or 0x00 (phase). 1 = ok
int vlx_cal(VLX *t, uint8_t vhv) {
  SETREGS
  uint32_t t0;
  VW(0x00, 0x01 | vhv);
  t0 = jmillis();
  while ((VR(0x13) & 0x07) == 0) { if (jmillis() - t0 > 500) return 0; }
  VW(0x0B, 0x01);
  VW(0x00, 0x00);
  return 1;
}

// 1 = ok, 0 = no VL53L0X at 0x29 (model id), -1 = init failed
int vlx_init(VLX *t) {
  SETREGS
  uint8_t map[6], tmp, cnt, ap, first, en, i;
  uint32_t t0;
  if (VR(0xC0) != 0xEE) return 0;
  VW(0x89, VR(0x89) | 0x01);                         // 2V8 I/O
  VW(0x88, 0x00);
  VW(0x80, 0x01); VW(0xFF, 0x01); VW(0x00, 0x00);
  t->stopv = VR(0x91);
  VW(0x00, 0x01); VW(0xFF, 0x00); VW(0x80, 0x00);
  VW(0x60, VR(0x60) | 0x12);                         // disable SIGNAL_RATE_MSRC and SIGNAL_RATE_PRE_RANGE limit checks
  VW(0x44, 0x00); VW(0x45, 0x20);                    // final range signal rate limit 0.25 MCPS = 32 (9.7 fixed point), 16 bit
  VW(0x01, 0xFF);
  // SPAD info
  VW(0x80, 0x01); VW(0xFF, 0x01); VW(0x00, 0x00);
  VW(0xFF, 0x06); VW(0x83, VR(0x83) | 0x04);
  VW(0xFF, 0x07); VW(0x81, 0x01);
  VW(0x80, 0x01);
  VW(0x94, 0x6B); VW(0x83, 0x00);
  t0 = jmillis();
  while (VR(0x83) == 0x00) { if (jmillis() - t0 > 500) return -1; }
  VW(0x83, 0x01);
  tmp = VR(0x92);
  cnt = tmp & 0x7F; ap = (tmp >> 7) & 0x01;
  VW(0x81, 0x00); VW(0xFF, 0x06); VW(0x83, VR(0x83) & ~0x04);
  VW(0xFF, 0x01); VW(0x00, 0x01); VW(0xFF, 0x00); VW(0x80, 0x00);
  for (i = 0; i < 6; i++) map[i] = VR(0xB0 + i);
  VW(0xFF, 0x01); VW(0x4F, 0x00); VW(0x4E, 0x2C); VW(0xFF, 0x00); VW(0xB6, 0xB4);
  first = ap ? 12 : 0;
  en = 0;
  for (i = 0; i < 48; i++) {
    if (i < first || en == cnt) map[i / 8] &= ~(1 << (i % 8));
    else if ((map[i / 8] >> (i % 8)) & 0x01) en++;
  }
  for (i = 0; i < 6; i++) VW(0xB0 + i, map[i]);
  // default tuning settings (vl53l0x_tuning.h)
  VW(0xFF, 0x01); VW(0x00, 0x00);
  VW(0xFF, 0x00); VW(0x09, 0x00); VW(0x10, 0x00); VW(0x11, 0x00);
  VW(0x24, 0x01); VW(0x25, 0xFF); VW(0x75, 0x00);
  VW(0xFF, 0x01); VW(0x4E, 0x2C); VW(0x48, 0x00); VW(0x30, 0x20);
  VW(0xFF, 0x00); VW(0x30, 0x09); VW(0x54, 0x00); VW(0x31, 0x04); VW(0x32, 0x03); VW(0x40, 0x83); VW(0x46, 0x25);
  VW(0x60, 0x00); VW(0x27, 0x00); VW(0x50, 0x06); VW(0x51, 0x00); VW(0x52, 0x96); VW(0x56, 0x08); VW(0x57, 0x30);
  VW(0x61, 0x00); VW(0x62, 0x00); VW(0x64, 0x00); VW(0x65, 0x00); VW(0x66, 0xA0);
  VW(0xFF, 0x01); VW(0x22, 0x32); VW(0x47, 0x14); VW(0x49, 0xFF); VW(0x4A, 0x00);
  VW(0xFF, 0x00); VW(0x7A, 0x0A); VW(0x7B, 0x00); VW(0x78, 0x21);
  VW(0xFF, 0x01); VW(0x23, 0x34); VW(0x42, 0x00); VW(0x44, 0xFF); VW(0x45, 0x26); VW(0x46, 0x05); VW(0x40, 0x40);
  VW(0x0E, 0x06); VW(0x20, 0x1A); VW(0x43, 0x40);
  VW(0xFF, 0x00); VW(0x34, 0x03); VW(0x35, 0x44);
  VW(0xFF, 0x01); VW(0x31, 0x04); VW(0x4B, 0x09); VW(0x4C, 0x05); VW(0x4D, 0x04);
  VW(0xFF, 0x00); VW(0x44, 0x00); VW(0x45, 0x20); VW(0x47, 0x08); VW(0x48, 0x28); VW(0x67, 0x00); VW(0x70, 0x04);
  VW(0x71, 0x01); VW(0x72, 0xFE); VW(0x76, 0x00); VW(0x77, 0x00);
  VW(0xFF, 0x01); VW(0x0D, 0x01);
  VW(0xFF, 0x00); VW(0x80, 0x01); VW(0x01, 0xF8);
  VW(0xFF, 0x01); VW(0x8E, 0x01); VW(0x00, 0x01);
  VW(0xFF, 0x00); VW(0x80, 0x00);
  VW(0x0A, 0x04);                                    // interrupt: new sample ready
  VW(0x84, VR(0x84) & ~0x10);                        // active low
  VW(0x0B, 0x01);
  VW(0x01, 0xE8);
  VW(0x01, 0x01); if (!vlx_cal(t, 0x40)) return -1;
  VW(0x01, 0x02); if (!vlx_cal(t, 0x00)) return -1;
  VW(0x01, 0xE8);
  return 1;
}

// continuous back-to-back ranging
void vlx_start(VLX *t) {
  SETREGS
  VW(0x80, 0x01); VW(0xFF, 0x01); VW(0x00, 0x00);
  VW(0x91, t->stopv);
  VW(0x00, 0x01); VW(0xFF, 0x00); VW(0x80, 0x00);
  VW(0x00, 0x02);
}

// -1 = no new sample, else the range in mm (8190/8191 = out of range)
int vlx_read(VLX *t) {
  SETREGS
  int r;
  if ((VR(0x13) & 0x07) == 0) return -1;
  r = VR16(0x1E);
  VW(0x0B, 0x01);
  return r;
}

void foc_task(void *p) {
  SETREGS
  FOC *f = &mem->foc;
  FOC_IN in;
  uint32_t last = jMicros(), now, dtu, i, t0, cpu;
  uint8_t en;
  float dt, dtmax = f->K[K_ZERO];
  uint8_t buf[16];
  uint32_t raw, k, tmsv, tinit = 0;
  int rr;
  for (i = 0; i < 2; i++) {                                    // ToF sensors: init once, before the control loop (outputs are braked)
    if (mem->vlx[i].bus != 255) {
      rr = vlx_init(&mem->vlx[i]);
      if (rr == 1) { vlx_start(&mem->vlx[i]); mem->vlx[i].ready = 1; tinit |= (1 << i); }
      else mem->vlx[i].ready = rr == 0 ? 3 : 2;
      if (rr != 1) tinit |= (4 << i);
    }
  }
  f->x[X_T_TOFINIT] = I2F(tinit);                              // bit0/1 ok, bit2/3 failed (front/rear)
  last = jMicros();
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
    if (f->x[X_SIM] != f->K[K_ZERO]) {
      in.tof_ok = 3;
      in.tof[0] = (uint16_t)foc_f2i(f, f->x[X_STOF]); in.tof[1] = (uint16_t)foc_f2i(f, f->x[X_STOB]);
    } else {
      k = mem->kcount; mem->kcount = k + 1;
      tmsv = jmillis();
      for (i = 0; i < 2; i++) {
        if (mem->vlx[i].ready == 1) {
          if ((k & 15) == (uint32_t)(i * 8)) {                 // front at k%16 = 0, rear at 8: a ToF read never shares an iteration with the other
            rr = vlx_read(&mem->vlx[i]);
            if (rr >= 0) { mem->vlx[i].dist = rr > 2000 ? 2000 : rr; mem->vlx[i].ms = tmsv; }
          }
          if (tmsv - mem->vlx[i].ms < 300) { in.tof[i] = mem->vlx[i].dist; in.tof_ok |= (1 << i); }
        }
      }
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
  for (k = 0; k < 2; k++) {                                   // ToF: buf[20 + k] = bus + 1, 0 = none
    mem->vlx[k].bus = (len >= 22 && buf[20 + k]) ? buf[20 + k] - 1 : 255;
    mem->vlx[k].addr = 0x29; mem->vlx[k].ready = 0; mem->vlx[k].dist = 0; mem->vlx[k].ms = 0;
  }
  mem->kcount = 0;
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
    { SETREGS if (mem) mem->exited = 1; }                 // no task yet: deiniz must not wait for one
    initialized = 1;
    return 1;
  }
  if (sel == pFUNC_DEINIT) {                              // deiniz: stop the control task (it deletes the MCPWM units and brakes the outputs), then free the state
    SETREGS
    if (mem) {
      mem->run = 0;
      for (int i = 0; i < 100 && !mem->exited; i++) delay(2);
      if (!mem->exited) return -1;                        // the task did not end: keep the state, it is still in use
    }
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

#endif  // USE_FOC_BLIB_MOD
