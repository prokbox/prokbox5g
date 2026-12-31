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

# Every letter of the Latin, Russian, Ukrainian and Belarusian alphabets has
# ink of its own in the shell's text fonts (a missing one is drawn as the
# default character), and every character of the shipped languages is there.
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
FONTS = os.path.join(ROOT, "apps", "ipodui", "fonts")
sys.path.insert(0, FONTS)
import fntcheck                                             # noqa: E402

TEXT = ["15-ShellSans-Bold.fnt", "12-ShellSans-Bold.fnt", "12-ShellSans.fnt"]
CYR = "".join(map(chr, range(0x410, 0x450))) + "ЁёІіЇїЄєҐґЎў"
LAT = "".join(map(chr, list(range(0x41, 0x5B)) + list(range(0x61, 0x7B))))
# the same shape in both alphabets: not a glyph of its own
TWINS = set("АВЕКМНОРСТХІаеорсухі")

src = open(os.path.join(ROOT, "firmware", "include", "font_shell_map.h"),
           encoding="utf-8").read()


def table(name):
    body = src.split(name, 1)[1].split("};", 1)[0]
    body = re.sub(r"/\*.*?\*/", "", body.split("{", 1)[1])
    return [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", body)]


SLOT = table("font_shell_slot[32]")
al = table("font_shell_alias[][2]")
ALIAS = dict(zip(al[::2], al[1::2]))
bad = 0


def fail(msg):
    global bad
    bad += 1
    print("FAIL: " + msg)


def glyph(f, ch):
    """The glyph's own bytes, its advance; None: not in the font."""
    cp = ALIAS.get(ord(ch), ord(ch))
    if cp in SLOT:
        cp = 0x80 + SLOT.index(cp)
    i = cp - f["first"]
    if not 0 <= i < f["size"] or i + f["first"] == f["dflt"]:
        return None
    if f["offs"][i] == f["offs"][f["dflt"] - f["first"]]:
        return None
    ends = [o for o in f["offs"] if o > f["offs"][i]]
    return f["bits"][f["offs"][i]:min(ends, default=len(f["bits"]))], \
        f["wid"][i]


used = set()
langs = 0
for name in ("ukrainian", "deutsch", "nederlands"):
    path = os.path.join(ROOT, "apps", "lang", name + ".lang")
    if not os.path.exists(path):
        continue
    langs += 1
    for dest in re.findall(r"<dest>(.*?)</dest>",
                           open(path, encoding="utf-8").read(), re.S):
        used |= set("".join(re.findall(r':\s*"(.*)"', dest)))
if "ї" not in used:
    fail("no Ukrainian text read")

for name in TEXT:
    f = fntcheck.load(os.path.join(FONTS, name))
    seen = {}
    for ch in LAT + CYR:
        g = glyph(f, ch)
        if g is None or not g[1] or not any(g[0]):
            fail("%s: no %s (U+%04X)" % (name, ch, ord(ch)))
        elif ch in CYR and ch not in TWINS and g in seen:
            fail("%s: %s is drawn as %s" % (name, ch, seen[g]))
        else:
            seen.setdefault(g, ch)
    for ch in sorted(used - set(" ")):
        if ch >= " " and glyph(f, ch) is None:
            fail("%s: a language uses %r (U+%04X)" % (name, ch, ord(ch)))
print("shellfonts: %d letters, %d characters of %d languages, %d failures"
      % (len(LAT + CYR), len(used), langs, bad))
sys.exit(bad != 0)
