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
/* Ratings both ways: a library and an iTunes of 300 songs, played through
 * syncs by a computer that reads the Play Counts file, or does not. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <utime.h>
#include "itdbname.h"
#define N 300
static int bad, checks, steps = -1, row, lib[N], itunes[N];
static bool absent[N], drop;
static unsigned char db[1 << 20];
static long len, off[N];
static time_t now;              /* the computer's clock */
static const char *dir, *dbf, *pcf;
static struct itdb_rate_ops o;
static void *mem;
#define T(c) do { checks++; if (!(c) && bad++ < 10) \
    printf("FAIL %d %s\n", __LINE__, #c); } while (0)
/* the maker's names: song i is tag 100 + i, its last two swapped */
static int tag(int i) { return i == 298 ? 399 : i == 299 ? 398 : 100 + i; }
static void name(int i, char *b)
{
    snprintf(b, 80, "/iPod_Control/Music/F%02d/S%03d.m4a", tag(i) % 50,
             tag(i));
}
static int place(const char *p)
{
    char b[80];
    for (int i = 0; i < N; i++)
        if (name(i, b), !strcmp(b, p))
            return i;
    return -1;
}
static void *get(size_t n) { return mem = malloc(n); }
static bool go(void) { return steps < 0 || steps-- > 0; }
static int next(struct itdb_rated *r)
{
    char b[80];
    for (; row < N; row++)
        if (lib[row] && !absent[row])
        {
            name(row, b);
            if (!itdb_rate_key(b, r))
                return -1;
            r->stars = lib[row++];
            return 1;
        }
    return 0;
}
static bool has(const char *p) { int i = place(p); return i >= 0 && !absent[i]; }
static bool set(const char *p, int s)
{
    int i = place(p);
    if (i < 0 || absent[i])
        return false;
    if (!drop)
        lib[i] = s;
    return true;
}
static void stamp(const char *p, time_t t)
{
    struct utimbuf u = { t, t };
    utime(p, &u);
}
static int run(bool alive)
{
    int rc;
    row = 0;
    o = (struct itdb_rate_ops){ .dir = dir, .lib = N, .alive = alive,
        .alloc = get, .go = go, .next = next, .has = has, .set = set };
    for (int i = 0; i < N; i++)
    {
        o.lib -= absent[i];
        o.rated += lib[i] && !absent[i];
        o.sum = o.sum * 31 + (absent[i] ? 0 : lib[i]);
    }
    rc = itdb_ratings(&o);
    free(mem);
    mem = NULL;
    return rc;
}
static unsigned rd(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
}
static unsigned char pc[65536];
static long counts(void)
{
    FILE *f = fopen(pcf, "rb");
    long n = f ? (long)fread(pc, 1, sizeof pc, f) : -1;
    if (f)
        fclose(f);
    return n;
}
static int given(int i) { return rd(pc + 96 + 28 * i + 12) / 20; }
static bool all_given(const int *want)
{
    if (counts() != 96 + 28 * N || rd(pc + 12) != N || rd(pc + 8) != 28)
        return false;
    for (int i = 0; i < N; i++)
        if (given(i) != want[i])
            return false;
    return true;
}
/* A sync: iTunes takes the file (or not), then writes its database */
static void sync_it(bool reads, bool removes)
{
    FILE *f;
    if (reads && counts() > 0)
        for (int i = 0; i < N; i++)
            if (given(i) != db[off[i] + 31] / 20)
                itunes[i] = given(i);
    if (removes)
        remove(pcf);
    for (int i = 0; i < N; i++)
        db[off[i] + 31] = itunes[i] * 20;
    f = fopen(dbf, "wb");
    fwrite(db, 1, len, f);
    fclose(f);
    stamp(dbf, now += 10);
}
static bool agree(void) { return !memcmp(lib, itunes, sizeof lib); }
static void settle(bool alive)
{
    for (int i = 0; i < 4 && run(alive) == 0; i++)
        ;
}
int main(int ac, char **av)
{
    char b[80];
    FILE *f;
    int n = 0, keep[N];

    if (ac < 6)
        return 2;
    now = time(NULL) + atoi(av[5]);     /* behind this one's, or ahead */
    dir = av[1], dbf = av[3], pcf = av[4];
    T(run(true) == ITDB_PL_SAME);
    f = fopen(av[2], "rb");
    len = fread(db, 1, sizeof db, f);
    fclose(f);
    for (long p = 0; p < len - 4 && n < N; p++)
        if (!memcmp(db + p, "mhit", 4))
        {
            off[n++] = p;
            db[p + 88] = n & 255, db[p + 89] = 1;       /* last played */
            db[p + 108] = n * 7 & 255;                  /* the bookmark */
        }
    T(n == N);

    /* iTunes' stars come, and the file has every song as it is */
    itunes[3] = 4, itunes[299] = 5;
    sync_it(true, true);
    T(run(true) == 0 && o.in == 2 && o.out == 0 && agree());
    T(all_given(itunes) && !memcmp(pc, "mhdp", 4) && rd(pc + 4) == 96);
    T(rd(pc + 96 + 28 * 9 + 4) == 266 && rd(pc + 96 + 28 * 9 + 8) == 70);
    settle(true);
    T(run(true) == ITDB_PL_SAME);

    /* ours go: one at a time into the file, then a sync */
    lib[7] = 2;
    name(7, b);
    T(itdb_rate_one(b, 2) && counts() > 0 && given(7) == 2);
    lib[299] = 0;                       /* taken away */
    name(299, b);
    T(itdb_rate_one(b, 0) && counts() > 0 && given(299) == 0);
    T(!itdb_rate_one("/iPod_Control/Music/F00/NONE.m4a", 3));
    T(!itdb_rate_one("/Music/x.mp3", 3));
    sync_it(true, true);
    T(!itunes[299] && itunes[7] == 2);
    settle(true);
    T(agree() && all_given(itunes));

    /* one missed by the file is found by the next pass */
    lib[20] = 5;
    T(run(true) == 0 && o.out == 1 && counts() > 0 && given(20) == 5);
    /* a computer that does not read the file: ours stay, still offered,
     * whether it removes the file or leaves an old one */
    for (int k = 0; k < 4; k++)
    {
        sync_it(false, k & 1);
        settle(true);
        T(lib[20] == 5 && !itunes[20] && counts() > 0 && given(20) == 5);
    }
    sync_it(true, true);
    settle(true);
    T(itunes[20] == 5 && agree());

    /* both changed: ours; iTunes alone, another and none: iTunes' */
    lib[3] = 1, itunes[3] = 2, itunes[7] = 3, itunes[20] = 0;
    sync_it(false, true);
    settle(true);
    T(lib[3] == 1 && lib[7] == 3 && lib[20] == 0);
    sync_it(true, true);
    settle(true);
    T(agree() && itunes[3] == 1);

    /* the library lost its statistics: not taken for "no stars" */
    memcpy(keep, lib, sizeof keep);
    memset(lib, 0, sizeof lib);
    settle(false);
    T(!memcmp(lib, keep, sizeof lib) && all_given(keep));
    /* a song not in the library, for a while */
    absent[3] = true, lib[3] = 0;
    settle(true);
    T(counts() > 0 && given(3) == 1);
    absent[3] = false;
    settle(true);
    T(lib[3] == 1 && agree());
    /* stars that never landed are not lost either */
    itunes[50] = 4, itunes[7] = 0, drop = true;
    sync_it(true, true);
    settle(true);
    T(!lib[50] && lib[7] == 3);
    sync_it(true, true);                /* a sync before they do */
    settle(true);
    drop = false;
    sync_it(true, true);
    settle(true);
    T(lib[50] == 4 && !lib[7] && agree());

    /* Apple's own firmware left plays in the file: they stay */
    T(counts() > 0);
    pc[96 + 28 * 11] = 9;
    f = fopen(pcf, "wb");
    fwrite(pc, 1, 96 + 28 * N, f);
    fclose(f);
    stamp(pcf, time(NULL) + 5000);
    lib[12] = 3;
    T(run(true) == 0 && counts() > 0 && pc[96 + 28 * 11] == 9 && given(12) == 3);
    /* a stop anywhere: nothing half done, nothing lost */
    lib[13] = 2;
    for (steps = 0; steps < 900; steps += 37)
    {
        int s = steps;
        run(true);
        T(counts() == 96 + 28 * N && lib[13] == 2 && lib[12] == 3);
        steps = s;
        if (s > N)
            break;
    }
    steps = -1;
    settle(true);
    sync_it(true, true);
    settle(true);
    T(agree() && itunes[13] == 2 && itunes[12] == 3);

    /* years of it, at random, with a computer that reads */
    srand(5);
    for (int k = 0; k < 400; k++)
    {
        int i = rand() % N, j = rand() % N;
        lib[i] = rand() % 6;
        name(i, b);
        if (rand() & 1)
            itdb_rate_one(b, lib[i]);
        settle(true);
        if (j != i)
            itunes[j] = rand() % 6;
        int want = j != i ? itunes[j] : -1, mine = lib[i];
        bool pend = lib[j] != db[off[j] + 31] / 20;
        sync_it(true, rand() & 1);
        settle(true);
        T(agree() && lib[i] == mine && (want < 0 || pend || lib[j] == want));
    }
    /* cut and damaged databases: no crash, our stars stay */
    for (int k = 0; k < 400; k++)
    {
        static unsigned char x[1 << 20];
        long l = k & 1 ? len : rand() % len;
        memcpy(x, db, l);
        for (int m = 0; m < 12; m++)
        {
            long p = rand() % len;
            if (p < l)
                x[p] = rand();
        }
        f = fopen(dbf, "wb");
        fwrite(x, 1, l, f);
        fclose(f);
        stamp(dbf, now += 10);
        run(true);
        name(rand() % N, b);
        itdb_rate_one(b, 3);
    }
    printf("itdbrate: %d checks, %d failures\n", checks, bad);
    return bad != 0;
}
