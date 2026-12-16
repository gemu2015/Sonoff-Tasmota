#!/usr/bin/python3
"""Pull the real eBUS functions and defines out of xsns_53_sml.ino (no retyping) into one include file.

usage: extract.py <xsns_53_sml.ino> <out.inc> <full|crc>
  full = everything the arbitration test needs; crc = only the CRC pieces (works on the old source too)
"""
import re, sys

src = open(sys.argv[1], encoding="utf-8", errors="replace").read()
out_path, mode = sys.argv[2], sys.argv[3]
lines = src.split("\n")


def func_text(sig_re):
    """Text of the function whose signature line matches sig_re (column 0), brace-matched."""
    pat = re.compile(sig_re)
    for i, ln in enumerate(lines):
        if pat.match(ln):
            break
    else:
        return None
    text = "\n".join(lines[i:])
    depth, started, k = 0, False, 0
    n = len(text)
    while k < n:
        c = text[k]
        if text.startswith("//", k):
            k = text.find("\n", k)
            if k < 0:
                break
            continue
        if text.startswith("/*", k):
            k = text.find("*/", k) + 2
            continue
        if c == '"' or c == "'":
            q = c
            k += 1
            while k < n and text[k] != q:
                k += 2 if text[k] == "\\" else 1
            k += 1
            continue
        if c == "{":
            depth += 1
            started = True
        elif c == "}":
            depth -= 1
            if started and depth == 0:
                return text[: k + 1]
        k += 1
    raise SystemExit("unbalanced braces for " + sig_re)


def block(start_re, end_re):
    """Lines from the first line matching start_re to the next line matching end_re (inclusive)."""
    s = next((i for i, l in enumerate(lines) if re.search(start_re, l)), None)
    if s is None:
        return None
    e = next(i for i in range(s, len(lines)) if re.search(end_re, lines[i]))
    return "\n".join(lines[s : e + 1])


parts = []
crc = [r"^uint8_t ebus_crc8\(", r"^uint8_t ebus_CalculateCRC\(", r"^uint8_t ebus_CalculateCRCWire\("]
for sig in crc:
    t = func_text(sig)
    if t:
        parts.append(t)
    elif sig.endswith("CRCWire\\("):
        parts.append("// (ebus_CalculateCRCWire not present in this source)")
    else:
        raise SystemExit("missing " + sig)

defs = block(r"^// In-firmware eBUS bus arbitration \(soA\)", r"^#endif // USE_SML_EBUS_ARB")
parts.insert(0, "\n".join(
    l for l in defs.split("\n") if l.lstrip().startswith(("#define", "#ifndef", "#endif", "#ifdef", "#else", "#if"))
    and "USE_SML_EBUS_ARB" not in l))
# the #ifndef EBA_SYN_SYM_US ... (nested #ifdef for the C6) up to and including the runtime variable
parts.insert(1, block(r"^#ifndef EBA_SYN_SYM_US", r"^uint16_t eba_syn_sym_us") if "eba_syn_sym_us" in src
             else block(r"^#ifndef EBA_SYN_SYM_US", r"^#endif"))
if mode == "full":
    for sig in [r"^static bool ebus_is_master\(", r"^int Ebm_QueueTelegram\(", r"^int Eba_WriteAddr\(",
                r"^(uint8_t|void) Eba_StreamTelegram\(", r"^static void Eba_WaitSymbolEnd\(", r"^static void Eba_Close\(", r"^static void Eba_TrackOwn\(",
                r"^void Eba_OnSymbol\("]:
        t = func_text(sig)
        if t is None:
            if "Eba_WaitSymbolEnd" in sig:
                continue
            raise SystemExit("missing " + sig)
        parts.append(t)
else:
    parts.append(func_text(r"^int Ebm_QueueTelegram\("))

open(out_path, "w").write("\n\n".join(parts) + "\n")
print("extracted", len(parts), "parts ->", out_path)
