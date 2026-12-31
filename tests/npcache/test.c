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
#include <stdint.h>
typedef uint64_t artcache_key_t;
struct bitmap { int width, height, format; unsigned char *data; };
#define ARTCACHE_NP_ONE_READ (512 + 137 * 187 * 2)
#define ALIGN_UP(x, a) (((x) + (a) - 1) / (a) * (a))
#define FORMAT_NATIVE 1
#define UPDATE_TRACE(...) ((void)0)
#define KEYARG(k) (k)
enum { ARTCACHE_OK = 1, ARTCACHE_NOART = 0, ARTCACHE_ERR = -1,
       ARTCACHE_NP_NOTYET = -2 };
enum { NPF_EMPTY = 0, NPF_BUSY, NPF_READY };
static char *npf_buf, *block;
static int npf_state, npf_res, npf_seq, npf_usb, npf_w, npf_h, commit_seq,
           panel_seq;
static artcache_key_t npf_key;
static size_t npf_off;
static long npf_keep;
static void *core_get_data(int h) { (void)h; return block; }
#include "npc.inc"
#include "take.inc"
/* the queue behind the playing song: [0] is the next one */
struct mp3entry { artcache_key_t key; };
static artcache_key_t queue[16];
static int queued;
static struct mp3entry next_id3;
static struct mp3entry *audio_next_track(void)
{
    next_id3.key = queue[0];
    return queued ? &next_id3 : NULL;
}
static artcache_key_t artcache_key_for_id3(struct mp3entry *e)
{
    return e->key;
}
static int playlist_ahead_ipodui(int steps, int32_t *slot)
{
    *slot = steps & 1 ? steps : -1;     /* a database queue's, a shuffle's */
    return steps <= queued ? queued - steps : -1;
}
static int dbq_master(int32_t slot) { return slot; }
static int lib_shuffle_entry(int after) { return queued - after; }
static artcache_key_t lib_track_art_key(int step) { return queue[step - 1]; }
#include "ahead.inc"
static int bad;
#define T(c) do { if (!(c)) { bad++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static void rd(artcache_key_t k, int res)
{
    memset(npf_buf, (int)k, ARTCACHE_NP_ONE_READ);
    npf_key = k; npf_res = res; npf_seq = commit_seq; npf_usb = panel_seq;
    npf_w = 137; npf_h = 187; npf_off = 512; npf_state = NPF_READY;
    npc_store();
}
static char *out;
static int take(artcache_key_t k)
{
    struct bitmap b;
    int r = artcache_np_take(k, &b, out, ARTCACHE_NP_ONE_READ);
    if (r == ARTCACHE_OK)
        T(b.width == 137 && b.data == (unsigned char *)out + 512
          && out[0] == (char)k && out[ARTCACHE_NP_ONE_READ - 1] == (char)k);
    return r;
}
int main(void)
{
    int i, round;
    npf_buf = malloc(ARTCACHE_NP_ONE_READ);
    out = malloc(ARTCACHE_NP_ONE_READ);
    for (round = 0; round < 2; round++)     /* 0: no memory for the block */
    {
        npc_h = round;
        if (round) block = malloc(NPC_SLOTS * NPC_BYTES);
        npf_state = NPF_EMPTY;
        T(take(1) == ARTCACHE_NP_NOTYET);
        rd(1, ARTCACHE_OK); T(take(1) == ARTCACHE_OK);
        rd(2, ARTCACHE_OK); T(take(2) == ARTCACHE_OK);
        T(take(1) == (round ? ARTCACHE_OK : ARTCACHE_NP_NOTYET));
    }
    for (i = 3; i <= NPC_SLOTS + 1; i++) rd(i, ARTCACHE_OK);
    T(take(1) == ARTCACHE_OK);              /* used later than 2 */
    T(take(2) == ARTCACHE_NP_NOTYET);
    for (i = 3; i <= NPC_SLOTS + 1; i++) T(take(i) == ARTCACHE_OK);
    rd(50, ARTCACHE_NOART); T(take(50) == ARTCACHE_NOART);
    rd(9, ARTCACHE_OK);
    commit_seq++;                           /* new art: all copies stale */
    for (i = 0; i <= 50; i++) T(take(i) == ARTCACHE_NP_NOTYET);
    rd(7, ARTCACHE_OK); T(take(7) == ARTCACHE_OK);
    panel_seq++; T(take(7) == ARTCACHE_NP_NOTYET);   /* USB */
    /* the read-ahead: the nearest missing cover of the next NPC_AHEAD
     * songs; songs without a cover and covers already here are passed */
    for (queued = 0; queued < 9; queued++) queue[queued] = 100 + queued;
    for (i = 0; i < NPC_AHEAD; i++)
    {
        T(np_ahead() == (artcache_key_t)(100 + i));
        rd(100 + i, ARTCACHE_OK);
    }
    T(np_ahead() == 0);                     /* not the sixth */
    for (i = 0; i < NPC_AHEAD; i++) T(take(100 + i) == ARTCACHE_OK);
    memmove(queue, queue + 1, sizeof(queue) - sizeof(queue[0]));
    queued--;
    T(np_ahead() == 105);                   /* one song on: one more */
    queue[4] = 0;
    T(np_ahead() == 0);
    queued = 2;
    T(np_ahead() == 0);                     /* the queue ends */
    queued = 0;
    T(np_ahead() == 0);
    printf("npcache: %d failures\n", bad);
    free(npf_buf); free(out); free(block);
    return bad != 0;
}
