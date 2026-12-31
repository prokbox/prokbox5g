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

/* Host test: LIB_MOVIES / LIB_MUSICVIDEOS split by length (library.c), scanned
 * and from the precomputed file, and the upgrade of a file without the split. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "tagcache.h"
#include "ipodui/library.h"
#include "ipodui/libfile.h"
#include "fake_tagcache.h"
/* not under test */
void test_trace(const char *f, ...) { (void)f; }
void *ui_strip_claim(int o, bool *k) { (void)o; (void)k; return NULL; }
int ui_strip_new_owner(void) { return 1; }
void ui_strip_put(void) {}
int vixpass_run(void *m, size_t n, bool (*stop)(void)) { (void)m; (void)n; (void)stop; return LIB_PRE_DONE; }
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
#define MIN 60000
static struct fake_entry e[] = {
    { .title = "Song", .artist = "A", .album = "Al", .path = "/m/song.m4a", .length = 3 * MIN },
    { .title = "Clip", .artist = "A", .album = "Al", .path = "/m/clip.m4v", .length = 4 * MIN },
    { .title = "Клип", .path = "/m/clip2.m4v", .length = 15 * MIN - 1 },
    { .title = "Edge", .path = "/m/edge.m4v", .length = 15 * MIN },
    { .title = "Film", .path = "/m/film.m4v", .length = 95 * MIN },
    { .title = "NoLen", .path = "/m/nolen.m4v", .length = 0 },
    { .title = "Episode", .album = "Show", .path = "/m/ep.m4v", .length = 5 * MIN, .disc = 1, .track = 1 },
    { .title = "VPod", .album = "Pod", .path = "/m/pod.m4v", .length = 5 * MIN },
};
static void list(int cat, const char *want, const char *src)
{
    struct lib_filter any = LIB_FILTER_ANY; char got[300] = "", b[300]; int i, v = lib_open(cat, &any);
    CHECK(v > 0, "%s: open %d", src, v); if (v <= 0) return;
    for (i = 0; i < lib_count(v); i++) { strcat(got, lib_label(v, i, b, sizeof b)); strcat(got, ";");
        if (cat == LIB_MOVIES || cat == LIB_MUSICVIDEOS) { CHECK(lib_is_video(v, i), "not video");
            CHECK(lib_play(v, i, false) < 0, "%s: lib_play took a video", src);
            if (!strcmp(src, "file")) CHECK(lib_art_key(v, i) != 0, "no poster key for %s", b); } }
    CHECK(!strcmp(got, want), "%s cat %d: got '%s' want '%s'", src, cat, got, want); lib_close(v);
}
/* each artist's own videos, with the whole list's posters */
static void artists(const char *want, const char *src)
{
    struct lib_filter f = LIB_FILTER_ANY; char got[300] = "", b[300];
    int i, j, k, v = lib_open(LIB_MVARTISTS, &f), a, w;
    CHECK(v > 0, "%s: artists %d", src, v); if (v <= 0) return;
    f = (struct lib_filter)LIB_FILTER_ANY; a = lib_open(LIB_MUSICVIDEOS, &f);
    for (i = 0; i < lib_count(v); i++) { strcat(got, lib_label(v, i, b, sizeof b)); strcat(got, ":");
        f.artist = lib_id(v, i); w = lib_open(LIB_MUSICVIDEOS, &f);
        for (j = 0; j < lib_count(w); j++) { strcat(got, lib_label(w, j, b, sizeof b)); strcat(got, ";");
            k = lib_find(a, lib_id(w, j)); CHECK(k >= 0 && lib_art_key(w, j) == lib_art_key(a, k), "%s: poster of %s", src, b);
            if (!strcmp(src, "file")) CHECK(lib_art_key(w, j) != 0, "no poster key for %s", b); }
        lib_close(w); strcat(got, "|"); }
    CHECK(!strcmp(got, want), "%s artists: got '%s' want '%s'", src, got, want); lib_close(a); lib_close(v);
}
static void all(const char *src)
{
    char want[99]; snprintf(want, sizeof want, "A:Clip;|%s:Клип;|", lib_unknown_artist);
    artists(want, src);
    list(LIB_MUSICVIDEOS, "Clip;Клип;", src); list(LIB_MOVIES, "Edge;Film;NoLen;", src);
    list(LIB_TVSHOWS, "Show;", src); list(LIB_SONGS, "Song;", src);
}
/* drops the split from the file, as the official release writes it */
static void as_official(const char *p)
{
    static unsigned char f[1 << 20]; FILE *h = fopen(p, "rb"); size_t n = fread(f, 1, sizeof f, h); fclose(h);
    struct libfile_hdr *d = (void *)f; unsigned i, j = 0; struct libfile_sum_state s;
    for (i = 0; i < d->nsec; i++) if (d->sec[i].cat != LIB_MUSICVIDEOS) d->sec[j++] = d->sec[i];
    CHECK(j == d->nsec - 2u, "expected 2 new sections, %d of %d", d->nsec - j, d->nsec); d->nsec = j; d->sum = 0;
    libfile_sum_init(&s); libfile_sum_add(&s, d, LIBFILE_HDR_BYTES); d->sum = libfile_sum_end(&s);
    h = fopen(p, "wb"); fwrite(f, 1, n, h); fclose(h);
}
int main(int c, char **v)
{
    char p[300]; int i; (void)c;
    snprintf(p, sizeof p, "%s/" LIBFILE_NAME, v[1]);
    fake_db_dir(v[1]); fake_db_load(e, 8);
    fake_db_set_flags(0, 0);
    for (i = 1; i < 6; i++) fake_db_set_flags(i, TAGCACHE_UI_VIDEO);
    fake_db_set_flags(6, TAGCACHE_UI_VIDEO | TAGCACHE_UI_TV); fake_db_set_flags(7, TAGCACHE_UI_VIDEO | TAGCACHE_UI_PODCAST);
    remove(p); all("scan");
    i = lib_precompute(true, NULL); CHECK(i == LIB_PRE_DONE, "precompute %d", i); all("file");
    as_official(p); i = lib_precompute(false, NULL); CHECK(i == LIB_PRE_DONE, "upgrade %d", i); all("file");
    printf("mvideo: %d failure(s)\n", bad); return bad != 0;
}
