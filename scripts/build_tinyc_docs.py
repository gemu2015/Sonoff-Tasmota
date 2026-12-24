#!/usr/bin/env python3
"""Pre-build step for the TinyC docs site.

Populates `tinyc_docs/` with generated (git-ignored) pages:
- reference/*.md      TinyC_Reference*.md, cut into one page per topic, plus an A-Z function index
- guides/*.md         the how-to files from tasmota/tinyc/docs/
- custom-builds.md    TinyC_Custom_Builds.md
- examples/*.md       one page per .tc file, grouped like tasmota/tinyc/docs/EXAMPLES.md
- releases*.md        which release file is for which device

Hand-written pages (index, getting-started, gallery) are never overwritten.
In every page `{{ tinyc_version }}` is replaced at build time, see tinyc_docs_hooks.py.
"""
from __future__ import annotations

import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TINYC = ROOT / "tasmota" / "tinyc"
DOCS = ROOT / "tinyc_docs"
EXAMPLES_SRC = TINYC / "examples"
EXAMPLES_DST = DOCS / "examples"
REFERENCE_DST = DOCS / "reference"
GUIDES_DST = DOCS / "guides"
GITHUB = "https://github.com/gemu2015/Sonoff-Tasmota/blob/universal/tasmota/tinyc"

# ── Reference chapters ───────────────────────────────────────────────────────
# (page, English title, German title, English summary, German summary, pattern over the section heading)
# "## " headings use the first table. The big "Built-in Functions" section is cut at its "### " headings
# with the second one. The patterns cover both languages; the first match wins. A heading that matches
# nothing stops the build, so a new section cannot silently get lost.
LANGUAGE_CHAPTERS = [
    ("callbacks", "Callbacks and system variables", "Callbacks und Systemvariablen",
     "How Tasmota calls your program, tasks, and the `tasm_*` variables", "Wie Tasmota das Programm aufruft, Tasks und die `tasm_*`-Variablen",
     r"^(Callback|Tasmota[ -]System)"),
    ("data", "Arrays, structs and pointers", "Arrays, Structs und Zeiger",
     "Arrays, packed arrays, structs, `typedef`, function pointers, reference parameters", "Arrays, gepackte Arrays, Structs, `typedef`, Funktionszeiger, Referenzparameter",
     r"^(Arrays|Structs|typedef|Function Pointers|Funktionszeiger|Reference Param|Referenzparam)"),
    ("strings", "Strings and preprocessor", "Zeichenketten und Präprozessor",
     "Text buffers, `sprintf`, `#define`, `#include`, `#if`", "Textpuffer, `sprintf`, `#define`, `#include`, `#if`",
     r"^(Strings|Zeichenketten|Preprocessor|Präprozessor)"),
    ("runtime", "Slots and limits", "Slots und Grenzen",
     "Running several programs, console commands, memory and size limits", "Mehrere Programme, Konsolenbefehle, Speicher- und Größengrenzen",
     r"^(Multi-VM|VM Limits|VM-Grenzen)"),
    ("ide", "Working with the IDE", "Arbeiten mit der IDE",
     "Files on the device, keyboard shortcuts", "Dateien auf dem Gerät, Tastenkürzel",
     r"^(Device File|Gerätedatei|Keyboard|Tastenk)"),
    ("snippets", "Samples and differences from C", "Kurzbeispiele und Unterschiede zu C",
     "Small complete programs and what standard C does differently", "Kleine vollständige Programme und was Standard-C anders macht",
     r"^(Examples|Beispiele|Differences|Unterschiede)"),
    ("language", "Language basics", "Sprachgrundlagen",
     "Types, literals, variables, operators, control flow, functions", "Datentypen, Literale, Variablen, Operatoren, Kontrollfluss, Funktionen",
     r"^(Data Types|Datentypen|Literal|Variable|Operator|Control|Kontroll|Functions$|Funktionen$|Comments|Kommentare|Type Cast|Typumw|"
     r"sizeof|Ternar|Ternär|enum|const|Schlüsselwort const|static|Statische|do-while)"),
]
BUILTIN_CHAPTERS = [
    ("bluetooth", "Bluetooth", "Bluetooth",
     "BLE scan, client, server, classic serial", "BLE-Suche, Client, Server, klassisches Seriell", r"^Bluetooth"),
    ("smarthome", "Matter and HomeKit", "Matter und HomeKit",
     "Devices for Apple Home, Google Home, Alexa", "Geräte für Apple Home, Google Home und Alexa", r"^(HomeKit|Matter)"),
    ("camera-audio", "Camera and audio", "Kamera und Audio",
     "Pictures, streams, motion detection, sound", "Bilder, Streams, Bewegungserkennung, Ton", r"^(ESP Camera|ESP[ -]Kamera|Audio)"),
    ("display", "Display and touch", "Display und Touch",
     "Drawing, touch buttons, TinyUI, LVGL, LED strips", "Zeichnen, Touch-Knöpfe, TinyUI, LVGL, LED-Streifen",
     r"^(Display|Touch|TinyUI|LVGL|Addressable|Adressierbare)"),
    ("web", "Web pages and charts", "Webseiten und Diagramme",
     "Widgets, own pages, REST handlers, charts", "Widgets, eigene Seiten, REST-Handler, Diagramme",
     r"^(WebUI|WebChart|Custom Web|Benutzerdefinierte Web|Localized|Lokalisierte)"),
    ("network", "Network and messaging", "Netzwerk und Nachrichten",
     "HTTP, FTP, MQTT, TCP, UDP, TLS, ESP-NOW, mail", "HTTP, FTP, MQTT, TCP, UDP, TLS, ESP-NOW, Mail",
     r"^(HTTP|FTP|ESP-NOW|TCP|Raw|MQTT|mDNS|UDP|General-Purpose UDP|Allgemeine UDP|Email|Tesla|Symmetric|Symmetrische)"),
    ("files-time", "Files, time and sharing", "Dateien, Zeit und Datenaustausch",
     "Files, time series, time stamps, persistence, data between slots", "Dateien, Zeitreihen, Zeitstempel, dauerhafte Werte, Daten zwischen Slots",
     r"^(File|Datei|Extended File|Erweiterte Datei|Time /|Zeit- |Config|Konfig|Persist|Watch|Cross-VM)"),
    ("hardware", "Pins, buses and meters", "Pins, Busse und Zähler",
     "GPIO, timing, serial, I2C, SPI, 1-Wire, CAN, USB, smart meters", "GPIO, Zeitsteuerung, Seriell, I2C, SPI, 1-Wire, CAN, USB, Stromzähler",
     r"^(GPIO|Fast GPIO|Schneller GPIO|DMX|Timing|Zeitsteuerung|Software|Serial|Seriell|1-Wire|Hardware|I2C|SPI|TWAI|Smart Meter|USB|Deep Sleep|Plugin)"),
    ("general", "Text, math and Tasmota", "Text, Mathematik und Tasmota",
     "Output, math, strings, Tasmota commands, sensor data, debugging", "Ausgabe, Mathematik, Zeichenketten, Tasmota-Befehle, Sensordaten, Fehlersuche",
     r"^(Output|Ausgabe|Math|String|Zeichenketten|sprintf|Tasmota|Sensor|Debug)"),
]
PAGE_ORDER = ["language", "data", "strings", "callbacks", "general", "hardware", "files-time", "network", "web",
              "display", "camera-audio", "bluetooth", "smarthome", "runtime", "ide", "snippets"]

TEXT = {
    "en": dict(
        suffix="", title="Language reference", language="The language", functions="Built-in functions", tools="Running and tools",
        page="Page", content="Content", az="Function index A–Z",
        az_text="Every function from the function tables, with a link to the section that explains it.",
        az_row="{n} functions in alphabetical order", source="Source text of this reference"),
    "de": dict(
        suffix=".de", title="Sprachreferenz", language="Die Sprache", functions="Eingebaute Funktionen", tools="Ausführen und Werkzeuge",
        page="Seite", content="Inhalt", az="Funktionsindex A–Z",
        az_text="Alle Funktionen aus den Funktionstabellen, jeweils mit Link auf den erklärenden Abschnitt.",
        az_row="{n} Funktionen in alphabetischer Reihenfolge", source="Quelltext dieser Referenz"),
}

GUIDES = {
    "MATTER_PLUGIN": "matter-plugin", "PICOTTS_PLUGIN": "picotts-plugin", "USB_HOST": "usb-host",
    "OBD2_LOGGER": "obd2-logger", "WAVE_ROVER": "wave-rover",
}


GUIDE_INDEX = {
    "en": ("Guides", "Step-by-step instructions for larger topics.", [
        ("material-home-automation", "Matter plugin", "matter-plugin", "Install Matter and pair the device with Apple Home, Google Home or Alexa."),
        ("material-account-voice", "Speech output", "picotts-plugin", "Let the device speak with the PicoTTS plugin."),
        ("material-usb", "USB host", "usb-host", "USB stick, USB sound card and serial adapters on an ESP32-S3 or S2."),
        ("material-car-info", "OBD2 logger", "obd2-logger", "Read live values from a car through a Bluetooth adapter."),
        ("material-robot-mower", "WAVE ROVER", "wave-rover", "Run the Waveshare robot car with TinyC."),
    ]),
    "de": ("Anleitungen", "Schritt für Schritt durch größere Themen.", [
        ("material-home-automation", "Matter-Plugin", "matter-plugin", "Matter installieren und das Gerät mit Apple Home, Google Home oder Alexa koppeln."),
        ("material-account-voice", "Sprachausgabe", "picotts-plugin", "Das Gerät mit dem PicoTTS-Plugin sprechen lassen."),
        ("material-usb", "USB-Host", "usb-host", "USB-Stick, USB-Soundkarte und serielle Adapter am ESP32-S3 oder S2."),
        ("material-car-info", "OBD2-Logger", "obd2-logger", "Livewerte aus dem Auto über einen Bluetooth-Adapter lesen."),
        ("material-robot-mower", "WAVE ROVER", "wave-rover", "Das Roboterauto von Waveshare mit TinyC betreiben."),
    ]),
}


def github_slug(text: str) -> str:
    """The anchor GitHub gives a heading. mkdocs.yml uses the same rule, so links work in both places."""
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    return re.sub(r"[^\w\- ]", "", text.strip().lower()).replace(" ", "-")


def fix_links(text: str, up: str, lang: str = "en") -> str:
    """Repo-relative links -> pages of this site, or GitHub for files that are not part of it. `up` leads to tinyc_docs/."""
    def repl(m: re.Match) -> str:
        target, anchor = m.group(1), m.group(2) or ""
        name = target.removeprefix("./").removeprefix("docs/")
        stem = re.sub(r"(_DE)?\.md$", "", name)
        if stem in GUIDES:
            return f"]({up}guides/{GUIDES[stem]}.md{anchor})"
        if stem == "TinyC_Reference":
            return f"]({up}reference/index.md)"
        if stem == "TinyC_Custom_Builds":
            return f"]({up}custom-builds.md{anchor})"
        if re.match(r"(\.\./)?examples/\w+\.tc$", name):
            page = EXAMPLES_SRC / Path(name).name
            if page.exists():
                return f"]({up}examples/{page.stem}.md)"
        base = "" if target.startswith("docs/") or (TINYC / target).exists() else "docs/"
        path = (TINYC / base / target).resolve()
        if path.exists():
            return f"](https://github.com/gemu2015/Sonoff-Tasmota/blob/universal/{path.relative_to(ROOT)}{anchor})"
        return m.group(0)
    return re.sub(r"\]\((?!https?:|#|mailto:)([^)#\s]+)(#[^)\s]*)?\)", repl, text)


# ── Reference ────────────────────────────────────────────────────────────────

def _chapter_for(heading: str, table: list, src: str) -> str:
    plain = heading.replace("`", "")
    for page, *_rest, pattern in table:
        if re.match(pattern, plain):
            return page
    sys.exit(f"error: {src}: section '{heading}' belongs to no reference page - add it to a pattern in {Path(__file__).name}")


def build_reference(lang: str, src_name: str) -> None:
    t = TEXT[lang]
    lines = (TINYC / src_name).read_text(encoding="utf-8").split("\n")
    pages: dict[str, list[str]] = {p: [] for p in PAGE_ORDER}
    anchors: dict[str, str] = {}      # anchor -> page
    seen: dict[str, int] = {}
    functions: dict[str, tuple[str, str]] = {}
    current, in_builtin, fence, anchor = None, False, False, ""

    for line in lines:
        if line.lstrip().startswith("```"):
            fence = not fence
        m = None if fence else re.match(r"(#{1,6}) (.+?)\s*$", line)
        if m:
            level, title = len(m.group(1)), m.group(2)
            slug = github_slug(title)
            n = seen.get(slug, 0)
            seen[slug] = n + 1
            anchor = f"{slug}-{n}" if n else slug
            if level == 1:
                continue
            if level == 2:
                in_builtin = bool(re.match(r"(Built-in Functions|Eingebaute Funktionen)", title))
                if re.match(r"(Table of Contents|Inhaltsverzeichnis)", title) or in_builtin:
                    current = None
                    continue
                current = _chapter_for(title, LANGUAGE_CHAPTERS, src_name)
            elif in_builtin and level == 3:
                current = _chapter_for(title, BUILTIN_CHAPTERS, src_name)
            if current is None:
                continue
            anchors[anchor] = current
            pages[current].append(f"{'#' * (level - 1 if in_builtin else level)} {title} {{ #{anchor} }}")
            continue
        if current is None:
            continue
        if line.strip() == "---" and not fence:      # separators between the old chapters
            continue
        f = None if fence else re.match(r"\|\s*`(?:\w+[\s*&]+)?(\w+)\(", line)
        if f and in_builtin:
            functions.setdefault(f.group(1), (current, anchor))
        pages[current].append(line)

    titles = {c[0]: (c[1], c[3]) if lang == "en" else (c[2], c[4]) for c in LANGUAGE_CHAPTERS + BUILTIN_CHAPTERS}
    for page, body in pages.items():
        text = "\n".join(body)

        def inner(m: re.Match) -> str:
            target = anchors.get(m.group(1))
            if target is None:
                return "](index.md)"
            return m.group(0) if target == page else f"]({target}.md#{m.group(1)})"

        text = fix_links(re.sub(r"\]\(#([^)\s]+)\)", inner, text), "../", lang)
        text = re.sub(r"\n{3,}", "\n\n", text)
        head = f"---\ndescription: {titles[page][1].replace('`', '')}\n---\n\n# {titles[page][0]}\n\n{titles[page][1]}.\n\n"
        (REFERENCE_DST / f"{page}{t['suffix']}.md").write_text(head + text.strip() + "\n", encoding="utf-8")

    index_rows = [f"[`{n}()`]({p}.md#{a})" for n, (p, a) in sorted(functions.items(), key=lambda x: x[0].lower())]
    out, letter = [f"# {t['az']}", "", t["az_text"], ""], ""
    for name, row in zip(sorted(functions, key=str.lower), index_rows):
        if name[0].upper() != letter:
            letter = name[0].upper()
            out += ["", f"## {letter}", "", '<div class="fn-index" markdown>', "", row, "", "</div>"]
        else:
            out[-3] += " " + row
    (REFERENCE_DST / f"functions{t['suffix']}.md").write_text("\n".join(out) + "\n", encoding="utf-8")

    def table(names: list[str]) -> list[str]:
        return [f"| {t['page']} | {t['content']} |", "|---|---|"] + [f"| [{titles[n][0]}]({n}.md) | {titles[n][1]} |" for n in names]

    intro = {
        "en": "TinyC is a subset of C. The compiler runs in the browser, the resulting bytecode runs on the device. "
              "This reference describes the language and every built-in function of version {{ tinyc_version }}.\n\n"
              "New to TinyC? Begin with [Getting started](../getting-started.md). Looking for one function? "
              "Use the search field at the top or the [index A–Z](functions.md).",
        "de": "TinyC ist eine Untermenge von C. Der Übersetzer läuft im Browser, der fertige Bytecode auf dem Gerät. "
              "Diese Referenz beschreibt die Sprache und alle eingebauten Funktionen der Version {{ tinyc_version }}.\n\n"
              "Neu bei TinyC? Beginnen Sie mit [Erste Schritte](../getting-started.md). Sie suchen eine bestimmte Funktion? "
              "Nehmen Sie das Suchfeld oben oder den [Index A–Z](functions.md).",
    }[lang]
    idx = [f"# {t['title']}", "", intro, "", f"## {t['language']}", ""] + table(PAGE_ORDER[:4])
    idx += ["", f"## {t['functions']}", ""] + table(PAGE_ORDER[4:13])
    idx += [f"| [{t['az']}](functions.md) | {t['az_row'].format(n=len(functions))} |"]
    idx += ["", f"## {t['tools']}", ""] + table(PAGE_ORDER[13:])
    idx += ["", f"[{t['source']}]({GITHUB}/{src_name})", ""]
    # Old deep links went to one long page (/reference/#anchor): send them on to the new page.
    pairs = ",".join(f'"{a}":"{p}"' for a, p in anchors.items())
    idx += ["<script>", "(function(){var m={" + pairs + "};",
            "var h=decodeURIComponent(location.hash.slice(1));if(m[h])location.replace(m[h]+'/#'+encodeURIComponent(h));})();", "</script>", ""]
    (REFERENCE_DST / f"index{t['suffix']}.md").write_text("\n".join(idx), encoding="utf-8")
    print(f"  {src_name} -> {len(pages)} pages, {len(functions)} functions in the index")


def build_guides() -> None:
    for name, page in GUIDES.items():
        for src_suffix, dst_suffix, lang in (("", "", "en"), ("_DE", ".de", "de")):
            text = (TINYC / "docs" / f"{name}{src_suffix}.md").read_text(encoding="utf-8")
            text = re.sub(r"^\*(English|Deutsch): \[[^\]]*\]\([^)]*\)\*\n+", "", text, flags=re.M)
            text = re.sub(r" ?(English|Deutsch): \[[^\]]*\]\([^)]*\)\.?", "", text)
            (GUIDES_DST / f"{page}{dst_suffix}.md").write_text(fix_links(text, "../", lang), encoding="utf-8")
    for lang, (title, lead, rows) in GUIDE_INDEX.items():
        out = [f"# {title}", "", lead, "", '<div class="grid cards" markdown>', ""]
        for icon, name, page, text in rows:
            out += [f"-   :{icon}:{{ .lg .middle }} **[{name}]({page}.md)**", "", "    ---", "", f"    {text}", ""]
        (GUIDES_DST / f"index{TEXT[lang]['suffix']}.md").write_text("\n".join(out + ["</div>", ""]), encoding="utf-8")
    print(f"  wrote {len(GUIDES)} guides (en + de)")


def build_custom_builds() -> None:
    text = (TINYC / "TinyC_Custom_Builds.md").read_text(encoding="utf-8")
    (DOCS / "custom-builds.md").write_text(fix_links(text, ""), encoding="utf-8")


# ── Examples ─────────────────────────────────────────────────────────────────

GROUPS_DE = {
    "Getting started and language features": "Einstieg und Sprachfunktionen",
    "Web pages and buttons": "Webseiten und Knöpfe",
    "Robots and motors": "Roboter und Motoren",
    "Sensors and measuring": "Sensoren und Messen",
    "Displays, charts and touch": "Displays, Diagramme und Touch",
    "Camera": "Kamera",
    "Audio": "Audio",
    "Bluetooth": "Bluetooth",
    "Matter and HomeKit": "Matter und HomeKit",
    "Smart meters, solar and energy": "Stromzähler, Solar und Energie",
    "Radio, buses and adapters": "Funk, Busse und Adapter",
    "Network, mail and storage": "Netzwerk, Mail und Speicher",
    "Other": "Sonstiges",
    "Self-tests": "Selbsttests",
}
SKIP = {"bug4_http_taskloop_diag", "test_strlit_arg", "crash_test"}
SELFTEST = re.compile(r"(_test|_selftest|_suite|_test_[ab])$|^slot\d_test$|^bench")


def _example_info() -> dict[str, tuple[str, str, str]]:
    """name -> (group, title, description), from the generated and CI-checked docs/EXAMPLES.md"""
    info, group = {}, "Other"
    for line in (TINYC / "docs" / "EXAMPLES.md").read_text(encoding="utf-8").splitlines():
        if line.startswith("## "):
            group = line[3:].strip()
        m = re.match(r"\| \[`(\w+)\.tc`\]\([^)]*\) \| (.*?) \| (.*) \|$", line)
        if m and group != "Include libraries":
            info[m.group(1)] = (group, m.group(2), m.group(3))
    return info


def build_examples() -> None:
    info = _example_info()
    groups: dict[str, list[tuple[str, str, str]]] = {}
    for tc in sorted(EXAMPLES_SRC.glob("*.tc")):
        name = tc.stem
        if name in SKIP or name not in info:
            continue
        group, title, text = info[name]
        if SELFTEST.search(name):
            group = "Self-tests"
        text = text.strip()
        text = text[:1].upper() + text[1:]
        groups.setdefault(group, []).append((name, title, text))
        source = tc.read_text(encoding="utf-8", errors="replace").rstrip()
        (EXAMPLES_DST / f"{name}.md").write_text("\n".join([
            "---", "search:", "  boost: 0.5", "---", "",
            f"# {title}", "", text, "", _screenshot_block(name),
            f"`{name}.tc` · {len(source.splitlines())} lines · [source on GitHub]({GITHUB}/examples/{name}.tc) · [how to run an example](index.md#run)", "",
            f'```c linenums="1"', source, "```", ""]), encoding="utf-8")

    total = sum(len(v) for v in groups.values())
    order = [g for g in GROUPS_DE if g in groups] + [g for g in groups if g not in GROUPS_DE]
    texts = {
        "en": ("Examples", f"{total} complete programs, sorted by topic. Each page shows the full source.",
               "How to run an example",
               ["**In the IDE:** choose the program under **Repo Examples…**, enter the IP address of the device and press **Run on Device**.",
                "**Without the IDE:** open `http://<device-ip>/tc`, choose the program under **Repository**, then a slot, and press **Download & Load**. Start it with ▶."],
               "Many programs have pin numbers or addresses at the top. Check them before you start the program on your board.",
               "Program", "What it does"),
        "de": ("Beispiele", f"{total} vollständige Programme, nach Themen sortiert. Jede Seite zeigt den ganzen Quelltext. Die Beschreibungen stehen so in den Programmen, meist auf Englisch.",
               "Ein Beispiel starten",
               ["**In der IDE:** das Programm unter **Repo Examples…** auswählen, die IP-Adresse des Geräts eintragen und **Auf Gerät** drücken.",
                "**Ohne IDE:** `http://<geraete-ip>/tc` öffnen, das Programm unter **Repository** und einen Slot auswählen, dann **Download & Load** drücken. Mit ▶ starten."],
               "Viele Programme haben oben Pin-Nummern oder Adressen. Prüfen Sie diese, bevor Sie das Programm auf Ihrem Board starten.",
               "Programm", "Zweck"),
    }
    for lang, (h1, lead, run, steps, warn, c1, c2) in texts.items():
        out = [f"# {h1}", "", lead, "", f"## {run} {{ #run }}", ""] + [f"- {s}" for s in steps] + ["", "!!! warning \"\"", f"    {warn}", ""]
        for g in order:
            out += [f"## {GROUPS_DE.get(g, g) if lang == 'de' else g} {{ #{github_slug(g)} }}", "", f"| {c1} | {c2} |", "|---|---|"]
            for name, title, text in groups[g]:
                short = text if len(text) <= 170 else text[:170].rsplit(" ", 1)[0].rstrip(",;:. ") + " …"
                if short.count("`") % 2:
                    short += "`"
                out.append(f"| [{title}]({name}.md)<br>`{name}.tc` | {short} |")
            out.append("")
        (EXAMPLES_DST / f"index{TEXT[lang]['suffix']}.md").write_text("\n".join(out), encoding="utf-8")
    print(f"  wrote {total} example pages + index")


def _screenshot_block(name: str) -> str:
    """Emit an image tag if tinyc_docs/images/examples/<name>.{png,jpg,gif} exists."""
    for ext in ("png", "jpg", "jpeg", "gif", "webp"):
        if (DOCS / "images" / "examples" / f"{name}.{ext}").exists():
            return f"![{name}](../images/examples/{name}.{ext}){{ loading=lazy }}\n"
    return ""


# ── Releases ─────────────────────────────────────────────────────────────────

REL = "https://github.com/gemu2015/Sonoff-Tasmota/releases"
RELEASES = {
    "en": f"""# Downloads

The current version is **{{{{ tinyc_version }}}}**. All files are on the [release page]({REL}/tag/testing).

[Download the current files :material-download:]({REL}/tag/testing){{ .md-button .md-button--primary }}
[All versions]({REL}){{ .md-button }}

## Firmware

| Chip | File name starts with | Contents |
|---|---|---|
| ESP32, 4 MB | `tinyc32-4M-plain` | Basic set without camera and LVGL |
| ESP32-S3, 16 MB | `tinyc32s3` | Camera, LVGL, USB host |
| ESP32-C3, 4 MB | `tinyc32c3` | No camera |
| ESP32-C6, 4 MB | `tinyc32c6` | No camera |
| ESP32-P4, 16 MB + PSRAM | `tinyc32-p4-full` | DSI display with LVGL, MIPI camera, audio |
| ESP32-S31, 16 MB + PSRAM | `tinyc32s31` | Audio, USB drives, SD card; no camera yet |
| ESP8266, 4 MB | `tinyc8266-4M` | Reduced set, one program at a time |

The `tinyc32s3-eth-…` images are for ESP32-S3 boards with W5500 Ethernet, see [Energy management](gallery/energy.md).

!!! danger "Pick the image for your flash size"
    A 16 MB image on a board with 4 or 8 MB does not start. The flash size is shown on the Tasmota **Information** page.

## `.bin` or `.factory.bin`?

| Your situation | File |
|---|---|
| New board, connected by USB cable | `.factory.bin`. It replaces everything on the chip, including settings and files. |
| Tasmota already runs on the device | `.bin`, through **Firmware Upgrade** or `OtaUrl` and `Upgrade 1` |

After each firmware update, run `TinyCIde` in the console. This fetches the matching IDE.

## Plugins

Plugins add large features only where they are needed. They need a plugin partition.

| File | Feature | Guide |
|---|---|---|
| `MATTERF_32.bin` (S3), `MATTERF_32r.bin` (C3, C6, P4) | Matter | [Matter plugin](guides/matter-plugin.md) |
| `PICOTTS_32.bin` (ESP32, S3), `PICOTTS_32r.bin` (P4, S31) | Speech output | [Speech plugin](guides/picotts-plugin.md) |
| `I2SAUDIO_32.bin` (ESP32, S3), `I2SAUDIO_32r.bin` (P4, S31) | Sound output and microphone | [Speech plugin](guides/picotts-plugin.md) |

!!! danger "Creating a plugin partition erases the file system"
    Back up scripts, settings files and the Matter pairing first. The guides explain how.

What changed in each version is in the [change log]({GITHUB}/CHANGELOG.md).
""",
    "de": f"""# Downloads

Die aktuelle Version ist **{{{{ tinyc_version }}}}**. Alle Dateien liegen auf der [Release-Seite]({REL}/tag/testing).

[Aktuelle Dateien herunterladen :material-download:]({REL}/tag/testing){{ .md-button .md-button--primary }}
[Alle Versionen]({REL}){{ .md-button }}

## Firmware

| Chip | Dateiname beginnt mit | Inhalt |
|---|---|---|
| ESP32, 4 MB | `tinyc32-4M-plain` | Grundumfang ohne Kamera und LVGL |
| ESP32-S3, 16 MB | `tinyc32s3` | Kamera, LVGL, USB-Host |
| ESP32-C3, 4 MB | `tinyc32c3` | ohne Kamera |
| ESP32-C6, 4 MB | `tinyc32c6` | ohne Kamera |
| ESP32-P4, 16 MB + PSRAM | `tinyc32-p4-full` | DSI-Display mit LVGL, MIPI-Kamera, Audio |
| ESP32-S31, 16 MB + PSRAM | `tinyc32s31` | Audio, USB-Laufwerke, SD-Karte; noch ohne Kamera |
| ESP8266, 4 MB | `tinyc8266-4M` | verkleinerter Umfang, nur ein Programm gleichzeitig |

Die Images `tinyc32s3-eth-…` sind für ESP32-S3-Boards mit W5500-Ethernet, siehe [Energiemanagement](gallery/energy.md).

!!! danger "Das Image muss zur Flashgröße passen"
    Ein 16-MB-Image startet auf einem Board mit 4 oder 8 MB nicht. Die Flashgröße steht in Tasmota auf der Seite **Informationen**.

## `.bin` oder `.factory.bin`?

| Ihre Lage | Datei |
|---|---|
| Neues Board am USB-Kabel | `.factory.bin`. Sie ersetzt alles auf dem Chip, auch Einstellungen und Dateien. |
| Auf dem Gerät läuft schon Tasmota | `.bin`, über **Firmware Upgrade** oder `OtaUrl` und `Upgrade 1` |

Geben Sie nach jedem Firmware-Update `TinyCIde` in der Konsole ein. Das holt die passende IDE.

## Plugins

Plugins bringen große Funktionen nur dorthin, wo sie gebraucht werden. Sie benötigen eine Plugin-Partition.

| Datei | Funktion | Anleitung |
|---|---|---|
| `MATTERF_32.bin` (S3), `MATTERF_32r.bin` (C3, C6, P4) | Matter | [Matter-Plugin](guides/matter-plugin.md) |
| `PICOTTS_32.bin` (ESP32, S3), `PICOTTS_32r.bin` (P4, S31) | Sprachausgabe | [Sprach-Plugin](guides/picotts-plugin.md) |
| `I2SAUDIO_32.bin` (ESP32, S3), `I2SAUDIO_32r.bin` (P4, S31) | Tonausgabe und Mikrofon | [Sprach-Plugin](guides/picotts-plugin.md) |

!!! danger "Beim Anlegen der Plugin-Partition wird das Dateisystem gelöscht"
    Sichern Sie vorher Skripte, Einstellungsdateien und die Matter-Kopplung. Die Anleitungen erklären, wie das geht.

Was sich in jeder Version geändert hat, steht im [Änderungsprotokoll]({GITHUB}/CHANGELOG.md) (englisch).
""",
}


def main() -> int:
    if not TINYC.exists():
        print(f"error: {TINYC} not found", file=sys.stderr)
        return 1
    print("Populating tinyc_docs/:")
    # These folders hold generated pages only; start clean so that a renamed page leaves nothing behind.
    for folder in (REFERENCE_DST, GUIDES_DST, EXAMPLES_DST):
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
    for old in ("reference.md", "reference.de.md"):     # one long page until 12/2026
        (DOCS / old).unlink(missing_ok=True)
    build_reference("en", "TinyC_Reference.md")
    build_reference("de", "TinyC_Reference_DE.md")
    build_guides()
    build_custom_builds()
    build_examples()
    for lang, text in RELEASES.items():
        (DOCS / f"releases{TEXT[lang]['suffix']}.md").write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
