"""mkdocs hook: replaces {{ tinyc_version }} with TC_RELEASE from the firmware source, so no page carries a version by hand."""
import re
from pathlib import Path

HEADER = Path(__file__).resolve().parent.parent / "tasmota" / "include" / "xdrv_124_tinyc_vm.h"
VERSION = re.search(r'#define\s+TC_RELEASE\s+"([^"]+)"', HEADER.read_text(encoding="utf-8", errors="replace")).group(1)


def on_page_markdown(markdown, **kwargs):
    return markdown.replace("{{ tinyc_version }}", VERSION)
