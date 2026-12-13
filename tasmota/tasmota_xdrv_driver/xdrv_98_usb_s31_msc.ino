/*
  xdrv_98_usb_s31_msc.ino - USB flash drive (FAT) as file system "/usb" on the ESP32-S31

  The S31 SDK has no IDF host stack (no libusb.a), but the Arduino core links a TinyUSB host (hcd_dwc2, usbh, hub, msc_host).
  This driver uses it through USBHost + USBHostMSC + USBMSCFS (lib/libesp32/USBHostMSC_S31, a copy of the Arduino USB library
  parts, compiled for the S31 only). The USB-A socket is a High-Speed UTMI port and supplies VBUS by itself.

  Always on for the S31 when USE_UFILESYS is set (USE_USB_HOST_MSC is defined for it in tasmota_globals.h):
    - the host starts 5 s after boot, a stick is mounted as FAT volume "/usb" as soon as it is attached and unmounted when it is pulled
    - usbfsp (xdrv_50) points to it: file manager (/ufsd?dir=3), UfsInfo, and the TinyC prefix "/usb/" work as on the S3
    - FAT12/16/32 with long names, no exFAT, 512 byte sectors, LUN 0 of each device
    - up to three drives behind a hub (a stick and a two-slot card reader, 13.12.2026), but ONE mounted at a time (the core's FatFs has 2 drive
      slots, the SD card takes one): /usb, /usb2, /usb3 in the order they appear; the file manager mounts the one you click. TinyUSB's own
      MSC driver of the core serves one device only (CFG_TUH_MSC = 1), the 2nd and 3rd come from the class driver in USBHostMSC.cpp

  Commands (the answer is the state, details go to the log, lines "USB:")
    UsbS31Info          state: host, device (VID/PID, speed, size), file system
    UsbS31Mount [0|1]   0 unmount and stop mounting automatically (so it can be pulled safely), 1 mount again and mount automatically
    UsbS31Ls [n]        list the root directory of drive n (1..3, default the first mounted one; first 20 entries)
    UsbS31Test [n]      write /s31test.txt, read it back, read 1 MB raw and report the speed (about 2.6 MB/s measured)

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
extern FS *usb2fsp;
extern FS *usb3fsp;
extern FS *dfsp;                 // file system the file manager (UfsList, UfsDirectory) works on
extern FS *ufsp;
extern FS *ffsp;
extern uint8_t ufs_dir;          // 0 active, 1 SD, 2 flash, 3 USB, 4 USB2, 5 USB3

#define USBS31_START_DELAY_S    5
#define USBS31_VOLS             3
#define USBS31_MAX_TRIES        3          // probe / mount attempts per attach of one drive

struct UsbS31Vol {
  fs::USBMSCFSClass fs;          // FatFs volume
  bool mounted = false;          // FAT volume mounted, usbfsXp set
  uint8_t tries = 0;             // failed attempts since this drive appeared
};

struct UsbS31T {
  UsbS31Vol vol[USBS31_VOLS];
  bool started = false;          // USBHost.begin() done
  volatile bool busy = false;    // the mount task is running (one at a time: the volume probe uses a shared device pointer)
  bool automount = true;
  volatile int8_t want = -1;     // drive the file manager asked for (0..2), -1 none
} UsbS31;

const char kUsbS31Commands[] PROGMEM = "UsbS31|"
  "Info|Mount|Ls|Test";

void (* const UsbS31Command[])(void) PROGMEM = {
  &CmndUsbS31Info, &CmndUsbS31Mount, &CmndUsbS31Ls, &CmndUsbS31Test };

static USBHostMSCClass *UsbS31Dev(uint32_t i) { return (0 == i) ? &USBHostMSC : &USBHostMSCX[i - 1]; }
static const char *UsbS31Mnt(uint32_t i) { return (0 == i) ? "/usb" : ((1 == i) ? "/usb2" : "/usb3"); }
static FS **UsbS31Ptr(uint32_t i) { return (0 == i) ? &usbfsp : ((1 == i) ? &usb2fsp : &usb3fsp); }
// drive i is attached (a device the stack has configured), not necessarily mounted yet
bool UsbS31Present(uint32_t i) { return (0 == i) ? USBHostMSC.mounted() : USBHostMSCX[i - 1].extraAttached(); }

// The FatFs of the core has two drive slots (CONFIG_FATFS_VOLUME_COUNT = 2) and the SD card takes one: only ONE USB drive is mounted at a time.
// The first one that appears is mounted by itself; another one is mounted when the file manager asks for it (UsbS31Request).
void UsbS31Request(uint32_t i) { UsbS31.want = (int8_t)i; }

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
  uint32_t i = (uint32_t)(uintptr_t)arg;
  UsbS31Vol *v = &UsbS31.vol[i];
  USBHostMSCClass *dev = UsbS31Dev(i);
  bool ok = (0 == i) || dev->mounted() || dev->extraProbe();   // an additional drive: TEST UNIT READY + READ CAPACITY first
  if (ok) {
    uint16_t vid = 0, pid = 0;
    tuh_vid_pid_get(dev->devAddr(), &vid, &pid);
    AddLog(LOG_LEVEL_INFO, PSTR("USB: drive %u %04X:%04X %s speed, %u MB"), i + 1, vid, pid, UsbS31Speed(dev->devAddr()),
      (unsigned)(((uint64_t)dev->blockCount() * dev->blockSize()) >> 20));
    ok = v->fs.begin(UsbS31Mnt(i), 8, false, dev);
    if (ok) {
      v->mounted = true;
      *UsbS31Ptr(i) = &v->fs;
      AddLog(LOG_LEVEL_INFO, PSTR("USB: %s mounted, %u MB, free %u MB"), UsbS31Mnt(i),
        (unsigned)(v->fs.totalBytes() >> 20), (unsigned)((v->fs.totalBytes() - v->fs.usedBytes()) >> 20));
    } else {
      AddLog(LOG_LEVEL_INFO, PSTR("USB: FAT mount failed (exFAT, no partition table or unreadable stick?)"));
    }
  } else {
    AddLog(LOG_LEVEL_INFO, PSTR("USB: drive %u not ready (no medium?)"), i + 1);
  }
  if (!ok) { v->tries++; }
  UsbS31.busy = false;
  vTaskDelete(nullptr);
}

static void UsbS31Unmount(uint32_t i) {
  UsbS31Vol *v = &UsbS31.vol[i];
  if (v->mounted) {
    FS **pp = UsbS31Ptr(i);
    *pp = nullptr;               // nobody gets new access
    if (dfsp == &v->fs) {        // the file manager was showing it: back to the card / flash, UfsList must not walk a dead volume
      dfsp = ufsp ? ufsp : ffsp;
      ufs_dir = (ufsp && ffsp && ufsp != ffsp) ? 1 : 0;
    }
    v->fs.end();
    v->mounted = false;
    AddLog(LOG_LEVEL_INFO, PSTR("USB: %s unmounted"), UsbS31Mnt(i));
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
  for (uint32_t i = 0; i < USBS31_VOLS; i++) {              // pulled
    if (!UsbS31Present(i)) {
      if (UsbS31.vol[i].mounted) { UsbS31Unmount(i); }
      UsbS31.vol[i].tries = 0;
    }
  }
  int mounted = -1;
  for (uint32_t i = 0; i < USBS31_VOLS; i++) { if (UsbS31.vol[i].mounted) { mounted = i; } }
  int pick = -1;
  if (UsbS31.want >= 0) {                                     // asked for by the file manager
    int w = UsbS31.want;
    UsbS31.want = -1;
    if (UsbS31Present(w) && !UsbS31.vol[w].mounted) {
      if (mounted >= 0) { UsbS31Unmount(mounted); }           // free the FatFs slot
      UsbS31.vol[w].tries = 0;
      pick = w;
    }
  } else if (mounted < 0 && UsbS31.automount) {               // nothing mounted: the first drive that is there
    for (uint32_t i = 0; i < USBS31_VOLS && pick < 0; i++) {
      if (UsbS31Present(i) && UsbS31.vol[i].tries < USBS31_MAX_TRIES) { pick = i; }
    }
  }
  if (pick >= 0) {
    UsbS31.busy = true;
    if (pdPASS != xTaskCreate(UsbS31MountTask, "usbmnt", 6144, (void*)(uintptr_t)pick, 1, nullptr)) { UsbS31.busy = false; }
  }
}

void CmndUsbS31Info(void) {
  char vols[260];
  vols[0] = 0;
  uint32_t n = 0;
  for (uint32_t i = 0; i < USBS31_VOLS; i++) {
    USBHostMSCClass *dev = UsbS31Dev(i);
    uint8_t da = (0 == i) ? dev->devAddr() : dev->extraAddr();
    if (!UsbS31.started || 0 == da) { continue; }
    uint16_t vid = 0, pid = 0;
    tuh_vid_pid_get(da, &vid, &pid);
    snprintf_P(vols + strlen(vols), sizeof(vols) - strlen(vols), PSTR("%s{\"Drive\":%u,\"Vid\":\"%04X\",\"Pid\":\"%04X\",\"Speed\":\"%s\",\"MB\":%u,\"Mounted\":%d}"),
      n ? "," : "", i + 1, vid, pid, UsbS31Speed(da), (unsigned)(((uint64_t)dev->blockCount() * dev->blockSize()) >> 20), UsbS31.vol[i].mounted ? 1 : 0);
    n++;
  }
  // first drive keeps the old keys
  USBHostMSCClass *d0 = &USBHostMSC;
  bool present = UsbS31.started && d0->mounted();
  uint16_t vid = 0, pid = 0;
  uint8_t da = d0->devAddr();
  if (present) { tuh_vid_pid_get(da, &vid, &pid); }
  Response_P(PSTR("{\"UsbS31\":{\"Started\":%d,\"Stick\":%d,\"Vid\":\"%04X\",\"Pid\":\"%04X\",\"Speed\":\"%s\",\"MB\":%u,\"Mounted\":%d,\"Auto\":%d,\"Drives\":[%s]}}"),
    UsbS31.started ? 1 : 0, present ? 1 : 0, vid, pid, present ? UsbS31Speed(da) : "-",
    present ? (unsigned)(((uint64_t)d0->blockCount() * d0->blockSize()) >> 20) : 0,
    UsbS31.vol[0].mounted ? 1 : 0, UsbS31.automount ? 1 : 0, vols);
}

void CmndUsbS31Mount(void) {
  if (XdrvMailbox.data_len > 0) {
    if (0 == XdrvMailbox.payload) {
      UsbS31.automount = false;
      for (uint32_t i = 0; i < USBS31_VOLS; i++) { UsbS31Unmount(i); }
    } else if (1 == XdrvMailbox.payload) {
      UsbS31.automount = true;   // UsbS31Poll mounts within 250 ms
      for (uint32_t i = 0; i < USBS31_VOLS; i++) { UsbS31.vol[i].tries = 0; }
    }
  }
  CmndUsbS31Info();
}

// drive for Ls / Test: argument 1..3, else the first mounted one; -1 if none
static int UsbS31Sel(void) {
  if (XdrvMailbox.data_len > 0 && XdrvMailbox.payload >= 1 && XdrvMailbox.payload <= USBS31_VOLS) {
    int i = XdrvMailbox.payload - 1;
    return UsbS31.vol[i].mounted ? i : -1;
  }
  for (int i = 0; i < USBS31_VOLS; i++) { if (UsbS31.vol[i].mounted) { return i; } }
  return -1;
}

void CmndUsbS31Ls(void) {
  int vi = UsbS31Sel();
  if (vi < 0) {
    ResponseCmndChar_P(PSTR("not mounted"));
    return;
  }
  File root = UsbS31.vol[vi].fs.open("/");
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
  int vi = UsbS31Sel();
  if (vi < 0) {
    ResponseCmndChar_P(PSTR("not mounted"));
    return;
  }
  fs::USBMSCFSClass &vfs = UsbS31.vol[vi].fs;
  USBHostMSCClass *dev = UsbS31Dev(vi);
  // 1. file round trip
  const char *txt = "ESP32-S31 USB host test";
  int wr = -1, rd = -1;
  File f = vfs.open("/s31test.txt", FILE_WRITE);
  if (f) { wr = f.print(txt); f.close(); }
  char buf[40] = { 0 };
  f = vfs.open("/s31test.txt", FILE_READ);
  if (f) { rd = f.read((uint8_t*)buf, sizeof(buf) - 1); f.close(); }
  vfs.remove("/s31test.txt");
  bool same = (rd == (int)strlen(txt)) && (0 == strcmp(buf, txt));
  // 2. raw read speed over 1 MB (read only)
  uint32_t bs = dev->blockSize();
  uint32_t chunk = 64;                                   // blocks per call
  uint8_t *p = (uint8_t*)malloc(chunk * bs);
  uint32_t total = 0, t0 = millis();
  if (p && bs) {
    uint32_t want = (1024 * 1024) / bs;
    uint32_t lba = 0;
    while (total < want && lba + chunk <= dev->blockCount()) {
      if (!dev->readBlocks(lba, p, chunk)) { AddLog(LOG_LEVEL_INFO, PSTR("USB: raw read failed at lba %u"), (unsigned)lba); break; }
      lba += chunk; total += chunk;
    }
  }
  uint32_t ms = millis() - t0;
  if (p) { free(p); }
  uint32_t kb = (total * bs) / 1024;
  uint32_t kbs = ms ? (uint32_t)((uint64_t)kb * 1000 / ms) : 0;
  AddLog(LOG_LEVEL_INFO, PSTR("USB: drive %d file test wrote %d read %d match %d, raw read %u KB in %u ms = %u KB/s"),
    vi + 1, wr, rd, same ? 1 : 0, (unsigned)kb, (unsigned)ms, (unsigned)kbs);
  Response_P(PSTR("{\"UsbS31Test\":{\"Drive\":%d,\"File\":%d,\"RawKBs\":%u}}"), vi + 1, same ? 1 : 0, (unsigned)kbs);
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
