#!/usr/bin/env python3
"""usb_log.py -- Tasmota-Log ueber den nativen USB-C lesen (Boards ohne UART-Chip, z. B. Waveshare ESP32-S3-ETH).

    $HOME/.platformio/penv/bin/python tasmota/tinyc/utils/usb_log.py [--port /dev/cu.usbmodemXXXX] [--sekunden 60] [--filter TCC]
                                                                       [--befehl "TinyCRun 1" --ip 192.168.188.89]

Voraussetzung: Image mit USE_USB_CDC_CONSOLE (Env tinyc32s3-eth-smgw-cam) und `SerialLog 4` (per http gesetzt: /cm?cmnd=SerialLog%204).
WICHTIG (30.11.2026, gemessen): das ERSTE Oeffnen des Ports setzt den Chip zurueck (USB-Serial/JTAG-Reset ueber DTR/RTS) -- das Skript wartet das ab.
Befehle gehen NICHT ueber die serielle Eingabe (am Waveshare-Board kommt nichts an), sondern per http (--befehl + --ip).
"""
import argparse, glob, subprocess, sys, time
import serial

a = argparse.ArgumentParser()
a.add_argument("--port"); a.add_argument("--sekunden", type=int, default=60); a.add_argument("--filter", default="")
a.add_argument("--befehl", action="append", default=[]); a.add_argument("--ip")
o = a.parse_args()
port = o.port or (glob.glob("/dev/cu.usbmodem*") or [None])[0]
if not port: sys.exit("kein /dev/cu.usbmodem*-Port gefunden")
s = serial.Serial(); s.port = port; s.baudrate = 115200; s.timeout = 0.2; s.dtr = False; s.rts = False; s.open()
if o.befehl and o.ip:
    cmds = " ; ".join('curl -s -m 10 "http://%s/cm?cmnd=%s" >/dev/null' % (o.ip, c.replace(" ", "%20")) for c in o.befehl)
    subprocess.Popen(["bash", "-c", "sleep 3; " + cmds])
end = time.time() + o.sekunden; buf = b""
while time.time() < end:
    buf += s.read(4000)
    while b"\n" in buf:
        z, buf = buf.split(b"\n", 1); z = z.decode("utf8", "replace").rstrip()
        if z and (not o.filter or o.filter in z): print(z, flush=True)
