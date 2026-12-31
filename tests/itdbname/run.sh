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

# apps/ipodui/itdbname.c on the host: every song of an iTunesDB is found by
# its path and gets its title; damaged files never read out of bounds.
#   tests/itdbname/run.sh [iTunesDB]
set -e
cd "$(dirname "$0")"
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
python3 -I mkdb.py "$O"
db=${1:-$O/db}; list=$O/list
[ -z "$1" ] || python3 -I mkdb.py --list "$1" > "$list"
cp "$db" "$O/t.db"
${CC:-cc} -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DITDBNAME_HOST \
    -DITDBNAME_DB="\"$O/t.db\"" -I../../apps/ipodui test.c ../../apps/ipodui/itdbname.c -o "$O/t"
${CC:-cc} -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DITDBNAME_HOST \
    -DITDBNAME_SONGS=100 -DITDBNAME_DB="\"$O/t.db\"" -I../../apps/ipodui test.c \
    ../../apps/ipodui/itdbname.c -o "$O/t100"
[ $# -gt 0 ] && shift
"$O/t" "$O/t.db" "$list" "$@"
cp "$db" "$O/t.db"
"$O/t100" "$O/t.db" "$list" "$@"
