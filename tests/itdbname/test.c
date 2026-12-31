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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "itdbname.h"
#include "recpath.h"
static int bad, n;
#define T(c, w) do { if (!(c)) { if (bad++ < 10) printf("FAIL %d %s\n", __LINE__, w); } } while (0)
int main(int ac, char **av)
{
    char line[4096], vol[600], b[240];
    FILE *f = fopen(av[2], "r"), *d;
    static unsigned char db[8 << 20], x[8 << 20];
    size_t len; int i;
    while (fgets(line, sizeof line, f))
    {
        char *t = strchr(line, '\t');
        *t++ = 0; t[strcspn(t, "\n")] = 0;
        snprintf(vol, sizeof vol, "/<HDD0>%s", line);
        bool ok = itdb_song_title(n & 1 ? vol : line, b, sizeof b);
        T(ok == (*t != 0), line);
        T(!strncmp(b, t, strlen(b)) && (strlen(t) >= 236 || !strcmp(b, t)), line);
        n++;
    }
    fclose(f);
    T(!itdb_song_title("/iPod_Control/Music/F99/ZZZZ.m4a", b, sizeof b), "absent");
    if (ac > 3)
    {
        T(itdb_song_text(av[3], ITDB_ARTIST, b, sizeof b) && !strcmp(b, av[4]), b);
        T(itdb_song_text(av[3], ITDB_ALBUM, b, sizeof b) && !strcmp(b, av[5]), b);
    }
    T(!itdb_song_title("/Music/AAAA.m4a", b, sizeof b), "not synced");
    T(itdb_name_is_file("/<HDD0>/iPod_Control/Music/F34/HDKF.m4v", "HDKF"), "name");
    T(!itdb_name_is_file("/iPod_Control/Music/F34/HDKF.m4v", "Song"), "title");
    T(!itdb_name_is_file("/Music/HDKF.m4v", "HDKF"), "own file");
    T(rec_path_in("/<HDD0>/Recordings/R_LINE_1.wav", "/Recordings"), "rec");
    T(rec_path_in("/recordings/a/b.wav", "/Recordings"), "rec, any case");
    T(rec_path_in("/<HDD0>/Recordings", "/Recordings"), "rec, the folder");
    T(!rec_path_in("/<HDD0>/Recordings of 1999/a.mp3", "/Recordings"), "album");
    T(!rec_path_in("/<HDD0>/Music/Recordings/a.mp3", "/Recordings"), "inside");
    d = fopen(av[1], "rb"); len = fread(db, 1, sizeof db, d); fclose(d);
    srand(1);
    for (i = 0; i < 400; i++)           /* cut and damaged: no crash */
    {
        size_t l = i & 1 ? len : (size_t)rand() % len;
        memcpy(x, db, l);
        for (int k = 0; k < 8 && l; k++) x[(size_t)rand() % (l < 9000 ? l : 9000)] = rand();
        d = fopen(av[1], "wb"); fwrite(x, 1, l, d); fclose(d);
        itdb_song_title("/iPod_Control/Music/F05/FAAA.m4a", b, sizeof b);
        itdb_song_title("/iPod_Control/Music/F99/ZZZZ.m4a", b, sizeof b);
    }
    printf("itdbname: %d songs, %d failures\n", n, bad);
    return bad != 0;
}
