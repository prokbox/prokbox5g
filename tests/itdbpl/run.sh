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

# apps/ipodui/itdbname.c itdb_playlists() on the host: the synced playlists
# become files, songs in order, no videos; damaged databases are survived.
#   tests/itdbpl/run.sh [iTunesDB]     prints what a real database gives
set -e
cd "$(dirname "$0")"
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
python3 -I mkdb.py "$O/db"
${CC:-cc} -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DITDBNAME_HOST \
    -DITDBNAME_DB="\"$O/iTunesDB\"" -DITDBNAME_DIR="\"$O\"" -I../../apps/ipodui test.c \
    ../../apps/ipodui/itdbname.c -o "$O/t"
if [ -n "$1" ]; then cp "$1" "$O/iTunesDB"; exec "$O/t" "$O/pl"; fi
"$O/t" "$O/pl" "$O/db" "$O/iTunesDB"
# the ratings, both ways
mkdir "$O/it" "$O/rate"
${CC:-cc} -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DITDBNAME_HOST \
    -DITDBNAME_DB="\"$O/it/iTunesDB\"" -DITDBNAME_DIR="\"$O/it\"" \
    ${RATE_SONGS:+-DITDBNAME_SONGS=$RATE_SONGS} -I../../apps/ipodui rate.c \
    ../../apps/ipodui/itdbname.c -o "$O/r"
for skew in -1000000 1000000; do
    rm -rf "$O/it" "$O/rate"; mkdir "$O/it" "$O/rate"
    "$O/r" "$O/rate" "$O/db" "$O/it/iTunesDB" "$O/it/Play Counts" $skew
done
