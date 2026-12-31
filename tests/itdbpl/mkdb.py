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

"""An iTunesDB with playlists: mkdb.py OUT, or mkdb.py --disk SIMDISK with
the songs of the test library (scripts/shots.sh, "# needs: itunes")."""
import os
import shutil
import struct
import sys


def mhod(ty, s):
    b = s.encode("utf-16le")
    return (struct.pack("<4sIIIII", b"mhod", 24, 40 + len(b), ty, 0, 0)
            + struct.pack("<IIII", 1, len(b), 1, 0) + b)


def mhod_pos(n):                        # an item's place: no text in it
    return struct.pack("<4sIIIIII", b"mhod", 24, 44, 100, 0, 0, n).ljust(44, b"\0")


def song(tid, path, title, media=1):
    b = mhod(1, title) + mhod(2, path.replace("/", ":"))
    h = bytearray(struct.pack("<4sIIII", b"mhit", 0x184, 0x184 + len(b), 2, tid).ljust(0x184, b"\0"))
    struct.pack_into("<I", h, 0xd0, media)
    return bytes(h) + b


def plist(name, ids, master=0, podcast=0, smart=False):
    ods = [mhod(1, name)] + ([mhod_pos(0)] * 2 if smart else [])
    its = b""
    for n, i in enumerate(ids):
        its += struct.pack("<4sIIIIII", b"mhip", 76, 76 + 44, 1, 0, 0, i).ljust(76, b"\0") + mhod_pos(n)
    b = b"".join(ods) + its
    h = bytearray(struct.pack("<4sIIIII", b"mhyp", 108, 108 + len(b), len(ods), len(ids), master).ljust(108, b"\0"))
    struct.pack_into("<H", h, 42, podcast)
    return bytes(h) + b


def sd(t, tag, items):
    b = struct.pack("<4sII", tag, 92, len(items)).ljust(92, b"\0") + b"".join(items)
    return struct.pack("<4sIII", b"mhsd", 96, 96 + len(b), t).ljust(96, b"\0") + b


def build(songs, lists):
    # iTunes' order: songs, the lists with podcasts grouped, the lists
    b = sd(1, b"mhlt", songs) + sd(3, b"mhlp", lists[:1]) + sd(2, b"mhlp", lists)
    return struct.pack("<4sIIII", b"mhbd", 244, 244 + len(b), 1, 0x75).ljust(244, b"\0") + b


def path(i):
    return "/iPod_Control/Music/F%02d/S%03d.m4a" % (i % 50, i)


def disk(root, rated=False):
    with open(os.path.join(root, "Playlists", "Road Trip.m3u"), encoding="utf-8") as f:
        p = [x.strip() for x in f if x.strip() and x[0] != "#"]
    S = [song(200 + i, x, "x") for i, x in enumerate(p)]
    L = [plist("iPod", [200 + i for i in range(len(p))], master=1),
         plist("Band: Deep Cuts", [205, 201, 203]), plist("Дощ", [202, 204])]
    if rated:                           # two songs of its own, one with stars
        S = []
        for i, name in enumerate(("RATA", "RATB")):
            q = "/iPod_Control/Music/F00/%s.mp3" % name
            os.makedirs(root + os.path.dirname(q), exist_ok=True)
            shutil.copyfile(root + p[i], root + q)
            S.append(bytearray(song(200 + i, q, "x")))
        S[1][31] = 80
        L = [plist("iPod", [200, 201], master=1), plist("!Rated", [200, 201])]
    d = os.path.join(root, "iPod_Control", "iTunes")
    os.makedirs(d, exist_ok=True)
    open(os.path.join(d, "iTunesDB"), "wb").write(build(S, L))


if __name__ == "__main__" and sys.argv[1] in ("--disk", "--rated"):
    disk(sys.argv[2], sys.argv[1] == "--rated")
elif __name__ == "__main__":
    # ids 100.. out of order at the end; every tenth is a music video
    ids = list(range(100, 398)) + [399, 398]
    S = [song(t, path(t), "Song %d" % t, 0x20 if t % 10 == 0 else 1) for t in ids]
    L = [plist("iPod", ids, master=1), plist("Podcasts", [101], podcast=1),
         plist("Band: Deep Cuts", [203, 101, 399, 110, 101, 398, 999]),
         plist("Дощ / 100% ?", [102], smart=True), plist("Same", [103]), plist("Same", [104, 105]),
         plist("Only films", [110, 120]), plist("Empty", []), plist(".hidden", [106]),
         plist("Ї" * 150, [107]), plist("Long", [i for i in ids if i % 10] * 3)]
    open(sys.argv[1], "wb").write(build(S, L))
