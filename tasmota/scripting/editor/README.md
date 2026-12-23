# Script editor for the Scripter page

Optional add-on for `/s10` ("Configure script"). It turns the plain text field into a small
editor. **Off by default**; without the define the firmware is unchanged.

```c
#define USE_SCRIPT_WEB_EDITOR   // about 6.3k flash on an ESP8266
```

It needs `USE_UFILESYS` and `USE_SCRIPT_WEB_DISPLAY`, otherwise the compiler warns and leaves
it out. Tested on an ESP8266 (4M) with Safari/WebKit and Chromium. Not tested: ESP32, Firefox,
phones, a device with a web password.

## What it does

- Highlighting: numbers, numeric variables and functions in red/orange, text, string variables
  and functions in green. The type comes from the `>D` section; unknown names stay plain.
- The commented source is kept on the device as `/<name>.tas`. The stripped version (no comment
  lines, empty lines, indents) becomes `/script.txt`, so comments do not count against the
  script buffer. Its second line `;<name>.tas` names the source. The rules are those of the Mac editor:
  comments behind a statement stay.
- "Load ..." lists the `*.tas` files on the device and, on request, the examples in this
  repository. The browser fetches those itself, only when that entry is picked.
- Saving stays on the page.

| Function | Keys |
|---|---|
| Search, next / previous | Ctrl/Cmd+F, Enter / Shift+Enter, Ctrl/Cmd+G |
| Go to line 120 | `:120` in the search field |
| Replace one / all | buttons |
| Comment on/off | `;` button, Ctrl/Cmd+`/` or `#` |
| Move / duplicate a line | Alt+Up, Alt+Down / Ctrl/Cmd+D |
| Save | Ctrl/Cmd+S |

## Firmware side

All of it is inside `#ifdef USE_SCRIPT_WEB_EDITOR` in `xdrv_10_scripter.ino`: one script tag on
the page, the address `/se.js`, and the script is sent from its buffer instead of through a
`String` copy. That copy (up to 8k) can restart an ESP8266 when the script is nearly full.

## Changing it

Edit `sedit.js`, then run `python3 build.py`. It writes `tasmota/include/script_editor.h`.
