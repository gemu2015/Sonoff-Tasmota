---
title: TinyC for Tasmota
hide:
  - navigation
  - toc
---

<div class="tc-hero" markdown>

# Program your Tasmota device in C { .tc-title }

Write a small C program in the browser, press one button, and it runs on your ESP32 or ESP8266. No toolchain, no firmware build.
{ .tc-lead }

[Get started](getting-started.md){ .md-button .md-button--primary }
[Browse the examples](examples/index.md){ .md-button }

<small>Current version {{ tinyc_version }} · [Downloads](releases.md)</small>

</div>

![The TinyC IDE in the browser](images/ide-en.png){ .tc-shot }

## This is a complete program

```c
int main() {
    addLog("Hello from TinyC!");
    return 0;
}

void EverySecond() {                 // Tasmota calls this once per second
    char buf[64];
    sprintf(buf, "uptime %d s", tasm_uptime);
    addLog(buf);
}
```

[Getting started](getting-started.md) shows how to bring it onto your device.

## What you can do with it

<div class="grid cards" markdown>

-   :material-thermometer-lines:{ .lg .middle } **[Read sensors and meters](reference/hardware.md)**

    ---

    I2C, SPI, 1-Wire, serial, CAN, and smart meters through SML.

-   :material-monitor-dashboard:{ .lg .middle } **[Build web pages and displays](reference/web.md)**

    ---

    Buttons, sliders and charts on the Tasmota page. TFT, OLED and e-paper on the device.

-   :material-home-automation:{ .lg .middle } **[Join the smart home](reference/smarthome.md)**

    ---

    Matter devices for Apple Home, Google Home and Alexa, plus MQTT.

-   :material-bluetooth:{ .lg .middle } **[Talk to Bluetooth devices](reference/bluetooth.md)**

    ---

    Find, read and control BLE devices, or act as one.

-   :material-camera:{ .lg .middle } **[Use a camera and sound](reference/camera-audio.md)**

    ---

    Pictures, live stream, motion detection, music and speech.

-   :material-lan-connect:{ .lg .middle } **[Connect to other systems](reference/network.md)**

    ---

    HTTP, TLS, FTP, TCP, UDP, ESP-NOW and mail.

</div>

## How it works

1. You write the program in the **IDE**, a web page that the device itself serves.
2. The IDE compiles it in the **browser** into compact bytecode, a `.tcb` file.
3. The **device** runs the bytecode in a slot next to Tasmota. An ESP32 has six slots, an ESP8266 has one.

The same `.tcb` runs on every supported chip: ESP32, S3, C3, C6, P4, S31 and ESP8266. The firmware must be at least as new as the program needs. If it is too old, it refuses the program instead of crashing.

## Where to go next

<div class="grid cards" markdown>

-   :material-rocket-launch:{ .lg .middle } **[Getting started](getting-started.md)**

    ---

    From an empty board to the first running program.

-   :material-book-open-variant:{ .lg .middle } **[Reference](reference/index.md)**

    ---

    The language and every built-in function, with an A–Z index.

-   :material-code-braces:{ .lg .middle } **[Examples](examples/index.md)**

    ---

    Complete programs, sorted by topic.

-   :material-school:{ .lg .middle } **[Guides](guides/index.md)**

    ---

    Matter, speech output, USB, OBD2 and a robot car.

-   :material-image-multiple:{ .lg .middle } **[Gallery](gallery/index.md)**

    ---

    Screenshots of real projects.

-   :material-tools:{ .lg .middle } **[Custom builds](custom-builds.md)**

    ---

    Build your own firmware with exactly the parts you need.

</div>

!!! note "Not related to TCC / TinyCC"
    TinyC for Tasmota is an independent project. It has nothing to do with Fabrice Bellard's [Tiny C Compiler](https://bellard.org/tcc/).
