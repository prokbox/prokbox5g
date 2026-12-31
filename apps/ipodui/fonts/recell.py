#!/usr/bin/env python3
#***************************************************************************
#               __________                   __    __________
#    Open       \______   \_______    ____  |  | __\______   \  ____  ___  ___
#    Source      |     ___/\_  __ \  /  _ \ |  |/ / |    |  _/ /  _ \ \  \/  /
#    Player      |    |     |  | \/ (  <_> )|    <  |    |   \(  <_> ) >    <
#    Firmware    |____|     |__|     \____/ |__|_ \ |______  / \____/ /__/\_ \
#                                                \/        \/               \/
#
# Custom firmware for the iPod Video, 5th generation (5G and 5.5G).
# Not affiliated with or endorsed by Apple Inc.
#
# Copyright (C) 2026 prokopto-dev
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
# KIND, either express or implied.
#
#***************************************************************************

"""Move an uncompressed .fnt's glyphs into a cell of another height and
ascent, so a font of another face keeps the rows, headers and ShellCJK
companions of the one it replaces.  Equal glyphs are stored once.  Fails if
ink would be cut or the file could not be kept whole in RAM.

  recell.py in.fnt out.fnt <height> <ascent>
"""
import struct
import sys


MAX_FONT_SIZE = 60000   # firmware/font.c: a larger file is not whole in RAM


def main():
    src, dst, height, ascent = (sys.argv[1], sys.argv[2], int(sys.argv[3]),
                                int(sys.argv[4]))
    data = open(src, 'rb').read()
    _, h, asc, depth = struct.unpack_from('<4H', data, 4)
    first, default, size, nbits, noff, nwid = struct.unpack_from(
        '<6I', data, 12)
    if depth != 1 or not noff or not nwid:
        sys.exit('recell: not a 4-bit font with offsets and widths')
    wide = nbits >= 0xFFDB
    pos = 36 + nbits
    pos = (pos + 3) & ~3 if wide else (pos + 1) & ~1
    offs = struct.unpack_from('<%d%s' % (noff, 'I' if wide else 'H'), data, pos)
    wids = data[pos + noff * (4 if wide else 2):][:nwid]

    seen, cells, new, bits = {}, {}, [], bytearray()
    for off, w in zip(offs, wids):
        if (off, w) not in seen:
            px = [(data[36 + off + i // 2] >> 4 * (i & 1)) & 15
                  for i in range(w * h)]
            rows = {y - asc: px[y * w:y * w + w] for y in range(h)}
            blank = [15] * w
            lost = [r for r in rows
                    if not -ascent <= r < height - ascent
                    and any(v < 15 for v in rows[r])]
            if lost:
                sys.exit('recell: ink cut: glyph width %d rows %s'
                         % (w, lost))
            out = [v for y in range(height)
                   for v in rows.get(y - ascent, blank)]
            out += [15] * (len(out) & 1)
            cell = bytes(a | b << 4 for a, b in zip(out[::2], out[1::2]))
            if (w, cell) not in cells:      # A, Alpha and Cyrillic A: once
                cells[w, cell] = len(bits)
                bits += cell
            seen[off, w] = cells[w, cell]
        new.append(seen[off, w])

    wide = len(bits) >= 0xFFDB
    body = bytes(bits)
    body += b'\0' * (-(36 + len(body)) % (4 if wide else 2))
    body += struct.pack('<%d%s' % (noff, 'I' if wide else 'H'), *new)
    head = data[:4] + struct.pack('<4H6I', max(wids), height, ascent, depth,
                                  first, default, size, len(bits), noff, nwid)
    if len(head + body + wids) > MAX_FONT_SIZE:
        sys.exit('recell: %s: %d bytes, over MAX_FONT_SIZE'
                 % (dst, len(head + body + wids)))
    open(dst, 'wb').write(head + body + wids)


if __name__ == '__main__':
    main()
