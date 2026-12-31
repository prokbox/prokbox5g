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
#include <dirent.h>
#include <time.h>
#include <utime.h>
#include "itdbname.h"
static int bad, checks, steps = -1;
static void *mem;
static bool no_mem;
#define T(c) do { checks++; if (!(c) && bad++ < 10) \
    printf("FAIL %d %s\n", __LINE__, #c); } while (0)
static void *get(size_t n) { return no_mem ? NULL : (mem = malloc(n)); }
static bool go(void) { return steps < 0 || steps-- > 0; }
static int run(const char *dir)
{
    int rc = itdb_playlists(dir, get, go);
    free(mem);
    mem = NULL;
    return rc;
}
static int files(const char *dir, bool show)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char b[300];
    int n = 0;
    while (d && (e = readdir(d)))
        if (itdb_pl_label(e->d_name, b, sizeof b))
        {
            n++;
            if (show)
                printf("  %s  [%s]\n", b, e->d_name);
        }
    if (d)
        closedir(d);
    return n;
}
static const char *text(const char *dir, const char *name)
{
    static char b[65536];
    char p[600];
    FILE *f;
    size_t n;
    snprintf(p, sizeof p, "%s/%s" ITDB_PL_EXT, dir, name);
    f = fopen(p, "rb");
    n = f ? fread(b, 1, sizeof b - 1, f) : 0;
    if (f)
        fclose(f);
    b[n] = 0;
    return f ? b : "(none)";
}
static void put(const char *p, const void *b, size_t n, time_t t)
{
    struct utimbuf u = { t, t };
    FILE *f = fopen(p, "wb");
    fwrite(b, 1, n, f);
    fclose(f);
    utime(p, &u);
}
#define M "/iPod_Control/Music/"
int main(int ac, char **av)
{
    static unsigned char db[1 << 20], x[1 << 20];
    const char *dir = av[1], *t = ac > 3 ? av[3] : NULL;
    char b[300], cut[8];
    size_t len, lines = 0;
    FILE *f;

    if (ac < 4)                         /* a real one */
    {
        clock_t c = clock();
        int n = run(dir);
        printf("%d playlists, %ld ms\n", n, (long)((clock() - c) * 1000 / CLOCKS_PER_SEC));
        files(dir, true);
        return n < 0;
    }
    T(run(dir) == ITDB_PL_SAME);        /* no database: not synced */
    f = fopen(av[2], "rb");
    len = fread(db, 1, sizeof db, f);
    fclose(f);
    put(t, db, len, 1000000);
    T(run(dir) == 7);
    T(files(dir, false) == 7);
    T(!strcmp(text(dir, "Band%3A Deep Cuts"), M "F03/S203.m4a\n" M "F01/S101.m4a\n"
              M "F49/S399.m4a\n" M "F01/S101.m4a\n" M "F48/S398.m4a\n"));
    T(!strcmp(text(dir, "Дощ %2F 100%25 %3F"), M "F02/S102.m4a\n"));
    T(!strcmp(text(dir, "Same"), M "F03/S103.m4a\n"));
    T(!strcmp(text(dir, "Same (2)"), M "F04/S104.m4a\n" M "F05/S105.m4a\n"));
    T(!strcmp(text(dir, "%2Ehidden"), M "F06/S106.m4a\n"));
    for (const char *p = text(dir, "Long"); *p; p++)
        lines += *p == '\n';
    T(lines == 270 * 3);                /* across the write buffer */
    T(itdb_pl_label("Band%3A Deep Cuts" ITDB_PL_EXT, b, sizeof b) && !strcmp(b, "Band: Deep Cuts"));
    T(itdb_pl_label("100%25" ITDB_PL_EXT, b, sizeof b) && !strcmp(b, "100%"));
    T(itdb_pl_label("5%" ITDB_PL_EXT, b, sizeof b) && !strcmp(b, "5%"));
    T(itdb_pl_label("Band%3A Deep Cuts" ITDB_PL_EXT, cut, sizeof cut) && !strcmp(cut, "Band: D"));
    T(!itdb_pl_label("Focus.m3u8", b, sizeof b) && !itdb_pl_label(ITDB_PL_EXT, b, sizeof b));
    /* the same database: nothing is read or written */
    no_mem = true;
    T(run(dir) == ITDB_PL_SAME);
    /* another time: again; no memory, then a stop: owed, not half done */
    put(t, db, len, 1000002);
    T(run(dir) == ITDB_PL_FAILED);
    no_mem = false;
    for (int s = 0; s < 1500; s += 37)
    {
        steps = s;
        int rc = run(dir);
        T(rc == ITDB_PL_FAILED || rc == 7);
        put(t, db, len, 1000004 + 2 * s);
    }
    steps = -1;
    T(run(dir) == 7 && files(dir, false) == 7);
    srand(1);
    for (int i = 0; i < 600; i++)       /* cut and damaged: no crash */
    {
        size_t l = i & 1 ? len : (size_t)rand() % len;
        size_t from = i & 2 ? len * 3 / 4 : 0;
        memcpy(x, db, l);
        for (int k = 0; k < 12; k++)
        {
            size_t o = from + (size_t)rand() % (len - from);
            if (o < l)
                x[o] = rand();
        }
        put(t, x, l, 2000000 + 2 * i);
        run(dir);
    }
    put(t, db, len, 3000000);
    T(run(dir) == 7 && files(dir, false) == 7);
    printf("itdbpl: %d checks, %d failures\n", checks, bad);
    return bad != 0;
}
