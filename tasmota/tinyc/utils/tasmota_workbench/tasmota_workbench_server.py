#!/usr/bin/env python3
# Tasmota Workbench — a browser-based control surface for ESP / Tasmota
# devices. One dependency-light Python server (pyserial for the serial pane;
# stdlib sockets for everything else) serving an embedded SPA with three tabs:
#
#   • Monitor — a large-scrollback console. Two capture sources, usable at
#       the same time, feeding one shared ring:
#         - Serial : a local USB/serial port (pyserial)
#         - Syslog : a UDP syslog listener; set Tasmota
#                    `LogHost <this-ip>` / `LogPort <port>` / `SysLog 2`;
#                    each line is tagged with the sending device's IP.
#   • Devices — LAN scan of Tasmota devices (CPU / build / partitions / heap),
#               inline rename of DeviceName + Hostname, OTA-flash one or many.
#   • Shares  — Tasmota multicast share-protocol monitor (the `g:` global-
#               variable broadcast on 239.255.255.250:1999): live table of
#               which device emits which global, with clash detection (same
#               name from multiple devices) and CSV export.
#
# Was historically called "Serial Monitor"; the name shifted as the tool
# grew the Devices and Shares panes. Settings/launch-log paths migrated:
# old `~/.serial_monitor.json` is auto-read for backward compat on first run.
#
# Run:  python3 tasmota_workbench_server.py   (opens http://127.0.0.1:8124/)
# or double-click "Tasmota Workbench.app" / "Tasmota Workbench.command".

import os, sys, json, threading, time, socket, subprocess, webbrowser
import tempfile, http.client, base64, shutil, re as _re, struct, html, io, zipfile
import urllib.request, concurrent.futures
from collections import deque, OrderedDict
from http.server import (HTTPServer, ThreadingHTTPServer,
                          BaseHTTPRequestHandler)
from urllib.parse import urlparse, parse_qs

HTTP_PORT  = 8124
# Set by the native launcher of the standalone macOS app (macapp/), which
# carries its own Python runtime with pyserial + esptool inside the bundle.
BUNDLED    = os.environ.get('TASMOTA_WORKBENCH_BUNDLED') == '1'
# Big ring so events do NOT scroll away. ~200k lines ≈ tens of MB RAM;
# override with TASMOTA_WORKBENCH_HISTORY=<lines>.
HISTORY    = int(os.environ.get('TASMOTA_WORKBENCH_HISTORY',
                  os.environ.get('SERIAL_MONITOR_HISTORY', '200000')))
# Remember the last-used port/baud across restarts. New canonical path;
# read the legacy `~/.serial_monitor.json` on first run if present.
SETTINGS        = os.path.expanduser('~/.tasmota_workbench.json')
SETTINGS_LEGACY = os.path.expanduser('~/.serial_monitor.json')

# Tasmota share-protocol multicast (Scripter/TinyC `g:` globals broadcast).
SHARE_MCAST_GRP  = '239.255.255.250'
SHARE_MCAST_PORT = 1999


def _load_settings():
    # Try canonical path first. Fall back to legacy ~/.serial_monitor.json so
    # existing users keep their last-used port/baud after the rename. The
    # legacy file is read-only here; the next _save_settings() writes to the
    # canonical path so subsequent runs use the new file directly.
    for p in (SETTINGS, SETTINGS_LEGACY):
        try:
            with open(p) as f:
                d = json.load(f)
                if isinstance(d, dict):
                    return d
        except Exception:
            continue
    return {}


def _save_settings(**kw):
    try:
        d = _load_settings()
        d.update(kw)
        with open(SETTINGS, 'w') as f:
            json.dump(d, f)
    except Exception:
        pass


_s = _load_settings()
pref_device = str(_s.get('device', ''))
pref_baud   = int(_s.get('baud', 115200))
pref_sport  = int(_s.get('sport', 514))

state_lock  = threading.Lock()
serial_port = None                       # pyserial Serial or None
log_buf     = deque(maxlen=HISTORY)       # dicts: {seq,t,d,x[,h][,src]}
log_seq     = 0                           # monotonic; survives rotation
rx_bytes    = 0
cur_device  = ''
cur_baud    = 0
syslog_sock = None                        # bound UDP socket or None
syslog_port = 0                           # 0 = not listening

fw_lock     = threading.Lock()
fw_path     = None                        # temp file with uploaded .bin
fw_name     = ''
fw_size     = 0
flash_proc  = None                        # running esptool Popen or None
flash_state = {'running': False, 'pct': 0, 'phase': '',
               'ok': None, 'error': '', 'path': ''}


def _run(cmd, timeout=4):
    """subprocess.run wrapper; on Windows suppresses the console flash."""
    kw = {}
    if sys.platform == 'win32':
        kw['creationflags'] = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
    return subprocess.run(cmd, capture_output=True, text=True,
                          timeout=timeout, **kw)


def _open_url(url):
    try:
        if sys.platform == 'darwin':
            subprocess.Popen(['open', url]); return True
        if sys.platform == 'win32':
            os.startfile(url); return True          # noqa: built-in
    except Exception:
        pass
    try:
        return webbrowser.open(url)
    except Exception:
        return False


def _line_hex(raw):
    """Hex view of a raw line, only stored when it contains
    non-printable / non-ASCII bytes (keeps memory ~unchanged for
    plain text logs; pure-ASCII hex is derived client-side)."""
    if any((b < 0x20 and b != 0x09) or b >= 0x7f for b in raw):
        return ' '.join(f'{b:02x}' for b in raw)
    return None


def add_line(direction, text, hexs=None, src=None):
    """direction: 'rx' | 'tx' | 'info' | 'err'. src: optional source
    tag (syslog sender IP) so multi-device logs stay disambiguated."""
    global log_seq
    with state_lock:
        log_seq += 1
        e = {'seq': log_seq, 't': time.strftime('%H:%M:%S'),
             'd': direction, 'x': text}
        if hexs:
            e['h'] = hexs
        if src:
            e['src'] = src
        log_buf.append(e)


def list_ports():
    try:
        from serial.tools import list_ports as lp
        out = []
        for p in lp.comports():
            out.append({'device': p.device,
                        'desc': (p.description or '').strip()})
        # Helpful default ordering: usbserial/usbmodem first.
        out.sort(key=lambda d: (('usb' not in d['device'].lower()),
                                 d['device']))
        return out
    except ImportError:
        return []


def _serial_reader():
    """Accumulate bytes, emit a log line per newline; flush a pending
    partial line after a short idle so promptless output still shows."""
    global rx_bytes, serial_port, cur_device, cur_baud
    buf = bytearray()
    last = time.time()
    while True:
        with state_lock:
            sp = serial_port
        if sp is None:
            buf.clear()
            time.sleep(0.1)
            continue
        try:
            chunk = sp.read(4096)
        except Exception as e:
            # Tear down ONLY if this sp is still the active port. During a
            # reconnect, _open_serial() closes the OLD port (which raises here)
            # then immediately opens a NEW one; calling the global _close_serial()
            # now would clobber that just-opened port -> the reconnect silently
            # "doesn't take" and the user has to click Connect again. So if a swap
            # already happened, just drop our own stale handle and carry on.
            with state_lock:
                active = (serial_port is sp)
                if active:
                    serial_port = None
                    cur_device = ''
                    cur_baud = 0
            try:
                sp.close()
            except Exception:
                pass
            if active:
                add_line('err', f'[serial read error: {e}]')
            continue
        now = time.time()
        if chunk:
            with state_lock:
                rx_bytes += len(chunk)
            buf.extend(chunk)
            while True:
                nl = buf.find(b'\n')
                if nl < 0:
                    break
                raw = bytes(buf[:nl]).rstrip(b'\r')
                del buf[:nl + 1]
                add_line('rx', raw.decode('utf-8', 'replace'),
                         _line_hex(raw))
            last = now
        else:
            # idle: flush a lingering partial line (e.g. a prompt)
            if buf and (now - last) > 0.25:
                pr = bytes(buf)
                add_line('rx', pr.decode('utf-8', 'replace'),
                         _line_hex(pr))
                buf.clear()
            time.sleep(0.02)


def _close_serial(quiet=False):
    global serial_port, cur_device, cur_baud
    with state_lock:
        sp = serial_port
        serial_port = None
        dev = cur_device
        cur_device = ''
        cur_baud = 0
    if sp is not None:
        try:
            sp.close()
        except Exception:
            pass
        if not quiet:
            add_line('info', f'[closed {dev}]')


def _write_serial(text, eol):
    """Send a typed command to the device. eol: 'crlf'|'lf'|'cr'|''."""
    end = {'crlf': '\r\n', 'lf': '\n', 'cr': '\r'}.get(eol, '')
    with state_lock:
        sp = serial_port
    if sp is None:
        return False, 'not connected'
    try:
        sp.write((text + end).encode('utf-8', 'replace'))
        sp.flush()
    except Exception as e:
        return False, str(e)
    add_line('tx', text)
    return True, None


def _open_serial(device, baud):
    global serial_port, cur_device, cur_baud, pref_device, pref_baud
    try:
        import serial as pyserial
    except ImportError:
        return False, 'pyserial not installed (pip3 install pyserial)'
    _close_serial(quiet=True)
    try:
        p = pyserial.Serial(port=device, baudrate=int(baud),
                             bytesize=8, parity='N', stopbits=1,
                             timeout=0.05)
    except Exception as e:
        return False, str(e)
    with state_lock:
        serial_port = p
        cur_device = device
        cur_baud = int(baud)
    pref_device, pref_baud = device, int(baud)
    _save_settings(device=device, baud=int(baud))
    add_line('info', f'[opened {device} @ {baud} baud]')
    return True, None


def _default_ip():
    """The source IP the OS would use to reach the internet — for a
    normal single-LAN host this is THE one to use for `LogHost`."""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(('8.8.8.8', 80))       # no packet sent; picks route
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return '127.0.0.1'


def _iface_map():
    """{iface_or_adapter: [ipv4,...]}. Windows: ipconfig (adapter name
    is already friendly). mac/BSD/Linux: ifconfig, then `ip` fallback.
    Best-effort; empty on failure."""
    import re
    m = {}
    if sys.platform == 'win32':
        try:
            out = _run(['ipconfig']).stdout
            cur = None
            for ln in out.splitlines():
                if ln.strip() and not ln[:1].isspace():
                    cur = re.sub(r'.*adapter\s*', '',
                                 ln.strip().rstrip(':')).strip() \
                          or ln.strip().rstrip(':')
                    m.setdefault(cur, [])
                else:
                    g = re.search(r'IPv4 Address.*?:\s*'
                                  r'([\d.]+)', ln)
                    if cur and g:
                        m[cur].append(g.group(1))
        except Exception:
            pass
        return m
    try:
        out = _run(['ifconfig']).stdout
        cur = None
        for ln in out.splitlines():
            h = re.match(r'^(\w[\w.\-]*):?\s', ln)
            if h and not ln[:1].isspace():
                cur = h.group(1)
                m.setdefault(cur, [])
            ip = re.search(r'\binet (\d+\.\d+\.\d+\.\d+)', ln)
            if cur and ip:
                m[cur].append(ip.group(1))
    except Exception:
        pass
    if not m:
        try:
            out = _run(['ip', '-o', '-4', 'addr']).stdout
            for ln in out.splitlines():
                g = re.match(r'^\d+:\s+(\S+)\s+inet\s+'
                             r'(\d+\.\d+\.\d+\.\d+)', ln)
                if g:
                    m.setdefault(g.group(1), []).append(g.group(2))
        except Exception:
            pass
    return m


def _mac_port_names():
    """macOS: {device: 'Wi-Fi'|'Ethernet'|...} for friendly labels."""
    names = {}
    if sys.platform != 'darwin':
        return names
    try:
        out = _run(['networksetup', '-listallhardwareports']).stdout
        port = None
        for ln in out.splitlines():
            if ln.startswith('Hardware Port:'):
                port = ln.split(':', 1)[1].strip()
            elif ln.startswith('Device:') and port:
                names[ln.split(':', 1)[1].strip()] = port
    except Exception:
        pass
    return names


def _local_ips():
    """LAN IPv4 candidates for Tasmota `LogHost`, collapsed to one
    entry per real interface/subnet and labelled. Default first.
    Returns [{'ip','label','default'}]."""
    default = _default_ip()
    ports = _mac_port_names()
    ifaces = _iface_map()
    out, seen_sub = [], set()

    def add(ip, dev):
        if (ip.startswith('127.') or ip.startswith('169.254.')
                or ip in [o['ip'] for o in out]):
            return
        sub = ip.rsplit('.', 1)[0]
        if sub in seen_sub:                  # collapse aliases/subnet dups
            return
        seen_sub.add(sub)
        label = ports.get(dev) or dev or 'net'
        out.append({'ip': ip, 'label': label,
                    'default': ip == default})

    # Default first, with its interface label if we can find it.
    ddev = next((d for d, ips in ifaces.items() if default in ips), '')
    add(default, ddev)
    for dev, ips in ifaces.items():
        for ip in ips:
            add(ip, dev)
    # Generic fallback (any OS): pull extra subnets from DNS so the
    # list is still useful if ifconfig/ip/ipconfig parsing failed.
    try:
        for ip in socket.gethostbyname_ex(socket.gethostname())[2]:
            add(ip, '')
    except Exception:
        pass
    if not out:                              # last-resort fallback
        out = [{'ip': default, 'label': '', 'default': True}]
    return out


def _syslog_reader(sock):
    """One UDP datagram = one log line. Strip the RFC3164 <PRI> prefix;
    tag with the sender IP so several devices show in one stream."""
    import re
    pri = re.compile(rb'^<\d{1,3}>')
    while True:
        try:
            data, addr = sock.recvfrom(65535)
        except OSError:
            return                       # socket closed by _stop_syslog
        if not data:
            continue
        ip = addr[0]
        for raw in data.replace(b'\r', b'').split(b'\n'):
            if not raw:
                continue
            raw = pri.sub(b'', raw, count=1)
            add_line('rx', raw.decode('utf-8', 'replace'),
                     _line_hex(raw), src=ip)


def _start_syslog(port):
    global syslog_sock, syslog_port
    _stop_syslog(quiet=True)
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        s.bind(('0.0.0.0', int(port)))
    except PermissionError:
        return False, (f'Port {port} needs root (<1024). Use a high '
                       f'port, e.g. 5514, and set Tasmota LogPort 5514.')
    except Exception as e:
        return False, str(e)
    with state_lock:
        syslog_sock = s
        syslog_port = int(port)
    threading.Thread(target=_syslog_reader, args=(s,),
                     daemon=True).start()
    _save_settings(sport=int(port))
    ip = _local_ips()[0]['ip']
    add_line('info', f'[syslog listening on UDP {port} — on the device: '
                     f'Backlog LogHost {ip}; LogPort {port}; SysLog 2]')
    return True, None


def _stop_syslog(quiet=False):
    global syslog_sock, syslog_port
    with state_lock:
        s = syslog_sock
        syslog_sock = None
        p = syslog_port
        syslog_port = 0
    if s is not None:
        try:
            s.close()
        except Exception:
            pass
        if not quiet:
            add_line('info', f'[syslog stopped (was UDP {p})]')


# --------------------- share-protocol monitor ----------------------
# Tasmota's Scripter/TinyC `g:` cross-device global broadcasts (multicast
# 239.255.255.250:1999). One line per global per packet, either
#   name=value          (text)        OR
#   name:<2B little-endian count><count*float32 little-endian>    (binary)
# We bind the multicast group, capture for a user-chosen duration, decode
# every packet, build a per-(source-IP, name) table, detect name clashes
# (same global emitted by >1 IP), then resolve each sender's device name
# via HTTP /cm?cmnd=DeviceName so the table reads device-friendly.

share_state = {
    'scanning': False, 'started': None, 'finished': None,
    'duration': 0, 'progress': 0, 'packets': 0,
    'status': 'idle', 'results': [], 'clashes': [], 'stop_flag': False,
}
share_lock = threading.Lock()


def _share_parse_packet(data):
    """Yield (name, value, ptype) tuples from one UDP datagram."""
    text = data.decode('latin-1')
    for line in text.split('\n'):
        line = line.strip()
        if not line:
            continue
        if line.startswith('=>'):
            line = line[2:]
        eq  = line.find('=')
        col = line.find(':')
        if eq >= 0 and (col < 0 or eq < col):
            yield (line[:eq], line[eq + 1:], 'ascii')
            continue
        if col >= 0:
            name = line[:col]
            idx  = data.find(line.encode('latin-1'))
            raw  = data[idx + col + 1:] if idx >= 0 else b''
            if len(raw) > 4:
                alen = raw[0] | (raw[1] << 8)
                if alen > 0 and len(raw) - 2 == alen * 4:
                    floats = []
                    for i in range(alen):
                        floats.append(struct.unpack('<f', raw[2 + i*4:2 + i*4 + 4])[0])
                    val = '[' + ', '.join(f'{f:.2f}' for f in floats[:8])
                    if alen > 8:
                        val += f', … ({alen} total)'
                    val += ']'
                    yield (name, val, f'bin float[{alen}]')
                    continue
            if len(raw) >= 4:
                f = struct.unpack('<f', raw[:4])[0]
                yield (name, f'{f:.2f}', 'bin float')


def _share_resolve_name(ip):
    """Best-effort DeviceName / Hostname lookup for an IP — short timeout."""
    for cmd in ('DeviceName', 'Status%205'):
        try:
            with _open_ref(f'http://{ip}/cm?cmnd={cmd}',
                           timeout=3) as r:
                d = json.loads(r.read() or b'{}')
                if cmd == 'DeviceName':
                    n = d.get('DeviceName') or ''
                else:
                    n = (d.get('StatusNET') or {}).get('Hostname') or ''
                if n:
                    return n
        except Exception:
            continue
    return ''


def _share_worker(duration):
    sock = None
    try:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM,
                             socket.IPPROTO_UDP)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        if hasattr(socket, 'SO_REUSEPORT'):
            try:
                sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
            except Exception:
                pass
        sock.bind(('', SHARE_MCAST_PORT))
        mreq = struct.pack('4s4s',
                           socket.inet_aton(SHARE_MCAST_GRP),
                           socket.inet_aton('0.0.0.0'))
        sock.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, mreq)
        sock.settimeout(1.0)
    except Exception as e:
        with share_lock:
            share_state.update({'scanning': False, 'status': f'bind failed: {e}',
                                'finished': time.time()})
        if sock:
            try: sock.close()
            except Exception: pass
        return

    seen = OrderedDict()           # (src, name) -> info dict
    start = time.time()
    end   = start + duration
    while True:
        with share_lock:
            stop = share_state['stop_flag']
        if stop or time.time() >= end:
            break
        try:
            data, addr = sock.recvfrom(2048)
        except socket.timeout:
            with share_lock:
                share_state['progress'] = min(100,
                    int((time.time() - start) * 100.0 / max(0.001, duration)))
            continue
        src = addr[0]
        now = time.time()
        for name, val, ptype in _share_parse_packet(data):
            key = (src, name)
            if key in seen:
                seen[key]['value'] = val
                seen[key]['count'] += 1
                seen[key]['last'] = now
            else:
                seen[key] = {'src': src, 'name': name, 'value': val,
                             'type': ptype, 'count': 1,
                             'first': now, 'last': now}
        with share_lock:
            share_state['packets'] += 1
            share_state['progress'] = min(100,
                int((time.time() - start) * 100.0 / max(0.001, duration)))

    try: sock.close()
    except Exception: pass

    # Resolve device names per IP (parallel)
    sender_ips = sorted(set(info['src'] for info in seen.values()),
                        key=lambda ip: tuple(int(p) for p in ip.split('.')))
    names = {}
    if sender_ips:
        with share_lock:
            share_state['status'] = 'resolving device names…'
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            fut = {pool.submit(_share_resolve_name, ip): ip for ip in sender_ips}
            for f in concurrent.futures.as_completed(fut):
                ip = fut[f]
                try: names[ip] = f.result() or ''
                except Exception: names[ip] = ''

    # Detect clashes (same name emitted by >1 IP)
    by_name = {}
    for info in seen.values():
        by_name.setdefault(info['name'], set()).add(info['src'])
    clashes = sorted([{'name': n, 'sources': sorted(s)}
                       for n, s in by_name.items() if len(s) > 1],
                      key=lambda c: c['name'])

    rows = []
    for info in seen.values():
        rows.append({'src': info['src'], 'device': names.get(info['src'], ''),
                     'name': info['name'], 'value': info['value'],
                     'type': info['type'], 'count': info['count'],
                     'last_age': round(time.time() - info['last'], 1)})
    rows.sort(key=lambda r: (r['src'], r['name']))

    with share_lock:
        share_state.update({'scanning': False, 'finished': time.time(),
                            'status': f"done — {len(rows)} entries, "
                                       f"{len(clashes)} clashes",
                            'progress': 100,
                            'results': rows, 'clashes': clashes})


def _share_start(duration):
    duration = max(1, min(int(duration), 600))
    with share_lock:
        if share_state['scanning']:
            return False, 'already scanning'
        share_state.update({'scanning': True, 'started': time.time(),
                            'finished': None, 'duration': duration,
                            'progress': 0, 'packets': 0,
                            'status': f'scanning {duration}s…',
                            'results': [], 'clashes': [],
                            'stop_flag': False})
    threading.Thread(target=_share_worker, args=(duration,),
                     daemon=True).start()
    return True, None


def _share_stop():
    with share_lock:
        if not share_state['scanning']:
            return False
        share_state['stop_flag'] = True
    return True


def _share_csv():
    """Return current results as CSV (utf-8 bytes) — safe to call any time."""
    with share_lock:
        rows = list(share_state['results'])
    out = ['src,device,name,value,type,count,last_age_s']
    for r in rows:
        v = (r['value'] or '').replace('"', '""')
        out.append(f'{r["src"]},{r["device"]},"{r["name"]}","{v}",'
                   f'"{r["type"]}",{r["count"]},{r["last_age"]}')
    return ('\n'.join(out) + '\n').encode('utf-8')


# ----------------- who still sends UDP variables? ------------------
# Same rules as examples/device_scanner.tc: a listener on the share multicast
# group notes when each device was last heard, so a device that has gone MUTE
# (its access point swallows multicast, although HTTP still works) can be told
# from one that never sends. It runs as long as the Workbench runs. "Has sent
# before" and the learned pauses survive a restart (UDP_FILE), otherwise a
# device that fell silent while the app was closed would look like a non-sender.
UDP_FILE   = os.path.expanduser('~/.tasmota_workbench_udp.json')
UDP_QUIET  = 600               # s without a packet until "mute" (shortest limit)
UDP_FORGET = 30 * 86400        # drop senders not heard for this long
UDP_REJOIN = 60                # s of total silence before the group is re-joined
                               # and this computer, not the devices, is called deaf
udp_lock   = threading.Lock()
udp_seen   = {}                # ip -> {'last': epoch, 'gaps': [longest, second] s}
udp_t0     = None              # epoch when uninterrupted listening began
udp_heard  = 0                 # epoch of the last packet from anybody
udp_error  = ''


def _udp_load():
    try:
        with open(UDP_FILE) as f:
            d = json.load(f)
        now = time.time()
        with udp_lock:
            for ip, e in d.items():
                last = min(float(e['last']), now)
                if now - last < UDP_FORGET:
                    g = [float(x) for x in e.get('gaps', [])][:2]
                    udp_seen[ip] = {'last': last, 'gaps': (g + [0, 0])[:2]}
    except Exception:
        pass


def _udp_save():
    with udp_lock:
        d = {ip: {'last': round(e['last']), 'gaps': [round(g) for g in e['gaps']]}
             for ip, e in udp_seen.items()
             if time.time() - e['last'] < UDP_FORGET}
    try:
        tmp = UDP_FILE + '.tmp'
        with open(tmp, 'w') as f:
            json.dump(d, f)
        os.replace(tmp, UDP_FILE)
    except Exception:
        pass


def _udp_note(ip, now):
    """One share packet from `ip`. A pause only counts when we listened through
    all of it; the SECOND longest sets the limit, so one outage does not."""
    with udp_lock:
        e = udp_seen.setdefault(ip, {'last': 0, 'gaps': [0, 0]})
        gap = now - e['last']
        if udp_t0 is not None and e['last'] >= udp_t0 and gap >= UDP_QUIET:
            e['gaps'] = sorted(e['gaps'] + [gap], reverse=True)[:2]
        e['last'] = now


def _udp_deaf(now):
    """Nobody at all heard for UDP_REJOIN s: multicast does not reach THIS
    computer (seen 26.12.2026: the Mac heard nothing while the scanner on an
    ESP32 heard 17 senders). That says nothing about any single device."""
    return udp_t0 is not None and now - max(udp_heard, udp_t0) > UDP_REJOIN


def _udp_state(ip, now=None):
    """{'s': 'ok' | 'mute' | 'wait' | 'none' | 'deaf', 'age': s since last
    packet, 'limit': s}. 'wait' = not listening long enough to tell."""
    now = now or time.time()
    if _udp_deaf(now):
        with udp_lock:
            e = udp_seen.get(ip)
        return {'s': 'deaf', 'age': round(max(0, now - e['last'])) if e else None,
                'limit': UDP_QUIET}
    with udp_lock:
        e = udp_seen.get(ip)
        lim = max(UDP_QUIET, 3 * e['gaps'][1]) if e else UDP_QUIET
        early = udp_t0 is None or now - udp_t0 < lim
        if e is None:
            return {'s': 'wait' if early else 'none', 'age': None, 'limit': lim}
        age = max(0, now - e['last'])
        s = 'ok' if age < lim else ('wait' if early else 'mute')
        return {'s': s, 'age': round(age), 'limit': round(lim)}


def _udp_open():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
    try:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        if hasattr(socket, 'SO_REUSEPORT'):
            try:
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
            except OSError:
                pass
        s.bind(('', SHARE_MCAST_PORT))
        s.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
                     struct.pack('4s4s', socket.inet_aton(SHARE_MCAST_GRP),
                                 socket.inet_aton('0.0.0.0')))
        s.settimeout(1.0)
        return s
    except Exception:
        s.close()
        raise


def _udp_listener():
    global udp_t0, udp_error, udp_heard
    _udp_load()
    sock, opened, saved = None, 0, time.time()
    tick = time.time()
    while True:
        now = time.time()
        if now - tick > 30 or now < tick - 5:   # computer slept / clock was set:
            with udp_lock:                      # we heard nothing meanwhile
                udp_t0 = None
            if sock:
                sock.close()
                sock = None
        tick = now
        if sock and now - max(udp_heard, opened) > UDP_REJOIN:
            sock.close()                        # network changed? join again
            sock = None
        if sock is None:
            try:
                sock = _udp_open()
                opened, udp_error = now, ''
                with udp_lock:
                    if udp_t0 is None:
                        udp_t0 = now
            except Exception as e:
                udp_error = str(e)
                with udp_lock:
                    udp_t0 = None
                time.sleep(10)
                continue
        if now - saved > 60:
            saved = now
            _udp_save()
        try:
            data, addr = sock.recvfrom(2048)
        except socket.timeout:
            continue
        except OSError:
            sock.close()
            sock = None
            time.sleep(1)
            continue
        if data[:2] == b'=>':
            now = time.time()
            if _udp_deaf(now):                  # hearing again: the silence was
                with udp_lock:                  # ours, so start the clock anew
                    udp_t0 = now
            udp_heard = now
            _udp_note(addr[0], now)


# ------------------------ access point names -----------------------
# Key = last three BSSID bytes ("248CEF"), as in /aps.txt of device_scanner.tc.
def _ap_key(bssid):
    k = _re.sub(r'[^0-9A-F]', '', str(bssid or '').upper())
    return k[-6:] if len(k) == 12 and k != '0' * 12 else ''


def _ap_names():
    d = _load_settings().get('aps')
    return d if isinstance(d, dict) else {}


def _ap_rename(key, name):
    key = str(key or '').upper()
    if not _re.match(r'^[0-9A-F]{6}$', key):
        return False
    d = dict(_ap_names())
    name = str(name or '').strip()[:30]
    if name:
        d[key] = name
    else:
        d.pop(key, None)                        # empty = show the bytes again
    _save_settings(aps=d)
    return True


def _scan_live():
    """The parts of the grid that change without a rescan: AP names, UDP state."""
    with scan_lock:
        ips = [d['ip'] for d in scan_state['devices'] if d.get('ip')]
    now = time.time()
    with udp_lock:
        t0 = udp_t0
    return {'aps': _ap_names(), 'udp': {ip: _udp_state(ip, now) for ip in ips},
            'listening': round(now - t0) if t0 else None,
            'deaf': _udp_deaf(now), 'error': udp_error}


def _xlsx_bytes(headers, rows, sheet='Sheet1'):
    """Minimal single-sheet .xlsx (utf-8) using only the stdlib (zipfile) — no
    openpyxl/xlsxwriter to bundle into the .app. int/float -> numeric cells,
    bool -> ja/nein, everything else -> inline string. Opens in Excel/Numbers."""
    def _e(s):
        return (str(s).replace('&', '&amp;').replace('<', '&lt;')
                .replace('>', '&gt;').replace('"', '&quot;'))
    def _colref(n):
        s = ''; n += 1
        while n:
            n, r = divmod(n - 1, 26); s = chr(65 + r) + s
        return s
    def _cell(ci, ri, val):
        ref = _colref(ci) + str(ri)
        if isinstance(val, bool):
            val = 'ja' if val else 'nein'
        if isinstance(val, (int, float)):
            return '<c r="%s"><v>%s</v></c>' % (ref, val)
        return ('<c r="%s" t="inlineStr"><is><t xml:space="preserve">%s</t></is></c>'
                % (ref, _e('' if val is None else val)))
    body = []
    for ri, row in enumerate([headers] + rows, 1):
        body.append('<row r="%d">%s</row>'
                    % (ri, ''.join(_cell(ci, ri, v) for ci, v in enumerate(row))))
    sheet_xml = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
        '<sheetData>%s</sheetData></worksheet>' % ''.join(body))
    ct = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="xml" ContentType="application/xml"/>'
        '<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>'
        '<Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
        '</Types>')
    rels = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>'
        '</Relationships>')
    wb = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
        'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
        '<sheets><sheet name="%s" sheetId="1" r:id="rId1"/></sheets></workbook>' % _e(sheet)[:31])
    wbrels = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>'
        '</Relationships>')
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml', ct)
        z.writestr('_rels/.rels', rels)
        z.writestr('xl/workbook.xml', wb)
        z.writestr('xl/_rels/workbook.xml.rels', wbrels)
        z.writestr('xl/worksheets/sheet1.xml', sheet_xml)
    return buf.getvalue()


def _scan_xlsx():
    """The complete device-scan matrix as .xlsx bytes — every column the Devices
    grid shows, with the sensor/output/partition cells flattened to text."""
    with scan_lock:
        devs = list(scan_state['devices'])
    headers = ['IP', 'Name', 'Hostname', 'AP', 'UDP', 'CPU', 'MHz', 'Tasmota', 'Core',
               'Scripter', 'TinyC', 'TinyC Ver', 'Berry', 'Flash', 'Free', 'Heap KB',
               'Frag %', 'MaxBlk KB', 'Slots', 'PSRAM KB', 'PSRAM free KB', 'Uptime',
               'Sensors', 'Outputs', 'Partitions', 'MAC',
               'BSSID', 'RSSI %']
    aps = _ap_names()
    udp_txt = {'ok': 'ok', 'mute': 'stumm', 'wait': '?', 'deaf': '?', 'none': '-'}
    def _cap(v):
        return 'yes' if v is True else ('no' if v is False else '?')
    def _sens(d):
        out = []
        for s in (d.get('sensors') or []):
            u = (' ' + str(s['unit'])) if s.get('unit') else ''
            out.append('%s=%s%s' % (s.get('filter', ''), s.get('value', ''), u))
        return '; '.join(out)
    def _acts(d):
        out = []
        for a in (d.get('actuators') or []):
            out.append('%s=%s (%s)' % (a.get('filter', ''), a.get('state', ''), a.get('type', '')))
        return '; '.join(out)
    def _parts(d):
        out = []
        for p in (d.get('parts') or []):
            kb = p.get('kb'); u = (' %d%%' % p['used']) if p.get('used') is not None else ''
            out.append('%s %s%s' % (p.get('name', ''),
                       ('%s KB' % kb) if kb is not None else '', u))
        return '; '.join(out)
    def _n(v):
        return v if isinstance(v, (int, float)) and not isinstance(v, bool) else (v or '')
    rows = []
    for d in devs:
        rows.append([
            d.get('ip', ''), d.get('name', ''), d.get('host', ''),
            aps.get(d.get('ap'), d.get('ap') or ''),
            udp_txt[_udp_state(d.get('ip', ''))['s']],
            d.get('hardware', ''), _n(d.get('cpufreq')), d.get('version', ''),
            d.get('core', ''),
            _cap(d.get('scripter')), _cap(d.get('tinyc')), d.get('tcver') or '', _cap(d.get('berry')),
            d.get('flash', ''), d.get('free', ''), _n(d.get('heap')),
            _n(d.get('frag')),
            _n(round(d['heap'] * (100 - d['frag']) / 100)     # MaxBlk KB = heap*(100-frag)/100
               if isinstance(d.get('heap'), (int, float)) and isinstance(d.get('frag'), (int, float)) else None),
            _n(d.get('slots')),
            _n(d.get('psrmax')), _n(d.get('psrfree')), d.get('uptime', ''),
            _sens(d), _acts(d), _parts(d), d.get('mac', ''),
            d.get('bssid') or '', _n(d.get('rssi')),
        ])
    return _xlsx_bytes(headers, rows, 'Tasmota Devices')


# ----------------------------- flasher ------------------------------
# Serial flashing via esptool (use-if-present); OTA via Tasmota's
# HTTP /u2 web-updater. Output streams into the same big-history log.

# Isolated esptool venv (PEP 668 / "externally-managed" safe — never
# touches system Python; created on user request for non-developers).
# Rename-aware: if the legacy ~/.serial_monitor_venv exists (the tool was
# previously called Serial Monitor), keep using it — no point forcing a
# 10-30 s re-install. New installs land in ~/.tasmota_workbench_venv.
ESPVENV_LEGACY = os.path.expanduser('~/.serial_monitor_venv')
ESPVENV = (ESPVENV_LEGACY if os.path.isdir(ESPVENV_LEGACY)
           else os.path.expanduser('~/.tasmota_workbench_venv'))
_esptool_cache = None                         # None | False | python-exe
install_state = {'running': False, 'ok': None, 'error': ''}


def _venv_py():
    p = os.path.join(
        ESPVENV, 'Scripts' if sys.platform == 'win32' else 'bin',
        'python.exe' if sys.platform == 'win32' else 'python3')
    return p if os.path.isfile(p) else None


def _have_esptool(refresh=False):
    """Resolve the python interpreter that can run esptool. Cached
    (runs on every /api/poll). Prefers the isolated venv, else a
    system/PATH esptool. Returns the python path (truthy) or False."""
    global _esptool_cache
    if refresh:
        _esptool_cache = None
    if _esptool_cache is None and BUNDLED:
        # Standalone macOS app: esptool ships inside the bundle, next to the
        # interpreter running this file -- never reach for a venv or PATH.
        try:
            import esptool           # noqa: F401
            _esptool_cache = sys.executable
        except Exception:
            _esptool_cache = False
    if _esptool_cache is None:
        vp = _venv_py()
        if vp:
            try:
                if subprocess.run([vp, '-m', 'esptool', 'version'],
                                  capture_output=True,
                                  timeout=15).returncode == 0:
                    _esptool_cache = vp
            except Exception:
                pass
        if _esptool_cache is None:
            if shutil.which('esptool') or shutil.which('esptool.py'):
                _esptool_cache = sys.executable
            else:
                try:
                    import esptool           # noqa: F401
                    _esptool_cache = sys.executable
                except Exception:
                    _esptool_cache = False
    return _esptool_cache


def _install_esptool():
    """Create the isolated venv at ESPVENV and pip-install esptool into it.
    venv sidesteps PEP 668 'externally-managed-environment' and keeps
    the system Python pristine. Output streams to the console log."""
    if install_state['running']:
        return
    install_state.update(running=True, ok=None, error='')
    _flog(f'installing esptool into an isolated venv '
          f'({ESPVENV.replace(os.path.expanduser("~"), "~")}) '
          f'— one-time, ~10-30s …')
    try:
        if not _venv_py():
            r = subprocess.run([sys.executable, '-m', 'venv', ESPVENV],
                               capture_output=True, text=True,
                               timeout=120)
            if r.returncode != 0:
                raise RuntimeError('venv create: '
                                   + (r.stderr or r.stdout)[:300])
        vp = _venv_py()
        if not vp:
            raise RuntimeError('venv python missing after create')
        for args, fatal in (
                ([vp, '-m', 'pip', '-q', 'install', '--upgrade',
                  'pip'], False),
                ([vp, '-m', 'pip', 'install', 'esptool'], True)):
            _flog('$ ' + ' '.join(args[1:]))
            p = subprocess.Popen(args, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True,
                                  bufsize=1)
            for ln in p.stdout:
                ln = ln.rstrip()
                if ln:
                    _flog(ln)
            if p.wait() != 0 and fatal:
                raise RuntimeError('pip install esptool failed')
        if _have_esptool(refresh=True):
            install_state.update(running=False, ok=True)
            _flog('esptool installed ✓ — serial flashing is ready')
        else:
            raise RuntimeError('esptool still not found after install')
    except Exception as e:
        install_state.update(running=False, ok=False, error=str(e))
        _flog('esptool install failed: ' + str(e), err=True)


def _flash_set(**kw):
    with fw_lock:
        flash_state.update(kw)


def _flog(line, err=False):
    add_line('err' if err else 'info', '[flash] ' + line)


def _multipart_first_file(raw, ctype):
    """Minimal multipart/form-data parser (cgi was removed in 3.13):
    return (filename, filebytes) of the first file part, or (None,b'')."""
    m = _re.search(r'boundary=(?:"([^"]+)"|([^;]+))', ctype or '')
    if not m:
        return None, b''
    bnd = ('--' + (m.group(1) or m.group(2)).strip()).encode()
    for part in raw.split(bnd):
        if b'\r\n\r\n' not in part:
            continue
        head, _, data = part.partition(b'\r\n\r\n')
        if b'filename=' not in head:
            continue
        fn = _re.search(rb'filename="([^"]*)"', head)
        return ((fn.group(1).decode('utf-8', 'replace') if fn else 'fw'),
                data[:-2] if data.endswith(b'\r\n') else data)
    return None, b''


def _classify_fw(blob):
    """Inspect an ESP firmware image and pick the serial-flash offset
    automatically (like ESP_Flasher — no manual offset needed).

    - ESP image magic is 0xE9.
    - A *factory*/merged image has the partition-table signature
      0xAA50 at file offset 0x8000  -> flash whole thing at 0x0.
    - ESP8266 images are whole-image too -> 0x0.
    - An ESP32 *app-only* image (extended header carries a known
      chip_id, no table at 0x8000) cannot be serial-flashed at a
      fixed offset (its app-partition offset lives in the device's
      partition table) -> tell the user to use the .factory.bin / OTA.
    Returns {'kind','offset'|None,'note'}."""
    if not blob or blob[0] != 0xE9:
        return {'kind': 'unknown', 'offset': None,
                'note': 'not an ESP image (no 0xE9 magic)'}
    if len(blob) > 0x8002 and blob[0x8000:0x8002] == b'\xaa\x50':
        return {'kind': 'factory', 'offset': '0x0',
                'note': 'factory/merged image (bootloader + partition '
                        'table + app) → 0x0'}
    # ESP32 app-image extended header: chip_id at bytes 12-13 (LE).
    esp32_ids = {0, 2, 4, 5, 6, 9, 12, 13, 16, 18, 20, 23}
    cid = int.from_bytes(blob[12:14], 'little') if len(blob) > 14 \
        else -1
    if cid in esp32_ids:
        names = {0: 'ESP32', 2: 'ESP32-S2', 5: 'ESP32-C3',
                 9: 'ESP32-S3', 12: 'ESP32-C2', 13: 'ESP32-C6',
                 16: 'ESP32-H2', 18: 'ESP32-P4'}
        return {'kind': 'esp32-app', 'offset': None,
                'note': '%s APP-only image — NOT serial-flashable at '
                        'a fixed offset. Use the *.factory.bin for '
                        'serial, or OTA this image.'
                        % names.get(cid, 'ESP32')}
    return {'kind': 'esp8266', 'offset': '0x0',
            'note': 'whole-image (ESP8266) → 0x0'}


def _flash_claim():
    # Atomic check-and-claim: set running=True in the SAME locked region that
    # tests it, so two near-simultaneous POSTs can't both pass the guard and
    # launch two flashers on the same port/file (which stomped flash_proc and
    # could half-write / brick a device). Call AFTER validating port/host so an
    # input-error path never leaves running stuck True. The worker clears
    # running in its finally.
    if not fw_path or not os.path.isfile(fw_path):
        return 'no firmware uploaded'
    with fw_lock:
        if flash_state['running']:
            return 'a flash job is already running'
        flash_state['running'] = True   # claim
    return None


def _esptool_pct(ln):
    """Parse a progress % from an esptool output line. esptool 5.x prints
    'NN.N% 12288/1048576 bytes' — the byte counts are exact, so use them; else
    fall back to the float percent. (The old r'(\\d+)\\s*%' grabbed the FRACTIONAL
    digit of 'NN.N%' — e.g. '12.3%'->3, '100.0%'->0 — so the progress bar bounced
    0-9 the whole read and looked like it kept restarting.)"""
    m = _re.search(r'(\d+)\s*/\s*(\d+)\s*bytes', ln)
    if m and int(m.group(2)):
        return min(100, int(m.group(1)) * 100 // int(m.group(2)))
    m = _re.search(r'(\d+(?:\.\d+)?)\s*%', ln)
    if m:
        return min(100, int(float(m.group(1))))
    return None


def _flash_serial(port, baud, offset, erase, nostub=False):
    global flash_proc
    pybin = _have_esptool()
    if not pybin:
        _flash_set(running=False, ok=False,
                   error='esptool not found')
        _flog('esptool not found — click "Install esptool" in the '
              'Flash panel, or use OTA (no esptool needed).', err=True)
        return
    _close_serial(quiet=True)                 # esptool needs the port
    _flash_set(running=True, pct=0, ok=None, error='', phase='serial')
    baud = int(baud)
    if nostub and baud > 115200:
        # The ROM loader can't reliably do the high-baud switch
        # (-> "0105: format of received message invalid" at seq 0).
        # Pin it to 115200 — slower but it actually completes.
        _flog(f'no-stub: capping baud {baud} -> 115200 for ROM '
              f'loader reliability')
        baud = 115200
    base = [pybin, '-u', '-m', 'esptool',
            '--chip', 'auto', '--port', port, '--baud', str(baud)]
    if nostub:                                # ROM loader, skips the
        base += ['--no-stub']                 # RAM-stub upload step
    steps = []
    if erase:
        steps.append(('erase', base + ['erase_flash']))
    steps.append(('write', base + ['--before', 'default_reset',
                  '--after', 'hard_reset', 'write_flash',
                  '--flash_size', 'keep', str(offset), fw_path]))
    try:
        for phase, cmd in steps:
            _flash_set(phase=phase)
            _flog(f'{phase}: ' + ' '.join(cmd[3:]))
            p = subprocess.Popen(cmd, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True,
                                  bufsize=1)
            with fw_lock:
                flash_proc = p
            tail = ''
            for ln in p.stdout:
                ln = ln.rstrip('\r\n')
                if ln:
                    _flog(ln)
                    tail += ln + '\n'
                pct = _esptool_pct(ln)
                if pct is not None:
                    _flash_set(pct=pct)
            rc = p.wait()
            with fw_lock:
                flash_proc = None
            if rc != 0:
                # esptool's RAM stub upload is broken on some
                # chip/port/esptool combos ("Failed to write to
                # target RAM ... Checksum error"). The ROM loader
                # (--no-stub) works — retry automatically once.
                if (not nostub and _re.search(
                        r'write to target RAM|Checksum error|'
                        r'stub', tail, _re.I)):
                    _flog('stub upload failed — retrying with '
                          '--no-stub (ROM loader, slower). If this '
                          'also fails, use the ESP32-S3 "USB '
                          'JTAG/serial debug unit" port instead of a '
                          'UART bridge.')
                    return _flash_serial(port, baud, offset, erase,
                                         nostub=True)
                _flash_set(running=False, ok=False,
                           error=f'{phase} exited {rc}')
                _flog(f'FAILED ({phase} exit {rc})', err=True)
                return
        _flash_set(running=False, ok=True, pct=100, phase='done')
        _flog('serial flash OK — device reset'
              + (' (no-stub)' if nostub else ''))
    except Exception as e:
        with fw_lock:
            flash_proc = None
        _flash_set(running=False, ok=False, error=str(e))
        _flog('ERROR ' + str(e), err=True)


def _flash_claim_busy():
    # Atomic claim for a no-input flash job (read_flash backup): only checks the
    # busy flag, NOT fw_path — reading needs no uploaded firmware. Mirrors
    # _flash_claim's locked check-and-set so two reads can't both launch on the
    # same port. The worker clears running in its finally/error paths.
    with fw_lock:
        if flash_state['running']:
            return 'a flash job is already running'
        flash_state['running'] = True   # claim
    return None


def _flash_read(port, baud, nostub=False):
    """Read the device's ENTIRE flash to a timestamped .bin backup, the inverse
    of _flash_serial. Uses `esptool read_flash 0 ALL <dest>` (size auto-detected
    from the chip). Streams progress into the same flash_state/log as a write.
    The dump lands in ~/Tasmota_Workbench_Backups/ (same root as the config
    backups) and is revealed in Finder on success. Like the write path it
    auto-retries once with the ROM loader (--no-stub) if the RAM stub upload
    fails (the S3/C3 'Failed to write to target RAM / Checksum error' case)."""
    global flash_proc
    pybin = _have_esptool()
    if not pybin:
        _flash_set(running=False, ok=False, error='esptool not found')
        _flog('esptool not found — click "Install esptool" in the Flash panel '
              '(reading the flash needs esptool too).', err=True)
        return
    base = os.path.expanduser('~/Tasmota_Workbench_Backups')
    try:
        os.makedirs(base, exist_ok=True)
    except Exception as e:
        _flash_set(running=False, ok=False, error=str(e))
        _flog('cannot create backup folder %s: %s' % (base, e), err=True)
        return
    dest = os.path.join(base, time.strftime('flashdump-%Y%m%d-%H%M%S.bin'))
    _close_serial(quiet=True)                 # esptool needs the port
    _flash_set(running=True, pct=0, ok=None, error='', phase='read', path='')
    baud = int(baud)
    if nostub and baud > 115200:
        # ROM loader can't do the high-baud switch reliably (see _flash_serial).
        _flog(f'no-stub: capping baud {baud} -> 115200 for ROM loader '
              f'reliability')
        baud = 115200
    cmd = [pybin, '-u', '-m', 'esptool',
           '--chip', 'auto', '--port', port, '--baud', str(baud)]
    if nostub:
        cmd += ['--no-stub']
    cmd += ['read_flash', '0', 'ALL', dest]   # ALL = whole chip, size detected
    try:
        _flog('read: ' + ' '.join(cmd[3:]))
        p = subprocess.Popen(cmd, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, text=True, bufsize=1)
        with fw_lock:
            flash_proc = p
        tail = ''
        last_log_pct = -1
        for ln in p.stdout:
            ln = ln.rstrip('\r\n')
            if not ln:
                continue
            pct = _esptool_pct(ln)
            if pct is not None:
                _flash_set(pct=pct)
                # a 16 MB read emits ~4096 progress lines — log only every ~10%
                # so we don't flood the console or contend on the state lock.
                if pct >= last_log_pct + 10 or pct == 100:
                    _flog(ln)
                    last_log_pct = pct
            else:
                _flog(ln)
                tail += ln + '\n'      # only non-progress lines feed error-detect
        rc = p.wait()
        with fw_lock:
            flash_proc = None
        if rc != 0:
            # Retry with the ROM loader ONLY on a genuine stub-upload failure —
            # NOT on the normal "Stub flasher running." line (don't match bare
            # 'stub', or every failed read would needlessly re-run at 115200).
            if (not nostub and _re.search(
                    r'Failed to write to target RAM|Checksum error|'
                    r'Invalid head of packet', tail, _re.I)):
                _flog('stub upload failed — retrying read with --no-stub '
                      '(ROM loader, slower).')
                return _flash_read(port, baud, nostub=True)
            # A partial/zero-byte dump is useless — don't leave it lying around.
            try:
                if os.path.isfile(dest) and os.path.getsize(dest) == 0:
                    os.remove(dest)
            except Exception:
                pass
            _flash_set(running=False, ok=False, error=f'read exited {rc}')
            _flog(f'FAILED (read exit {rc})', err=True)
            return
        try:
            sz = os.path.getsize(dest)
        except Exception:
            sz = 0
        _flash_set(running=False, ok=True, pct=100, phase='done', path=dest)
        _flog('flash backup OK -> %s (%s bytes)' % (dest, f'{sz:,}'))
        if sys.platform == 'darwin':           # reveal the .bin in Finder
            try:
                subprocess.Popen(['open', '-R', dest])
            except Exception:
                pass
    except Exception as e:
        with fw_lock:
            flash_proc = None
        _flash_set(running=False, ok=False, error=str(e))
        _flog('ERROR ' + str(e), err=True)


def _pick_local_ip(dev_ip):
    """Our LAN IP on the device's /24 (so the device can fetch the
    firmware back from us), else the default route IP."""
    sub = dev_ip.rsplit('.', 1)[0] + '.'
    for e in _local_ips():
        if e['ip'].startswith(sub):
            return e['ip']
    return _default_ip()


def _cm(host, port, cmnd, user, password, timeout=8, maxbytes=4000):
    """Tasmota /cm command → (status, text). Auth via user/password
    query params (Tasmota's scheme when WebPassword is set). maxbytes caps the
    read; bump it for big replies like UfsList on a full directory (the default
    4000 truncates → unparseable JSON, same gotcha as /tc_api's slots array)."""
    import urllib.parse
    q = 'cmnd=' + urllib.parse.quote(cmnd)
    if password:
        q = ('user=%s&password=%s&'
             % (urllib.parse.quote(user or 'admin'),
                urllib.parse.quote(password))) + q
    try:
        r = _open_ref('http://%s:%d/cm?%s' % (host, port, q),
                      timeout=timeout)
        return r.status, r.read(maxbytes).decode('utf-8', 'replace')
    except urllib.error.HTTPError as e:
        return e.code, ''
    except Exception as e:
        return 0, str(e)


def _get_template(host, user, pw):
    """Read a device's Template (the {"NAME":...} object) + active Module number
    so it can be cloned onto another device. Returns
    {ok, template(obj), module(int)} or {ok:False, locked/error}."""
    dport = 80
    if ':' in host:
        host, p = host.split(':', 1)
        dport = int(p)
    st, txt = _cm(host, dport, 'Template', user, pw, timeout=8)
    if st == 401:
        return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
    if st != 200:
        return {'ok': False, 'error': 'Template /cm returned %s' % st}
    try:
        tpl = json.loads(txt)                 # the reply IS the template object
    except Exception:
        return {'ok': False, 'error': 'unparseable Template reply'}
    module = 0                                # 0 = "use the user Template"
    st2, txt2 = _cm(host, dport, 'Module', user, pw, timeout=6)
    if st2 == 200:
        try:
            m = json.loads(txt2).get('Module', {})
            if isinstance(m, dict) and m:
                module = int(next(iter(m.keys())))
        except Exception:
            pass
    return {'ok': True, 'template': tpl, 'module': module}


def _split_host_port(host):
    """'1.2.3.4' or '1.2.3.4:8080' → (host, port)."""
    dport = 80
    if ':' in host:
        host, p = host.split(':', 1)
        try:
            dport = int(p)
        except ValueError:
            dport = 80
    return host, dport


def _auth_url(base, user, pw, sep='?'):
    """Append Tasmota web-auth query params (?user=&password=) to a page URL
    (works for /dl, /s10, /exs — Tasmota's WebAuthenticate honours them)."""
    if not pw:
        return base
    import urllib.parse
    return base + '%suser=%s&password=%s' % (
        sep, urllib.parse.quote(user or 'admin'), urllib.parse.quote(pw))


def _dl_dump(host, user, pw, timeout=15):
    """Download the device config dump (GET /dl → the binary Settings .dmp,
    same as Tobias's tasdump2file). Returns {ok, b64, size} or {ok:False,...}."""
    host, dport = _split_host_port(host)
    url = _auth_url('http://%s:%d/dl' % (host, dport), user, pw)
    try:
        r = _NOPROXY.open(url, timeout=timeout)
        data = r.read()
    except urllib.error.HTTPError as e:
        if e.code == 401:
            return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
        return {'ok': False, 'error': 'HTTP %s' % e.code}
    except Exception as e:
        return {'ok': False, 'error': str(e)}
    if not data:
        return {'ok': False, 'error': 'empty /dl response'}
    # An auth-failure or no-config build serves an HTML page, not a binary dump.
    head = data[:200].lower()
    if data[:5] == b'<!DOC' or b'<html' in head or b'<form' in head:
        return {'ok': False, 'error': 'login required (set WebPassword in the Flash bar)'}
    return {'ok': True, 'b64': base64.b64encode(data).decode('ascii'),
            'size': len(data)}


def _safe_name(s):
    """Filesystem-safe device name: keep alnum (incl. umlauts) + space . _ - ( ),
    everything else → '_'. Trimmed, no leading/trailing dot, capped at 64."""
    s = ''.join(c if (c.isalnum() or c in ' ._-()') else '_' for c in (s or ''))
    return s.strip().strip('.')[:64]


def _backup_all(devices, user, pw):
    """Fleet config backup: pull every device's /dl dump and write each to
    ~/Tasmota_Workbench_Backups/<timestamp>/<name>.dmp (in parallel). `devices`
    is a list of {ip,name} (or bare IP strings). Falls back to the IP when a
    device has no name, and disambiguates name collisions with the IP. Returns
    {ok, folder, saved:[{ip,file,size}], failed:[{ip,error}]}."""
    base = os.path.expanduser('~/Tasmota_Workbench_Backups')
    folder = os.path.join(base, time.strftime('%Y-%m-%d_%H%M%S'))
    try:
        os.makedirs(folder, exist_ok=True)
    except Exception as e:
        return {'ok': False, 'error': 'cannot create %s: %s' % (folder, e)}

    # Assign filenames up front (single-threaded → no race on the dedup set).
    used = set()
    plan = []
    for d in devices:
        ip = str((d.get('ip') if isinstance(d, dict) else d) or '').strip()
        if not ip:
            continue
        name = (d.get('name') if isinstance(d, dict) else '') or ''
        ip4 = ip.replace(':', '_').replace('.', '_')
        stem = _safe_name(name) or ip4
        cand = stem
        if cand.lower() in used:
            cand = stem + '_' + ip4            # same name → disambiguate with IP
        n = 2
        while cand.lower() in used:
            cand = stem + '_' + str(n)
            n += 1
        used.add(cand.lower())
        plan.append((ip, cand + '.dmp'))

    def one(item):
        ip, fn = item
        res = _dl_dump(ip, user, pw)
        if not res.get('ok'):
            return {'ip': ip, 'ok': False,
                    'error': 'WebPassword' if res.get('locked')
                             else res.get('error', '?')}
        try:
            data = base64.b64decode(res['b64'])
            with open(os.path.join(folder, fn), 'wb') as f:
                f.write(data)
            return {'ip': ip, 'ok': True, 'size': len(data), 'file': fn}
        except Exception as e:
            return {'ip': ip, 'ok': False, 'error': str(e)}

    results = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        for r in ex.map(one, plan):
            results.append(r)
    return {'ok': True, 'folder': folder,
            'saved': [r for r in results if r['ok']],
            'failed': [r for r in results if not r['ok']]}


def _get_setoptions(host, user, pw, hi=146):
    """Read SetOption0..hi into a 'SetOptionN value' text block (Tobias's
    tasgetoptions). ~147 /cm calls — slow but it's a manual action."""
    host, dport = _split_host_port(host)
    lines = []
    for i in range(0, hi + 1):
        st, txt = _cm(host, dport, 'SetOption%d' % i, user, pw, timeout=4)
        if st == 401:
            return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
        if st != 200:
            continue
        try:
            j = json.loads(txt)
        except Exception:
            continue
        key = 'SetOption%d' % i
        if key in j:
            val = j[key]
            lines.append('%s %s' % (key, val))
    if not lines:
        return {'ok': False, 'error': 'no SetOptions read'}
    return {'ok': True, 'text': '\n'.join(lines), 'count': len(lines)}


def _apply_setoptions(host, user, pw, text):
    """Apply a SetOptions dump as batched Backlogs. Mirrors Tobias's
    tassetoptions safety: batches of 10, skips the critical
    SetOption15/19/55, and defers SetOption3 to the very end."""
    host, dport = _split_host_port(host)
    SKIP = {'SetOption15', 'SetOption19', 'SetOption55'}
    batch = []
    applied = 0
    skipped = []
    so3 = None
    locked = [False]

    def flush():
        if not batch:
            return True
        st, _t = _cm(host, dport, 'Backlog ' + ';'.join(batch), user, pw,
                     timeout=12)
        del batch[:]
        time.sleep(1)
        if st == 401:
            locked[0] = True
            return False
        return True

    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        name = line.split()[0]
        if not name.startswith('SetOption'):
            continue
        if name in SKIP:
            skipped.append(name)
            continue
        if name == 'SetOption3':
            so3 = line
            continue
        batch.append(line)
        applied += 1
        if len(batch) >= 10 and not flush():
            break
    if not locked[0]:
        flush()
        if so3 and not locked[0]:
            st, _t = _cm(host, dport, so3, user, pw, timeout=8)
            if st == 401:
                locked[0] = True
            else:
                applied += 1
    if locked[0]:
        return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
    return {'ok': True, 'applied': applied, 'skipped': skipped}


def _get_script(host, user, pw, timeout=8):
    """Read the Berry/Scripter rules-script editor textarea (GET /s10),
    HTML-unescaped (Tobias's tasgetscript). {ok, script} or {ok:False,...}."""
    host, dport = _split_host_port(host)
    url = _auth_url('http://%s:%d/s10?' % (host, dport), user, pw, sep='&')
    try:
        r = _NOPROXY.open(url, timeout=timeout)
        page = r.read().decode('utf-8', 'replace')
    except urllib.error.HTTPError as e:
        if e.code == 401:
            return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
        if e.code == 404:
            return {'ok': False, 'error': 'no Scripter on this device'}
        return {'ok': False, 'error': 'HTTP %s' % e.code}
    except Exception as e:
        return {'ok': False, 'error': str(e)}
    m = _re.search(r'<textarea[^>]*>(.*?)</textarea>', page, _re.S | _re.I)
    if not m:
        return {'ok': False,
                'error': 'no Scripter editor (USE_SCRIPT off, or login required)'}
    import html as _html
    return {'ok': True, 'script': _html.unescape(m.group(1))}


def _put_script(host, user, pw, script, timeout=15):
    """Upload a Scripter script (multipart POST /exs) then `Script on`
    (Tobias's tassetscript)."""
    host, dport = _split_host_port(host)
    url = _auth_url('http://%s:%d/exs?execute_script' % (host, dport),
                    user, pw, sep='&')
    boundary = '----TasmotaWorkbenchScriptBoundary7e1f'
    pre = ('--%s\r\nContent-Disposition: form-data; name="uploaded"; '
           'filename="execute_script"\r\nContent-Type: '
           'application/octet-stream\r\n\r\n' % boundary).encode('utf-8')
    post = ('\r\n--%s--\r\n' % boundary).encode('utf-8')
    data = pre + script.encode('utf-8') + post
    req = urllib.request.Request(
        url, data=data,
        headers={'Content-Type':
                 'multipart/form-data; boundary=%s' % boundary})
    try:
        r = _NOPROXY.open(req, timeout=timeout)
        r.read()
    except urllib.error.HTTPError as e:
        if e.code == 401:
            return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
        return {'ok': False, 'error': 'HTTP %s' % e.code}
    except Exception as e:
        return {'ok': False, 'error': str(e)}
    st, txt = _cm(host, dport, 'Script on', user, pw, timeout=6)
    return {'ok': True, 'reply': txt if st == 200 else 'Script on -> %s' % st}


# ─────────────────────── device UFS file manager ───────────────────────
# Tasmota serves its filesystem (LittleFS / SD) over HTTP, so we proxy it
# rather than parsing flash images (cf. ESPConnect's USB approach). List via
# /cm?cmnd=UfsList, download via /ufsd?download=, upload via multipart /ufsu,
# delete via UfsDelete.

def _ufs_list(host, user, pw, path='/'):
    """List a device UFS directory. Returns {ok, type(0/1/2), total_kb, free_kb,
    path, flat?, entries:[{name,path,date,size,dir}]}.

    Recent firmware: /cm?cmnd=UfsList (clean name/date/size + per-dir nav; a dir
    has an EMPTY date field since Tasmota only stamps files). OLDER firmware (and
    most non-TinyC builds) lacks the UfsList command → returns {"Command":
    "Unknown"} → fall back to scraping the UNIVERSAL /ufsd web page, which every
    Tasmota with a filesystem has had for years (flat full-path file list)."""
    host, dport = _split_host_port(host)
    st, txt = _cm(host, dport, 'UfsType', user, pw, timeout=6)
    if st == 401:
        return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
    try:
        tj = json.loads(txt) if st == 200 else {}
    except Exception:
        tj = {}
    has_type = 'UfsType' in tj
    ftype = int(tj.get('UfsType', 0)) if has_type else None
    if has_type and ftype == 0:                  # genuine "no filesystem"
        return {'ok': True, 'type': 0, 'entries': [], 'path': path,
                'note': 'device has no filesystem (UfsType 0)'}

    def _num(cmd, key):
        s, t = _cm(host, dport, cmd, user, pw, timeout=6)
        try:
            return int(json.loads(t).get(key, 0))
        except Exception:
            return 0
    total_kb = _num('UfsSize', 'UfsSize')
    free_kb = _num('UfsFree', 'UfsFree')

    p = (path or '/').strip() or '/'
    cmd = 'UfsList' + ((' ' + p) if p != '/' else '')
    st, txt = _cm(host, dport, cmd, user, pw, timeout=12, maxbytes=200000)
    if st == 200:
        try:
            val = json.loads(txt)
        except Exception:
            val = {}
        if 'UfsList' in val:                     # command supported here
            lst = val.get('UfsList')
            entries = []
            if isinstance(lst, list):            # "Done" string = empty dir
                for e in lst:
                    if isinstance(e, list) and len(e) >= 3:
                        nm, dt = str(e[0]), str(e[1] or '')
                        try:
                            sz = int(e[2])
                        except Exception:
                            sz = 0
                        entries.append({'name': nm, 'path': _ufs_join(p, nm),
                                        'date': dt, 'size': sz,
                                        'dir': (dt == '')})
            entries.sort(key=lambda x: (not x['dir'], x['name'].lower()))
            return {'ok': True, 'type': ftype or 2, 'total_kb': total_kb,
                    'free_kb': free_kb, 'path': p, 'entries': entries}
    # UfsList unavailable (older / non-TinyC firmware) → universal /ufsd scrape
    return _ufs_list_html(host, user, pw, ftype, total_kb, free_kb)


def _ufs_list_html(host, user, pw, ftype, total_kb, free_kb):
    """Universal listing fallback: scrape the /ufsd web page (present on every
    Tasmota with USE_UFILESYS, long predating the UfsList command). /ufsd renders
    the whole tree, so this returns a FLAT list of full-path files (flat=True →
    the UI drops per-directory navigation). Row template (xdrv_50 UFS_FORM_SDC_DIRb):
      <pre%s><a href='ufsd?download=<path>' file='<name>'>text</a> %19s %8d del edit</pre>
    where %19s is the date (EMPTY for a directory) and %8d the size (0 for a dir)."""
    host, dport = _split_host_port(host)
    url = _auth_url('http://%s:%d/ufsd' % (host, dport),
                    'admin' if pw else '', pw, sep='?')
    try:
        r = _NOPROXY.open(url, timeout=15)
        page = r.read(500000).decode('utf-8', 'replace')
    except urllib.error.HTTPError as e:
        if e.code == 401:
            return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
        return {'ok': False, 'error': '/ufsd HTTP %s' % e.code}
    except Exception as e:
        return {'ok': False, 'error': str(e)}
    entries = []
    seen = set()
    for m in _re.finditer(r'<pre[^>]*>(.*?)</pre>', page, _re.S):
        row = m.group(1)
        dm = _re.search(r"download=([^'\"&]+)", row)
        if not dm:
            continue
        fpath = urllib.parse.unquote(dm.group(1))
        if not fpath.startswith('/'):
            fpath = '/' + fpath
        fpath = fpath.rstrip('/') or '/'
        # strip inner <a>…</a> (download/delete/edit) + any tags, leaving the
        # template's trailing "DATE SIZE" text (empty date + 0 size ⇒ directory).
        tail = _re.sub(r'<a\b.*?</a>', ' ', row, flags=_re.S)
        tail = html.unescape(_re.sub(r'<[^>]+>', ' ', tail)).strip()
        toks = tail.split()
        if not toks:                              # the ".." parent row → skip
            continue
        size = 0
        if _re.fullmatch(r'\d+', toks[-1]):
            size = int(toks[-1])
            toks = toks[:-1]
        date = ' '.join(toks)
        is_dir = (size == 0 and date == '')
        if is_dir or fpath in seen:
            continue                              # flat view = files only
        seen.add(fpath)
        entries.append({'name': fpath.rsplit('/', 1)[-1], 'path': fpath,
                        'date': date, 'size': size, 'dir': False})
    entries.sort(key=lambda x: x['path'].lower())
    return {'ok': True, 'type': ftype or 2, 'total_kb': total_kb or 0,
            'free_kb': free_kb or 0, 'path': '/', 'flat': True,
            'entries': entries}


def _ufs_join(path, name):
    """Join a UFS dir + entry into an absolute device path ('/a' + 'b' → '/a/b')."""
    base = (path or '/').rstrip('/')
    return (base + '/' + name.lstrip('/')) if name else (base or '/')


def _ufs_upload(host, user, pw, dest, blob, timeout=60):
    """Upload bytes to a device UFS file via multipart POST /ufsu. The multipart
    filename IS the destination path on the device FS (Tasmota opens it for
    write). fsz lets the device pre-check free space and reject if too big."""
    host, dport = _split_host_port(host)
    url = _auth_url('http://%s:%d/ufsu?fsz=%d' % (host, dport, len(blob)),
                    user, pw, sep='&')
    boundary = '----TasmotaWorkbenchUfsBoundary7e1f'
    safe = dest.replace('"', '').replace('\r', '').replace('\n', '')
    pre = ('--%s\r\nContent-Disposition: form-data; name="file"; '
           'filename="%s"\r\nContent-Type: application/octet-stream\r\n\r\n'
           % (boundary, safe)).encode('utf-8')
    post = ('\r\n--%s--\r\n' % boundary).encode('utf-8')
    data = pre + blob + post
    req = urllib.request.Request(
        url, data=data,
        headers={'Content-Type':
                 'multipart/form-data; boundary=%s' % boundary})
    try:
        r = _NOPROXY.open(req, timeout=timeout)
        reply = r.read(2000).decode('utf-8', 'replace')
    except urllib.error.HTTPError as e:
        if e.code == 401:
            return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
        return {'ok': False, 'error': 'HTTP %s' % e.code}
    except Exception as e:
        return {'ok': False, 'error': str(e)}
    # Tasmota's /ufsu serves an HTML page; an error mentions it in the body.
    if 'rror' in reply and ('full' in reply.lower() or 'fail' in reply.lower()):
        return {'ok': False, 'error': reply[:200]}
    return {'ok': True, 'size': len(blob), 'name': dest}


def _ufs_delete(host, user, pw, path):
    """Delete a device UFS file via the UfsDelete console command."""
    host, dport = _split_host_port(host)
    st, txt = _cm(host, dport, 'UfsDelete ' + path, user, pw, timeout=8)
    if st == 401:
        return {'ok': False, 'locked': True, 'error': 'WebPassword required'}
    if st != 200:
        return {'ok': False, 'error': 'UfsDelete /cm returned %s' % st}
    return {'ok': True, 'reply': txt}


def _get_health(host, user, pw):
    """BootCount / RestartReason / Uptime from Status 1 (StatusPRM) —
    Tobias's tasboot, for the Tools read-panel."""
    host, dport = _split_host_port(host)
    st, txt = _cm(host, dport, 'Status 1', user, pw, timeout=6)
    if st == 401:
        return {'ok': False, 'locked': True}
    if st != 200:
        return {'ok': False, 'error': 'Status 1 -> %s' % st}
    try:
        p = json.loads(txt).get('StatusPRM', {})
    except Exception:
        return {'ok': False, 'error': 'unparseable Status 1'}
    return {'ok': True, 'bootcount': p.get('BootCount'),
            'restart': p.get('RestartReason'), 'uptime': p.get('Uptime')}


def _fw_version(host, port, user, password):
    s, t = _cm(host, port, 'Status 2', user, password, timeout=4)
    try:
        return json.loads(t).get('StatusFWR', {}).get('Version', '')
    except Exception:
        return ''


def _device_mode(host, port, user, password):
    """Classify the post-OTA reachable state. Tasmota's safeboot build is
    HTTP-reachable but does NOT serve `Status 2` (returns
    `{"Command":"Unknown"}`), so the old _fw_version-only poll would
    time out even though the device is up — just stuck in the recovery
    UI waiting for a Restart click. We probe the root page once we know
    /cm is answering; the safeboot main menu identifies itself in the
    page footer (`release-safeboot` build tag) and `<title>`.

    Returns one of:
      ('normal',   version)     — full firmware, OTA succeeded
      ('safeboot', version)     — recovery partition booted (1× Restart fixes it)
      ('unreachable', None)     — no usable response yet
    """
    # /cm?cmnd=Status 2 gets us the version when in normal mode.
    s, t = _cm(host, port, 'Status 2', user, password, timeout=4)
    try:
        v = json.loads(t).get('StatusFWR', {}).get('Version', '')
        if v:
            return ('normal', v)
    except Exception:
        pass
    # /cm answered but no StatusFWR → either safeboot (`{"Command":"Unknown"}`)
    # or transient. Fetch the root page; safeboot tags itself clearly.
    if s == 200:
        try:
            r = _NOPROXY.open('http://%s:%d/' % (host, port), timeout=4)
            body = r.read(4000).decode('utf-8', 'replace').lower()
            if ('release-safeboot' in body
                    or 'safeboot' in body
                    or 'main menu' in body):
                # Try to lift a version string out of the footer
                # ("Tasmota 15.4.0(release-safeboot)") if present.
                import re
                m = re.search(r'tasmota\s+([0-9][\w.()-]*)', body)
                return ('safeboot', m.group(1) if m else '')
        except Exception:
            pass
    return ('unreachable', None)


class _FwHandler(BaseHTTPRequestHandler):
    fw = b''

    def log_message(self, *a):
        pass

    def _serve(self, body):
        self.send_response(200)
        self.send_header('Content-Type', 'application/octet-stream')
        self.send_header('Content-Length', str(len(_FwHandler.fw)))
        self.end_headers()
        if not body:
            return
        blob = _FwHandler.fw
        sent, step = 0, 16384
        while sent < len(blob):
            self.wfile.write(blob[sent:sent + step])
            sent += step
            _flash_set(pct=min(90, int(90 * sent / len(blob))),
                       phase='sending')
        _flog('firmware sent (%d B) — device now flashing/rebooting'
              % len(blob))

    def do_HEAD(self):
        self._serve(False)

    def do_GET(self):
        _flog('device pulling firmware …')
        self._serve(True)


def _flash_ota(host, user, password):
    """Robust Tasmota OTA: serve the .bin on a LAN-reachable port and
    tell the device to pull it via `OtaUrl` + `Upgrade 1`. The device
    does the ESP32 safeboot partition switch itself — works for full
    images and is language-independent (no /u2 page scraping)."""
    _flash_set(running=True, pct=0, ok=None, error='', phase='ota')
    srv = None
    try:
        with open(fw_path, 'rb') as f:
            _FwHandler.fw = f.read()
        host = host.strip()
        if ':' in host:
            h, dport = host.split(':', 1)
            dport = int(dport)
        else:
            h, dport = host, 80
        dev_ip = socket.gethostbyname(h)
        my_ip = _pick_local_ip(dev_ip)
        before = _fw_version(h, dport, user, password)

        # Temp file server on 0.0.0.0 (device must reach our LAN IP;
        # the main UI server is loopback-only). Ephemeral port.
        ThreadingHTTPServer.daemon_threads = True
        srv = ThreadingHTTPServer(('0.0.0.0', 0), _FwHandler)
        fport = srv.server_address[1]
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        url = 'http://%s:%d/fw.bin' % (my_ip, fport)
        _flog('serving %s (%d B); current version: %s'
              % (url, len(_FwHandler.fw), before or '?'))

        st, txt = _cm(h, dport, 'Backlog OtaUrl %s; Upgrade 1' % url,
                      user, password, timeout=10)
        if st == 401:
            raise RuntimeError('WebPassword required/incorrect')
        if st != 200:
            raise RuntimeError('device /cm failed (%s) %s'
                               % (st, txt[:120]))
        _flog('Upgrade triggered: %s' % txt.strip()[:200])
        _flash_set(phase='upgrading')

        # Wait for it to flash & come back (safeboot dance ~ up to 2-3
        # min). Three possible outcomes:
        #   1) device reachable + Status 2 valid → 'normal' → success
        #   2) device reachable but in safeboot recovery UI → auto-trigger
        #      Restart 1 once, give it ~60 s to land in app0
        #   3) deadline → real timeout
        deadline = time.time() + 240
        time.sleep(8)
        back = ''
        restart_kicked = False
        while time.time() < deadline:
            mode, v = _device_mode(h, dport, user, password)
            if mode == 'normal':
                back = v
                break
            if mode == 'safeboot' and not restart_kicked:
                _flog('device booted into Safeboot (recovery partition, %s) '
                      '— new app0 image did not auto-start. This usually '
                      'means the 1.6.11 bootloop-guard tripped once on '
                      'first boot; the .pvs.bak safety net + safeboot '
                      'recovery are working as designed. Sending Restart 1 '
                      'to switch back to app0…' % (v or 'version unknown'))
                _cm(h, dport, 'Restart 1', user, password, timeout=6)
                restart_kicked = True
                # Push back the deadline by 60 s for the second boot.
                deadline = max(deadline, time.time() + 60)
                _flash_set(phase='post-safeboot-restart')
                time.sleep(8)
                continue
            _flash_set(pct=min(99, (flash_state.get('pct') or 90) + 1))
            time.sleep(5)
        if not back:
            # Did we at least see safeboot? Distinguish "stuck in safeboot"
            # (the new image really won't run) from "no response at all".
            final_mode, final_v = _device_mode(h, dport, user, password)
            if final_mode == 'safeboot':
                _flash_set(running=False, ok=False,
                           error='device stuck in Safeboot after Restart 1 '
                                 '— new .bin appears faulty')
                _flog('device still in Safeboot (%s) after Restart 1 — the '
                      'new app0 image is faulty and was rejected twice. '
                      'Re-flash a known-good .bin via the Safeboot Web-UI '
                      'at http://%s/' % (final_v or '?', h), err=True)
            else:
                _flash_set(running=False, ok=False,
                           error='no response after upgrade (timeout)')
                _flog('device did not come back within 240s — check it '
                      'physically', err=True)
            return
        changed = before and back and (before != back)
        _flash_set(running=False, ok=True, pct=100, phase='done')
        recovered = ' (recovered from Safeboot via auto-Restart 1)' \
            if restart_kicked else ''
        _flog('OTA OK — device back online, version %s%s%s'
              % (back, '' if not before else
                 (' (was %s)' % before if changed else
                  ' (unchanged — re-flash of same version)'),
                 recovered))
    except Exception as e:
        _flash_set(running=False, ok=False, error=str(e))
        _flog('OTA ERROR ' + str(e), err=True)
    finally:
        if srv is not None:
            try:
                srv.shutdown()
                srv.server_close()
            except Exception:
                pass


# Bypass any configured HTTP proxy for LAN device calls (a proxy
# would mis-route 192.168.x and silently break scan/devinfo while a
# browser still works).
_NOPROXY = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def _open_ref(url, **kw):
    """Open `url` via _NOPROXY with a same-host Referer header. Tasmota's
    SetOption128 (HTTP-API anti-CSRF, default-ON in recent firmware) denies /cm
    when the Referer is empty or a foreign host; it accepts one whose host ==
    the device IP/hostname right after 'http://' (offset 7, per the check in
    xdrv_01_9_webserver.ino). A Referer of 'http://<netloc>/' built from the
    target URL satisfies it. Harmless on SO128=1 / older firmware (ignored).
    Without this, /cm-based probes (Scripter detection, Status reads) silently
    fail on SO128-default devices — they connect but get the empty-Referer deny."""
    import urllib.parse
    p = urllib.parse.urlsplit(url)
    req = urllib.request.Request(
        url, headers={'Referer': '%s://%s/' % (p.scheme, p.netloc)})
    return _NOPROXY.open(req, **kw)


def _port80_open(ip, timeout=3.0):
    """Phase-A liveness probe: is :80 accepting connections?

    The old 0.6 s connect MISSED real devices the browser reaches fine.
    Two distinct failure modes were observed and both are covered here:

      • A heavily-loaded device (e.g. .21, a busy TinyC S3 rendering
        charts + a stream) has a *variable, multi-second* TCP handshake —
        2.2 s one moment, >3 s the next. Splitting the budget into short
        retries does NOT help: each attempt independently needs the whole
        handshake, so 2×1.2 s still timed out. The cure is ONE generous
        window (the OS already retransmits the SYN within it, covering a
        busy device that drops the first SYN).
      • A definitive refuse / no-route / unreachable (nothing there)
        raises OSError immediately, so a sparse subnet still scans fast —
        only genuinely-present-but-slow hosts pay the full 3 s."""
    try:
        socket.create_connection((ip, 80), timeout).close()
        return ip
    except OSError:                    # timeout / refused / no route → not live
        return None


def _http_root_probe(ip):
    """Fallback identity probe: GET / and sniff the 'Server: Tasmota/…'
    header. A heavily-loaded device (busy TinyC / charts / stream S3, e.g.
    .21) serves its web UI but stalls /cm?cmnd=Status for many seconds —
    so the primary probe never lands even though a browser opens the page
    fine. The Server header is a definitive Tasmota fingerprint; the name
    is read from the page's <h2> friendly-name (then <title>)."""
    try:
        r = _NOPROXY.open('http://%s/' % ip, timeout=8)
        srv = (r.headers.get('Server') or '')
        head = r.read(12288).decode('utf-8', 'replace')
    except Exception:
        return None
    if not srv.lower().startswith('tasmota') and 'tasmota' not in head.lower():
        return None                              # serves :80 but isn't Tasmota
    nm = ''
    mo = _re.search(r'<h2>\s*([^<]{1,40})\s*</h2>', head)
    if mo:
        nm = mo.group(1).strip()
    if not nm:
        mo = _re.search(r'<title>\s*([^<]{1,60})</title>', head)
        if mo:                       # strip the localized "… Main Menu" suffix
            nm = _re.sub(r'\s+(Hauptmen|Main Menu|Menu|Module|Hauptmenu).*$',
                         '', mo.group(1)).strip()
    return {'ip': ip, 'name': nm or '(Tasmota)'}


def _http_status(ip):
    """HTTP Status probe of a host already known to have :80 open.
    One retry — under server load a single attempt is flaky. If /cm never
    lands (a maxed-out device stalls it), fall back to a GET / fingerprint
    so the device still shows up — exactly what the browser reaches."""
    body = None
    for attempt in (1, 2):
        try:
            r = _open_ref('http://%s/cm?cmnd=Status' % ip,
                          timeout=5)
            body = r.read(2048).decode('utf-8', 'replace')
            break
        except urllib.error.HTTPError as e:
            # A 401 alone is NOT proof of Tasmota — any HTTP Basic-Auth
            # device (router/NAS/printer) returns one. Tasmota's /cm uses
            # query-param auth and replies 200 + {"WARNING":…}; it does not
            # Basic-Auth-401 here. So only treat a 401 as a *locked Tasmota*
            # if the body carries a Tasmota marker (JSON "WARNING" /
            # "tasmota"); a generic HTML "Authorization required" page → skip.
            if e.code != 401:
                return None
            try:
                b = e.read(1024).decode('utf-8', 'replace').lower()
            except Exception:
                b = ''
            return {'ip': ip, 'name': '(locked)'} \
                if ('warning' in b or 'tasmota' in b) else None
        except Exception:
            if attempt == 2:
                break              # /cm unreachable — try the GET / fallback
            time.sleep(0.25)
    if body:
        try:
            st = json.loads(body).get('Status', {})
            nm = st.get('DeviceName') \
                or (st.get('FriendlyName') or [''])[0] \
                or st.get('Topic') or ''
            return {'ip': ip, 'name': nm}
        except Exception:
            if 'WARNING' in body or 'tasmota' in body.lower():
                return {'ip': ip, 'name': '(locked)'}
    # /cm gave nothing usable — a maxed-out device stalls /cm but still
    # serves its web root. Sniff that (what the browser reaches) before
    # giving up, so the device is no longer invisible to the scan.
    return _http_root_probe(ip)


def _dev_partitions(host, user='admin', password=''):
    """ESP32 partition table from the Information page (/in). The data
    is embedded as `}1Partition <name>}2<n> KB (genutzt <p>%)`.
    Language-agnostic: we read the numbers, not the words. Best-effort
    — returns [] on any failure (older/ESP8266 builds have none)."""
    try:
        req = urllib.request.Request('http://%s/in' % host)
        if password:
            tok = base64.b64encode(
                ('%s:%s' % (user or 'admin', password)).encode()).decode()
            req.add_header('Authorization', 'Basic ' + tok)
        html = _NOPROXY.open(req, timeout=4).read(
            12000).decode('utf-8', 'replace')
    except Exception:
        return []
    out = []
    for m in _re.finditer(
            r'Partition ([^}]+?)\}2\s*(\d+)\s*KB'
            r'(?:[^}]*?(\d+)\s*%)?', html):
        out.append({'name': m.group(1).strip(),
                    'kb': int(m.group(2)),
                    'used': int(m.group(3)) if m.group(3) else None})
    return out


def _status(host, cmnd, user='admin', password=''):
    """One Tasmota Status query → parsed dict (top-level keys), or {} on
    failure. HTTP 401 surfaces as {'__http__':401}. Reads a generous cap;
    used for the small per-section queries that fit the device's JSON
    response buffer where a full `Status 0` can overflow and truncate."""
    q = 'cmnd=' + cmnd.replace(' ', '%20')
    if password:
        q = ('user=%s&password=%s&' % (user or 'admin', password)) + q
    try:
        r = _open_ref('http://%s/cm?%s' % (host, q), timeout=4)
        j = json.loads(r.read(16000).decode('utf-8', 'replace'))
        return j if isinstance(j, dict) else {}
    except urllib.error.HTTPError as e:
        return {'__http__': e.code}
    except Exception:
        return {}


# Tasmota StatusSNS keys that are NOT sensor measurements (units / metadata).
_SENSOR_SKIP_KEYS = {'time', 'tempunit', 'pressureunit', 'speedunit',
                     'weightunit', 'id', 'serialnumber'}


def _classify_attr(keyl):
    """Map a lowercased StatusSNS measurement key → (matter_type, unit,
    matter_cluster_id). Mirrors the way Berry Matter's HTTP bridge classifies
    a remote device's sensors so the result is directly usable to bridge the
    ESP as a remote Matter sensor. Returns None for non-measurement keys.
    Ordered most-specific-first; short ambiguous tokens (co) are exact-only."""
    if 'temperature' in keyl or 'dewpoint' in keyl: return ('temperature', '°C', 0x0402)
    if 'humidity' in keyl:                          return ('humidity', '%', 0x0405)
    if 'pressure' in keyl:                          return ('pressure', 'hPa', 0x0403)
    if 'illuminance' in keyl or 'illumination' in keyl: return ('illuminance', 'lx', 0x0400)
    if 'carbondioxide' in keyl or 'eco2' in keyl or 'co2' in keyl: return ('co2', 'ppm', 0x040D)
    if 'tvoc' in keyl or 'voc' in keyl:             return ('voc', 'ppb', 0x042E)
    if 'pm2.5' in keyl or 'pm2_5' in keyl or 'pm25' in keyl: return ('pm25', 'µg/m³', 0x042A)
    if 'pm10' in keyl:                              return ('pm10', 'µg/m³', 0x042C)
    if 'pm1' in keyl:                               return ('pm1', 'µg/m³', 0x042B)
    if keyl == 'co':                                return ('co', 'ppm', 0x040C)
    if 'moisture' in keyl:                          return ('humidity', '%', 0x0405)
    if 'distance' in keyl:                          return ('distance', 'cm', None)
    # electrical (maps to matter_c power-meter, not an env-sensor cluster)
    if 'voltage' in keyl:                           return ('voltage', 'V', None)
    if 'current' in keyl:                           return ('current', 'A', None)
    if 'power' in keyl:                             return ('power', 'W', None)
    if keyl.startswith('energy') or keyl in ('today', 'yesterday', 'total'):
        return ('energy', 'kWh', None)
    return None


def _parse_sensors(sns):
    """Walk a Tasmota StatusSNS dict → a flat list of detected sensors, each
    classified the way Berry Matter's HTTP bridge does: a Matter sensor 'type'
    plus the 'SensorName#Attribute' filter path the bridge would poll. So the
    scanner output can drive adding these ESPs as remote Matter sensors.
    Each entry: {sensor, attr, type, unit, cluster, filter, value}."""
    out = []
    if not isinstance(sns, dict):
        return out
    tunit = sns.get('TempUnit')          # 'C' / 'F'
    punit = sns.get('PressureUnit')      # 'hPa' / 'mmHg' / 'inHg'

    def walk(block, path):
        for k, v in block.items():
            if k.lower() in _SENSOR_SKIP_KEYS:
                continue
            if isinstance(v, dict):
                walk(v, path + [k])
            elif isinstance(v, bool):
                continue                 # bool is an int subclass — skip flags
            elif isinstance(v, (int, float)):
                cls = _classify_attr(k.lower())
                if not cls:
                    continue
                typ, unit, cl = cls
                if typ == 'temperature' and tunit: unit = '°' + tunit
                elif typ == 'pressure' and punit:  unit = punit
                out.append({'sensor': path[0] if path else k, 'attr': k,
                            'type': typ, 'unit': unit, 'cluster': cl,
                            'filter': '#'.join(path + [k]) if path else k,
                            'value': v})
    walk(sns, [])
    return out


def _light_subtype(sts):
    """Classify a Tasmota light from its StatusSTS keys → a subtype string,
    or None if the device is not a light. Mirrors Berry Matter's http_light*
    taxonomy (on/off, dimmable, CCT, RGB, RGBW, RGBCCT). Channel count comes
    from the Color hex length (RRGGBB=3 … RRGGBBWWCC=5)."""
    color = sts.get('Color')
    if isinstance(color, str) and color:
        ch = len(color.replace('#', '')) // 2
        if ch >= 5: return 'rgbcct'
        if ch == 4: return 'rgbw'
        if ch >= 3: return 'rgb'
    if 'HSBColor' in sts: return 'rgb'
    if 'CT' in sts:       return 'cct'
    if 'Dimmer' in sts:   return 'dim'
    return None


def _parse_actuators(sts):
    """Walk a Tasmota StatusSTS dict → a list of detected ACTUATORS (relays +
    one light), classified the way Berry Matter's HTTP bridge does (http_relay
    / http_light*) so the result can drive adding the ESP as a remote Matter
    actuator. A light consumes one POWER output; the rest are plain relays.
    Each entry: {type:'relay'|'light', ...state/subtype/filter}."""
    out = []
    if not isinstance(sts, dict):
        return out
    powers = []
    if 'POWER' in sts:
        powers.append('POWER')
    i = 1
    while ('POWER%d' % i) in sts:
        powers.append('POWER%d' % i)
        i += 1
    sub = _light_subtype(sts)
    rest = powers
    if sub:
        lkey = powers[0] if powers else 'POWER'
        out.append({'type': 'light', 'subtype': sub,
                    'dimmer': sts.get('Dimmer'), 'color': sts.get('Color'),
                    'state': sts.get(lkey, sts.get('POWER')), 'filter': lkey})
        rest = powers[1:]
    for key in rest:
        idx = int(key[5:]) if key[5:].isdigit() else 1
        out.append({'type': 'relay', 'index': idx,
                    'state': sts.get(key), 'filter': key})
    return out


def _dev_caps(host, user='admin', password=''):
    """Best-effort capability probe for two scan columns:
      scripter — device has the Scripter (USE_SCRIPT): `/cm?cmnd=Script`
                 replies with a 'Script' key (a non-Scripter build → 'Command':'Unknown').
      tinyc    — device has TinyC (xdrv_124): `/tc_api?cmd=status` exists and
                 returns {"ok":true,...} (the endpoint is only compiled with USE_TINYC).
      berry    — device has Berry (USE_BERRY): the `/bc` Berry-console page exists
                 (404 otherwise). A plain page, so it skips the SetOption128 Referer
                 gate — unlike /cm. (The `Berry` command is NOT it: replies 'Unknown'.)
    All fail fast on real Tasmota (immediate 'Unknown' / 404), so this adds
    little to the scan. Returns {'scripter': bool, 'tinyc': bool, 'berry': bool}."""
    h, dport = _split_host_port(host)
    caps = {'scripter': False, 'tinyc': False, 'berry': False, 'frag': None, 'slots': None,
            'tcver': None}
    # Scripter (USE_SCRIPT): the bare `Script` console command is recognised
    # only when the Scripter is compiled in — a Scripter build answers the
    # (arg-less) form with {"Command":"Error"}, a non-Scripter build with
    # {"Command":"Unknown"}. So "no 'Unknown' in the reply" == has Scripter.
    # Verified fleet-wide (30 devices, Tasmota 10.x–15.x) to agree
    # exactly with the /s10-textarea ground truth, but on a tiny /cm reply
    # instead of fetching the whole /s10 editor page (much faster to scan).
    st, txt = _cm(h, dport, 'Script', user, password, timeout=4)
    if st == 200:
        caps['scripter'] = 'Unknown' not in txt
    # Berry (USE_BERRY): the Berry-console page /bc exists ONLY when Berry is
    # compiled in (404 otherwise). It's a plain page, so it skips the SetOption128
    # HTTP-API Referer gate — no Referer needed, unlike /cm. (The `Berry` console
    # COMMAND is not it — that replies {"Command":"Unknown"} even on a Berry build.)
    # Verified: .172 -> 200 'Berry Console', .170/.118 -> 404.
    try:
        burl = _auth_url('http://%s:%d/bc?' % (h, dport), user, password, sep='&')
        rb = _NOPROXY.open(burl, timeout=4)
        caps['berry'] = (rb.status == 200)
    except Exception:
        pass
    # TinyC (xdrv_124): /tc_api?cmd=status only exists with USE_TINYC. It also
    # carries the live ESP heap + fragmentation (the same numbers the TinyC
    # scanner grids), so we lift `frag` here for the Frag column. The reply is
    # small even with 6 slots — read it whole and json.loads (a short read would
    # truncate the slots array mid-way and the parse would fail).
    try:
        url = _auth_url('http://%s:%d/tc_api?cmd=status' % (h, dport),
                        user, password, sep='&')
        r = _NOPROXY.open(url, timeout=4)
        if r.status == 200:
            j = json.loads(r.read(16384).decode('utf-8', 'replace'))
            if j.get('ok'):
                caps['tinyc'] = True
                # TinyC firmware release ("1.6.67") -- the TC-Ver column. Lifted so
                # the fleet grid can answer whether fragmentation follows the
                # TinyC version (gemu, 17.09.2026: .102 sat at 85 % on 1.6.42).
                rel = j.get('release')
                if isinstance(rel, str) and rel:
                    caps['tcver'] = rel[:16]
                fr = j.get('frag')
                if isinstance(fr, (int, float)):
                    caps['frag'] = int(fr)
                # Loaded-slot count for the multislot-vs-fragmentation analysis.
                # Event-driven slots report running=0 (main returned) yet stay
                # loaded and keep firing callbacks, so 'loaded' -- not 'running' --
                # is the memory-pressure metric.
                sl = j.get('slots')
                if isinstance(sl, list):
                    caps['slots'] = sum(1 for s in sl
                                        if isinstance(s, dict) and s.get('loaded'))
    except Exception:
        pass
    return caps


def _dev_info(host, user='admin', password=''):
    """Tasmota status → a concise confirm-before-flash card. Tries the
    one-shot `Status 0`; if that doesn't parse (some devices — e.g. an
    Energy_Manager with a long ID list — overflow the response buffer
    and truncate the JSON mid-stream), re-assemble from the small
    per-section queries, which individually fit the buffer."""
    host = host.strip()
    j = _status(host, 'Status 0', user, password)
    if j.get('__http__') == 401 or 'WARNING' in j:
        return {'ok': False, 'locked': True}
    if 'Status' not in j or 'StatusFWR' not in j:
        j = {}
        for c in ('Status', 'Status 2', 'Status 4', 'Status 5',
                  'Status 10', 'Status 11'):
            part = _status(host, c, user, password)
            if part.get('__http__') == 401:
                return {'ok': False, 'locked': True}
            j.update({k: v for k, v in part.items() if k != '__http__'})
        if 'StatusFWR' not in j:
            return {'ok': False, 'error': 'no parseable Status '
                    '(device response-buffer overflow?)'}
    S = j.get('Status', {})
    F = j.get('StatusFWR', {})
    N = j.get('StatusNET', {})
    T = j.get('StatusSTS', {})
    M = j.get('StatusMEM', {})
    fn = S.get('FriendlyName')

    def _mb(kb):
        try:
            kb = int(kb)
        except Exception:
            return ''
        return ('%g MB' % round(kb / 1024, 1)) if kb >= 1024 \
            else ('%d KB' % kb)
    return {'ok': True,
            'name': S.get('DeviceName')
                    or (fn[0] if isinstance(fn, list) and fn else ''),
            'topic': S.get('Topic', ''),
            'module': S.get('Module', ''),
            'version': F.get('Version', ''),
            'hardware': F.get('Hardware', ''),     # CPU / chip
            'core': F.get('Core', ''),
            'cpufreq': F.get('CpuFrequency', ''),
            'flash': _mb(M.get('FlashSize')),      # total flash chip
            'appflash': _mb(M.get('ProgramFlashSize')),
            'used': _mb(M.get('ProgramSize')),
            'free': _mb(M.get('Free')),            # free PROGRAM flash (OTA room)
            'heap': M.get('Heap'),                 # free heap, KB (universal)
            'psrfree': M.get('PsrFree'),           # free PSRAM, KB (0/None = none)
            'psrmax': M.get('PsrMax'),             # total PSRAM, KB
            'host': N.get('Hostname', ''),
            'ip': N.get('IPAddress', host),
            'mac': N.get('Mac', ''),
            'uptime': T.get('Uptime', ''),
            'rssi': (T.get('Wifi') or {}).get('RSSI', ''),
            'signal': (T.get('Wifi') or {}).get('Signal', ''),   # dBm
            'bssid': (T.get('Wifi') or {}).get('BSSId', ''),
            'ap': _ap_key((T.get('Wifi') or {}).get('BSSId')),
            'sensors': _parse_sensors(j.get('StatusSNS', {})),
            'actuators': _parse_actuators(T),
            'parts': _dev_partitions(host, user, password),
            **_dev_caps(host, user, password)}


def _scan_tasmota(net):
    """Two-phase scan of net ('192.168.1') .1-.254.

    Phase A: fast TCP connect-scan of all 254 (cheap, resilient) →
    the handful with :80 open. Phase B: HTTP Status probe ONLY those,
    low concurrency + retry. The old single-phase 80-way HTTP scan
    flaked when run inside the threaded server (GIL + poll threads),
    intermittently dropping live devices like .39."""
    net = net.strip().rstrip('.')
    if not _re.match(r'^\d{1,3}\.\d{1,3}\.\d{1,3}$', net):
        return []
    ips = ['%s.%d' % (net, i) for i in range(1, 255)]
    cf = concurrent.futures
    with cf.ThreadPoolExecutor(max_workers=64) as ex:
        live = [x for x in ex.map(_port80_open, ips) if x]
    found = []
    with cf.ThreadPoolExecutor(max_workers=12) as ex:
        for d in ex.map(_http_status, live):
            if d:
                found.append(d)
    found.sort(key=lambda d: tuple(int(x) for x in d['ip'].split('.')))
    return found


def _scan_full(net, pw=''):
    """Scan + enrich: find every Tasmota on `net`, then fetch each one's
    confirm-card details (CPU/version/flash/free/partition map) in
    parallel so the UI can show a full picker TABLE, not just names.
    Locked devices come back with {'locked':True}. Best-effort per
    device — a slow/odd one still lands in the list with what we got."""
    base = _scan_tasmota(net)
    if not base:
        return []

    def enrich(d):
        ip = d['ip']
        info = _dev_info(ip, 'admin', pw)        # Status 0 + /in partitions
        if info.get('ok'):
            info['ip'] = ip
            if not info.get('name'):
                info['name'] = d.get('name', '')
            return info
        # not ok: keep it in the list so the user still sees the device
        return {'ip': ip, 'name': d.get('name', ''),
                'ok': False, 'locked': bool(info.get('locked')),
                'error': info.get('error', '')}

    cf = concurrent.futures
    with cf.ThreadPoolExecutor(max_workers=8) as ex:
        out = list(ex.map(enrich, base))
    out.sort(key=lambda d: tuple(int(x) for x in d['ip'].split('.')))
    return out


# ── Background scan with live progress ──────────────────────────────────
# The old /api/scan blocked until the whole subnet was done, so the UI
# could only show a static "scanning…" and then dump the final table — no
# "devices found counting up". This worker runs the same two-phase scan in
# a background thread, publishing progress to scan_state as each host
# resolves; the frontend polls /api/scan/progress and renders devices
# incrementally. A monotonically-increasing token lets a fresh scan cancel
# an in-flight one (the worker bails the moment its token is superseded).
scan_lock  = threading.Lock()
scan_state = {
    'running': False, 'done': False, 'phase': 'idle', 'net': '',
    'a_done': 0, 'a_total': 0,        # phase A — port-80 sweep (of 254)
    'b_done': 0, 'b_total': 0,        # phase B — confirm + enrich live hosts
    'found': 0, 'devices': [],        # confirmed devices so far (incremental)
    'error': '', 'token': 0,
}


def _scan_worker(net, pw, full, token):
    cf = concurrent.futures

    def _fail(msg):
        with scan_lock:
            if scan_state['token'] == token:
                scan_state.update({'running': False, 'done': True,
                                   'phase': 'done', 'error': msg})

    def _superseded():
        with scan_lock:
            return scan_state['token'] != token

    try:
        net2 = net.strip().rstrip('.')
        if not _re.match(r'^\d{1,3}\.\d{1,3}\.\d{1,3}$', net2):
            return _fail('bad subnet')
        ips = ['%s.%d' % (net2, i) for i in range(1, 255)]
        with scan_lock:
            if scan_state['token'] != token:
                return
            scan_state.update({'phase': 'ports', 'a_total': len(ips),
                               'a_done': 0})

        # Phase A — port-80 liveness, progress as each connect resolves.
        live = []
        with cf.ThreadPoolExecutor(max_workers=64) as ex:
            futs = [ex.submit(_port80_open, ip) for ip in ips]
            for fu in cf.as_completed(futs):
                if _superseded():
                    return
                r = fu.result()
                with scan_lock:
                    scan_state['a_done'] += 1
                    if r:
                        live.append(r)
        if _superseded():
            return
        live.sort(key=lambda x: tuple(int(p) for p in x.split('.')))
        with scan_lock:
            scan_state.update({'phase': 'probe', 'b_total': len(live),
                               'b_done': 0})

        # Phase B — confirm each live host is Tasmota (+ enrich when full).
        def probe(ip):
            d = _http_status(ip)
            if not d:
                return None
            if not full:
                return d
            info = _dev_info(ip, 'admin', pw)          # Status 0 + partitions
            if info.get('ok'):
                info['ip'] = ip
                if not info.get('name'):
                    info['name'] = d.get('name', '')
                return info
            return {'ip': ip, 'name': d.get('name', ''), 'ok': False,
                    'locked': bool(info.get('locked')),
                    'error': info.get('error', '')}

        with cf.ThreadPoolExecutor(max_workers=8) as ex:
            futs = [ex.submit(probe, ip) for ip in live]
            for fu in cf.as_completed(futs):
                if _superseded():
                    return
                d = fu.result()
                with scan_lock:
                    scan_state['b_done'] += 1
                    if d:
                        scan_state['devices'].append(d)
                        scan_state['found'] = len(scan_state['devices'])

        with scan_lock:
            if scan_state['token'] != token:
                return
            scan_state['devices'].sort(
                key=lambda d: tuple(int(x) for x in d['ip'].split('.')))
            scan_state.update({'running': False, 'done': True,
                               'phase': 'done'})
    except Exception as e:
        _fail(str(e))


def _scan_start(net, pw, full):
    """Kick off a background scan unless one is already running. Returns
    the active token (a new one if we started, the live one otherwise)."""
    with scan_lock:
        if scan_state['running']:
            return scan_state['token'], False
        tok = scan_state['token'] + 1
        scan_state.update({'running': True, 'done': False, 'phase': 'ports',
                           'net': net, 'a_done': 0, 'a_total': 254,
                           'b_done': 0, 'b_total': 0, 'found': 0,
                           'devices': [], 'error': '', 'token': tok})
    threading.Thread(target=_scan_worker, args=(net, pw, full, tok),
                     daemon=True).start()
    return tok, True


def _flash_cancel():
    with fw_lock:
        p = flash_proc
    if p is not None:
        try:
            p.terminate()
        except Exception:
            pass
        _flog('cancelled by user', err=True)
        _flash_set(running=False, ok=False, error='cancelled')


HTML = r"""<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Tasmota Workbench</title>
<style>
 :root{--bg:#0e1116;--bar:#161b22;--fg:#d6deeb;--mut:#7a8aa0;--acc:#3b82f6;
       --rx:#cde7ff;--info:#9ece6a;--err:#ff6b6b}
 *{box-sizing:border-box}
 body{margin:0;font:14px/1.4 -apple-system,Segoe UI,Roboto,sans-serif;
      background:var(--bg);color:var(--fg);height:100vh;display:flex;
      flex-direction:column}
 #bar,#modebar,#monpanel,#devpanel,#sharepanel{display:flex;flex-wrap:wrap;gap:8px;
      align-items:center;padding:8px 10px;background:var(--bar);
      border-bottom:1px solid #222}
 #modebar{gap:6px}
 .tab{background:#0e1116;color:var(--mut);border:1px solid #30363d;
      border-radius:6px;padding:7px 13px;font-weight:600;cursor:pointer}
 .tab:hover{border-color:var(--acc)}
 .tab.on{background:#1f6feb;border-color:#1f6feb;color:#fff}
 select,button,input{font:13px inherit;background:#0e1116;color:var(--fg);
      border:1px solid #30363d;border-radius:5px;padding:6px 9px}
 button{cursor:pointer}
 button:hover{border-color:var(--acc)}
 button.go{background:#1f6feb;border-color:#1f6feb;color:#fff}
 button.stop{background:#aa2b2b;border-color:#aa2b2b;color:#fff}
 #stat{margin-left:auto;color:var(--mut);font-size:12px;white-space:nowrap}
 #dot{display:inline-block;width:8px;height:8px;border-radius:50%;
      background:#555;margin-right:5px;vertical-align:middle}
 #dot.on{background:#3fb950}
 label{color:var(--mut);font-size:12px}
 #log{flex:1;overflow:auto;padding:6px 10px;white-space:pre-wrap;
      word-break:break-word;font:12px/1.45 ui-monospace,Menlo,Consolas,
      monospace}
 .l{display:flex;gap:8px}
 .l .t{color:#586274;flex:none;-webkit-user-select:none;
       user-select:none}
 .rx{color:var(--rx)} .info{color:var(--info)} .err{color:var(--err)}
 .tx{color:#f0c674} .tx::before{content:"» "}
 .l .s{color:#6b7e9b;flex:none;-webkit-user-select:none;
       user-select:none}
 #log.nosrc .s{display:none}
 #sport{width:64px}
 #cmd{flex:1;min-width:120px}
 #cmdbar{display:flex;gap:8px;align-items:center;flex-wrap:wrap;
      padding:8px 10px;background:var(--bar);border-top:1px solid #222}
 .hide{display:none!important}
 #fwpct{width:160px;height:14px;accent-color:var(--acc)}
 #devpanel .grp{display:flex;gap:8px;align-items:center}
 #host{min-width:150px}
 #devinfo{flex-basis:100%;font:12px ui-monospace,Menlo,monospace;
      color:var(--mut);padding:2px 0 0}
 #devinfo b{color:var(--fg)}
 #devinfo.ok b{color:var(--info)}
 #devinfo.bad{color:var(--err)}
 #devinfo .parts{margin-top:3px;color:var(--mut);font-size:11px}
 #devinfo .parts b{color:var(--fg)}
 #devpanel{flex:1;flex-direction:column;flex-wrap:nowrap;align-items:stretch;overflow:hidden}
 #devtools{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
 #scanwrap{flex:1;min-height:0;overflow:auto;margin-top:4px;
      border:1px solid #222;border-radius:6px}
 #scantbl{border-collapse:collapse;width:100%;
      font:11px/1.4 ui-monospace,Menlo,Consolas,monospace}
 #scantbl th,#scantbl td{padding:3px 7px;text-align:left;
      border-bottom:1px solid #1c2230;white-space:nowrap;vertical-align:top}
 #scantbl th{color:var(--mut);position:sticky;top:0;background:var(--bar);
      z-index:1;font-weight:600}
 #scantbl tbody tr{cursor:pointer}
 #scantbl tbody tr:nth-child(even){background:#12161d}
 #scantbl tbody tr:hover{background:#1b2230}
 #scantbl tbody tr.sel{background:#173049;
      box-shadow:inset 2px 0 0 var(--acc)}
 #scantbl b{color:var(--fg)}
 #scantbl td.parts{white-space:normal;color:var(--mut);
      max-width:320px;font-size:10px}
 #scantbl .lk{color:var(--err)}
 #scantbl a.iplink{color:var(--acc);text-decoration:none;font-weight:600}
 #scantbl a.iplink:hover{text-decoration:underline}
 /* CPU-family colour badges */
 .cpu{display:inline-block;padding:0 6px;border-radius:9px;font-size:10px;
      font-weight:700;border:1px solid transparent}
 .cpu-8266{color:#e0a84e;background:#2e2410;border-color:#4a3a18}
 .cpu-32  {color:#7ab0ff;background:#15233b;border-color:#28456e}
 .cpu-s2  {color:#5fd0c8;background:#103230;border-color:#1d5450}
 .cpu-s3  {color:#87d96b;background:#162c12;border-color:#2c4f22}
 .cpu-c3  {color:#b88bf0;background:#261a3a;border-color:#432f63}
 .cpu-c6  {color:#5cc8e6;background:#0f2a33;border-color:#1d4a59}
 /* free-heap health + partition fill */
 .free-ok{color:#87d96b} .free-warn{color:#e0a84e} .free-low{color:var(--err);font-weight:700}
 .pu-warn{color:#e0a84e} .pu-hi{color:var(--err);font-weight:700}
 #scantbl button{padding:2px 9px;font-size:11px}
 #scantbl .rn{cursor:pointer;color:#5a6b86;margin-left:3px;
      -webkit-user-select:none;user-select:none}
 #scantbl .rn:hover{color:var(--acc)}
 /* Share-monitor results table — same style as scan table */
 #sharemain{flex:1;display:flex;flex-direction:column;overflow:auto;
   padding:4px 10px;gap:6px}
 #shclash{padding:6px 10px;border:1px solid #5a2424;background:#2c1414;
   border-radius:4px;color:#ffb6b6;font:11px/1.5 ui-monospace,Menlo,monospace}
 #shclash b{color:#ff8a8a}
 #shwrap{flex:1;overflow:auto;border:1px solid #222;border-radius:6px}
 #shtbl{border-collapse:collapse;width:100%;
   font:11px/1.4 ui-monospace,Menlo,Consolas,monospace}
 #shtbl th,#shtbl td{padding:3px 7px;text-align:left;
   border-bottom:1px solid #1c2230;white-space:nowrap;vertical-align:top}
 #shtbl th{color:var(--mut);position:sticky;top:0;background:var(--bar);
   z-index:1;font-weight:600}
 #shtbl tbody tr{border-left:3px solid transparent}     /* per-source accent */
 #shtbl tbody tr.grp-start{border-top:2px solid #2a3340} /* visible break between source groups */
 #shtbl tbody tr.grp-start:first-child{border-top:0}
 #shtbl tbody tr.clash{background:#2c1414}
 #shtbl tbody tr:not(.clash):hover{background:#1b2230}
 /* Eye-flow per row (left to right):
    [src-color stripe] · device/IP (src-color) · GLOBAL NAME (warm gold,
    the headline) · last value (sky blue) · type/count/age (legible
    mid-tones, not graveyard grey). */
 #shtbl b{color:#facc15;font-weight:600}                 /* Global name — warm gold */
 #shtbl td.dev{font-weight:600;max-width:160px;overflow:hidden;
   text-overflow:ellipsis;white-space:nowrap}
 #shtbl td.src{font-family:ui-monospace,Menlo,Consolas,monospace}
 #shtbl td.val{color:#7ab0ff;max-width:340px;overflow:hidden;
   text-overflow:ellipsis;white-space:nowrap}
 #shtbl td.type{color:#9aa9bf;font-size:10px}            /* was var(--mut) #7a8aa0 — too low contrast */
 #shtbl td.cnt {color:#b8c2d4;text-align:right}          /* mid-tone, readable but subordinate */
 #shtbl td.age {color:#b8c2d4;text-align:right}
 #log.notime .t{display:none}
</style></head><body>
<div id="modebar">
  <button id="modeMon" class="tab on" title="Serial / UDP-syslog console">📟 Monitor</button>
  <button id="modeDev" class="tab" title="Scan the LAN · OTA-flash · rename devices">🔧 Devices · Scan &amp; OTA</button>
  <button id="modeShare" class="tab" title="Tasmota multicast share-protocol monitor (239.255.255.250:1999)">🛰 Shares</button>
  <span style="width:1px;height:22px;background:#30363d;margin:0 4px"></span>
  <label title="This PC's LAN IP — used as the Tasmota LogHost target (Monitor) AND as the subnet to scan (Devices)">IP</label>
  <select id="hostip" title="this PC's LAN IP — LogHost target / scan subnet; click 📋 to copy"></select>
  <button id="copyip" title="copy IP for Tasmota LogHost">📋</button>
  <button id="quit" class="stop" title="Stop the server process">Quit</button>
  <span id="stat"><span id="dot"></span><span id="msg">idle</span></span>
</div>
<div id="monpanel">
  <label>Port</label>
  <select id="port" style="min-width:190px"></select>
  <button id="refresh" title="Rescan serial ports">⟳</button>
  <label>Baud</label>
  <select id="baud"></select>
  <button id="conn" class="go">Connect</button>
  <span style="width:1px;height:22px;background:#30363d;margin:0 2px"></span>
  <label title="UDP syslog listener for remote devices. In Tasmota set LogHost &lt;this PC IP&gt;, LogPort, SysLog 2.">Syslog</label>
  <input id="sport" type="number" min="1" max="65535" value="514"
    title="UDP port. <1024 needs root; use e.g. 5514 and Tasmota LogPort 5514.">
  <button id="syslog" class="go">Listen</button>
  <span style="width:1px;height:22px;background:#30363d;margin:0 2px"></span>
  <button id="clear">Clear</button>
  <button id="save">Save</button>
  <label style="margin-left:6px"><input type="checkbox" id="auto" checked
    style="vertical-align:middle"> autoscroll</label>
  <label><input type="checkbox" id="ts" checked
    style="vertical-align:middle"> time</label>
  <label><input type="checkbox" id="hex"
    style="vertical-align:middle"> hex</label>
  <label title="show the syslog sender IP per line"><input
    type="checkbox" id="srcck" checked
    style="vertical-align:middle"> src</label>
</div>
<div id="devpanel" class="hide">
  <div id="devtools">
  <label>Firmware</label>
  <input type="file" id="fwfile" accept=".bin">
  <span id="fwinfo" style="color:var(--mut);font-size:12px">no file</span>
  <label>Mode</label>
  <select id="fmode">
    <option value="ota" selected>OTA (Tasmota /u2)</option>
    <option value="serial">Serial (esptool)</option>
  </select>
  <span id="gSerial" class="grp hide">
    <label>Port</label>
    <select id="fport" style="min-width:170px"></select>
    <button id="frefresh" title="Rescan serial ports">⟳</button>
    <label>Baud</label>
    <select id="fbaud" title="Higher = faster read/flash on a native USB Serial/JTAG port (1500000 ≈ 2× over 460800, then it plateaus). Drop to 115200 if a UART bridge is flaky.">
      <option>115200</option><option>230400</option>
      <option selected>460800</option><option>921600</option>
      <option>1500000</option><option>2000000</option>
    </select>
    <label title="Auto-detected from the image when you pick a file; override only if you know better">Offset</label>
    <input id="foffset" value="0x0" style="width:74px"
      title="Auto-set from the firmware (factory/ESP8266 → 0x0). Manual override possible.">
    <label><input type="checkbox" id="ferase"> erase</label>
    <label title="ESP32-S3/C3: use the ROM loader, skip the RAM stub upload — fixes 'Failed to write to target RAM / Checksum error'"><input type="checkbox" id="fnostub"> no-stub</label>
    <button id="freadflash" title="Read the device's ENTIRE flash to a .bin backup (esptool read_flash 0 ALL) — saved to ~/Tasmota_Workbench_Backups/. No firmware file needed.">⬇ Read flash → backup</button>
    <span style="color:var(--mut);font-size:12px">for ESP32-S3 prefer
      the &ldquo;USB JTAG/serial debug unit&rdquo; port</span>
    <span id="noesptool" class="hide" style="color:var(--err);
      font-size:12px">esptool not installed —
      <button id="espinstall" style="padding:3px 8px">Install esptool
      (isolated)</button>
      <a href="https://tasmota.github.io/install/" target="_blank"
        style="color:#64b4ff">or use the Tasmota Web Installer ↗</a>
      <span style="color:var(--mut)">· no esptool needed for
      <b>OTA</b> (device already on WiFi)</span></span>
  </span>
  <span id="gOta" class="grp">
    <label>Device</label>
    <select id="hostsel" title="Tasmota devices found on the LAN"
      style="min-width:170px"><option value="">— scan the LAN —</option></select>
    <button id="hostscan" title="Scan this subnet for Tasmota devices">⟳ Scan</button>
    <input id="host" placeholder="or type 192.168.x.x / name"
      autocomplete="off" style="min-width:150px">
    <input id="fwpass" type="password" placeholder="WebPassword (if set)"
      style="width:150px" autocomplete="off">
  </span>
  <button id="flashgo" class="go">Flash</button>
  <button id="flashcancel" class="stop hide">Cancel</button>
  <progress id="fwpct" max="100" value="0" class="hide"></progress>
  <span id="fwstat" style="color:var(--mut);font-size:12px"></span>
  <div id="devinfo"></div>
  </div>
  <div id="scanwrap" class="hide">
    <div style="margin:4px 0;display:flex;gap:8px;align-items:center;flex-wrap:wrap">
      <button id="backupAll" title="Konfigurations-Dump (.dmp) ALLER gefundenen Geräte in einen Backup-Ordner sichern">💾 Backup all (.dmp)</button>
      <button id="scanxlsx" title="Die komplette Geräte-Scan-Matrix als Tabellendatei (.xlsx) speichern — öffnet in Excel/Numbers">📊 Export XLSX</button>
      <span id="backupAllStat" style="color:var(--mut);font-size:12px"></span>
      <span id="udpStat" style="color:var(--mut);font-size:12px"></span>
    </div>
    <table id="scantbl">
    <thead><tr><th>IP</th><th>Name</th><th>Hostname</th>
      <th title="Access Point / Repeater, an dem das Gerät hängt (letzte drei BSSID-Bytes; Namen mit ✎ vergeben)">AP</th><th title="Sendet das Gerät seine UDP-Variablen (239.255.255.250:1999)? ok = gehört · stumm = hat früher gesendet, jetzt nichts mehr · ? = noch zu kurz gelauscht · – = sendet nicht">UDP</th><th>CPU</th>
      <th>Tasmota</th><th title="Scripter (USE_SCRIPT) verfügbar">Scripter</th><th title="TinyC (xdrv_124) verfügbar">TinyC</th><th title="TinyC-Firmwareversion (release aus /tc_api) — um zu sehen, ob die Fragmentierung an der Version hängt">TC-Ver</th><th title="Berry (USE_BERRY) verfügbar">Berry</th>
      <th>Flash</th><th title="Freier Programm-Flash (OTA-Platz)">Free</th>
      <th title="Freier Heap (RAM)">Heap</th><th title="Heap-Fragmentierung — nur TinyC-Geräte melden sie">Frag</th><th title="Größter zusammenhängender freier Block (aus Heap+Frag berechnet) — die relevante Kennzahl, nicht Frag%">MaxBlk</th><th title="Geladene/laufende TinyC-Slots — für die Multislot-vs-Fragmentierung-Analyse">Slots</th><th title="PSRAM gesamt / frei">PSRAM</th><th title="Uptime seit letztem Reboot — kurz = kürzlich neu gestartet/abgestürzt">Uptime</th>
      <th>Sensors / Outputs</th><th>Partitions</th>
      <th></th><th>Tools</th></tr></thead>
    <tbody id="scanbody"></tbody></table></div>
  <!-- Per-device Tools panel (opened by the 🔧 Tools button in each row) -->
  <div id="dtmodal" class="hide" style="position:fixed;inset:0;background:rgba(0,0,0,.55);z-index:60;overflow:auto">
    <div style="background:var(--bg,#1e1e1e);border:1px solid rgba(128,128,128,.4);border-radius:10px;max-width:660px;width:92%;margin:36px auto;padding:14px;box-shadow:0 12px 44px rgba(0,0,0,.5)">
      <div style="margin-bottom:4px"><b>🔧 Device Tools — <span id="dt_ip"></span></b>
        <span id="dt_name" style="color:var(--mut)"></span>
        <button onclick="closeDevTools()" style="float:right">✕</button></div>
      <div id="dt_health" style="color:var(--mut);font-size:11px;margin:0 0 6px">…</div>
      <div style="margin:6px 0">
        <button onclick="dtBackup()" title="Volle Geräte-Konfiguration (/dl) als .dmp-Datei herunterladen">💾 Config-Backup (.dmp)</button>
        <span id="dt_bkstat" style="color:var(--mut);font-size:11px;margin-left:6px"></span>
      </div>
      <div style="margin:8px 0"><b>Template</b>
        <span id="dt_src" style="color:var(--mut);font-size:11px"></span>
        <textarea id="dt_tpl" spellcheck="false" placeholder='{&quot;NAME&quot;:&quot;...&quot;,&quot;GPIO&quot;:[...],&quot;FLAG&quot;:0,&quot;BASE&quot;:1}' style="width:100%;height:84px;font-family:monospace;font-size:11px;margin-top:4px;box-sizing:border-box"></textarea>
        <div style="margin-top:5px;display:flex;flex-wrap:wrap;gap:5px;align-items:center">
          Module <input id="dt_mod" type="number" value="0" style="width:58px">
          <button onclick="dtRead()">Vom Gerät lesen</button>
          <button onclick="dtSaveDisk()">Auf Disk speichern</button>
          <button onclick="dtLoadDisk()">Von Disk laden</button>
          <button onclick="dtWrite()" style="color:#e66;font-weight:bold">Auf Gerät schreiben</button>
        </div>
      </div>
      <div style="margin:11px 0 0"><b>SetOptions</b>
        <span id="dt_optsrc" style="color:var(--mut);font-size:11px"></span>
        <textarea id="dt_opts" spellcheck="false" placeholder="SetOption0 1&#10;SetOption3 0&#10;… (eine pro Zeile)" style="width:100%;height:70px;font-family:monospace;font-size:11px;margin-top:4px;box-sizing:border-box"></textarea>
        <div style="margin-top:5px;display:flex;flex-wrap:wrap;gap:5px;align-items:center">
          <button onclick="dtOptRead()" title="SetOption0..146 vom Gerät lesen (~10 s)">Vom Gerät lesen</button>
          <button onclick="dtOptSaveDisk()">Auf Disk speichern</button>
          <button onclick="dtOptLoadDisk()">Von Disk laden</button>
          <button onclick="dtOptWrite()" style="color:#e66;font-weight:bold" title="In Backlog-Bündeln anwenden; SetOption15/19/55 werden übersprungen, SetOption3 zuletzt">Auf Gerät schreiben</button>
        </div>
      </div>
      <div style="margin:11px 0 0"><b>Scripter</b>
        <span id="dt_scrsrc" style="color:var(--mut);font-size:11px"></span>
        <textarea id="dt_script" spellcheck="false" placeholder=">D&#10;>B&#10;… (Tasmota-Script)" style="width:100%;height:84px;font-family:monospace;font-size:11px;margin-top:4px;box-sizing:border-box"></textarea>
        <div style="margin-top:5px;display:flex;flex-wrap:wrap;gap:5px;align-items:center">
          <button onclick="dtScrRead()">Vom Gerät lesen</button>
          <button onclick="dtScrSaveDisk()">Auf Disk speichern</button>
          <button onclick="dtScrLoadDisk()">Von Disk laden</button>
          <button onclick="dtScrWrite()" style="color:#e66;font-weight:bold" title="Script hochladen und „Script on“ setzen">Auf Gerät schreiben</button>
        </div>
      </div>
      <div style="margin:11px 0 0"><b>Dateien</b>
        <span id="dt_fsinfo" style="color:var(--mut);font-size:11px"></span>
        <div style="margin-top:5px;display:flex;flex-wrap:wrap;gap:5px;align-items:center">
          <button onclick="dtFsList('/')" title="Geräte-Dateisystem (LittleFS/SD) auflisten">⟳ Liste</button>
          <button onclick="dtFsUpload()" title="Eine Datei vom Mac in den aktuellen Ordner hochladen">⬆ Hochladen</button>
          <span id="dt_fspath" style="color:var(--mut);font-size:11px"></span>
        </div>
        <div id="dt_fsbox" style="max-height:180px;overflow:auto;background:#111;border-radius:4px;margin-top:4px;font-size:11px"></div>
      </div>
      <div style="margin:11px 0 0"><b>Konsole</b>
        <div style="display:flex;gap:5px;margin-top:4px">
          <input id="dt_cmd" placeholder="Befehl, z.B. Status 0  ·  Enter = senden" onkeydown="if(event.key==='Enter')dtSend()" style="flex:1">
          <button onclick="dtSend()">Senden</button></div>
        <pre id="dt_out" style="max-height:170px;overflow:auto;background:#111;color:#ddd;padding:6px;font-size:11px;margin-top:4px;white-space:pre-wrap;border-radius:4px"></pre>
      </div>
    </div>
  </div>
  <input id="dt_file" type="file" accept=".json,.dat,.txt" style="display:none">
  <input id="dt_fsfile" type="file" style="display:none">
</div>
<div id="sharepanel" class="hide">
  <label title="Listen on multicast 239.255.255.250:1999 for this many seconds">Duration</label>
  <input id="shdur" type="number" min="1" max="600" value="30" style="width:78px">
  <button id="shstart" class="go">Start</button>
  <button id="shstop" class="stop hide">Stop</button>
  <span id="shstat" style="color:var(--mut);font-size:12px"></span>
  <progress id="shpct" max="100" value="0" class="hide" style="width:120px"></progress>
  <span style="flex:1"></span>
  <button id="shcsv" title="Download the current results as CSV" disabled>Export CSV</button>
</div>
<div id="log" class="" tabindex="0"></div>
<div id="sharemain" class="hide">
  <div id="shclash" class="hide"></div>
  <div id="shwrap"><table id="shtbl">
    <thead><tr><th>Device</th><th>IP</th><th>Global</th><th>Last value</th>
      <th>Type</th><th>Count</th><th>Age (s)</th></tr></thead>
    <tbody id="shbody"></tbody></table></div>
</div>
<div id="cmdbar">
  <input id="cmd" placeholder="type a command, Enter to send"
    autocomplete="off" disabled>
  <select id="eol" title="line ending appended to the command">
    <option value="crlf" selected>CR LF</option>
    <option value="lf">LF</option>
    <option value="cr">CR</option>
    <option value="">none</option>
  </select>
  <button id="send" disabled>Send</button>
</div>
<script>
const $=s=>document.querySelector(s);
const logEl=$('#log'), portEl=$('#port'), baudEl=$('#baud'),
      connEl=$('#conn'), msgEl=$('#msg'), dotEl=$('#dot'),
      cmdEl=$('#cmd'), sendEl=$('#send'), eolEl=$('#eol'),
      syslogEl=$('#syslog'), sportEl=$('#sport'),
      hostipEl=$('#hostip'), copyipEl=$('#copyip'),
      fwfileEl=$('#fwfile'), fmodeEl=$('#fmode'),
      flashgoEl=$('#flashgo'), flashcancelEl=$('#flashcancel'),
      freadflashEl=$('#freadflash'),
      fwpctEl=$('#fwpct'), fwstatEl=$('#fwstat'), fwinfoEl=$('#fwinfo');
let cmdHist=[], histIdx=0, prefsApplied=false, syslogOn=false,
    fwReady=false, flashing=false, fwName='', fwKind='', fwOffset='';
let connected=false, since=0, total=0, dropped=0, pollTimer=null,
    MAXDOM=50000;   // keep huge but bounded scrollback in the DOM

[300,1200,2400,4800,9600,19200,38400,57600,74880,115200,230400,
 460800,921600,1500000].forEach(b=>{
  const o=document.createElement('option');o.value=b;o.textContent=b;
  if(b===115200)o.selected=true;baudEl.appendChild(o);});

async function loadPorts(){
  try{
    const r=await fetch('/api/ports'); const ps=await r.json();
    const keep=portEl.value;
    portEl.innerHTML='';
    if(!ps.length){
      const o=document.createElement('option');
      o.textContent='(no serial ports — is pyserial installed?)';
      o.value='';portEl.appendChild(o);
    }
    ps.forEach(p=>{const o=document.createElement('option');
      o.value=p.device;
      o.textContent=p.device+(p.desc?'  —  '+p.desc:'');
      portEl.appendChild(o);});
    if(keep)portEl.value=keep;
    const fpEl=$('#fport');               // mirror the same ports into the
    if(fpEl){ const k=fpEl.value;         // serial-flash Port picker (Devices)
      fpEl.innerHTML=portEl.innerHTML;
      if(k&&[...fpEl.options].some(o=>o.value===k)) fpEl.value=k; }
    if(!prefsApplied){
      prefsApplied=true;
      try{
        const pr=await(await fetch('/api/prefs')).json();
        if(pr.device&&[...portEl.options].some(o=>o.value===pr.device))
          portEl.value=pr.device;
        if(pr.baud&&[...baudEl.options].some(o=>+o.value===+pr.baud))
          baudEl.value=pr.baud;
        if(pr.sport) sportEl.value=pr.sport;
      }catch(e){}
    }
  }catch(e){
    portEl.innerHTML='';
    const o=document.createElement('option');
    o.textContent='(port list failed: '+e+')';o.value='';
    portEl.appendChild(o);
  }
}

const _enc=new TextEncoder();
function toHex(s){return Array.from(_enc.encode(s),
  b=>b.toString(16).padStart(2,'0')).join(' ');}
function hexMode(){return $('#hex').checked;}
function render(span){
  const h=hexMode();
  span.textContent = h ? (span.dataset.h || toHex(span.dataset.x||''))
                       : (span.dataset.x||'');
}

function setStat(on,t){dotEl.classList.toggle('on',on);msgEl.textContent=t;}

function append(lines){
  if(!lines.length)return;
  const atBottom = logEl.scrollHeight-logEl.scrollTop-logEl.clientHeight<40;
  const frag=document.createDocumentFragment();
  for(const ln of lines){
    const d=document.createElement('div');d.className='l';
    const t=document.createElement('span');t.className='t';t.textContent=ln.t;
    d.appendChild(t);
    if(ln.src){const s=document.createElement('span');s.className='s';
      s.textContent=ln.src;d.appendChild(s);}
    const x=document.createElement('span');x.className=ln.d;
    x.dataset.x=ln.x; if(ln.h)x.dataset.h=ln.h; render(x);
    d.appendChild(x);frag.appendChild(d);
  }
  logEl.appendChild(frag);
  // trim DOM to MAXDOM lines (server keeps the full history for Save)
  let over=logEl.childElementCount-MAXDOM;
  while(over-->0 && logEl.firstChild) logEl.removeChild(logEl.firstChild);
  if($('#auto').checked && atBottom) logEl.scrollTop=logEl.scrollHeight;
}

async function poll(){
  try{
    const r=await fetch('/api/poll?since='+since);
    const j=await r.json();
    since=j.seq; total=j.total;
    connected=j.open; syslogOn=!!j.syslog;
    const parts=[];
    if(j.open) parts.push('● serial '+(j.dev||'')+' @ '+j.baud);
    if(j.syslog) parts.push('◆ syslog UDP '+j.sport);
    if(!j.open&&!j.syslog) parts.push('○ idle');
    setStat(j.open||j.syslog, parts.join('  ')
                    +'  |  '+total+' lines  '+
                    (j.rx_bytes||0)+' B'+
                    (j.dropped?('  ('+j.dropped+' rolled off)'):''));
    connEl.textContent=j.open?'Disconnect':'Connect';
    connEl.className=j.open?'stop':'go';
    syslogEl.textContent=j.syslog?'Stop':'Listen';
    syslogEl.className=j.syslog?'stop':'go';
    if(j.syslog&&+sportEl.value!==+j.sport) sportEl.value=j.sport;
    cmdEl.disabled=sendEl.disabled=!j.open;
    updateFlash(j);
    if(j.lines&&j.lines.length) append(j.lines);
  }catch(e){ setStat(false,'server unreachable'); }
}

connEl.onclick=async()=>{
  connEl.disabled=true;                 // ignore extra clicks while the op is in flight
  try{
    if(connected){ await fetch('/api/close',{method:'POST'}); }
    else{
      const dev=portEl.value;
      if(!dev){alert('Select a serial port');return;}
      const r=await fetch('/api/open',{method:'POST',
        headers:{'Content-Type':'application/json'},
        body:JSON.stringify({device:dev,baud:+baudEl.value})});
      const j=await r.json();
      if(!j.ok) alert('Open failed: '+(j.error||'unknown'));
    }
    await poll();                       // refresh state before re-enabling
  } finally { connEl.disabled=false; }
};
async function sendCmd(){
  const t=cmdEl.value;
  if(!t.length){return;}
  cmdEl.value='';
  cmdHist.push(t); histIdx=cmdHist.length;
  try{
    const r=await fetch('/api/send',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({text:t,eol:eolEl.value})});
    const j=await r.json();
    if(!j.ok) setStat(connected,'send failed: '+(j.error||'?'));
  }catch(e){ setStat(false,'server unreachable'); }
  poll();
}
sendEl.onclick=sendCmd;
cmdEl.addEventListener('keydown',e=>{
  if(e.key==='Enter'){e.preventDefault();sendCmd();}
  else if(e.key==='ArrowUp'){
    if(histIdx>0){histIdx--;cmdEl.value=cmdHist[histIdx]||'';}
    e.preventDefault();
  }else if(e.key==='ArrowDown'){
    if(histIdx<cmdHist.length){histIdx++;
      cmdEl.value=cmdHist[histIdx]||'';}
    e.preventDefault();
  }
});
async function loadHost(){
  try{
    const j=await(await fetch('/api/host')).json();
    hostipEl.innerHTML='';
    (j.ips||[]).forEach(e=>{const o=document.createElement('option');
      o.value=e.ip;
      o.textContent=e.ip+(e.label?'  ('+e.label+')':'')
        +(e.default?'  ✓ default':'');
      if(e.default)o.selected=true;
      hostipEl.appendChild(o);});
  }catch(e){}
}
async function copyIp(){
  const ip=hostipEl.value; if(!ip)return;
  try{ await navigator.clipboard.writeText(ip); }
  catch(e){ hostipEl.focus(); }
  const o=copyipEl.textContent; copyipEl.textContent='✓';
  setTimeout(()=>copyipEl.textContent=o,900);
}
copyipEl.onclick=copyIp;
syslogEl.onclick=async()=>{
  if(syslogOn){ await fetch('/api/syslog',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({action:'stop'})}); }
  else{
    const r=await fetch('/api/syslog',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({action:'start',port:+sportEl.value})});
    const j=await r.json();
    if(!j.ok) alert('Syslog: '+(j.error||'failed'));
  }
  poll();
};
$('#srcck').onchange=e=>logEl.classList.toggle('nosrc',!e.target.checked);

// ---- mode switch (Monitor  |  Devices · Scan & OTA  |  Shares) ----
function setMode(m){
  const dev   = (m==='dev');
  const share = (m==='share');
  const mon   = (!dev && !share);
  $('#monpanel').classList.toggle('hide', !mon);
  $('#devpanel').classList.toggle('hide', !dev);
  $('#sharepanel').classList.toggle('hide', !share);
  $('#cmdbar').classList.toggle('hide', !mon);           // command input = Monitor only
  $('#log').classList.toggle('hide', !mon);              // log area = Monitor tab only (else it steals the Devices/Shares height)
  $('#sharemain').classList.toggle('hide', !share);      // share table only under Shares
  $('#modeMon').classList.toggle('on',   mon);
  $('#modeDev').classList.toggle('on',   dev);
  $('#modeShare').classList.toggle('on', share);
  if(dev && $('#host').value.trim()) loadDevInfo();
  if(share) sharePoll();                                  // refresh state on entry
}
$('#modeMon').onclick   = ()=>setMode('mon');
$('#modeDev').onclick   = ()=>setMode('dev');
$('#modeShare').onclick = ()=>setMode('share');

// ---- share-protocol monitor ----
function escHtml(s){return String(s==null?'':s)
  .replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;')
  .replace(/"/g,'&quot;');}
// Stable per-source accent color: hash the IP into a hue, then pick a fixed
// pleasant saturation/lightness so colors are deterministic AND legible on the
// dark bg. Same source → same color forever, including across reloads.
function srcColor(src){
  let h=0; for(let i=0;i<src.length;i++) h=((h*31)+src.charCodeAt(i))>>>0;
  return 'hsl('+(h%360)+',55%,65%)';
}
let _sharePoll = null;
async function sharePoll(){
  try {
    const r = await fetch('/api/share/status');
    const s = await r.json();
    $('#shstat').textContent = s.status || 'idle';
    $('#shpct').classList.toggle('hide', !s.scanning);
    $('#shpct').value = s.progress || 0;
    $('#shstart').classList.toggle('hide',  s.scanning);
    $('#shstop' ).classList.toggle('hide', !s.scanning);
    $('#shcsv'  ).disabled = !(s.results && s.results.length);
    // Clash box
    const clash = $('#shclash');
    if(s.clashes && s.clashes.length){
      clash.classList.remove('hide');
      clash.innerHTML = '<b>'+s.clashes.length+' clash(es)</b> — same global emitted by &gt;1 device: '
        + s.clashes.map(c => escHtml(c.name)+' ('+c.sources.join(', ')+')').join('  ·  ');
    } else { clash.classList.add('hide'); clash.textContent=''; }
    // Rows — grouped by source IP, each source gets a stable hash-derived
    // accent color (left border + IP/Device text) so a scan of column 2 makes
    // the source obvious even before reading the text.
    const tb = $('#shbody');
    const clashNames = new Set((s.clashes||[]).map(c=>c.name));
    const rows = s.results||[];
    let prevSrc = null;
    tb.innerHTML = rows.map(r => {
      const c = srcColor(r.src);
      const newGroup = (r.src !== prevSrc); prevSrc = r.src;
      let cls = clashNames.has(r.name) ? 'clash' : '';
      if (newGroup) cls = cls ? cls + ' grp-start' : 'grp-start';
      return '<tr'+(cls?' class="'+cls+'"':'')
        + ' style="border-left-color:'+c+'">'
        + '<td class="dev" style="color:'+c+'">'+escHtml(r.device||'')+'</td>'
        + '<td class="src" style="color:'+c+'">'+escHtml(r.src)+'</td>'
        + '<td><b>'+escHtml(r.name)+'</b></td>'
        + '<td class="val" title="'+escHtml(r.value)+'">'+escHtml(r.value)+'</td>'
        + '<td class="type">'+escHtml(r.type)+'</td>'
        + '<td class="cnt">'+r.count+'</td>'
        + '<td class="age">'+r.last_age+'</td>'
        + '</tr>';
    }).join('');
    // Auto-repoll while scanning, then once more 1 s after done.
    if(s.scanning) _sharePoll = setTimeout(sharePoll, 1000);
    else { clearTimeout(_sharePoll); _sharePoll = null; }
  } catch(e){ /* server gone — leave UI as-is */ }
}
$('#shstart').onclick = async ()=>{
  const dur = Math.max(1, Math.min(600, +$('#shdur').value || 30));
  await fetch('/api/share/start',{method:'POST',headers:{'Content-Type':'application/json'},
                                   body:JSON.stringify({duration: dur})});
  sharePoll();
};
$('#shstop').onclick  = async ()=>{
  await fetch('/api/share/stop',{method:'POST'});
  sharePoll();
};
$('#shcsv').onclick   = ()=>{ window.location = '/api/share/csv'; };
$('#scanxlsx').onclick = ()=>{ window.location = '/api/scan/xlsx'; };

// ---- flasher ----
fmodeEl.onchange=()=>{
  const ota=fmodeEl.value==='ota';
  $('#gOta').classList.toggle('hide',!ota);
  $('#gSerial').classList.toggle('hide',ota);
};
fwfileEl.onchange=async()=>{
  const f=fwfileEl.files[0]; if(!f)return;
  fwinfoEl.textContent='uploading '+f.name+' …';
  const fd=new FormData(); fd.append('fw',f,f.name);
  try{
    const j=await(await fetch('/api/fw',{method:'POST',body:fd})).json();
    if(j.ok){fwReady=true; fwName=j.name||'';
      fwKind=j.kind||''; fwOffset=j.offset||'';
      if(fwOffset) $('#foffset').value=fwOffset;
      fwinfoEl.textContent=j.name+'  ('+j.size.toLocaleString()+' B)  — '
        +(j.note||'');
      fwinfoEl.style.color=(fwKind==='esp32-app'||fwKind==='unknown')
        ?'var(--err)':'var(--info)';}
    else{fwinfoEl.textContent='upload failed: '+(j.error||'?');}
  }catch(e){fwinfoEl.textContent='upload error: '+e;}
};
flashgoEl.onclick=async()=>{
  if(!fwReady){alert('Choose a firmware .bin first');return;}
  let url,bdy;
  if(fmodeEl.value==='ota'){
    const host=$('#host').value.trim();
    if(!host){alert('Enter the device IP/hostname');return;}
    if(!confirm('OTA-flash this device?\n\n'
      +(devinfoEl.textContent||host)
      +'\n\nThis overwrites its firmware.'))return;
    url='/api/flash/ota';
    bdy={host,user:'admin',password:$('#fwpass').value};
  }else{
    const fpEl=$('#fport');
    const port=fpEl.value;
    if(!port){alert('Select the serial Port in the Serial-flash group '
      +'first');return;}
    // Auto-detected image type decides the offset (no manual entry).
    if(fwKind==='esp32-app'){
      alert('This is an ESP32 APP-only image — it can NOT be '
        +'serial-flashed at a fixed offset (its app-partition offset '
        +'lives in the device partition table).\n\nUse the matching '
        +'*.factory.bin for serial flashing, or switch Mode to OTA '
        +'to push this image.');
      return;
    }
    if(fwKind==='unknown'){
      if(!confirm('Could not recognise this file as an ESP image. '
        +'Flash it anyway at '+$('#foffset').value+'?'))return;
    }
    const offset=fwOffset||$('#foffset').value;
    const warn=[];
    const sel=fpEl.options[fpEl.selectedIndex];
    const txt=(sel&&sel.textContent)||'';
    const hasJtag=[...fpEl.options].some(o=>/JTAG/i.test(o.textContent));
    if(!/JTAG/i.test(txt)&&hasJtag)
      warn.push('• For ESP32-S3 the "USB JTAG/serial debug unit" port '
        +'is far more reliable — a UART bridge often fails esptool\'s '
        +'stub upload (Checksum error). Consider selecting it.');
    if(!confirm('Serial-flash '+port+'?\n\nfile: '+fwName
      +'\noffset: '+offset+' (auto-detected: '+(fwKind||'?')+')'
      +'\n\nThis closes the monitor on that port and overwrites the '
      +'device (settings/filesystem may be lost).'
      +(warn.length?'\n\n⚠ '+warn.join('\n\n⚠ '):'')
      +'\n\nProceed?'))return;
    url='/api/flash/serial';
    bdy={port,baud:+$('#fbaud').value,offset:offset,
         erase:$('#ferase').checked,nostub:$('#fnostub').checked};
  }
  const j=await(await fetch(url,{method:'POST',
    headers:{'Content-Type':'application/json'},
    body:JSON.stringify(bdy)})).json();
  if(!j.ok) alert('Flash: '+(j.error||'failed'));
  poll();
};
flashcancelEl.onclick=()=>fetch('/api/flash/cancel',{method:'POST'});
freadflashEl.onclick=async()=>{
  // Read the WHOLE flash to a .bin backup — no firmware file needed, just a port.
  if(fmodeEl.value!=='serial'){
    alert('Switch Mode to "Serial (esptool)" to read the flash over USB.');
    return;}
  const port=$('#fport').value;
  if(!port){alert('Select the serial Port in the Serial-flash group first');
    return;}
  if(!confirm('Read the ENTIRE flash from '+port+' into a .bin backup?\n\n'
    +'• closes the serial monitor on that port\n'
    +'• reads the whole chip (esptool read_flash 0 ALL — a few MB, ~1-3 min)\n'
    +'• saves to ~/Tasmota_Workbench_Backups/ and reveals it in Finder\n\n'
    +'This only READS — the device is not modified. Proceed?'))return;
  const bdy={port,baud:+$('#fbaud').value,nostub:$('#fnostub').checked};
  const j=await(await fetch('/api/flash/read',{method:'POST',
    headers:{'Content-Type':'application/json'},
    body:JSON.stringify(bdy)})).json();
  if(!j.ok) alert('Read flash: '+(j.error||'failed'));
  poll();
};
document.addEventListener('click',e=>{
  if(e.target&&e.target.id==='espinstall'){
    e.target.disabled=true;
    fetch('/api/esptool/install',{method:'POST'}).catch(()=>{});
  }
});
const hostselEl=$('#hostsel'), hostscanEl=$('#hostscan'),
      devinfoEl=$('#devinfo');
let devTimer=null;
async function loadDevInfo(){
  const host=$('#host').value.trim();
  if(!host){devinfoEl.textContent='';devinfoEl.className='';return;}
  devinfoEl.className='';devinfoEl.textContent='querying '+host+' …';
  try{
    const u='/api/devinfo?host='+encodeURIComponent(host)
      +'&pw='+encodeURIComponent($('#fwpass').value||'');
    const d=await(await fetch(u)).json();
    if(d.ok){
      devinfoEl.className='ok';
      const flash=d.flash?(d.flash+' flash'
        +(d.appflash?' (app '+d.appflash
          +(d.free?', free '+d.free:'')+')':'')):'';
      devinfoEl.innerHTML='✓ <b>'+(d.name||d.host||host)+'</b>'
        +(d.hardware?' · <b>'+d.hardware+'</b>':'')
        +(d.cpufreq?' @'+d.cpufreq+'MHz':'')
        +(flash?' · '+flash:'')
        +(d.version?' · Tasmota '+d.version
            +(d.core?' ('+d.core+')':''):'')
        +' · '+(d.ip||host)+(d.mac?' · '+d.mac:'')
        +(d.uptime?' · up '+d.uptime:'')
        +(d.rssi!==''?' · RSSI '+d.rssi+'%':'')
        +'  — confirm this is the device you want to overwrite';
      if(d.parts&&d.parts.length){
        const fmt=k=>k>=1024?(Math.round(k/102.4)/10+' MB'):(k+' KB');
        devinfoEl.innerHTML+='<div class="parts">'+d.parts.map(p=>{
          const u=p.used!=null?' <span'+(p.used>=90
            ?' style="color:var(--err)"':'')+'>'+p.used+'%</span>':'';
          return '<b>'+p.name+'</b> '+fmt(p.kb)+u;
        }).join('  ·  ')+'</div>';
      }
    }else if(d.locked){
      devinfoEl.className='bad';
      devinfoEl.textContent='🔒 '+host+' needs its WebPassword '
        +'(enter it, then it re-checks)';
    }else{
      devinfoEl.className='bad';
      devinfoEl.textContent='✗ '+host+' — '+(d.error||'no response '
        +'(not a Tasmota device?)');
    }
  }catch(e){devinfoEl.className='bad';
    devinfoEl.textContent='✗ '+host+' — '+e;}
}
function devInfoSoon(ms){clearTimeout(devTimer);
  devTimer=setTimeout(loadDevInfo,ms||450);}
hostselEl.onchange=()=>{ if(hostselEl.value){
  $('#host').value=hostselEl.value; loadDevInfo(); } };
$('#host').addEventListener('input',()=>devInfoSoon());
$('#fwpass').addEventListener('change',loadDevInfo);
fmodeEl.addEventListener('change',()=>{ if(fmodeEl.value==='ota')
  loadDevInfo(); else {devinfoEl.textContent='';devinfoEl.className='';}});
const scanwrapEl=$('#scanwrap'), scanbodyEl=$('#scanbody');
function _fmtKB(k){return k>=1024?(Math.round(k/102.4)/10+' MB'):(k+' KB');}
function _esc(s){return String(s==null?'':s).replace(/[&<>"]/g,
  c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));}
function _capCell(v){
  if(v===true)  return '<span title="verfügbar" style="color:#3fb950;font-weight:bold">✓</span>';
  if(v===false) return '<span title="nicht kompiliert" style="color:var(--mut)">–</span>';
  return '<span title="unbekannt" style="color:var(--mut)">?</span>';
}
function _heapCell(d){                 // free heap, KB (StatusMEM.Heap)
  const k=d.heap;
  if(k==null||k==='') return '<span style="color:var(--mut)">–</span>';
  const c = k<12?'var(--err)':(k<24?'#e0a84e':'var(--fg)');
  const w = k<12?';font-weight:700':'';
  return '<span style="color:'+c+w+'">'+k+' KB</span>';
}
function _tcverCell(d){                // TinyC firmware release, TinyC only
  if(!d.tcver) return '<span style="color:var(--mut)" title="kein TinyC oder keine Versionsangabe">–</span>';
  return '<span title="TinyC-Release der Firmware">'+_esc(d.tcver)+'</span>';
}
function _fragCell(d){                 // heap fragmentation %, TinyC only
  const f=d.frag;
  if(f==null) return '<span style="color:var(--mut)" title="nur TinyC-Geräte melden Fragmentierung">–</span>';
  const c = f>=60?'var(--err)':(f>=40?'#e0a84e':'var(--fg)');
  const w = f>=60?';font-weight:700':'';
  return '<span style="color:'+c+w+'">'+f+'%</span>';
}
function _maxblkCell(d){               // largest contiguous free block, KB — the metric that actually matters
  // frag = 100 - maxblk*100/heap  ->  maxblk = heap*(100-frag)/100. Both already reported, so invert it.
  if(d.heap==null||d.heap===''||d.frag==null) return '<span style="color:var(--mut)" title="nur TinyC-Geräte melden Frag/MaxBlk">–</span>';
  const kb = Math.round(d.heap*(100-d.frag)/100);
  const c = kb<16?'var(--err)':(kb<24?'#e0a84e':'var(--fg)');
  const w = kb<16?';font-weight:700':'';
  return '<span style="color:'+c+w+'" title="größter zusammenhängender freier Block (aus Heap+Frag) — relevanter als Frag%; klein = Alloc-Fehler-Risiko">'+kb+' KB</span>';
}
function _slotsCell(d){                // # loaded TinyC slots (event-driven incl.), TinyC only
  const n=d.slots;
  if(n==null) return '<span style="color:var(--mut)" title="nur TinyC-Geräte">–</span>';
  const c = n>=4?'#e0a84e':'var(--fg)';   // many concurrent slots → amber
  return '<span style="color:'+c+'" title="geladene/laufende TinyC-Slots (event-driven inkl.)">'+n+'</span>';
}
function _psrCell(d){                  // PSRAM total / free (StatusMEM.PsrMax/PsrFree, KB)
  const mx=d.psrmax;
  if(!mx) return '<span style="color:var(--mut)" title="kein PSRAM">–</span>';
  const fr=d.psrfree||0;
  // total / free, one shared unit when both are MB (mirrors the flash size + free)
  const both = (mx>=1024 && fr>=1024)
    ? (Math.round(mx/102.4)/10+' / '+Math.round(fr/102.4)/10+' MB')
    : (_fmtKB(mx)+' / '+_fmtKB(fr));
  const c = (mx && fr/mx<0.1) ? 'var(--err)' : 'var(--fg)';   // <10% free → red
  return '<span style="color:'+c+'" title="gesamt '+_fmtKB(mx)+' · frei '+_fmtKB(fr)+'">'+both+'</span>';
}
function _uptimeCell(d){               // uptime since last reboot (StatusSTS.Uptime "DThh:mm:ss")
  const u=d.uptime; if(!u) return '<span style="color:var(--mut)">–</span>';
  const m=String(u).match(/(\d+)T(\d+):(\d+):(\d+)/);
  if(!m) return '<span title="'+_esc(String(u))+'">'+_esc(String(u))+'</span>';
  const dd=+m[1], hh=+m[2], mm=+m[3];
  const tot=dd*1440+hh*60+mm;          // total minutes
  let s; if(dd>0) s=dd+'d '+hh+'h'; else if(hh>0) s=hh+'h '+mm+'m'; else s=mm+'m';
  const c = tot<5?'var(--err)':(tot<60?'#e0a84e':'var(--fg)');   // <5m red, <1h amber → recent reboot
  const w = tot<5?';font-weight:700':'';
  return '<span style="color:'+c+w+'" title="'+_esc(String(u))+'">'+s+'</span>';
}
// ---- access point + UDP columns: refreshed live, no rescan needed ----
let scanLive={aps:{},udp:{},listening:null,error:''};
function _ago(s){return s<90?(s+' s'):(s<5400?(Math.round(s/60)+' min')
  :(s<172800?(Math.round(s/3600)+' h'):(Math.round(s/86400)+' Tagen')));}
function _apCell(d){
  if(!d.ap) return '<span style="color:var(--mut)" title="kein WLAN gemeldet (Kabel?)">–</span>';
  const nm=scanLive.aps[d.ap];
  const tip=d.bssid+(d.rssi!==''&&d.rssi!=null?(' · RSSI '+d.rssi+' %'):'')
    +(d.signal!==''&&d.signal!=null?(' · '+d.signal+' dBm'):'');
  return '<span title="'+_esc(tip)+'"'+(nm?'':' style="color:var(--mut)"')+'>'
    +_esc(nm||d.ap)+'</span> <span class="rn" data-f="ap" '
    +'title="Access Point benennen">✎</span>';
}
function _udpCell(d){
  const u=scanLive.udp[d.ip];
  if(scanLive.error) return '<span style="color:var(--mut)" title="Lauscher: '
    +_esc(scanLive.error)+'">?</span>';
  if(!u) return '<span style="color:var(--mut)">?</span>';
  const ago=u.age==null?'':('letztes Paket vor '+_ago(u.age));
  if(u.s==='ok')   return '<span style="color:#3fb950" title="'+ago+'">ok</span>';
  if(u.s==='mute') return '<span style="color:var(--err);font-weight:700" title="'
    +ago+' (Grenze '+_ago(u.limit)+')">stumm</span>';
  if(u.s==='deaf') return '<span style="color:var(--mut)" title="nicht feststellbar: '
    +'dieser Computer empfängt zurzeit von keinem Gerät UDP-Variablen'
    +(ago?(' · '+ago):'')+'">?</span>';
  if(u.s==='wait') return '<span style="color:var(--mut)" title="lausche erst seit '
    +_ago(scanLive.listening||0)+(ago?(' · '+ago):' · noch nichts gehört')+'">?</span>';
  return '<span style="color:var(--mut)" title="sendet keine UDP-Variablen">–</span>';
}
function _paintLive(){
  const by={}; (window.lastScanDevs||[]).forEach(d=>{by[d.ip]=d;});
  scanbodyEl.querySelectorAll('td[data-live]').forEach(td=>{
    const d=by[td.dataset.ip]; if(!d) return;
    const h=td.dataset.live==='ap'?_apCell(d):_udpCell(d);
    if(td._h!==h){ td._h=h; td.innerHTML=h; }
  });
  const us=(window.lastScanDevs||[]).map(d=>[d.ip,(scanLive.udp[d.ip]||{}).s]);
  const ok=us.filter(u=>u[1]==='ok').length, mute=us.filter(u=>u[1]==='mute');
  $('#udpStat').innerHTML=scanLive.error
    ?('UDP-Lauscher: '+_esc(scanLive.error))
    :scanLive.deaf
    ?'<span style="color:#e0a84e" title="Multicast 239.255.255.250:1999 kommt hier nicht an — '
      +'liegt am Netz (Router/Repeater) oder an der fehlenden Erlaubnis „Lokales Netzwerk“, '
      +'nicht an den einzelnen Geräten">⚠ UDP: dieser Computer empfängt zurzeit von keinem Gerät etwas</span>'
    :('UDP-Sender: '+ok+' ok'+(mute.length?(' · <b style="color:var(--err)">'
      +mute.length+' stumm: '+mute.map(u=>'.'+_esc(u[0].split('.').pop())).join(' ')
      +'</b>'):''));
}
async function refreshLive(){
  if(!(window.lastScanDevs||[]).length) return;
  try{ scanLive=await(await fetch('/api/scan/live')).json(); _paintLive(); }
  catch(e){}
}
setInterval(()=>{ if(scanwrapEl.offsetParent) refreshLive(); },5000);
async function renameAp(d){
  const nv=prompt('Name für Access Point '+d.bssid+' (leer = löschen):',
    scanLive.aps[d.ap]||'');
  if(nv===null) return;
  const r=await(await fetch('/api/ap/name',{method:'POST',
    headers:{'Content-Type':'application/json'},
    body:JSON.stringify({key:d.ap,name:nv})})).json();
  if(!r.ok){ alert('Access Point konnte nicht benannt werden'); return; }
  refreshLive();
}
function _nameCell(d){return '<b>'+_esc(d.name)+'</b> <span class="rn" '
  +'data-f="devicename" title="rename device name (instant)">✎</span>';}
function _hostCell(d){return _esc(d.host)+' <span class="rn" '
  +'data-f="hostname" title="rename hostname (reboots the device)">✎</span>';}
function _ipCell(d){const ip=_esc(d.ip);return '<a class="iplink" href="http://'+ip
  +'" target="_blank" rel="noopener" title="open http://'+ip+' in a browser tab" '
  +'onclick="event.stopPropagation()">'+ip+'</a>';}
function _cpuCell(d){
  const hw=d.hardware||'', u=hw.toUpperCase();
  let cls='cpu-32';
  if(u.includes('8266'))      cls='cpu-8266';
  else if(u.includes('C6'))   cls='cpu-c6';
  else if(u.includes('C2')||u.includes('C3')) cls='cpu-c3';
  else if(u.includes('S2'))   cls='cpu-s2';
  else if(u.includes('S3'))   cls='cpu-s3';
  const pill=hw?'<span class="cpu '+cls+'">'+_esc(hw)+'</span>':'';
  return pill+(d.cpufreq?' <span style="color:var(--mut)">@'+_esc(d.cpufreq)+'</span>':'');
}
function _freeCell(d){
  const s=d.free||''; if(!s) return '';
  const m=s.match(/([\d.]+)\s*(KB|MB)/i); let cls='';
  if(m){let kb=parseFloat(m[1]); if(/MB/i.test(m[2])) kb*=1024;
    cls = kb<20?'free-low':(kb<45?'free-warn':'free-ok');}
  return '<span class="'+cls+'">'+_esc(s)+'</span>';
}
const _SENS_ICON={temperature:'🌡',humidity:'💧',pressure:'⏲',illuminance:'💡',
  co2:'CO₂',voc:'VOC',pm25:'PM2.5',pm10:'PM10',pm1:'PM1',co:'CO',
  voltage:'V',current:'A',power:'⚡',energy:'∑',distance:'↔'};
const _LIGHT_LBL={onoff:'lamp',dim:'lamp·dim',cct:'lamp·CCT',
  rgb:'lamp·RGB',rgbw:'lamp·RGBW',rgbcct:'lamp·RGBCCT'};
function _pill(txt,bg){return '<span style="display:inline-block;padding:1px 5px;'
  +'margin:1px;border-radius:8px;background:'+bg+';font-size:11px;'
  +'white-space:nowrap">'+_esc(txt)+'</span>';}
function _actPills(acts,tip){
  if(!acts||!acts.length) return '';
  const light=acts.find(a=>a.type==='light'), relays=acts.filter(a=>a.type==='relay');
  let out=[];
  if(light){
    let lbl='💡 '+(_LIGHT_LBL[light.subtype]||'lamp');
    if(light.dimmer!=null) lbl+=' '+light.dimmer+'%';
    out.push(_pill(lbl,'#1d4d2a'));         // green = light
    tip.push(light.filter+' = '+(light.state==null?'?':light.state)
      +' ('+light.subtype+(light.dimmer!=null?(', dim '+light.dimmer+'%'):'')+')');
  }
  if(relays.length){
    const on=relays.filter(r=>r.state==='ON').length;
    out.push(_pill('⏻ relay ×'+relays.length+(on?(' · '+on+' on'):''),'#5a4310')); // amber = relay
    relays.forEach(r=>tip.push(r.filter+' = '+(r.state==null?'?':r.state)));
  }
  return out.join(' ');
}
function _sensorsCell(d){
  const ss=d.sensors||[], tip=[];
  const acts=_actPills(d.actuators, tip);
  const grp={};
  ss.forEach(s=>{ (grp[s.type]=grp[s.type]||[]).push(s);
    tip.push(s.filter+' = '+s.value+(s.unit?(' '+s.unit):''));});
  const sens=Object.keys(grp).map(t=>{
    const n=grp[t].length;
    return _pill((_SENS_ICON[t]||t)+(n>1?(' ×'+n):''),'#2a3550');  // blue = sensor
  }).join(' ');
  const body=[acts,sens].filter(Boolean).join(' ');
  if(!body) return '<span style="color:var(--mut)">—</span>';
  return '<span title="'+_esc(tip.join('\n'))+'">'+body+'</span>';
}
function selectDevice(ip,tr){
  $('#host').value=ip;
  [...scanbodyEl.children].forEach(r=>r.classList.remove('sel'));
  if(tr) tr.classList.add('sel');
  loadDevInfo();
}
function renderScanTable(devs){
  window.lastScanDevs = devs || [];     // remembered for fleet actions (Backup all)
  scanbodyEl.innerHTML='';
  if(!devs||!devs.length){
    scanbodyEl.innerHTML='<tr><td colspan="23" style="color:var(--mut);'
      +'padding:9px;white-space:normal">No Tasmota devices answered on '
      +'this subnet.<br>• Check the <b>LogHost</b> IP (top bar) is on the '
      +'same LAN as your devices.<br>• If you opened <b>Tasmota Workbench.app</b> '
      +'from Finder, macOS may be blocking its LAN access — enable it under '
      +'<b>System Settings → Privacy &amp; Security → Local Network</b> '
      +'(Tasmota Workbench / Python) and relaunch, <i>or</i> just run '
      +'<b>Tasmota Workbench.command</b> from Terminal (which already has '
      +'Local-Network access).</td></tr>';
    scanwrapEl.classList.remove('hide');
    return;
  }
  devs.forEach(d=>{
    const tr=document.createElement('tr');
    if(d.ok===false){
      const why=d.locked?'🔒 locked — type WebPassword below + rescan'
        :('✗ '+(d.error||'no Status'));
      tr.innerHTML='<td>'+_ipCell(d)+'</td><td><b>'+(d.name||'')+'</b></td>'
        +'<td class="lk" colspan="21">'+why+'</td>';
    }else{
      const parts=(d.parts||[]).map(p=>{
        let u='';
        if(p.used!=null){const c=p.used>=90?'pu-hi':(p.used>=75?'pu-warn':'');
          u=' <span class="'+c+'">'+p.used+'%</span>';}
        return '<b>'+_esc(p.name)+'</b> '+_fmtKB(p.kb)+u;
      }).join(' · ') || '—';
      tr.innerHTML='<td>'+_ipCell(d)+'</td>'
        +'<td>'+_nameCell(d)+'</td>'
        +'<td>'+_hostCell(d)+'</td>'
        +'<td data-live="ap" data-ip="'+_esc(d.ip)+'">'+_apCell(d)+'</td>'
        +'<td data-live="udp" data-ip="'+_esc(d.ip)+'" style="text-align:center">'+_udpCell(d)+'</td>'
        +'<td>'+_cpuCell(d)+'</td>'
        +'<td>'+_esc(d.version)+(d.core?' <span style="color:var(--mut)">('+_esc(d.core)+')</span>':'')+'</td>'
        +'<td style="text-align:center">'+_capCell(d.scripter)+'</td>'
        +'<td style="text-align:center">'+_capCell(d.tinyc)+'</td>'
        +'<td style="text-align:center">'+_tcverCell(d)+'</td>'
        +'<td style="text-align:center">'+_capCell(d.berry)+'</td>'
        +'<td style="color:var(--mut)">'+_esc(d.flash)+'</td>'
        +'<td>'+_freeCell(d)+'</td>'
        +'<td>'+_heapCell(d)+'</td>'
        +'<td style="text-align:center">'+_fragCell(d)+'</td>'
        +'<td style="text-align:center">'+_maxblkCell(d)+'</td>'
        +'<td style="text-align:center">'+_slotsCell(d)+'</td>'
        +'<td>'+_psrCell(d)+'</td>'
        +'<td style="text-align:center">'+_uptimeCell(d)+'</td>'
        +'<td>'+_sensorsCell(d)+'</td>'
        +'<td class="parts">'+parts+'</td>'
        +'<td><button class="go">OTA ▸</button></td>'
        +'<td><button class="tdev" title="Geräte-Werkzeuge: Template lesen/schreiben, auf Disk speichern, Konsole">🔧 Tools</button></td>';
    }
    tr.onclick=(e)=>{
      const cl=(e.target&&e.target.classList)||{contains:()=>false};
      if(cl.contains('rn')&&e.target.dataset.f==='ap'){ renameAp(d); return; }
      if(cl.contains('rn')){ startRename(d, e.target.dataset.f, tr); return; }  // ✎ pencil
      if(cl.contains('tdev')){ openDevTools(d); return; } // 🔧 device tools panel
      selectDevice(d.ip,tr);
      if(cl.contains('go')){     // only the OTA button flashes
        if(!fwReady){alert('Choose a firmware .bin first (top of the '
          +'Flash bar), then click OTA on the device.');return;}
        flashgoEl.click();           // confirms, then OTAs $('#host')
      }
    };
    scanbodyEl.appendChild(tr);
  });
  scanwrapEl.classList.remove('hide');
}
function startRename(d, field, tr){
  const isHost = field==='hostname';
  const cur = isHost ? (d.host||'') : (d.name||'');
  const nv = prompt('New '+(isHost
      ? 'hostname for '+d.ip+'  (A–Z a–z 0–9 - only; the device REBOOTS):'
      : 'device name for '+d.ip+' :'), cur);
  if(nv===null) return;
  const v=nv.trim();
  if(!v || v===cur) return;
  if(isHost && !confirm('Set hostname of '+d.ip+' to "'+v+'"?\n\n'
      +'The device will REBOOT to apply it (brief WLAN drop).')) return;
  applyRename(d, field, v, tr);
}
async function applyRename(d, field, value, tr){
  try{
    const j=await(await fetch('/api/rename',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:d.ip,field:field,value:value,
        password:$('#fwpass').value||''})})).json();
    if(!j.ok){ alert('Rename failed: '+(j.locked
      ?'WebPassword required — type it in the Flash bar and retry'
      :(j.error||'unknown'))); return; }
    if(field==='hostname'){
      d.host=j.value;
      tr.children[2].innerHTML=_hostCell(d)
        +' <i style="color:var(--mut)">rebooting… rescan in ~20 s</i>';
    }else{
      d.name=j.value;
      tr.children[1].innerHTML=_nameCell(d);
    }
  }catch(e){ alert('Rename error: '+e); }
}
// ── Per-device Tools panel: read/write Template, save to disk, command console ──
let dtDev = null;   // device the panel is bound to {ip,name,...}
function _tplPw(){ return ($('#fwpass')&&$('#fwpass').value)||''; }
function openDevTools(d){
  dtDev = d;
  $('#dt_ip').textContent = d.ip;
  $('#dt_name').textContent = d.name ? '('+d.name+')' : '';
  $('#dt_out').textContent = '';
  // reset all panels so stale data from a previous device can't leak across
  $('#dt_tpl').value=''; $('#dt_mod').value='0'; $('#dt_src').textContent='';
  $('#dt_opts').value=''; $('#dt_optsrc').textContent='';
  $('#dt_script').value=''; $('#dt_scrsrc').textContent='';
  $('#dt_bkstat').textContent='';
  dtFsPath='/'; $('#dt_fsinfo').textContent=''; $('#dt_fspath').textContent='';
  $('#dt_fsbox').innerHTML='<div style="padding:6px;color:#888">„⟳ Liste“ drücken</div>';
  $('#dt_health').textContent='…';
  $('#dtmodal').classList.remove('hide');
  dtLoadHealth();
  $('#dt_cmd').focus();
}
function closeDevTools(){ $('#dtmodal').classList.add('hide'); }
// ── disk helpers (text blobs) shared by SetOptions + Scripter panels ──
function _dtDownload(text, fname){
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([text],{type:'text/plain'}));
  a.download=fname; a.click();
}
function _dtPickFile(accept, cb){
  const inp=$('#dt_file'); inp.value=''; inp.accept=accept;
  inp.onchange=()=>{ const f=inp.files[0]; if(!f) return;
    const r=new FileReader(); r.onload=()=>cb(r.result, f.name); r.readAsText(f); };
  inp.click();
}
async function dtLoadHealth(){
  if(!dtDev) return;
  try{
    const j=await(await fetch('/api/health?host='+encodeURIComponent(dtDev.ip)
      +'&pw='+encodeURIComponent(_tplPw()))).json();
    if(!j.ok){ $('#dt_health').textContent = j.locked?'(WebPassword nötig für Status)':''; return; }
    $('#dt_health').textContent =
      'Uptime '+(j.uptime||'?')+'  ·  BootCount '+(j.bootcount!=null?j.bootcount:'?')
      +'  ·  Restart: '+(j.restart||'?');
  }catch(e){ $('#dt_health').textContent=''; }
}
// ── Config backup (.dmp) ──
async function dtBackup(){
  if(!dtDev) return;
  const st=$('#dt_bkstat'); st.textContent='lade /dl …';
  try{
    const j=await(await fetch('/api/backup',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:dtDev.ip,password:_tplPw()})})).json();
    if(!j.ok){ st.textContent=''; alert(j.locked?'WebPassword nötig (Flash-Balken)'
      :('Backup fehlgeschlagen: '+(j.error||'?'))); return; }
    const bin=atob(j.b64), arr=new Uint8Array(bin.length);
    for(let i=0;i<bin.length;i++) arr[i]=bin.charCodeAt(i);
    const a=document.createElement('a');
    a.href=URL.createObjectURL(new Blob([arr],{type:'application/octet-stream'}));
    a.download=dtDev.ip.replace(/[.:]/g,'_')+'.dmp'; a.click();
    st.textContent='✓ '+j.size+' B gespeichert';
  }catch(e){ st.textContent=''; alert('Backup-Fehler: '+e); }
}
// ── SetOptions read / apply / disk ──
async function dtOptRead(){
  if(!dtDev) return;
  $('#dt_optsrc').textContent='lese SetOptions … (~10 s)';
  try{
    const j=await(await fetch('/api/getoptions',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:dtDev.ip,password:_tplPw()})})).json();
    if(!j.ok){ $('#dt_optsrc').textContent=''; alert(j.locked?'WebPassword nötig (Flash-Balken)'
      :('Lesen fehlgeschlagen: '+(j.error||'?'))); return; }
    $('#dt_opts').value=j.text;
    $('#dt_optsrc').textContent=j.count+' Optionen von '+dtDev.ip;
  }catch(e){ $('#dt_optsrc').textContent=''; alert('Lesen-Fehler: '+e); }
}
async function dtOptWrite(){
  if(!dtDev) return;
  const text=$('#dt_opts').value.trim();
  if(!text){ alert('SetOptions sind leer — erst lesen oder von Disk laden.'); return; }
  if(!confirm('SetOptions auf '+dtDev.ip+' anwenden?\n\n'
    +'In Backlog-Bündeln; SetOption15/19/55 werden übersprungen, SetOption3 zuletzt.')) return;
  $('#dt_optsrc').textContent='schreibe …';
  try{
    const j=await(await fetch('/api/setoptions',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:dtDev.ip,text:text,password:_tplPw()})})).json();
    if(!j.ok){ $('#dt_optsrc').textContent=''; alert(j.locked?'WebPassword nötig'
      :('Schreiben fehlgeschlagen: '+(j.error||'?'))); return; }
    $('#dt_optsrc').textContent='✓ '+j.applied+' angewendet'
      +(j.skipped&&j.skipped.length?(' · übersprungen: '+j.skipped.join(',')):'');
  }catch(e){ $('#dt_optsrc').textContent=''; alert('Schreiben-Fehler: '+e); }
}
function dtOptSaveDisk(){
  const t=$('#dt_opts').value.trim();
  if(!t){ alert('SetOptions sind leer.'); return; }
  _dtDownload(t, (dtDev?dtDev.ip.replace(/[.:]/g,'_'):'device')+'.setoptions');
}
function dtOptLoadDisk(){
  _dtPickFile('.setoptions,.txt',(text,name)=>{
    $('#dt_opts').value=text; $('#dt_optsrc').textContent='geladen: '+name; });
}
// ── Scripter read / write / disk ──
async function dtScrRead(){
  if(!dtDev) return;
  $('#dt_scrsrc').textContent='lese Script …';
  try{
    const j=await(await fetch('/api/getscript',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:dtDev.ip,password:_tplPw()})})).json();
    if(!j.ok){ $('#dt_scrsrc').textContent=''; alert(j.locked?'WebPassword nötig (Flash-Balken)'
      :('Lesen fehlgeschlagen: '+(j.error||'?'))); return; }
    $('#dt_script').value=j.script;
    $('#dt_scrsrc').textContent=j.script.length+' Zeichen von '+dtDev.ip;
  }catch(e){ $('#dt_scrsrc').textContent=''; alert('Lesen-Fehler: '+e); }
}
async function dtScrWrite(){
  if(!dtDev) return;
  const script=$('#dt_script').value;
  if(!script.trim()){ alert('Script ist leer — erst lesen oder von Disk laden.'); return; }
  if(!confirm('Script auf '+dtDev.ip+' hochladen und „Script on“ setzen?\n\n'
    +'Das bestehende Script wird überschrieben.')) return;
  $('#dt_scrsrc').textContent='schreibe …';
  try{
    const j=await(await fetch('/api/setscript',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:dtDev.ip,script:script,password:_tplPw()})})).json();
    if(!j.ok){ $('#dt_scrsrc').textContent=''; alert(j.locked?'WebPassword nötig'
      :('Schreiben fehlgeschlagen: '+(j.error||'?'))); return; }
    $('#dt_scrsrc').textContent='✓ hochgeladen + Script on';
  }catch(e){ $('#dt_scrsrc').textContent=''; alert('Schreiben-Fehler: '+e); }
}
function dtScrSaveDisk(){
  const t=$('#dt_script').value;
  if(!t.trim()){ alert('Script ist leer.'); return; }
  _dtDownload(t, (dtDev?dtDev.ip.replace(/[.:]/g,'_'):'device')+'.script');
}
function dtScrLoadDisk(){
  _dtPickFile('.script,.txt',(text,name)=>{
    $('#dt_script').value=text; $('#dt_scrsrc').textContent='geladen: '+name; });
}
async function dtRead(){
  if(!dtDev) return;
  const u='/api/template?host='+encodeURIComponent(dtDev.ip)
    +'&pw='+encodeURIComponent(_tplPw());
  try{
    const j=await(await fetch(u)).json();
    if(!j.ok){ alert(j.locked?'WebPassword nötig (Flash-Balken)'
      :('Lesen fehlgeschlagen: '+(j.error||'?'))); return; }
    $('#dt_tpl').value = JSON.stringify(j.template);
    $('#dt_mod').value = j.module;
    $('#dt_src').textContent = 'gelesen von '+dtDev.ip;
  }catch(e){ alert('Lesen-Fehler: '+e); }
}
function _dtTplObj(){
  const t=$('#dt_tpl').value.trim();
  if(!t){ alert('Template ist leer — erst „Vom Gerät lesen“ oder „Von Disk laden“.'); return null; }
  try{ return JSON.parse(t); }catch(e){ alert('Template-JSON ungültig: '+e); return null; }
}
function dtSaveDisk(){
  const tpl=_dtTplObj(); if(!tpl) return;
  const mod=Number($('#dt_mod').value||'0');
  const blob=new Blob([JSON.stringify({template:tpl,module:mod},null,2)],
                      {type:'application/json'});
  const a=document.createElement('a');
  a.href=URL.createObjectURL(blob);
  a.download=(dtDev?dtDev.ip:'device')+'.template.json';
  a.click();
}
function dtLoadDisk(){
  const inp=$('#dt_file'); inp.value='';
  inp.onchange=()=>{
    const f=inp.files[0]; if(!f) return;
    const r=new FileReader();
    r.onload=()=>{ try{
        const o=JSON.parse(r.result);
        const tpl=(o&&o.template)||o;
        $('#dt_tpl').value=JSON.stringify(tpl);
        if(o&&o.module!=null) $('#dt_mod').value=o.module;
        $('#dt_src').textContent='geladen: '+f.name;
      }catch(e){ alert('Datei ist kein gültiges Template-JSON: '+e); } };
    r.readAsText(f);
  };
  inp.click();
}
function dtWrite(){
  if(!dtDev) return;
  const tpl=_dtTplObj(); if(!tpl) return;
  const mod=Number($('#dt_mod').value||'0');
  if(!confirm('Template + Module ('+mod+') auf '+dtDev.ip+' schreiben?\n\n'
    +'Die Hardware-Konfiguration wird überschrieben.')) return;
  dtRunCmd('Backlog Template '+JSON.stringify(tpl)+'; Module '+mod,
           'Template geschrieben');
}
function dtSend(){
  const c=$('#dt_cmd').value.trim(); if(!c) return;
  $('#dt_cmd').value='';
  dtRunCmd(c, null);
}
async function dtRunCmd(cmd, okmsg){
  if(!dtDev) return;
  const out=$('#dt_out');
  out.textContent += '> '+cmd+'\n';
  try{
    const j=await(await fetch('/api/cmd',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:dtDev.ip,cmd:cmd,password:_tplPw()})})).json();
    if(!j.ok){ out.textContent += '✗ '+(j.locked?'WebPassword nötig':(j.error||'?'))+'\n'; }
    else{ out.textContent += (j.reply||'(ok)')+'\n';
          if(okmsg) out.textContent += '✓ '+okmsg+'\n'; }
  }catch(e){ out.textContent += '✗ '+e+'\n'; }
  out.scrollTop = out.scrollHeight;
}
// ── Geräte-Dateisystem (UFS: LittleFS / SD): auflisten, herunter-/hochladen, löschen ──
let dtFsPath='/';
function _fmtKB(kb){ return kb>=1024 ? (kb/1024).toFixed(1)+' MB' : (kb||0)+' KB'; }
function _fsGetUrl(path){
  return '/api/fs/get?host='+encodeURIComponent(dtDev.ip)
    +'&pw='+encodeURIComponent(_tplPw())+'&path='+encodeURIComponent(path);
}
async function dtFsList(path){
  if(!dtDev) return;
  if(path!=null) dtFsPath = path||'/';
  const box=$('#dt_fsbox');
  box.innerHTML='<div style="padding:6px;color:#888">lade …</div>';
  try{
    const j=await(await fetch('/api/fs/list',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({host:dtDev.ip,path:dtFsPath,password:_tplPw()})})).json();
    if(!j.ok){ box.innerHTML=''; alert(j.locked?'WebPassword nötig (Flash-Balken)'
      :('Liste fehlgeschlagen: '+(j.error||'?'))); return; }
    if(j.type===0){ box.innerHTML='<div style="padding:6px;color:#888">'
      +'kein Dateisystem auf diesem Gerät</div>';
      $('#dt_fsinfo').textContent=''; $('#dt_fspath').textContent=''; return; }
    $('#dt_fsinfo').textContent=' · '+(j.type===1?'SD':'Flash')+'  '
      +_fmtKB(j.free_kb)+' frei / '+_fmtKB(j.total_kb)
      +(j.flat?'  · ältere Firmware: ganze Liste':'');
    dtFsPath = j.path||'/';
    $('#dt_fspath').textContent = j.flat ? '' : ('Pfad: '+dtFsPath);
    let html='<table style="width:100%;border-collapse:collapse">';
    if(!j.flat && dtFsPath!=='/'){
      const up=dtFsPath.replace(/\/[^/]*$/,'')||'/';
      html+='<tr><td colspan="4" style="padding:3px 6px;cursor:pointer;color:#6cf" '
        +'onclick="dtFsList(\''+_esc(up)+'\')">⬆ ..</td></tr>';
    }
    for(const e of j.entries){
      const full=e.path||((dtFsPath==='/'?'':dtFsPath)+'/'+e.name);
      const label=j.flat?full:e.name;     // flat mode shows the full path
      if(e.dir){
        html+='<tr><td colspan="3" style="padding:3px 6px;cursor:pointer;color:#6cf" '
          +'onclick="dtFsList(\''+_esc(full)+'\')">📁 '+_esc(e.name)+'</td><td></td></tr>';
      }else{
        html+='<tr><td style="padding:3px 6px">📄 '+_esc(label)+'</td>'
          +'<td style="padding:3px 6px;color:#888;text-align:right;white-space:nowrap">'
          +e.size.toLocaleString()+' B</td>'
          +'<td style="padding:3px 6px;color:#888;white-space:nowrap">'+_esc(e.date||'')+'</td>'
          +'<td style="padding:3px 6px;white-space:nowrap">'
          +'<a title="Herunterladen" style="text-decoration:none" href="'+_fsGetUrl(full)+'">⬇</a> '
          +'<span title="Löschen" style="cursor:pointer" onclick="dtFsDel(\''+_esc(full)+'\')">🔥</span>'
          +'</td></tr>';
      }
    }
    html+='</table>';
    box.innerHTML = j.entries.length ? html
      : '<div style="padding:6px;color:#888">(keine Dateien)</div>';
  }catch(e){ box.innerHTML=''; alert('Liste-Fehler: '+e); }
}
function dtFsDel(path){
  if(!dtDev) return;
  if(!confirm('Datei auf dem Gerät löschen?\n\n'+path))return;
  fetch('/api/fs/del',{method:'POST',headers:{'Content-Type':'application/json'},
    body:JSON.stringify({host:dtDev.ip,path:path,password:_tplPw()})})
    .then(r=>r.json()).then(j=>{
      if(!j.ok){ alert('Löschen fehlgeschlagen: '+(j.locked?'WebPassword nötig':(j.error||'?'))); return; }
      dtFsList(dtFsPath);
    }).catch(e=>alert('Löschen-Fehler: '+e));
}
function dtFsUpload(){
  if(!dtDev) return;
  const inp=$('#dt_fsfile'); inp.value='';
  inp.onchange=async()=>{
    const f=inp.files[0]; if(!f) return;
    const url='/api/fs/put?host='+encodeURIComponent(dtDev.ip)
      +'&dir='+encodeURIComponent(dtFsPath||'/')+'&pw='+encodeURIComponent(_tplPw());
    const fd=new FormData(); fd.append('file',f,f.name);
    $('#dt_fsinfo').textContent=' · lade '+f.name+' hoch …';
    try{
      const j=await(await fetch(url,{method:'POST',body:fd})).json();
      if(!j.ok){ alert(j.locked?'WebPassword nötig (Flash-Balken)'
        :('Upload fehlgeschlagen: '+(j.error||'?'))); }
      dtFsList(dtFsPath);
    }catch(e){ alert('Upload-Fehler: '+e); }
  };
  inp.click();
}
// Live progress row while a background scan runs: shows the subnet sweep
// position and the running "devices found" count, with any already-found
// devices rendered above it so they appear one-by-one (counting up).
function renderScanProgress(st){
  let line;
  if(st.phase==='ports'){
    const a=st.a_total?(st.a_done+'/'+st.a_total):'…';
    line='scanning '+st.net+'.x — checked '+a+' host(s) · '
        +st.found+' device(s) so far';
  }else{
    line='reading devices — '+st.b_done+'/'+st.b_total+' · '
        +st.found+' found';
  }
  const devs=st.devices||[];
  if(devs.length){
    renderScanTable(devs);                 // incremental: rows so far
    const tr=document.createElement('tr');
    tr.innerHTML='<td colspan="23" style="color:var(--mut)">⟳ '+line+'</td>';
    scanbodyEl.appendChild(tr);            // …then the live status line
  }else{
    scanbodyEl.innerHTML='<tr><td colspan="23" style="color:var(--mut)">⟳ '
      +line+'</td></tr>';
    scanwrapEl.classList.remove('hide');
  }
}
hostscanEl.onclick=async()=>{
  const ip=(hostipEl&&hostipEl.value)||'';
  const net=ip.split('.').slice(0,3).join('.');
  hostscanEl.disabled=true;
  const ot=hostscanEl.textContent; hostscanEl.textContent='scanning…';
  scanbodyEl.innerHTML='<tr><td colspan="23" style="color:var(--mut)">⟳ '
    +'starting scan of '+(net||'LAN')+'.x …</td></tr>';
  scanwrapEl.classList.remove('hide');
  const pw=encodeURIComponent($('#fwpass').value||'');
  try{
    await fetch('/api/scan/start?full=1'+(net?'&net='+net:'')+'&pw='+pw);
  }catch(e){
    scanbodyEl.innerHTML='<tr><td colspan="23" class="lk">scan start failed: '
      +e+'</td></tr>';
    hostscanEl.textContent=ot; hostscanEl.disabled=false; return;
  }
  // Poll progress until done; render devices as they come in.
  for(;;){
    await new Promise(r=>setTimeout(r,350));
    let st;
    try{ st=await(await fetch('/api/scan/progress')).json(); }
    catch(e){ continue; }                  // transient — keep polling
    hostscanEl.textContent='⟳ '+(st.found||0)+' found';
    if(st.done){
      renderScanTable(st.devices); refreshLive();
      // keep the compact dropdown in sync as a fallback picker
      hostselEl.innerHTML='';
      const o0=document.createElement('option');
      o0.value='';o0.textContent=(st.devices||[]).length
        ? '— '+st.devices.length+' on '+st.net+'.x —'
        : '— none found on '+st.net+'.x —';
      hostselEl.appendChild(o0);
      (st.devices||[]).forEach(d=>{const o=document.createElement('option');
        o.value=d.ip;o.textContent=d.ip+(d.name?'  ('+d.name+')':'');
        hostselEl.appendChild(o);});
      if((st.devices||[]).length===1) selectDevice(st.devices[0].ip,
        scanbodyEl.firstChild);
      if(st.error) console.warn('scan error:', st.error);
      break;
    }
    renderScanProgress(st);
  }
  hostscanEl.textContent=ot; hostscanEl.disabled=false;
};
// ── Fleet config backup: save every scanned device's .dmp into a folder ──
const backupAllEl=$('#backupAll');
if(backupAllEl) backupAllEl.onclick=async()=>{
  const devs=(window.lastScanDevs||[]).filter(d=>d&&d.ip&&d.ok!==false);
  if(!devs.length){ alert('Keine Geräte gefunden — erst scannen.'); return; }
  if(!confirm('Konfigurations-Backup (.dmp) von '+devs.length+' Gerät(en) in einen Backup-Ordner sichern?')) return;
  const st=$('#backupAllStat'); const ot=backupAllEl.textContent;
  backupAllEl.disabled=true; backupAllEl.textContent='sichere…';
  st.textContent='lade '+devs.length+' Dumps…';
  try{
    const j=await(await fetch('/api/backup/all',{method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({devices:devs.map(d=>({ip:d.ip,name:d.name||''})),password:($('#fwpass').value||'')})})).json();
    if(!j.ok){ st.textContent=''; alert('Backup fehlgeschlagen: '+(j.error||'?')); }
    else{
      const ns=(j.saved||[]).length, nf=(j.failed||[]).length;
      st.innerHTML='✓ '+ns+' gesichert'
        +(nf?(' · <span style="color:var(--err)">'+nf+' fehlgeschlagen</span>'):'')
        +' → '+_esc(j.folder);
      if(nf) console.log('Backup-Fehler:', j.failed);
    }
  }catch(e){ st.textContent=''; alert('Backup-Fehler: '+e); }
  finally{ backupAllEl.disabled=false; backupAllEl.textContent=ot; }
};
function updateFlash(j){
  const fs=j.flash||{}; flashing=!!fs.running;
  if(j.fw&&!fwReady){fwReady=true; fwName=j.fw;
    fwinfoEl.textContent=j.fw+'  ('+(j.fwsize||0).toLocaleString()+' B)';}
  const noesp=$('#noesptool'), espbtn=$('#espinstall');
  noesp.classList.toggle('hide', !!j.esptool);
  if(espbtn){
    espbtn.disabled=!!j.esptool_installing;
    espbtn.textContent=j.esptool_installing
      ? 'installing esptool …' : 'Install esptool (isolated)';
  }
  if(j.esptool_installing)
    fwstatEl.textContent='installing esptool (see log) …';
  else if(fs.running)
    fwstatEl.textContent=(fs.phase||'')+' '+(fs.pct||0)+'%';
  else if(fs.ok===true) fwstatEl.textContent='✓ done'
    +(fs.path?(' → '+fs.path.replace(/^.*[\\/]/,'')):'');
  else if(fs.ok===false) fwstatEl.textContent='✗ '+(fs.error||'failed');
  else fwstatEl.textContent='';
  fwpctEl.classList.toggle('hide',!fs.running);
  fwpctEl.value=fs.pct||0;
  flashgoEl.disabled=fs.running||!!j.esptool_installing;
  freadflashEl.disabled=fs.running||!!j.esptool_installing;
  flashcancelEl.classList.toggle('hide',!fs.running);
}

$('#refresh').onclick=loadPorts;
$('#frefresh').onclick=loadPorts;
$('#clear').onclick=async()=>{
  await fetch('/api/clear',{method:'POST'});
  logEl.innerHTML=''; since=0;
};
$('#save').onclick=()=>{ window.location='/api/save'; };
$('#ts').onchange=e=>logEl.classList.toggle('notime',!e.target.checked);
$('#hex').onchange=()=>{
  for(const s of logEl.querySelectorAll('.l>span:last-child')) render(s);
};
$('#quit').onclick=async()=>{
  if(!confirm('Stop the Tasmota Workbench server?'))return;
  if(pollTimer)clearInterval(pollTimer);
  try{await fetch('/api/quit',{method:'POST'});}catch(e){}
  document.title='Tasmota Workbench (stopped)';
  document.body.innerHTML=
    '<div style="font:1.2em -apple-system,sans-serif;padding:60px;'+
    'text-align:center;color:#7a8aa0;background:#0e1116;'+
    'height:100vh;margin:0;">'+
    '<h2 style="color:#d6deeb">Tasmota Workbench stopped.</h2>'+
    '<p>You can close this tab.</p></div>';
};

setMode('mon'); loadPorts(); loadHost(); poll(); pollTimer=setInterval(poll,250);
</script></body></html>"""


class H(BaseHTTPRequestHandler):
    def log_message(self, *a):           # silence stock logging
        pass

    def _send(self, code, body, ctype='application/json', extra=None):
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Access-Control-Allow-Origin', '*')
        # Safari caches aggressively; never let it serve a stale UI.
        self.send_header('Cache-Control', 'no-store, must-revalidate')
        self.send_header('Pragma', 'no-cache')
        if extra:
            for k, v in extra.items():
                self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def _json(self, obj):
        self._send(200, json.dumps(obj).encode('utf-8'))

    def do_GET(self):
        path = urlparse(self.path).path
        if path == '/' or path == '/index.html':
            self._send(200, HTML.encode('utf-8'),
                       'text/html; charset=utf-8')
        elif path == '/api/ports':
            self._json(list_ports())
        elif path == '/api/prefs':
            self._json({'device': pref_device, 'baud': pref_baud,
                        'sport': pref_sport})
        elif path == '/api/host':
            self._json({'ips': _local_ips()})
        elif path == '/api/scan':
            qs = parse_qs(urlparse(self.path).query)
            net = (qs.get('net') or [''])[0]
            pw = (qs.get('pw') or [''])[0]
            full = (qs.get('full') or ['0'])[0] in ('1', 'true', 'yes')
            if not net:
                net = _default_ip().rsplit('.', 1)[0]
            devs = _scan_full(net, pw) if full else _scan_tasmota(net)
            self._json({'net': net, 'devices': devs})
        elif path == '/api/scan/start':
            # Non-blocking: kick off a background scan + return immediately.
            # The UI then polls /api/scan/progress for "devices found" counts.
            qs = parse_qs(urlparse(self.path).query)
            net = (qs.get('net') or [''])[0]
            pw = (qs.get('pw') or [''])[0]
            full = (qs.get('full') or ['1'])[0] in ('1', 'true', 'yes')
            if not net:
                net = _default_ip().rsplit('.', 1)[0]
            tok, started = _scan_start(net, pw, full)
            self._json({'ok': True, 'net': net, 'token': tok,
                        'started': started})
        elif path == '/api/scan/progress':
            with scan_lock:
                self._json(dict(scan_state))
        elif path == '/api/scan/live':
            self._json(_scan_live())
        elif path == '/api/devinfo':
            qs = parse_qs(urlparse(self.path).query)
            host = (qs.get('host') or [''])[0]
            pw = (qs.get('pw') or [''])[0]
            if not host:
                self._json({'ok': False, 'error': 'no host'})
            else:
                self._json(_dev_info(host, 'admin', pw))
        elif path == '/api/template':
            qs = parse_qs(urlparse(self.path).query)
            host = (qs.get('host') or [''])[0]
            pw = (qs.get('pw') or [''])[0]
            if not host:
                self._json({'ok': False, 'error': 'no host'})
            else:
                self._json(_get_template(host, 'admin', pw))
        elif path == '/api/health':
            qs = parse_qs(urlparse(self.path).query)
            host = (qs.get('host') or [''])[0]
            pw = (qs.get('pw') or [''])[0]
            if not host:
                self._json({'ok': False, 'error': 'no host'})
            else:
                self._json(_get_health(host, 'admin', pw))
        elif path == '/api/fs/get':
            # Download a device UFS file → stream it back as an attachment
            # (chunked, so large SD files don't buffer fully in memory).
            qs = parse_qs(urlparse(self.path).query)
            host = (qs.get('host') or [''])[0]
            pw = (qs.get('pw') or [''])[0]
            fpath = (qs.get('path') or [''])[0]
            if not host or not fpath:
                self._send(400, b'host/path required', 'text/plain')
                return
            h, dport = _split_host_port(host)
            durl = _auth_url('http://%s:%d/ufsd?download=%s'
                             % (h, dport, urllib.parse.quote(fpath)),
                             pw and 'admin', pw, sep='&')
            try:
                up = _NOPROXY.open(durl, timeout=30)
            except urllib.error.HTTPError as e:
                self._send(e.code, b'device returned HTTP %d' % e.code,
                           'text/plain')
                return
            except Exception as e:
                self._send(502, ('device error: %s' % e).encode(), 'text/plain')
                return
            base = os.path.basename(fpath) or 'download.bin'
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            clen = up.headers.get('Content-Length')
            if clen:
                self.send_header('Content-Length', clen)
            self.send_header('Content-Disposition',
                             'attachment; filename="%s"' % base)
            self.send_header('Cache-Control', 'no-store')
            self.end_headers()
            try:
                while True:
                    chunk = up.read(65536)
                    if not chunk:
                        break
                    self.wfile.write(chunk)
            except Exception:
                pass
        elif path == '/api/poll':
            qs = parse_qs(urlparse(self.path).query)
            since = int((qs.get('since') or ['0'])[0])
            with state_lock:
                seq = log_seq
                oldest = log_buf[0]['seq'] if log_buf else seq + 1
                lines = [e for e in log_buf if e['seq'] > since]
                dropped = max(0, (oldest - 1) - since) if since else 0
                openf = serial_port is not None
                slog = syslog_port
                dev, baud, rb, tot = cur_device, cur_baud, rx_bytes, \
                    len(log_buf)
            with fw_lock:
                fs = dict(flash_state)
            self._json({'lines': lines, 'seq': seq, 'total': tot,
                        'dropped': dropped, 'open': openf,
                        'dev': dev, 'baud': baud, 'rx_bytes': rb,
                        'syslog': slog > 0, 'sport': slog,
                        'flash': fs, 'fw': fw_name, 'fwsize': fw_size,
                        'esptool': bool(_have_esptool()),
                        'esptool_installing': install_state['running']})
        elif path == '/api/save':
            with state_lock:
                txt = ''.join(
                    f"{e['t']} "
                    f"{('['+e['src']+'] ') if e.get('src') else ''}"
                    f"{e['x']}\n" for e in log_buf)
            fn = time.strftime('serial-%Y%m%d-%H%M%S.log')
            self._send(200, txt.encode('utf-8', 'replace'),
                       'text/plain; charset=utf-8',
                       {'Content-Disposition':
                        f'attachment; filename="{fn}"'})
        elif path == '/api/share/status':
            with share_lock:
                self._json(dict(share_state))
        elif path == '/api/share/csv':
            fn = time.strftime('shares-%Y%m%d-%H%M%S.csv')
            self._send(200, _share_csv(),
                       'text/csv; charset=utf-8',
                       {'Content-Disposition':
                        f'attachment; filename="{fn}"'})
        elif path == '/api/scan/xlsx':
            fn = time.strftime('tasmota-scan-%Y%m%d-%H%M%S.xlsx')
            self._send(200, _scan_xlsx(),
                       'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet',
                       {'Content-Disposition':
                        f'attachment; filename="{fn}"'})
        else:
            self._send(404, b'not found', 'text/plain')

    def do_POST(self):
        global fw_path, fw_name, fw_size
        path = urlparse(self.path).path
        n = int(self.headers.get('Content-Length', 0) or 0)
        raw = self.rfile.read(n) if n else b''
        if path == '/api/fw':
            fn, blob = _multipart_first_file(
                raw, self.headers.get('Content-Type', ''))
            if not blob:
                self._json({'ok': False, 'error': 'no file'})
                return
            try:
                fd, tmp = tempfile.mkstemp(suffix='.bin',
                                           prefix='serialmon-fw-')
                with os.fdopen(fd, 'wb') as f:
                    f.write(blob)
            except Exception as e:
                self._json({'ok': False, 'error': str(e)})
                return
            with fw_lock:
                if fw_path and os.path.isfile(fw_path):
                    try:
                        os.unlink(fw_path)
                    except Exception:
                        pass
                fw_path, fw_name, fw_size = tmp, os.path.basename(fn), \
                    len(blob)
            cls = _classify_fw(blob)
            add_line('info', f'[flash] firmware loaded: {fw_name} '
                             f'({fw_size} bytes) — {cls["note"]}')
            self._json({'ok': True, 'name': fw_name, 'size': fw_size,
                        'kind': cls['kind'], 'offset': cls['offset'],
                        'note': cls['note']})
            return
        if path == '/api/fs/put':
            # Upload a file onto a device's UFS. Host/dir/pw ride in the query;
            # the file is the multipart body (drag-drop or picker in the modal).
            qs = parse_qs(urlparse(self.path).query)
            host = (qs.get('host') or [''])[0]
            ddir = (qs.get('dir') or ['/'])[0]
            pw = (qs.get('pw') or [''])[0]
            fn, blob = _multipart_first_file(
                raw, self.headers.get('Content-Type', ''))
            if not host:
                self._json({'ok': False, 'error': 'no host'})
                return
            if not blob:
                self._json({'ok': False, 'error': 'no file'})
                return
            dest = _ufs_join(ddir, os.path.basename(fn or 'upload.bin'))
            res = _ufs_upload(host, 'admin', pw, dest, blob)
            if res.get('ok'):
                _flog('%s uploaded %s (%d bytes)'
                      % (host, dest, res.get('size', 0)))
            self._json(res)
            return
        try:
            body = json.loads(raw) if raw else {}
        except Exception:
            body = {}
        if path == '/api/flash/serial':
            err = None
            if not body.get('port'):
                err = 'no serial port selected'
            if not err:
                err = _flash_claim()   # validate input FIRST, then atomically claim
            if err:
                self._json({'ok': False, 'error': err})
            else:
                threading.Thread(target=_flash_serial, args=(
                    body['port'], body.get('baud', 460800),
                    body.get('offset', '0x0'),
                    bool(body.get('erase')),
                    bool(body.get('nostub'))), daemon=True).start()
                self._json({'ok': True})
            return
        if path == '/api/flash/read':
            err = None
            if not body.get('port'):
                err = 'no serial port selected'
            if not err:
                err = _flash_claim_busy()   # validate input FIRST, then claim
            if err:
                self._json({'ok': False, 'error': err})
            else:
                threading.Thread(target=_flash_read, args=(
                    body['port'], body.get('baud', 460800),
                    bool(body.get('nostub'))), daemon=True).start()
                self._json({'ok': True})
            return
        if path == '/api/flash/ota':
            err = None
            if not body.get('host'):
                err = 'no device host/IP'
            if not err:
                err = _flash_claim()
            if err:
                self._json({'ok': False, 'error': err})
            else:
                threading.Thread(target=_flash_ota, args=(
                    body['host'], body.get('user', 'admin'),
                    body.get('password', '')), daemon=True).start()
                self._json({'ok': True})
            return
        if path == '/api/rename':
            host = str(body.get('host', '')).strip()
            field = str(body.get('field', ''))
            value = str(body.get('value', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            if not host or not value or field not in ('devicename',
                                                      'hostname'):
                self._json({'ok': False,
                            'error': 'host/field/value required'})
                return
            dport = 80
            if ':' in host:
                h, p = host.split(':', 1)
                host, dport = h, int(p)
            if field == 'hostname':
                # Tasmota Hostname: A-Za-z0-9-, <=32, applied on reboot.
                v = _re.sub(r'[^A-Za-z0-9-]', '-', value)[:32].strip('-')
                if not v:
                    self._json({'ok': False, 'error': 'invalid hostname'})
                    return
                cmnd = 'Backlog Hostname %s; Restart 1' % v
            else:
                v = value.replace(';', ' ')[:32].strip()   # DeviceName
                cmnd = 'DeviceName %s' % v
            st, txt = _cm(host, dport, cmnd, 'admin', pw, timeout=8)
            if st == 401:
                self._json({'ok': False, 'locked': True,
                            'error': 'WebPassword required'})
            elif st != 200:
                self._json({'ok': False,
                            'error': 'device /cm returned %s' % st})
            else:
                _flog('%s %s -> "%s"%s' % (host, field, v,
                      ' (rebooting)' if field == 'hostname' else ''))
                self._json({'ok': True, 'value': v,
                            'rebooting': field == 'hostname'})
            return
        if path == '/api/cmd':
            host = str(body.get('host', '')).strip()
            cmnd = str(body.get('cmd', ''))
            pw = str(body.get('password', '') or body.get('pw', ''))
            if not host or not cmnd:
                self._json({'ok': False, 'error': 'host and cmd required'})
                return
            dport = 80
            if ':' in host:
                h, p = host.split(':', 1)
                host, dport = h, int(p)
            st, txt = _cm(host, dport, cmnd, 'admin', pw, timeout=10)
            if st == 401:
                self._json({'ok': False, 'locked': True,
                            'error': 'WebPassword required'})
            elif st != 200:
                self._json({'ok': False,
                            'error': 'device /cm returned %s' % st})
            else:
                _flog('%s cmd: %s' % (host, cmnd[:80]))
                self._json({'ok': True, 'reply': txt})
            return
        if path == '/api/backup':
            host = str(body.get('host', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            if not host:
                self._json({'ok': False, 'error': 'no host'})
                return
            res = _dl_dump(host, 'admin', pw)
            if res.get('ok'):
                _flog('%s config backup (%d B)' % (host, res.get('size', 0)))
            self._json(res)
            return
        if path == '/api/backup/all':
            devices = body.get('devices') or body.get('hosts') or []
            pw = str(body.get('password', '') or body.get('pw', ''))
            if not isinstance(devices, list) or not devices:
                self._json({'ok': False, 'error': 'no devices to back up'})
                return
            res = _backup_all(devices, 'admin', pw)
            if res.get('ok'):
                _flog('fleet backup: %d saved, %d failed -> %s'
                      % (len(res.get('saved', [])), len(res.get('failed', [])),
                         res.get('folder', '')))
                try:                          # reveal the folder (best-effort)
                    if res.get('saved') and sys.platform == 'darwin':
                        subprocess.Popen(['open', res['folder']])
                except Exception:
                    pass
            self._json(res)
            return
        if path == '/api/getoptions':
            host = str(body.get('host', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            if not host:
                self._json({'ok': False, 'error': 'no host'})
                return
            res = _get_setoptions(host, 'admin', pw)
            if res.get('ok'):
                _flog('%s read %d SetOptions' % (host, res.get('count', 0)))
            self._json(res)
            return
        if path == '/api/setoptions':
            host = str(body.get('host', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            text = str(body.get('text', ''))
            if not host or not text.strip():
                self._json({'ok': False, 'error': 'host and text required'})
                return
            res = _apply_setoptions(host, 'admin', pw, text)
            if res.get('ok'):
                _flog('%s applied %d SetOptions (skipped %s)'
                      % (host, res.get('applied', 0),
                         ','.join(res.get('skipped', [])) or 'none'))
            self._json(res)
            return
        if path == '/api/getscript':
            host = str(body.get('host', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            if not host:
                self._json({'ok': False, 'error': 'no host'})
                return
            res = _get_script(host, 'admin', pw)
            if res.get('ok'):
                _flog('%s read Scripter (%d chars)'
                      % (host, len(res.get('script', ''))))
            self._json(res)
            return
        if path == '/api/setscript':
            host = str(body.get('host', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            script = str(body.get('script', ''))
            if not host or not script:
                self._json({'ok': False, 'error': 'host and script required'})
                return
            res = _put_script(host, 'admin', pw, script)
            if res.get('ok'):
                _flog('%s wrote Scripter (%d chars) + Script on'
                      % (host, len(script)))
            self._json(res)
            return
        if path == '/api/flash/cancel':
            _flash_cancel()
            self._json({'ok': True})
            return
        if path == '/api/fs/list':
            host = str(body.get('host', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            if not host:
                self._json({'ok': False, 'error': 'no host'})
                return
            self._json(_ufs_list(host, 'admin', pw,
                                 str(body.get('path', '/') or '/')))
            return
        if path == '/api/fs/del':
            host = str(body.get('host', '')).strip()
            pw = str(body.get('password', '') or body.get('pw', ''))
            fpath = str(body.get('path', '')).strip()
            if not host or not fpath:
                self._json({'ok': False, 'error': 'host/path required'})
                return
            res = _ufs_delete(host, 'admin', pw, fpath)
            if res.get('ok'):
                _flog('%s deleted %s' % (host, fpath))
            self._json(res)
            return
        if path == '/api/esptool/install':
            if _have_esptool():
                self._json({'ok': True, 'note': 'already installed'})
            elif install_state['running']:
                self._json({'ok': True, 'note': 'install in progress'})
            else:
                threading.Thread(target=_install_esptool,
                                 daemon=True).start()
                self._json({'ok': True})
            return
        if path == '/api/open':
            ok, err = _open_serial(body.get('device', ''),
                                   body.get('baud', 115200))
            self._json({'ok': ok, 'error': err})
        elif path == '/api/send':
            ok, err = _write_serial(str(body.get('text', '')),
                                    str(body.get('eol', 'crlf')))
            self._json({'ok': ok, 'error': err})
        elif path == '/api/close':
            _close_serial()
            self._json({'ok': True})
        elif path == '/api/syslog':
            if body.get('action') == 'start':
                ok, err = _start_syslog(body.get('port', 514))
            else:
                _stop_syslog()
                ok, err = True, None
            self._json({'ok': ok, 'error': err})
        elif path == '/api/clear':
            with state_lock:
                log_buf.clear()
            self._json({'ok': True})
        elif path == '/api/ap/name':
            self._json({'ok': _ap_rename(body.get('key'), body.get('name'))})
        elif path == '/api/share/start':
            ok, err = _share_start(body.get('duration', 30))
            self._json({'ok': ok, 'error': err})
        elif path == '/api/share/stop':
            _share_stop()
            self._json({'ok': True})
        elif path == '/api/quit':
            self._json({'ok': True})
            _close_serial(quiet=True)
            _stop_syslog(quiet=True)
            _udp_save()
            # let the response flush, then hard-exit the process
            threading.Timer(0.2, lambda: os._exit(0)).start()
        else:
            self._send(404, b'not found', 'text/plain')


def main():
    threading.Thread(target=_serial_reader, daemon=True).start()
    threading.Thread(target=_udp_listener, daemon=True).start()
    # Safari resolves "localhost" to IPv6 ::1; bind all interfaces and
    # open via 127.0.0.1 so the page AND its fetch()s reach the server.
    url = f'http://127.0.0.1:{HTTP_PORT}/'
    # If an instance is already running, REPLACE it so a relaunch
    # always loads the current code (no stale-process trap). Politely
    # ask it to quit, wait for the port, then take over.
    try:
        socket.create_connection(('127.0.0.1', HTTP_PORT), 0.4).close()
        running = True
    except OSError:
        running = False
    if running:
        print('Tasmota Workbench already running — replacing it')
        try:
            c = http.client.HTTPConnection('127.0.0.1', HTTP_PORT,
                                            timeout=2)
            c.request('POST', '/api/quit')
            c.getresponse().read()
            c.close()
        except Exception:
            pass
        freed = False
        for _ in range(60):                  # up to ~6s
            try:
                socket.create_connection(
                    ('127.0.0.1', HTTP_PORT), 0.2).close()
                time.sleep(0.1)
            except OSError:
                freed = True
                break
        if not freed:
            print(f'old instance won’t release :{HTTP_PORT} — '
                  f'opening {url}')
            _open_url(url)
            return
    # Threaded: a slow request (LAN scan ~2-3s, devinfo, OTA up to
    # 25s, a multi-minute serial flash) must NOT block the 250ms poll
    # / live log — single-threaded made Safari abort with "Load
    # failed". daemon threads so Quit/os._exit stays instant.
    ThreadingHTTPServer.allow_reuse_address = True
    ThreadingHTTPServer.daemon_threads = True
    # Bind loopback only: the web UI is always local (we open
    # 127.0.0.1). Binding 0.0.0.0 made the macOS app-firewall stall
    # the FIRST inbound connection ~4s (then Safari aborts "Load
    # failed"). Loopback is exempt → instant, and still reachable as
    # 127.0.0.1. (Syslog has its own 0.0.0.0 UDP socket — unrelated.)
    srv = ThreadingHTTPServer(('127.0.0.1', HTTP_PORT), H)
    print(f'Tasmota Workbench on {url}  (history {HISTORY} lines)')
    threading.Timer(0.6, lambda: _open_url(url)).start()
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        _close_serial(quiet=True)


if __name__ == '__main__':
    main()
