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

# Host test of apps/ipodui/rowart.c over stubs; see test_rowart.c.
set -eu
cd "$(dirname "$0")/../.."
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT; mkdir -p "$TMP/ipodui"
for h in config system lcd core_alloc logf tagcache ipodui/theme ipodui/paint ipodui/artcache ipodui/anim ipodui/ptrace; do echo '#include "rowart_host.h"' > "$TMP/$h.h"; done
cp apps/ipodui/rowart.h apps/ipodui/rowglyphs.h "$TMP/ipodui/"; cp apps/ipodui/rowart.c "$TMP/"
${HOSTCC:-cc} -std=gnu99 -g -O1 -w -DHAVE_BCMFW_VIDEO -fsanitize=address,undefined -I"$TMP" -Itests/rowart/stub -o "$TMP/t" tests/rowart/test_rowart.c "$TMP/rowart.c"
"$TMP/t"; "$TMP/t" small; "$TMP/t" tight
