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

# panelall.pak's index (artcache.c, every_*): every album's 300 px cover is
# found by key, never by a torn, foreign or undecodable entry. The functions
# are cut out of the source as they are and run on the host.
set -e
cd "$(dirname "$0")"
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
S=../../apps/ipodui/artcache.c
sed -n '/^#define EVERY_MAGIC/,/^static int every_find(/p' $S | sed '$d' > "$O/ent.inc"
sed -n '/^static int every_find(/,/^}/p' $S > "$O/find.inc"
${CC:-cc} -std=gnu99 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -I"$O" -I../../apps test.c -o "$O/t"
"$O/t" "$O/panelall.idx"
