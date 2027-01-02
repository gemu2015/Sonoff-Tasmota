# SMGW reader 1.4.3: smart meter gateway over the HAN interface with TinyC

By meierchen006 (forum name), taken over into the repository with his consent. Reads the official 15-minute meter
readings (consumption 1.8.0, feed-in 2.8.0) from a PPC smart meter gateway (test version: Theben CONEXA 3.0) over its HAN interface, keeps them as text on the SD card, shows day / month / year
and offers CSV and an Excel query. Optional daily FTP backup. Optional electricity cost calculation from the same readings (slot 2 and `smgw_kosten.html`).

**Version 1.4.3 (02.01.2027)** – replaces 1.4.2. **One number for everything** (since 1.3.0): the scripts (slots 0–4), the four pages and the guide all carry 1.4.3. When updating, load all parts you use, then everything fits together.
The scripts and the guide have the version in their file names, the pages keep their names (the firmware serves them as `/smgw.html.gz`, `/smgw_kosten.html.gz`, `/smgw_evu.html.gz` and `/smgw_hm.html.gz`) and show it inside.
`VERSION-1.4.3.txt` lists what goes where on the device and the md5 sums of all files.

New in 1.4.3 – cost page, free period with and without module 3:
- **`smgw_kosten.html`**, tab "Zeitraum frei": when module 3 was booked for only part of the period (e.g. after a change of supplier), the comparison for the other months was missing.
  Now an extra line shows what those days would have cost with module 3, plus the sum over the whole period.
- New in the same tab: the monthly module 3 table (columns "gespart" = booked, part of the costs, and "möglich gewesen" = not booked, comparison only) and the button "Drucken" (A4).
- Corrected texts: header of the printout (own values before the first gateway value), notes below the module 3 table. The costs themselves do not change.
- Update: load `smgw_kosten.html.gz`. All slots and the other pages work as in 1.4.2, they only carry the common number. No new firmware needed.
- Tested on the author's reader on 02.01.2027; periods of 1 to 36 months printed on the PC.
- Guide 1.4.3 (`ANLEITUNG-SMGW-Leser_1.4.3.pdf`): 11.4 extended.

New in 1.4.2 – LED for aligning the reading head, comparison table for module 3, fixes:
- **Slot 3, LED (idea and first version by gemu2015)**: the RGB LED of the ESP32-S3-ETH (GPIO 21) flashes green for every data record from the meter, so the reading head
  can be aligned right at the meter. Switch "LED blitzt bei jedem Datensatz", on by default. ESP32-S3 only; on the P4 board, or when GPIO 21 is used otherwise, slot 3 does not touch the pin.
  Meters without the PIN (whole kWh only): the LED follows every record for 10 minutes after start or "Speichern", later only changed values. During these
  10 minutes single values can be missing in the SENSOR message of the SML driver. New JSON fields `led` and `ledN` in `/smgwevu`.
- **`smgw_evu.html`**: when the meter has sent nothing new for more than 30 s, the page no longer shows the last power as the current value. It shows "–" with the time of
  the last value, the curve and the values per phase stay empty, the last meter reading stays.
- **`smgw_kosten.html`**: a billing year without module 3 now has a monthly table too, "Vergleich: So wäre es mit § 14a Modul 3" (comparison only, not part of the costs).
  The XML window opens in the visible part of the page (since 1.4.0 it could open far below), and explains what the metering point number contains.
- **`smgw.html`**: tabs Status and Logbuch show the name of the metering operator when the names of the gateway's tariff profiles contain it (pattern seen on PPC gateways).
- Update: load slot 3, `smgw.html.gz`, `smgw_kosten.html.gz` and `smgw_evu.html.gz`. Slots 0, 1, 2, 4 and `smgw_hm.html` work as in 1.4.1, they only carry the common number.
  No new firmware needed when coming from 1.4.1 (TinyC 1.6.91 or later).
- Tested on the author's reader (EMH eHZ with PIN) on 01.01.2027; meters without PIN, the P4 board and a used GPIO 21 only with a simulated driver on the PC.
- Guide: new section 12.3 (aligning with the LED); 9.6, 11.4, 11.11 and 12.4 extended.

New in 1.4.1 – stored logins better protected:
- **`/smgwzugang` now checks the web password itself** (`webOn(4, "/smgwzugang", 1)`, TinyC 1.6.91 or later). The key handed out by the command `ZugangTok` (since 1.3.0) is gone:
  Tasmota also publishes every command response via MQTT and writes it to the log, so the key was readable there. With it, logins could be changed but no passwords read.
- **Load slot 1 and `smgw.html.gz` together.** Everything else works as in 1.4.0 and only carries the common number. No new firmware needed.
- Guide: section 6.3 updated.

New in 1.4.0 – monthly readings, quality of the readings, recipients, tariff XML, Theben test version:
- **Update the firmware first: slot 1 (and slot 3) need TinyC 1.6.91 or later** (`webOn` with web password). Older firmware rejects them with a message.
  Load slot 0 and slot 1 together, plus `smgw.html.gz` and, with the cost calculation, `smgw_kosten.html.gz`.
- **Monthly readings of the gateway (TAF 1)**, tab TAF: the end-of-month readings the gateway forms for billing, fetched once a day, stored in `/smgw_taf1.txt` and
  compared with the stored 15-minute values (TAF 7). The table names the day of each reading and shows at most the last 25 months; all months stay stored.
- **Quality of the readings**, tab Status: the reader now evaluates the status the gateway delivers with each reading and lists values that are invalid or missing
  (`/smgw_wertstatus.txt`), starting with the first complete day after the update. Also new there: meter number, clock and last time sync of the gateway, how long it keeps the readings.
  Tab TAF: details of every evaluation profile.
- **"An wen gingen meine Daten?"** (who received my data), tab Logbuch: per billing period the market participant the gateway sent the readings to. The gateway only knows an ID; the name can be typed in.
  For this slot 0 also keeps the logbook unabridged (`/smgw_logbuch.secret`); without a login the page still shows `***`. FTP backup of the unabridged logbook: switch, **off by default** (`SMGWFtpLog`).
- **Meter number, metering point, billing party and participant IDs** are shown only to a user logged in at the reader; they are not in MQTT, log or status.
- **Tariff XML (VDE-AR 2418-6)** on the cost page, button "XML": write the time zones of a tariff sheet as a file for TRuDI (PTB) or read them from a supplier's file.
  Times and tariff stages only, the format has no prices. Checked against the schema and recalculated for every quarter hour; not yet tried in TRuDI itself.
- **Theben CONEXA 3.0 – test version, testers wanted**: built from the manufacturer's interface description and tested only against a simulated gateway. The same slot 0 handles both manufacturers
  (field "Hersteller des Gateways"). 15-minute values, meter number and firmware version; no logbook, TAF 1 or quality yet. PPC works as before.
- Slot 0 repeats writing `/smgw_status.txt` when no file could be opened – before, the page could show "fetch running" until the next fetch.
- Guide: new sections 3.2 (Theben), 9.8 (monthly readings, quality, meter number) and 11.11 (tariff XML), 9.6 extended.
- Slots 2, 3 and 4, `smgw_evu.html` and `smgw_hm.html` work as in 1.3.1, they only carry the common number.

New in 1.3.1 – meter number, gateways that deliver only feed-in, guide:
- **`slot3-smgw_evu_1.3.1.tc`** and **`smgw_evu.html` 1.3.1**: slot 3 can read the **number of the EVU meter**. The switch "Zählernummer lesen" is off by default.
  The number identifies the connection, so only a user logged in at the reader gets it (own route `/smgwnr` behind the web password); without a login the page says so.
  **Needs TinyC 1.6.91 or later** – older firmware rejects slot 3 with a message: update the firmware first, then load the slot.
- **`smgw.html` 1.3.1** and **`smgw_kosten.html` 1.3.1**: a gateway that delivers **only feed-in (2.8.0)**, no consumption (1.8.0), is now shown correctly.
  Before, month, year, all years and best values stayed empty and the cost page said "Noch keine Zählerstände". Consumption shows "–"; the cost page counts it as 0 kWh.
  Tested with simulated data only (own readings without 1.8.0). With both values, or with consumption only, the pages show the same as 1.3.0.
- **Guide 1.3.1** (`ANLEITUNG-SMGW-Leser_1.3.1.pdf`, 77 pages): meter number (12.6), feed-in only (section 1), two gateways in one house (section 3: one reader per gateway).
- Slots 0, 1, 2 and 4 and `smgw_hm.html` work as in 1.3.0, they only carry the common number.

New in 1.3.0 – EVU meter with a TTL reading head, Home Manager 2.0, slots 0 to 2, the pages and the guide:
- **EVU meter with a TTL reading head** (optional extension, guide section 12): a TTL reading head on the optical interface of the meter is connected
  directly to the reader (GPIO 16 RX / 17 TX). New **`slot3-smgw_evu_1.3.0.tc`** and page **`smgw_evu.html` 1.3.0** (red tab "EVU-Zähler", only when slot 3 runs):
  power every second, meter readings 1.8.0 / 2.8.0, curve of the last 15 minutes, history from minute values on the SD card (`/evu/YYYY-MM-DD.txt`),
  comparison with the gateway, values per phase and grid values when the meter delivers them, and optionally sending the values by UDP as global
  variables (`Tis`, `Tos`, `Po`, ...; off by default). Sends nothing when the meter has been silent for more than 20 s (no stale values).
  When the SD card cannot be written, slot 3 keeps up to 60 minutes in memory and writes them later; `/smgwevu?r=3` lists the last 16 faults.
  Needs the SML driver in the firmware (`USE_SML_M`, included in the ready-made firmware). Without a reading head, simply do not load slot 3 and the page.
- **Meter selection and settings page** come unchanged from **ottelo**'s building blocks `sml_descriptor.tc` and `ui_common.tc`
  (`tasmota/tinyc/examples/common`, included by slot 3; https://github.com/ottelo9/tasmota-sml-script) – used with his consent, thank you.
  They are not a fixed interface; slot 3 was tested against the state of commit e84cc39a09 (26.11.2026).
- **SMA Sunny Home Manager 2.0** (optional extension, guide section 13): new **`slot4-smgw_hm_1.3.0.tc`** and page **`smgw_hm.html` 1.3.0** (violet tab "SMA-HM2",
  only when slot 4 runs). Listens to the Speedwire multicast (239.12.255.254:9522, five packets per second) and shows voltage, current, active / apparent / reactive
  power and cos phi per phase and the grid frequency. **Receive only**: it queries no device, switches nothing and stores nothing. Not an SMA product.
  **Needs the new firmware** (`CONFIG_LWIP_L2_TO_L3_COPY=y`, see below), otherwise the WiFi of the reader can drop out.
- **`slot0-smgw_1.3.0.tc`** replaces 1.1.11: the first fetch finds the first readings fast – before the first reading it asks only every 30th day and
  then searches day by day for the exact first day (up to 1.1.11 every single day from 01.01.2024). New field "Erste Daten suchen ab" (console `SMGWStart`).
  FTP backup: a missing target folder on the server is created (MKD level by level, log line "SMG: FTP-Zielordner ... angelegt");
  with slot 3 the backup includes the EVU day files (`/evu/YYYY-MM-DD.txt` into `<target>/evu/`) and `/sml_meter.def`, and `SMGWFtp restore`
  brings them back (EVU files of the last 370 days, `/sml_meter.def` only when it is missing on the SD).
- **`slot1-smgwweb_1.3.0.tc`** replaces `slot1-smgwweb_1.1.0.tc` – **please update, it protects the stored logins**: up to 1.1.0 `/smgwzugang` did not check the
  web password (webOn pages do not; found by gemu2015). It now needs a key (18 digits from the hardware random generator, new on every boot) that only the
  command `ZugangTok` hands out, so with a web password only a logged-in page gets it. `smgw.html` 1.3.0 fetches it itself. A new FTP server or user needs
  the password typed in again.
- **`smgw.html` 1.3.0**: field "Erste Daten suchen ab"; for 2 minutes after a restart the header says "wartet nach Neustart bis ..."; tab "EVU-Zähler".
  **`smgw_kosten.html` 1.3.0**: the same tab. **All three pages**: the main tabs switch without reloading the page (header stays, a page once opened stays
  loaded in the background and asks nothing there; F5 shows the same tab again). The main tabs appear together, only the chosen one is coloured.
  Finished months are kept in the browser (IndexedDB, shared by the reader and the cost page, used only when the day count matches the
  device's day list, re-checked once a day in the background), so opening a page fetches only the current month (cost page about 4 s
  instead of 17 s on the author's reader). Files from the SD card are fetched one after another; on "503 busy" or a broken transfer the
  pages wait briefly and ask again instead of showing an empty month. Opened on port 82 they jump to port 80 (login and `/cm` exist only there).
- Tested on the author's reader since 21.12.2026 (EMH eHZ, reading head on GPIO 16/17): slot 3 about 58 values per minute with the median filter,
  UDP to a data logger; slot 0 found the first day after about 15 s and restored a deleted EVU day file byte for byte.
- **Guide 1.3.0** (`ANLEITUNG-SMGW-Leser_1.3.0.pdf`, 74 pages): new section 12 (EVU meter: hardware, slot 3, page, settings, UDP, short "ghost peaks"
  every one to two minutes explained, meter display going wild: set TX to "None" for meters that send on their own), field "Erste Daten suchen ab" in sections 7 and 9.1, new section 13 (Home Manager 2.0, slot 4), seven new pictures (21–27).
- **`slot2-smgwkosten_1.3.0.tc`** replaces 1.1.1: when the price server does not answer, the pause before the next try grows from 10 to 30 to 60 minutes
  (before: always 10; every failed try holds the reader up for about 10 s).
- **Please update the firmware too**: with the previous image the WiFi could drop out for 10–20 s when a slot receives UDP (slots 3 and 4) while a large page
  is being sent. The build template in `firmware/` now has `CONFIG_LWIP_L2_TO_L3_COPY=y`.

New in 1.2.12 – slot 0, the reader page and the guide:
- **`slot0-smgw_1.1.11.tc`** replaces `slot0-smgw_1.1.9.tc` (1.1.10 was only an intermediate state):
  - Logbook: a day without entries no longer stops the download. Some gateways answer such a day only with "Keine Daten vorhanden."
    and no table; up to 1.1.9 the download stopped there. Now the day counts with 0 entries and the next day follows (1.1.10).
  - The nightly FTP backup now includes the logbook (`smgw_logbuch.txt`, only when changed, and `smgw_logbuch_bis.txt`);
    `SMGWFtp sync` always sends it, `SMGWFtp restore` brings it back when it is larger on the server. Reason: the metering operator can switch
    profiles off remotely – what is only in the gateway is not safe.
  - The day of the last successful backup is kept (line 5 of `/smgw_ftp.pos`, status field "ftpok"). If it is older than 2 days, the log
    gets one line "SMG: WARNUNG FTP-Sicherung: ..." per day and the MQTT block reports `"FTP_ok":0` (otherwise 1; missing without FTP target).
  - Logbook every 7 days automatically: once a day from 01:00, if the stored logbook is 7 or more days behind yesterday (the 02:00 backup
    then saves it). Only after the logbook was downloaded once by hand.
- **`smgw.html` 1.2.12**: tab Logbuch, "Alle Einträge" has a filter row – ID (most frequent first, with count), level (only WARNING and ERROR),
  checkbox "10165 ausblenden" (the daily message "measured values provided", set by default), text search, counter "x von y". A click on an ID
  filters on it. "Logbuch als .csv" saves what the filter shows.
- Tested on the author's reader since 18.12.2026: fetch ok, first backup with the logbook (188 KB) done; page 1.2.12 with 816 logbook entries.
- **Guide 1.2.12** (`ANLEITUNG-SMGW-Leser_1.2.12.pdf`): box "Neu in Version 1.2.12", file name 1.1.11 in section 5, sections 8, 9.2 (logbook in
  backup/sync/restore, box "Die Sicherung muss laufen"), 9.4, 9.6 (automatic download, empty days, filter with new picture), 9.7 (`FTP_ok`),
  FAQ "Im Log steht WARNUNG FTP-Sicherung".
- `smgw_kosten.html`, slot 1, slot 2 and firmware unchanged.

New in 1.2.11 – slot 0, the reader page and the guide:
- **`slot0-smgw_1.1.9.tc`** replaces `slot0-smgw_1.1.8.tc`: meter readings over **MQTT**. `JsonCall` adds a block "SMGW" to the normal Tasmota
  telemetry (`tele/<topic>/SENSOR`, every `TelePeriod`, default 300 s):
  `"SMGW":{"Zeit":"YYYY-MM-DD hh:mm","Bezug_kWh":…,"Einspeisung_kWh":…,"Leistung_Bezug_W":…,"Leistung_Einspeisung_W":…}`.
  Zeit = time of the last meter reading of today (meter 1); kWh = registers 1.8.0 / 2.8.0 as delivered by the gateway; the power is the mean of
  the last quarter hour (difference to the quarter before × 4) – the gateway has no instantaneous power. Missing values are left out.
  The values change after every fetch of the running day ("Takt heute" needed, e.g. 60 min); after a restart they are preset from
  `/smgw_heute.txt`. Only meter 1. Without an MQTT broker everything runs as before.
- **`smgw.html` 1.2.11** (1.2.10 was only an intermediate state): the power columns of the quarter-hour table are named "Bezug kW (berechnet)" /
  "Einsp. kW (berechnet)" (calculated) with a tooltip. For the last stored day the 00:00 reading of the next day is taken from `smgw_heute.txt`,
  so the last quarter hour 23:45–24:00 and the day total are complete at once instead of after the 00:20 fetch.
- Tested on the author's reader since 17.12.2026: MQTT values arrived in Home Assistant every hour overnight without a gap.
- **Guide 1.2.11** (`ANLEITUNG-SMGW-Leser_1.2.11.pdf`): box "Neu in Version 1.2.11", MQTT in section 1, file name 1.1.9 in section 5,
  new section 9.7 "MQTT und Home Assistant" (fields, Takt, TelePeriod, example `configuration.yaml`, energy dashboard).
- `smgw_kosten.html`, slot 1, slot 2 and firmware unchanged.

New in 1.2.9 – the reader page and the guide:
- **`smgw.html` 1.2.9** shows loading errors instead of a silent "keine Daten" (no data):
  - Header: red box "Tagesliste nicht geladen" when `/smgw_tage.txt` does not arrive (no answer or an HTTP error), with "Erneut laden" (reload);
    "Tagesliste leer" when it arrives empty although slot 0 reports days as stored ("gespeichert bis …") – `/smgwf` answers a missing file with an
    empty body, not 404 – with a link to check the file over port 82. A new reader without data and a running fetch show no box.
    Up to 1.2.8 the page only said "keine Daten" and the paging buttons were grey.
  - Tab "Tag": red box "<month> nicht geladen" or "Werte von heute nicht geladen" with "Erneut versuchen" (retry). A month whose file did not
    arrive is no longer remembered as empty until the page is reloaded; the yearly peaks then say "unvollständig" and are not cached.
  - Tab "Logbuch": when the download stops (e.g. "Tag 2025-08-30 nicht gelesen"), a red box names the day and says that "0 Einträge" does not
    mean an empty logbook; the console lines "SMG: Logbuch …" show the reason. The CSV button no longer says "erst herunterladen" right after a download.
  - Tested on real data of a reader through a test server that fakes the errors (normal, list HTTP 500, list empty, month without answer + retry,
    logbook stopped on the first day). Running on the author's reader since 13.12.2026.
- **Guide 1.2.9** (`ANLEITUNG-SMGW-Leser_1.2.9.pdf`): box "Neu in Version 1.2.9", section 9.6 item "Abbruch", new FAQ on the red boxes.
- `smgw_kosten.html`, slot 0, slot 1, slot 2 and firmware unchanged.

New in 1.2.8 – both pages and the guide:
- **`smgw_kosten.html` 1.2.8**: §14a module 3 with time windows **per quarter**. Part 3 of the tariff sheet shows Q1 to Q4, each with a table
  low load | standard load | high load and the day bar below; standard load is worked out by the page (all remaining times, also several windows).
  Tick "Modul 3 gilt in Qn" (off = the whole quarter at standard), "Zeiten übernehmen von" copies the windows of another quarter. Per tariff sheet,
  so each year has its own; calculated only with "Modul 1 + 3" at the supplier and from "Modul 3 gilt ab". `/smgw_tarif.json` gets `fensterQ`
  (four lists); older files (one list `fenster` for all quarters) are taken into all four quarters on loading and calculate as before. `fenster`
  stays in the file (windows of the first ticked quarter), so older pages still read it. The price plan starts a new section at a quarter
  boundary when the next quarter has other windows. Tested on real data: with the old tariff file 1.2.8 calculates exactly as 1.2.7; with
  windows per quarter 35,040 quarter hours of 2027 checked against the price plan, no difference; 1.2.7 reads a file saved by 1.2.8.
- **Both pages**: the button "Als PDF drucken" is now "Drucken" (the print dialog offers paper or PDF, depending on the chosen printer);
  tariff comparison "im Druck: …" instead of "im PDF: …". Tab Status, row "Seite", shows 1.2.8.
- **Guide 1.2.8** (`ANLEITUNG-SMGW-Leser_1.2.8.pdf`): boxes "Neu in Version 1.2.8" and "Version 1.2.6 und 1.2.7", slot 0 file name 1.1.8,
  11.3 module 3 per quarter (new picture 07b), "Drucken" (pictures 01, 06, 08, 09).
- Slot 0, slot 1, slot 2 and firmware unchanged.

New in 1.2.7 – only the two pages:
- **`smgw_kosten.html` 1.2.7**: when the current year (and the previous month) has no meter readings but older months do, the page now loads the
  older months right away. Up to 1.2.6 it loaded only the current year first, found no day, showed "Noch keine Zählerstände" and stopped, so the
  older months never came. Tested on real data shifted back by one year and without feed-in; with normal data it calculates as 1.2.6.
- **`smgw.html` 1.2.7**: the buttons "Tabelle der Viertelstunden / Tage / Monate / Jahre" are green like the selected tab, so they are easy to find
  (meter readings per quarter hour and per day). Tab Status, row "Seite", now shows 1.2.7 (it still said 1.2.3 since 1.2.4).
- Slot 0, slot 1, slot 2, guide and firmware unchanged.

New in 1.2.6 – slot 0 and both pages, for gateways that deliver only consumption 1.8.0 (no feed-in 2.8.0):
- **`slot0-smgw_1.1.8.tc`** replaces `slot0-smgw_1.1.7.tc`: the day line in `/smgw_tage.txt` is written also when only one of the two values comes
  (the missing field stays empty). Up to 1.1.7 a day needed both values – without feed-in the file was never created, the page stayed empty and every
  restart fetched again from 01.01.2024. A day that is already in the month file is not appended a second time (only the day line is written).
  Tested on a PPC gateway on 11.12.2026 (last day line removed, restart: same day line byte for byte, month file unchanged) and in the forum on a gateway without 2.8.0.
- **`smgw.html` 1.2.6**: days, months and peaks show the consumption when feed-in is missing, instead of dropping the day.
  FTP box: example Home Assistant FTP add-on (rights upload, download, dirlist, share; target folder below `/share`) or a USB stick on the router.
- **`smgw_kosten.html` 1.2.6**: rows without feed-in are calculated (empty field = 0). Before, reading cut the empty last field and dropped the row,
  so the page found no day at all. With both values it calculates as 1.2.3 (compared on real data).
- Slot 1, slot 2, guide and firmware unchanged.

New in 1.2.5 – slot 0 and the guide:
- **`slot0-smgw_1.1.7.tc`** replaces `slot0-smgw_1.1.6.tc`: after each request it waits up to **15 s** for the first byte of the gateway's answer.
  Before, `tlsReadLine` gave up after 3 s without a byte (`TC_TLS_IDLE_MS` of the firmware). A gateway in the forum answered more slowly; the reader
  logged "Stufe 3" (no status line) although `tlsConnect` was ok. The log now shows `SMG: Antwort nach ... ms` when the gateway needs more than 2 s,
  and after a failed request a second line `SMG: Diagnose <step>: Wartezeit auf die Antwort ... ms`. Tested on a PPC gateway on 06.12.2026.
- **Guide 1.2.5** (`ANLEITUNG-SMGW-Leser_1.2.5.pdf`): box "Neu in Version 1.2.5", file names, FAQ on the diagnose line.
- Pages, slot 1, slot 2 and firmware unchanged.

New in 1.2.4 – only the guide:
- Box "Das brauchst du" (what you need) at the very beginning; request for feedback from users of gateways by other manufacturers.
- Section 1: consumption and feed-in depend on the evaluation profiles the metering point operator enables for the HAN access. How to check:
  tab TAF of the reader, and the gateway log book (event 10215 "Auswerteprofil ... wurde aktiviert", BEZUG / EINSP).
- Section 7: gateway lockout corrected – observed 5 minutes each time. Section 9.6: gateway self-test restart every 28 days, counted from the last restart.
- FAQ "(1. Anfrage)": the first request carries no credentials, so the password is not the cause; cross-check with a laptop; a struck-out https in the browser
  only means the gateway's own certificate.
- Scripts, pages and firmware unchanged.

New in 1.2.3:
- **`smgw.html` 1.2.3**: the message next to the FTP button "Daten jetzt sichern" follows the result (red on failure, green with the result text).
  Before, it always said green "fertig" after 30 s, even when the row above showed an error.
- **`smgw_kosten.html` 1.2.3** loads faster: the own values `/smgw_eigen_JJJJ.txt` of older years (about 1.3 MB each) come from the browser storage (IndexedDB)
  in the background and are checked against the SD card at most once a day; which `/smgw_monat_JJJJ.txt` and `/smgw_ergaenzung.txt` exist is kept there too,
  so the start no longer sends nine single requests (mostly 404). A file put on the SD card by hand or from another browser shows up the next day.
  Current month: "vorläufig, bis heute HH:MM" instead of the wrong "bis gestern"; "1 Tag" instead of "1 Tage".
- Scripts, guide and firmware unchanged.

New in 1.2.2:
- **`smgw.html` 1.2.2** (27.11.2026): tab Status, row "Funkchip (WLAN)": on the ESP32-S3 (Wi-Fi built into the processor) it now says
  "im Prozessor eingebaut (keine eigene Funk-Firmware)" instead of "–". Only the ESP32-P4 has a separate radio chip (ESP32-C6) with its own firmware version.
- **One download for all files**: the release "testing" also has `tinyc32s3-eth-smgw-dateien.zip` with everything for the SD card (folder `1-SD-Karte`) and the slots
  (folder `2-TinyC-IDE-Slots`), plus README, VERSION, the guide and the Excel example. No more single downloads from GitHub, and Windows cannot append `.txt` to the `.tc` files.
- **IDE** (release 1.6.83): shows "Close" also when opened via `smgw.local`, and after "Compile" says why no device answers ("Device requires a password (HTTP 401)",
  "No device address entered", "No device reachable at <address>") instead of always "No device reachable". `TinyCIde` / "IDE aktualisieren" now fetch the same IDE.
- **Guide 1.2.2**: section 5.1 starts with the zip download; notes on the IDE updated (5.2, 5.3). The ready-made image was tested on 25.11.2026 on a fresh
  ESP32-S3-ETH, including a cold start after several minutes without power (SD card over SPI found at once, all slots started).
- Scripts and `smgw_kosten.html` unchanged.

New in 1.2.1:
- **Ready-made firmware** for the ESP32-S3-ETH: image `tinyc32s3-eth-smgw` in the release "testing" (`tinyc32s3-eth-smgw.factory.bin` for the first flash over USB,
  `tinyc32s3-eth-smgw.bin` for updates). No Wi-Fi, no MQTT, no location, **no fixed address** (LAN and Wi-Fi by DHCP) and **no FTP server**; hotspot and host name `SMGW`,
  mDNS on (`http://smgw.local/`). Build it yourself only for the ESP32-P4 or for own changes (`firmware/`, guide 4.1–4.3).
- **LAN address of the reader**: the HAN socket has no DHCP server, so the user enters a free address in the gateway's network once, tab "Einstellungen" of the reader page (guide 5.4).
  `smgw.html` 1.2.1 leaves the field empty while the LAN runs on DHCP (before it showed e.g. "0.0.0.0 (192.168.x.y)").
- **Cost page 1.2.2**: saving the tariff sheet also writes a **price plan** for other devices in the home network (e.g. an energy manager), so they can compute the
  energy price per quarter hour themselves: `/smgw_preisplan.json` and the same numbers as one line in `/smgw_preisplan.txt` (for TinyC scripts). Main meter only, no names, no variants.
  "So sieht ein Tag aus" shows the 96 quarter hours with equal width, grouped by hour.
- **Guide 1.2.1**: commissioning rewritten step by step as tested on a fresh reader (25.11.2026): pages via "Werkzeuge → Dateisystem verwalten" onto the SD card, scripts via the
  TinyC IDE into the slots, autostart "A" green (with pictures); direct download links; Windows may append `.txt` to downloaded `.tc` files.

New in 1.2.0:

- **Gateway logbook** (slot 0 1.1.6, tab "Logbuch" on the reader page): fetches the consumer logbook of the gateway only on a button press (`SMGWLogbuch`), day by day, into `/smgw_logbuch.txt`;
  identifiers are masked, the reader's own logins are left out. The page shows the last 12 errors and the days with fewer than 96 quarter hours.
- **Login / logout switch** on the reader and the cost page (only when a web password is set), so commands such as "download logbook" no longer seem to do nothing without a login.
- **Tariff variants** for the tariff comparison, **monthly advance payment per tariff sheet**, charts with a **scale** (kW per quarter hour, kWh or EUR per month / billing year).
- `SMGWTestTag` stores the raw answer as `/smgw_testtag.secret` (it contains the meter number; port 82 blocks `.secret` files).

- `slot0-smgw_1.4.3.tc`: the reader (TLS, digest login or client certificate, evaluation in 1 KB pieces, files, clock-driven schedule, FTP backup incl. logbook and EVU files, console `SMGW...`, MQTT block "SMGW").
  The first fetch starts at 01.01.2024 (§14a EnWG) and takes everything the gateway has: days for which the gateway answers "Keine Zählerdaten vorhanden"
  before the first reading are skipped and not stored; any other answer without values stops the fetch with an error instead of skipping silently.
  Once a day it stores the validity of the gateway's TLS certificate in `/smgw_gateway.json` (needs the firmware command `TinyCTlsGueltig`, see below).
  `SMGWTestTag YYYY-MM-DD` queries one day without storing anything (log line + raw answer in `/smgw_testtag.secret`), only after a successful login.
- `slot1-smgwweb_1.4.3.tc`: button on the main page, `/smgw`, `/smgwj`, `/smgwf`, `/smgwzugang`, `/smgwlb` (logged in only, needs TinyC 1.6.91). Own slot because slot 0 is busy during a fetch.
- `slot2-smgwkosten_1.4.3.tc` (optional, needs TinyC 1.6.78 or later): fetches the day-ahead exchange prices DE-LU (15 min) from api.energy-charts.info, one request per month file
  (`/smgw_boerse_JJJJ-MM.txt`), from the first year with readings (at most six years back, seven calendar years kept), the next day from 14:00;
  never while slot 0 talks to the gateway. Serves `/smgwkosten` and `/smgwb`.
- `slot3-smgw_evu_1.4.3.tc` (optional, only with a TTL reading head, needs the SML driver `USE_SML_M`): reads the EVU meter, serves `/smgwevu`
  (JSON; `?r=1` last 15 minutes per second, `?r=2` per phase in 10-second steps) and the page `/smgwevu?seite=1`, console `EVU`, optional UDP.
  Meter selection and settings from ottelo's `sml_descriptor.tc` + `ui_common.tc` (see above).
- `slot4-smgw_hm_1.4.3.tc` (optional, only with a Sunny Home Manager 2.0 in the same network): receives its Speedwire multicast, serves `/smgwhm`
  (JSON; `?r=1` power of the last 15 minutes per second, `?r=2` per phase in 10-second steps) and the page `/smgwhm?seite=1`, console `HMZ`.
- `smgw.html` (+ `.gz`, version 1.4.3 inside): the reader page. Only `smgw.html.gz` belongs on the SD card (the device always serves the `.gz` and falls back to the
  plain `.html` only when no `.gz` exists); `smgw.html` is the readable source (repack with `gzip -9 -k -n`). The switch "SMGW-Leser | Stromkosten" appears only when slot 2 answers.
  Day chart: the tooltip shows the whole quarter hour ("16:45 – 17:00 Uhr"); on the October DST day the stored quarter 02:45 covers 75 minutes
  (the gateway sends 02:00–02:45 twice, the first one is kept) and is shown as such. Button "Drucken" (one A4 page, paper or PDF) in day, month, year and all years.
- `smgw_kosten.html` (+ `.gz`, optional extension, only the `.gz` on the SD card): costs per quarter hour, day, month and billing year, with a box "§14a EnWG – calculated benefit"
  (module 1 flat rate per BNetzA BK8-22/010-A Rn. 92/93, 80 EUR gross + 3,750 kWh × grid price gross × 0.2; module 3 = cost with module 1 minus cost with modules 1 + 3).
  Tariffs as one **tariff sheet per year**; module 3 time windows per quarter (since 1.2.8). All time windows (supplier, module 3, offers) are quarter hours: "from" is included, "to" is not
  (22:00–06:00 = 22:00:00 to 05:59:59). Tariffs are stored in `/smgw_tarif.json` (written over port 83, read back and compared); before every save the previous
  version is kept as `/smgw_tarif.bak`, and saving is blocked if an existing sheet could not be read (so it is never overwritten with the example values).
  A recalculation without warranty; only the supplier's bill counts.
- `smgw_evu.html` (+ `.gz`, optional, version 1.4.3 inside, only the `.gz` on the SD card): page of the EVU meter (slot 3).
- `smgw_hm.html` (+ `.gz`, optional, only the `.gz` on the SD card): page of the Home Manager 2.0 (slot 4).
- `Muster-15min-Werte_1.0.1.xlsx`: example workbook for the Excel import of 15-minute values (guide, picture 11).
- `ANLEITUNG-SMGW-Leser_1.4.3.pdf` (+ `quellen/Anleitung-SMGW-Leser-quelle.html` and `quellen/bilder/`): where to get the files and where each one goes (section 5.1), hardware,
  network, finding the reader again, ready-made firmware or build variant, commissioning, credentials, files, operation, FTP backup, certificate, FAQ, and in section 11 the optional cost
  calculation (slot 2) including "so wird gerechnet" (all formulas), in section 12 the optional EVU meter with a TTL reading head (slot 3).

**Own use, own risk.** Ready-made firmware for the ESP32-S3-ETH in the release (see above); for the ESP32-P4 build it yourself (see the guide). Tested only with the hardware named in the guide (Waveshare ESP32-S3-ETH or
ESP32-P4-WIFI6-POE-ETH, both with LAN to the HAN socket and WLAN to the home network), a PPC gateway and a meter with consumption and feed-in.
Other gateways are not tested; a gateway without 2.8.0 (consumption only) works since 1.2.6 (tested in the forum).

**Firmware requirements when building it yourself** (the ready-made image already has all of this):
- TinyC branch `universal` from 18.11.2026 (commit `dcf163558`, `TC_MAX_FILE_HANDLES` adjustable) with `#define TC_MAX_FILE_HANDLES 8` in the device block (guide 4.3).
  Also needed: TinyC 1.6.78 or later (for `TinyCTlsGueltig`); `xdrv_124_tinyc_vm.h` changes (`TC_TLS_RX_BUF`, `tlsConnect` offering ECDSA) and,
  for login by client certificate, `TinyCTlsCert` (needs `USE_MQTT_CLIENT_CERT`).
- No fixed LAN address in the device block and no FTP server (`#undef USE_FTP`: it would hand out the `.secret` files; the nightly backup is the FTP client in the script).
- Finding the reader by name: `USE_DISCOVERY` + `WEBSERVER_ADVERTISE` in the device block, topic `SMGW` and `SetOption55 1` (`http://smgw.local/`).
  If the reader replaces an older device with the same name, delete the old entry in the FRITZ!Box network list.

**Security:** no credentials, meter numbers or gateway identifiers are in these files. The credentials live only in `*.secret` files on the device; TinyC blocks them on
ports 82/83, but Tasmota's own file manager (port 80) can download them as long as no web password is set – set one (Configuration → Other).
The pictures in the guide use example tariffs; addresses, identifiers and serial numbers are hidden or invented.
`smgw.html` loads Chart.js from a CDN (cdnjs) and, only when a certificate file is opened, node-forge (with an integrity hash).
Exchange prices: Bundesnetzagentur | SMARD.de via energy-charts.info (Fraunhofer ISE), licence CC BY 4.0; the source is named on the cost page.
