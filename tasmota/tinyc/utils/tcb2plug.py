#!/usr/bin/env python3
"""Wrap a TinyC .tcb into a plugin data module (type xtcb) for the plugin partition.

Usage: tcb2plug.py prog.tcb [-n NAME] [-o out.bin]
Upload the result on the device page /modu (the file name is NAME_32.bin, the part after the last
underscore is stripped, so the module is called NAME). The TinyC loader looks up NAME = file name
without path and ".tcb".

Header (128 bytes, FLASH_MODULE layout, little endian):
  0 sync 0x55aaFC4A | 4 arch (0, unused) | 8 type 5 (MODULE_TYPE_TCB) | 12 revision 1
  16 name[16] | 40 size (header + body) | 56 CRC32 of the body | rest 0
"""
import argparse, os, struct, sys, zlib

SYNC = 0x55aaFC4A
TYPE_TCB = 5
HDR = 128

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tcb")
    ap.add_argument("-n", "--name")
    ap.add_argument("-o", "--out")
    a = ap.parse_args()
    body = open(a.tcb, "rb").read()
    name = a.name or os.path.splitext(os.path.basename(a.tcb))[0]
    if len(name) > 15:
        # same rule as the firmware (TinyCModuleName): first 10 characters + '~' + 4 hex digits of the CRC32 of the full name
        short = "%s~%04x" % (name[:10], zlib.crc32(name.encode("ascii")) & 0xffff)
        print("note: name '%s' is longer than 15 characters, module name is '%s'" % (name, short), file=sys.stderr)
        name = short
    if "_" in name:
        print("note: the underscore is fine, the arch suffix _32 is added after it", file=sys.stderr)
    hdr = bytearray(HDR)
    struct.pack_into("<IIII", hdr, 0, SYNC, 0, TYPE_TCB, 1)
    hdr[16:16 + len(name)] = name.encode("ascii")
    struct.pack_into("<I", hdr, 40, HDR + len(body))
    struct.pack_into("<I", hdr, 56, zlib.crc32(body) & 0xffffffff)
    out = a.out or "%s_32.bin" % name
    open(out, "wb").write(bytes(hdr) + body)
    print("%s: name=%s body=%d bytes crc=%08x total=%d" % (out, name, len(body), zlib.crc32(body) & 0xffffffff, HDR + len(body)))

if __name__ == "__main__":
    main()
