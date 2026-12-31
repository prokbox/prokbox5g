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
 * iPod UI shell: Playlists (Music > Playlists)
 *
 *
 * Rows: "On-The-Go" first (~, as the 7G keeps it with the user's lists),
 * then every .m3u / .m3u8 file directly under /Playlists, by name without
 * the extension, and the playlists iTunes synced (UI_PL_ITDIR, made from
 * its database by the library thread), sorted case-insensitively. The
 * directories are read once
 * when the screen opens (and again after On-The-Go's Save Playlist added
 * a file, ui_pl_changed()), into the screen's state (names packed, at
 * most PL_MAX files / PL_BYTES of names), never while scrolling.
 * Selecting a playlist replaces the current playlist with it and plays it
 * from the top; selecting On-The-Go opens its list (otglist.c).
 *
 * On-The-Go is its own store since P11 (otg.h): adding to it never
 * touches what plays (⚠️ H3).
 *
 * A row's art box is the cover of the playlist's first song, its second
 * line the number of songs. Both come from the playlist file, read once per
 * playlist, at rest, for the rows in view (pl_look()).
 *
 * State: the screen arena (P11, screen_stack.h).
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
#include "config.h"
#include <string.h>
#include <stdio.h>
#include <limits.h>
#include "string-extra.h"
#include "file.h"
#include "misc.h"               /* open_utf8, read_line */
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "lang.h"
#include "dir.h"
#include "playlist.h"
#include "logf.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/list.h"
#include "ipodui/anim.h"
#include "ipodui/screens/screens.h"
#include "ipodui/safefile.h"
#include "ipodui/itdbname.h"
#include "ipodui/sortkey.h"
#include "ipodui/library.h"
#include "ipodui/otg.h"
#include "ipodui/rowart.h"
#include "tagcache.h"

#define PL_MAX      64          /* files listed */
#define PL_BYTES    2048        /* their names */

struct playlists {
    struct ui_list list;
    int  n;                     /* files */
    short off[PL_MAX];          /* name offsets into names[], sorted */
    char names[PL_BYTES];
    struct pl_look {            /* a file's songs and cover (pl_look()) */
        uint64_t key;           /* art key of the first song, 0: none */
        short    songs;         /* -1: not read yet */
    } look[PL_MAX];
    int  gen;                   /* lib_generation() of the keys */
    long next_art_poll;         /* tick of the next art builder check */
};
/* P11 screen arena bound (screen_stack.h) */
_Static_assert(sizeof(struct playlists) <= UI_ARENA_B_PLAYLISTS, "playlists: arena bound");

static bool pl_stale;           /* ui_pl_changed(): re-read on the next
                                   full draw */

static struct playlists *state(struct ui_screen *s)
{
    return s->priv;
}

static bool is_playlist(const char *name)
{
    const char *dot = strrchr(name, '.');
    return name[0] != '.' && dot &&
           (!strcasecmp(dot, ".m3u") || !strcasecmp(dot, ".m3u8"));
}

static bool is_synced(const char *name)
{
    char c[2];
    return itdb_pl_label(name, c, sizeof(c));
}

void ui_pl_label(const char *file, char *buf, size_t len)
{
    char *dot;

    if (itdb_pl_label(file, buf, len))
        return;
    strlcpy(buf, file, len);
    dot = strrchr(buf, '.');
    if (dot)
        *dot = '\0';
}

int ui_pl_read_dir(short *off, char *names, int max, int bytes)
{
    static const char * const from[] = { UI_PL_DIR, UI_PL_ITDIR };
    static bool recovered;
    DIR *dir;
    struct dirent *e;
    int n = 0, used = 0, i, j, k;

    if (!recovered)
    {
        /* #91: a cut save was finished from its marker at boot
         * (playlist_init()); a "<name>_temp" left here is stray and goes,
         * never rolled forward (L1); once per boot, before the listing */
        recovered = true;
        safefile_recover_dir(UI_PL_DIR, "_temp", SAFEFILE_PL_INTENT);
    }
    for (k = 0; k < 2; k++)
    {
        dir = opendir(from[k]);
        if (!dir)
            continue;           /* no folder: no playlists */
        while ((e = readdir(dir)) && n < max)
        {
            struct dirinfo info = dir_get_info(dir, e);
            int len = strlen(e->d_name) + 1;

            /* the extension says which folder a name is of */
            if ((info.attribute & ATTR_DIRECTORY) || !is_playlist(e->d_name)
                || is_synced(e->d_name) != (k == 1))
                continue;
            if (used + len > bytes)
            {
                logf("ipodui: playlists: listing full");
                break;
            }
            memcpy(names + used, e->d_name, len);
            off[n++] = used;
            used += len;
        }
        closedir(dir);
    }

    /* insertion sort, letter case aside (a few dozen names) */
    for (i = 1; i < n; i++)
    {
        short x = off[i];
        for (j = i - 1; j >= 0 && ui_casefold_cmp(names + off[j],
                                                names + x) > 0; j--)
            off[j + 1] = off[j];
        off[j + 1] = x;
    }
    return n;
}

void ui_pl_changed(void)
{
    pl_stale = true;
}

bool ui_pl_play(const char *name)
{
    if (playlist_create(is_synced(name) ? UI_PL_ITDIR : UI_PL_DIR, name) < 0 || playlist_amount() <= 0)
    {
        logf("ipodui: playlists: %s empty or unreadable", name);
        return false;
    }
    playlist_start(0, 0, 0);
    ui_show_wps();
    return true;
}

static const char *pl_label(int row, void *data, char *buf, size_t len)
{
    struct playlists *p = data;

    if (row == 0)
        return str(LANG_IPODUI_ON_THE_GO);
    ui_pl_label(p->names + p->off[row - 1], buf, len);
    return buf;
}

static bool pl_chevron(int row, void *data)
{
    (void)data;
    return row == 0;            /* On-The-Go opens its list */
}

/* Counts the songs of playlist file 'name' and copies the first one's full
 * path to 'first' ("" if none). -1: unreadable. */
static int pl_scan(const char *name, char *first, size_t len)
{
    const char *dir = is_synced(name) ? UI_PL_ITDIR : UI_PL_DIR;
    char line[MAX_PATH];
    int fd, n = 0;

    first[0] = '\0';
    snprintf(line, sizeof(line), "%s/%s", dir, name);
    fd = open_utf8(line, O_RDONLY);
    if (fd < 0)
        return -1;
    while (n < SHRT_MAX && read_line(fd, line, sizeof(line)) > 0)
    {
        if (line[0] == '#' || line[0] == '\0')
            continue;
        if (n++ == 0)
            snprintf(first, len, "%s%s%s", line[0] == '/' ? "" : dir,
                     line[0] == '/' ? "" : "/", line);
    }
    close(fd);
    return n;
}

/* Reads one playlist in view that was not read yet (a small file, and the
 * song's place in the library). Returns true while there may be more. */
static bool pl_look(struct playlists *p)
{
    int i, y, h, end = p->list.top + ui_theme->list_rows_art;

    if (ui_list_gliding(&p->list) || ui_anim_active()
        || lib_state() != LIB_READY)
        return false;
    if (p->gen != lib_generation())
    {
        p->gen = lib_generation();
        for (i = 0; i < p->n; i++)
            p->look[i].songs = -1;
    }
    for (i = MAX(p->list.top, 1); i <= end && i <= p->n; i++)
    {
        struct pl_look *l = &p->look[i - 1];
        struct tagcache_search tcs;
        char first[MAX_PATH];

        if (l->songs >= 0)
            continue;
        l->key = 0;
        l->songs = MAX(pl_scan(p->names + p->off[i - 1], first,
                               sizeof(first)), 0);
        if (first[0] && tagcache_find_index(&tcs, first))
        {
            l->key = lib_track_art_key(tcs.idx_id);
            tagcache_search_finish(&tcs);
        }
        if (ui_list_row_band(&p->list, i, &y, &h))
            ui_invalidate_band(y, h);
        return true;
    }
    return false;
}

static const char *pl_sublabel(int row, void *data, char *buf, size_t len)
{
    struct playlists *p = data;
    int n = row == 0 ? otg_count() : p->look[row - 1].songs;

    if (n < 0)
        return NULL;
    if (n == 1)
        return str(LANG_IPODUI_ONE_SONG);
    snprintf(buf, len, str(LANG_IPODUI_N_SONGS), n);
    return buf;
}

static bool pl_thumb(int row, void *data, int size, bool fetch)
{
    struct playlists *p = data;

    return ui_rowart_draw(row ? p->look[row - 1].key : 0, UI_GLYPH_NOTE,
                          0, 0, size, fetch);
}

static void pl_read(struct playlists *p)
{
    int i;

    p->n = ui_pl_read_dir(p->off, p->names, PL_MAX, PL_BYTES);
    for (i = 0; i < PL_MAX; i++)
    {
        p->look[i].key = 0;
        p->look[i].songs = -1;
    }
}

static int pl_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct playlists *p = ui_screen_alloc(s, sizeof(struct playlists));
    struct viewport vp;
    struct ui_row_style st;

    if (!p)
    {
        logf("ipodui: playlists: no memory");
        return -1;
    }
    s->title = arg;
    pl_stale = false;
    pl_read(p);
    p->gen = lib_generation();

    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&p->list, &vp, p->n + 1, pl_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_art;
    st.thumb = t->art_box;
    st.text_x = t->art_text_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = pl_sublabel;
    p->list.draw_thumb = pl_thumb;
    p->list.has_chevron = pl_chevron;
    return 0;
}

static void pl_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

static void pl_draw(struct ui_screen *s, unsigned dirty)
{
    struct playlists *p = state(s);
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX];

    if (dirty & UI_DIRTY_BODY)
    {
        if (pl_stale)           /* back from On-The-Go's Save Playlist */
        {
            pl_stale = false;
            pl_read(p);
            ui_list_set_count(&p->list, p->n + 1);
        }
        ui_list_draw(&p->list, p->list.vp.y, p->list.vp.height);
    }
    else if (dirty & UI_DIRTY_BAND)
    {
        int i, n = ui_dirty_bands(y, h);
        for (i = 0; i < n; i++)
            ui_list_draw(&p->list, y[i], h[i]);
    }
}

static int pl_tick(struct ui_screen *s)
{
    struct playlists *p = state(s);
    int wait = ui_list_tick(&p->list);  /* the art fill may yield: pinned */

    if (wait == UI_TICK_ANIM)
        return wait;
    if (pl_look(p))
        return 1;                       /* the next one: the next pass */
    /* the art builder made progress: a glyph's row may have art now */
    if (!TIME_BEFORE(current_tick, p->next_art_poll))
    {
        p->next_art_poll = current_tick + HZ;
        if (ui_rowart_poll())
            ui_invalidate_band(p->list.vp.y, p->list.vp.height);
    }
    return wait;
}

static enum ui_result pl_input(struct ui_screen *s, const struct ui_input *in)
{
    struct playlists *p = state(s);
    char name[MAX_PATH];
    int y[2], h[2], i, n;

    switch (in->key)
    {
        case UI_KEY_WHEEL:
            n = ui_list_move(&p->list, in->wheel_steps, y, h);
            for (i = 0; i < n; i++)
                ui_invalidate_band(y[i], h[i]);
            return UI_HANDLED;

        case UI_KEY_SELECT:
            /* a hold does nothing here: a playlist file has no "Add to
             * On-The-Go" until the store can take a file (otg.h) */
            if (!in->release || in->long_press)
                return UI_HANDLED;
            if (p->list.selected == 0)
                ui_push(&ui_otg_screen, str(LANG_IPODUI_ON_THE_GO));
            else
            {
                /* copy out: playing allocates and yields */
                strlcpy(name, p->names + p->off[p->list.selected - 1],
                        sizeof(name));
                ui_pl_play(name);
            }
            return UI_HANDLED;

        default:
            return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_playlists_screen = {
    .name    = "playlists",
    .enter   = pl_enter,
    .leave   = pl_leave,
    .draw    = pl_draw,
    .input   = pl_input,
    .timeout = NULL,
    .tick    = pl_tick,
};
