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
 * iPod UI shell: video screen (Phase 14a)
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

/* The video screen (docs/phase14a-brief.md 3.7; the player's rules are
 * docs/research/bcm2722/shell-contract.md 1-2). Compiled only with
 * HAVE_BCMFW_VIDEO (apps/SOURCES).
 *
 * Start: vplayer_start(path) FIRST (its core_alloc would shrink the audio
 * buffer if taken after), then the audio as a one-item video queue at the
 * file's own resume position (playlist_play_video_ipodui(), #154), then
 * this screen.
 *
 * Audio only (#154, owner 2026-11-06): Play, the resume point and Now
 * Playing are only ever audio. The video queue leaves the audio queue's
 * control file and spot alone, and every way off this screen (MENU, hold
 * MENU, the end, a failure, another screen pushed over it) ends the
 * session: picture and sound stop together, never playing on behind the
 * menus, and PLAY then resumes the music where it stopped. A video starts
 * and resumes only from the Videos lists, at its own database spot.
 *
 * Failure (owner, 2026-10-13, overriding CLAUDE.md rule 1's "logged, not
 * shown" for this case): a video that can't play fails entirely. The
 * audio stops (or never starts), the queue's resume point is dropped so
 * no Now Playing row points at it, and this screen turns into the light
 * prompt of New Software and Reset Settings (setwidgets.h) with one of
 * four messages and a single OK; SELECT or MENU goes back to the list.
 * The raw reason is logged ("failed why=%d", or the open probe's code).
 * A refusal at vplayer_start() is classified by vplayer_info()'s open_why
 * (dev32) where the player has one, and by a cold probe of the file's
 * boxes and avcC (verr_probe()) for the stream's own faults. A start
 * that never gets going is a failure too (#340): no PLAY within
 * START_GRACE, the player's own no-audio grace (BVP_E_NOAUDIO), or the
 * sound running out with no picture ever shown after a decode error.
 *
 * While the picture plays this screen draws nothing, pushes nothing, takes
 * no boost and reads no disk: the BCM owns the panel, the LCD driver's
 * pushes are suspended and the player sets the backlight itself. The tick
 * (every HZ/10) only polls vplayer_info() and the audio status.
 *
 *   PLAY          audio_pause() / audio_resume(); the player follows. A
 *                 pause writes the file's spot (spot_tick(), #154), so
 *                 it survives any power-off.
 *   strip         slides up from the bottom when the first picture comes,
 *                 on PLAY, a chapter tap, a held NEXT/PREV and a finger
 *                 set on the wheel (the driver's touch count, polled by
 *                 the tick); a turn then takes it for the volume (owner,
 *                 2026-10-15). Its times follow once a second.
 *   wheel         volume (np_pb_volume_step), with the volume bar in the
 *                 strip, playing or paused (2 s after the last turn).
 *   SELECT        the bottom-strip overlay (progress, elapsed,
 *                 remaining); a second SELECT puts the wheel
 *                 on the scrubber, a third gives it back to the volume.
 *                 Playing, it fades 4 s after the last key (the 7G's
 *                 overlay); paused, it stays.
 *   PREV / NEXT   the chapter before / after through playback's table
 *                 (ab_chapter_skip_target); no chapters: PREV restarts,
 *                 NEXT ends the video. Held: rw / ff on the shell's curve
 *                 (ui_seek_span_ms), the strip's diamond running; the
 *                 release lands it.
 *   MENU          video_end(): the player and the sound stop (the file's
 *                 spot is kept by the track-finish handler), back to the
 *                 list.
 *   Hold          (#184, owner 2026-11-07) locks the keys, never the
 *                 picture: the screen stays lit (backlight_hold_lit() for
 *                 the session), no Hold face comes over it (unlit.c), the
 *                 video plays on and the lock shows in the strip for a
 *                 moment, again at any key that still arrives (the wheel
 *                 and buttons are dead on the unit; the simulator's
 *                 scripted keys and an accessory's are not). With Hold on
 *                 the video's end is the end: its queue never wraps
 *                 (playlist.c get_next_index()), back to the list with
 *                 the spot reset as for any finished video.
 *
 * The overlay: while the video owns the panel, lcd_update() reaches
 * nothing, so the strip is drawn into the frame and handed to the image
 * with vplayer_overlay(), which keeps it over every picture until it is
 * taken away (w 0); the picture underneath comes back by itself. State is the small static below;
 * nothing is allocated after the audio starts. */

/* not ownable (file): a full-screen page or takeover; the drift panel was settled on the way in (ui_panel_hide(), or the takeover's own ui_fb_settle()), and a full lcd_update() releases it (bcmjob_owned_hook) */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "lcd.h"
#include "font.h"
#include "file.h"
#include "lang.h"
#include "settings.h"
#include "sound.h"
#include "audio.h"
#include "playback.h"
#include "playlist.h"
#include "metadata.h"
#include "tagcache.h"
#include "chapters.h"
#include "audiobook.h"
#include "video/vplayer.h"
#include "video/vpcore.h"
#include "../../../bcmfw/hostproto.h"
#include "ipodui/uilog.h"
#include "ipodui/anim.h"
#include "ipodui/theme.h"
#include "ipodui/paint.h"
#include "ipodui/header.h"
#include "ipodui/ipodui.h"
#include "ipodui/np_scrub.h"
#include "ipodui/preview.h"     /* ui_fb_settle */
#include "ipodui/np_draw.h"
#include "ipodui/np_playback.h"
#include "ipodui/screens/nowplaying.h"
#include "ipodui/screens/setwidgets.h"
#include "ipodui/screens/video.h"
#include "ipodui/unlit_core.h"     /* the padlock (#184) */
#include "backlight.h"
#include "ata.h"            /* ata_disk_isssd(): the #340 grace */

/* the overlay strip, full width at the bottom */
#define STRIP_H     44
#define STRIP_Y     (LCD_HEIGHT - STRIP_H)
#define BAR_X       56
#define BAR_W       (LCD_WIDTH - 2 * BAR_X)
#define BAR_H       8
#define BAR_Y       (STRIP_Y + 18)
#define GROUND      32          /* the strip's greys, 0..255 */
#define GROUND_EDGE 80

#define VOL_SHOW    (2 * HZ)    /* the volume bar's life after a click */
#define OV_SHOW     (4 * HZ)    /* playing: the overlay's life after a key */
/* The audio may not report PLAY at once: how long it may take before the
 * video has failed (#340). Storage-aware tuning (docs/storage-choices.md,
 * one build): 4 s on flash, 10 s on a rotating drive (spin-up). What the
 * user sees is the same; only the wait before the error page differs. */
#define START_GRACE_SOLID   (4 * HZ)
#define START_GRACE_DISK    (10 * HZ)
#define START_GRACE (ata_disk_isssd() ? START_GRACE_SOLID : START_GRACE_DISK)
#define SCRUB_REST  (HZ / 6)    /* the wheel at rest: seek */
#define SLIDE_MS    220         /* the strip slides up / down this long */
#define LOCK_SHOW   (3 * HZ / 2)  /* Hold: the lock's life (#184) */

static const struct ui_screen_ops video_ops;
static void video_end(void);

enum strip { ST_NONE, ST_VOLUME, ST_OVERLAY, ST_SCRUB, ST_LOCK };

static struct {
    bool owned;                 /* vplayer_start() succeeded, not yet stopped */
    bool seen_play;             /* the audio reported PLAY once */
    bool paused;                /* the paused flag the strip is for */
    unsigned char strip;        /* enum strip */
    bool seek_due;              /* scrubbed, seek when the wheel rests */
    long start;                 /* current_tick at start */
    long vol_until;             /* ST_VOLUME hides (the player redraws) */
    long ov_until;              /* playing: ST_OVERLAY/ST_SCRUB hide */
    long seek_at;               /* the last scrub click */
    unsigned long scrub_ms;     /* scrubber position */
    unsigned char err;          /* enum verr: the failure prompt shows */
    unsigned int touches;       /* button_wheel_touches() last seen */
    bool shown_start;           /* the strip came up with the first picture */
    bool slide_up;              /* the next strip up slides in */
    signed char hold_dir;       /* held NEXT / PREV: +1 / -1, 0 none */
    long hold_start;            /* tick of the hold */
    unsigned long hold_from;    /* elapsed ms at the hold */
    long shown_sec;             /* the second the strip's times show */
    int shown_px;               /* the bar's fill the strip shows */
    bool spot_kept;             /* this pause's spot is written (#154) */
    long spot_at;               /* paused: the spot is written after this */
    long lock_until;            /* ST_LOCK hides (#184) */
#ifdef SIMULATOR
    short sim_fail;             /* tests: a fail_why to fake, 0 none */
    bool sim_never;             /* tests: the audio never starts */
    long sim_audio_at;          /* tests: the audio starts then, 0 done */
#endif
} vs;

#ifdef SIMULATOR
static char sim_path[MAX_PATH]; /* tests: the late audio's file, */
static unsigned long sim_at[2]; /* its elapsed and offset */
#endif

/* Where the video is, or is on its way to */
static unsigned long pos_ms(void)
{
    unsigned long ms;

    return vplayer_seek_pending(&ms) ? ms : np_pb_elapsed_ms();
}

/* -- the failure prompt (cold) -------------------------------------------- */

enum verr { VE_NONE, VE_FORMAT, VE_LARGE, VE_DAMAGED, VE_OTHER, VE_CHECK,
            VE_PROTECTED, VE_COUNT };

static const short verr_lang[VE_COUNT][2] = {
    [VE_FORMAT]  = { LANG_IPODUI_VIDEO_ERR_FORMAT_HEAD,
                     LANG_IPODUI_VIDEO_ERR_FORMAT_BODY },
    [VE_LARGE]   = { LANG_IPODUI_VIDEO_ERR_LARGE_HEAD,
                     LANG_IPODUI_VIDEO_ERR_LARGE_BODY },
    [VE_DAMAGED] = { LANG_IPODUI_VIDEO_ERR_DAMAGED_HEAD,
                     LANG_IPODUI_VIDEO_ERR_DAMAGED_BODY },
    [VE_OTHER]   = { LANG_IPODUI_VIDEO_ERR_OTHER_HEAD,
                     LANG_IPODUI_VIDEO_ERR_OTHER_BODY },
    /* the unit's first-use check passed at no clock (vcheck.h): the
       report carries the reason (owner, 2026-10-26) */
    [VE_CHECK]   = { LANG_IPODUI_VIDEO_ERR_CHECK_HEAD,
                     LANG_IPODUI_VIDEO_ERR_CHECK_BODY },
    /* #286: a greyed row only (the index read it as copy-protected); the
       song page's words */
    [VE_PROTECTED] = { LANG_IPODUI_NOPLAY_PROTECTED,
                       LANG_IPODUI_NOPLAY_PROTECTED_BODY },
};
static const char *const verr_name[VE_COUNT] = {
    "none", "format", "large", "damaged", "other", "check", "protected"
};
static const short verr_ok[1] = { LANG_IPODUI_OK };

/* The player's fail_why (a BVP_E_* from bcmvp.h, < 0, or the image's
 * HP_E_* status) as one of the four messages */
static int verr_of(int why)
{
    switch (why)
    {
        case HP_E_UNSUPPORTED:          /* codec, profile, size or mode */
            return VE_FORMAT;
        case HP_E_NOMEM:
        case HP_E_TOOBIG:
            return VE_LARGE;
        case HP_E_FIFO:
        case HP_E_CORRUPT:
            return VE_DAMAGED;
#ifdef BVP_E_STILL
        case BVP_E_STILL:               /* dev33: no picture after 3
                                         * restarts: not the format */
            return VE_OTHER;
#endif
#ifdef BVP_E_CHECK
        case BVP_E_CHECK:               /* the first-use check failed */
            return VE_CHECK;
#endif
#ifdef BVP_E_NOAUDIO
        case BVP_E_NOAUDIO:             /* #340: the audio never reached
                                         * the file: it didn't start */
            return VE_OTHER;
#endif
        default:                        /* port, timeout, protocol, ... */
            return VE_OTHER;
    }
}

static long probe_read(void *ctx, uint64_t off, void *buf, unsigned long len)
{
    int fd = *(int *)ctx;

    if (lseek(fd, (off_t)off, SEEK_SET) != (off_t)off)
        return -1;
    return read(fd, buf, len);
}

/* vplayer_start() refused path and says only false: what it would have
 * met, from the same checks (mp4_open(), vpcore.c load_params()). A few
 * small box reads, once, on the failure path; nothing is kept. *rc gets
 * the demuxer's code (logged). */
static int verr_probe(const char *path, int *rc)
{
    struct mp4_io io;
    struct mp4_movie m;
    uint8_t head[5];            /* avcC: version, profile, constraints, .. */
    int fd = open(path, O_RDONLY), e;

    *rc = 0;
    if (fd < 0)
        return VE_OTHER;
    io.read_at = probe_read;
    io.ctx = &fd;
    io.size = (uint64_t)ffilesize(fd);
    *rc = mp4_open(&m, &io);
    if (*rc == MP4_E_FRAGMENTED || *rc == MP4_E_NO_AVC
        || *rc == MP4_E_EMPTY_EDIT)
        e = VE_FORMAT;
    else if (*rc == MP4_E_SPACE)
        e = VE_OTHER;
    else if (*rc < 0 || !m.avcc.end
             || probe_read(&fd, m.avcc.pos, head, 5) != 5)
        e = VE_DAMAGED;                 /* broken boxes, short file */
    else if ((head[4] & 3) != 3 || !vpc_baseline_ok(head[1], head[2]))
        e = VE_FORMAT;                  /* not H.264 Baseline */
    else
        e = VE_OTHER;                   /* no image, no memory, ... */
    close(fd);
    return e;
}

/* vplayer_start() returned false: its reason (vplayer_info()'s open_why,
 * dev32) where the player has one, the probe for the rest. An index or
 * table refusal is probed: a stream that isn't H.264 Baseline (High
 * profile, fragmented, no AVC track) says "format", anything else
 * "damaged". *why gets open_why (0: none), *rc the code logged. */
static int verr_open(const char *path, int *rc, int *why)
{
#ifdef VPLAYER_OPEN_FILE
    struct vplayer_info vi;

    vplayer_info(&vi);
    *why = vi.open_why;
    *rc = vi.open_err;
    switch (vi.open_why)
    {
        case VPLAYER_OPEN_FILE:
            return VE_DAMAGED;
        case VPLAYER_OPEN_MEMORY:
            return VE_LARGE;
        case VPLAYER_OPEN_IMAGE:
            return VE_OTHER;
        case VPLAYER_OPEN_INDEX:
        case VPLAYER_OPEN_DAMAGED:
        {
            int prc;

            if (verr_probe(path, &prc) == VE_FORMAT)
                return VE_FORMAT;
            if (!*rc)
                *rc = prc;
            return VE_DAMAGED;
        }
        default:
            break;
    }
#else
    *why = 0;
#endif
    return verr_probe(path, rc);
}

static void verr_page(struct ui_screen *s)
{
    s->title = str(LANG_IPODUI_VIDEO_ERR_TITLE);
    s->header_w = 0;                    /* the light header, full width */
    vs.strip = ST_NONE;
    UPDATE_TRACE("video error page=%s audio=%d", verr_name[vs.err],
                 audio_status());
}

/* From the tick: the playing video failed. Everything stops, the queue
 * is forgotten, and this screen becomes the prompt (a push slide). */
static void verr_show(struct ui_screen *s, int e)
{
    video_end();        /* stopped: no Now Playing row for it, and the
                           audio queue's spot stays (#154) */
    vs.err = e;
    verr_page(s);
    ui_restage();
}

/* -- the first-use check (cold) ------------------------------------------ */

#define PREP_FG LCD_RGBPACK(235, 235, 240)  /* its text (also the tests') */

/* The start's own frame, on the video's black: "Preparing Video..." in the
 * list font, centred, while a file's index is built (its first play: 10 to
 * 20 s for a film); nothing but the black for the video chip's check
 * (vplayer.h vplayer_check_due(), about a second), whose sessions each
 * clear the panel: a text there blinked. */
static void preparing_draw(bool text, bool due)
{
    const char *s = str(LANG_IPODUI_VIDEO_PREPARING);
    int w = 0, h = 0;

    ui_fb_settle(0, 0, LCD_WIDTH, LCD_HEIGHT);  /* P19 screen truth */
    lcd_set_viewport(NULL);
    lcd_set_background(LCD_BLACK);
    lcd_clear_display();
    if (text)
    {
        lcd_setfont(ui_theme->font_ui);
        lcd_set_drawmode(DRMODE_FG);
        lcd_set_foreground(PREP_FG);
        font_getstringsize((const unsigned char *)s, &w, &h,
                           ui_theme->font_ui);
        lcd_putsxy((LCD_WIDTH - w) / 2, (LCD_HEIGHT - h) / 2, s);
        lcd_set_drawmode(DRMODE_SOLID);
    }
    lcd_update();
    (void)due;                              /* the trace only */
    UPDATE_TRACE("video preparing due=%d text=%d", due, text);
}

/* -- the strip ------------------------------------------------ */

static void strip_dirty(void)
{
    ui_invalidate_band(STRIP_Y, STRIP_H);
}

static void put_text(int x, int y_base, int align, const char *s)
{
    int w = 0, h = 0;

    font_getstringsize((const unsigned char *)s, &w, &h, ui_theme->font_title);
    lcd_putsxy(align < 0 ? x - w : x, y_base - h, s);
}

/* The strip's ground: one grey under a lit edge.  The panel has only six
 * greys between the ends a gradient would have here, and they showed as
 * stripes, dithered 2 x 2 too (a 5.5G, 2026-12-30). */
static void draw_ground(void)
{
    lcd_set_foreground(LCD_RGBPACK(GROUND, GROUND, GROUND));
    lcd_fillrect(0, STRIP_Y, LCD_WIDTH, STRIP_H);
    lcd_set_foreground(LCD_RGBPACK(GROUND_EDGE, GROUND_EDGE, GROUND_EDGE));
    lcd_hline(0, LCD_WIDTH - 1, STRIP_Y);
}

/* Now Playing's materials for a dark ground: a recessed track in a frame,
 * the fill a blue gel with its light on top.  No chapter ticks: a film has
 * dozens (40 in one), which cut the bar into pieces */
static void draw_bar(int fill_px)
{
    static const uint8_t gel[BAR_H][3] = {
        { 176, 208, 255 }, { 144, 188, 252 }, { 120, 170, 246 },
        { 96, 150, 238 }, { 48, 108, 212 }, { 48, 106, 208 },
        { 64, 124, 220 }, { 92, 150, 236 },
    };
    static const uint8_t groove[BAR_H] = { 24, 32, 40, 48, 56, 56, 64, 72 };
    int i;

    lcd_set_foreground(LCD_RGBPACK(8, 8, 8));               /* the frame */
    lcd_drawrect(BAR_X - 1, BAR_Y - 1, BAR_W + 2, BAR_H + 2);
    lcd_set_foreground(LCD_RGBPACK(80, 80, 80));            /* its lit lip */
    lcd_hline(BAR_X - 1, BAR_X + BAR_W, BAR_Y + BAR_H + 1);
    for (i = 0; i < BAR_H; i++)
    {
        if (fill_px > 0)
        {
            lcd_set_foreground(LCD_RGBPACK(gel[i][0], gel[i][1],
                                           gel[i][2]));
            lcd_hline(BAR_X, BAR_X + fill_px - 1, BAR_Y + i);
        }
        if (fill_px < BAR_W)
        {
            lcd_set_foreground(LCD_RGBPACK(groove[i], groove[i],
                                           groove[i]));
            lcd_hline(BAR_X + MAX(fill_px, 0), BAR_X + BAR_W - 1, BAR_Y + i);
        }
    }
}

/* an npglyphs glyph into the frame, centred on the bar's middle row */
static void put_glyph(enum np_glyph_id id, int x, int align, np_px fg,
                      np_px edge)
{
    struct np_canvas cv;
    int w, h;

    cv.px = FBADDR(0, 0);
    cv.stride = (int)(FBADDR(0, 1) - FBADDR(0, 0));
    cv.w = LCD_WIDTH;
    cv.h = LCD_HEIGHT;
    np_glyph_size(id, &w, &h);
    np_glyph_draw(&cv, id, align < 0 ? x - w : align == 0 ? x - w / 2 : x,
                  BAR_Y + (BAR_H - h) / 2, NULL, fg, edge);
}

/* the unlit face's padlock (dark on paper there), light on the strip */
static void lock_fill(void *ctx, int x, int y, int w, int h, int g)
{
    int c = 255 - g < 235 ? 255 - g : 235;

    (void)ctx;
    lcd_set_foreground(LCD_RGBPACK(c, c, c + (c > 230 ? 5 : 0)));
    lcd_fillrect(x, y, w, h);
}

static void draw_strip_pixels(void)
{
    struct mp3entry *id3 = audio_current_track();
    unsigned long length = id3 ? id3->length : 0;
    unsigned long pos = vs.strip == ST_SCRUB ? vs.scrub_ms
                                             : pos_ms();
    char buf[16];
    int px;

    lcd_set_viewport(NULL);
    draw_ground();
    lcd_setfont(ui_theme->font_title);
    lcd_set_drawmode(DRMODE_FG);
    lcd_set_foreground(LCD_RGBPACK(235, 235, 240));
    if (vs.strip == ST_LOCK)
    {
        int w = unlit_glyph_w(UNLIT_G_LOCK);

        unlit_paint_glyph(UNLIT_G_LOCK, (LCD_WIDTH - w) / 2, STRIP_Y + 4,
                          lock_fill, NULL);
        return;
    }
    if (vs.strip == ST_VOLUME)
    {
        /* the speakers either side say it is the volume (the 7G's) */
        np_px fg = LCD_RGBPACK(235, 235, 240);

        draw_bar(np_pb_volume_pct() * BAR_W / 100);
        put_glyph(NPG_SPEAKER, BAR_X - 8, -1, fg, fg);
        put_glyph(NPG_SPEAKER_WAVES, BAR_X + BAR_W + 6, 1, fg, fg);
        return;
    }
    pos = MIN(pos, length ? length : pos);
    vs.shown_sec = (long)(pos / 1000);
    px = length ? (int)((uint64_t)pos * BAR_W / length) : 0;
    vs.shown_px = px;
    draw_bar(px);
    if (vs.strip == ST_SCRUB)           /* the scrubber's diamond */
        put_glyph(NPG_DIAMOND, BAR_X + px, 0, LCD_RGBPACK(235, 235, 240),
                  LCD_RGBPACK(0x14, 0x44, 0x96));
    lcd_set_foreground(LCD_RGBPACK(235, 235, 240));
    np_fmt_time(buf, pos, false);
    put_text(BAR_X - 6, BAR_Y + BAR_H + 2, -1, buf);
    np_fmt_time(buf, length > pos ? length - pos : 0, true);
    put_text(BAR_X + BAR_W + 6, BAR_Y + BAR_H + 2, 1, buf);
}

/* The strip into the frame, then up over the video */
static void draw_strip(void)
{
    draw_strip_pixels();
    if (vs.owned
        && vplayer_overlay_slide(0, STRIP_Y, LCD_WIDTH, STRIP_H,
                                 vs.slide_up ? HP_OVL_SLIDE_UP | SLIDE_MS
                                             : 0) < 0)
        ui_log("video", "overlay up failed");
    vs.slide_up = false;
}

/* The strip slides up from the bottom when it comes and down when it goes
 * (owner, 2026-10-15), by the image's own clock (HP_OVL_SLIDE_*): the
 * band's pixels go over once, the image steps it smoothly and puts the
 * picture back under the rows it leaves, playing or paused, at no cost
 * here. An image without slides shows and hides it at once. */
static void strip_show(int st)
{
    if (vs.strip == ST_NONE)
        vs.slide_up = true;
    vs.strip = st;
    strip_dirty();
}

static bool strip_up(void)
{
    return vs.strip != ST_NONE;
}

/* -- control ------------------------------------------------------------ */

static void video_end(void)
{
    if (vs.owned)
    {
        /* #168: while the picture played the shell never repainted its
         * frame (the chip owns the panel), so it still holds what was
         * there at the start: "Preparing Video..." after a first-use
         * check, the dark header, the strip. The stop hands the panel
         * back with a full update of that frame, and the pop's slide
         * reads its outgoing rect from it: both must find the video's
         * black. Drawn before the stop, pushed by nothing here. */
        ui_fb_settle(0, 0, LCD_WIDTH, LCD_HEIGHT);  /* P19 screen truth */
        lcd_set_viewport(NULL);
        lcd_set_background(LCD_BLACK);
        lcd_clear_display();
        vs.strip = ST_NONE;
        vplayer_stop();
        backlight_hold_lit(false);  /* Hold's own rule again (#184) */
    }
    playlist_end_video_ipodui();    /* its sound stops with it (#154) */
    vs.owned = false;               /* after: no Now Playing row for it */
    if (vs.strip != ST_NONE)
    {
        /* the strip lives in the shell's own frame too (the image only
         * showed it): wiped once the player is gone, so the way back to
         * the list never carries a stale bar (owner, 2026-10-15: "the
         * visuals disappear, but the overlay sticks around") */
        lcd_set_viewport(NULL);
        lcd_set_background(LCD_BLACK);
        lcd_set_drawmode(DRMODE_SOLID | DRMODE_INVERSEVID);
        lcd_fillrect(0, STRIP_Y, LCD_WIDTH, STRIP_H);
        lcd_set_drawmode(DRMODE_SOLID);
        vs.strip = ST_NONE;
    }
}

bool ui_video_session(void)
{
    return vs.owned;
}

/* The user's seek (the audio's PCM already paused): the picture there goes
 * up and stands until the video behind it is ready, then the sound starts
 * with it (vplayer.h). No player any more: the audio alone. */
static void land(unsigned long ms)
{
    if (!vplayer_seek_hold(ms))
        audio_ff_rewind((long)ms);
}

/* Chapter skip over playback's table. 1: done; 0: nothing to skip to (no
 * table, or NEXT from the last chapter) */
static int chapter_skip(int dir)
{
    struct mp3entry *id3 = audio_current_track();
    struct audiobook_chapters *ab = id3 ? id3->audiobook : NULL;
    uint32_t seq = np_pb_seq();
    unsigned long ms;
    int c;

    if (!ab || ab->chapter_count <= 0 || (seq & 1))
        return 0;
    c = ab_chapter_skip_target(ab, dir, pos_ms());
    if (c < 0)
        return 0;
    ms = ab_ch_start(ab, c);
    if (np_pb_seq() != seq)
        return 0;                       /* playback rewrote the table */
    audio_pre_ff_rewind();
    land(ms);
    return 1;
}

/* #154 (owner, 2026-11-06): a paused video keeps its place through any
 * power-off (idle, sleep timer, low battery, a reboot) and the battery
 * dying, with no shutdown path at all. Half a second into a pause (PLAY,
 * or any other pause: a quick toggle writes nothing), its spot is written
 * once: one journal append, forced (the drive is usually still awake
 * from the picture's reads; on a hard disk it may spin up). A seek while paused owes it again. Playing, nothing is written;
 * every stop writes the spot through the track-finish event as before. */
static void spot_owe(void)
{
    vs.spot_kept = false;
    vs.spot_at = 0;
}

static void spot_tick(void)
{
    unsigned long at;

    if (!vs.paused)
    {
        spot_owe();
        return;
    }
    if (vs.spot_kept || vs.hold_dir || vs.seek_due
        || vplayer_seek_pending(&at))
        return;
    if (!vs.spot_at)
        vs.spot_at = current_tick + HZ / 2;
    else if (TIME_AFTER(current_tick, vs.spot_at))
    {
        struct mp3entry *id3 = audio_current_track();
        bool ok = tagcache_ui_save_spot(id3);

        vs.spot_kept = true;    /* once: under 3 s, nothing to keep */
        UPDATE_TRACE("video paused: spot %lu ms kept=%d",
                     id3 ? (unsigned long)id3->elapsed : 0UL, (int)ok);
    }
}

static void skip_key(int dir)
{
    spot_owe();
    if (chapter_skip(dir))
        return;
    if (dir < 0)
    {
        audio_pre_ff_rewind();
        land(0);                        /* no chapters: restart */
    }
    else
    {
        /* the end: audio_next() does nothing on the last track, so run
         * the audio out. The finish handler then marks it played (a
         * natural end resets the resume point) and the tick leaves. */
        struct mp3entry *id3 = audio_current_track();
        unsigned long end = id3 && id3->length > 300 ? id3->length - 300 : 0;

        audio_pre_ff_rewind();
        audio_ff_rewind(end);
        vplayer_seek(end);
    }
}

/* hides the strip: the image puts the picture back */
static void strip_hide(void)
{
    vs.seek_due = false;
    if (vs.owned && vs.strip != ST_NONE)
        vplayer_overlay_slide(0, STRIP_Y, LCD_WIDTH, STRIP_H,
                              HP_OVL_SLIDE_DOWN | SLIDE_MS);
    vs.strip = ST_NONE;
    vs.slide_up = false;
}

/* #184: the lock, for a moment */
static void lock_show(void)
{
    vs.lock_until = current_tick + LOCK_SHOW;
    if (vs.strip != ST_LOCK)
        strip_show(ST_LOCK);
}

/* a held NEXT / PREV: the audio waits (audio_pre_ff_rewind(), as the
 * shell's hold does) while the strip's diamond runs along the bar on the
 * shell's curve; the release lands it (owner, 2026-10-15) */
static unsigned long hold_pos(void)
{
    struct mp3entry *id3 = audio_current_track();
    unsigned long len = id3 ? id3->length : 0;
    unsigned long d = ui_seek_span_ms(current_tick - vs.hold_start);

    if (vs.hold_dir > 0)
    {
        unsigned long end = len > 1000 ? len - 1000 : 0;
        return MIN(vs.hold_from + d, end);
    }
    return vs.hold_from > d ? vs.hold_from - d : 0;
}

static void hold_land(void)
{
    unsigned long pos = hold_pos();

    UPDATE_TRACE("video hold %s to %lu ms", vs.hold_dir > 0 ? "fwd" : "back",
                 pos);
    vs.hold_dir = 0;
    spot_owe();
    land(pos);
    vs.ov_until = current_tick + OV_SHOW;
    strip_show(ST_OVERLAY);
}

static void scrub_apply(void)
{
    vs.seek_due = false;
    spot_owe();
    if (np_pb_seek_pause(vs.scrub_ms, np_pb_seq()))
        land(vs.scrub_ms);
}

/* #262: what a Hold change asks of playback, logged with its time in ms
 * (a bench log ties a stall to the switch). What playback buffered after
 * this video was picked under the old rule (the wrap of Repeat One /
 * All): fetched again under the new one (playlist.c get_next_index()).
 * The refetch copies the wrap's tags from the buffered file (playback.c
 * audio_load_track()), so nothing reads the file under the lock the
 * video thread polls. Also the bench row holdv's call (devbench_fix.c) */
void ui_video_hold_queue(bool on)
{
    bool flush = global_settings.repeat_mode != REPEAT_OFF;

    ui_log("video", "hold %s t=%lu ms flush=%d", on ? "on" : "off",
           (unsigned long)(current_tick * (1000 / HZ)), (int)flush);
    if (flush)
        audio_flush_and_reload_tracks();
}

void ui_video_hold_changed(bool on)
{
    if (!vs.owned || vs.err)
        return;
    UPDATE_TRACE("video hold %s", on ? "on: lit, keys locked" : "off");
    if (vs.hold_dir)
        hold_land();                    /* its release won't come */
    ui_video_hold_queue(on);
    if (on)
        lock_show();
    else if (vs.strip == ST_LOCK)
        strip_hide();
}

/* -- start --------------------------------------------------------------- */

/* tc_idx is the 0-based tagcache master index (lib_id()), -1 if unknown;
 * NOT the 1-based id3->tagcache_idx / hold-menu value. */
void ui_video_play(const char *path, int tc_idx)
{
    unsigned long elapsed = 0, offset = 0;
    bool ok;

    if (!path || !path[0])
        return;
    if (vs.owned)
        video_end();
    if (tc_idx >= 0 && global_settings.ipodui_video_start == 0)
    {
        long e = tagcache_ui_numeric(tc_idx, tag_lastelapsed);
        long o = tagcache_ui_numeric(tc_idx, tag_lastoffset);

        elapsed = e > 0 ? (unsigned long)e : 0;
        offset = (e > 0 && o > 0) ? (unsigned long)o : 0;
        UPDATE_TRACE("video resume idx=%d e=%ld o=%ld", tc_idx, e, o);
    }
    /* the player's block and its index build must not run under other
     * audio (a core_alloc while playing shrinks the buffer: a gap, a
     * restart and disk reads in the middle of a song); the stop keeps that
     * track's resume point (the track-finish handler) */
    if (audio_status())
        audio_stop();
    {
        bool due = vplayer_check_due(), text = vplayer_index_due(path);

        if (due || text)
            preparing_draw(text, due);      /* both run in the start */
    }
    vplayer_start_at(elapsed);
    ok = vplayer_start(path);               /* first: contract 1 */
    memset(&vs, 0, sizeof(vs));
    if (!ok)
    {
        int rc, why;

        audio_buffer_regrow();              /* what the refused block took */
        vs.err = verr_open(path, &rc, &why);
        ui_log("video", "failed why=open%d rc=%d err=%s", why, rc,
               verr_name[vs.err]);
        if (ui_push(&video_ops, NULL) < 0)  /* the prompt; nothing plays */
            vs.err = VE_NONE;
        return;
    }
    vs.owned = true;
    if (elapsed && vplayer_started_at() != elapsed)
    {
        /* sound and picture start together: at the key before the place,
         * when the pictures from it on would take seconds to decode */
        elapsed = vplayer_started_at();
        offset = 0;
        UPDATE_TRACE("video resume at the key, %lu ms", elapsed);
    }
    backlight_hold_lit(true);               /* #184: Hold never darkens it */
#ifdef SIMULATOR
    /* tests (ipodui-340-vstart): /.rockbox/.sim_vaudio_late starts the
     * audio 2 s after the player (b12: a busy disk), .sim_vaudio_never
     * not at all (the tick starts the late one) */
    vs.sim_never = file_exists(ROCKBOX_DIR "/.sim_vaudio_never");
    if (!vs.sim_never && (file_exists(ROCKBOX_DIR "/.sim_vaudio_late") ||
                          file_exists(ROCKBOX_DIR "/.sim_vaudio_late7")))
    {
        snprintf(sim_path, sizeof(sim_path), "%s", path);
        sim_at[0] = elapsed;
        sim_at[1] = offset;
        /* .sim_vaudio_late7: 7 s, between flash's and a drive's grace */
        vs.sim_audio_at = current_tick +
            (file_exists(ROCKBOX_DIR "/.sim_vaudio_late7") ? 7 : 2) * HZ;
    }
    if (vs.sim_never || vs.sim_audio_at)
        UPDATE_TRACE("video sim: audio %s", vs.sim_never ? "never" : "late");
    else
#endif
    if (playlist_play_video_ipodui(path, elapsed, offset) < 0)
    {
        video_end();                        /* logged; nothing plays */
        audio_buffer_regrow();
        return;
    }
    vs.start = current_tick;
#ifdef SIMULATOR
    {
        /* tests (ipodui-p14a-error-*): /.rockbox/.sim_vfail<why> fakes
         * the player failing with that fail_why at its first poll */
        static const signed char why[] = { HP_E_UNSUPPORTED, HP_E_NOMEM,
                                           HP_E_CORRUPT, BVP_E_TIMEOUT };
        char f[48];
        unsigned i;

        for (i = 0; i < sizeof(why); i++)
        {
            snprintf(f, sizeof(f), ROCKBOX_DIR "/.sim_vfail%d", why[i]);
            if (file_exists(f))
                vs.sim_fail = why[i];
        }
    }
#endif
    if (ui_push(&video_ops, NULL) < 0)
        video_end();                        /* fail entirely: no picture,
                                               no sound */
}

/* #286: SELECT on a greyed row (screens/noplay.c): the refused-start
 * page with the index's reason, and nothing else: the player is never
 * asked, the audio never stopped, so the music keeps playing; leave()'s
 * video_end() finds no session (playlist_end_video_ipodui() does nothing
 * without one). The list's own SELECT never reaches here while a video
 * plays (the video screen is on top), but a session is never cut. */
bool ui_video_show_why(int why)
{
    if (vs.owned)
        return false;
    memset(&vs, 0, sizeof(vs));
    vs.err = (why == UNPLAYABLE_DRM || why == UNPLAYABLE_PROTECTED)
             ? VE_PROTECTED : why == UNPLAYABLE_CODEC ? VE_FORMAT : VE_OTHER;
    ui_log("video", "can't play why=%d err=%s", why, verr_name[vs.err]);
    if (ui_push(&video_ops, NULL) < 0)
    {
        vs.err = VE_NONE;
        return false;
    }
    return true;
}

/* -- the screen ---------------------------------------------------------- */

static int video_enter(struct ui_screen *s, const void *arg)
{
    (void)arg;
    if (vs.err)
    {
        verr_page(s);                   /* refused at start */
        return 0;
    }
    if (!vs.owned)
        return -1;
    s->title = "";
    s->header_w = UI_HEADER_DARK;       /* no clock cycle; drawn nowhere */
    vs.strip = ST_NONE;
    vs.slide_up = false;
    vs.hold_dir = 0;
    vs.shown_start = false;
    vs.touches = button_wheel_touches();
    return 0;
}

#ifdef SIMULATOR
/* Tests (ipodui-p19-video-exit, #168): what the way back slides out. The
 * pop's slide reads its old rect from the framebuffer (slide_capture), so
 * a "Preparing Video..." frame left there would show on the way out:
 * its text pixels (PREP_FG, nothing else on these screens) are counted */
static int prep_px_on_fb(void)
{
    const fb_data want = (fb_data)PREP_FG;
    int x, y, n = 0;

    lcd_set_viewport(NULL);             /* FBADDR uses the current viewport */
    for (y = 0; y < LCD_HEIGHT; y++)
    {
        /* not ownable: a simulator-only check that reads the PP framebuffer itself, never the panel on the BCM */
        const fb_data *px = FBADDR(0, y);

        for (x = 0; x < LCD_WIDTH; x++)
            n += px[x] == want;
    }
    return n;
}
#endif

static void video_leave(struct ui_screen *s)
{
    (void)s;
    if (vs.hold_dir)
        hold_land();
    video_end();                        /* hold MENU, a failure, the end */
    UPDATE_TRACE("video leave audio=%d", audio_status());   /* 0: #154 */
#ifdef SIMULATOR
    if (!vs.err)
        UPDATE_TRACE("video exit frame prep_px=%d", prep_px_on_fb());
#endif
    vs.err = VE_NONE;
}

/* Another screen came over this one (the USB screen, an alarm, the
 * developer combo, ...): the session ends as on MENU; back on top, the
 * tick sees nothing owned and pops to the list (#154) */
static void video_covered(struct ui_screen *s)
{
    (void)s;
    if (vs.err || !vs.owned)
        return;
    UPDATE_TRACE("video covered: session ends audio=%d", audio_status());
    vs.hold_dir = 0;
    video_end();
}

static void video_draw(struct ui_screen *s, unsigned dirty)
{
    (void)s;
    if (vs.err)
    {
        if (dirty & UI_DIRTY_BODY)
        {
            ui_prompt_draw(verr_lang[vs.err][0], verr_lang[vs.err][1]);
            ui_seg_draw(verr_ok, 1, 0, true);
        }
        return;
    }
    lcd_set_viewport(NULL);
    if ((dirty & UI_DIRTY_BODY) && vs.owned && !vs.paused)
    {
        /* the BCM owns the panel: only the strip, over the picture */
        if (vs.strip != ST_NONE)
            draw_strip();
        return;
    }
    if (dirty & UI_DIRTY_BODY)
    {
        lcd_set_background(LCD_BLACK);
        lcd_clear_display();            /* held until the player stops */
        if (vs.strip != ST_NONE && vs.paused)
            draw_strip();
    }
    else if ((dirty & UI_DIRTY_BAND) && vs.strip != ST_NONE)
        draw_strip();
}

static enum ui_result video_input(struct ui_screen *s,
                                  const struct ui_input *in)
{
    (void)s;
    if (vs.err)
    {
        /* SELECT (OK) or MENU: back to the list. Every other key is
         * swallowed: PLAY must not resume the stopped queue, NEXT/PREV
         * must not skip in it. Hold MENU stays the shell's. */
        if ((in->key == UI_KEY_SELECT || in->key == UI_KEY_MENU)
            && in->release && !in->long_press)
        {
            UPDATE_TRACE("video error dismiss key=%s",
                         in->key == UI_KEY_SELECT ? "select" : "menu");
            return UI_POP;
        }
        return UI_HANDLED;
    }
    if (button_hold())
    {
        lock_show();                    /* #184: locked, the lock says so */
        return UI_HANDLED;
    }
    if (vs.hold_dir && in->key != UI_KEY_NEXT && in->key != UI_KEY_PREV)
        hold_land();                    /* the release never came */
    switch (in->key)
    {
        case UI_KEY_MENU:
            if (!in->release || in->long_press)
                return UI_HANDLED;      /* hold MENU: the shell's */
            video_end();                /* the file's spot is kept */
            return UI_POP;
        case UI_KEY_PLAY:
            if (!in->release || in->long_press)
                return UI_HANDLED;
            if (audio_status() & AUDIO_STATUS_PAUSE)
            {
                audio_resume();
                vs.paused = false;
                vs.seek_due = false;
            }
            else
            {
                audio_pause();
                vs.paused = true;
            }
            vs.ov_until = current_tick + OV_SHOW;
            if (!strip_up() || vs.strip == ST_VOLUME)
                strip_show(ST_OVERLAY);  /* stop and start show it */
            return UI_HANDLED;
        case UI_KEY_SELECT:
            if (!in->release || in->long_press)
                return UI_HANDLED;
            vs.ov_until = current_tick + OV_SHOW;
            if (!strip_up() || vs.strip == ST_VOLUME)
                strip_show(ST_OVERLAY);
            else if (vs.strip == ST_OVERLAY)
            {
                vs.scrub_ms = pos_ms();
                strip_show(ST_SCRUB);
            }
            else
            {
                scrub_apply();
                strip_show(ST_OVERLAY);
            }
            return UI_HANDLED;
        case UI_KEY_WHEEL:
            if (vs.hold_dir)
                return UI_HANDLED;
            if (vs.strip == ST_SCRUB && strip_up())
            {
                struct mp3entry *id3 = audio_current_track();
                unsigned long len = id3 ? id3->length : 0;
                unsigned long step = np_scrub_step_ms(in->wheel_velocity);
                long d = (long)step * in->wheel_steps;
                long p = (long)vs.scrub_ms + d;

                vs.scrub_ms = p < 0 ? 0 : (len && (unsigned long)p > len
                                           ? len : (unsigned long)p);
                vs.seek_due = true;
                vs.seek_at = current_tick;
                vs.ov_until = current_tick + OV_SHOW;
                strip_dirty();
            }
            else
            {
                np_pb_volume_step(in->wheel_steps);
                vs.vol_until = current_tick + VOL_SHOW;
                strip_show(ST_VOLUME);  /* playing or paused (the 7G) */
            }
            return UI_HANDLED;
        case UI_KEY_NEXT:
        case UI_KEY_PREV:
        {
            int dir = in->key == UI_KEY_NEXT ? 1 : -1;

            if (in->release)
            {
                if (vs.hold_dir)
                    hold_land();
                else if (!in->long_press)
                {
                    skip_key(dir);      /* a tap: the chapter */
                    vs.ov_until = current_tick + OV_SHOW;
                    strip_show(ST_OVERLAY);
                }
                return UI_HANDLED;
            }
            if (in->long_press && !vs.hold_dir && audio_status())
            {
                /* the hold: the strip with its diamond running */
                vs.hold_dir = dir;
                vs.hold_start = current_tick;
                vs.hold_from = pos_ms();
                vs.scrub_ms = vs.hold_from;
                vs.seek_due = false;
                audio_pre_ff_rewind();
                strip_show(ST_SCRUB);
                UPDATE_TRACE("video hold %s from %lu ms",
                             dir > 0 ? "fwd" : "back", vs.hold_from);
            }
            return UI_HANDLED;
        }
        default:
            return UI_IGNORED;
    }
}

/* The poll: no I/O, no drawing while the picture plays */
static int video_tick(struct ui_screen *s)
{
    struct vplayer_info vi;
    int st;

    memset(&vi, 0, sizeof(vi));
    if (vs.err)
        return TIMEOUT_BLOCK;           /* the prompt waits for a key */
    st = audio_status();
    ui_nowplaying_note_input();         /* no auto-return over the picture */
    if (!vs.owned)
    {
        ui_pop_request(s);              /* back on top after a failure */
        return TIMEOUT_BLOCK;
    }
#ifdef SIMULATOR
    if (vs.sim_audio_at && TIME_AFTER(current_tick, vs.sim_audio_at))
    {
        vs.sim_audio_at = 0;
        UPDATE_TRACE("video sim: the late audio starts at %ld", current_tick);
        playlist_play_video_ipodui(sim_path, sim_at[0], sim_at[1]);
        st = audio_status();
    }
#endif
    if (st & AUDIO_STATUS_PLAY)
        vs.seen_play = true;
    vs.paused = (st & AUDIO_STATUS_PAUSE) != 0;
    spot_tick();
    if (vplayer_info(&vi))
    {
#ifdef SIMULATOR
        if (vs.sim_fail)
        {
            vi.state = VPC_FAILED;
            vi.fail_why = vs.sim_fail;
        }
#endif
        if (vi.state == VPC_FAILED)
        {
            ui_log("video", "failed why=%d", vi.fail_why);
            verr_show(s, verr_of(vi.fail_why));
            return TIMEOUT_BLOCK;
        }
    }
    if (!(st & AUDIO_STATUS_PLAY) && !vs.seen_play
        && TIME_AFTER(current_tick, vs.start + START_GRACE))
    {
        /* #340: the audio never started: the video failed (the owner's
         * rule: a failed video stops the sound and says so), never a
         * quiet way back */
        ui_log("video", "failed: the audio never played");
        verr_show(s, VE_OTHER);
        return TIMEOUT_BLOCK;
    }
    if (!(st & AUDIO_STATUS_PLAY) && vs.seen_play)
    {
        if (!vi.pictures && (vi.decode_err || vi.errors))
        {
            /* #340 (b12): the sound ran out and no picture ever came,
             * after a decode error: it failed, it didn't end */
            ui_log("video", "failed: no picture, decode errors %lu",
                   (unsigned long)vi.errors);
            verr_show(s, VE_OTHER);
            return TIMEOUT_BLOCK;
        }
        UPDATE_TRACE("video end hold=%d", (int)button_hold());
        video_end();                    /* the track ended */
        ui_pop_request(s);
        return TIMEOUT_BLOCK;
    }
    if (!vs.shown_start && vi.posted > 0)
    {
        vs.shown_start = true;          /* the first picture: it starts */
        vs.ov_until = current_tick + OV_SHOW;
        if (!strip_up())
            strip_show(ST_OVERLAY);
    }
    if (button_hold())
        vs.touches = button_wheel_touches();    /* locked: no overlay */
    else if (button_wheel_touches() != vs.touches)
    {
        vs.touches = button_wheel_touches();
        if (!strip_up() || vs.strip != ST_VOLUME)
        {
            if (!strip_up())
            {
                UPDATE_TRACE("video touch: overlay up (%u)", vs.touches);
                strip_show(ST_OVERLAY);
            }
            vs.ov_until = current_tick + OV_SHOW;
        }
    }
    if (vs.hold_dir)
    {
        struct mp3entry *id3 = audio_current_track();
        unsigned long len = id3 ? id3->length : 0;

        vs.scrub_ms = hold_pos();
        vs.ov_until = current_tick + OV_SHOW;
        /* a new frame only when the diamond or the times move */
        if ((long)(vs.scrub_ms / 1000) != vs.shown_sec
            || (len && (int)((uint64_t)vs.scrub_ms * BAR_W / len)
                       != vs.shown_px))
            strip_dirty();
    }
    else if (strip_up() && vs.strip == ST_OVERLAY
             && (long)(pos_ms() / 1000) != vs.shown_sec)
        strip_dirty();                  /* the times follow, once a second */
    if (vs.seek_due && TIME_AFTER(current_tick, vs.seek_at + SCRUB_REST))
        scrub_apply();
    if (strip_up() && vs.strip == ST_VOLUME
        && TIME_AFTER(current_tick, vs.vol_until))
        strip_hide();
    if (strip_up() && vs.strip == ST_LOCK
        && TIME_AFTER(current_tick, vs.lock_until))
        strip_hide();
    if (strip_up() && (vs.strip == ST_OVERLAY || vs.strip == ST_SCRUB)
        && !vs.paused && !vs.seek_due && !vs.hold_dir
        && TIME_AFTER(current_tick, vs.ov_until))
        strip_hide();                   /* playing: the 7G's overlay fades */
    return HZ / 10;
}

static int video_timeout(struct ui_screen *s)
{
    (void)s;
    return vs.err ? TIMEOUT_BLOCK : HZ / 10;
}

static const struct ui_screen_ops video_ops = {
    .name    = "video",
    .enter   = video_enter,
    .leave   = video_leave,
    .draw    = video_draw,
    .input   = video_input,
    .timeout = video_timeout,
    .tick    = video_tick,
    .covered = video_covered,
};
