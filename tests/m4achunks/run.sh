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

# libm4a's packed chunk table (long videos): every chunk's place and first
# sample, straight on and after a seek, against the plain list. The functions
# are cut out of the sources as they are and run on the host.
set -e
cd "$(dirname "$0")"
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
L=../../lib/rbcodec/codecs/libm4a
sed -n '/^#define M4A_MARK_CHUNKS/,/^} chunk_mark_t;/p' $L/m4a.h > "$O/mark.inc"
sed -n '/^bool m4a_next_chunk(/,/^}/p; /^static void find_chunk(/,/^}/p; /^int m4a_check_sample_offset(/,/^}/p' $L/m4a.c > "$O/chunk.inc"
sed -n '/^\/\* A table of big-endian/,/^static bool read_chunk_stts(/{/^static bool read_chunk_stts(/!p;}; /^static void read_sample_to_chunk(/,/^}/p; /^#define DECODER_KEEP/p; /^static bool read_packed_chunks(/,/^}/p' $L/demux.c > "$O/pack.inc"
${CC:-cc} -std=gnu99 -O1 -g -Wall -Wextra -Werror \
    -fsanitize=address,undefined -I"$O" test.c -o "$O/t"
"$O/t"
