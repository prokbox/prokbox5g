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

# Now Playing's cover copies (artcache.c, npc_*): the functions are cut out
# of the source as they are and run on the host.
set -e
cd "$(dirname "$0")"
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
S=../../apps/ipodui/artcache.c
sed -n '/^#define NPC_SLOTS/,/^static void npf_post(void)$/p' $S | sed '$d' > "$O/npc.inc"
sed -n '/^static artcache_key_t np_ahead(void)/,/^}/p' $S > "$O/ahead.inc"
sed -n '/^int artcache_np_take(/,/^}/p' $S > "$O/take.inc"
${CC:-cc} -g -Wall -Wextra -fsanitize=address,undefined -I"$O" test.c -o "$O/t"
"$O/t"
