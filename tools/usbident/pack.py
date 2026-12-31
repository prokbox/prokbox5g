#!/usr/bin/env python3
"""Packs an iPod's own INQUIRY answers into /.rockbox/usbident.dat
(firmware/export/usb_ident.h).

  pack.py DIR OUT    DIR holds inquiry.bin and page-XX.bin, as read by
                     ipod_id.c from the unit in Apple's disk mode
  pack.py --sample OUT   one of no unit, for the simulator's scripts

The answers hold the unit's serial numbers: keep the file on that unit,
and never commit or publish it.
"""
import glob
import os
import re
import sys


def pack(std, pages):
    out = bytearray(b"PBID\x01\0\0\0")
    for kind, page, d in [(0, 0, std)] + [(1, p, pages[p])
                                          for p in sorted(pages)]:
        out += bytes((kind, page)) + len(d).to_bytes(2, "little") + d
    return bytes(out + b"\xff\0\0\0")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1:]
    if src == "--sample":
        pages = {0xC0: b"\0\xc0\0\1\xc2", 0xC2: b"\0\xc2\0\4test"}
        with open(dst, "wb") as f:
            f.write(pack(bytes(36), pages))
        return
    with open(os.path.join(src, "inquiry.bin"), "rb") as f:
        std = f.read()
    pages = {}
    for p in glob.glob(os.path.join(src, "page-??.bin")):
        with open(p, "rb") as f:
            pages[int(re.search(r"page-(..)\.bin$", p)[1], 16)] = f.read()
    with open(dst, "wb") as f:
        f.write(pack(std, pages))


if __name__ == "__main__":
    main()
