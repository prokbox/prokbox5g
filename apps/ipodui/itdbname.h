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
/* iTunes renames what it syncs (iPod_Control/Music/F23/ABCD.m4a). A song or
 * a video with no title in its own tags was listed as "ABCD"; the song
 * database iTunes writes beside it has the title. */
#ifndef IPODUI_ITDBNAME_H
#define IPODUI_ITDBNAME_H
#include <stdbool.h>
#include <stddef.h>

/* The title (artist, ...) iTunes gave the synced file 'path' (with or without the
 * volume), UTF-8, cut to size. false: not a synced file, not in the
 * database, or no title there. The first call reads the whole database once
 * (yielding), later ones a few sectors: only for the rare file with no
 * title. Any thread but the UI's. */
enum itdb_text { ITDB_TITLE = 1, ITDB_ALBUM = 3, ITDB_ARTIST = 4,
                 ITDB_ALBUMARTIST = 22 };    /* the database's own numbers */
bool itdb_song_text(const char *path, enum itdb_text what, char *buf,
                    size_t size);
#define itdb_song_title(path, buf, size) \
    itdb_song_text(path, ITDB_TITLE, buf, size)
/* a synced file's 'title' is only its file name without the extension */
bool itdb_name_is_file(const char *path, const char *title);

/* The playlists iTunes synced, as playlist files of ours in 'dir', one
 * "<name>.it.m3u8" each: its songs in its order, without the videos; none
 * for the master list, the podcast list and a list with no songs. A byte
 * FAT refuses in the name is %XX. The files are made again only when the
 * database changed (its size and time, kept in 'dir'). alloc: ~8 B a song
 * and 4 KB, called at most once, NULL: not now; the caller frees it after.
 * go: false stops it (USB); then the next call starts anew. Returns the
 * number of playlists written, ITDB_PL_SAME, or ITDB_PL_FAILED. */
#define ITDB_PL_EXT     ".it.m3u8"
#define ITDB_PL_SAME    (-1)
#define ITDB_PL_FAILED  (-2)
int itdb_playlists(const char *dir, void *(*alloc)(size_t), bool (*go)(void));
/* Ratings, both ways. iTunes reads them back from its "Play Counts" file:
 * an entry a song in the database's order, each with the song's whole
 * rating (not a change), so the file always has every song. A song whose
 * stars changed here since the database's were last seen keeps ours, any
 * other takes iTunes'. The database's are kept in 'dir' for that. */
#include <stdint.h>
struct itdb_rated { uint32_t h1, h2, stars; };  /* a path's key, 1..5 */
bool itdb_rate_key(const char *path, struct itdb_rated *r); /* false: not
                                                               synced */
struct itdb_rate_ops {
    const char *dir;
    uint32_t lib, sum;      /* the library's songs and its ratings: neither
                             * changed, nor the files: nothing is read */
    uint32_t rated;         /* next() gives this many at most */
    bool alive;             /* the library has statistics at all: without
                             * any, no stars means lost, not taken away */
    void *(*alloc)(size_t); /* once; the caller frees it after */
    bool (*go)(void);
    int (*next)(struct itdb_rated *r);  /* 1: a rated song, 0: end, -1 */
    bool (*has)(const char *path);      /* the library has the song */
    bool (*set)(const char *path, int stars);
    int in, out;            /* results: stars taken, stars given */
};
/* 0, or ITDB_PL_SAME, or ITDB_PL_FAILED (nothing changed, owed) */
int itdb_ratings(struct itdb_rate_ops *o);
/* One song's new stars into the file itdb_ratings() left. false: no such
 * song or file; the next itdb_ratings() has them */
bool itdb_rate_one(const char *path, int stars);
/* the name to show for such a file name; false: not one */
bool itdb_pl_label(const char *file, char *buf, size_t size);
#endif
