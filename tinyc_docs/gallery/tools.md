# Tools — file manager

Helper pages that run on the device itself. All pictures were taken on an
ESP32-S31 board with a USB hub (flash drive and card reader) and the TinyC
file manager of release 1.6.88.

## TinyC file manager

Two panes side by side, each with its own source: **Flash**, **SD**, **USB**,
**USB2** and **USB3** (only the file systems that are really there are shown).
Drag a row to the other pane to copy it (Shift = move), drop files from the
computer onto a pane to upload them, drag rows out of the page to download them.
Folders are copied recursively. Buttons for new folder, rename, edit (text files
up to 100 kB), `.pvs` → CSV, download, delete and upload work on the marked rows.

- Needs `filemanager.html` on the flash file system and the script
  `filemanager.tcb` (any slot); the page is then `http://<device>/fm`, with a
  button on the main page.
- Script and page: `tasmota/tinyc/examples/filemanager.tc` and `filemanager.html`

### Flash and USB flash drive

Left the flash of the device, right the first USB drive. A copy shows a
progress bar with the size already transferred.

![File manager, Flash and USB](../images/gallery/tools/filemanager-1-usb.png){ loading=lazy }

### Second USB drive (card reader behind a hub)

A hub with a flash drive and a card reader gives two drives, `/usb` and `/usb2`.

!!! note "ESP32-S31: one USB drive at a time"
    The file system library of the S31 core has two drive slots and the SD card
    takes one, so only **one** USB drive is mounted at a time. Opening the
    tab of another drive unmounts the first one and mounts the new one
    (about 3 seconds, the page waits for it). Copying **between two USB drives**
    is therefore not possible; copy through the flash or the SD card. On the
    ESP32-S3 two drives work at the same time.

![File manager, Flash and USB2](../images/gallery/tools/filemanager-2-usb2.png){ loading=lazy }

## Tasmota file manager: all sources at a glance

The stock page *Manage File System* (`/ufsd`) shows every file system as a
button, the active one is highlighted. Before, a single link switched to "the
other" one.

![Tasmota file manager with source buttons](../images/gallery/tools/filemanager-3-quellen.png){ loading=lazy }
