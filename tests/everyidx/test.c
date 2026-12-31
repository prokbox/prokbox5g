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

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *F_EVERYX;
enum { ARTREC_OK = 1, ARTREC_BAD = 3 };
#define ARTFMT_CRC_INIT 0xffffffffu
static uint32_t artfmt_crc(uint32_t c, const void *p, size_t n)
{
    const uint8_t *b = p;
    int k;

    for (; n; n--)
        for (c ^= *b++, k = 0; k < 8; k++)
            c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0);
    return c;
}
static uint32_t artfmt_crc_end(uint32_t c) { return ~c; }
static struct { int w, h; } panel = { 300, 300 };
#include "ent.inc"
#include "find.inc"

static int bad;
#define T(c) do { if (!(c)) { bad++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
#define N 100
static struct every_ent e[N];
static uint64_t buf[512 / 8];           /* 16 entries a read */

static void put(int n, size_t extra)
{
    int fd = open(F_EVERYX, O_CREAT | O_TRUNC | O_WRONLY, 0600);

    T(write(fd, e, n * sizeof(e[0]) + extra)
      == (ssize_t)(n * sizeof(e[0]) + extra));
    close(fd);
}

static int find(uint64_t key) { return every_find(key, buf, sizeof(buf)); }

int main(int argc, char **argv)
{
    int i;

    F_EVERYX = argc > 1 ? argv[1] : "panelall.idx";
    T(find(1) == -1);                   /* no file: none, not an error */
    for (i = 0; i < N; i++)
    {
        e[i].key = 1000 + i;
        e[i].state = ARTREC_OK;
        e[i].magic = every_magic();
        e[i].crc = every_crc(&e[i]);
    }
    put(N, 0);
    for (i = 0; i < N; i++)             /* over every read's edge */
        T(find(1000 + i) == i);
    T(find(999) == -1 && find(1000 + N) == -1);
    put(40, 7);                         /* a cut in the middle of a write */
    T(find(1039) == 39 && find(1040) == -1);
    e[20].mtime++;                      /* torn: the CRC is the old one */
    e[21].state = ARTREC_BAD;           /* undecodable: no picture there */
    e[21].crc = every_crc(&e[21]);
    e[22].magic ^= 1;                   /* another panel size */
    e[22].crc = every_crc(&e[22]);
    put(N, 0);
    T(find(1020) == -1 && find(1021) == -1 && find(1022) == -1);
    T(find(1019) == 19 && find(1023) == 23);
    printf("everyidx: %d failures\n", bad);
    return bad != 0;
}
