/*
  xblib_05_foctest.cpp - stress-test plugin for the MuShibo FOC plugin (27.11.2026).

  A free-running 1 kHz task INSIDE a plugin (code in flash, MMAP_INST) that drives the MCPWM helper of the firmware (ext_call 13..17).
  Purpose: find out whether a plugin task survives flash writes by other tasks (LittleFS, OTA) on an S3 with OPI PSRAM
  (CONFIG_SPIRAM_XIP_FROM_PSRAM). It counts iterations and the largest gap between two iterations; a crash shows as a reboot.

  Console (host command blibtest, buffer = hex bytes, the 2nd arg of a BLIB export is the buffer LENGTH):
    blibtest ft_start 0004050A32   unit 0, pinH 4, pinL 5, 10 kHz, dead time 500 ns (buf[3] in kHz, buf[4] in 10 ns)
    blibtest ft_get 00000000       first byte = field: 0 iterations, 1 max gap us, 2 gaps > 4 ms, 3 gaps > 65 ms, 4 running
    blibtest ft_stop 00

  Copyright (C) 2026  Gerhard Mutz / claude
  GPL v3 (Tasmota's license)
*/

#include "tasmota_options.h"

#ifdef USE_FOCTEST_BLIB_MOD

#define XBLIB_05  1

#include "module.h"
#include "module_defines.h"

PUSH_OPTIONS

typedef struct {
  MCPWM_CFG cfg;               // MUST be in RAM: the host reads it
  uint32_t handle;
  volatile uint32_t run;
  volatile uint32_t exited;
  volatile uint32_t iters;
  volatile uint32_t max_gap;
  volatile uint32_t stalls;    // gap > 4 ms
  volatile uint32_t big;       // gap > 65 ms
} MODULE_MEMORY;

MODULE_DESCRIPTOR("FOCTEST", MODULE_TYPE_BLIB, 1<<16|5,
                  "", 0, "", 0, "", 0, "", 0)

// constants above 12 bit live in PROGMEM (house rule): [0] = task stack in bytes
static const uint32_t ft_const[] PROGMEM = { 6144, 0 };
static const char tname[] PROGMEM = "FOCTEST";

MODULE_PART void    ft_task(void *p);
MODULE_PART int     ft_start(uint8_t *buf, int len);
MODULE_PART int     ft_stop(uint8_t *buf, int len);
MODULE_PART int     ft_get(uint8_t *buf, int len);
MODULE_PART int32_t mod_func_execute(uint32_t sel);

MODULE_END

void ft_task(void *p) {
  SETREGS
  uint32_t last = jMicros();
  uint32_t t, gap, d;
  while (mem->run) {
    t = jMicros();
    gap = t - last;
    last = t;
    if (mem->iters) {                                  // ignore the first interval
      if (gap > mem->max_gap) mem->max_gap = gap;
      if ((gap >> 12) != 0) mem->stalls = mem->stalls + 1;
      if ((gap >> 16) != 0) mem->big = mem->big + 1;
    }
    mem->iters = mem->iters + 1;
    d = mem->iters * 257;                              // sawtooth, 16 bit
    d = (d << 16) >> 16;
    jMcpwmDuty(mem->handle, d, d, d);
    delay(1);
  }
  jMcpwmEnable(mem->handle, 0);
  jMcpwmDelete(mem->handle);
  mem->handle = 0;
  mem->exited = 1;
  vTaskDelete(0);
}

int ft_start(uint8_t *buf, int len) {
  SETREGS
  if (mem->run || len < 5) return -1;
  const uint32_t *uicp = (const uint32_t *) ((uint8_t *)ft_const + EXEC_OFFSET);
  mem->cfg.pin[0] = buf[1]; mem->cfg.pin[1] = buf[2];
  mem->cfg.pin[2] = -1; mem->cfg.pin[3] = -1; mem->cfg.pin[4] = -1; mem->cfg.pin[5] = -1;
  mem->cfg.unit = buf[0];
  mem->cfg.freq_hz = buf[3] * 1000;
  mem->cfg.dead_ns = buf[4] * 10;
  mem->handle = jMcpwmSetup(&mem->cfg);
  if (!mem->handle) return -2;
  jMcpwmEnable(mem->handle, 1);
  mem->iters = 0; mem->max_gap = 0; mem->stalls = 0; mem->big = 0; mem->exited = 0;
  mem->run = 1;
  TASKPARS tp;
  tp.pvTaskCode = GVOID(ft_task);
  tp.constpcName = GSTR(tname);
  tp.usStackDepth = uicp[0];
  tp.constpvParameters = nullptr;
  tp.uxPriority = 10;
  tp.constpvCreatedTask = nullptr;
  tp.xCoreID = 1;
  xTaskCreatePinnedToCore(&tp);
  return 1;
}

int ft_stop(uint8_t *buf, int len) {
  SETREGS
  mem->run = 0;
  for (int i = 0; i < 50 && !mem->exited; i++) delay(2);
  return (int)mem->exited;
}

int ft_get(uint8_t *buf, int len) {
  SETREGS
  switch (buf[0]) {
    case 0: return (int)mem->iters;
    case 1: return (int)mem->max_gap;
    case 2: return (int)mem->stalls;
    case 3: return (int)mem->big;
    case 4: return (int)mem->run;
    case 5: mem->max_gap = 0; mem->stalls = 0; mem->big = 0; return 0;   // reset the counters
  }
  return -1;
}

static const char NAME_FT_START[] PROGMEM = "ft_start";
static const char NAME_FT_STOP[]  PROGMEM = "ft_stop";
static const char NAME_FT_GET[]   PROGMEM = "ft_get";

const TC_EXPORT BLIB_EXPORTS[] PROGMEM = {
  { NAME_FT_START, (void *)ft_start, 2, TC_RET_INT, { TC_ARG_BUF, TC_ARG_INT, TC_ARG_END } },
  { NAME_FT_STOP,  (void *)ft_stop,  2, TC_RET_INT, { TC_ARG_BUF, TC_ARG_INT, TC_ARG_END } },
  { NAME_FT_GET,   (void *)ft_get,   2, TC_RET_INT, { TC_ARG_BUF, TC_ARG_INT, TC_ARG_END } },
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

#endif  // USE_FOCTEST_BLIB_MOD
