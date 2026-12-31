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

/* The runtime of lib_shuffle.h (design: docs/design/shuffle.md, items
 * 1-8; contract D7-D9). The playlist is a window of at most a few hundred
 * entries over a keyed permutation of the whole library: shuffle_core.c
 * gives the order, this file feeds it into the playlist LIB_SHUF_WINDOW
 * entries at a time.
 *
 * Threads: UI thread, except lib_shuffle_track_changed() and
 * lib_shuffle_active() (audio thread: a flag and two word reads).
 * Refills run from np_pb_idle() after a posted NP_PB_WAKE: never polled.
 * The playlist mutex is taken per insert/delete by playlist.c and never
 * held across a file-name read (tagcache_retrieve) or a yield.
 *
 * Static RAM: the 92 B record, its 92 B copy as on disk (#281: an
 * unchanged record is not written again) plus 16 B of flags and stamps. Nothing is
 * allocated: file names go through library.c's play scratch, stacked on
 * its existing pool (as lib_path() does).
 *
 * Trace (UPDATE_TRACE: sim.log; logf with LOGF_ENABLE; nothing on a
 * release build). <m> is off | songs | albums, <src> none | songs | albums:
 *   shuf: start <m> ok queued=<n> us=<wall> cpu=<thread cpu> reads=<n>
 *       writes=<n>                (simulator: lib_shuffle_start() entry
 *                                 to the first batch queued and started;
 *                                 reads: the UI thread's read() calls,
 *                                 writes: the disk's write calls, both
 *                                 before playlist_start())
 *   shuf: backfill ms=<since the start> wait=<ms before the first chunk>
 *                                 the start's backfill is in (p090)
 *   shuf: start <m> fail <why>    why: off | empty | no-albums | create
 *                                 | refill
 *   shuf: mode <m> ok src=<src> queued=<n> cur=<playlist index>
 *   shuf: mode <m> fail <why>     why: empty | no-albums | queue
 *                                 (ordinary queue: playlist reorder)
 *   shuf: queue <m> groups=<n> | queue <m> in order (no groups)
 *   shuf: refill +<added> -<deleted> skipped=<n> src=<src> queued=<n>
 *   shuf: refill retry (<why>)    why: db | no-albums | scratch
 *   shuf: refill stop (<why>)     why: gen | insert
 *   shuf: lap n=<n>               a new lap (database changed)
 *   shuf: boot record <c>         0 resume, 1 restart, 2 bad
 *   shuf: record upgraded v1      a 0.8.0 record (no count): a new lap
 *   shuf: record write failed | record write short
 *   shuf: no file name e=<entry> */

#include <string.h>
#include "string-extra.h"
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"              /* button_boost_release() (#272) */
#include "file.h"
#include "misc.h"                   /* read_line() */
#include "audio.h"
#include "playback.h"               /* audio_unplayable_end() (#281) */
#include "playlist.h"
#include "settings.h"
#include "storage.h"
#include "tagcache.h"
#include "logf.h"
#include "appevents.h"
#include "ipodui/anim.h"            /* UPDATE_TRACE */
#include "rbpaths.h"
#include "ipodui/sortkey.h"
#include "ipodui/library.h"
#include "ipodui/lib_shuffle.h"
#include "ipodui/dbqueue.h"
#include "ipodui/uilog.h"
#include "buffering.h"              /* buffering_is_filling() (npfix) */
#include "pcm.h"
#include "pcm-internal.h"           /* pcm_is_playing(): the first sound */
#ifdef SIMULATOR
#include <stdio.h>                  /* shuf_expect_settled */
#include "ipodui/simclock.h"        /* the start trace's times */
/* uisimulator/common/filesystem-sim.c: the start trace's I/O counts */
void sim_read_count_begin(void);
int sim_read_count_end(void);
int sim_write_count(void);
#endif

#define SHUF_PATH   ROCKBOX_DIR "/" LIB_SHUF_FILE
#define SKIP_LIMIT  (LIB_SHUF_WINDOW * 64)  /* non-music entries per refill */

static struct lib_shuffle_rec rec;      /* source NONE: an ordinary queue */
static unsigned long src_tick;          /* playlist created_tick of the source */
static int src_gen = -1;                /* RAM cache generation it runs on */
static volatile bool want_refill;       /* audio thread: a track changed */
static bool loaded;                     /* the record was read at boot */
static bool boot_check;                 /* resumed record not checked yet */
static bool upgraded;                   /* it came from 0.8.0 (no count) */
static volatile bool disk_ran;          /* buffering thread: storage ran */
/* p090-shuffle (shuffle.md "Instant start"): a start queues
 * LIB_SHUF_FIRST entries and plays; the rest of the window follows from
 * the UI pass, as a refill that waits only for the first sound */
static bool start_fill;                 /* the start's backfill is owed */
static long shuf_start_tick;            /* when that start played */
static volatile bool start_track;       /* audio thread: its first track
                                         * began (a track change) */

const char *lib_shuffle_mode_name(enum np_shuffle mode)
{
    return mode == NP_SHUFFLE_ALBUMS ? "albums"
         : mode == NP_SHUFFLE_SONGS ? "songs" : "off";
}

static inline const char *src_name(void)
{
    return rec.source == LIB_SHUF_SRC_ALBUMS ? "albums"
         : rec.source == LIB_SHUF_SRC_SONGS ? "songs" : "none";
}

static void on_buffer(unsigned short id, void *data)
{
    (void)id; (void)data;
    disk_ran = true;
}

/* ---- record I/O --------------------------------------------------------- */

#ifdef SIMULATOR
static int sim_rec_writes;      /* #281: expect_shuf_writes_max */
int sim_shuf_rec_writes(void)
{
    return sim_rec_writes;
}
#endif

/* #281: the record as the file holds it (last written, or read at boot):
 * a write that would put the same bytes there again is skipped (a refill
 * that added and trimmed nothing, a mode set to what it was). Each write
 * is the file plus its FAT, directory entry and FSInfo on the device. */
static struct lib_shuffle_rec rec_disk;
static bool rec_disk_ok;

static void rec_write(void)
{
    int fd;
    bool ok;

    rec.repeat = (uint8_t)global_settings.repeat_mode;
    lib_shuf_rec_seal(&rec);
    if (rec_disk_ok && !memcmp(&rec, &rec_disk, sizeof(rec)))
        return;
#ifdef SIMULATOR
    sim_rec_writes++;
#endif
    rec_disk_ok = false;
    fd = open(SHUF_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
    {
        UPDATE_TRACE("shuf: record write %s", "failed");
        return;
    }
    ok = write(fd, &rec, sizeof(rec)) == (ssize_t)sizeof(rec);
    if (!ok)
        UPDATE_TRACE("shuf: record write %s", "short");
    if (close(fd) == 0 && ok)
    {
        rec_disk = rec;
        rec_disk_ok = true;
    }
}

/* Boot: one 92 B read, once (lib_shuffle_resume() or the first idle). A
 * 0.8.0 record (80 B, version 1) is upgraded: the first refill's check
 * then restarts its lap and counts the queue it resumed (0.8.1). */
static void rec_load(void)
{
    struct lib_shuffle_rec r;
    ssize_t got = -1;
    int fd;

    if (loaded)
        return;
    loaded = true;
    add_event(BUFFER_EVENT_FILL_DONE, on_buffer);
    add_event(BUFFER_EVENT_REBUFFER, on_buffer);
    fd = open(SHUF_PATH, O_RDONLY);
    if (fd >= 0)
    {
        got = read(fd, &r, sizeof(r));
        close(fd);
    }
    if (got > 0 && lib_shuf_rec_upgrade(&r, (size_t)got))
    {
        upgraded = true;
        got = sizeof(r);
        UPDATE_TRACE("shuf: record upgraded v%d", 1);
    }
    /* intactness only here; the stamp is checked at the first refill,
     * once the database is in RAM */
    if (got != (ssize_t)sizeof(r) || r.magic != LIB_SHUF_MAGIC
        || r.version != LIB_SHUF_VERSION || r.crc != lib_shuf_rec_sum(&r)
        || r.source > LIB_SHUF_SRC_ALBUMS || r.mode > NP_SHUFFLE_ALBUMS)
    {
        memset(&rec, 0, sizeof(rec));
        rec.mode = global_settings.playlist_shuffle ? NP_SHUFFLE_SONGS
                                                    : NP_SHUFFLE_OFF;
        return;
    }
    rec = r;
    if (!upgraded)              /* an upgraded record differs on disk */
    {
        rec_disk = r;
        rec_disk_ok = true;
    }
    boot_check = rec.source != LIB_SHUF_SRC_NONE;
}

static bool stamp_now(struct lib_shuf_stamp *st, uint32_t albums_sum)
{
    int n = tagcache_ui_count();

    if (n < 0)
        return false;
    st->commitid = tagcache_ui_commitid();
    st->entries = n;
    st->sortkey_version = SORTKEY_VERSION;
    st->albums_sum = albums_sum;
    return true;
}

/* ---- the iterator ------------------------------------------------------- */

static uint32_t album_len(void *ctx, uint32_t album)
{
    return lib_tracks_len((struct lib_tracks *)ctx, album);
}

static bool repeat_on(void)
{
    return global_settings.repeat_mode == REPEAT_ALL;
}

static bool is_music(uint32_t e)
{
    int32_t flag;

    return tagcache_ui_seeks((int)e, &flag)
        /* Phase 14a 3.2a: never a video in Shuffle Songs (any build:
         * the plain shell detects videos too, #85) */
        && !(flag & TAGCACHE_UI_ANY_VIDEO)
        && !(flag & (TAGCACHE_UI_AUDIOBOOK | TAGCACHE_UI_PODCAST));
}

/* Next master entry of the run, or -1 at the end of the lap (repeat off)
 * or of the album list. Songs: deleted and non-music entries skipped
 * (RAM only). */
static int next_entry(struct lib_tracks *lt, int *skips)
{
    uint32_t lap = lib_shuf_rec_lap(&rec);

    if (rec.source == LIB_SHUF_SRC_SONGS)
    {
        for (;;)
        {
            uint32_t e = shuf_songs_next(&rec.it.s, repeat_on());

            lib_shuf_count_note_lap(&rec, lap);     /* Repeat: a new lap */
            if (e == SHUF_NONE)
                return -1;
            if (is_music(e))
                return (int)e;
            if (++*skips > SKIP_LIMIT)
                return -1;
        }
    }
    if (rec.source == LIB_SHUF_SRC_ALBUMS && lt->fd >= 0)
    {
        uint32_t a, k;
        bool ok = shuf_albums_next(&rec.it.a, album_len, lt, repeat_on(),
                                   &a, &k);

        lib_shuf_count_note_lap(&rec, lap);
        if (ok)
            return lib_tracks_entry(lt, a, k);
    }
    return -1;
}

/* A new lap over the database now (shuffle.md item 6). */
static bool restart_lap(struct lib_tracks *lt)
{
    struct lib_shuf_stamp now;
    uint32_t n;

    if (!stamp_now(&now, rec.source == LIB_SHUF_SRC_ALBUMS ? lt->rows_sum : 0))
        return false;
    n = rec.source == LIB_SHUF_SRC_ALBUMS ? lt->albums
                                          : (uint32_t)now.entries;
    lib_shuf_rec_restart(&rec, n, &now);
    UPDATE_TRACE("shuf: lap n=%lu", (unsigned long)n);
    return true;
}

/* The stamp the source runs on still names the database in RAM? */
static bool db_same(const struct lib_tracks *lt)
{
    struct lib_shuf_stamp now;

    if (!stamp_now(&now, rec.source == LIB_SHUF_SRC_ALBUMS ? lt->rows_sum : 0))
        return false;
    return now.commitid == rec.stamp.commitid
        && now.entries == rec.stamp.entries
        && now.sortkey_version == rec.stamp.sortkey_version
        && (rec.source != LIB_SHUF_SRC_ALBUMS
            || now.albums_sum == rec.stamp.albums_sum);
}

/* ---- refill --------------------------------------------------------------- */

static int left_ahead(void)
{
    return playlist_amount() - playlist_get_display_index();
}

/* What the source queued, newest last, for the covers read ahead (the
 * playlist has only file names). Good for a queue of exactly 'amount'
 * entries: another insert or delete leaves the older ones unknown. */
#define QD_N 128
static struct {
    int32_t e[QD_N];
    uint32_t n;                 /* entries noted */
    int amount, gen;
} qd;

/* 'e' was just added at the queue's end */
static void qd_note(uint32_t e)
{
    int amount = playlist_amount(), gen = tagcache_ui_generation();

    if (qd.amount != amount - 1 || qd.gen != gen)
        qd.n = 0;
    qd.e[qd.n++ % QD_N] = (int32_t)e;
    qd.amount = amount;
    qd.gen = gen;
}

int lib_shuffle_entry(int after)
{
    if (after < 0 || (uint32_t)after >= qd.n || after >= QD_N
        || rec.source == LIB_SHUF_SRC_NONE || boot_check
        || playlist_get_current()->created_tick != src_tick
        || qd.amount != playlist_amount()
        || qd.gen != tagcache_ui_generation())
        return -1;
    return qd.e[(qd.n - 1 - (uint32_t)after) % QD_N];
}

/* A refill adds up to LIB_SHUF_WINDOW entries at the end of the
 * playlist, trims the history, syncs the control file, then writes the
 * record. npfix: from the UI pass (lib_shuffle_idle()) it runs in chunks
 * of SHUF_CHUNK entries, one per pass (each entry is a file-name read and
 * a control-file append: ~100 small I/Os for a whole window, which held
 * the UI thread, and Now Playing's clock, for seconds when they queued
 * behind a buffering fill), and waits while a fill runs unless the queue
 * is nearly out (LIB_SHUF_URGENT). The record is written once, at the
 * end, as before: a power cut mid-refill leaves more entries queued than
 * the record says, which boot_resume_check() restarts as a new lap (the
 * case of a cut between the sync and the record, already handled).
 * Chosen over moving refills to the tagcache thread: the record, the
 * library's play scratch and the playlist calls stay on one thread
 * (CLAUDE.md rule 4), and the change is local to this file.
 * Trace: "shuf: chunk +<n> total=<n>"; ipodui.log "shuf refill ms=<UI
 * time> max=<longest chunk> chunks=<n> n=<added> disk=<storage up at the
 * start>". */
#define SHUF_CHUNK  5
/* p090: the start's backfill waits at most this long for the first sound */
#define LIB_SHUF_START_WAIT (2 * HZ)
static struct {
    bool on;                    /* a refill is under way */
    bool disk;                  /* storage was up when it began */
    bool start;                 /* the start's backfill (p090) */
    int gen;                    /* tagcache_ui_generation() at the start */
    int limit;                  /* entries this refill adds at most */
    int added, skips, chunks;
    long ms, max_ms;            /* UI-thread time in it, longest chunk */
    long wait;                  /* start backfill: ticks before chunk 1 */
} ses;

/* 'limit': LIB_SHUF_FIRST for a start's first batch, LIB_SHUF_WINDOW -
 * LIB_SHUF_FIRST for its backfill (the window is 50 entries as before),
 * else LIB_SHUF_WINDOW */
static int refill_begin(int limit)
{
    struct lib_tracks lt;
    int gen = tagcache_ui_generation();

    lt.fd = -1;
    lt.vh = -1;
    if (tagcache_ui_count() < 0 || tagcache_ui_busy())
    {
        UPDATE_TRACE("shuf: refill retry (%s)", "db");
        return -1;              /* fresh / rebuilding: the window plays on */
    }
    if (rec.source == LIB_SHUF_SRC_ALBUMS && lib_tracks_open(&lt) < 0)
    {
        UPDATE_TRACE("shuf: refill retry (%s)", "no-albums");
        return -1;
    }
    /* dirty or changed (a commit, a sync): a new lap with the new N */
    if (src_gen != gen && !db_same(&lt))
    {
        if (!restart_lap(&lt))
        {
            lib_tracks_close(&lt);
            return -1;
        }
    }
    lib_tracks_close(&lt);
    src_gen = gen;
    memset(&ses, 0, sizeof(ses));
    ses.on = true;
    ses.gen = gen;
    ses.limit = limit;
    ses.disk = storage_disk_is_active();
    return 0;
}

/* The trim, the sync and the record: the end of a refill */
static int refill_finish(void)
{
    int del;

    ses.on = false;
    /* keep LIB_SHUF_HISTORY played entries (the playlist is in insert
     * order: entry 0 is the oldest). One call, no audio flush: what
     * plays next does not change (playlist_delete() in a loop posted one
     * Q_AUDIO_FLUSH per entry and overflowed the audio queue) */
    del = playlist_get_display_index() - 1 - LIB_SHUF_HISTORY;
    if (del > 0)
        del = playlist_delete_range_ipodui(NULL, 0, MIN(del, LIB_SHUF_WINDOW));
    else
        del = 0;
    if (del > 0 && qd.amount == playlist_amount() + del)
        qd.amount -= del;       /* the oldest went: the rest as noted */

    /* control file synced before the record. p090: a refill only appends
     * at the end (the trim is before the current entry), so the audio
     * thread keeps what it has buffered (playlist_sync() dropped every
     * buffered track after the current one and read them again) */
    if (ses.added || del)
        playlist_sync_append_ipodui();
    src_tick = playlist_get_current()->created_tick;
    rec.queued = (uint32_t)playlist_amount();
    rec_write();
    UPDATE_TRACE("shuf: refill +%d -%d skipped=%d src=%s queued=%lu",
                 ses.added, del, ses.skips, src_name(),
                 (unsigned long)rec.queued);
    if (ses.start)
        UPDATE_TRACE("shuf: backfill ms=%ld wait=%ld",
                     (long)(current_tick - shuf_start_tick) * (1000 / HZ),
                     ses.wait * (1000 / HZ));
    return ses.added;
}

/* Up to 'max' more entries. Returns REFILL_MORE while the refill goes
 * on, else what refill_finish() returns (entries added, 0 or more), or -1
 * (not ready: the next event retries). #281: "goes on" was 1, the same
 * value as a finished refill that added one entry (a one-track library,
 * or the last entry of a lap): every loop below then ran refill_finish()
 * forever, one record write each, the UI thread never returning. */
#define REFILL_MORE (-2)
static int refill_step(int max)
{
    struct lib_tracks lt;
    int sh, n = 0;
    bool done = false;

    lt.fd = -1;
    lt.vh = -1;
    if (rec.source == LIB_SHUF_SRC_ALBUMS && lib_tracks_open(&lt) < 0)
    {
        UPDATE_TRACE("shuf: refill retry (%s)", "no-albums");
        return ses.added ? refill_finish() : (ses.on = false, -1);
    }
    sh = lib_scratch_open();
    if (sh < 0)
    {
        lib_tracks_close(&lt);
        UPDATE_TRACE("shuf: refill retry (%s)", "scratch");
        return ses.added ? refill_finish() : (ses.on = false, -1);
    }
    while (n < max && ses.added < ses.limit)
    {
        const char *path;
        int e = next_entry(&lt, &ses.skips);

        if (e < 0)
        {
            done = true;
            break;
        }
        path = lib_scratch_path(sh, e);         /* yields */
        if (tagcache_ui_generation() != ses.gen)
        {
            UPDATE_TRACE("shuf: refill stop (%s)", "gen");
            done = true;        /* USB or a reload: retry at the next event */
            break;
        }
        if (!path)
        {
            UPDATE_TRACE("shuf: no file name e=%d", e);
            continue;
        }
        if (playlist_insert_track(NULL, path, PLAYLIST_INSERT_LAST,
                                  false, false) < 0)
        {
            UPDATE_TRACE("shuf: refill stop (%s)", "insert");
            done = true;
            break;
        }
        lib_shuf_count_queued(&rec);    /* Now Playing's "n of M" */
        qd_note((uint32_t)e);
        n++;
        ses.added++;
    }
    lib_scratch_close(sh);
    lib_tracks_close(&lt);
    ses.chunks++;
    if (max == SHUF_CHUNK)
        UPDATE_TRACE("shuf: chunk +%d total=%d", n, ses.added);
    if (done || ses.added >= ses.limit)
        return refill_finish();
    return REFILL_MORE;
}

/* review L2: a chunked refill open on a queue that has since been
 * replaced (lib_play(), an OTG queue, a book) ends unwritten: its record
 * belongs to the old queue */
static void ses_check(void)
{
    if (ses.on && !lib_shuffle_active())
    {
        UPDATE_TRACE("shuf: refill dropped (%s)", "queue");
        ses.on = false;
    }
}

/* A whole refill of up to 'limit' entries at once (a start's first
 * batch, a mode change: the user waits for it, and the new queue must be
 * there before playback starts). A chunked refill under way is finished
 * first. */
static int refill(int limit)
{
    int rc;

    ses_check();
    if (ses.on)
        while (refill_step(LIB_SHUF_WINDOW) == REFILL_MORE)
            ;
    if (refill_begin(limit) < 0)
        return -1;
    while ((rc = refill_step(limit)) == REFILL_MORE)
        ;
    return rc;
}

/* First refill after a boot resume: is the record for this queue and
 * this database? (D8) */
static void boot_resume_check(void)
{
    struct lib_tracks lt;
    struct lib_shuf_stamp now;
    uint32_t q = (uint32_t)playlist_amount();
    enum lib_shuf_check c;

    boot_check = false;
    lt.fd = -1;
    lt.vh = -1;
    if (rec.source == LIB_SHUF_SRC_ALBUMS && lib_tracks_open(&lt) < 0)
        lt.rows_sum = 0;
    if (!stamp_now(&now, rec.source == LIB_SHUF_SRC_ALBUMS ? lt.rows_sum : 0))
    {
        boot_check = true;      /* not ready: check at the next event */
        lib_tracks_close(&lt);
        return;
    }
    /* a different queue (not the one resumed): an ordinary queue. A
     * power cut between the control-file sync and the record leaves at
     * most one refill more in the playlist: that one restarts a lap. */
    if (q < rec.queued || q > rec.queued + LIB_SHUF_WINDOW)
        c = LIB_SHUF_BAD;
    else
        c = lib_shuf_rec_check(&rec, sizeof(rec), &now, q);
    /* 0.8.0's record has no count: number the resumed queue from its
     * start, and the next refill begins a new lap (0.8.1) */
    if (upgraded && c == LIB_SHUF_RESUME)
        c = LIB_SHUF_RESTART;
    switch (c)
    {
    case LIB_SHUF_RESUME:
        break;
    case LIB_SHUF_RESTART:
        /* entries queued after the record (a power cut before it was
         * written) belong to the lap that queued them */
        if (upgraded)
            memset(&rec.count, 0, sizeof(rec.count));
        lib_shuf_count_extra(&rec, upgraded ? q : q - rec.queued);
        lib_shuf_rec_restart(&rec, rec.source == LIB_SHUF_SRC_ALBUMS
                             ? lt.albums : (uint32_t)now.entries, &now);
        break;
    default:
        rec.source = LIB_SHUF_SRC_NONE;
        break;
    }
    upgraded = false;
    lib_tracks_close(&lt);
    src_tick = playlist_get_current()->created_tick;
    src_gen = tagcache_ui_generation();
    UPDATE_TRACE("shuf: boot record %d", (int)c);
}

/* ---- API ---------------------------------------------------------------- */

bool lib_shuffle_active(void)
{
    if (rec.source == LIB_SHUF_SRC_NONE)
        return false;
    /* a resumed record not checked yet: only for the queue the boot
     * resumed, and with a length it can have (boot_resume_check()). An
     * album or a playlist started first is an ordinary queue */
    if (boot_check)
    {
        uint32_t q = (uint32_t)playlist_amount();

        return playlist_resumed_ipodui() && q >= rec.queued
               && q <= rec.queued + LIB_SHUF_WINDOW;
    }
    return playlist_get_current()->created_tick == src_tick;
}

int lib_shuffle_lap_pos(int after)
{
    rec_load();
    if (after < 0 || !lib_shuffle_active())
        return 0;
    /* a resumed record not checked yet: its count covers the queue it
     * was written with, and only that one */
    if (boot_check
        && (upgraded || rec.queued != (uint32_t)playlist_amount()))
        return 0;
    return (int)lib_shuf_count_pos(&rec, (uint32_t)after);
}

enum np_shuffle lib_shuffle_mode(void)
{
    rec_load();
    if (lib_shuffle_active())
        return (enum np_shuffle)rec.mode;
    if (!global_settings.playlist_shuffle)
        return NP_SHUFFLE_OFF;
    return rec.mode == NP_SHUFFLE_ALBUMS ? NP_SHUFFLE_ALBUMS
                                         : NP_SHUFFLE_SONGS;
}

static uint32_t new_seed(void)
{
    uint32_t s = (uint32_t)current_tick * 2654435761u;
#ifdef USEC_TIMER
    s ^= (uint32_t)USEC_TIMER;
#endif
    return s ? s : 1;
}

/* Iterator for 'mode' over the database now, 'first' playing first.
 * Everything is checked before 'rec' is touched (finding 5): on failure
 * the running source (and its iterator) is left exactly as it was, and
 * *why names the reason. */
static bool source_init(enum np_shuffle mode, uint32_t first,
                        struct lib_tracks *lt, const char **why)
{
    struct lib_shuf_stamp now;
    int n = tagcache_ui_count();

    if (n <= 0)
    {
        *why = "empty";
        return false;
    }
    if (mode == NP_SHUFFLE_ALBUMS
        && (lib_tracks_open(lt) < 0 || lt->albums == 0))
    {
        *why = "no-albums";
        return false;
    }
    if (!stamp_now(&now, mode == NP_SHUFFLE_ALBUMS ? lt->rows_sum : 0))
    {
        *why = "empty";
        return false;
    }
    memset(&rec.it, 0, sizeof(rec.it));
    if (mode == NP_SHUFFLE_ALBUMS)
    {
        rec.source = LIB_SHUF_SRC_ALBUMS;
        shuf_albums_init(&rec.it.a, lt->albums, new_seed());
        (void)first;            /* albums start with a random album */
    }
    else
    {
        rec.source = LIB_SHUF_SRC_SONGS;
        shuf_songs_init(&rec.it.s, (uint32_t)n, new_seed(), first);
    }
    rec.stamp = now;
    rec.mode = (uint8_t)mode;
    lib_song_count();           /* the counter's total: now, the library is
                                 * in RAM */
    src_gen = tagcache_ui_generation();
    boot_check = false;
    return true;
}

int lib_shuffle_start(enum np_shuffle mode, uint32_t first)
{
    struct lib_tracks lt;
    struct lib_shuffle_rec keep;
    const char *why = "off";
    int rc;
#ifdef SIMULATOR
    unsigned long t0 = sim_clock_now_us(), c0 = sim_clock_cpu_us();
    int w0 = sim_write_count(), reads;

    sim_read_count_begin();
#endif

    /* #272: the record, the playlist's files and the refill's reads:
     * the key's boost is not held through them */
    button_boost_release();
    rec_load();
    ses.on = false;             /* a new queue: a refill under way ends */
    start_fill = false;         /* and so does an owed backfill */
    keep = rec;                 /* after the load: a failure restores it */
    lt.fd = -1;
    lt.vh = -1;
    if (mode == NP_SHUFFLE_OFF || !source_init(mode, first, &lt, &why))
    {
        lib_tracks_close(&lt);
        rec = keep;
        UPDATE_TRACE("shuf: start %s fail %s", lib_shuffle_mode_name(mode),
                     why);
        return -1;
    }
    lib_tracks_close(&lt);
    if (playlist_create(NULL, NULL) < 0)
    {
        rec = keep;
        UPDATE_TRACE("shuf: start %s fail %s", lib_shuffle_mode_name(mode),
                     "create");
        return -1;
    }
    src_tick = playlist_get_current()->created_tick;
    rec.flags &= ~LIB_SHUF_F_BOOK;  /* a library source is not a book */
    rec.flags &= ~LIB_SHUF_F_LAP;   /* a new run: its count starts at 0 */
    rec.flags &= ~LIB_SHUF_F_QUEUE;
    memset(&rec.count, 0, sizeof(rec.count));
    upgraded = false;
    /* p090-shuffle (shuffle.md "Instant start"): the first batch only,
     * a whole refill (control file synced, then the record), so a power
     * cut after it resumes this run; the rest follows from the UI pass */
    rc = refill(LIB_SHUF_FIRST);
#ifdef SIMULATOR
    reads = sim_read_count_end();
#endif
    if (rc <= 0)
    {
        rec.source = LIB_SHUF_SRC_NONE;
        rec_write();
        UPDATE_TRACE("shuf: start %s fail %s", lib_shuffle_mode_name(mode),
                     "refill");
        return -1;
    }
    global_settings.playlist_shuffle = true;
#ifdef SIMULATOR
    w0 = sim_write_count() - w0;
#endif
    start_track = false;        /* the old queue's PCM is not this sound */
    playlist_start(0, 0, 0);
    if (rc >= LIB_SHUF_FIRST)
    {
        /* the backfill: the next UI pass begins it (lib_shuffle_idle()) */
        start_fill = true;
        shuf_start_tick = current_tick;
        want_refill = true;
        np_pb_ab_wake();
    }
#ifdef SIMULATOR
    UPDATE_TRACE("shuf: start %s ok queued=%d us=%lu cpu=%lu reads=%d "
                 "writes=%d", lib_shuffle_mode_name(mode), playlist_amount(),
                 sim_clock_now_us() - t0, sim_clock_cpu_us() - c0, reads, w0);
#else
    UPDATE_TRACE("shuf: start %s ok queued=%d", lib_shuffle_mode_name(mode),
                 playlist_amount());
#endif
    return 0;
}

void lib_shuffle_track_changed(void)
{
    want_refill = true;
    start_track = true;         /* p090: the start's first track began */
}

/* review L1: a power-off (input.c) or a sleep entry (sleep.c persist())
 * with a chunked refill open: it ends here, at the entries it has, so the
 * record matches the queue (rec.queued == playlist_amount()) and the next
 * boot resumes the lap instead of restarting it; the rest of the window
 * follows at the next track change. UI thread. */
void lib_shuffle_settle(void)
{
    if (!ses.on)
        return;
    rec_load();
    ses_check();
    if (!ses.on)
        return;
    UPDATE_TRACE("shuf: settle chunks=%d +%d", ses.chunks, ses.added);
    refill_finish();
    want_refill = true;
}

#ifdef SIMULATOR
/* tests (shuf_refill_force, ipodui-np-stall): the next UI pass begins a
 * refill as if the queue were low and storage up */
static volatile bool sim_force;
/* shuf_chunk_hold (review L1/L2): no chunk after the first while set */
static volatile bool sim_chunk_hold;

void sim_shuf_chunk_hold(bool hold)
{
    sim_chunk_hold = hold;
    if (!hold)
        np_pb_ab_wake();
}

/* shuf_expect_settled: no refill open, and the record names the queue */
void sim_shuf_expect_settled(int lineno)
{
    rec_load();
    if (!ses.on && (!lib_shuffle_active()
                    || rec.queued == (uint32_t)playlist_amount()))
        fprintf(stderr, "sim_script: shuf_expect_settled ok queued=%lu\n",
                (unsigned long)rec.queued);
    else
        fprintf(stderr, "sim_script:%d: shuf_expect_settled failed on=%d "
                "queued=%lu amount=%d\n", lineno, (int)ses.on,
                (unsigned long)rec.queued, playlist_amount());
}

void sim_shuf_refill_force(void)
{
    sim_force = true;
    want_refill = true;
    np_pb_ab_wake();
}
#endif

/* Another queue plays: the library source is over, on disk too. Left
 * there, the next boot would take that queue for the shuffle's (count the
 * library in it, and queue library songs behind it). UI thread. */
static void source_end(void)
{
    if (rec.source == LIB_SHUF_SRC_NONE || lib_shuffle_active()
        || (playlist_resumed_ipodui() && !boot_check)
        || !audio_status() || playlist_amount() <= 0)
        return;
    rec.source = LIB_SHUF_SRC_NONE;
    rec.flags &= ~(LIB_SHUF_F_QUEUE | LIB_SHUF_F_ALL | LIB_SHUF_F_LAP);
    rec.queued = (uint32_t)playlist_amount();
    boot_check = upgraded = false;
    rec_write();
    UPDATE_TRACE("shuf: source %s", "over");
}

int lib_shuffle_idle(void)
{
    int left;
    bool hot = disk_ran;

    rec_load();
    disk_ran = false;
    ses_check();                /* the queue was replaced under it */
    if (ses.on && (audio_unplayable_end() || !audio_status()))
    {
        /* #281: playback ended the queue (nothing in it plays) or
         * stopped: the refill ends at the entries it has, its record
         * written once, as lib_shuffle_settle() does */
        UPDATE_TRACE("shuf: refill ended (%s)", "stopped");
        refill_finish();
        return TIMEOUT_BLOCK;
    }
    if (ses.on)
    {
        long t0 = current_tick, dt;
        int rc;

#ifdef SIMULATOR
        if (sim_chunk_hold && ses.chunks)
            return HZ / 5;      /* shuf_chunk_hold: the next chunk waits */
#endif
        if (ses.start)
        {
            /* the start's backfill waits only for the first sound (its
             * first track began and the PCM runs: a restart over a
             * playing queue must not take the old PCM for it), or a
             * pause, or LIB_SHUF_START_WAIT, or the first batch running
             * low (NEXT presses, or tracks that do not play: playback
             * ends a queue once every entry failed, #281, so the window
             * must grow faster than they fail); then it runs between
             * the fill's reads, so that its one reload (refill_finish()'s
             * playlist_sync()) finds little of the next tracks buffered.
             * Waiting for the whole fill would buffer the first batch's
             * tracks to the end and then drop them (shuffle.md) */
            if (!ses.chunks && !(start_track && pcm_is_playing())
                && left_ahead() > LIB_SHUF_URGENT
                && !(audio_status() & AUDIO_STATUS_PAUSE)
                && TIME_BEFORE(current_tick,
                               shuf_start_tick + LIB_SHUF_START_WAIT))
                return HZ / 50;
            if (!ses.chunks)
                ses.wait = current_tick - shuf_start_tick;
        }
        /* a fill holds the disk: the next chunk after it, unless the
         * queue is nearly out */
        else if (left_ahead() > LIB_SHUF_URGENT && buffering_is_filling())
            return HZ / 5;
        rc = refill_step(SHUF_CHUNK);
        dt = (long)(current_tick - t0) * (1000 / HZ);
        ses.ms += dt;
        if (dt > ses.max_ms)
            ses.max_ms = dt;
        if (rc == REFILL_MORE)
            return HZ / 20;     /* the next chunk: the UI runs between */
        if (rc < 0)
            want_refill = true; /* not ready: the next event retries */
        /* npfix: the UI thread's time in it, the longest chunk */
        ui_log("shuf", "refill ms=%ld max=%ld chunks=%d n=%d disk=%d",
               ses.ms, ses.max_ms, ses.chunks, rc, (int)ses.disk);
        return TIMEOUT_BLOCK;
    }
    source_end();
    if (!want_refill || !lib_shuffle_active())
        return TIMEOUT_BLOCK;
    /* #281: a stopped queue, or one playback is ending because nothing
     * in it plays, needs no more entries; the next start's track change
     * asks again. Paused still refills. */
    if (!audio_status() || audio_unplayable_end())
        return TIMEOUT_BLOCK;
    if (boot_check)
    {
        boot_resume_check();
        if (!lib_shuffle_active())
            return TIMEOUT_BLOCK;
    }
    left = left_ahead();
    if (start_fill)
    {
        left = LIB_SHUF_LOW;    /* the start's backfill: now, disk or not */
        hot = true;
    }
#ifdef SIMULATOR
    if (sim_force)
    {
        sim_force = false;      /* shuf_refill_force: a refill now */
        left = LIB_SHUF_LOW;
        hot = true;
    }
#endif
    if (left > LIB_SHUF_LOW)
    {
        want_refill = false;
        return TIMEOUT_BLOCK;
    }
    /* not urgent: only with storage already awake (the event came from
     * buffering, or the disk is spinning); else the next event retries */
    if (left > LIB_SHUF_URGENT && !hot && !storage_disk_is_active())
        return TIMEOUT_BLOCK;
    want_refill = false;
    if (refill_begin(start_fill ? LIB_SHUF_WINDOW - LIB_SHUF_FIRST
                                : LIB_SHUF_WINDOW) < 0)
    {
        want_refill = true;     /* not ready: the next event retries */
        return TIMEOUT_BLOCK;
    }
    ses.start = start_fill;
    start_fill = false;
    return 1;                   /* the first chunk: the next pass */
}

void lib_shuffle_resume(void)
{
    rec_load();
}

void lib_shuffle_note_book(bool book)
{
    uint32_t q = (uint32_t)playlist_amount();
    uint8_t f;

    rec_load();
    ses.on = false;             /* lib_play() replaced the queue (review
                                 * L2: a book or not) */
    f = book ? rec.flags | LIB_SHUF_F_BOOK : rec.flags & ~LIB_SHUF_F_BOOK;
    f &= ~LIB_SHUF_F_QUEUE;
    if (f == rec.flags && (!book || (rec.source == LIB_SHUF_SRC_NONE
                                     && rec.queued == q)))
        return;                 /* unchanged: no write */
    rec.flags = f;
    if (book)
    {
        /* lib_play() replaced the playlist: an ordinary queue now */
        rec.source = LIB_SHUF_SRC_NONE;
        rec.queued = q;
        boot_check = false;
    }
    rec_write();
}

bool lib_shuffle_resumed_book(void)
{
    rec_load();
    return (rec.flags & LIB_SHUF_F_BOOK) && rec.source == LIB_SHUF_SRC_NONE
           && rec.queued == (uint32_t)playlist_amount();
}

/* Ordinary queue, Albums: the queue's album groups in a shuffled order,
 * each album in its own order (Revision 1 item 10). */
struct grp_ctx {
    const uint8_t *bits;
    int n;
    uint32_t seed;
};

static void grp_reorder(unsigned long *indices, int amount, void *ctx)
{
    struct grp_ctx *g = ctx;
    uint8_t *placed;
    int n;

    /* #109: the bits and the scratch bitmap live in the queue's movable
     * slot table, any length: fetched again here, under the playlist
     * mutex, and used before anything yields */
    if (!lib_queue_groups(&g->bits, &n) || n != g->n || amount != n
        || !dbq_groups(NULL, &placed))
        return;
    shuf_group_order(indices, (uint32_t)amount, g->bits, placed, g->seed);
}

static int ordinary_set_mode(enum np_shuffle mode)
{
    struct grp_ctx g;
    int rc = 0;

    if (playlist_amount() <= 0)
        return -1;
    switch (mode)
    {
    case NP_SHUFFLE_SONGS:
        rc = playlist_randomise(NULL, current_tick, true);
        break;
    case NP_SHUFFLE_ALBUMS:
        g.seed = new_seed();
        if (lib_queue_groups(&g.bits, &g.n))
        {
            UPDATE_TRACE("shuf: queue %s groups=%d", "albums", g.n);
            rc = playlist_reorder_ipodui(NULL, grp_reorder, &g, g.seed);
        }
        else
        {
            UPDATE_TRACE("shuf: queue %s in order (no groups)", "albums");
            rc = playlist_sort(NULL, true);
        }
        break;
    default:
        rc = playlist_sort(NULL, true);
        break;
    }
    if (rc < 0)
        return -1;
    global_settings.playlist_shuffle = mode != NP_SHUFFLE_OFF;
    return 0;
}

/* The queue is the one lib_queue_around() built (its F_* flags hold)?
 * After a boot: a queue of exactly 'queued' entries, as for a book. */
static unsigned long around_tick;
static bool around_known;

static bool around(uint8_t flag)
{
    rec_load();
    if (!(rec.flags & flag) || rec.source != LIB_SHUF_SRC_NONE
        || playlist_amount() <= 0)
        return false;
    if (!around_known)
    {
        if (rec.queued != (uint32_t)playlist_amount())
            return false;
        around_tick = playlist_get_current()->created_tick;
        around_known = true;
    }
    return playlist_get_current()->created_tick == around_tick;
}

static void around_set(uint8_t flags, enum np_shuffle mode)
{
    rec.source = LIB_SHUF_SRC_NONE;
    rec.flags = (rec.flags & ~(LIB_SHUF_F_QUEUE | LIB_SHUF_F_BOOK
                               | LIB_SHUF_F_LAP)) | flags;
    rec.mode = (uint8_t)mode;
    rec.queued = (uint32_t)playlist_amount();
    around_tick = playlist_get_current()->created_tick;
    around_known = true;
    global_settings.playlist_shuffle = false;
    rec_write();
}

/* Master index of the song that plays, or SHUF_NONE */
static uint32_t playing_entry(void)
{
    struct mp3entry *id3 = audio_status() ? audio_current_track() : NULL;

    return id3 && id3->tagcache_idx > 0 ? (uint32_t)(id3->tagcache_idx - 1)
                                        : SHUF_NONE;
}

/* The shuffle Repeat Album interrupts, to go on with afterwards: a library
 * source's record and its queue's file names from KEEP_BACK songs back on
 * (a file: it is still there after a restart), or an ordinary queue's
 * seed and place (its songs are lib_play()'s, LIB_AROUND_ORIGIN) */
#define KEEP_PATH   ROCKBOX_DIR "/ipodui/shufkeep.dat"
#define KEEP_MAGIC  0x4B465331          /* "KFS1" */
#define KEEP_BACK   10
struct keep_head {
    uint32_t magic;
    int32_t n, cur;             /* names, and which of them was playing */
    struct lib_shuffle_rec rec;
};
static struct {
    unsigned int seed;
    int first, index;
    uint32_t cur;               /* master index of the song that played */
    bool ok;
    bool covers;                /* qd is the kept library queue's */
} kept;

/* Slot of queue entry 'index' as a master index, or SHUF_NONE */
static uint32_t entry_at(int index)
{
    int32_t slot = -1;
    int cur = playlist_get_current()->index, n = playlist_amount();

    if (n <= 0 || playlist_ahead_ipodui((index - cur + n) % n, &slot) < 0
        || slot < 0)
        return SHUF_NONE;
    return (uint32_t)dbq_master((uint32_t)slot);
}

/* Before the album replaces the queue */
static void keep_put(uint32_t cur)
{
    const struct playlist_info *pl = playlist_get_current();
    struct playlist_track_info info;
    struct keep_head h;
    int fd, i, from, n = playlist_amount();
    bool ok = true;

    kept.ok = kept.covers = false;
    remove(KEEP_PATH);
    if (!lib_shuffle_active())
    {
        kept.seed = (unsigned int)pl->seed;
        kept.first = pl->first_index;
        kept.index = pl->index;
        kept.cur = cur;
        kept.ok = kept.seed != 0;
        return;
    }
    if (boot_check)
        boot_resume_check();
    if (boot_check || rec.source == LIB_SHUF_SRC_NONE)
        return;
    from = MAX(pl->index - KEEP_BACK, 0);
    h.magic = 0;                        /* good once all is written */
    h.n = n - from;
    h.cur = pl->index - from;
    h.rec = rec;
    lib_shuf_rec_seal(&h.rec);
    fd = open(KEEP_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return;
    ok = write(fd, &h, sizeof(h)) == (ssize_t)sizeof(h);
    for (i = from; ok && i < n; i++)
        ok = playlist_get_track_info(NULL, i, &info) >= 0
             && fdprintf(fd, "%s\n", info.filename) > 0;
    if (ok)
    {
        h.magic = KEEP_MAGIC;
        lseek(fd, 0, SEEK_SET);
        ok = write(fd, &h, sizeof(h)) == (ssize_t)sizeof(h);
    }
    if (close(fd) < 0 || !ok)
        remove(KEEP_PATH);
    else
        kept.covers = lib_shuffle_entry(0) >= 0;
    UPDATE_TRACE("shuf: kept n=%d cur=%d ok=%d", (int)h.n, (int)h.cur, ok);
}

/* The library shuffle keep_put() wrote goes on where it was, the song
 * that plays in the place of the one that was playing then: 0, or -1
 * (nothing changed: no file, or the library is another one) */
static int keep_get(enum np_shuffle mode)
{
    struct keep_head h;
    struct lib_shuf_stamp now;
    struct lib_tracks lt;
    char line[MAX_PATH], path[MAX_PATH];
    int fd, i, rc = -1;
    bool same;

    fd = open(KEEP_PATH, O_RDONLY);
    if (fd < 0)
        return -1;
    if (read(fd, &h, sizeof(h)) != (ssize_t)sizeof(h)
        || h.magic != KEEP_MAGIC || h.n <= 0 || h.cur < 0 || h.cur >= h.n
        || h.rec.mode != mode)
        goto out;
    lt.fd = -1;
    lt.vh = -1;
    if (h.rec.source == LIB_SHUF_SRC_ALBUMS && lib_tracks_open(&lt) < 0)
        lt.rows_sum = 0;
    same = stamp_now(&now, h.rec.source == LIB_SHUF_SRC_ALBUMS
                           ? lt.rows_sum : 0)
           && lib_shuf_rec_check(&h.rec, sizeof(h.rec), &now,
                                 h.rec.queued) == LIB_SHUF_RESUME;
    lib_tracks_close(&lt);
    if (!same)
        goto out;
    strlcpy(path, audio_current_track()->path, sizeof(path));
    if (playlist_create(NULL, NULL) < 0)
        goto out;
    for (i = 0; i < h.n; i++)
    {
        if (read_line(fd, line, sizeof(line)) <= 0
            || playlist_insert_track(NULL, i == h.cur ? path : line,
                                     PLAYLIST_INSERT_LAST, false, false) < 0)
            break;
    }
    if (i <= h.cur)
        goto out;               /* the caller builds another queue */
    rec = h.rec;
    if (i < h.n)                /* cut short: the rest is not counted */
        lib_shuf_count_unqueue(&rec, (uint32_t)(h.n - i));
    rec.flags &= ~(LIB_SHUF_F_BOOK | LIB_SHUF_F_QUEUE);
    rec.queued = (uint32_t)playlist_amount();
    src_tick = playlist_get_current()->created_tick;
    src_gen = tagcache_ui_generation();
    boot_check = upgraded = false;
    ses.on = false;
    if (kept.covers && i == h.n)
        qd.amount = playlist_amount();
    else
        qd.n = 0;
    global_settings.playlist_shuffle = true;
    playlist_keep_ipodui(h.cur);
    start_fill = false;
    want_refill = true;
    rec_write();
    np_pb_ab_wake();
    rc = 0;
out:
    close(fd);
    UPDATE_TRACE("shuf: goes on rc=%d n=%d cur=%d", rc, (int)h.n, (int)h.cur);
    return rc;
}

/* A library source from here on, the song that plays its first */
static int source_around(enum np_shuffle mode)
{
    struct lib_shuffle_rec keep = rec;
    struct lib_tracks lt;
    const char *why = "song";
    uint32_t cur = playing_entry();
    char path[MAX_PATH];

    lt.fd = -1;
    lt.vh = -1;
    if (cur == SHUF_NONE)
        return -1;
    strlcpy(path, audio_current_track()->path, sizeof(path));
    if (!source_init(mode, cur, &lt, &why))
    {
        lib_tracks_close(&lt);
        rec = keep;
        UPDATE_TRACE("shuf: around fail %s", why);
        return -1;
    }
    lib_tracks_close(&lt);
    if (rec.source == LIB_SHUF_SRC_SONGS)
        (void)shuf_songs_next(&rec.it.s, false);    /* playing now */
    if (playlist_create(NULL, NULL) < 0
        || playlist_insert_track(NULL, path, PLAYLIST_INSERT_LAST,
                                 false, false) < 0)
    {
        rec.source = LIB_SHUF_SRC_NONE;
        return -1;
    }
    src_tick = playlist_get_current()->created_tick;
    qd.n = 0;
    qd_note(cur);
    rec.flags &= ~(LIB_SHUF_F_BOOK | LIB_SHUF_F_LAP | LIB_SHUF_F_QUEUE);
    memset(&rec.count, 0, sizeof(rec.count));
    lib_shuf_count_queued(&rec);
    upgraded = false;
    global_settings.playlist_shuffle = true;
    refill(LIB_SHUF_FIRST);
    playlist_keep_ipodui(0);
    start_fill = true;              /* the backfill, as after a start */
    shuf_start_tick = current_tick;
    start_track = true;             /* the song playing is the sound */
    want_refill = true;
    np_pb_ab_wake();
    return 0;
}

static int mode_done(enum np_shuffle mode)
{
    (void)mode;                 /* trace only */
    UPDATE_TRACE("shuf: mode %s ok src=%s queued=%d cur=%d",
                 lib_shuffle_mode_name(mode), src_name(), playlist_amount(),
                 playlist_get_current()->index);
    return 0;
}

static int mode_fail(enum np_shuffle mode, const char *why)
{
    (void)mode; (void)why;      /* trace only */
    UPDATE_TRACE("shuf: mode %s fail %s", lib_shuffle_mode_name(mode), why);
    return -1;
}

int lib_shuffle_set_mode(enum np_shuffle mode)
{
    rec_load();
    ses_check();                /* review L2 */
    if (ses.on)                 /* a chunked refill: its record first */
        while (refill_step(LIB_SHUF_WINDOW) == REFILL_MORE)
            ;
    if (lib_shuffle_active() && boot_check)
        boot_resume_check();
    if (mode != NP_SHUFFLE_OFF && around(LIB_SHUF_F_ALL)
        && source_around(mode) == 0)
        return mode_done(mode);     /* the library again, not its list */
    if (!lib_shuffle_active())
    {
        if (ordinary_set_mode(mode) < 0)
            return mode_fail(mode, "queue");
        rec.source = LIB_SHUF_SRC_NONE;
        rec.mode = (uint8_t)mode;
        rec.queued = (uint32_t)playlist_amount();
        rec_write();
        return mode_done(mode);
    }

    if (mode == NP_SHUFFLE_OFF)
    {
        /* all songs in library order from the one that plays: the
         * window alone would end after its 50 entries, and count them */
        uint32_t cur = playing_entry();

        if (cur != SHUF_NONE
            && lib_queue_around(LIB_AROUND_ALL, (int)cur) == 0)
        {
            around_set(LIB_SHUF_F_ALL, NP_SHUFFLE_OFF);
            return mode_done(mode);
        }
        /* no list (the library is being rebuilt): the window stays, in
         * play order; the library source ends */
        rec.source = LIB_SHUF_SRC_NONE;
        rec.mode = NP_SHUFFLE_OFF;
        global_settings.playlist_shuffle = false;
        rec_write();
        return mode_done(mode);
    }
    {
        struct mp3entry *id3 = audio_current_track();
        struct lib_tracks lt;
        const char *why = "empty";
        uint32_t cur = SHUF_NONE;
        int gone;

        lt.fd = -1;
        lt.vh = -1;
        if (id3 && id3->tagcache_idx > 0)
            cur = (uint32_t)(id3->tagcache_idx - 1);
        if (!source_init(mode, cur, &lt, &why))
        {
            lib_tracks_close(&lt);
            return mode_fail(mode, why);    /* the old source runs on */
        }
        lib_tracks_close(&lt);
        if (rec.source == LIB_SHUF_SRC_SONGS && cur != SHUF_NONE)
            (void)shuf_songs_next(&rec.it.s, false);    /* playing now */
        /* replace what is queued after the current track: one delete call
         * (under the playlist lock: the index cannot move inside it), the
         * refill, then one audio flush so the buffered next track is the
         * new source's (known item 2: a playlist_delete() per entry posted
         * a flush each and overflowed the audio queue mid-loop) */
        gone = playlist_delete_range_ipodui(NULL, -1, playlist_amount());
        /* the counter: the new order starts at the current song ("1 of
         * M"); the history keeps its numbers (0.8.1) */
        rec.flags &= ~LIB_SHUF_F_LAP;
        if (gone > 0)
            lib_shuf_count_unqueue(&rec, (uint32_t)gone);
        qd.n = 0;
        lib_shuf_count_lap_from(&rec, 1);
        src_tick = playlist_get_current()->created_tick;
        /* p090: the first batch, then the backfill from the UI pass, as
         * a start does (the song plays on, but the UI waited for the 50
         * file-name reads) */
        refill(LIB_SHUF_FIRST);     /* traces "shuf: refill ..." */
        audio_flush_and_reload_tracks();
        start_fill = true;
        shuf_start_tick = current_tick;
        start_track = true;         /* the song playing is the sound */
        want_refill = true;
        np_pb_ab_wake();
        UPDATE_TRACE("shuf: mode %s replaced=%d", lib_shuffle_mode_name(mode),
                     gone);
        (void)gone;             /* trace only */
        return mode_done(mode);
    }
}

bool lib_shuffle_album_on(void)
{
    return around(LIB_SHUF_F_ALBUM);
}

/* The ordinary queue's songs are back in order: shuffled as before, at
 * the same place? */
static bool ordinary_again(enum np_shuffle mode)
{
    struct grp_ctx g;

    if (!kept.ok || kept.index >= playlist_amount())
        return false;
    if (mode == NP_SHUFFLE_ALBUMS)
    {
        g.seed = kept.seed;
        if (!lib_queue_groups(&g.bits, &g.n)
            || playlist_reorder_ipodui(NULL, grp_reorder, &g, g.seed) < 0)
            return false;
        playlist_again_ipodui(0, kept.first, kept.index);
    }
    else
        playlist_again_ipodui(kept.seed, kept.first, kept.index);
    global_settings.playlist_shuffle = true;
    UPDATE_TRACE("shuf: queue goes on at %d of %d", kept.index,
                 playlist_amount());
    return entry_at(kept.index) == kept.cur;
}

int lib_shuffle_album(bool on)
{
    enum np_shuffle mode;
    uint32_t cur = playing_entry();
    uint8_t from;

    if (on == lib_shuffle_album_on())
        return 0;
    if (cur == SHUF_NONE)
        return -1;
    lib_shuffle_settle();           /* a refill under way: its record */
    if (on)
    {
        mode = lib_shuffle_mode();
        from = lib_shuffle_active() || around(LIB_SHUF_F_ALL)
               ? LIB_SHUF_F_FROM_LIB : 0;
        keep_put(cur);
        if (lib_queue_around(LIB_AROUND_ALBUM, (int)cur) < 0)
            return -1;
        around_set(LIB_SHUF_F_ALBUM | from, mode);
        start_fill = false;
        return 0;
    }
    mode = (enum np_shuffle)rec.mode;
    if (rec.flags & LIB_SHUF_F_FROM_LIB)
    {
        if (mode != NP_SHUFFLE_OFF
            && (keep_get(mode) == 0 || source_around(mode) == 0))
            return 0;
        if (lib_queue_around(LIB_AROUND_ALL, (int)cur) == 0)
        {
            around_set(LIB_SHUF_F_ALL, NP_SHUFFLE_OFF);
            return 0;
        }
    }
    else if (lib_queue_around(LIB_AROUND_ORIGIN, (int)cur) == 0)
    {
        around_set(0, mode);
        if (mode != NP_SHUFFLE_OFF && !ordinary_again(mode))
            ordinary_set_mode(mode);
        return 0;
    }
    /* what it was is not known (a playlist, or before a restart): the
     * album stays queued, an ordinary queue */
    around_set(0, NP_SHUFFLE_OFF);
    return 0;
}
