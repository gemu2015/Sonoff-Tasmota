---
hide:
  - navigation
---

# Getting started

This page takes you from a board to your first running program in four steps. You need an ESP32 or ESP8266 board, a USB cable for a new board, and a computer with a browser.

## 1. Install the firmware

Choose the file for your chip on the [Downloads](releases.md) page.

=== "New board (USB cable)"

    1. Download the `.factory.bin` for your chip. For an ESP8266, use the `.bin`.
    2. Connect the board by USB and write the file with `esptool` to address `0x0`:

        ```bash
        esptool.py write_flash 0x0 tinyc32s3.factory.bin
        ```

    3. Restart the board. It opens a WiFi network named `tasmota-…`. Connect to it and enter your own WiFi details.

    !!! danger "This erases the board"
        A `.factory.bin` replaces everything on the chip, including settings and files.

=== "Tasmota is already running"

    1. Open the Tasmota **Console** of your device.
    2. Enter the address of the `.bin` for your chip, then start the update:

        ```
        OtaUrl https://github.com/gemu2015/Sonoff-Tasmota/releases/download/testing/tinyc32s3.bin
        Upgrade 1
        ```

    3. Wait until the device has restarted.

    Your settings stay. Use the `.bin` here, never the `.factory.bin`.

You can also [build the firmware yourself](custom-builds.md).

## 2. Load the IDE

The IDE is a file on the device. The firmware does not contain it.

1. Open the Tasmota **Console**.
2. Enter `TinyCIde`. The device downloads the IDE from the internet.
3. Open `http://<device-ip>/tinyc_ide.html` in your browser.

Repeat this after every firmware update, so that IDE and firmware match. Then reload the browser page without its cache.

??? tip "The device has no internet access"
    Download `tinyc_ide.html.gz` from the [release page](https://github.com/gemu2015/Sonoff-Tasmota/releases/tag/testing). Upload it in Tasmota under **Tools → Manage File System** to the main folder.

## 3. Run your first program

1. In the IDE, press **New** and enter this program:

    ```c
    int main() {
        addLog("Hello from TinyC!");
        return 0;                 // the callbacks start after main()
    }

    void EverySecond() {
        char buf[64];
        sprintf(buf, "uptime %d s", tasm_uptime);
        addLog(buf);
    }
    ```

2. Check that the IP address of your device is in the **Device IP** field.
3. Choose **Slot 0**.
4. Press **Run on Device**. The IDE compiles, uploads and starts the program.
5. Open the Tasmota **Console**. A new line appears every second.

**What happens here:** `main()` runs once at the start. After that, Tasmota calls `EverySecond()` once per second. Such functions are named [callbacks](reference/callbacks.md), and there are more of them, for example for web pages and MQTT.

!!! tip "Test without a device"
    **Run** (++ctrl+shift+enter++) starts the program in the browser. Pins and sensors are only simulated there.

## 4. Start it at every boot

1. Open the TinyC console at `http://<device-ip>/tc`.
2. Press **A** in the row of your program. The program now starts whenever the device boots.

## The TinyC console

The page `/tc` manages the programs on the device.

<div class="tc-side" markdown>

![TinyC console](images/console.png)

<div markdown>

**TinyC VM Slots** shows one row per loaded program. The dot is green while the program is active and orange when it is loaded but stopped. Below the name are the program size and the RAM it uses.

| Button | Action |
|---|---|
| ▶ | Start |
| ■ | Stop |
| ↻ | Reset the program, it stays loaded |
| ⏏ | Remove the program from the slot |
| **A** | Start automatically at boot |

**Load Program** loads a `.tcb` that is already on the device. **Delete All .tcb** deletes all compiled programs.

**Repository** downloads a finished example and loads it into a slot.

**Upload Program** uploads a `.tcb` from your computer.

**TinyC IDE** opens or updates the IDE. **Run IDE from repo** opens it straight from the internet, without a file on the device.

**Display Mirror** shows the attached display in the browser.

</div>
</div>

*File system* or *Plugin flash* decides where a program is stored. From the plugin flash it needs less RAM, but the device must have a plugin partition, see [Slots and limits](reference/runtime.md).

## The IDE

![TinyC IDE](images/ide-en.png){ loading=lazy }

| Button | Action |
|---|---|
| **New**, **Open**, **Save** | New program, or open and save a `.tc` file on your computer |
| **Incl** | Load a folder with files for `#include` |
| **Load Example…** | Examples built into the IDE |
| **Repo Examples…** | All examples from the internet |
| **Compile** (++ctrl+enter++) | Check and compile |
| **Save .tcb** | Save the compiled program on your computer |
| **Run** (++ctrl+shift+enter++) | Run in the browser |
| **Upload** | Compile and send to the device without starting |
| **Run on Device** | Compile, send and start |
| **Device Files…** | Open a text file from the device in the editor |
| **Save File** | Save the text of the editor as a file on the device |

The **/ (folder)** field is for uploads to a subfolder. Leave it empty for the main folder. The **SML Descriptor** tab holds the description of a smart meter.

## If something does not work

| What you see | Cause and remedy |
|---|---|
| `Undefined function: …` | The IDE is older than the firmware. Enter `TinyCIde` and reload the page without its cache. |
| The device refuses the program | The program is newer than the firmware. Update the firmware, then the IDE, and compile again. |
| No output in the console | Check on `/tc` that the dot is green. `main()` must end with `return`, otherwise the callbacks do not start. |
| The board does not start after flashing | The image does not match the flash size. Take the file for your board from the [Downloads](releases.md) page. |

## Next steps

- [Examples](examples/index.md): find a program for your sensor or display and adapt it.
- [Callbacks](reference/callbacks.md): what Tasmota can call in your program.
- [Function index A–Z](reference/functions.md): look up a function.
