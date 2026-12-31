/***************************************************************************
 *              __________                   __    __________
 *   Open       \______   \_______    ____  |  | __\______   \  ____  ___  ___
 *   Source      |     ___/\_  __ \  /  _ \ |  |/ / |    |  _/ /  _ \ \  \/  /
 *   Player      |    |     |  | \/ (  <_> )|    <  |    |   \(  <_> ) >    <
 *   Firmware    |____|     |__|     \____/ |__|_ \ |______  / \____/ /__/\_ \
 *                                               \/        \/               \/
 *
 * Custom firmware for the iPod Video, 5th generation (5G and 5.5G).
 * Not affiliated with or endorsed by Apple Inc.
 *
 * Copyright (C) 2026 prokopto-dev
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/* Is a library path one of the recorder's own files?  They are in
 * REC_BASE_DIR (R_LINE_*.wav, R_FM_*.wav), and a line-in take is no song:
 * it has no tags and turned up in Shuffle Songs under its file name. The
 * folder stays in Files; a database.unignore in it brings its files back
 * into the library. No Rockbox headers here (tests/itdbname). */
#ifndef _IPODUI_RECPATH_H_
#define _IPODUI_RECPATH_H_

#include <stdbool.h>
#include <string.h>

/* path with its volume in front ("/<HDD0>/...") or without; dir as
 * "/Recordings"; the folder itself counts, a longer name does not */
static inline bool rec_path_in(const char *path, const char *dir)
{
    if (path[0] == '/' && path[1] == '<')
    {
        const char *p = strchr(path + 1, '/');

        if (!p)
            return false;
        path = p;
    }
    for (; *dir; path++, dir++)
    {
        /* FAT names have no case of their own; dir is ASCII letters */
        int c = *path >= 'A' && *path <= 'Z' ? *path + 32 : *path;
        int d = *dir >= 'A' && *dir <= 'Z' ? *dir + 32 : *dir;

        if (c != d)
            return false;
    }
    return !*path || *path == '/';
}

#endif /* _IPODUI_RECPATH_H_ */
