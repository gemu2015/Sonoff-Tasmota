// Copyright 2015-2024 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// Local copy for Tasmota (ESP32-S31 only): the Arduino 'USB' library is on Tasmota's lib_ignore list, so the host-side
// mass storage + FAT part is carried here. Compiled to nothing on every other chip. Sector default changed 1 -> 64 (see below).
#include "sdkconfig.h"
#if defined(CONFIG_IDF_TARGET_ESP32S31)

#include "USBHostMSC.h"

#if SOC_USB_OTG_SUPPORTED && CONFIG_TINYUSB_ENABLED && CFG_TUH_ENABLED && CFG_TUH_MSC

#include "tusb.h"
#include "class/msc/msc_host.h"
#include "Arduino.h"
#include "USBHost.h"
#include "tusb_config.h"
#include "esp_heap_caps.h"
#include "soc/soc_caps.h"
#include "hal/cache_hal.h"
#if SOC_CACHE_WRITEBACK_SUPPORTED && __has_include("esp_cache.h")
#include "esp_cache.h"
#define USBHOST_MSC_USE_ESP_CACHE_MSYNC 1
#else
#define USBHOST_MSC_USE_ESP_CACHE_MSYNC 0
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include <inttypes.h>
#include <stdint.h>
#include <string.h>

#ifndef USBHOST_MSC_MAX_SECTORS
#define USBHOST_MSC_MAX_SECTORS 64  // Arduino default is 1 (512 bytes per SCSI command, 166 KB/s); 64 gives ~2.6 MB/s
#endif

#if CFG_TUH_DWC2_DMA_ENABLE
static size_t msc_dma_cache_line_size(void) {
  static size_t line = 0;
  if (line == 0) {
#if CFG_TUH_MEM_DCACHE_LINE_SIZE > 0
    line = (size_t)CFG_TUH_MEM_DCACHE_LINE_SIZE;
#elif defined(CONFIG_CACHE_L1_CACHE_LINE_SIZE) && (CONFIG_CACHE_L1_CACHE_LINE_SIZE > 0)
    line = (size_t)CONFIG_CACHE_L1_CACHE_LINE_SIZE;
#else
    line = 64;
#endif
  }
  return line;
}

static size_t msc_dma_sync_size(size_t nbytes) {
  const size_t line = msc_dma_cache_line_size();
  return (nbytes + line - 1) & ~(line - 1);
}

static void msc_dma_cpu_to_mem(void *p, size_t len) {
  if (p == nullptr || len == 0) {
    return;
  }
  const size_t sync_len = msc_dma_sync_size(len);
#if USBHOST_MSC_USE_ESP_CACHE_MSYNC
  (void)esp_cache_msync(p, sync_len, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);
#elif defined(SOC_CACHE_WRITEBACK_SUPPORTED) && SOC_CACHE_WRITEBACK_SUPPORTED
  (void)cache_hal_writeback_addr((uint32_t)(uintptr_t)p, (uint32_t)sync_len);
#endif
}

static void msc_dma_mem_to_cpu(void *p, size_t len) {
  if (p == nullptr || len == 0) {
    return;
  }
  const size_t sync_len = msc_dma_sync_size(len);
#if USBHOST_MSC_USE_ESP_CACHE_MSYNC
  if (esp_cache_msync(p, sync_len, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_INVALIDATE | ESP_CACHE_MSYNC_FLAG_TYPE_DATA) != ESP_OK) {
    (void)cache_hal_invalidate_addr((uint32_t)(uintptr_t)p, (uint32_t)sync_len);
  }
#elif defined(SOC_CACHE_WRITEBACK_SUPPORTED) && SOC_CACHE_WRITEBACK_SUPPORTED
  (void)cache_hal_invalidate_addr((uint32_t)(uintptr_t)p, (uint32_t)sync_len);
#endif
}
#endif /* CFG_TUH_DWC2_DMA_ENABLE */

static SemaphoreHandle_t s_msc_io_mutex;
static SemaphoreHandle_t s_scsi_done_sem = nullptr;
static volatile bool s_scsi_ok;
static volatile uintptr_t s_scsi_tag = 0; /* completion we are waiting for, 0 = none */
static uintptr_t s_scsi_tag_seq = 0;      /* submit side only, the worker never writes this */
static volatile bool s_ctrl_done;
static volatile bool s_ctrl_ok;

static bool ensure_scsi_sem(void) {
  if (s_scsi_done_sem == nullptr) {
    s_scsi_done_sem = xSemaphoreCreateBinary();
    if (s_scsi_done_sem == nullptr) {
      log_e("[USBHostMSC] SCSI semaphore alloc failed");
      return false;
    }
  }
  return true;
}

/** @return tag to pass as the completion's user_arg, 0 if the transfer must not be submitted. */
static uintptr_t scsi_xfer_begin(void) {
  if (!ensure_scsi_sem()) {
    return 0;
  }
  while (xSemaphoreTake(s_scsi_done_sem, 0) == pdTRUE) {}
  s_scsi_ok = false;
  if (++s_scsi_tag_seq == 0) {
    s_scsi_tag_seq = 1; /* 0 means "not waiting" */
  }
  s_scsi_tag = s_scsi_tag_seq;
  return s_scsi_tag;
}

static void pump_tuh(void) {
  if (!USBHost.tuhBackgroundActive()) {
    /* Non-blocking: tuh_task() would wait on the event queue past our timeout. */
    tuh_task_ext(0, false);
  }
  yield();
}

static bool wait_msc_ep_ready(uint8_t dev_addr, uint32_t timeout_ms) {
  const uint32_t start = millis();
  while (dev_addr != 0 && !tuh_msc_ready(dev_addr)) {
    pump_tuh();
    if ((millis() - start) > timeout_ms) {
      return false;
    }
  }
  return true;
}

static void ctrl_complete_cb(tuh_xfer_t *xfer) {
  s_ctrl_ok = (xfer->result == XFER_RESULT_SUCCESS);
  s_ctrl_done = true;
}

static bool msc_control_xfer(uint8_t daddr, const tusb_control_request_t *req) {
  s_ctrl_done = false;
  s_ctrl_ok = false;
  tuh_xfer_t xfer = {};
  xfer.daddr = daddr;
  xfer.setup = req;
  xfer.complete_cb = ctrl_complete_cb;
  if (!tuh_control_xfer(&xfer)) {
    return false;
  }
  const uint32_t start = millis();
  while (!s_ctrl_done) {
    pump_tuh();
    if ((millis() - start) > 2000u) {
      return false;
    }
  }
  return s_ctrl_ok;
}

static void *msc_dma_alloc(size_t nbytes) {
#if CFG_TUH_DWC2_DMA_ENABLE
  const size_t align = msc_dma_cache_line_size();
  const size_t alloc_sz = msc_dma_sync_size(nbytes);
  void *p = heap_caps_aligned_alloc(align, alloc_sz, MALLOC_CAP_DMA | MALLOC_CAP_CACHE_ALIGNED | MALLOC_CAP_INTERNAL);
  if (p == nullptr) {
    p = heap_caps_aligned_alloc(align, alloc_sz, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  }
  if (p == nullptr) {
    log_e("[USBHostMSC] aligned DMA alloc failed (%u bytes)", (unsigned)alloc_sz);
  }
  return p;
#else
  void *p = heap_caps_malloc(nbytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  return (p != nullptr) ? p : heap_caps_malloc(nbytes, MALLOC_CAP_DMA);
#endif
}

static void msc_dma_free_safe(uint8_t dev_addr, void *p) {
  if (p == nullptr) {
    return;
  }
  if (dev_addr != 0 && !tuh_msc_ready(dev_addr) && !wait_msc_ep_ready(dev_addr, 2000)) {
    log_e("[USBHostMSC] leaking DMA buf %p — BOT still busy after timeout", p);
    return;
  }
  heap_caps_free(p);
}

static bool ensure_msc_mutex(void) {
  if (s_msc_io_mutex == nullptr) {
    s_msc_io_mutex = xSemaphoreCreateRecursiveMutex();
    if (s_msc_io_mutex == nullptr) {
      log_e("[USBHostMSC] MSC IO mutex alloc failed");
      return false;
    }
  }
  return true;
}

static bool msc_complete_cb(uint8_t dev_addr, const tuh_msc_complete_data_t *cb_data) {
  (void)dev_addr;
  /* A transfer we gave up on can still complete. Signaling here would let it satisfy the
   * retry's wait and hand back the wrong data. */
  if (cb_data->user_arg == 0 || cb_data->user_arg != s_scsi_tag) {
    log_w("[USBHostMSC] dropping stale completion (tag=%u expected=%u)", (unsigned)cb_data->user_arg, (unsigned)s_scsi_tag);
    return true;
  }
  const bool ok = (cb_data->csw->signature == MSC_CSW_SIGNATURE) && (cb_data->csw->status == MSC_CSW_STATUS_PASSED);
  if (!ok) {
    log_e("[USBHostMSC] CSW error: signature=%s status=%u", (cb_data->csw->signature == MSC_CSW_SIGNATURE) ? "OK" : "BAD", (unsigned)cb_data->csw->status);
  }
  if (!ensure_scsi_sem()) {
    return true;
  }
  s_scsi_ok = ok;
  (void)xSemaphoreGive(s_scsi_done_sem);
  return true;
}

static bool wait_scsi(uint32_t timeout_ms, const char *op_tag) {
  if (!ensure_scsi_sem()) {
    return false;
  }
  const uint32_t start = millis();
  while ((millis() - start) <= timeout_ms) {
    const TickType_t wait = USBHost.tuhBackgroundActive() ? pdMS_TO_TICKS(100) : 0;
    if (xSemaphoreTake(s_scsi_done_sem, wait) == pdTRUE) {
      return s_scsi_ok;
    }
    pump_tuh();
  }
  /* Stop a completion arriving after the timeout from satisfying the retry's wait. */
  s_scsi_tag = 0;
  log_e(
    "[USBHostMSC] %s: TIMEOUT after %" PRIu32 " ms (mounted=%d ready=%d)", op_tag, timeout_ms, (int)USBHostMSC.mounted(),
    (int)tuh_msc_ready(USBHostMSC.devAddr())
  );
  return false;
}

USBHostMSCClass::USBHostMSCClass(int8_t extra) : _mounted(false), _dev_addr(0), _lun(0), _itf_num(0), _ep_in(0), _ep_out(0), _block_count(0), _block_size(0), _extra(extra) {}

bool USBHostMSCClass::cacheEndpoints(uint8_t dev_addr) {
  _itf_num = 0;
  _ep_in = 0;
  _ep_out = 0;

  /* The sync getter reports no transfer length, so a short descriptor would leave the tail as
   * stack garbage and the walk below would parse it as descriptors. */
  uint8_t cfg[256];
  memset(cfg, 0, sizeof(cfg));
  if (tuh_descriptor_get_configuration_sync(dev_addr, 0, cfg, sizeof(cfg)) != XFER_RESULT_SUCCESS) {
    log_e("[USBHostMSC] get configuration descriptor failed");
    return false;
  }

  const tusb_desc_configuration_t *cfg_desc = (const tusb_desc_configuration_t *)cfg;
  uint16_t total = tu_le16toh(cfg_desc->wTotalLength);
  if (total > sizeof(cfg)) {
    total = sizeof(cfg);
  }

  for (uint16_t index = sizeof(tusb_desc_configuration_t); index + 2 <= total;) {
    const uint8_t *p = cfg + index;
    const uint8_t len = p[0];
    const uint8_t type = p[1];
    if (len < 2 || (index + len) > total) {
      break;
    }

    if (type == TUSB_DESC_INTERFACE && len >= sizeof(tusb_desc_interface_t)) {
      const tusb_desc_interface_t *itf = (const tusb_desc_interface_t *)p;
      if (itf->bInterfaceClass == TUSB_CLASS_MSC && itf->bInterfaceSubClass == MSC_SUBCLASS_SCSI && itf->bInterfaceProtocol == MSC_PROTOCOL_BOT) {
        _itf_num = itf->bInterfaceNumber;
        uint16_t ep_index = index + len;
        for (uint8_t n = 0; n < itf->bNumEndpoints && (ep_index + 2) <= total; n++) {
          const uint8_t *ep = cfg + ep_index;
          if (ep[0] < 2 || (ep_index + ep[0]) > total) {
            break;
          }
          if (ep[1] == TUSB_DESC_ENDPOINT && ep[0] >= sizeof(tusb_desc_endpoint_t)) {
            const tusb_desc_endpoint_t *epd = (const tusb_desc_endpoint_t *)ep;
            if (epd->bmAttributes.xfer == TUSB_XFER_BULK) {
              if (tu_edpt_dir(epd->bEndpointAddress) == TUSB_DIR_IN) {
                _ep_in = epd->bEndpointAddress;
              } else {
                _ep_out = epd->bEndpointAddress;
              }
            }
          }
          ep_index = (uint16_t)(ep_index + ep[0]);
        }
        break;
      }
    }
    index = (uint16_t)(index + len);
  }

  if (_ep_in == 0 || _ep_out == 0) {
    log_e("[USBHostMSC] MSC bulk endpoints not found in config");
    return false;
  }
  log_d("[USBHostMSC] itf=%u ep_in=0x%02x ep_out=0x%02x", (unsigned)_itf_num, (unsigned)_ep_in, (unsigned)_ep_out);
  return true;
}

static bool msc_clear_halt(uint8_t daddr, uint8_t ep) {
  tusb_control_request_t clr = {};
  clr.bmRequestType_bit.recipient = TUSB_REQ_RCPT_ENDPOINT;
  clr.bmRequestType_bit.type = TUSB_REQ_TYPE_STANDARD;
  clr.bmRequestType_bit.direction = TUSB_DIR_OUT;
  clr.bRequest = TUSB_REQ_CLEAR_FEATURE;
  clr.wValue = TUSB_REQ_FEATURE_EDPT_HALT;
  clr.wIndex = ep;
  return msc_control_xfer(daddr, &clr);
}

bool USBHostMSCClass::recoverBot(const char *reason) {
  if (_dev_addr == 0) {
    return false;
  }
  if ((_ep_in == 0 || _ep_out == 0) && !cacheEndpoints(_dev_addr)) {
    log_e("[USBHostMSC] BOT recover skipped (%s) — endpoints unknown", reason ? reason : "?");
    return false;
  }

  log_e("[USBHostMSC] BOT recover (%s): abort + MSC reset + clear halt", reason ? reason : "?");

  (void)tuh_edpt_abort_xfer(_dev_addr, _ep_in);
  (void)tuh_edpt_abort_xfer(_dev_addr, _ep_out);
  if (ensure_scsi_sem()) {
    s_scsi_ok = false;
    (void)xSemaphoreGive(s_scsi_done_sem);
  }

  tusb_control_request_t reset_req = {};
  reset_req.bmRequestType_bit.recipient = TUSB_REQ_RCPT_INTERFACE;
  reset_req.bmRequestType_bit.type = TUSB_REQ_TYPE_CLASS;
  reset_req.bmRequestType_bit.direction = TUSB_DIR_OUT;
  reset_req.bRequest = MSC_REQ_RESET;
  reset_req.wIndex = _itf_num;
  if (!msc_control_xfer(_dev_addr, &reset_req)) {
    log_e("[USBHostMSC] MSC Bulk-Only Reset failed");
  }
  if (!msc_clear_halt(_dev_addr, _ep_in)) {
    log_e("[USBHostMSC] CLEAR_FEATURE ep 0x%02x failed", (unsigned)_ep_in);
  }
  if (!msc_clear_halt(_dev_addr, _ep_out)) {
    log_e("[USBHostMSC] CLEAR_FEATURE ep 0x%02x failed", (unsigned)_ep_out);
  }

  delay(10);
  const bool ready = wait_msc_ep_ready(_dev_addr, 3000);
  log_e("[USBHostMSC] BOT recover done ready=%d", (int)ready);
  return ready;
}

void USBHostMSCClass::onMscMount(uint8_t dev_addr) {
  _dev_addr = dev_addr;
  _lun = 0;
  _itf_num = 0;
  _ep_in = 0;
  _ep_out = 0;
  _block_count = tuh_msc_get_block_count(dev_addr, _lun);
  _block_size = tuh_msc_get_block_size(dev_addr, _lun);
  _mounted = true;
}

void USBHostMSCClass::onMscUnmount(uint8_t dev_addr) {
  if (dev_addr != _dev_addr) {
    return;
  }
  _mounted = false;
  _dev_addr = 0;
  _lun = 0;
  _itf_num = 0;
  _ep_in = 0;
  _ep_out = 0;
  _block_count = 0;
  _block_size = 0;
}

static bool msc_submit_rw(bool is_write, uint8_t dev, uint8_t lun, void *buf, uint32_t lba, uint16_t blocks) {
  for (int attempt = 0; attempt < 20; attempt++) {
    if (!wait_msc_ep_ready(dev, 3000)) {
      return false;
    }
    const uintptr_t tag = scsi_xfer_begin();
    if (tag == 0) {
      return false;
    }
    const bool submitted =
      is_write ? tuh_msc_write10(dev, lun, buf, lba, blocks, msc_complete_cb, tag) : tuh_msc_read10(dev, lun, buf, lba, blocks, msc_complete_cb, tag);
    if (submitted) {
      return true;
    }
    delay(2);
  }
  return false;
}

bool USBHostMSCClass::xferBlocks(bool is_write, uint32_t lba, void *buffer, uint32_t blocks) {
  if (_extra >= 0) { return xferBlocksX(is_write, lba, buffer, blocks); }
  if (!_mounted || buffer == nullptr || blocks == 0 || _block_size == 0) {
    return false;
  }

  if (!ensure_msc_mutex()) {
    return false;
  }
  if (xSemaphoreTakeRecursive(s_msc_io_mutex, pdMS_TO_TICKS(60000)) != pdTRUE) {
    log_e("[USBHostMSC] %s: mutex timeout", is_write ? "writeBlocks" : "readBlocks");
    return false;
  }

  /* onMscUnmount() zeroes these from the worker at any point below. Latch them, otherwise a
   * mid-transfer unplug turns _dev_addr into 0 and msc_dma_free_safe() skips its BOT-busy
   * check and frees a buffer the controller may still be writing into. */
  const uint8_t dev = _dev_addr;
  const uint8_t lun = _lun;
  const uint32_t bsize = _block_size;
  if (dev == 0 || bsize == 0) {
    xSemaphoreGiveRecursive(s_msc_io_mutex);
    return false;
  }

  uint8_t *user = (uint8_t *)buffer;
  uint32_t remaining = blocks;
  uint32_t cur_lba = lba;
  const char *op = is_write ? "write10" : "read10";
  const uint32_t scsi_timeout = is_write ? 8000u : 10000u;
  bool ok = true;

  while (remaining > 0 && ok) {
    if (!_mounted) {
      /* Device left mid-transfer: stop rather than retry against a dead endpoint. */
      ok = false;
      break;
    }
    uint32_t chunk = remaining;
    if (chunk > (uint32_t)USBHOST_MSC_MAX_SECTORS) {
      chunk = (uint32_t)USBHOST_MSC_MAX_SECTORS;
    }
    const size_t nbytes = (size_t)chunk * (size_t)bsize;
    uint8_t *dma_buf = (uint8_t *)msc_dma_alloc(nbytes);
    if (dma_buf == nullptr) {
      ok = false;
      break;
    }

    if (is_write) {
      memcpy(dma_buf, user, nbytes);
#if CFG_TUH_DWC2_DMA_ENABLE
      msc_dma_cpu_to_mem(dma_buf, nbytes);
#endif
    }

    bool done = false;
    for (int try_n = 0; try_n < 2 && !done; try_n++) {
      if (!msc_submit_rw(is_write, dev, lun, dma_buf, cur_lba, (uint16_t)chunk)) {
        if (try_n == 0 && recoverBot("submit")) {
          continue;
        }
        log_e("[USBHostMSC] %s submit failed lba=%" PRIu32, op, cur_lba);
        break;
      }
      if (wait_scsi(scsi_timeout, op)) {
        done = true;
        break;
      }
      if (try_n == 0) {
        (void)recoverBot("timeout");
      }
    }

    if (!done) {
      msc_dma_free_safe(dev, dma_buf);
      ok = false;
      break;
    }

    if (!is_write) {
#if CFG_TUH_DWC2_DMA_ENABLE
      msc_dma_mem_to_cpu(dma_buf, nbytes);
#endif
      memcpy(user, dma_buf, nbytes);
    }
    msc_dma_free_safe(dev, dma_buf);

    if (is_write) {
      /* Pace sector writes — some controllers wedge if hammered with no gap. */
      delay(1);
    }

    user += nbytes;
    cur_lba += chunk;
    remaining -= chunk;
  }

  xSemaphoreGiveRecursive(s_msc_io_mutex);
  return ok;
}

bool USBHostMSCClass::readBlocks(uint32_t lba, void *buffer, uint32_t blocks) {
  return xferBlocks(false, lba, buffer, blocks);
}

bool USBHostMSCClass::writeBlocks(uint32_t lba, const void *buffer, uint32_t blocks) {
  return xferBlocks(true, lba, (void *)buffer, blocks);
}

bool USBHostMSCClass::sync(void) {
  return mounted();
}

extern "C" {

void tuh_msc_mount_cb(uint8_t dev_addr) {
  USBHostMSC.onMscMount(dev_addr);
}

void tuh_msc_umount_cb(uint8_t dev_addr) {
  USBHostMSC.onMscUnmount(dev_addr);
}

} /* extern "C" */



/* ---- Additional mass storage devices (13.12.2026) ----------------------------------------------------------------------
 * The prebuilt TinyUSB of the S31 core has CFG_TUH_MSC = 1: its own MSC driver serves ONE device (LUN 0 only). A hub with a stick
 * and a card reader needs more, so this file adds an application class driver that takes the 2nd and 3rd MSC device (bulk-only
 * transport, SCSI transparent command set, LUN 0). The first device stays with the built-in driver and USBHostMSC (unchanged
 * path). The driver declines an MSC interface while the built-in one is free, so it works whichever of the two TinyUSB asks first. */
#include "host/usbh_pvt.h"

#define XMSC_MAX 2

extern "C" volatile uint32_t usbx_diag[8];   // [0] stage at the last failure, [1] xfer result, [2] CSW status, [3] failures, [4] submit failures, [5] last cdb op
volatile uint32_t usbx_diag[8];

struct XMscDev {
  volatile uint8_t addr;        /* 0 = free */
  volatile bool cfgdone;
  uint8_t itf, ep_in, ep_out;
  uint8_t *cbw, *csw;           /* DMA buffers, kept for reuse */
  SemaphoreHandle_t sem;
  volatile uint8_t stage;       /* 1 CBW, 2 data, 3 CSW, 4 done */
  volatile bool ok;
  uint8_t *data;
  uint32_t dlen;
  bool din;
  uint32_t tag;
};
static XMscDev s_x[XMSC_MAX];

#define XMSC_SIG_CBW 0x43425355u
#define XMSC_SIG_CSW 0x53425355u

static void xmsc_done(XMscDev *x, bool ok) {
  x->ok = ok;
  x->stage = 4;
  if (x->sem) { (void)xSemaphoreGive(x->sem); }
}

static bool xmsc_submit(XMscDev *x, uint8_t ep, uint8_t *buf, uint32_t len) {
  if (usbh_edpt_xfer(x->addr, ep, buf, (uint16_t)len)) { return true; }
  if (usbh_edpt_claim(x->addr, ep) && usbh_edpt_xfer(x->addr, ep, buf, (uint16_t)len)) { return true; }
  return false;
}

extern "C" {

static bool xmsc_init(void) { return true; }
static bool xmsc_deinit(void) { return true; }

static uint16_t xmsc_open(uint8_t rhport, uint8_t dev_addr, const tusb_desc_interface_t *itf, uint16_t max_len) {
  (void)rhport;
  if (itf->bInterfaceClass != 8 || itf->bInterfaceSubClass != 6 || itf->bInterfaceProtocol != 0x50) { return 0; }
  /* The built-in driver is still free: leave this device to it (the first device keeps the old, proven path). */
  if (!USBHostMSC.mounted()) { return 0; }
  XMscDev *x = nullptr;
  for (int i = 0; i < XMSC_MAX; i++) { if (s_x[i].addr == 0) { x = &s_x[i]; break; } }
  if (x == nullptr) { return 0; }

  const uint8_t *p = (const uint8_t *)itf + itf->bLength;
  const uint8_t *end = (const uint8_t *)itf + max_len;
  uint8_t ein = 0, eout = 0;
  while (p + 2 <= end && (ein == 0 || eout == 0)) {
    if (p[1] == TUSB_DESC_INTERFACE) { break; }
    if (p[1] == TUSB_DESC_ENDPOINT) {
      const tusb_desc_endpoint_t *ep = (const tusb_desc_endpoint_t *)p;
      if (ep->bmAttributes.xfer == TUSB_XFER_BULK) {
        if (!tuh_edpt_open(dev_addr, ep)) { return 0; }
        if (tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN) { ein = ep->bEndpointAddress; } else { eout = ep->bEndpointAddress; }
      }
    }
    p += p[0];
    if (p[0] == 0) { break; }
  }
  if (ein == 0 || eout == 0) { return 0; }
  if (x->cbw == nullptr) { x->cbw = (uint8_t *)msc_dma_alloc(64); }
  if (x->csw == nullptr) { x->csw = (uint8_t *)msc_dma_alloc(64); }
  if (x->sem == nullptr) { x->sem = xSemaphoreCreateBinary(); }
  if (x->cbw == nullptr || x->csw == nullptr || x->sem == nullptr) { return 0; }
  x->itf = itf->bInterfaceNumber;
  x->ep_in = ein;
  x->ep_out = eout;
  x->cfgdone = false;
  x->stage = 0;
  x->addr = dev_addr;
  return (uint16_t)(p - (const uint8_t *)itf);
}

static bool xmsc_set_config(uint8_t dev_addr, uint8_t itf_num) {
  for (int i = 0; i < XMSC_MAX; i++) { if (s_x[i].addr == dev_addr) { s_x[i].cfgdone = true; } }
  usbh_driver_set_config_complete(dev_addr, itf_num);
  return true;
}

static bool xmsc_xfer_cb(uint8_t dev_addr, uint8_t ep_addr, xfer_result_t result, uint32_t xferred) {
  (void)ep_addr; (void)xferred;
  XMscDev *x = nullptr;
  for (int i = 0; i < XMSC_MAX; i++) { if (s_x[i].addr == dev_addr) { x = &s_x[i]; break; } }
  if (x == nullptr) { return true; }
  if (result != XFER_RESULT_SUCCESS) { usbx_diag[0] = x->stage; usbx_diag[1] = (uint32_t)result; usbx_diag[3]++; xmsc_done(x, false); return true; }
  switch (x->stage) {
    case 1:
      if (x->dlen > 0) {
        x->stage = 2;
        if (!xmsc_submit(x, x->din ? x->ep_in : x->ep_out, x->data, x->dlen)) { usbx_diag[4] += 100; xmsc_done(x, false); }
        break;
      }
      /* fall through: no data stage */
    case 2:
      x->stage = 3;
      if (!xmsc_submit(x, x->ep_in, x->csw, 13)) { xmsc_done(x, false); }
      break;
    case 3: {
#if CFG_TUH_DWC2_DMA_ENABLE
      msc_dma_mem_to_cpu(x->csw, 13);
#endif
      uint32_t sig = x->csw[0] | (x->csw[1] << 8) | (x->csw[2] << 16) | ((uint32_t)x->csw[3] << 24);
      uint32_t tag = x->csw[4] | (x->csw[5] << 8) | (x->csw[6] << 16) | ((uint32_t)x->csw[7] << 24);
      if (!(sig == XMSC_SIG_CSW && tag == x->tag && x->csw[12] == 0)) { usbx_diag[0] = 3; usbx_diag[1] = 99; usbx_diag[2] = x->csw[12] | (sig == XMSC_SIG_CSW ? 0x100 : 0) | (tag == x->tag ? 0x200 : 0); usbx_diag[3]++; }
      xmsc_done(x, sig == XMSC_SIG_CSW && tag == x->tag && x->csw[12] == 0);
      break;
    }
    default: break;
  }
  return true;
}

static void xmsc_close(uint8_t dev_addr) {
  for (int i = 0; i < XMSC_MAX; i++) {
    if (s_x[i].addr == dev_addr) {
      USBHostMSCX[i].onMscUnmount(dev_addr);
      s_x[i].addr = 0;
      s_x[i].cfgdone = false;
      xmsc_done(&s_x[i], false);   /* wake a caller waiting on this device */
    }
  }
}

static const usbh_class_driver_t xmsc_drv = { "MSCX", xmsc_init, xmsc_deinit, xmsc_open, xmsc_set_config, xmsc_xfer_cb, xmsc_close };
usbh_class_driver_t const *usbh_app_driver_get_cb(uint8_t *n) { *n = 1; return &xmsc_drv; }

}  /* extern "C" */

/* One SCSI command, blocking, from any task but the TinyUSB one (pumps tuh_task like the built-in path). */
static bool xmsc_scsi(int i, const uint8_t *cdb, uint8_t cdb_len, bool din, void *dmabuf, uint32_t len, uint32_t timeout_ms) {
  XMscDev *x = &s_x[i];
  const uint8_t dev = x->addr;
  if (dev == 0 || !x->cfgdone) { return false; }
  uint8_t *c = x->cbw;
  memset(c, 0, 32);
  x->tag++;
  c[0] = 'U'; c[1] = 'S'; c[2] = 'B'; c[3] = 'C';
  c[4] = x->tag; c[5] = x->tag >> 8; c[6] = x->tag >> 16; c[7] = x->tag >> 24;
  c[8] = len; c[9] = len >> 8; c[10] = len >> 16; c[11] = len >> 24;
  c[12] = din ? 0x80 : 0;
  c[13] = 0;
  c[14] = cdb_len;
  memcpy(c + 15, cdb, cdb_len);
#if CFG_TUH_DWC2_DMA_ENABLE
  msc_dma_cpu_to_mem(c, 31);
#endif
  x->data = (uint8_t *)dmabuf;
  x->dlen = len;
  x->din = din;
  x->ok = false;
  while (xSemaphoreTake(x->sem, 0) == pdTRUE) {}
  x->stage = 1;
  usbx_diag[5] = cdb[0];
  if (!xmsc_submit(x, x->ep_out, c, 31)) { usbx_diag[4]++; return false; }
  const uint32_t start = millis();
  while ((millis() - start) <= timeout_ms) {
    const TickType_t wait = USBHost.tuhBackgroundActive() ? pdMS_TO_TICKS(100) : 0;
    if (xSemaphoreTake(x->sem, wait) == pdTRUE) { return x->ok && x->addr == dev; }
    pump_tuh();
  }
  x->stage = 4;
  return false;
}

/* Bulk-only reset recovery after a failed command. */
static void xmsc_recover(int i) {
  XMscDev *x = &s_x[i];
  const uint8_t dev = x->addr;
  if (dev == 0) { return; }
  (void)tuh_edpt_abort_xfer(dev, x->ep_in);
  (void)tuh_edpt_abort_xfer(dev, x->ep_out);
  tusb_control_request_t reset_req = {};
  reset_req.bmRequestType_bit.recipient = TUSB_REQ_RCPT_INTERFACE;
  reset_req.bmRequestType_bit.type = TUSB_REQ_TYPE_CLASS;
  reset_req.bmRequestType_bit.direction = TUSB_DIR_OUT;
  reset_req.bRequest = 0xFF;
  reset_req.wIndex = x->itf;
  (void)msc_control_xfer(dev, &reset_req);
  const uint8_t eps[2] = { x->ep_in, x->ep_out };
  for (int k = 0; k < 2; k++) {
    tusb_control_request_t clr = {};
    clr.bmRequestType_bit.recipient = TUSB_REQ_RCPT_ENDPOINT;
    clr.bmRequestType_bit.type = TUSB_REQ_TYPE_STANDARD;
    clr.bmRequestType_bit.direction = TUSB_DIR_OUT;
    clr.bRequest = TUSB_REQ_CLEAR_FEATURE;
    clr.wValue = TUSB_REQ_FEATURE_EDPT_HALT;
    clr.wIndex = eps[k];
    (void)msc_control_xfer(dev, &clr);
    (void)usbh_edpt_clear_stall(dev, eps[k]);
  }
}

USBHostMSCClass USBHostMSCX[USBHOST_MSC_EXTRA] = { USBHostMSCClass(0), USBHostMSCClass(1) };

uint8_t USBHostMSCClass::extraAddr() const {
  return (_extra >= 0) ? s_x[_extra].addr : 0;
}

bool USBHostMSCClass::extraAttached() const {
  return (_extra >= 0) && s_x[_extra].addr != 0 && s_x[_extra].cfgdone;
}

/* TEST UNIT READY until the medium answers, then READ CAPACITY(10). Call from a task (not the TinyUSB one), once per attach. */
bool USBHostMSCClass::extraProbe(void) {
  if (_extra < 0 || !extraAttached() || !ensure_msc_mutex()) { return false; }
  if (xSemaphoreTakeRecursive(s_msc_io_mutex, pdMS_TO_TICKS(30000)) != pdTRUE) { return false; }
  const int i = _extra;
  bool ready = false;
  const uint8_t tur[6] = { 0x00, 0, 0, 0, 0, 0 };
  for (int t = 0; t < 12 && !ready && s_x[i].addr; t++) {
    ready = xmsc_scsi(i, tur, 6, true, nullptr, 0, 3000);
    if (!ready) {
      xmsc_recover(i);
      delay(250);
    }
  }
  bool ok = false;
  uint8_t *buf = ready ? (uint8_t *)msc_dma_alloc(64) : nullptr;
  if (buf) {
    const uint8_t rc[10] = { 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    memset(buf, 0, 64);
    if (xmsc_scsi(i, rc, 10, true, buf, 8, 3000)) {
#if CFG_TUH_DWC2_DMA_ENABLE
      msc_dma_mem_to_cpu(buf, 8);
#endif
      const uint32_t last = ((uint32_t)buf[0] << 24) | (buf[1] << 16) | (buf[2] << 8) | buf[3];
      const uint32_t bsz = ((uint32_t)buf[4] << 24) | (buf[5] << 16) | (buf[6] << 8) | buf[7];
      if (bsz >= 512 && last != 0xFFFFFFFFu) {
        _block_count = last + 1;
        _block_size = bsz;
        _dev_addr = s_x[i].addr;
        _lun = 0;
        _mounted = true;
        ok = true;
      }
    }
    msc_dma_free_safe(0, buf);
  }
  xSemaphoreGiveRecursive(s_msc_io_mutex);
  return ok;
}

bool USBHostMSCClass::xferBlocksX(bool is_write, uint32_t lba, void *buffer, uint32_t blocks) {
  const int i = _extra;
  if (i < 0 || !_mounted || buffer == nullptr || blocks == 0 || _block_size == 0 || !ensure_msc_mutex()) { return false; }
  if (xSemaphoreTakeRecursive(s_msc_io_mutex, pdMS_TO_TICKS(60000)) != pdTRUE) { return false; }
  const uint32_t bsize = _block_size;
  uint8_t *user = (uint8_t *)buffer;
  bool ok = true;
  while (blocks > 0 && ok) {
    uint32_t chunk = blocks > (uint32_t)USBHOST_MSC_MAX_SECTORS ? (uint32_t)USBHOST_MSC_MAX_SECTORS : blocks;
    const uint32_t nbytes = chunk * bsize;
    uint8_t *dma = (uint8_t *)msc_dma_alloc(nbytes);
    if (dma == nullptr) { ok = false; break; }
    if (is_write) {
      memcpy(dma, user, nbytes);
#if CFG_TUH_DWC2_DMA_ENABLE
      msc_dma_cpu_to_mem(dma, nbytes);
#endif
    }
    uint8_t cdb[10] = { (uint8_t)(is_write ? 0x2A : 0x28), 0, (uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba, 0,
                        (uint8_t)(chunk >> 8), (uint8_t)chunk, 0 };
    bool done = false;
    for (int t = 0; t < 2 && !done && _mounted; t++) {
      done = xmsc_scsi(i, cdb, 10, !is_write, dma, nbytes, is_write ? 8000u : 10000u);
      if (!done) { xmsc_recover(i); }
    }
    if (done && !is_write) {
#if CFG_TUH_DWC2_DMA_ENABLE
      msc_dma_mem_to_cpu(dma, nbytes);
#endif
      memcpy(user, dma, nbytes);
    }
    msc_dma_free_safe(0, dma);
    if (!done) { ok = false; break; }
    user += nbytes;
    lba += chunk;
    blocks -= chunk;
  }
  xSemaphoreGiveRecursive(s_msc_io_mutex);
  return ok;
}

/* Unlike the HID handlers and USBHostSerial, this one stays a library global: the FatFs
 * diskio layer in USBMSCFS.cpp is a plain C callback interface with nowhere to hang a user
 * pointer, and TinyUSB's MSC host tracks a single device anyway. Dropping it saves 64 bytes. */
USBHostMSCClass USBHostMSC;

#endif /* SOC_USB_OTG && CFG_TUH_MSC */

#endif  // CONFIG_IDF_TARGET_ESP32S31
