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

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mark.inc"
typedef struct { uint32_t sample, offset; } sample_offset_t;
typedef struct { uint32_t n, d; } time_to_sample_t;
typedef struct {
    sample_offset_t *lookup_table;
    uint32_t num_lookup_table;
    uint8_t *packed;
    uint32_t packed_len;
    big_chunk_t *big_chunks;
    uint32_t num_big_chunks;
    chunk_mark_t *marks;
    uint32_t num_marks;
    chunk_mark_t chunk;
    time_to_sample_t *time_to_sample;
    void *sample_byte_sizes;
    uint32_t sample_to_chunk_offset, num_sample_to_chunks;
} demux_res_t;
typedef struct { const uint8_t *d; int32_t pos; } stream_t;
typedef struct { stream_t *stream; demux_res_t *res; } qtmovie_t;
#define DEBUGF(...) ((void)0)

/* the codec's memory: one pool that grows and shrinks at its end */
static uint8_t *pool;
static size_t pool_size, pool_at;
static void *codec_malloc(size_t n)
{
    void *p = pool + pool_at;

    n = (n + 3) & ~(size_t)3;
    if (n > pool_size - pool_at)
        return NULL;
    pool_at += n;
    return p;
}
static size_t codec_malloc_left(void) { return pool_size - pool_at; }
static void codec_malloc_trim(void *p, size_t n)
{
    pool_at = (((uint8_t *)p - pool) + n + 3) & ~(size_t)3;
}
static int32_t stream_tell(stream_t *s) { return s->pos; }
static void stream_seek(stream_t *s, int32_t p) { s->pos = p; }
static long reads;
static void stream_read(stream_t *s, size_t n, void *buf)
{
    memcpy(buf, s->d + s->pos, n);
    s->pos += n;
    reads++;
}
#include "chunk.inc"
#include "pack.inc"

static int bad;
#define T(c) do { if (!(c)) { bad++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static uint8_t *file, *wr;
static uint32_t *place, *first;
static void be(uint32_t v)
{
    *wr++ = v >> 24; *wr++ = v >> 16; *wr++ = v >> 8; *wr++ = v;
}

/* n chunks of 1-3 samples in runs; 'odd': 1 a run of 97 chunks of 4 samples
 * (too many), 2 chunks that go back in the file, 3 a few chunks of 4 and
 * 111 samples, the first and the last too, 4 chunks
 * of none */
static bool run(uint32_t n, bool wide, size_t memory, int odd)
{
    demux_res_t res;
    stream_t s;
    qtmovie_t q = { &s, &res };
    uint32_t k, runs = 0, count = 0, sample = 0, at = 4096, start, i;
    size_t used;
    bool ok;

    srand(n);
    memset(&res, 0, sizeof(res));
    wr = file;
    for (k = 0; k < n; k++)
    {
        if (odd == 3 && (k == 0 || k == 1 || k == 5000 || k == 5001
                         || k == n - 1))
        {
            count = k == 1 || k == 5001 ? 4 : 111;
            be(k + 1); be(count); be(1);
            runs++;
        }
        else if (k % 97 == 0 || (odd == 3 && (k == 2 || k == 5002)))
        {
            count = 1 + (k / 97) % 3;
            if (odd == 1 && k / 97 == 2)
                count = 4;
            if (odd == 4 && k / 97 == 2)
                count = 0;
            be(k + 1); be(count); be(1);
            runs++;
        }
        first[k] = sample;
        sample += count;
        place[k] = at;
        at += 300 + rand() % (k % 50 ? 9000 : 200000);  /* a picture */
    }
    if (odd == 2)
        place[n / 2] = 100;
    start = wr - file;
    for (k = 0; k < n; k++)
    {
        if (wide)
            be(0);
        be(place[k]);
    }
    s.d = file;
    s.pos = start;
    res.num_sample_to_chunks = runs;
    pool_size = memory;
    pool_at = 0;
    res.time_to_sample = codec_malloc(64);
    used = pool_at;
    ok = read_packed_chunks(&q, n, wide);
    if (!ok)
    {
        /* as it was: the thinned table is read instead */
        T(!res.packed && s.pos == (int32_t)start && pool_at == used);
        return false;
    }
    T(s.pos == (int32_t)(start + n * (wide ? 8 : 4)));
    T(res.packed_len <= n * 4 && codec_malloc_left() >= DECODER_KEEP);
    T(res.num_marks == (n + M4A_MARK_CHUNKS - 1) / M4A_MARK_CHUNKS);
    for (k = 0, i = 0; k < sample; k++)     /* played straight on */
    {
        int o = m4a_check_sample_offset(&res, k, &start);

        if (i < n && first[i] == k)
            T(o == (int)place[i++]);
        else
            T(o == -1);
    }
    T(i == n);
    for (k = 0; k < 2000; k++)              /* seeks, by sample and place */
    {
        i = k < 4 ? (k & 1 ? n - 1 : 0) : (uint32_t)rand() % n;
        find_chunk(&res, first[i], false);
        T(res.chunk.sample == first[i] && res.chunk.offset == place[i]);
        find_chunk(&res, place[i] + 299, true);
        T(res.chunk.sample == first[i] && res.chunk.offset == place[i]);
    }
    return true;
}

int main(void)
{
    const uint32_t big = 275000;            /* a three-hour film */

    file = malloc(big * 8 + big / 97 * 12 + 12);
    place = malloc(big * 4);
    first = malloc(big * 4);
    pool = malloc(1 << 20);
    T(run(257, false, 1 << 20, 0));
    T(run(256, true, 1 << 20, 0));
    T(run(20000, true, 1 << 20, 0));
    T(run(big, false, 1 << 20, 0));
    T(!run(big, false, 300 << 10, 0));      /* doesn't fit */
    T(!run(5000, false, 1 << 20, 1));
    T(!run(5000, false, 1 << 20, 2));
    T(!run(5000, false, 1 << 20, 4));
    T(run(20000, false, 1 << 20, 3));
    T(run(big, false, 1 << 20, 3));
    printf("m4achunks: %d failures\n", bad);
    free(file); free(place); free(first); free(pool);
    return bad != 0;
}
