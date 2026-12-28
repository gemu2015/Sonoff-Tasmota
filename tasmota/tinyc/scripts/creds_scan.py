#!/usr/bin/python3
"""Scan release binaries for private values from user_config_override.h:
WLAN credentials, the MQTT broker address and the location.
Prints only file names and which kind of secret matched, never the values.

    creds_scan.py <user_config_override.h> <dir or file> ...   -> exit 1 on a hit

Why: the factory images embed the safeboot partition, and post_esp32.py takes it
from variants/tasmota/<chip>-safeboot.bin -- a LOCALLY built safeboot carries the
home WLAN credentials from user_config_override.h. From 1.6.46 to 1.6.68 the
tinyc32-4M-*/tinyc32s3 factory images shipped them (found 27.09.2026).
The location is stored as two int32 (degrees * 1000000): literals on Xtensa and
ESP8266, lui+addi pairs on RISC-V. It only counts when both values are found."""
import gzip, re, struct, sys, pathlib
hdr = pathlib.Path(sys.argv[1]).read_text(errors="replace")
secrets = []
for m in re.finditer(r'#define\s+(STA_SSID\d|STA_PASS\d)\s+"([^"]+)"', hdr):
    if len(m.group(2)) >= 4:
        secrets.append((m.group(1), m.group(2).encode()))
for m in re.finditer(r'^#define\s+MQTT_HOST\s+"([^"]{7,})"', hdr, re.M):
    secrets.append(("MQTT_HOST", m.group(1).encode()))

DEFAULTS = {"48.858360", "2.294442"}      # Tasmota defaults, public
coords = {"LATITUDE": set(), "LONGITUDE": set()}
for m in re.finditer(r'^#define\s+(LATITUDE|LONGITUDE)\s+(-?[\d.]+)', hdr, re.M):
    if m.group(2) not in DEFAULTS:
        coords[m.group(1)].add(int(float(m.group(2)) * 1000000))

def has_int(data, v):
    if struct.pack("<i", v) in data:
        return True
    hi = ((v + 0x800) >> 12) & 0xFFFFF
    lo = v & 0xFFF
    slo = lo - 4096 if lo > 2047 else lo
    for rd in range(1, 32):
        lui = struct.pack("<I", hi << 12 | rd << 7 | 0x37)
        pos = data.find(lui)
        while pos >= 0:
            # the matching addi (or c.addi for small values) follows closely
            for q in range(pos + 4, min(pos + 68, len(data) - 3), 2):
                w = struct.unpack_from("<I", data, q)[0]
                if w & 0x707F == 0x13 and w >> 15 & 31 == rd and w >> 20 == lo:
                    return True
                h = w & 0xFFFF
                if -32 <= slo < 32 and h == (1 | (slo & 31) << 2 | rd << 7 | (slo >> 5 & 1) << 12):
                    return True
            pos = data.find(lui, pos + 1)
    return False

def has_location(data):
    return all(any(has_int(data, v) for v in vs) for vs in coords.values()) if all(coords.values()) else False

print(f"{len(secrets)} private strings and {len(coords['LATITUDE'])} locations to look for")
# arguments after the header: directories (their .bin/.gz) or single files
files = []
for arg in sys.argv[2:]:
    p = pathlib.Path(arg)
    files += sorted(q for q in p.iterdir() if q.is_file() and q.suffix in (".bin", ".gz")) if p.is_dir() else [p]
bad = 0
for f in files:
    if not f.is_file():
        continue
    data = f.read_bytes()
    if f.suffix == ".gz":
        try: data = gzip.decompress(data)
        except Exception: pass
    hits = sorted({k for k, v in secrets if v in data} | ({"LOCATION"} if has_location(data) else set()))
    print(f"{'!! ' + ','.join(hits) if hits else 'sauber':>24}  {f.name}")
    bad += bool(hits)
sys.exit(1 if bad else 0)
