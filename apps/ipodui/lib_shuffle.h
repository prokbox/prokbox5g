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
 * iPod UI shell: library-backed shuffle source (#27, Phase 5)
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
#ifndef _IPODUI_LIB_SHUFFLE_H_
#define _IPODUI_LIB_SHUFFLE_H_

/* Contract (docs/phase5-brief.md, "Contracts (committed)"; design:
 * docs/design/shuffle.md, integration points 1-8). P owns lib_shuffle.c;
 * until it lands the shared stub (np_playback_stub.c) answers "no library
 * source". The resume record and its checks are pure (lib_shuffle_rec.c,
 * host-tested by tests/nowplaying/test_shuffle_rec.c). No Rockbox headers
 * here. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "shuffle_core.h"   /* struct shuf_songs, struct shuf_albums */
#include "np_state.h"       /* enum np_shuffle */

/* Refill window (shuffle.md item 3) */
#define LIB_SHUF_WINDOW     50      /* entries added per refill */
/* p090-shuffle (shuffle.md "Instant start"): a start queues this many,
 * plays, and backfills the window to LIB_SHUF_WINDOW from the UI pass.
 * 4: three NEXTs before the backfill lands still find a track, and the
 * first sound waits for 4 file-name reads instead of 50 */
#define LIB_SHUF_FIRST      4
#define LIB_SHUF_LOW        10      /* refill when this few are left... */
#define LIB_SHUF_URGENT     2       /* ...at once (wake the disk) at this */
#define LIB_SHUF_HISTORY    100     /* played entries kept before deleting */

/* ---- the resume record: ROCKBOX_DIR "/" LIB_SHUF_FILE -------------------
 * Written (whole, 92 B) after every refill and every shelf commit, AFTER
 * the playlist control file is synced (a power cut in between leaves an
 * older record: 'queued' then disagrees and the run restarts a lap,
 * shuffle.md item 5 and Device checks). Native byte order. It also holds
 * the shelf's albums flag for ordinary queues (frozen default 9.13). */
#define LIB_SHUF_FILE       "npshuf.dat"
#define LIB_SHUF_MAGIC      0x46535049u     /* "IPSF" */
/* 2 (0.8.1): + struct lib_shuf_count, 92 B. A version 1 record (80 B)
 * is upgraded at the boot read (lib_shuf_rec_upgrade()): its run goes
 * on in a new lap, whose songs are counted from 1. */
#define LIB_SHUF_VERSION    2
#define LIB_SHUF_V1_SIZE    80

enum lib_shuf_src {
    LIB_SHUF_SRC_NONE = 0,      /* an ordinary queue */
    LIB_SHUF_SRC_SONGS,         /* Shuffle Songs / over-cap Songs */
    LIB_SHUF_SRC_ALBUMS,        /* Albums on a library source */
};

/* The database the iterator's numbers belong to (Revision 1 item 6).
 * tagcache_ui_generation() is not in it: it changes at every boot's RAM
 * load, so it is kept in RAM only (see lib_shuffle.c). */
struct lib_shuf_stamp {         /* 16 B */
    int32_t  commitid;          /* tagcache_ui_commitid() */
    int32_t  entries;           /* tagcache_ui_count() */
    uint32_t sortkey_version;   /* SORTKEY_VERSION */
    uint32_t albums_sum;        /* libfile_sec.sum of the LIB_ALBUMS ROWS
                                   section (album numbers are its rows);
                                   0 when the source is not ALBUMS */
};

/* Now Playing's "n of M" over a library source (0.8.1): which music
 * song of its lap each queued entry is, so the counter reads library-wide
 * ("1 of 5432") instead of the window ("1 of 50"). Ordinals count the
 * entries the source has queued since it started, every lap, in queue
 * order: the playlist only grows at its end, and the history trimmed at
 * its start is invisible to positions taken from the end. Kept by the
 * refill, the shelf commit and the boot check; read through
 * lib_shuf_count_pos(). */
struct lib_shuf_count {         /* 12 B */
    uint32_t total;             /* entries queued by the source, all laps */
    uint32_t lap_at;            /* ordinal of this lap's first entry */
    uint32_t prev_at;           /* the lap before it (== lap_at: none) */
};

struct lib_shuffle_rec {        /* 92 B, checked by a static assert */
    uint32_t magic, version;
    struct lib_shuf_stamp stamp;
    uint8_t  source;            /* enum lib_shuf_src */
    uint8_t  mode;              /* enum np_shuffle: the shelf setting */
    uint8_t  repeat;            /* REPEAT_* when written (informative) */
    uint8_t  flags;             /* LIB_SHUF_F_* (was 'pad', always 0: a
                                   record from before P3 reads as none) */
    uint32_t queued;            /* playlist_amount() after the refill the
                                   record follows (control file synced) */
    union {
        struct shuf_songs  s;   /* LIB_SHUF_SRC_SONGS */
        struct shuf_albums a;   /* LIB_SHUF_SRC_ALBUMS */
    } it;
    struct lib_shuf_count count;    /* version 2 */
    uint32_t crc;               /* lib_shuf_rec_sum() of the bytes before */
};
#define LIB_SHUF_REC_SIZE   92
/* The queue is one audiobook queued alone by lib_play() (Revision 2: it
 * ends by stopping, even with Repeat All). Kept across a reboot: valid
 * for an ordinary queue (source NONE) of exactly 'queued' entries. */
#define LIB_SHUF_F_BOOK     0x01
/* The next entry the source queues is the first of a lap (a Repeat lap,
 * a restart after a database change): lib_shuf_count_queued() takes it. */
#define LIB_SHUF_F_LAP      0x02
/* An ordinary queue (source NONE) lib_queue_around() built, of 'queued'
 * entries: the playing song's album, repeated (ALBUM; with FROM_LIB it
 * replaced a library source or queue, and 'mode' is the shelf's setting
 * to go back to), or all songs in library order (ALL). */
#define LIB_SHUF_F_ALBUM    0x04
#define LIB_SHUF_F_FROM_LIB 0x08
#define LIB_SHUF_F_ALL      0x10
#define LIB_SHUF_F_QUEUE    (LIB_SHUF_F_ALBUM | LIB_SHUF_F_FROM_LIB \
                             | LIB_SHUF_F_ALL)

enum lib_shuf_check {
    LIB_SHUF_RESUME = 0,        /* continue: same database, same queue */
    LIB_SHUF_RESTART,           /* valid, but the database or the queue
                                   changed: lib_shuf_rec_restart(), keep
                                   the queued window playing */
    LIB_SHUF_BAD,               /* no record (short read), bad magic,
                                   version or CRC: an ordinary queue,
                                   shelf mode from playlist_shuffle */
};

/* Fills magic, version and crc (flags are kept). */
void lib_shuf_rec_seal(struct lib_shuffle_rec *r);
/* 'len' = bytes read from the file. now/queued_now: the database and the
 * playlist after the boot's resume. A record of an ordinary queue
 * (source NONE) only needs to be intact: RESUME (its mode is the shelf
 * setting). */
enum lib_shuf_check lib_shuf_rec_check(const struct lib_shuffle_rec *r,
                                       size_t len,
                                       const struct lib_shuf_stamp *now,
                                       uint32_t queued_now);
/* A new lap over the current database (shuffle.md item 6): Songs over n
 * entries, Albums over n albums, seeded shuf_lap_seed(seed, lap + 1),
 * 'first' none; the stamp becomes *now; the next entry queued counts as
 * the lap's first (LIB_SHUF_F_LAP). Then seal and write again. */
void lib_shuf_rec_restart(struct lib_shuffle_rec *r, uint32_t n,
                          const struct lib_shuf_stamp *now);
uint32_t lib_shuf_rec_sum(const struct lib_shuffle_rec *r);
/* A version 1 record of 'len' bytes read into *r: intact (magic, CRC
 * over its first 76 bytes), it becomes version 2 in place with a zero
 * count, sealed, and true is returned (the caller then restarts its lap
 * and counts the queue it resumed). Anything else is left as it is. */
bool lib_shuf_rec_upgrade(struct lib_shuffle_rec *r, size_t len);

/* ---- the counter (struct lib_shuf_count; pure, host-tested) ------------ */

/* The iterator's lap number (Songs or Albums; 0 for none) */
uint32_t lib_shuf_rec_lap(const struct lib_shuffle_rec *r);
/* After the iterator moved: a lap number other than 'lap_before' means
 * the next entry queued starts a lap (LIB_SHUF_F_LAP). */
void lib_shuf_count_note_lap(struct lib_shuffle_rec *r, uint32_t lap_before);
/* One entry queued at the end by the source */
void lib_shuf_count_queued(struct lib_shuffle_rec *r);
/* 'k' counted entries removed from the end of the queue */
void lib_shuf_count_unqueue(struct lib_shuffle_rec *r, uint32_t k);
/* 'k' entries the count never saw are at the end of the queue (a power
 * cut between the control-file sync and the record): counted, in the
 * lap they were queued in */
void lib_shuf_count_extra(struct lib_shuffle_rec *r, uint32_t k);
/* A lap starts at the entry 'back' from the end (1 = the last queued):
 * a shelf commit's new order, which starts at the current song */
void lib_shuf_count_lap_from(struct lib_shuffle_rec *r, uint32_t back);
/* 1-based position within its lap of the queued entry with 'after'
 * entries queued after it, or 0 if the count does not cover it. An entry
 * from before the previous lap is placed by that lap's length (exact
 * while the library did not change). O(1). */
uint32_t lib_shuf_count_pos(const struct lib_shuffle_rec *r, uint32_t after);

/* ---- the runtime (lib_shuffle.c, P; UI thread unless marked) ------------ */

/* Replaces the playlist with a library source and starts playback:
 * mode NP_SHUFFLE_SONGS over every music entry ('first' = the master index
 * the user picked, plays first, or SHUF_NONE), NP_SHUFFLE_ALBUMS over the
 * album list (TRACKS column, libfile.h; 'first' = album row or SHUF_NONE).
 * Adds LIB_SHUF_WINDOW entries, writes the record. Quiet. 0 or < 0. */
int  lib_shuffle_start(enum np_shuffle mode, uint32_t first);
bool lib_shuffle_active(void);  /* the queue is a library source */
/* The shelf setting: a library source's mode, else playlist_shuffle plus
 * the record's albums flag. */
enum np_shuffle lib_shuffle_mode(void);
/* Shelf commit on a library source: re-init the iterator in 'mode' from
 * the current entry and replace what is queued after it (re-reading
 * playlist->index under the playlist mutex, Revision 1 item 2). OFF ends
 * the library source (the window stays, in play order). 0 or < 0. */
/* Master index of the queued entry with 'after' entries behind it, or -1:
 * not a library source, or not known. Any thread, RAM only. */
int  lib_shuffle_entry(int after);
int  lib_shuffle_set_mode(enum np_shuffle mode);
/* Now Playing's counter: the playing entry's position in the lap of a
 * library source (lib_shuf_count_pos()), 'after' = entries queued after
 * it (playlist_amount() - playlist_get_display_index()); 0 for an
 * ordinary queue or an entry the count does not cover (the caller then
 * shows the queue). O(1), no I/O. UI thread. */
int  lib_shuffle_lap_pos(int after);
/* Repeat Album: the queue becomes the playing song's album in order, or
 * goes back to what it was. 0, or -1 (nothing changed). */
int  lib_shuffle_album(bool on);
bool lib_shuffle_album_on(void);
/* "off" / "songs" / "albums" (trace lines) */
const char *lib_shuffle_mode_name(enum np_shuffle mode);
/* Audio thread (np_playback.c's track-change callback): sets a flag only. */
void lib_shuffle_track_changed(void);
/* From np_pb_idle(): the refill if the flag is set and the window is low
 * (shuffle.md item 3; never holds the playlist mutex across
 * tagcache_retrieve() or a yield). Ticks to the next check, or
 * TIMEOUT_BLOCK. */
int  lib_shuffle_idle(void);
/* A power-off or a sleep entry: a chunked refill still open ends now,
 * so the record matches the queue (no restart lap at the next boot).
 * UI thread. */
void lib_shuffle_settle(void);
/* Boot, after the playlist resume: reads and checks the record. */
void lib_shuffle_resume(void);
/* lib_play() built a queue: one audiobook alone (book) or anything else.
 * Writes the record (92 B) only when the persisted flag changes, or for
 * a book whose queue length differs. UI thread. */
void lib_shuffle_note_book(bool book);
/* After a boot's playlist_resume(): the resumed queue is the book the
 * record names (flag set, an ordinary queue, same length). UI thread. */
bool lib_shuffle_resumed_book(void);

#endif /* _IPODUI_LIB_SHUFFLE_H_ */
