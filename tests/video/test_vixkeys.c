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

/* The sample index's key table (vix.h, vpcore.c read_key_table()): a start
   with it, without it (an older index), with a cut or wrong one, and after
   vix_add_keys(), always gives the same keys; with it few bytes are read. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "video/vix.h"
#include "video/vix_file.h"
#include "video/vpcore.h"

static int bad;
#define T(c) do { if (!(c)) { bad++; printf("FAIL %d: %s\n", __LINE__, #c); } \
    } while (0)
static FILE *film;
static uint8_t *ix;
static long ix_len, ix_cap, got;
static struct vpc core;
static uint8_t mem[VPC_MEM_SIZE + 8], scratch[8192];

static long film_at(void *ctx, uint64_t off, void *buf, unsigned long n)
{
    (void)ctx;
    fseeko(film, (off_t)off, SEEK_SET);
    return (long)fread(buf, 1, n, film);
}
static long src_read(void *ctx, uint64_t off, void *buf, uint32_t n)
{
    return film_at(ctx, off, buf, n);
}
static long ix_read(void *ctx, uint64_t off, void *buf, uint32_t n)
{
    (void)ctx;
    if (off > (uint64_t)ix_len)
        return 0;
    if (n > ix_len - off)
        n = ix_len - off;
    memcpy(buf, ix + off, n);
    got += n;
    return n;
}
static int ix_put(void *ctx, const void *buf, unsigned long n)
{
    (void)ctx;
    if (ix_len + (long)n > ix_cap)
        ix = realloc(ix, ix_cap = 2 * (ix_len + n));
    memcpy(ix + ix_len, buf, n);
    ix_len += n;
    return 0;
}
static const struct vpc_source source = {
    .read = src_read, .index_read = ix_read,
};
static const struct vpc_backend none;

/* the keys of the index as it is now; *table: they came from its table */
static struct vp_key *load(long *n, bool *table)
{
    struct vp_key *k;

    got = 0;
    *n = vpc_init(&core, &source, &none, mem, sizeof(mem));
    if (*n <= 0)
        return NULL;
    k = calloc(*n, sizeof(*k));
    T(vpc_keys(&core, k, (uint32_t)*n) == 0);
    *table = core.key_table;
    return k;
}

int main(int argc, char **argv)
{
    struct mp4_io io = { .read_at = film_at };
    struct mp4_movie m;
    struct vp_key *ref, *k;
    long n, nref, with, records;
    bool table;
    uint8_t *whole;
    char tmp[] = "/tmp/vixkeysXXXXXX";
    int fd, i;

    if (argc < 2 || !(film = fopen(argv[1], "rb")))
        return 2;
    fseeko(film, 0, SEEK_END);
    io.size = ftello(film);
    T(mp4_open(&m, &io) >= 0);
    T(vix_write(&m, scratch, sizeof(scratch), ix_put, NULL) == ix_len);
    records = VIX_HEADER_SIZE + (long)m.nsamples * VIX_RECORD_SIZE;
    with = ix_len;
    whole = malloc(with);
    memcpy(whole, ix, with);

    /* an older index: every record read */
    ix_len = records;
    ref = load(&nref, &table);
    T(ref && !table && nref > 1);
    T(with == records + VIX_KEYS_HEADER + nref * VIX_KEY_SIZE);
    T(got >= records);

    ix_len = with;
#define SAME() (k && n == nref && !memcmp(k, ref, n * sizeof(*k)))
    k = load(&n, &table);
    T(table && SAME() && got < records / 4);
    free(k);

    /* cut anywhere in the table: scanned */
    for (i = 1; i <= with - records; i += 5)
    {
        ix_len = with - i;
        k = load(&n, &table);
        T(!table && SAME());
        free(k);
    }
    ix_len = with;
    /* not a table, no keys, too many, out of order, past the end */
    for (i = 0; i < 5; i++)
    {
        uint8_t *p = ix + records;

        memcpy(ix, whole, with);
        if (i == 0) p[0] = 'k';
        if (i == 1) memset(p + 4, 0, 4);
        if (i == 2) memset(p + 4, 0xff, 4);
        if (i == 3) memcpy(p + 16, p + 8, 8);
        if (i == 4) memset(p + with - records - 8, 0xff, 4);
        k = load(&n, &table);
        T(!table && SAME());
        free(k);
    }

    /* the table added to an older index, over a cut one: the same file */
    fd = mkstemp(tmp);
    T(write(fd, whole, records + 13) == records + 13);
    close(fd);
    T(vix_add_keys(tmp, m.nsamples, ref, (uint32_t)nref) == 0);
    fd = open(tmp, O_RDONLY);
    T(read(fd, ix, with) == with && !memcmp(ix, whole, with));
    T(lseek(fd, 0, SEEK_END) == with);
    close(fd);
    remove(tmp);

    printf("vixkeys: %ld keys, %d failures\n", nref, bad);
    return bad != 0;
}
