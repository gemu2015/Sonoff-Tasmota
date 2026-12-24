---
title: TinyC für Tasmota
hide:
  - navigation
  - toc
---

<div class="tc-hero" markdown>

# Tasmota-Geräte in C programmieren { .tc-title }

Sie schreiben ein kleines C-Programm im Browser, drücken einen Knopf, und es läuft auf Ihrem ESP32 oder ESP8266. Ohne Entwicklungsumgebung, ohne Firmware-Bau.
{ .tc-lead }

[Erste Schritte](getting-started.md){ .md-button .md-button--primary }
[Beispiele ansehen](examples/index.md){ .md-button }

<small>Aktuelle Version {{ tinyc_version }} · [Downloads](releases.md)</small>

</div>

![Die TinyC-IDE im Browser](images/ide-de.png){ .tc-shot }

## Das ist ein vollständiges Programm

```c
int main() {
    addLog("Hallo aus TinyC!");
    return 0;
}

void EverySecond() {                 // ruft Tasmota einmal pro Sekunde auf
    char buf[64];
    sprintf(buf, "Laufzeit %d s", tasm_uptime);
    addLog(buf);
}
```

[Erste Schritte](getting-started.md) zeigt, wie es auf Ihr Gerät kommt.

## Was Sie damit machen können

<div class="grid cards" markdown>

-   :material-thermometer-lines:{ .lg .middle } **[Sensoren und Zähler lesen](reference/hardware.md)**

    ---

    I2C, SPI, 1-Wire, Seriell, CAN und Stromzähler über SML.

-   :material-monitor-dashboard:{ .lg .middle } **[Webseiten und Displays bauen](reference/web.md)**

    ---

    Knöpfe, Regler und Diagramme auf der Tasmota-Seite. TFT, OLED und E-Paper am Gerät.

-   :material-home-automation:{ .lg .middle } **[Ins Smart Home einbinden](reference/smarthome.md)**

    ---

    Matter-Geräte für Apple Home, Google Home und Alexa, dazu MQTT.

-   :material-bluetooth:{ .lg .middle } **[Mit Bluetooth-Geräten sprechen](reference/bluetooth.md)**

    ---

    BLE-Geräte finden, auslesen und steuern oder selbst eines sein.

-   :material-camera:{ .lg .middle } **[Kamera und Ton nutzen](reference/camera-audio.md)**

    ---

    Bilder, Livestream, Bewegungserkennung, Musik und Sprache.

-   :material-lan-connect:{ .lg .middle } **[Andere Systeme anbinden](reference/network.md)**

    ---

    HTTP, TLS, FTP, TCP, UDP, ESP-NOW und Mail.

</div>

## So funktioniert es

1. Sie schreiben das Programm in der **IDE**, einer Webseite, die das Gerät selbst ausliefert.
2. Die IDE übersetzt es im **Browser** in kompakten Bytecode, eine `.tcb`-Datei.
3. Das **Gerät** führt den Bytecode in einem Slot neben Tasmota aus. Ein ESP32 hat sechs Slots, ein ESP8266 einen.

Dieselbe `.tcb` läuft auf allen unterstützten Chips: ESP32, S3, C3, C6, P4, S31 und ESP8266. Die Firmware muss mindestens so neu sein, wie das Programm es braucht. Ist sie zu alt, lehnt sie das Programm ab, statt abzustürzen.

## Wie es weitergeht

<div class="grid cards" markdown>

-   :material-rocket-launch:{ .lg .middle } **[Erste Schritte](getting-started.md)**

    ---

    Vom leeren Board zum ersten laufenden Programm.

-   :material-book-open-variant:{ .lg .middle } **[Referenz](reference/index.md)**

    ---

    Die Sprache und alle eingebauten Funktionen, mit Index von A bis Z.

-   :material-code-braces:{ .lg .middle } **[Beispiele](examples/index.md)**

    ---

    Vollständige Programme, nach Themen sortiert.

-   :material-school:{ .lg .middle } **[Anleitungen](guides/index.md)**

    ---

    Matter, Sprachausgabe, USB, OBD2 und ein Roboterauto.

-   :material-image-multiple:{ .lg .middle } **[Galerie](gallery/index.md)**

    ---

    Bildschirmfotos echter Projekte.

-   :material-tools:{ .lg .middle } **[Eigene Builds](custom-builds.md)**

    ---

    Eine Firmware mit genau den Teilen, die Sie brauchen (englisch).

</div>

!!! note "Nicht verwandt mit TCC / TinyCC"
    TinyC für Tasmota ist ein eigenständiges Projekt. Mit dem [Tiny C Compiler](https://bellard.org/tcc/) von Fabrice Bellard hat es nichts zu tun.
