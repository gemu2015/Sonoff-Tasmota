/*
  xdrv_98_usb_s31_msc.ino - USB flash drive (FAT) as file system "/usb" on the ESP32-S31

  The S31 SDK has no IDF host stack (no libusb.a), but the Arduino core links a TinyUSB host (hcd_dwc2, usbh, hub, msc_host).
  This driver uses it through USBHost + USBHostMSC + USBMSCFS (lib/libesp32/USBHostMSC_S31, a copy of the Arduino USB library
  parts, compiled for the S31 only). The USB-A socket is a High-Speed UTMI port and supplies VBUS by itself.

  Always on for the S31 when USE_UFILESYS is set (USE_USB_HOST_MSC is defined for it in tasmota_globals.h):
    - the host starts 5 s after boot, a stick is mounted as FAT volume "/usb" as soon as it is attached and unmounted when it is pulled
    - usbfsp (xdrv_50) points to it: file manager (/ufsd?dir=3), UfsInfo, and the TinyC prefix "/usb/" work as on the S3
    - FAT12/16/32 with long names, no exFAT, 512 byte sectors, one stick (no hub, no second drive)

  Commands (the answer is the state, details go to the log, lines "USB:")
    UsbS31Info          state: host, device (VID/PID, speed, size), file system
    UsbS31Mount [0|1]   0 unmount and stop mounting automatically (so it can be pulled safely), 1 mount again and mount automatically
    UsbS31Ls            list the root directory of the stick (first 20 entries)
    UsbS31Test          write /s31test.txt, read it back, read 1 MB raw and report the speed (about 2.6 MB/s measured)

  Measured 10.12.2026 (Verbatim-class 14.8 GB stick, 0930:6544, High-Speed): mount about 3 s, raw read 2666 KB/s.
  The sector count per SCSI command is the point: the Arduino default of 1 gave only 166 KB/s (set to 64 in the library copy).
*/

#ifdef USE_USB_HOST_MSC
#if CONFIG_IDF_TARGET_ESP32S31

#define XDRV_98                 98

#include "USBHost.h"
#include "USBHostMSC.h"
#include "USBMSCFS.h"
#include <FS.h>

extern FS *usbfsp;               // defined in xdrv_50, nullptr while no stick is mounted
extern FS *dfsp;                 // file system the file manager (UfsList, UfsDirectory) works on
extern FS *ufsp;
extern FS *ffsp;
extern uint8_t ufs_dir;          // 0 active, 1 SD, 2 flash, 3 USB, 4 USB2

#define USBS31_START_DELAY_S    5

struct UsbS31T {
  fs::USBMSCFSClass fs;          // FatFs volume on the stick
  bool started = false;          // USBHost.begin() done
  bool mounted = false;          // FAT volume mounted, usbfsp set
  volatile bool busy = false;    // the mount task is running
  bool automount = true;
} UsbS31;

const char kUsbS31Commands[] PROGMEM = "UsbS31|"
  "Info|Mount|Ls|Test";

void (* const UsbS31Command[])(void) PROGMEM = {
  &CmndUsbS31Info, &CmndUsbS31Mount, &CmndUsbS31Ls, &CmndUsbS31Test };

static const char *UsbS31Speed(uint8_t daddr) {
  switch (tuh_speed_get(daddr)) {
    case TUSB_SPEED_HIGH: return "high";
    case TUSB_SPEED_FULL: return "full";
    case TUSB_SPEED_LOW:  return "low";
    default:              return "?";
  }
}

// Mounting reads the boot sector and the FAT (about 3 s): not in the main loop
static void UsbS31MountTask(void *arg) {
  bool ok = UsbS31.fs.begin("/usb", 8, false);
  if (ok) {
    UsbS31.mounted = true;
    usbfsp = &UsbS31.fs;
    AddLog(LOG_LEVEL_INFO, PSTR("USB: /usb mounted, %u MB, free %u MB"),
      (unsigned)(UsbS31.fs.totalBytes() >> 20), (unsigned)((UsbS31.fs.totalBytes() - UsbS31.fs.usedBytes()) >> 20));
  } else {
    AddLog(LOG_LEVEL_INFO, PSTR("USB: FAT mount failed (exFAT, no partition table or unreadable stick?)"));
  }
  UsbS31.busy = false;
  vTaskDelete(nullptr);
}

static void UsbS31Unmount(void) {
  if (UsbS31.mounted) {
    usbfsp = nullptr;            // nobody gets new access
    if (dfsp == &UsbS31.fs) {    // the file manager was showing the stick: back to the card / flash, UfsList must not walk a dead volume
      dfsp = ufsp ? ufsp : ffsp;
      ufs_dir = (ufsp && ffsp && ufsp != ffsp) ? 1 : 0;
    }
    UsbS31.fs.end();
    UsbS31.mounted = false;
    AddLog(LOG_LEVEL_INFO, PSTR("USB: /usb unmounted"));
  }
}

static void UsbS31Poll(void) {
  if (!UsbS31.started) {
    if (TasmotaGlobal.uptime >= USBS31_START_DELAY_S) {
      UsbS31.started = USBHost.begin();
      AddLog(LOG_LEVEL_INFO, PSTR("USB: host %s"), UsbS31.started ? PSTR("started") : PSTR("start failed"));
      if (!UsbS31.started) { UsbS31.automount = false; }   // do not retry every 250 ms
    }
    return;
  }
  if (UsbS31.busy) { return; }
  bool present = USBHostMSC.mounted();
  if (present && !UsbS31.mounted && UsbS31.automount) {
    uint16_t vid = 0, pid = 0;
    uint8_t da = USBHostMSC.devAddr();
    tuh_vid_pid_get(da, &vid, &pid);
    AddLog(LOG_LEVEL_INFO, PSTR("USB: stick %04X:%04X %s speed, %u MB"), vid, pid, UsbS31Speed(da),
      (unsigned)(((uint64_t)USBHostMSC.blockCount() * USBHostMSC.blockSize()) >> 20));
    UsbS31.busy = true;
    if (pdPASS != xTaskCreate(UsbS31MountTask, "usbmnt", 6144, nullptr, 1, nullptr)) { UsbS31.busy = false; }
  } else if (!present && UsbS31.mounted) {
    UsbS31Unmount();             // pulled
  }
}

void CmndUsbS31Info(void) {
  uint16_t vid = 0, pid = 0;
  uint8_t da = USBHostMSC.devAddr();
  bool present = UsbS31.started && USBHostMSC.mounted();
  if (present) { tuh_vid_pid_get(da, &vid, &pid); }
  Response_P(PSTR("{\"UsbS31\":{\"Started\":%d,\"Stick\":%d,\"Vid\":\"%04X\",\"Pid\":\"%04X\",\"Speed\":\"%s\",\"MB\":%u,\"Mounted\":%d,\"Auto\":%d}}"),
    UsbS31.started ? 1 : 0, present ? 1 : 0, vid, pid, present ? UsbS31Speed(da) : "-",
    present ? (unsigned)(((uint64_t)USBHostMSC.blockCount() * USBHostMSC.blockSize()) >> 20) : 0,
    UsbS31.mounted ? 1 : 0, UsbS31.automount ? 1 : 0);
}

void CmndUsbS31Mount(void) {
  if (XdrvMailbox.data_len > 0) {
    if (0 == XdrvMailbox.payload) {
      UsbS31.automount = false;
      UsbS31Unmount();
    } else if (1 == XdrvMailbox.payload) {
      UsbS31.automount = true;   // UsbS31Poll mounts within 250 ms
    }
  }
  CmndUsbS31Info();
}

void CmndUsbS31Ls(void) {
  if (!UsbS31.mounted) {
    ResponseCmndChar_P(PSTR("not mounted"));
    return;
  }
  File root = UsbS31.fs.open("/");
  int n = 0;
  if (root) {
    File f = root.openNextFile();
    while (f && n < 20) {
      AddLog(LOG_LEVEL_INFO, PSTR("USB: %s %s %u"), f.isDirectory() ? "dir " : "file", f.name(), (unsigned)f.size());
      n++;
      f = root.openNextFile();
    }
    root.close();
  }
  Response_P(PSTR("{\"UsbS31Ls\":%d}"), n);
}

void CmndUsbS31Test(void) {
  if (!UsbS31.mounted) {
    ResponseCmndChar_P(PSTR("not mounted"));
    return;
  }
  // 1. file round trip
  const char *txt = "ESP32-S31 USB host test";
  int wr = -1, rd = -1;
  File f = UsbS31.fs.open("/s31test.txt", FILE_WRITE);
  if (f) { wr = f.print(txt); f.close(); }
  char buf[40] = { 0 };
  f = UsbS31.fs.open("/s31test.txt", FILE_READ);
  if (f) { rd = f.read((uint8_t*)buf, sizeof(buf) - 1); f.close(); }
  UsbS31.fs.remove("/s31test.txt");
  bool same = (rd == (int)strlen(txt)) && (0 == strcmp(buf, txt));
  // 2. raw read speed over 1 MB (read only)
  uint32_t bs = USBHostMSC.blockSize();
  uint32_t chunk = 64;                                   // blocks per call
  uint8_t *p = (uint8_t*)malloc(chunk * bs);
  uint32_t total = 0, t0 = millis();
  if (p && bs) {
    uint32_t want = (1024 * 1024) / bs;
    uint32_t lba = 0;
    while (total < want && lba + chunk <= USBHostMSC.blockCount()) {
      if (!USBHostMSC.readBlocks(lba, p, chunk)) { AddLog(LOG_LEVEL_INFO, PSTR("USB: raw read failed at lba %u"), (unsigned)lba); break; }
      lba += chunk; total += chunk;
    }
  }
  uint32_t ms = millis() - t0;
  if (p) { free(p); }
  uint32_t kb = (total * bs) / 1024;
  uint32_t kbs = ms ? (uint32_t)((uint64_t)kb * 1000 / ms) : 0;
  AddLog(LOG_LEVEL_INFO, PSTR("USB: file test wrote %d read %d match %d, raw read %u KB in %u ms = %u KB/s"),
    wr, rd, same ? 1 : 0, (unsigned)kb, (unsigned)ms, (unsigned)kbs);
  Response_P(PSTR("{\"UsbS31Test\":{\"File\":%d,\"RawKBs\":%u}}"), same ? 1 : 0, (unsigned)kbs);
}

bool Xdrv98(uint32_t function) {
  bool result = false;
  switch (function) {
    case FUNC_EVERY_250_MSECOND:
      UsbS31Poll();
      break;
    case FUNC_COMMAND:
      result = DecodeCommand(kUsbS31Commands, UsbS31Command);
      break;
  }
  return result;
}

#endif  // ESP32S31
#endif  // USE_USB_HOST_MSC
