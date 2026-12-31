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

# Host test of the Movies / Music Videos split (library.c, HAVE_BCMFW_VIDEO).
set -eu
cd "$(dirname "$0")/../.."
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT; mkdir "$TMP/db"
if ! ${HOSTCC:-cc} -std=gnu99 -O1 -g -w -DHAVE_BCMFW_VIDEO ${EXTRA_CFLAGS:-} -Itests/mvideo/stub -Itests/otg/stub -Itests/search/stub \
 -Itests/ipodui/libstub -Itests/ipodui -DARTFMT_HOST -DLIB_P11_HOST -DSAFEFILE_HOST -DOTG_PL_DIR='"pl"' \
 -Iapps -Iapps/ipodui -o "$TMP/t" tests/mvideo/test_mvideo.c tests/ipodui/fake_tagcache.c \
 apps/ipodui/otg.c apps/ipodui/library.c apps/ipodui/sortkey.c apps/ipodui/artkey.c apps/ipodui/artfmt.c \
 apps/ipodui/search_core.c apps/ipodui/safefile.c 2>"$TMP/log"; then grep -E 'error|"_' "$TMP/log" | head -20; exit 1; fi
cd "$TMP" && ./t db
