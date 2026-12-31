#!/bin/sh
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

# The shell's text fonts from Source Sans 3 (SIL OFL 1.1) instead of TeX Gyre
# Heros: humanist letters, as the 5th generation's own menus have, with
# Cyrillic from the same face.  Same names and cells as gen.sh's, so either
# set can be installed.  Usage: gen-source.sh <source dir> <outdir>
#   <source dir>: SourceSans3-{Semibold,Regular}.otf
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
SRC=${1:?usage: $0 <source dir> <outdir>}
OUT=${2:?usage: $0 <source dir> <outdir>}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
cc -std=c99 -O2 -w "$ROOT/apps/ipodui/fonts/convttf-shell.c" -o "$TMP/conv" \
   -lm $(pkg-config --cflags --libs freetype2)
unset CONVTTF_FB
export CONVTTF_CP1252=1 CONVTTF_LSB=clip CONVTTF_GAP=soft CONVTTF_ALT=g
mkdir -p "$OUT"

# name face px dpi weight track hint height ascent
one()
{
    CONVTTF_CYR="$SRC/$2" CONVTTF_HDPI=$4 \
    CONVTTF_VDPI=$4 CONVTTF_WEIGHT=$5 CONVTTF_TRACK=$6 CONVTTF_HINT=$7 \
    "$TMP/conv" -A -X 72 -s 32 -l 1169 -p "$3" -o "$TMP/f" "$SRC/$2" >/dev/null
    python3 -I "$ROOT/apps/ipodui/fonts/recell.py" "$TMP/f" "$OUT/$1" "$8" "$9"
}
one 15-ShellSans-Bold.fnt SourceSans3-Semibold.otf \
    18 70 0.45 0.1 none 23 18
one 12-ShellSans-Bold.fnt SourceSans3-Semibold.otf \
    14 70 0.3 0.2 normal 18 14
one 12-ShellSans.fnt SourceSans3-Regular.otf \
    14 70 0.1 0 normal 18 14
ls -l "$OUT"/1*.fnt
