/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2005-2007 Miika Pekkarinen
 * Copyright (C) 2007-2008 Nicolas Pennequin
 * Copyright (C) 2011      Michael Sevakis
 * Modified for ProkBox5g (2026); see docs/changes-from-rockbox.md.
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
#include "system.h"
#include "version.h"
#include "kernel.h"
#include "panic.h"
#include "core_alloc.h"
#include "sound.h"
#include "pcm_sink.h"
#include "pcm-internal.h"
#include "codecs.h"
#include "codec_thread.h"
#include "voice_thread.h"
#include "metadata.h"
#include "cuesheet.h"
#include "audiobook.h"
#include "buffering.h"
#include "talk.h"
#include "playlist.h"
#include "abrepeat.h"
#ifdef HAVE_PLAY_FREQ
#include "pcm_mixer.h"
#endif
#ifdef HAVE_PCM_24BIT_OUT
#include "audiophile.h"            /* #268/#270 output rate and depth */
#endif
#include "pcmbuf.h"
#include "audio_thread.h"
#include "playback.h"
#ifdef HAVE_STORAGE_POWEROFF
#include "stor_pwr.h"         /* #114: the refill margin */
#include "tdspeed.h"
#endif
#include "storage.h"
#include "misc.h"
#include "settings.h"
#include "audiohw.h"
#include "general.h"
#include "iap-usb.h"
#include <stdio.h>

#ifdef HAVE_TAGCACHE
#include "tagcache.h"
#endif

#ifdef HAVE_ALBUMART
#include "albumart.h"
#endif

#ifdef HAVE_PLAY_FREQ
#include "pcm_mixer.h"
#endif

#if defined(SIMULATOR) || defined(SDLAPP)
#include <strings.h>  /* For strncasecmp() */
#endif

#if defined(USB_ENABLE_AUDIO) || defined(HAVE_HOST_USB_AUDIO)
#ifdef USB_ENABLE_AUDIO
#include "usbstack/usb_audio.h"
#endif
#include "usb.h"
#include "splash.h"
#include "lang.h"
#endif
#ifdef HAVE_COP_CODEC
#include "codec_id3.h"      /* #196: the codec's id3, coherent for both cores */
#endif

/* TODO: The audio thread really is doing multitasking of acting like a
         consumer and producer of tracks. It may be advantageous to better
         logically separate the two functions. I won't go that far just yet. */

/* Internal support for voice playback */
#define PLAYBACK_VOICE

/* Amount of guess-space to allow for codecs that must hunt and peck
 * for their correct seek target, 32k seems a good size */
#define AUDIO_REBUFFER_GUESS_SIZE    (1024*32)

/* Define LOGF_ENABLE to enable logf output in this file */
#if 0
#define LOGF_ENABLE
#endif
#include "logf.h"
#ifdef HAVE_IPOD_UI
#include "ipodui/np_playback.h"    /* the chapter table seqlock (D2) */
#include "ipodui/ab_book.h"        /* speed, resume authority, AB_TR_* */
#include "ipodui/anim.h"           /* UPDATE_TRACE */
#include "ipodui/dbqueue_core.h"    /* #109: dbq_is_sentinel() */
#include "ipodui/uilog.h"          /* ui_log (fb-stall) */
#ifdef HAVE_DISK_STORAGE
#include "ata.h"                   /* #79: ata_disk_isssd(), one build */
#endif
#include "ipodui/heapchk.h"        /* 4gh-b5: the heap walk at a shrink */
#include "quiet_wait_core.h"        /* P19 19-1a: qw_audio_wait() */
#include "autoskip_core.h"          /* #298: the skip over a silent track */
#endif
#if defined(HAVE_UI_THREAD_SPLIT) || defined(HAVE_CORE_LAYOUT_A)
#include "xcore.h"                  /* P19: XCORE_BSS */
/* rc.6 (layout A): the PCM's FIQ on the COP reads play_status,
 * pause_on_track_change and position_key (audio_pcmbuf_may_play(),
 * pcmbuf's position mailbox) and bumps track_change.in: all uncached */
/* ProkBox P19 (ucop-fix): the words audio_status() reads, uncached, so the
 * UI on the COP reads them directly (febe_rpc.list "direct:"), not by a
 * remote call per read; one writer, the audio thread.  Only builds that
 * can put the UI on the COP (ucop-fix2) */
#define PLAY_STATUS_XCORE XCORE_BSS
#else
#define PLAY_STATUS_XCORE
#endif
#ifdef HAVE_DAC_STANDBY
#include "dac_ext.h"              /* P15: DAC standby idle poll */
#endif
#include "devstats.h"   /* ProkBox Fit-1 M0: empty unless HAVE_DEVSTATS */

/* Macros to enable logf for queues
   logging on SYS_TIMEOUT can be disabled */
#ifdef SIMULATOR
/* Define this for logf output of all queuing except SYS_TIMEOUT */
#define PLAYBACK_LOGQUEUES
/* Define this to logf SYS_TIMEOUT messages */
/*#define PLAYBACK_LOGQUEUES_SYS_TIMEOUT*/
#endif

#ifdef PLAYBACK_LOGQUEUES
#define LOGFQUEUE logf
#else
#define LOGFQUEUE(...)
#endif

#ifdef PLAYBACK_LOGQUEUES_SYS_TIMEOUT
#define LOGFQUEUE_SYS_TIMEOUT logf
#else
#define LOGFQUEUE_SYS_TIMEOUT(...)
#endif

/* Variables are commented with the threads that use them:
 * A=audio, C=codec, O=other. A suffix of "-" indicates that the variable is
 * read but not updated on that thread. Audio is the only user unless otherwise
 * specified.
 */

/** Miscellaneous **/
extern unsigned int audio_thread_id;   /* from audio_thread.c */
extern struct event_queue audio_queue; /* from audio_thread.c */
extern bool audio_is_initialized;      /* from audio_thread.c */
extern struct codec_api ci;            /* from codecs.c */

/** Possible arrangements of the main buffer **/
static enum audio_buffer_state
{
    AUDIOBUF_STATE_TRASHED     = -1,     /* trashed; must be reset */
    AUDIOBUF_STATE_INITIALIZED =  0,     /* voice+audio OR audio-only */
} buffer_state = AUDIOBUF_STATE_TRASHED; /* (A,O) */

/** Main state control **/
static bool ff_rw_mode SHAREDBSS_ATTR = false; /* Pre-ff-rewind mode (A,O-) */

static enum play_status
{
    PLAY_STOPPED = 0,
    PLAY_PLAYING = AUDIO_STATUS_PLAY,
    PLAY_PAUSED  = AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE,
} play_status PLAY_STATUS_XCORE = PLAY_STOPPED;

/* Sizeable things that only need exist during playback and not when stopped */
static struct audio_scratch_memory
{
#ifdef HAVE_COP_CODEC
    /* #196: the codec's id3 on cache lines of its own, reached by both
     * cores through the uncached alias only (codec_id3.c); use
     * codec_id3 below, never the slot itself */
    unsigned char codec_id3_slot[CODEC_ID3_SLOT_SIZE(sizeof (struct mp3entry))];
#else
    struct mp3entry codec_id3; /* (A,C) */
#endif
    struct mp3entry unbuffered_id3;
    struct cuesheet *curr_cue; /* Will follow this structure */
    struct audiobook_chapters *curr_ab;
#ifdef HAVE_IPOD_UI
    /* P6 Rev 1 item 3: two packed tables; the writer fills the one the
     * playing id3 does not reference (curr_ab = slot 0, unused) */
    struct audiobook_chapters *ab_slot[NP_AB_SLOTS];
#endif
} * audio_scratch_memory = NULL;

/* These are used to store the current, next and optionally the peek-ahead
 * mp3entry's - this guarantees that the pointer returned by audio_current/
 * next_track will be valid for the full duration of the currently playing
 * track */
enum audio_id3_types
{
    /* These are allocated statically */
    PLAYING_ID3 = 0,
    NEXTTRACK_ID3,
#ifdef AUDIO_FAST_SKIP_PREVIEW
    /* The real playing metadata must has to be protected since it contains
       critical info for other features */
    PLAYING_PEEK_ID3,
#endif
    ID3_TYPE_NUM_STATIC,
    /* These go in the scratch memory */
    UNBUFFERED_ID3 = ID3_TYPE_NUM_STATIC,
    CODEC_ID3,
};
static struct mp3entry static_id3_entries[ID3_TYPE_NUM_STATIC]; /* (A,O) */
#ifdef HAVE_COP_CODEC
/* #196: CODEC_ID3, the uncached view of its slot (scratch_mem_init()) */
static struct mp3entry *codec_id3;
#endif

struct audio_resume_info
{
    unsigned long elapsed;
    unsigned long offset;
};

/* Peeking functions can yield and mess us up */
static struct mutex id3_mutex SHAREDBSS_ATTR; /* (A,O)*/

/** For album art support **/
#if defined(USB_ENABLE_IAP)
#define MAX_MULTIPLE_AA (SKINNABLE_SCREENS_COUNT + 1)
#else
#define MAX_MULTIPLE_AA SKINNABLE_SCREENS_COUNT
#endif
#ifdef HAVE_ALBUMART

static int albumart_mode = -1;

static struct albumart_slot
{
    struct dim dim;     /* Holds width, height of the albumart */
    int used;           /* Counter; increments if something uses it */
} albumart_slots[MAX_MULTIPLE_AA]; /* (A,O) */

static char last_folder_aa_path[MAX_PATH] = "\0";
static int last_folder_aa_hid[MAX_MULTIPLE_AA] = {0};

#define FOREACH_ALBUMART(i) for (int i = 0; i < MAX_MULTIPLE_AA; i++)
#endif /* HAVE_ALBUMART */


/** Information used for tracking buffer fills **/

/* Buffer and thread state tracking */
static enum filling_state
{
    STATE_IDLE = 0, /* audio is stopped: nothing to do */
    STATE_FILLING,  /* adding tracks to the buffer */
    STATE_FULL,     /* can't add any more tracks */
    STATE_END_OF_PLAYLIST, /* all remaining tracks have been added */
    STATE_FINISHED, /* all remaining tracks are fully buffered */
    STATE_ENDING,   /* audio playback is ending */
    STATE_ENDED,    /* audio playback is done */
    STATE_STOPPED,  /* buffering is stopped explicitly */
} filling = STATE_IDLE;

/* Track info - holds information about each track in the buffer */
#ifdef HAVE_ALBUMART
#define TRACK_INFO_AA       MAX_MULTIPLE_AA
#else
#define TRACK_INFO_AA       0
#endif

#ifdef HAVE_CODEC_BUFFERING
#define TRACK_INFO_CODEC    1
#else
#define TRACK_INFO_CODEC    0
#endif

#define TRACK_INFO_HANDLES  (3 + TRACK_INFO_AA + TRACK_INFO_CODEC)

struct track_info
{
    int self_hid;                   /* handle for the info on buffer */

    /* In per-track allocated order: */
    union {
    int handle[TRACK_INFO_HANDLES]; /* array mirror for efficient wipe/close */
    struct {
    int id3_hid;                    /* Metadata handle ID */
    int cuesheet_hid;               /* Parsed cuesheet handle ID */
#ifdef HAVE_ALBUMART
    int aa_hid[MAX_MULTIPLE_AA];    /* Album art handle IDs */
#endif
#ifdef HAVE_CODEC_BUFFERING
    int codec_hid;                  /* Buffered codec handle ID */
#endif
    int audio_hid;                  /* Main audio data handle ID */
    }; };
};

/* On-buffer info format; includes links */
struct track_buf_info
{
    int               link[2];   /* prev/next handles */
    struct track_info info;
};

#define FOR_EACH_TRACK_INFO_HANDLE(i) \
    for (int i = 0; i < TRACK_INFO_HANDLES; i++)

static struct
{
    /* TODO: perhaps cache -1/+1 delta handles if speed ever matters much
       because those lookups are common; also could cache a few recent
       acccesses */
    int first_hid;          /* handle of first track in list */
    int current_hid;        /* handle of track delta 0 */
    int last_hid;           /* handle of last track in list */
    int in_progress_hid;    /* track in process of loading */
    unsigned int count;     /* number of tracks in list */
} track_list; /* (A, O-) */


/* Playlist steps from playlist position to next track to be buffered */
static int playlist_peek_offset = 0;

#ifdef HAVE_DISK_STORAGE
/* Buffer margin A.K.A. anti-skip buffer (in seconds) */
static size_t buffer_margin = 5;
#endif

/* Values returned for track loading */
enum track_load_status
{
    LOAD_TRACK_ERR_START_CODEC   = -6,
    LOAD_TRACK_ERR_FINISH_FAILED = -5,
    LOAD_TRACK_ERR_FINISH_FULL   = -4,
    LOAD_TRACK_ERR_BUSY          = -3,
    LOAD_TRACK_ERR_NO_MORE       = -2,
    LOAD_TRACK_ERR_FAILED        = -1,
    LOAD_TRACK_OK                =  0,
    LOAD_TRACK_READY             =  1,
};

/** Track change controls **/

/* What sort of skip is pending globally? */
static enum track_skip_type
{
    /* Relative to what user is intended to see: */
    /* Codec: +0, Track List: +0, Playlist: +0 */
    TRACK_SKIP_NONE = 0,          /* no track skip */
    /* Codec: +1, Track List: +1, Playlist: +0 */
    TRACK_SKIP_AUTO,              /* codec-initiated skip */
    /* Codec: +1, Track List: +1, Playlist: +1 */
    TRACK_SKIP_AUTO_NEW_PLAYLIST, /* codec-initiated skip is new playlist */
    /* Codec: xx, Track List: +0, Playlist: +0 */
    TRACK_SKIP_AUTO_END_PLAYLIST, /* codec-initiated end of playlist */
    /* Manual skip: Never pends */
    TRACK_SKIP_MANUAL,            /* manual track skip */
    /* Manual skip: Never pends */
    TRACK_SKIP_DIR_CHANGE,        /* manual directory skip */
} skip_pending = TRACK_SKIP_NONE;

/* Note about TRACK_SKIP_AUTO_NEW_PLAYLIST:
   Fixing playlist code to be able to peek into the first song of
   the next playlist would fix any issues and this wouldn't need
   to be a special case since pre-advancing the playlist would be
   unneeded - it could be much more like TRACK_SKIP_AUTO and all
   actions that require reversal during an in-progress transition
   would work as expected */

/* Used to indicate status for the events. Must be separate to satisfy all
   clients so the correct metadata is read when sending the change events. */
static unsigned int track_event_flags = TEF_NONE; /* (A, O-) */

/* Pending manual track skip offset */
static int skip_offset = 0; /* (A, O) */

static bool track_skip_is_manual = false;
static bool pause_on_track_change PLAY_STATUS_XCORE;

/* Track change notification */
static struct
{
    unsigned int in;  /* Number of pcmbuf posts (audio isr) */
    unsigned int out; /* Number of times audio has read the difference */
} track_change PLAY_STATUS_XCORE;

/** Codec status **/
/* Did the codec notify us it finished while we were paused or while still
   in an automatic transition?

   If paused, it is necessary to defer a codec-initiated skip until resuming
   or else the track will move forward while not playing audio!

   If in-progress, skips should not build-up ahead of where the WPS is when
   really short tracks finish decoding.

   If it is forgotten, it will be missed altogether and playback will just sit
   there looking stupid and comatose until the user does something */
static bool codec_skip_pending = false;
static int  codec_skip_status;
static bool codec_seeking = false;          /* Codec seeking ack expected? */
#ifdef HAVE_IPOD_UI
/* #281: automatic track ends in a row that played nothing (a codec error
 * before any PCM, or a codec that would not start). With Repeat, or a
 * library shuffle that keeps adding entries, a queue in which nothing
 * plays skipped on forever (~35 tracks a second on the device), and the
 * shuffle's refills rewrote its record and the playlist control file all
 * along. At SILENT_FAIL_MAX in a row, or once every entry of a shorter
 * queue has failed, the queue ends as at its last track. */
#define SILENT_FAIL_MAX 50
static int silent_fails;
static volatile bool unplayable_end;    /* audio_unplayable_end() */
/* #298: entries skipped at their silent failure during this automatic
 * change (their codec failed before any PCM, so the next one started at
 * once, behind the outgoing track's PCM): the change, when the PCM gets
 * there, moves the playlist past them too. Valid while skip_pending is
 * TRACK_SKIP_AUTO; reset when one begins. */
static int skip_silent;
/* #298: the PCM side's track-change counter as the tick last kicked the
 * audio thread for it (the tick only writes it) */
static unsigned int tc_kicked;

bool audio_unplayable_end(void)
{
    return unplayable_end;
}
#endif
static unsigned int position_key PLAY_STATUS_XCORE;

#define PLAYBACK_LOG_PATH ROCKBOX_DIR "/playback.log"
#define PLAYBACK_LOG_MAX_FILESZ_BYTES (511 << 10) /* 512k approx 1000-2500 tracks */
#define PLAYBACK_LOG_MIN_ELAPSED_MS   (500) /* 500 milliseconds */
#if (CONFIG_STORAGE & STORAGE_ATA)
#define PLAYBACK_LOG_BUFSZ (MAX_PATH * 10)
static int playback_log_handle = 0; /* core_alloc handle for playback log buffer */
#endif

/* Forward declarations */
enum audio_start_playback_flags
{
    AUDIO_START_RESTART = 0x1, /* "Restart" playback (flush _all_ tracks) */
    AUDIO_START_NEWBUF  = 0x2, /* Mark the audiobuffer as invalid */
};

static void audio_start_playback(const struct audio_resume_info *resume_info,
                                 unsigned int flags);
static void audio_stop_playback(void);
static void buffer_event_buffer_low_callback(unsigned short id, void *data, void *user_data);
static void buffer_event_rebuffer_callback(unsigned short id, void *data);
static void buffer_event_finished_callback(unsigned short id, void *data);
#ifdef HAVE_IPOD_UI
static void buffer_event_fill_held_callback(unsigned short id, void *data);
#endif
void audio_pcmbuf_sync_position(void);


/**************************************/

/** --- MP3Entry --- **/

/* Does the mp3entry have enough info for us to use it? */
static struct mp3entry * valid_mp3entry(const struct mp3entry *id3)
{
    return id3 && (id3->length != 0 || id3->filesize != 0) &&
           id3->codectype != AFMT_UNKNOWN ? (struct mp3entry *)id3 : NULL;
}

/* Return a pointer to an mp3entry on the buffer, as it is */
static struct mp3entry * bufgetid3(int handle_id)
{
    if (handle_id < 0)
        return NULL;

    struct mp3entry *id3;
    ssize_t ret = bufgetdata(handle_id, 0, (void *)&id3);

    if (ret != sizeof(struct mp3entry))
        return NULL;

    return id3;
}

/* Read an mp3entry from the buffer, adjusted */
static bool bufreadid3(int handle_id, struct mp3entry *id3out)
{
    struct mp3entry *id3 = bufgetid3(handle_id);

    if (id3)
    {
        copy_mp3entry(id3out, id3);
        return true;
    }

    return false;
}

/* Lock the id3 mutex */
static void id3_mutex_lock(void)
{
    mutex_lock(&id3_mutex);
}

/* Unlock the id3 mutex */
static void id3_mutex_unlock(void)
{
    mutex_unlock(&id3_mutex);
}

/* Return one of the collection of mp3entry pointers - collect them all here */
static inline struct mp3entry * id3_get(enum audio_id3_types id3_num)
{
    switch (id3_num)
    {
    case UNBUFFERED_ID3:
        return &audio_scratch_memory->unbuffered_id3;
    case CODEC_ID3:
#ifdef HAVE_COP_CODEC
        return codec_id3;
#else
        return &audio_scratch_memory->codec_id3;
#endif
    default:
        return &static_id3_entries[id3_num];
    }
}

struct mp3entry* get_temp_mp3entry(struct mp3entry *free)
{
    /* free should be NULL on first call pass back the returned mp3entry to unlock */
    enum audio_id3_types id3_num = UNBUFFERED_ID3;
    /* playback hasn't started return NEXTTRACK_ID3 (statically allocated) */
    if (!audio_scratch_memory)
        id3_num = NEXTTRACK_ID3;

    if (free)
    {
        /* scratch_mem_init() has to aquire the lock
         * to change id3_num via audio_scratch_memory.. */
        if (free == id3_get(id3_num))
            id3_mutex_unlock();

        return NULL;
    }
    id3_mutex_lock();

    struct mp3entry *temp_id3 = id3_get(id3_num);
    wipe_mp3entry(temp_id3);
    return temp_id3;
}

/* Copy an mp3entry into one of the mp3 entries */
static void id3_write(enum audio_id3_types id3_num,
                      const struct mp3entry *id3_src)
{
    struct mp3entry *dest_id3 = id3_get(id3_num);

    if (id3_src)
        copy_mp3entry(dest_id3, id3_src);
    else
        wipe_mp3entry(dest_id3);
}

/* Call id3_write "safely" because peek aheads can yield, even if the fast
   preview isn't enabled */
static void id3_write_locked(enum audio_id3_types id3_num,
                             const struct mp3entry *id3_src)
{
    id3_mutex_lock();
    id3_write(id3_num, id3_src);
    id3_mutex_unlock();
}


/** --- Track info --- **/

/* Invalidate all members to initial values - does not close handles or sync */
static void track_info_wipe(struct track_info *infop)
{
    /* don't touch ->self_hid */

    FOR_EACH_TRACK_INFO_HANDLE(i)
        infop->handle[i] = ERR_HANDLE_NOT_FOUND;
}

/** --- Track list --- **/

/* Clear tracks in the list, optionally preserving the current track -
   returns 'false' if the operation was changed */
enum track_clear_action
{
    TRACK_LIST_CLEAR_ALL = 0, /* Clear all tracks */
    TRACK_LIST_KEEP_CURRENT,  /* Keep current only; clear before + after */
    TRACK_LIST_KEEP_NEW       /* Keep current and those that follow */
};

/* Initialize the track list */
static void INIT_ATTR track_list_init(void)
{
    track_list.first_hid = 0;
    track_list.current_hid = 0;
    track_list.last_hid = 0;
    track_list.in_progress_hid = 0;
    track_list.count = 0;
}

/* Return number of items allocated in the list */
static inline unsigned int track_list_count(void)
{
    return track_list.count;
}

/* Return true if the list is empty */
static inline bool track_list_empty(void)
{
    return track_list.count == 0;
}

/* Returns a pointer to the track info data on the buffer */
static struct track_buf_info * track_buf_info_get(int hid)
{
    void *p;
    ssize_t size = bufgetdata(hid, sizeof (struct track_buf_info), &p);
    return size == (ssize_t)sizeof (struct track_buf_info) ? p : NULL;
}

/* Synchronize the buffer object with the cached track info */
static bool track_info_sync(const struct track_info *infop)
{
    struct track_buf_info *tbip = track_buf_info_get(infop->self_hid);
    if (!tbip)
        return false;

    tbip->info = *infop;
    return true;
}

/* Return track info a given offset from the info referenced by hid and
 * place a copy into *infop, if provided */
static struct track_buf_info *
    track_list_get_info_from(int hid, int offset, struct track_info *infop)
{
    int sgn = SGN(offset);
    struct track_buf_info *tbip;

    while (1)
    {
        if (!(tbip = track_buf_info_get(hid)))
            break;

        if (!offset)
            break;

        if ((hid = tbip->link[(unsigned)(sgn + 1) / 2]) <= 0)
        {
            tbip = NULL;
            break;
        }

        offset -= sgn;
    }

    if (infop)
    {
        if (tbip)
        {
            *infop = tbip->info;
        }
        else
        {
            track_info_wipe(infop);
            infop->self_hid = ERR_HANDLE_NOT_FOUND;
        }
    }

    return tbip;
}

/* Commit the track info to the buffer updated with the provided source info */
static bool track_list_commit_buf_info(struct track_buf_info *tbip,
                                       const struct track_info *src_infop)
{
    /* Leaves the list unmodified if anything fails */
    if (tbip->link[1] != ERR_HANDLE_NOT_FOUND)
        return false;

    int hid = tbip->info.self_hid;
    int last_hid = track_list.last_hid;
    struct track_buf_info *last_tbip = NULL;

    if (last_hid > 0 && !(last_tbip = track_buf_info_get(last_hid)))
        return false;

    tbip->info = *src_infop;

    /* Insert last */
    tbip->link[0] = last_hid;
    tbip->link[1] = 0; /* "In list" */

    if (last_tbip)
    {
        last_tbip->link[1] = hid;
    }
    else
    {
        track_list.first_hid   = hid;
        track_list.current_hid = hid;
    }

    track_list.last_hid = hid;
    track_list.count++;
    return true;
}

#ifdef HAVE_ALBUMART
static inline void clear_cached_aa_handles(int* aa_handles)
{
    if (last_folder_aa_path[0] == 0)
        return;

    FOREACH_ALBUMART(i)
    {
        if (aa_handles[i] == last_folder_aa_hid[i])
            aa_handles[i] = 0;
    }
}
#endif //HAVE_ALBUMART

/* Free the track buffer entry and possibly remove it from the list if it
   was succesfully added at some point */
static void track_list_free_buf_info(struct track_buf_info *tbip)
{
    int hid = tbip->info.self_hid;
    int next_hid = tbip->link[1];

    if (next_hid != ERR_HANDLE_NOT_FOUND)
    {
        int prev_hid = tbip->link[0];
        struct track_buf_info *prev_tbip = NULL;
        struct track_buf_info *next_tbip = NULL;

        if ((prev_hid > 0 && !(prev_tbip = track_buf_info_get(prev_hid))) ||
            (next_hid > 0 && !(next_tbip = track_buf_info_get(next_hid))))
        {
            return;
        }

        /* If this one is the current track; new current track is next one,
           if any, else, the previous */
        if (hid == track_list.current_hid)
            track_list.current_hid = next_hid > 0 ? next_hid : prev_hid;

        /* Fixup list links */
        if (prev_tbip)
            prev_tbip->link[1] = next_hid;
        else
            track_list.first_hid = next_hid;

        if (next_tbip)
            next_tbip->link[0] = prev_hid;
        else
            track_list.last_hid = prev_hid;

        track_list.count--;
    }

    /* No movement allowed during bufclose calls */
    buf_pin_handle(hid, true);

#ifdef HAVE_ALBUMART
    clear_cached_aa_handles(tbip->info.aa_hid);
#endif
    FOR_EACH_TRACK_INFO_HANDLE(i)
        bufclose(tbip->info.handle[i]);

    /* Finally, the handle itself */
    bufclose(hid);
}

/* Return current track plus an offset */
static bool track_list_current(int offset, struct track_info *infop)
{
    return !!track_list_get_info_from(track_list.current_hid, offset, infop);
}

/* Return current based upon what's intended that the user sees - not
   necessarily where decoding is taking place */
static bool track_list_user_current(int offset, struct track_info *infop)
{
    if (skip_pending == TRACK_SKIP_AUTO ||
        skip_pending == TRACK_SKIP_AUTO_NEW_PLAYLIST)
    {
        offset--;
    }
#ifdef HAVE_IPOD_UI
    if (skip_pending == TRACK_SKIP_AUTO)
        offset -= skip_silent;      /* #298: entries skipped at the fail */
#endif

    return !!track_list_get_info_from(track_list.current_hid, offset, infop);
}

/* Advance current track by an offset, return false if result is out of
   bounds */
static bool track_list_advance_current(int offset, struct track_info *infop)
{
    struct track_buf_info *new_bufinfop =
        track_list_get_info_from(track_list.current_hid, offset, infop);

    if (!new_bufinfop)
        return false;

    track_list.current_hid = new_bufinfop->info.self_hid;
    return true;
}

/* Return the info of the last allocation plus an offset, NULL if result is
   out of bounds */
static bool track_list_last(int offset, struct track_info *infop)
{
    return !!track_list_get_info_from(track_list.last_hid, offset, infop);
}

/* Allocate a new struct track_info on the buffer; does not add to list */
static bool track_list_alloc_info(struct track_info *infop)
{
    int hid = bufalloc(NULL, sizeof (struct track_buf_info), TYPE_RAW_ATOMIC);

    track_info_wipe(infop);

    struct track_buf_info *tbip = track_buf_info_get(hid);
    if (!tbip)
    {
        infop->self_hid = ERR_HANDLE_NOT_FOUND;
        bufclose(hid);
        return false;
    }

    infop->self_hid = hid;

    tbip->link[0] = 0;
    tbip->link[1] = ERR_HANDLE_NOT_FOUND; /* "Not in list" */
    tbip->info.self_hid = hid;
    track_info_wipe(&tbip->info);

    return true;
}

/* Actually commit the track info to the track list */
static bool track_list_commit_info(const struct track_info *infop)
{
    struct track_buf_info *tbip = track_buf_info_get(infop->self_hid);
    if (!tbip)
        return false;

    return track_list_commit_buf_info(tbip, infop);
}

/* Free the track entry and possibly remove it from the list if it was
   succesfully added at some point */
static void track_list_free_info(struct track_info *infop)
{
    struct track_buf_info *tbip = track_buf_info_get(infop->self_hid);
    if (!tbip)
        return;

    track_list_free_buf_info(tbip);
}

/* Close all open handles in the range except the for the current track
   if preserving that */
static void track_list_clear(unsigned int action)
{
    logf("%s:action=%u", __func__, action);

    /* Don't care now since rebuffering is imminent */
    buf_set_watermark(0);

    if (action != TRACK_LIST_CLEAR_ALL)
    {
        struct track_info info;
        if (!track_list_current(0, &info) || info.id3_hid < 0)
            action = TRACK_LIST_CLEAR_ALL; /* Nothing worthwhile keeping */
    }

    int hid         = track_list.first_hid;
    int current_hid = track_list.current_hid;
    int last_hid    = action == TRACK_LIST_KEEP_NEW ? current_hid : 0;

    while (hid != last_hid)
    {
        struct track_buf_info *tbip = track_buf_info_get(hid);
        if (!tbip)
            break;

        int next_hid = tbip->link[1];

        if (action != TRACK_LIST_KEEP_CURRENT || hid != current_hid)
        {
            /* If this is the in-progress load, abort it */
            if (hid == track_list.in_progress_hid)
                track_list.in_progress_hid = 0;

            track_list_free_buf_info(tbip);
        }

        hid = next_hid;
    }
}


/** --- Audio buffer -- **/

/* What size is needed for the scratch buffer? */
static size_t scratch_mem_size(void)
{
    size_t size = sizeof (struct audio_scratch_memory);

    if (global_settings.cuesheet)
        size += sizeof (struct cuesheet);

#ifdef HAVE_IPOD_UI
    size += NP_AB_SLOTS * AB_CH_TABLE_SIZE; /* 2 x 32,784 B (Rev 1 3) */
#else
    size += AB_CH_TABLE_SIZE;   /* stock: sizeof (struct audiobook_chapters) */
#endif

    return size;
}

/* Initialize the memory area where data is stored that is only used when
   playing audio and anything depending upon it */
#ifdef HAVE_IPOD_UI
/* #88 review 3 (L): the slot whose table audio_on_give() has already
 * moved to the new scratch area (the playing book's chapters, kept for
 * Now Playing through the window's restart); -1 none. Audio thread. */
static int ab_keep_slot = -1;

/* where the chapter tables start in the scratch area */
static size_t scratch_ab_offset(void)
{
    return sizeof (struct audio_scratch_memory)
           + (global_settings.cuesheet ? sizeof (struct cuesheet) : 0);
}
#endif

static void scratch_mem_init(void *mem)
{
    audio_scratch_memory = (struct audio_scratch_memory *)mem;
#ifdef HAVE_COP_CODEC
    /* #196: before anything writes it (the codec is stopped here) */
    codec_id3 = codec_id3_place(audio_scratch_memory->codec_id3_slot);
#endif
    id3_write_locked(UNBUFFERED_ID3, NULL);
    id3_write(CODEC_ID3, NULL);
    ci.id3 = id3_get(CODEC_ID3);
    audio_scratch_memory->curr_cue = NULL;
    audio_scratch_memory->curr_ab = NULL;

    size_t offset = sizeof (struct audio_scratch_memory);

    if (global_settings.cuesheet)
    {
        audio_scratch_memory->curr_cue =
            SKIPBYTES((struct cuesheet *)audio_scratch_memory, offset);
        offset += sizeof (struct cuesheet);
    }

    audio_scratch_memory->curr_ab =
        SKIPBYTES((struct audiobook_chapters *)audio_scratch_memory, offset);
#ifdef HAVE_IPOD_UI
    /* the packed tables (chapters.h), both empty (count 0); the caller
     * brackets this with np_pb_ab_write_begin/end(NP_AB_SLOT_ALL), so
     * both seqs are even again afterwards (Rev 1 item 3) */
    for (int i = 0; i < NP_AB_SLOTS; i++)
    {
        struct audiobook_chapters *ab =
            SKIPBYTES((struct audiobook_chapters *)audio_scratch_memory,
                      offset + i * AB_CH_TABLE_SIZE);
        audio_scratch_memory->ab_slot[i] = ab;
        if (i == ab_keep_slot)
        {
            /* already here (audio_on_give()): the playing id3 follows */
            id3_get(PLAYING_ID3)->audiobook = ab;
            continue;
        }
        ab_ch_init(ab, AB_MAX_CHAPTERS, AB_CH_POOL);
    }
#endif
}

static int audiobuf_handle;
#ifdef HAVE_IPOD_UI
static volatile bool audiobuf_regrow; /* audio_buffer_regrow() */
/* #88: the paused window's restart (Q_AUDIO_GIVE, audio_on_give()): the
 * stop, the buffer change and the restart run inside ONE audio-thread
 * event, so nothing can come between them. Meanwhile playback_status()
 * says paused, and the stop, finish, change, start and pause events, the
 * fades, the iap notes, autoresume, resume rewind and the regrow are all
 * left out (statistics, the book's resume record, Now Playing, the
 * shell's wakes see nothing). Set and cleared in that one handler. */
static volatile bool quiet_restart PLAY_STATUS_XCORE;
/* #345: the shell's PLAY press (audio_pause_post()) is posted, never
 * sent, so the ui thread never waits behind a track load or a fill. At
 * most one such event is queued (pause_posted); the audio thread applies
 * the latest wish (pause_wanted) when it reaches it. Written on the CPU
 * only (the poster, the audio thread: no yield between the handler's
 * two steps); uncached for a ui thread on the COP (audio_pause_pending,
 * febe_rpc.list direct:). */
static volatile bool pause_posted PLAY_STATUS_XCORE;
static volatile bool pause_wanted PLAY_STATUS_XCORE;
#define PAUSE_POSTED    2       /* Q_AUDIO_PAUSE data: apply pause_wanted */
/* #362: the PCM is paused ahead of the audio thread (pause_pcm_hold()):
 * the press silences at once, even while the thread sits in a track load
 * or a fill's storage waits; the thread takes its own state from the
 * queued event as before. True only while play_status is still
 * PLAY_PLAYING and that event is queued; audio_pcmbuf_may_play() refuses
 * a PCM start meanwhile. Written on the CPU only; read by the FIQ (the
 * may-play check, layout A), so uncached like play_status. */
static volatile bool pause_held PLAY_STATUS_XCORE;
static void pause_pcm_hold(bool pause);
/* a paused shrink's stop (shrink_callback, Q_AUDIO_STOP data 2): no
 * finish event, so no statistics for a song that never ended */
static bool quiet_stop;
static size_t audiobuf_total;   /* the block's size (audio_buffer_give()) */
/* #88 review 3 (M): a paused shrink from another thread is refused and
 * this give is posted instead (one at a time; audio thread clears it) */
static struct audio_give async_give;
static volatile bool async_give_posted;
/* #170: the shell's reserve, the audio block's last bytes, after PCM
 * ([SCRATCH|BUFFERING|PCM|RESERVE]). Nothing playing reads or writes
 * them, so a shrink while playing (or paused) cuts them off the block's
 * end in place (shrink_callback()): no stop, no restart, no gap, and Now
 * Playing never sees "stopped". Carved again at every buffer setup
 * (audio_reset_buffer_noalloc()); written on the CPU only (buflib's walk,
 * the audio thread's setup). Sized from the while-playing allocations
 * (docs/changes-from-rockbox.md 3.7): the power log's ring 7,160,
 * an AB book block 11,344, the viz overlay piece 8,240, menu states and
 * buflib's handle-table growth; the 58,368 B Now Playing block (made
 * once, on the first Now Playing) fits too. */
#define AUDIO_SHELL_RESERVE (96*1024)   /* 64 KB, and a queue changed under
                                         * the song (lib_queue_around()) */
static size_t audio_res_left;

size_t audio_shell_reserve(void)
{
    return audiobuf_handle > 0 ? audio_res_left : 0;
}
#endif
#define AUDIO_BUFFER_RESERVE (256*1024)
static size_t filebuflen;


size_t audio_buffer_size(void)
{
    if (audiobuf_handle > 0)
        return filebuflen - AUDIO_BUFFER_RESERVE;
    return 0;
}

size_t audio_buffer_available(void)
{
    size_t size = 0;
    size_t core_size = core_available();
    if (audiobuf_handle > 0) /* if allocated return what we can give */
        size = filebuflen - AUDIO_BUFFER_RESERVE - 128;
    return MAX(core_size, size);
}

#ifdef HAVE_ALBUMART
static void clear_last_folder_album_art(void)
{
    if(last_folder_aa_path[0] == 0)
        return;

    last_folder_aa_path[0] = 0;
    FOREACH_ALBUMART(i)
    {
        bufclose(last_folder_aa_hid[i]);
        last_folder_aa_hid[i] = 0;
    }
}
#endif

/* Set up the audio buffer for playback
 * filebuflen must be pre-initialized with the maximum size */
static void audio_reset_buffer_noalloc(
    void *filebuf)
{
    /*
     * Layout audio buffer as follows:
     * [|SCRATCH|BUFFERING|PCM]
     */
    logf("%s()", __func__);

    /* If the setup of anything allocated before the file buffer is
       changed, do check the adjustments after the buffer_alloc call
       as it will likely be affected and need sliding over */
    size_t allocsize;
#ifdef HAVE_IPOD_UI
    /* #170: the shell's reserve at the very end, past PCM, whenever the
     * rest still holds PCM, scratch and buffering's own minimum */
    audio_res_left = filebuflen >= AUDIO_SHELL_RESERVE + pcmbuf_size_reqd()
                                   + scratch_mem_size() + AUDIO_BUFFER_RESERVE
                     ? AUDIO_SHELL_RESERVE : 0;
    filebuflen -= audio_res_left;
#endif
    /* Subtract whatever the pcm buffer says it used plus the guard
       buffer */
    allocsize = pcmbuf_init(filebuf + filebuflen);

    /* Make sure filebuflen is a pointer sized multiple after
       adjustment */
    allocsize = ALIGN_UP(allocsize, sizeof (intptr_t));
    if (allocsize > filebuflen)
        goto bufpanic;

    filebuflen -= allocsize;

    /* Scratch memory */
    allocsize = scratch_mem_size();
    if (allocsize > filebuflen)
        goto bufpanic;

#ifdef HAVE_IPOD_UI
    np_pb_ab_write_begin(NP_AB_SLOT_ALL); /* the tables move (D2) */
#endif
    scratch_mem_init(filebuf);
#ifdef HAVE_IPOD_UI
    np_pb_ab_write_end(NP_AB_SLOT_ALL);
#endif
    filebuf += allocsize;
    filebuflen -= allocsize;

#ifdef HAVE_ALBUMART
    clear_last_folder_album_art();
#endif

    buffering_reset(filebuf, filebuflen);

    buffer_state = AUDIOBUF_STATE_INITIALIZED;

#if defined(ROCKBOX_HAS_LOGF) && defined(LOGF_ENABLE)
    /* Make sure everything adds up - yes, some info is a bit redundant but
       aids viewing and the summation of certain variables should add up to
       the location of others. */
    {
        logf("fbuf:   %08X", (unsigned)filebuf);
        logf("fbufe:  %08X", (unsigned)(filebuf + filebuflen));
        logf("sbuf:   %08X", (unsigned)audio_scratch_memory);
        logf("sbufe:  %08X", (unsigned)(audio_scratch_memory + allocsize));
    }
#endif

    return;

bufpanic:
    panicf("%s(): EOM (%zu > %zu)", __func__, allocsize, filebuflen);
}

/* Buffer must not move. */
static int shrink_callback(int handle, unsigned hints, void* start, size_t old_size)
{
    struct queue_event ev;
    static const long filter_list[][2] =
    {
        /* codec messages */
        { Q_AUDIO_PLAY, Q_AUDIO_PLAY },
    };

    static struct audio_resume_info resume;

    bool give_up = false;
#ifdef HAVE_IPOD_UI
    /* #170: playing or paused, the allocation comes out of the reserve
     * past PCM: the block's end is cut in place (data unmoved; buflib
     * finds the bytes after the block, or compacts into them). Stopped,
     * the old path below re-carves the reserve whole. */
    if (audio_res_left && (audio_status() & AUDIO_STATUS_PLAY))
    {
        size_t take = ALIGN_UP(hints & BUFLIB_SHRINK_SIZE_MASK,
                               sizeof (intptr_t));

        if (take && take <= audio_res_left && take < old_size)
        {
            core_shrink(handle, start, old_size - take);
            audio_res_left -= take;
            audiobuf_total = old_size - take;
            ui_log("audio", "reserve take want=%u left=%u status=%d",
                   (unsigned)take, (unsigned)audio_res_left, audio_status());
            return BUFLIB_CB_OK;
        }
        ui_log("audio", "reserve short want=%u left=%u",
               (unsigned)take, (unsigned)audio_res_left);
    }
    /* fb-stall: an allocation is taking memory from playback (playing: a
     * stop and restart, a gap of seconds). Logged on the device too
     * (ipodui.log), with the allocating thread. */
    ui_log("audio", "shrink want=%u status=%d thread=%x",
           (unsigned)(hints & BUFLIB_SHRINK_SIZE_MASK), audio_status(),
           thread_self());
    /* 4gh-b5 (developer builds): the heap walked before and after every
     * audio-buffer shrink (buflib's state is whole inside its callback) */
    heapchk_at("shrink<");
#endif

    /* filebuflen is, at this point, the buffering.c buffer size,
     * i.e. the audiobuf except voice, scratch mem, pcm, ... */
    ssize_t extradata_size = old_size - filebuflen;
    /* check what buflib requests */
    size_t wanted_size = (hints & BUFLIB_SHRINK_SIZE_MASK);
    ssize_t size = (ssize_t)old_size - wanted_size;

    if ((size - extradata_size) < AUDIO_BUFFER_RESERVE)
    {
        /* check if buflib needs the memory really hard. if yes we give
         * up playback for now, otherwise refuse to shrink to keep at least
         * 256K for the buffering */
        if ((hints & BUFLIB_SHRINK_POS_MASK) == BUFLIB_SHRINK_POS_MASK)
            give_up = true;
        else
            return BUFLIB_CB_CANNOT_SHRINK;
    }


#ifdef HAVE_IPOD_UI
    /* #88 review 3 (M): a paused queue (another thread's allocation,
     * also one arriving during a window restart, which reports paused)
     * is never stopped inside buflib's walk: waiting here would block the
     * allocating thread for the whole restart (seconds on an HDD) while
     * it may hold what the restart needs (a storage job, id3_mutex, a
     * FAT or cache lock), and another thread's core_alloc meanwhile
     * would change the heap under the paused walk. So refuse: this
     * allocation fails as any other out-of-memory, and the window's
     * one-event restart (audio_on_give(): status paused throughout, no
     * events, the spot kept) is posted to free the bytes for a retry. */
    if (!give_up && thread_self() != audio_thread_id
        && audio_status() == (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE))
    {
        bool post = !async_give_posted;

        if (post)
        {
            async_give.bytes = wanted_size;
            async_give.floor = 0;
            async_give.back =
                (hints & BUFLIB_SHRINK_POS_MASK) == BUFLIB_SHRINK_POS_BACK;
            async_give.result = 0;
            async_give.started = async_give.done = 0;
            async_give_posted = true;
            audio_queue_post(Q_AUDIO_GIVE, (intptr_t)&async_give);
        }
        ui_log("audio", "shrink refused paused want=%u give=%s",
               (unsigned)wanted_size, post ? "posted" : "pending");
        return BUFLIB_CB_CANNOT_SHRINK;
    }
#endif
    /* TODO: Do it without stopping playback, if possible */
    struct mp3entry *id3 = audio_current_track();
    unsigned long elapsed = id3->elapsed;
    unsigned long offset = id3->offset;
    /* resume if playing */
    bool playing = (audio_status() == AUDIO_STATUS_PLAY);
#ifdef HAVE_IPOD_UI
    /* ... and if paused: resumed paused, so a shell allocation while the
     * queue is paused (a screen's state on a push) no longer stops it for
     * good (P6 fix round, item 4: PLAY then seemed to stop the queue) */
    bool paused = (audio_status() == (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE));
    if (paused)
        playing = true;
    bool had_wish = pause_posted;   /* #345: replayed after the restart */
    bool had_hold = pause_held;     /* #362: the restart stays quiet */
#endif
    /* There's one problem with stoping and resuming: If it happens in a too
     * frequent fashion, the codecs lose the resume postion and playback
     * begins from the beginning.
     * To work around use queue_post() to effectively delay the resume in case
     * we're called another time. However this has another problem: id3->offset
     * gets zero since playback is stopped. Therefore, try to peek at the
     * queue_post from the last call to get the correct offset. This also
     * lets us conviniently remove the queue event so Q_AUDIO_PLAY is only
     * processed once. */
    bool play_queued = queue_peek_ex(&audio_queue, &ev, QPEEK_REMOVE_EVENTS,
                                     filter_list);

    if (playing && (elapsed > 0 || offset > 0))
    {
        if (play_queued)
            resume = *(struct audio_resume_info *)ev.data;

        /* current id3->elapsed/offset are king */
        if (elapsed > 0)
            resume.elapsed = elapsed;

        if (offset > 0)
            resume.offset = offset;
    }

    /* don't call audio_hard_stop() as it frees this handle */
    if (thread_self() == audio_thread_id)
    {   /* inline case Q_AUDIO_STOP (audio_hard_stop() response
         * if we're in the audio thread */
#ifdef HAVE_IPOD_UI
        quiet_stop = paused;
#endif
        audio_stop_playback();
#ifdef HAVE_IPOD_UI
        quiet_stop = false;
#endif
        queue_clear(&audio_queue);
#ifdef HAVE_IPOD_UI
        pause_posted = false;       /* #345: dropped; replayed below */
        pause_held = false;         /* #362: with it */
#endif
    }
    else
#ifdef HAVE_IPOD_UI
        audio_queue_send(Q_AUDIO_STOP, paused ? 2 : 1);
#else
        audio_queue_send(Q_AUDIO_STOP, 1);
#endif
#ifdef PLAYBACK_VOICE
    voice_stop();
#endif

    /* we should be free to change the buffer now */
    if (give_up)
    {
        buffer_state = AUDIOBUF_STATE_TRASHED;
        audiobuf_handle = core_free(audiobuf_handle);
        return BUFLIB_CB_OK;
    }
    /* set final buffer size before calling audio_reset_buffer_noalloc()
     * (now it's the total size, the call will subtract voice etc) */
    filebuflen = size;
#ifdef HAVE_IPOD_UI
    audiobuf_total = size;
#endif
    switch (hints & BUFLIB_SHRINK_POS_MASK)
    {
        case BUFLIB_SHRINK_POS_BACK:
            core_shrink(handle, start, size);
            audio_reset_buffer_noalloc(start);
            break;
        case BUFLIB_SHRINK_POS_FRONT:
            core_shrink(handle, start + wanted_size, size);
            audio_reset_buffer_noalloc(start + wanted_size);
            break;
    }
#ifdef HAVE_IPOD_UI
    heapchk_at("shrink>");
#endif
    if (playing || play_queued)
    {
        /* post, to make subsequent calls not break the resume position */
        audio_queue_post(Q_AUDIO_PLAY, (intptr_t)&resume);
#ifdef HAVE_IPOD_UI
        if (paused)     /* handled before the restart can sound */
            audio_queue_post(Q_AUDIO_PAUSE, true);
        if (had_wish || pause_posted)
        {   /* #345: a posted PLAY press the stop dropped, after it too */
            pause_posted = true;
            /* #362: a held pause keeps the restart from sounding */
            pause_held = had_hold && pause_wanted;
            audio_queue_post(Q_AUDIO_PAUSE, PAUSE_POSTED);
        }
#endif
    }

    return BUFLIB_CB_OK;
}

#ifdef HAVE_IPOD_UI
static void audio_reset_buffer(void);
#ifdef SIMULATOR
static volatile long sim_give_hold;     /* give_hold <ms> (sim_cmd_maint) */
void sim_audio_give_hold(long ms)
{
    sim_give_hold = ms;
}
/* #345 (load_hold <ms>, sim_cmd_audio): each track load first waits this
 * long, as a load behind a busy disk does; the audio thread reads no
 * events meanwhile */
static volatile long sim_load_hold;
void sim_audio_load_hold(long ms)
{
    sim_load_hold = ms;
}
#endif
/* Q_AUDIO_GIVE (audio thread), one event: a paused queue gives g->bytes
 * from the front of its buffer (or, bytes 0, grows back to all the free
 * memory), and the song restarts at its spot, still paused, silently
 * (quiet_restart). The stop comes first and no buflib walk is around it
 * (another thread may allocate while the stop waits on the codec). The
 * floor is checked again here, where nothing can change the buffer.
 * g->result: 1 done, 0 refused, -1 the restart failed (stopped). */
static void audio_on_give(struct audio_give *g)
{
    static struct audio_resume_info give_resume;
    struct mp3entry *id3;
    size_t bytes = ALIGN_UP(g->bytes, sizeof (intptr_t));
    size_t extra, before = filebuflen;
    long t0 = current_tick;

    g->result = 0;
    if (audiobuf_handle <= 0 || play_status != PLAY_PAUSED)
        return;
    extra = audiobuf_total - filebuflen;    /* scratch, PCM */
    if (bytes && (audiobuf_total < bytes + extra + AUDIO_BUFFER_RESERVE
                  || filebuflen - AUDIO_BUFFER_RESERVE < bytes + g->floor))
    {
        ui_log("audio", "give refused want=%lu audio=%lu floor=%lu",
               (unsigned long)bytes,
               (unsigned long)(filebuflen - AUDIO_BUFFER_RESERVE),
               (unsigned long)g->floor);
        return;
    }
    if (!bytes && core_allocatable() < g->floor)
        return;                     /* regrow: too little to take back */
    id3 = audio_current_track();
    give_resume.elapsed = id3->elapsed;
    give_resume.offset = id3->offset;
    /* L: a shrink keeps the playing book's chapter table (moved with the
     * scratch area below), so Now Playing woken mid-restart still shows
     * chapter progress until the restart's sync. A regrow frees and
     * reallocates the block (buflib may move other handles over it):
     * the table goes, as before, and comes back with the sync. */
    ab_keep_slot = bytes ? audio_ab_slot_of(id3_get(PLAYING_ID3)->audiobook)
                         : -1;
    quiet_restart = true;
    g->started = 1;                 /* the reply may come early now */
    audio_stop_playback();
#ifdef PLAYBACK_VOICE
    voice_stop();
#endif
    heapchk_at("give<");            /* 4gh-b5: the decode stopped */
    if (bytes)
    {
        char *start = core_get_data(audiobuf_handle);
        size_t size = audiobuf_total - bytes;
        char *base = g->back ? start : start + bytes;

        if (ab_keep_slot >= 0)
        {
            /* before core_shrink(): the whole old block is still ours
             * (stopped), and buflib's new headers then land in front of
             * 'base' only; no yield until scratch_mem_init() repoints
             * the playing id3 (inside its seqlock bracket) */
            size_t at = scratch_ab_offset()
                        + (size_t)ab_keep_slot * AB_CH_TABLE_SIZE;

            np_pb_ab_write_begin(ab_keep_slot);
            memmove(base + at, id3_get(PLAYING_ID3)->audiobook,
                    AB_CH_TABLE_SIZE);
            np_pb_ab_write_end(ab_keep_slot);
        }
        /* g->back: buflib's handle-table room */
        core_shrink(audiobuf_handle, base, size);
        audiobuf_total = filebuflen = size;
        audio_reset_buffer_noalloc(base);
    }
    else
        audio_reset_buffer();       /* all the free memory again */
    heapchk_at("give>");
    ab_keep_slot = -1;
    g->result = 1;
#ifdef SIMULATOR
    if (sim_give_hold)              /* events queue up meanwhile */
    {
        long ms = sim_give_hold;

        sim_give_hold = 0;
        ui_log("audio", "give held ms=%ld", ms);
        sleep(ms * HZ / 1000);
    }
#endif
    audio_start_playback(&give_resume, 0);  /* replies to the sender */
    if (play_status == PLAY_STOPPED)
        g->result = -1;             /* nothing playable: logged below */
    quiet_restart = false;
    if (g->result < 0)              /* readers see the stop (L) */
        send_event(PLAYBACK_EVENT_STOP_OR_PAUSE, NULL);
    ui_log("audio", "give %s want=%lu audio=%lu->%lu ms=%ld pos=%lu",
           g->result < 0 ? "FAILED" : bytes ? "done" : "regrow",
           (unsigned long)bytes, (unsigned long)(before - AUDIO_BUFFER_RESERVE),
           (unsigned long)(filebuflen - AUDIO_BUFFER_RESERVE),
           (current_tick - t0) * 1000 / HZ, (unsigned long)give_resume.elapsed);
    g->done = 1;                    /* last write: the sender may go */
}

int audio_buffer_give(struct audio_give *g)
{
    g->result = 0;
    g->started = g->done = 0;
    audio_queue_send(Q_AUDIO_GIVE, (intptr_t)g);
    /* refused (or audio idle: the event was dropped) before the restart
     * began: done at the reply. Once begun, the restart replies early
     * (audio_start_playback()): wait for its last write, no timeout, so
     * the handler never writes into a frame that is gone (L) */
    if (g->started)
        while (!g->done)
            sleep(HZ/50);
    return g->result;
}

bool audio_quiet_restart(void)
{
    return quiet_restart;
}
#endif

static struct buflib_callbacks ops = {
    .move_callback = NULL,
    .shrink_callback = shrink_callback,
};

static void audio_reset_buffer(void)
{
    if (audiobuf_handle > 0)
    {
        core_free(audiobuf_handle);
        audiobuf_handle = 0;
    }
    if (core_allocatable() < pcmbuf_size_reqd())
        talk_buffer_set_policy(TALK_BUFFER_LOOSE); /* back off voice buffer */
    audiobuf_handle = core_alloc_maximum(&filebuflen, &ops);
#ifdef HAVE_IPOD_UI
    audiobuf_total = filebuflen;
#endif

    if (audiobuf_handle > 0)
        audio_reset_buffer_noalloc(core_get_data(audiobuf_handle));
    else
    /* someone is abusing core_alloc_maximum(). Fix this evil guy instead of
     * trying to handle OOM without hope */
        panicf("%s(): OOM!\n", __func__);
}

/* Set the buffer margin to begin rebuffering when 'seconds' from empty */
static void audio_update_filebuf_watermark(int seconds)
{
    size_t bytes = 0;

#ifdef HAVE_DISK_STORAGE
    int spinup = storage_spinup_time();

    if (seconds == 0)
    {
        /* By current setting */
        seconds = buffer_margin;
    }
    else
    {
        /* New setting */
        buffer_margin = seconds;

        if (buf_get_watermark() == 0)
        {
            /* Write a watermark only if the audio thread already did so for
               itself or it will fail to set the event and the watermark - if
               it hasn't yet, it will use the new setting when it does */
            return;
        }
    }

    if (spinup)
        seconds += (spinup / HZ) + 1;
    else
        seconds += 5;

    seconds += buffer_margin;
#endif
#if defined(HAVE_STORAGE_POWEROFF) && \
    (!defined(HAVE_DISK_STORAGE) || defined(HAVE_IPOD_UI))
    /* ProkBox #114: the adapter may be powered off between refills, so the
     * refill must start early enough for a power-up and full re-init
     * (STOR_PWR_PWRUP_BUDGET_S) before the buffer runs dry, at the
     * playback speed (pitch x time-stretch), counted as at least 2x so an
     * audiobook sped up after this was set is still covered. #79 (one
     * build): on a solid drive only; a rotating one keeps the disk's
     * formula above (spin-up + 5 s + the anti-skip margin) */
#ifdef HAVE_DISK_STORAGE
    if (ata_disk_isssd())
#else
    (void)seconds;
#endif
    {
        long pct = 100;
#if defined(HAVE_PITCHCONTROL)
        pct = (long)((int64_t)sound_get_pitch() * dsp_get_timestretch()
                     / PITCH_SPEED_100 / PITCH_SPEED_PRECISION);
#endif
        seconds = stor_pwr_refill_secs(1, STOR_PWR_PWRUP_BUDGET_S,
                                       pct < 200 ? 200 : (int)pct);
    }
#elif !defined(HAVE_DISK_STORAGE)
    /* flash storage */
    seconds = 1;
#endif
#if defined(HAVE_IPOD_UI) && defined(HAVE_DISK_STORAGE)
    {   /* #79: the refill lead in use, once per change (the sim tests
         * ipodui-onebuild-disk-* read it) */
        static int wm_logged = -1;
        if (seconds != wm_logged)
        {
            wm_logged = seconds;
            ui_log("audio", "watermark s=%d solid=%d", seconds,
                   ata_disk_isssd());
        }
    }
#endif

    /* Watermark is a function of the bitrate of the last track in the buffer */
    struct track_info info;
    struct mp3entry *id3 = NULL;

    if (track_list_last(0, &info))
        id3 = valid_mp3entry(bufgetid3(info.id3_hid));

    if (id3)
    {
        if (!rbcodec_format_is_atomic(id3->codectype))
        {
            bytes = id3->bitrate * (1000/8) * seconds;
        }
        else
        {
            /* Bitrate has no meaning to buffering margin for atomic audio -
               rebuffer when it's the only track left unless it's the only
               track that fits, in which case we should avoid constant buffer
               low events */
            if (track_list_count() > 1)
                bytes = buf_filesize(info.audio_hid) + 1;
        }
    }
    else
    {
        /* Then set the minimum - this should not occur anyway */
        logf("fwmark: No id3 for last track (f=%d:c=%d:l=%d)",
             track_list.first_hid, track_list.current_hid, track_list.last_hid);
    }

    /* Actually setting zero disables the notification and we use that
       to detect that it has been reset */
    buf_set_watermark(MAX(bytes, 1));
    logf("fwmark: %zu", bytes);
}


/** -- Track change notification -- **/

/* Check the pcmbuf track changes and return write the message into the event
   if there are any */
static inline bool audio_pcmbuf_track_change_scan(void)
{
    if (track_change.out != track_change.in)
    {
        track_change.out++;
        return true;
    }

    return false;
}

/* Clear outstanding track change posts */
static inline void audio_pcmbuf_track_change_clear(void)
{
    track_change.out = track_change.in;
}

/* Post a track change notification - called by audio ISR */
static inline void audio_pcmbuf_track_change_post(void)
{
    track_change.in++;
}

#ifdef HAVE_IPOD_UI
/* #298: the PCM side's notice (the FIQ's, on the COP in layout A, which
 * may not post) wakes the audio thread from the CPU's tick, within one
 * tick, instead of waiting for its 100 ms poll: the skip after a silent
 * failure waited that long with the buffer dry, and every change's Now
 * Playing switch up to that long. A compare per tick; the thread wakes
 * only when the counter moved, so nothing new wakes it idle or paused. */
static void audio_track_change_tick(void)
{
    if (as_kick_due(track_change.in, &tc_kicked))
        audio_queue_post(Q_AUDIO_TC_KICK, 0);
}
#endif


/** --- Helper functions --- **/

/* Removes messages that might end up in the queue before or while processing
   a manual track change. Responding to them would be harmful since they
   belong to a previous track's playback period. Anything that would generate
   the stale messages must first be put into a state where it will not do so.
 */
static void audio_clear_track_notifications(void)
{
    static const long filter_list[][2] =
    {
        /* codec messages */
        { Q_AUDIO_CODEC_SEEK_COMPLETE, Q_AUDIO_CODEC_COMPLETE },
        /* track change messages */
        { Q_AUDIO_TRACK_CHANGED, Q_AUDIO_TRACK_CHANGED },
    };

    const int filter_count = ARRAYLEN(filter_list) - 1;

    /* Remove any pcmbuf notifications */
    pcmbuf_monitor_track_change(false);
    audio_pcmbuf_track_change_clear();

    /* Scrub the audio queue of the old mold */
    while (queue_peek_ex(&audio_queue, NULL,
                         filter_count | QPEEK_REMOVE_EVENTS,
                         filter_list))
    {
        yield(); /* Not strictly needed, per se, ad infinitum, ra, ra */
    }
}

/* Takes actions based upon track load status codes */
static void audio_handle_track_load_status(int trackstat)
{
    switch (trackstat)
    {
    case LOAD_TRACK_ERR_NO_MORE:
        if (track_list_count() > 0)
            break;

    case LOAD_TRACK_ERR_START_CODEC:
#ifdef HAVE_IPOD_UI
        /* #281: nothing was decoded: counts as a silent failure */
        audio_queue_post(Q_AUDIO_CODEC_COMPLETE, CODEC_ERROR_SILENT);
#else
        audio_queue_post(Q_AUDIO_CODEC_COMPLETE, CODEC_ERROR);
#endif
        break;

    default:
        break;
    }
}

void allocate_playback_log(void) INIT_ATTR;
void allocate_playback_log(void)
{
    int fd;
    char filename[MAX_PATH];

    if (!global_settings.playback_log)
        return;

#if (CONFIG_STORAGE & STORAGE_ATA)
    if (playback_log_handle == 0)
    {
        playback_log_handle = core_alloc(PLAYBACK_LOG_BUFSZ);
        if (playback_log_handle > 0)
        {
            DEBUGF("%s Allocated %d bytes\n", __func__, PLAYBACK_LOG_BUFSZ);
            char *buf = core_get_data(playback_log_handle);
            buf[0] = '\0';
        }
    }
#endif

    while (1)
    {
        DEBUGF("Opening %s \n", PLAYBACK_LOG_PATH);
        fd = open(PLAYBACK_LOG_PATH, O_WRONLY|O_CREAT|O_APPEND, 0666);
        if (fd >= 0)
        {
            /* check if the playback log is excessive */
            if (lseek(fd, 0, SEEK_END) > PLAYBACK_LOG_MAX_FILESZ_BYTES)
            {
                close(fd);
                create_numbered_filename(filename, ROCKBOX_DIR, "playback_",
                                         ".log", 4 IF_CNFN_NUM_(, NULL));
                DEBUGF("Renaming %s => %s\n", PLAYBACK_LOG_PATH, filename);
                if (rename(PLAYBACK_LOG_PATH, filename) < 0)
                    break; /*failure*/
                continue;
            }
            else
            {
#if CONFIG_RTC
                create_datetime_filename(filename, "", " Time ", "", false);
                fdprintf(fd, "# Started Ver. %s %s\n", rbversion, filename);
#else
                fdprintf(fd, "# Started Ver. %s\n", rbversion);
#endif
            }
            close(fd);
        }
        break;
    }
}

void add_playbacklog(struct mp3entry *id3)
{
    if (!global_settings.playback_log)
        return;
    unsigned long timestamp = 0;
    ssize_t used = 0;
#if (CONFIG_STORAGE & STORAGE_ATA)
    ssize_t bufsz = 0;
    char *buf = NULL;
    /* if the user just enabled playback logging rather than stopping playback
     * to allocate a buffer or if buffer too large just flush direct to disk
     * buffer will attempt to be allocated next start-up */
    if (playback_log_handle > 0)
    {
        buf = core_get_data(playback_log_handle);
        used = strlen(buf);
        if (used < PLAYBACK_LOG_BUFSZ)
        {
            bufsz = PLAYBACK_LOG_BUFSZ - used;
            buf += used;
        }
        DEBUGF("%s Used %lu Remain: %lu\n", __func__, used, bufsz);
    }
#endif
    if (id3 && id3->elapsed > PLAYBACK_LOG_MIN_ELAPSED_MS)
    {
#if     CONFIG_RTC
        timestamp = mktime(get_time());
#else
        timestamp = current_tick * (1000 / HZ); /* milliseconds */
#endif
#if (CONFIG_STORAGE & STORAGE_ATA)
        if (buf)  /* we have a buffer allocd from core */
        {
            /*10:10:10:MAX_PATH\n*/
            ssize_t entrylen = snprintf(buf, bufsz,"%lu:%ld:%ld:%s\n",
                    timestamp, (long)id3->elapsed, (long)id3->length, id3->path);

            if (entrylen < bufsz)
            {
                DEBUGF("BUFFERED: time: %lu elapsed %ld/%ld saving file: %s\n",
                    timestamp, (long)id3->elapsed, (long)id3->length, id3->path);
                return; /* succeed or snprintf fail return */
            }
            buf[0] = '\0';
        }
        /* that didn't fit, flush buffer & write this entry to disk */
#endif
    }
    else
        id3 = NULL;

    if (id3 || used > 0) /* flush */
    {
        DEBUGF("Opening %s \n", PLAYBACK_LOG_PATH);
        int fd = open(PLAYBACK_LOG_PATH, O_WRONLY|O_CREAT|O_APPEND, 0666);
        if (fd < 0)
        {
            return; /* failure */
        }
#if (CONFIG_STORAGE & STORAGE_ATA)
        if (buf) /* we have a buffer allocd from core */
        {
            buf = core_get_data_pinned(playback_log_handle); /* we might yield - pin it*/
            write(fd, buf, used);
            DEBUGF("%s Writing %lu bytes of buf:\n%s\n", __func__, used, buf);
            buf[0] = '\0';
            core_put_data_pinned(buf);
        }
#endif
        if (id3)
        {
            /* we have the timestamp from when we tried to add to buffer */
            DEBUGF("LOGGED: time: %lu elapsed %ld/%ld saving file: %s\n",
                    timestamp, (long)id3->elapsed, (long)id3->length, id3->path);
            fdprintf(fd, "%lu:%ld:%ld:%s\n",
                    timestamp, (long)id3->elapsed, (long)id3->length, id3->path);
        }

        close(fd);
        return;
    }
}

/* Send track events that use a struct track_event for data */
static void send_track_event(unsigned int id, unsigned int flags,
                             struct mp3entry *id3)
{
    if (id3 == id3_get(PLAYING_ID3))
        flags |= TEF_CURRENT;

    send_event(id, &(struct track_event){ .flags = flags, .id3 = id3 });
}

/* Announce the end of playing the current track */
static void audio_playlist_track_finish(void)
{
    struct mp3entry *ply_id3 = id3_get(PLAYING_ID3);
    struct mp3entry *id3 = valid_mp3entry(ply_id3);

    playlist_update_resume_info(filling == STATE_ENDED ? NULL : id3);
    if (id3)
    {
        add_playbacklog(id3);
        send_track_event(PLAYBACK_EVENT_TRACK_FINISH,
                         track_event_flags, id3);
    }
}

/* Announce the beginning of the new track */
static void audio_playlist_track_change(void)
{
    struct mp3entry *id3 = valid_mp3entry(id3_get(PLAYING_ID3));

#ifdef HAVE_IPOD_UI
    if (quiet_restart)
        id3 = NULL;     /* the same track, restarted: no change event */
#endif
    if (id3)
    {
        send_track_event(PLAYBACK_EVENT_TRACK_CHANGE,
                         track_event_flags, id3);
        iap_on_track_playback_index(playlist_get_display_index() - 1, false);
    }

    position_key = pcmbuf_get_position_key();

    playlist_update_resume_info(id3);
}

/* Change the data for the next track and send the event */
static void audio_update_and_announce_next_track(const struct mp3entry *id3_next)
{
    id3_write_locked(NEXTTRACK_ID3, id3_next);
    send_track_event(PLAYBACK_EVENT_NEXTTRACKID3_AVAILABLE,
                     0,  id3_get(NEXTTRACK_ID3));
}

/* Bring the user current mp3entry up to date and set a new offset for the
   buffered metadata */
static void playing_id3_sync(struct track_info *user_infop, struct audio_resume_info *resume_info, bool skip_resume_adjustments)
{
    id3_mutex_lock();

    struct mp3entry *id3 = bufgetid3(user_infop->id3_hid);

    pcm_play_lock();

    if (id3)
    {
        if (resume_info)
        {
            id3->elapsed = resume_info->elapsed;
            id3->offset = resume_info->offset;
        }
        id3->skip_resume_adjustments = skip_resume_adjustments;
    }

#ifdef HAVE_IPOD_UI
    /* P6: on a start the first sync runs before buf_read_audiobook() has
     * read the table; when this sync gives the playing id3 its table, it
     * is a write to what Now Playing reads (same track, new table): bump
     * that slot's seq so a snapshot taken in between is re-taken */
    const struct audiobook_chapters *ab_new = id3 ? id3->audiobook : NULL;
    int ab_slot = ab_new != id3_get(PLAYING_ID3)->audiobook ?
        audio_ab_slot_of(ab_new) : -1;
    if (ab_slot >= 0)
        np_pb_ab_write_begin(ab_slot);
#endif
    id3_write(PLAYING_ID3, id3);
#ifdef HAVE_IPOD_UI
    if (ab_slot >= 0)
        np_pb_ab_write_end(ab_slot);
#endif

    if (!resume_info && id3)
    {
        id3->offset = 0;
        id3->elapsed = 0;
        id3->skip_resume_adjustments = false;
    }

    pcm_play_unlock();

    id3_mutex_unlock();
}

/* Wipe-out track metadata - current is optional */
static void wipe_track_metadata(bool current)
{
    id3_mutex_lock();

    if (current)
        id3_write(PLAYING_ID3, NULL);

    id3_write(NEXTTRACK_ID3, NULL);
    id3_write(UNBUFFERED_ID3, NULL);

    id3_mutex_unlock();
}

/* Called when buffering is completed on the last track handle */
static void filling_is_finished(void)
{
    logf("last track finished buffering");

    /* There's no more to load or watch for */
    buf_set_watermark(0);
    filling = STATE_FINISHED;
}

/* Stop the codec decoding or waiting for its data to be ready - returns
   'false' if the codec ended up stopped */
static bool halt_decoding_track(bool stop)
{
    /* If it was waiting for us to clear the buffer to make a rebuffer
       happen, it should cease otherwise codec_stop could deadlock waiting
       for the codec to go to its main loop - codec's request will now
       force-fail */
    bool retval = false;

    buf_signal_handle(ci.audio_hid, true);

    if (stop)
        codec_stop();
    else
        retval = codec_pause();

    audio_clear_track_notifications();

    /* We now know it's idle and not waiting for buffered data */
    buf_signal_handle(ci.audio_hid, false);

    codec_skip_pending = false;
    codec_seeking = false;
    pause_on_track_change = false;
    return retval;
}

/* Wait for any in-progress fade to complete */
static void audio_wait_fade_complete(void)
{
    /* Just loop until it's done */
    while (pcmbuf_fading())
        sleep(0);
}

/* End the ff/rw mode */
static void audio_ff_rewind_end(void)
{
    /* A seamless seek (not calling audio_pre_ff_rewind) skips this
       section */
    if (ff_rw_mode)
    {
        ff_rw_mode = false;

        if (codec_seeking)
        {
            /* Clear the buffer */
            pcmbuf_play_stop();
            audio_pcmbuf_sync_position();
        }

        if (play_status != PLAY_PAUSED
#ifdef HAVE_IPOD_UI
            && !pause_held          /* #362: a held pause stays quiet */
#endif
            )
        {
            /* Seeking-while-playing, resume PCM playback */
            pcmbuf_pause(false);
        }
    }
}

/* Complete the codec seek */
static void audio_complete_codec_seek(void)
{
    /* If a seek completed while paused, 'paused' is true.
     * If seeking from seek mode, 'ff_rw_mode' is true. */
    if (codec_seeking)
    {
        audio_ff_rewind_end();
        codec_seeking = false; /* set _after_ the call! */
    }
    /* else it's waiting and we must repond */
}

/* Get the current cuesheet pointer */
static inline struct cuesheet * get_current_cuesheet(void)
{
    return audio_scratch_memory->curr_cue;
}

/* Read the cuesheet from the buffer */
static void buf_read_cuesheet(int handle_id)
{
    struct cuesheet *cue = get_current_cuesheet();

    if (!cue || handle_id < 0)
        return;

    bufread(handle_id, sizeof (struct cuesheet), cue);
}

/* Read the current track's chapter table into persistent scratch memory and
   point the buffered id3 at it. The metadata parser only counted chapters;
   the table is read here, into memory owned by the audio thread, so nothing
   is shared with other get_metadata() callers (e.g. the tagcache thread). */
#ifdef HAVE_IPOD_UI
#define buf_read_audiobook buf_read_audiobook_table
#endif
#ifndef HAVE_IPOD_UI
static void buf_read_audiobook(struct mp3entry *track_id3)
{
    struct audiobook_chapters *ab = audio_scratch_memory->curr_ab;
#else
static void buf_read_audiobook(struct mp3entry *track_id3,
                               struct audiobook_chapters *ab)
{
#endif
    track_id3->audiobook = NULL;
    if (!ab)
        return;

    ab->chapter_count = 0;
    ab->curr_chapter_idx = 0;

    if (track_id3->chapter_count <= 0)
        return;

    int fd = open(track_id3->path, O_RDONLY);
    if (fd < 0)
        return;

    if (metadata_read_chapters(fd, track_id3, ab) > 0)
        track_id3->audiobook = ab;
    else
        ab->chapter_count = 0;

    close(fd);
}
#ifdef HAVE_IPOD_UI
#undef buf_read_audiobook
int audio_ab_slot_of(const void *ab)
{
    if (ab && audio_scratch_memory)
        for (int i = 0; i < NP_AB_SLOTS; i++)
            if (ab == audio_scratch_memory->ab_slot[i])
                return i;
    return -1;
}

/* P6 Rev 1 item 3: fill the slot the playing id3 does NOT reference, so
 * the table the user hears is never rewritten under Now Playing (the
 * new id3 points at its slot only once id3_write(PLAYING_ID3) runs, after
 * the yields in audio_start_codec() / id3_mutex_lock()). Readers check
 * identity (the slot audio_current_track()->audiobook references, with
 * the track id unchanged) first and this slot's seq (odd while it is
 * rewritten) second. Only the user-current track is read (never buffer-
 * ahead), so one spare slot is enough. */
static void buf_read_audiobook(struct mp3entry *track_id3)
{
    static int last_slot = NP_AB_SLOTS - 1;
    int slot = audio_ab_slot_of(id3_get(PLAYING_ID3)->audiobook);
    /* the other one; with no table playing (a start or restart), either
     * is free: alternate anyway, so consecutive writes never share one */
    slot = (slot >= 0 ? slot : last_slot) ^ 1;
    last_slot = slot;
    struct audiobook_chapters *ab = audio_scratch_memory->ab_slot[slot];

    np_pb_ab_write_begin(slot);
    buf_read_audiobook_table(track_id3, ab);
    np_pb_ab_write_end(slot);
    if (ab && track_id3->audiobook)
        UPDATE_TRACE(AB_TR_SLOT_W, slot, ab->chapter_count, ab->cut);
}
#endif

/* Backend to peek/current/next track metadata interface functions -
   fill in the mp3entry with as much information as we may obtain about
   the track at the specified offset from the user current track -
   returns false if no information exists with us */
static bool audio_get_track_metadata(int offset, struct mp3entry *id3)
{
    if (play_status == PLAY_STOPPED)
        return false;

    if (id3->path[0] != '\0')
        return true; /* Already filled */

    struct track_info info;

    if (!track_list_user_current(offset, &info))
    {
        struct mp3entry *ub_id3 = id3_get(UNBUFFERED_ID3);

        if (offset > 0 && track_list_user_current(offset - 1, NULL))
        {
            /* Try the unbuffered id3 since we're moving forward */
            if (ub_id3->path[0] != '\0')
            {
                copy_mp3entry(id3, ub_id3);
                return true;
            }
        }
    }
    else if (bufreadid3(info.id3_hid, id3))
    {
        id3->cuesheet = NULL;
        id3->audiobook = NULL;
        return true;
    }

    /* We didn't find the ID3 metadata, so we fill it with the little info we
       have and return that */

    char path[MAX_PATH+1];
    if (playlist_peek(offset, path, sizeof (path))
#ifdef HAVE_IPOD_UI
        /* #109: an unresolvable database slot has no name to show */
        && !dbq_is_sentinel(path)
#endif
       )
    {
#if defined(HAVE_TC_RAMCACHE) && defined(HAVE_DIRCACHE)
        /* Try to get it from the database */
        if (!tagcache_fill_tags(id3, path))
#endif
        {
            /* By now, filename is the only source of info */
            fill_metadata_from_path(id3, path);
        }

        return true;
    }

    wipe_mp3entry(id3);

    return false;
}

/* Get resume rewind adjusted progress from the ID3 */
static void resume_rewind_adjust_progress(const struct mp3entry *id3,
                                          unsigned long *elapsed,
                                          unsigned long *offset)
{
    unsigned int rewind = MAX(global_settings.resume_rewind, 0);
    unsigned long d_e = rewind*1000;
    *elapsed = id3->elapsed - MIN(id3->elapsed, d_e);
    unsigned long d_o = rewind * id3->bitrate * (1000/8);
    *offset = id3->offset - MIN(id3->offset, d_o);
}

/* Get the codec into ram and initialize it - keep it if it's ready */
#ifdef HAVE_IPOD_UI
/* 0.8.3: one track start's timeline, from the play request to the first
 * PCM, one "audio start" line (an owner's MP3 took long to start):
 *   stop:  request -> the start's fill begins (the previous stop, a
 *          flush; a format change's restart re-marks it: rs counts them)
 *   fill:  -> the first track's codec load is asked for (its data and
 *          metadata buffered)
 *   codec: -> the first decoded samples ask pcmbuf for room (the codec
 *          loaded, placed on its core, the first frames decoded); a
 *          second line: ld, codec_load()'s own ms (the image read and
 *          relocated), tag, the first frame's offset (bytes of tags
 *          before the audio), buf, the bytes buffered at the first
 *          samples (KB)
 *   pre:   -> the PCM starts (the prefill to its level)
 * p083-codecload (an Opus start's codec= was 15 s): two more lines split
 * the codec phase. "start t", the ms from its start (mark 2) at which each
 * step was first reached: un, the old codec unloaded (a format change);
 * ld, the new one loaded; go, codec_go() (after a resume's statistics
 * lookup); run, the codec thread took the run; pst, the run posted to the
 * COP (or started on the CPU); in, the CPU served the codec's first input
 * call (read, request, advance or seek); '-' a step not reached. "start
 * in": n, the input calls the CPU served before the first samples, ms
 * their sum and max the longest (waits on buffering, or on a COP the cost
 * of each round trip: n in the thousands is a codec reading by the byte),
 * ev, the ms the audio thread spent in the track's statistics lookup
 * (tagtree_buffer_event, a database walk for a name it has not seen)
 * All on the CPU; only a start that audio_play() asked for is timed */
static uint32_t st_t[4];
static uint8_t st_on, st_restarts;
static uint32_t st_load_us;     /* codec_load()'s own time (the image) */
static uint32_t st_tag;         /* the track's first frame offset (tags) */
static uint32_t st_buf;         /* bytes buffered at the first samples */
static uint32_t st_s[STS_COUNT];    /* the codec phase's steps (times) */
static uint32_t st_in_n, st_in_us, st_in_max;   /* input calls served */
static uint32_t st_ev_us;       /* the statistics lookup (audio thread) */

static uint32_t st_now(void)
{
#ifdef USEC_TIMER
    return USEC_TIMER;
#else
    return (uint32_t)current_tick * (1000000 / HZ);
#endif
}

void audio_start_trace_mark(int k)
{
    if (!st_on || k < 1 || k > 3)
        return;
    if (k == 1 && st_t[1])
        st_restarts++;              /* a restart (format change) */
    if (k == 3 && st_t[3])
        return;                     /* the first request only */
    if (k == 3)
        st_buf = buf_used();
    st_t[k] = st_now();
}

/* the first time each step of the codec phase is reached */
void audio_start_trace_step(int step)
{
    if (!st_on || st_t[3] || step < 0 || step >= STS_COUNT || st_s[step])
        return;
    st_s[step] = st_now() | 1;      /* 0 is "not reached" */
}

/* An input call the CPU serves for the codec: 0 when no start is timed
 * (the call then costs this check only), else its start time */
uint32_t audio_start_trace_in_begin(void)
{
    if (!st_on || st_t[3])
        return 0;
    return st_now() | 1;
}

void audio_start_trace_in_end(uint32_t t0)
{
    uint32_t us;

    if (!t0 || !st_on || st_t[3])
        return;
    if (!st_s[STS_IN])
        st_s[STS_IN] = t0;
    us = st_now() - (t0 & ~1u);     /* the mark's own bit off: no wrap */
    st_in_n++;
    st_in_us += us;
    if (us > st_in_max)
        st_in_max = us;
}

/* "start t" field k: the ms from mark 2, or -1 for a step not reached */
static long st_step_ms(int k)
{
    if (!st_s[k] || !st_t[2])
        return -1;
    return (long)((st_s[k] - st_t[2]) / 1000);
}

/* A start asked for whose first sound isn't out yet (the library's walk
 * leaves it the disk) */
bool audio_starting(void)
{
    return st_on && st_now() - st_t[0] < 10*1000*1000;  /* not one given up */
}

void audio_start_trace_pcm(void)
{
    uint32_t now = st_now(), t0;

    if (!st_on)
        return;
    st_on = 0;
    t0 = st_t[0];
    if (!st_t[1]) st_t[1] = t0;
    if (!st_t[2]) st_t[2] = st_t[1];
    if (!st_t[3]) st_t[3] = st_t[2];
    ui_log("audio", "start ms=%lu stop=%lu fill=%lu codec=%lu pre=%lu rs=%u",
           (unsigned long)(now - t0) / 1000,
           (unsigned long)(st_t[1] - t0) / 1000,
           (unsigned long)(st_t[2] - st_t[1]) / 1000,
           (unsigned long)(st_t[3] - st_t[2]) / 1000,
           (unsigned long)(now - st_t[3]) / 1000,
           (unsigned)st_restarts);
    ui_log("audio", "start ld=%lu tag=%lu buf=%luK",
           (unsigned long)st_load_us / 1000, (unsigned long)st_tag,
           (unsigned long)st_buf / 1024);
    ui_log("audio", "start t un=%ld ld=%ld go=%ld run=%ld pst=%ld in=%ld",
           st_step_ms(STS_UNLOAD), st_step_ms(STS_LOAD), st_step_ms(STS_GO),
           st_step_ms(STS_RUN), st_step_ms(STS_POST), st_step_ms(STS_IN));
    ui_log("audio", "start in n=%lu ms=%lu max=%lu ev=%lu",
           (unsigned long)st_in_n, (unsigned long)st_in_us / 1000,
           (unsigned long)st_in_max / 1000, (unsigned long)st_ev_us / 1000);
}

/* the statistics lookup's time, around PLAYBACK_EVENT_TRACK_BUFFER */
static void st_send_buffer_event(struct mp3entry *id3)
{
    uint32_t t = st_on ? st_now() : 0;

    send_track_event(PLAYBACK_EVENT_TRACK_BUFFER, 0, id3);
    if (t && st_on)
        st_ev_us += st_now() - t;
}
#endif

static bool audio_init_codec(struct track_info *track_infop,
                             struct mp3entry *track_id3)
{
    int codt_loaded = get_audio_base_codec_type(codec_loaded());
    int hid = ERR_HANDLE_NOT_FOUND;

#ifdef HAVE_IPOD_UI
    if (st_on && !st_t[2])
    {
        audio_start_trace_mark(2);  /* 0.8.3: the fill is done */
        st_tag = track_id3->first_frame_offset;
    }
#endif
    if (codt_loaded != AFMT_UNKNOWN)
    {
        int codt = get_audio_base_codec_type(track_id3->codectype);

        if (codt == codt_loaded)
        {
            /* Codec is the same base type */
            logf("Reusing prev. codec: %d", track_id3->codectype);
#ifdef HAVE_CODEC_BUFFERING
            /* Close any buffered codec (we could have skipped directly to a
               format transistion that is the same format as the current track
               and the buffered one is no longer needed) */
            bufclose(track_infop->codec_hid);
            track_infop->codec_hid = ERR_HANDLE_NOT_FOUND;
            track_info_sync(track_infop);
#endif /* HAVE_CODEC_BUFFERING */
            return true;
        }
        else
        {
            /* New codec - first make sure the old one's gone */
            logf("Removing prev. codec: %d", codt_loaded);
            codec_unload();
#ifdef HAVE_IPOD_UI
            audio_start_trace_step(STS_UNLOAD);
#endif
        }
    }

    logf("New codec: %d/%d", track_id3->codectype, codec_loaded());

#ifdef HAVE_CODEC_BUFFERING
    /* Codec thread will close the handle even if it fails and will load from
       storage if hid is not valid or the buffer load fails */
    hid = track_infop->codec_hid;
    track_infop->codec_hid = ERR_HANDLE_NOT_FOUND;
    track_info_sync(track_infop);
#endif

#ifdef HAVE_IPOD_UI
    if (st_on && !st_load_us)
    {
        bool ok;
        uint32_t t;

        t = st_now();
        ok = codec_load(hid, track_id3->codectype);
        st_load_us = st_now() - t;
        audio_start_trace_step(STS_LOAD);
        return ok;
    }
#endif
    return codec_load(hid, track_id3->codectype);
    (void)track_infop; /* When codec buffering isn't supported */
}

#ifdef HAVE_TAGCACHE
/* Check settings for whether the file should be autoresumed */
enum { AUTORESUMABLE_UNKNOWN = 0, AUTORESUMABLE_TRUE, AUTORESUMABLE_FALSE };
static bool autoresumable(struct mp3entry *id3)
{
    char *path;
    size_t len;
    bool is_resumable;

    if (id3->autoresumable)             /* result cached? */
        return id3->autoresumable == AUTORESUMABLE_TRUE;

    is_resumable = false;

    if (*id3->path)
    {
        for (path = global_settings.autoresume_paths;
             *path;                     /* search terms left? */
             path++)
        {
            if (*path == ':')           /* Skip empty search patterns */
                continue;

            len = strcspn(path, ":");

            /* Note: At this point, len is always > 0 */

            if (strncasecmp(id3->path, path, len) == 0)
            {
                /* Full directory-name matches only.  Trailing '/' in
                   search path OK. */
                if (id3->path[len] == '/' || id3->path[len - 1] == '/')
                {
                    is_resumable = true;
                    break;
                }
            }
            path += len - 1;
        }
    }

    /* cache result */
    id3->autoresumable =
        is_resumable ? AUTORESUMABLE_TRUE : AUTORESUMABLE_FALSE;

    logf("autoresumable: %s is%s resumable",
         id3->path, is_resumable ? "" : " not");

    return is_resumable;
}
#endif  /* HAVE_TAGCACHE */

/* Start the codec for the current track scheduled to be decoded */
static bool audio_start_codec(bool auto_skip)
{
    struct track_info info;
    track_list_current(0, &info);

    struct mp3entry *cur_id3 = valid_mp3entry(bufgetid3(info.id3_hid));

    if (!cur_id3)
        return false;

    buf_pin_handle(info.id3_hid, true);

    if (!audio_init_codec(&info, cur_id3))
    {
        buf_pin_handle(info.id3_hid, false);
        return false;
    }

#ifdef HAVE_IPOD_UI
    /* the window's restart: the spot given, no autoresume, no rewind */
    if (quiet_restart)
        cur_id3->skip_resume_adjustments = true;
#endif
    #ifdef HAVE_TAGCACHE
    bool autoresume_enable = !cur_id3->skip_resume_adjustments
        && (global_settings.autoresume_enable || cur_id3->is_audiobook);
#ifdef HAVE_IPOD_UI
    /* P6 Rev 1 item 1: for a book queue the shell (books.dat) is the only
     * resume authority: no position from the database's stats here, and
     * none from tagtree's buffer event below (it resumes audiobooks on its
     * own, so the position the shell gave is put back after it) */
    bool shell_resume = ab_shell_owns_resume();
    if (shell_resume)
        autoresume_enable = false;
#endif

    if (autoresume_enable && !(cur_id3->elapsed || cur_id3->offset))
    {
        /* Resume all manually selected tracks */
        bool resume = !auto_skip;

        /* Send the "buffer" event to obtain the resume position for the codec */
#ifdef HAVE_IPOD_UI
        st_send_buffer_event(cur_id3);
#else
        send_track_event(PLAYBACK_EVENT_TRACK_BUFFER, 0, cur_id3);
#endif

        if (!resume)
        {
            /* Automatic skip - do further tests to see if we should just
               ignore any autoresume position */
            int autoresume_automatic = global_settings.autoresume_automatic;

            switch (autoresume_automatic)
            {
            case AUTORESUME_NEXTTRACK_ALWAYS:
                /* Just resume unconditionally */
                resume = true;
                break;
            case AUTORESUME_NEXTTRACK_NEVER:
                /* Force-rewind it */
                break;
            default:
                /* Not "never resume" - pass resume filter? */
                resume = autoresumable(cur_id3);
            }
        }

        if (!resume)
        {
            cur_id3->elapsed = 0;
            cur_id3->offset = 0;
        }

        logf("%s: Set resume for %s to %lu %lX", __func__,
             cur_id3->title, cur_id3->elapsed, cur_id3->offset);
    }
#endif /* HAVE_TAGCACHE */

    /* Rewind the required amount - if an autoresume was done, this also rewinds
       that by the setting's amount

       It would be best to have bookkeeping about whether or not the track
       sounded or not since skipping to it or else skipping to it while paused
       and back again will cause accumulation of silent rewinds - that's not
       our job to track directly nor could it be in any reasonable way
     */
    if (!cur_id3->skip_resume_adjustments)
    {
        resume_rewind_adjust_progress(cur_id3, &cur_id3->elapsed, &cur_id3->offset);
        cur_id3->skip_resume_adjustments = true;
    }

    /* Update the codec API with the metadata and track info */
    id3_write(CODEC_ID3, cur_id3);
#ifdef HAVE_IPOD_UI
    /* P6 Rev 1 item 6: the book speed, set before this track's first
     * sample reaches the DSP (the codec thread is between tracks here),
     * so the previous track's tail in the PCM buffer keeps its speed */
    ab_speed_track_start(cur_id3);
#endif

    ci.audio_hid = info.audio_hid;
    ci.filesize = buf_filesize(info.audio_hid);
    buf_set_base_handle(info.audio_hid);

    /* All required data is now available for the codec */
#ifdef HAVE_IPOD_UI
    audio_start_trace_step(STS_GO);
#endif
    codec_go();

#ifdef HAVE_TAGCACHE
    if (!autoresume_enable || cur_id3->elapsed || cur_id3->offset)
#endif
    {
#if defined(HAVE_IPOD_UI) && defined(HAVE_TAGCACHE)
        unsigned long elapsed = cur_id3->elapsed, offset = cur_id3->offset;
#endif
        /* Send the "buffer" event now */
#ifdef HAVE_IPOD_UI
        st_send_buffer_event(cur_id3);
#else
        send_track_event(PLAYBACK_EVENT_TRACK_BUFFER, 0, cur_id3);
#endif
#if defined(HAVE_IPOD_UI) && defined(HAVE_TAGCACHE)
        if (shell_resume)
        {
            cur_id3->elapsed = elapsed;   /* the shell's (0: the start) */
            cur_id3->offset = offset;
        }
#endif
    }

    buf_pin_handle(info.id3_hid, false);
    return true;

    (void)auto_skip; /* ifndef HAVE_TAGCACHE */
}


/** --- Audio thread --- **/

/* Load and parse a cuesheet for the file - returns false if the buffer
   is full */
static bool audio_load_cuesheet(struct track_info *infop,
                                struct mp3entry *track_id3)
{
    struct cuesheet *cue = get_current_cuesheet();
    track_id3->cuesheet = NULL;

    if (cue && infop->cuesheet_hid == ERR_HANDLE_NOT_FOUND)
    {
        /* If error other than a full buffer, then mark it "unsupported" to
           avoid reloading attempt */
        int hid = ERR_UNSUPPORTED_TYPE;
        struct cuesheet_file cue_file;

        if (look_for_cuesheet_file(track_id3, &cue_file))
        {
            hid = bufalloc(NULL, sizeof (struct cuesheet), TYPE_CUESHEET);

            if (hid >= 0)
            {
                void *cuesheet = NULL;
                bufgetdata(hid, sizeof (struct cuesheet), &cuesheet);

                if (parse_cuesheet(&cue_file, (struct cuesheet *)cuesheet))
                {
                    /* Indicate cuesheet is present (while track remains
                       buffered) */
                    track_id3->cuesheet = cue;
                }
                else
                {
                    bufclose(hid);
                    hid = ERR_UNSUPPORTED_TYPE;
                }
            }
        }

        if (hid == ERR_BUFFER_FULL)
        {
            logf("buffer is full for now (%s)", __func__);
            return false;
        }
        else
        {
            if (hid < 0)
                logf("Cuesheet loading failed");

            infop->cuesheet_hid = hid;
        }
    }

    return true;
}

#ifdef HAVE_ALBUMART

void set_albumart_mode(int setting)
{
    if (albumart_mode != -1 &&
        albumart_mode != setting)
        playback_update_aa_dims();
    albumart_mode = setting;
}

static int load_album_art_from_path(char *path, struct bufopen_bitmap_data *user_data, bool is_current_track, int i)
{
    user_data->embedded_albumart = NULL;

    bool same_path = strcmp(last_folder_aa_path, path) == 0;
    if (same_path && last_folder_aa_hid[i] != 0)
        return last_folder_aa_hid[i];

    // To simplify caching logic a bit we keep track only for first AA path
    // If other album arts use different path (like dimension specific arts) just skip caching for them
    bool is_cacheable = i == 0 && (is_current_track || last_folder_aa_path[0] == 0);
    if (!same_path && is_cacheable)
    {
        clear_last_folder_album_art();
        strcpy(last_folder_aa_path, path);
    }
    int hid = bufopen(path, 0, TYPE_BITMAP, user_data);
    if (hid != ERR_BUFFER_FULL && (same_path || is_cacheable))
        last_folder_aa_hid[i] = hid;
    return hid;
}

/* Load any album art for the file - returns false if the buffer is full */
static int audio_load_albumart(struct track_info *infop,
                                struct mp3entry *track_id3, bool is_current_track)
{
    FOREACH_ALBUMART(i)
    {
        struct bufopen_bitmap_data user_data;
        int *aa_hid = &infop->aa_hid[i];
        int hid = ERR_UNSUPPORTED_TYPE;
        bool checked_image_file = false;

        /* albumart_slots may change during a yield of bufopen,
         * but that's no problem */
        if (*aa_hid >= 0 || *aa_hid == ERR_UNSUPPORTED_TYPE ||
            !albumart_slots[i].used)
            continue;

        memset(&user_data, 0, sizeof(user_data));
        user_data.dim = &albumart_slots[i].dim;

        char path[MAX_PATH];
        if(global_settings.album_art == AA_PREFER_IMAGE_FILE)
        {
            if (find_albumart(track_id3, path, sizeof(path),
                          &albumart_slots[i].dim))
            {
                hid = load_album_art_from_path(path, &user_data, is_current_track, i);
            }
            checked_image_file = true;
        }

        /* We can only decode jpeg for embedded AA */
        if (global_settings.album_art != AA_OFF &&
            hid < 0 && hid != ERR_BUFFER_FULL &&
            track_id3->has_embedded_albumart && (track_id3->albumart.type & AA_CLEAR_FLAGS_MASK) == AA_TYPE_JPG)
        {
            if (is_current_track)
                clear_last_folder_album_art();
            user_data.embedded_albumart = &track_id3->albumart;
            hid = bufopen(track_id3->path, 0, TYPE_BITMAP, &user_data);
        }

        if (global_settings.album_art != AA_OFF && !checked_image_file &&
            hid < 0 && hid != ERR_BUFFER_FULL)
        {
            /* No embedded AA or it couldn't be loaded - try other sources */
            if (find_albumart(track_id3, path, sizeof(path),
                              &albumart_slots[i].dim))
            {
                hid = load_album_art_from_path(path, &user_data, is_current_track, i);
            }
        }

        if (hid == ERR_BUFFER_FULL)
        {
            logf("buffer is full for now (%s)", __func__);
            return ERR_BUFFER_FULL;
        }
        else if (hid == ERR_BITMAP_TOO_LARGE){
            logf("image is too large to fit in buffer (%s)", __func__);
            return ERR_BITMAP_TOO_LARGE;
        }
        else
        {
            /* If error other than a full buffer, then mark it "unsupported"
               to avoid reloading attempt */
            if (hid < 0)
            {
                logf("Album art loading failed");
                hid = ERR_UNSUPPORTED_TYPE;
            }
            else
            {
                logf("Loaded album art:%dx%d", user_data.dim->width,
                     user_data.dim->height);
            }

            *aa_hid = hid;
        }
    }

    return true;
}
#endif /* HAVE_ALBUMART */

#ifdef HAVE_CODEC_BUFFERING
/* Load a codec for the file onto the buffer - assumes we're working from the
   currently loading track - not called for the current track */
static bool audio_buffer_codec(struct track_info *track_infop,
                               struct mp3entry *track_id3)
{
    /* This will not be the current track -> it cannot be the first and the
       current track cannot be ahead of buffering -> there is a previous
       track entry which is either current or ahead of the current */
    struct track_info prev_info;
    track_list_last(-1, &prev_info);

    struct mp3entry *prev_id3 = bufgetid3(prev_info.id3_hid);

    /* If the previous codec is the same as this one, there is no need to
       put another copy of it on the file buffer (in other words, only
       buffer codecs at format transitions) */
    if (prev_id3)
    {
        int codt = get_audio_base_codec_type(track_id3->codectype);
        int prev_codt = get_audio_base_codec_type(prev_id3->codectype);

        if (codt == prev_codt)
        {
            logf("Reusing prev. codec: %d", prev_id3->codectype);
            return true;
        }
    }
    /* else just load it (harmless) */

    /* Load the codec onto the buffer if possible */
    const char *codec_fn = get_codec_filename(track_id3->codectype);
    if (!codec_fn)
        return false;

    char codec_path[MAX_PATH+1]; /* Full path to codec */
    codec_get_full_path(codec_path, codec_fn);

    track_infop->codec_hid = bufopen(codec_path, 0, TYPE_CODEC, NULL);

    if (track_infop->codec_hid > 0)
    {
        logf("Buffered codec: %d", track_infop->codec_hid);
        return true;
    }

    return false;
}
#endif /* HAVE_CODEC_BUFFERING */

/* Load metadata for the next track (with bufopen). The rest of the track
   loading will be handled by audio_finish_load_track once the metadata has
   been actually loaded by the buffering thread.

   Each track is arranged in the buffer as follows:
        <id3|[cuesheet|][album art|][codec|]audio>

   The next will not be loaded until the previous succeeds if the buffer was
   full at the time. To put any metadata after audio would make those handles
   unmovable.
*/
static int audio_load_track(void)
{
    struct track_info info;

#if defined(SIMULATOR) && defined(HAVE_IPOD_UI)
    if (sim_load_hold)
    {
        ui_log("audio", "load held ms=%ld", sim_load_hold);
        sleep(sim_load_hold * HZ / 1000);
    }
#endif
    if (track_list.in_progress_hid > 0)
    {
        /* There must be an info pointer if the in-progress id3 is even there */
        if (track_list_last(0, &info) && info.self_hid == track_list.in_progress_hid)
        {
            if (filling == STATE_FILLING)
            {
                /* Haven't finished the metadata but the notification is
                   anticipated to come soon */
                logf("%s:in progress:id=%d", __func__, info.self_hid);
                return LOAD_TRACK_OK;
            }
            else if (filling == STATE_FULL)
            {
                /* Buffer was full trying to complete the load after the
                   metadata finished, so attempt to continue - older handles
                   should have been cleared already */
                logf("%s:finished:id=%d", __func__, info.self_hid);
                filling = STATE_FILLING;
                buffer_event_finished_callback(BUFFER_EVENT_FINISHED, &info.id3_hid);
                return LOAD_TRACK_OK;
            }
        }

        /* Some old, stray buffering message */
        logf("%s:busy:id=%d", __func__, info.self_hid);
        return LOAD_TRACK_ERR_BUSY;
    }

    filling = STATE_FILLING;

    if (!track_list_alloc_info(&info))
    {
        /* List is full so stop buffering tracks - however, attempt to obtain
           metadata as the unbuffered id3 */
        logf("buffer full:alloc");
        filling = STATE_FULL;
    }

    playlist_peek_offset++;

    logf("Buffering track:f=%d:c=%d:l=%d:pk=%d",
         track_list.first_hid, track_list.current_hid, track_list.last_hid,
         playlist_peek_offset);

    /* Get track name from current playlist read position */
    int fd = -1;
    char path_buf[MAX_PATH + 1];
    const char *path;

    while (1)
    {
        path = playlist_peek(playlist_peek_offset,
                             path_buf,
                             sizeof (path_buf));

        if (!path)
            break;

        /* Test for broken playlists by probing for the files */
        if (file_exists(path))
        {
            fd = open(path, O_RDONLY);
            if (fd >= 0)
                break;
        }
        logf("Open failed %s", path);

        /* only skip if failed track has a successor in playlist */
        if (!playlist_peek(playlist_peek_offset + 1, NULL, 0))
            break;

        /* Skip invalid entry from playlist */
        playlist_skip_entry(NULL, playlist_peek_offset);

        /* Sync the playlist if it isn't finished */
        if (playlist_peek(playlist_peek_offset, NULL, 0))
            playlist_next(0);
    }

    if (!path)
    {
        /* No track - exhausted the playlist entries */
        logf("End-of-playlist");
        id3_write_locked(UNBUFFERED_ID3, NULL);

        if (filling != STATE_FULL)
            track_list_free_info(&info); /* Free this entry */

        playlist_peek_offset--;          /* Maintain at last index */

        /* We can end up here after the real last track signals its completion
           and miss the transition to STATE_FINISHED esp. if dropping the last
           songs of a playlist late in their load (2nd stage) */
        if (track_list_last(0, &info) && buf_handle_remaining(info.audio_hid) == 0)
            filling_is_finished();
        else
            filling = STATE_END_OF_PLAYLIST;

        return LOAD_TRACK_ERR_NO_MORE;
    }

    /* Successfully opened the file - get track metadata */
    if (filling == STATE_FULL ||
        (info.id3_hid = bufopen(path, 0, TYPE_ID3, NULL)) < 0)
    {
        /* Buffer or track list is full */
        struct mp3entry *ub_id3;

        playlist_peek_offset--;

        /* Load the metadata for the first unbuffered track */
        ub_id3 = id3_get(UNBUFFERED_ID3);

        if (fd >= 0)
        {
#ifdef HAVE_IPOD_UI
            /* ProkBox #262: the wrap of a one-item queue (Repeat One, or
             * Repeat All over one file: every video) is the file already
             * buffered last, so its tags are copied from there instead of
             * read again under this lock. The read (a storage wake, then
             * a long video's sample tables) held the lock for about 2 s
             * on the unit, and every audio_current_track() caller waited:
             * the video thread stood still (b11, Hold off with Repeat
             * All). The copy is the same metadata, from the start. */
            struct track_info last;

            id3_mutex_lock();
            if (track_list_last(0, &last) && last.id3_hid >= 0 &&
                bufreadid3(last.id3_hid, ub_id3) &&
                !strcmp(ub_id3->path, path))
            {
                ub_id3->cuesheet = NULL;
                ub_id3->audiobook = NULL;
                ub_id3->elapsed = 0;
                ub_id3->offset = 0;
            }
            else
                get_metadata(ub_id3, fd, path);
            id3_mutex_unlock();
#else
            id3_mutex_lock();
            get_metadata(ub_id3, fd, path);
            id3_mutex_unlock();
#endif
        }

        if (filling != STATE_FULL)
        {
            track_list_free_info(&info);
            filling = STATE_FULL;
        }

        logf("%s: buffer is full for now (%u tracks)", __func__,
             track_list_count());
    }
    else
    {
        if (!track_list_commit_info(&info))
        {
            track_list_free_info(&info);
            track_list.in_progress_hid = 0;
            if (fd >= 0)
                close(fd);
            return LOAD_TRACK_ERR_FAILED;
        }

        /* Successful load initiation */
        track_list.in_progress_hid = info.self_hid;
    }
    if (fd >= 0)
        close(fd);
    return LOAD_TRACK_OK;
}

#ifdef HAVE_PLAY_FREQ
static bool audio_auto_change_frequency(struct mp3entry *id3, bool play);
#endif
#ifdef PCMBUF_FMT_SWITCH
static void audio_fmt_next_track(void);
static bool audio_fmt_seamless(void);
#endif

/* Second part of the track loading: We now have the metadata available, so we
   can load the codec, the album art and finally the audio data.
   This is called on the audio thread after the buffering thread calls the
   buffering_handle_finished_callback callback. */
static int audio_finish_load_track(struct track_info *infop)
{
    int trackstat = LOAD_TRACK_OK;

    if (infop->self_hid != track_list.in_progress_hid)
    {
        /* We must not be here if not! */
        logf("%s:wrong track:hids=%d!=%d", __func__, infop->self_hid,
             track_list.in_progress_hid);
        return LOAD_TRACK_ERR_BUSY;
    }

    /* The current track for decoding (there is always one if the list is
       populated) */
    struct track_info cur_info;
    track_list_current(0, &cur_info);

    struct mp3entry *track_id3 = valid_mp3entry(bufgetid3(infop->id3_hid));

    if (!track_id3)
    {
        /* This is an error condition. Track cannot be played without valid
           metadata; skip the track. */
        logf("No metadata");
        trackstat = LOAD_TRACK_ERR_FINISH_FAILED;
        goto audio_finish_load_track_exit;
    }

    struct track_info user_cur;

#ifdef HAVE_PLAY_FREQ
    track_list_user_current(0, &user_cur);
    bool is_current_user = infop->self_hid == user_cur.self_hid;
    if (audio_auto_change_frequency(track_id3, is_current_user))
    {
        // frequency switch requires full re-buffering, so stop buffering
        filling = STATE_STOPPED;
#if defined(HAVE_BCMFW_VIDEO) || defined(HAVE_IPOD_UI)
        /* ProkBox: the playing track now runs out to an empty buffer by
           design: a rate gap, not an underrun (pcmbuf.c) */
        if (!is_current_user)
            pcmbuf_rate_gap_expected(true);
#endif
        logf("buffering stopped (current_track: %b, current_user: %b)", infop->self_hid == cur_info.self_hid, is_current_user);
        if (is_current_user)
            // audio_finish_load_track_exit not needed as playback restart is already initiated
            return trackstat;

        goto audio_finish_load_track_exit;
    }
#endif

    /* Try to load a cuesheet for the track */
    if (!audio_load_cuesheet(infop, track_id3))
    {
        /* No space for cuesheet on buffer, not an error */
        filling = STATE_FULL;
        goto audio_finish_load_track_exit;
    }

#ifdef HAVE_ALBUMART
    /* Try to load album art for the track */
    int retval = audio_load_albumart(infop, track_id3, infop->self_hid == cur_info.self_hid);
    if (retval == ERR_BITMAP_TOO_LARGE)
    {
        /* No space for album art on buffer because the file is larger than the buffer.
        Ignore the file and keep buffering */
    } else if (retval == ERR_BUFFER_FULL)
    {
        /* No space for album art on buffer, not an error */
        filling = STATE_FULL;
        goto audio_finish_load_track_exit;
    }
#endif

#if defined(HAVE_IPOD_UI) && defined(HAVE_TC_RAMCACHE)
    /* S36 (C1): a track ahead (not the one about to start, whose lookup
       would delay it): its database index now, while the disk is awake
       for its file, not at its track change (tagtree_buffer_event()) */
    if (infop->self_hid != cur_info.self_hid)
        tagcache_ui_prefetch_index(track_id3->path);
#endif

    /* All handles available to external routines are ready - audio and codec
       information is private */

    track_list_user_current(0, &user_cur);
    if (infop->self_hid == user_cur.self_hid)
    {
        /* Send only when the track handles could not all be opened ahead of
           time for the user's current track - otherwise everything is ready
           by the time PLAYBACK_EVENT_TRACK_CHANGE is sent */
        send_track_event(PLAYBACK_EVENT_CUR_TRACK_READY, 0,
                         id3_get(PLAYING_ID3));
        /* Also send pending notification */
        iap_on_track_playback_index(playlist_get_display_index() - 1, true);
    }

#ifdef HAVE_CODEC_BUFFERING
    /* Try to buffer a codec for the track */
    if (infop->self_hid != cur_info.self_hid
        && !audio_buffer_codec(infop, track_id3))
    {
        if (infop->codec_hid == ERR_BUFFER_FULL)
        {
            /* No space for codec on buffer, not an error */
            filling = STATE_FULL;
            logf("%s:STATE_FULL", __func__);
        }
        else
        {
            /* This is an error condition, either no codec was found, or
               reading the codec file failed part way through, either way,
               skip the track */
            logf("No codec for: %s", track_id3->path);
            trackstat = LOAD_TRACK_ERR_FINISH_FAILED;
        }

        goto audio_finish_load_track_exit;
    }
#endif /* HAVE_CODEC_BUFFERING */

    /** Finally, load the audio **/
    off_t file_offset = 0;

    /* Adjust for resume rewind so we know what to buffer - starting the codec
       calls it again, so we don't save it (and they shouldn't accumulate) */
    unsigned long elapsed, offset;
    resume_rewind_adjust_progress(track_id3, &elapsed, &offset);

    enum data_type audiotype = rbcodec_format_is_atomic(track_id3->codectype) ?
                                      TYPE_ATOMIC_AUDIO : TYPE_PACKET_AUDIO;

    if (audiotype == TYPE_ATOMIC_AUDIO)
        logf("Loading atomic %d", track_id3->codectype);

    if (format_buffers_with_offset(track_id3->codectype))
    {
        /* This format can begin buffering from any point */
        file_offset = offset;
    }

    logf("load track: %s", track_id3->path);

    if (file_offset > AUDIO_REBUFFER_GUESS_SIZE)
    {
        /* We can buffer later in the file, adjust the hunt-and-peck margin */
        file_offset -= AUDIO_REBUFFER_GUESS_SIZE;
    }
    else
    {
        /* No offset given or it is very minimal - begin at the first frame
           according to the metadata */
        file_offset = track_id3->first_frame_offset;
    }

    int hid = bufopen(track_id3->path, file_offset, audiotype, NULL);

    if (hid >= 0)
    {
        infop->audio_hid = hid;

        /*
         * Fix up elapsed time and offset if past the end
         */
        if (track_id3->elapsed > track_id3->length)
            track_id3->elapsed = 0;

        if ((off_t)track_id3->offset >= buf_filesize(infop->audio_hid))
            track_id3->offset = 0;

        logf("%s: set resume for %s to %lu %lX", __func__,
             track_id3->title, track_id3->elapsed, track_id3->offset);

        if (infop->self_hid == cur_info.self_hid)
        {
            /* This is the current track to decode - should be started now */
            trackstat = LOAD_TRACK_READY;
        }
    }
    else
    {
        /* Buffer could be full but not properly so if this is the only
           track! */
        if (hid == ERR_BUFFER_FULL && audio_track_count() > 1)
        {
            filling = STATE_FULL;
            logf("Buffer is full for now (%s)", __func__);
        }
        else
        {
            /* Nothing to play if no audio handle - skip this */
            logf("Could not add audio data handle");
            trackstat = LOAD_TRACK_ERR_FINISH_FAILED;
        }
    }

audio_finish_load_track_exit:
    if (trackstat >= LOAD_TRACK_OK && !track_info_sync(infop))
    {
        logf("Track info sync failed");
        trackstat = LOAD_TRACK_ERR_FINISH_FAILED;
    }

    if (trackstat < LOAD_TRACK_OK)
    {
        playlist_skip_entry(NULL, playlist_peek_offset);
        track_list_free_info(infop);

        if (playlist_peek(playlist_peek_offset, NULL, 0))
            playlist_next(0);

        playlist_peek_offset--;
    }

    if (filling != STATE_FULL && filling != STATE_STOPPED)
    {
        /* Load next track - error or not */
        track_list.in_progress_hid = 0;
        LOGFQUEUE("audio > audio Q_AUDIO_FILL_BUFFER");
        audio_queue_post(Q_AUDIO_FILL_BUFFER, 0);
    }
    else
    {
        /* Full */
        trackstat = LOAD_TRACK_ERR_FINISH_FULL;
    }

    return trackstat;
}

/* Start a new track load */
static int audio_fill_file_buffer(void)
{
    if (play_status == PLAY_STOPPED)
        return LOAD_TRACK_ERR_FAILED;

    trigger_cpu_boost();
#ifdef HAVE_IPOD_UI
    /* #326: a fill started while sleep entry holds them (persist()'s
       playlist_sync() flush): it waits for the wake, unboosted */
    if (buffering_fill_held())
        ui_log("audio", "fill while held state=%d", (int)filling);
#endif

    /* Must reset the buffer before use if trashed or voice only - voice
       file size shouldn't have changed so we can go straight from
       AUDIOBUF_STATE_VOICED_ONLY to AUDIOBUF_STATE_INITIALIZED */
    if (buffer_state != AUDIOBUF_STATE_INITIALIZED ||
        !pcmbuf_is_same_size())
    {
        audio_reset_buffer();
    }

    logf("Starting buffer fill");

    int trackstat = audio_load_track();

    if (trackstat >= LOAD_TRACK_OK)
    {
        struct track_info info, user_cur;
        track_list_current(0, &info);
        track_list_user_current(0, &user_cur);

        if (info.self_hid == user_cur.self_hid)
            playlist_next(0);

        if (filling == STATE_FULL && !track_list_user_current(1, NULL))
        {
            /* There are no user tracks on the buffer after this therefore
               this is the next track */
            audio_update_and_announce_next_track(id3_get(UNBUFFERED_ID3));
        }
    }

    return trackstat;
}

/* Discard unwanted tracks and start refill from after the specified playlist
   offset */
static int audio_reset_and_rebuffer(
    enum track_clear_action action, int peek_offset)
{
    logf("Forcing rebuffer: 0x%X, %d", action, peek_offset);

    id3_write_locked(UNBUFFERED_ID3, NULL);

    /* Remove unwanted tracks - caller must have ensured codec isn't using
       any */
    track_list_clear(action);

    /* Refill at specified position (-1 starts at index offset 0) */
    playlist_peek_offset = peek_offset;

    /* Fill the buffer */
    return audio_fill_file_buffer();
}

/* Handle buffering events
   (Q_AUDIO_BUFFERING) */
static void audio_on_buffering(int event)
{
    enum track_clear_action action;
    int peek_offset;

    if (track_list_empty())
        return;

    switch (event)
    {
    case BUFFER_EVENT_BUFFER_LOW:
        if (filling != STATE_FULL && filling != STATE_END_OF_PLAYLIST)
            return; /* Should be nothing left to fill */

        /* Clear old tracks and continue buffering where it left off */
        action = TRACK_LIST_KEEP_NEW;
        peek_offset = playlist_peek_offset;
        break;

    case BUFFER_EVENT_REBUFFER:
        /* Remove all but the currently decoding track and redo buffering
           after that */
        action = TRACK_LIST_KEEP_CURRENT;
        peek_offset = (skip_pending == TRACK_SKIP_AUTO) ? 1 : 0;
        break;

    default:
        return;
    }

    switch (skip_pending)
    {
    case TRACK_SKIP_NONE:
    case TRACK_SKIP_AUTO:
    case TRACK_SKIP_AUTO_NEW_PLAYLIST:
        audio_reset_and_rebuffer(action, peek_offset);
        break;

    case TRACK_SKIP_AUTO_END_PLAYLIST:
        /* Already finished */
        break;

    default:
        /* Invalid */
        logf("Buffering call, inv. state: %d", (int)skip_pending);
    }
}

/* Handle starting the next track load
   (Q_AUDIO_FILL_BUFFER) */
static void audio_on_fill_buffer(void)
{
    audio_handle_track_load_status(audio_fill_file_buffer());
}

/* Handle posted load track finish event
   (Q_AUDIO_FINISH_LOAD_TRACK) */
static void audio_on_finish_load_track(int id3_hid)
{
    struct track_info info, user_cur;

    if (!buf_is_handle(id3_hid) || !track_list_last(0, &info))
        return;

    track_list_user_current(1, &user_cur);
    if (info.self_hid == user_cur.self_hid)
    {
        /* Just loaded the metadata right after the current position */
        audio_update_and_announce_next_track(bufgetid3(info.id3_hid));
    }

    if (audio_finish_load_track(&info) != LOAD_TRACK_READY)
        return; /* Not current track */

    track_list_user_current(0, &user_cur);
    bool is_user_current = info.self_hid == user_cur.self_hid;

    if (is_user_current)
    {
        /* Copy cuesheet */
        buf_read_cuesheet(info.cuesheet_hid);

        struct mp3entry *track_id3 = bufgetid3(info.id3_hid);
        if (track_id3)
            buf_read_audiobook(track_id3);
    }

    if (audio_start_codec(track_event_flags & TEF_AUTO_SKIP))
    {
        if (is_user_current)
        {
            /* Be sure all tagtree info is synchronized; it will be needed for the
               track finish event - the sync will happen when finalizing a track
               change otherwise */
            bool was_valid = valid_mp3entry(id3_get(PLAYING_ID3));

            playing_id3_sync(&info, NULL, true);

            if (!was_valid)
            {
                /* Playing id3 hadn't been updated yet because no valid track
                   was yet available - treat like the first track */
                audio_playlist_track_change();
            }
        }
    }
    else
    {
        audio_handle_track_load_status(LOAD_TRACK_ERR_START_CODEC);
    }
}

/* Called when handles other than metadata handles have finished buffering
   (Q_AUDIO_HANDLE_FINISHED) */
static void audio_on_handle_finished(int hid)
{
    /* Right now, only audio handles should end up calling this */
    if (filling == STATE_END_OF_PLAYLIST)
    {
        struct track_info info;

        /* Really we don't know which order the handles will actually complete
           to zero bytes remaining since another thread is doing it - be sure
           it's the right one */
        if (track_list_last(0, &info) && info.audio_hid == hid)
        {
            /* This was the last track in the playlist and we now have all the
               data we need */
            filling_is_finished();
        }
    }
}

static inline char* single_mode_get_id3_tag(struct mp3entry *id3)
{
    struct mp3entry *valid_id3 = valid_mp3entry(id3);
    if (valid_id3 == NULL)
        return NULL;

    switch (global_settings.single_mode)
    {
        case SINGLE_MODE_ALBUM:
            return valid_id3->album;
        case SINGLE_MODE_ALBUM_ARTIST:
            return valid_id3->albumartist;
        case SINGLE_MODE_ARTIST:
            return valid_id3->artist;
        case SINGLE_MODE_COMPOSER:
            return valid_id3->composer;
        case SINGLE_MODE_GROUPING:
            return valid_id3->grouping;
        case SINGLE_MODE_GENRE:
            return valid_id3->genre_string;
    }

    return NULL;
}

static bool single_mode_do_pause(int id3_hid)
{
    if (global_settings.single_mode != SINGLE_MODE_OFF && global_settings.party_mode == 0 &&
        ((skip_pending == TRACK_SKIP_AUTO) || (skip_pending == TRACK_SKIP_AUTO_NEW_PLAYLIST))) {

        if (global_settings.single_mode == SINGLE_MODE_TRACK)
            return true;

        if (global_settings.single_mode == SINGLE_MODE_PLAYLIST)
            return (skip_pending == TRACK_SKIP_AUTO_NEW_PLAYLIST);

        char *previous_tag = single_mode_get_id3_tag(id3_get(PLAYING_ID3));
        char *new_tag = single_mode_get_id3_tag(bufgetid3(id3_hid));
        return previous_tag == NULL ||
               new_tag == NULL ||
               strcmp(previous_tag, new_tag) != 0;
    }
    return false;
}

/* Called to make an outstanding track skip the current track and to send the
   transition events */
static void audio_finalise_track_change(void)
{
#ifdef HAVE_IPOD_UI
    /* #298: entries already skipped at their silent failure */
    int skipped = skip_pending == TRACK_SKIP_AUTO ? skip_silent : 0;

    skip_silent = 0;
#else
    const int skipped = 0;
#endif

    switch (skip_pending)
    {
    case TRACK_SKIP_NONE: /* Manual skip */
        break;

    case TRACK_SKIP_AUTO:
    case TRACK_SKIP_AUTO_NEW_PLAYLIST:
    {
        int playlist_delta = skip_pending == TRACK_SKIP_AUTO ?
                             1 + skipped : 0;
        audio_playlist_track_finish();

        if (!playlist_peek(playlist_delta, NULL, 0))
        {
            /* Track ended up rejected - push things ahead like the codec blew
               it (because it was never started and now we're here where it
               should have been decoding the next track by now) - next, a
               directory change or end of playback will most likely happen */
            skip_pending = TRACK_SKIP_NONE;
            audio_handle_track_load_status(LOAD_TRACK_ERR_START_CODEC);
            return;
        }

        if (!playlist_delta)
            break;

        playlist_peek_offset -= playlist_delta;
        if (playlist_next(playlist_delta) >= 0)
            break;
            /* What!? Disappear? Hopeless bleak despair */
        }
        /* Fallthrough */
    case TRACK_SKIP_AUTO_END_PLAYLIST:
    default:            /* Invalid */
        filling = STATE_ENDED;
        audio_stop_playback();
        return;
    }

    struct track_info info;
    bool have_info = track_list_current(0, &info);
    struct mp3entry *track_id3 = NULL;

    /* Update the current cuesheet if any and enabled */
    if (have_info)
    {
        buf_read_cuesheet(info.cuesheet_hid);
        track_id3 = bufgetid3(info.id3_hid);

        if (track_id3)
            buf_read_audiobook(track_id3);

        /* When pause_on_track_change is calculated, next track_info may be missing
         * (due to a low buffer or an automatic directory change),
         * so we need to recalculate it. */
        if (pause_on_track_change || single_mode_do_pause(info.id3_hid))
        {
            play_status = PLAY_PAUSED;
            iap_on_play_status(play_status);
            pcmbuf_pause(true);
            pause_on_track_change = false;
        }
    }
    /* Sync the next track information */
    have_info = track_list_current(1, &info);

    id3_mutex_lock();

    id3_write(PLAYING_ID3, track_id3);

    /* The skip is technically over */
    skip_pending = TRACK_SKIP_NONE;

    id3_write(NEXTTRACK_ID3, have_info ? bufgetid3(info.id3_hid) :
                                         id3_get(UNBUFFERED_ID3));

    id3_mutex_unlock();

    audio_playlist_track_change();

#ifdef HAVE_PLAY_FREQ
    if (filling == STATE_STOPPED
#ifdef PCMBUF_FMT_SWITCH
        /* #214 (p090-int3): with the seamless switch a track buffered
           ahead keeps its own format, so buffering no longer stops at a
           format change; a manual skip onto such a track must check here
           as a start does (an automatic change switches at the boundary,
           pcmbuf.c), or it plays converted to the old output rate */
        || (track_skip_is_manual && audio_fmt_seamless())
#endif
       )
        audio_auto_change_frequency(track_id3, true);
#endif
}

/* Actually begin a transition and take care of the codec change - may complete
   it now or ask pcmbuf for notification depending on the type */
static void audio_begin_track_change(enum pcm_track_change_type type,
                                     int trackstat)
{
    /* Even if the new track is bad, the old track must be finished off */
    pcmbuf_start_track_change(type);

    track_skip_is_manual = (type == TRACK_CHANGE_MANUAL);
#ifdef PCMBUF_FMT_SWITCH
    /* #214: before the codec writes the next track's first frame */
    if (!track_skip_is_manual && trackstat >= LOAD_TRACK_OK)
        audio_fmt_next_track();
#endif

    if (track_skip_is_manual)
    {
        /* Manual track change happens now */
        audio_finalise_track_change();
        pcmbuf_sync_position_update();

        if (play_status == PLAY_STOPPED)
            return; /* Stopped us */
    }

    if (trackstat >= LOAD_TRACK_OK)
    {
        struct track_info info;
        if (track_list_current(0, &info))
        {
            if (info.audio_hid < 0)
                return;

            /* Everything needed for the codec is ready - start it */
            if (audio_start_codec(!track_skip_is_manual))
            {
                if (track_skip_is_manual)
                    playing_id3_sync(&info, NULL, true);
                return;
            }
        }

        trackstat = LOAD_TRACK_ERR_START_CODEC;
    }

    audio_handle_track_load_status(trackstat);
}

/* Transition to end-of-playlist state and begin wait for PCM to finish */
static void audio_monitor_end_of_playlist(void)
{
    skip_pending = TRACK_SKIP_AUTO_END_PLAYLIST;
    filling = STATE_ENDING;
    pcmbuf_start_track_change(TRACK_CHANGE_END_OF_DATA);
}

/* Does this track have an entry allocated? */
static bool audio_can_change_track(int *trackstat, enum pcm_track_change_type *type)
{
    struct track_info info;
    bool have_track = track_list_advance_current(1, &info);

    pause_on_track_change = have_track && single_mode_do_pause(info.id3_hid);
    *type = pause_on_track_change
                ? TRACK_CHANGE_END_OF_DATA
                : TRACK_CHANGE_AUTO;

    if (!have_track || info.audio_hid < 0)
    {
        bool end_of_playlist = false;

        if (have_track)
        {
            if (filling == STATE_STOPPED)
            {
                *type = TRACK_CHANGE_END_OF_DATA;
                return true;
            }

            /* Track load is not complete - it might have stopped on a
               full buffer without reaching the audio handle or we just
               arrived at it early

               If this type is atomic and we couldn't get the audio,
               perhaps it would need to wrap to make the allocation and
               handles are in the way - to maximize the liklihood it can
               be allocated, clear all handles to reset the buffer and
               its indexes to 0 - for packet audio, this should not be an
               issue and a pointless full reload of all the track's
               metadata may be avoided */

            struct mp3entry *track_id3 = bufgetid3(info.id3_hid);

            if (track_id3 && !rbcodec_format_is_atomic(track_id3->codectype))
            {
                /* Continue filling after this track */
                audio_reset_and_rebuffer(TRACK_LIST_KEEP_CURRENT, 1);
                return true;
            }
            /* else rebuffer at this track; status applies to the track we
               want */
        }
        else if (!playlist_peek(1, NULL, 0))
        {
            /* Play sequence is complete - directory change or other playlist
               resequencing - the playlist must now be advanced in order to
               continue since a peek ahead to the next track is not possible */
            skip_pending = TRACK_SKIP_AUTO_NEW_PLAYLIST;
            end_of_playlist = playlist_next(1) < 0;
        }

        if (!end_of_playlist)
        {
            *trackstat = audio_reset_and_rebuffer(TRACK_LIST_CLEAR_ALL,
                    skip_pending == TRACK_SKIP_AUTO ? 0 : -1);

            if (*trackstat == LOAD_TRACK_ERR_NO_MORE)
            {
                /* Failed to find anything after all - do playlist switchover
                   instead */
                skip_pending = TRACK_SKIP_AUTO_NEW_PLAYLIST;
                end_of_playlist = playlist_next(1) < 0;
            }
        }

        if (end_of_playlist)
        {
            audio_monitor_end_of_playlist();
            return false;
        }
    }
    return true;
}

#ifdef HAVE_IPOD_UI
/* #298: a codec that failed before any PCM while an automatic change is
 * still playing out: start the next entry's codec now, behind the
 * outgoing track's PCM (the change marker stays where it is: the failed
 * track wrote nothing), so the skip is as gapless as a normal change.
 * Stock deferred it to the PCM's change, which left the buffer to run
 * dry for the notice's poll plus the next codec's start. The change
 * then moves the playlist past every entry skipped here, so Now Playing
 * goes from the outgoing track straight to the one now decoding. #281's
 * count goes on; the failure that ends the run takes the stock path.
 * Returns true when it handled the codec's end. */
static bool audio_skip_silent_early(int status)
{
    struct track_info next;
    struct as_in in = {
        .paused = play_status == PLAY_PAUSED,
        .skip_pending = skip_pending != TRACK_SKIP_NONE,
        .skip_auto = skip_pending == TRACK_SKIP_AUTO && !codec_skip_pending,
        .silent = status == CODEC_ERROR_SILENT,
        .repeat_one = global_settings.repeat_mode == REPEAT_ONE,
        .silent_fails = silent_fails,
        .fail_limit = MIN(playlist_amount(), SILENT_FAIL_MAX),
    };

    if (!in.paused && in.skip_auto && in.silent)
    {
        in.next_ready = track_list_current(1, &next) && next.audio_hid >= 0;
        in.next_pauses = in.next_ready && single_mode_do_pause(next.id3_hid);
    }

    if (as_codec_end(&in) != AS_EARLY)
        return false;

    silent_fails++;
    skip_silent++;
    track_list_advance_current(1, &next);
    ui_log("audio", "unplayable skip early run=%d skipped=%d", silent_fails,
           skip_silent);

    /* the entry after the playing one is now this one */
    audio_update_and_announce_next_track(bufgetid3(next.id3_hid));

    if (!audio_start_codec(true))
        audio_handle_track_load_status(LOAD_TRACK_ERR_START_CODEC);
    return true;
}
#endif /* HAVE_IPOD_UI */

/* Codec has completed decoding the track
   (usually Q_AUDIO_CODEC_COMPLETE) */
static void audio_on_codec_complete(int status)
{
    logf("%s(%d)", __func__, status);

    if (play_status == PLAY_STOPPED)
        return;

    /* If it didn't notify us first, don't expect "seek complete" message
       since the codec can't post it now - do things like it would have
       done */
    audio_complete_codec_seek();

#ifdef HAVE_IPOD_UI
    if (audio_skip_silent_early(status))
        return;     /* #298: the next track's codec started already */
#endif

    if (play_status == PLAY_PAUSED || skip_pending != TRACK_SKIP_NONE)
    {
        /* Old-hay on the ip-skay - codec has completed decoding

           Paused: We're not sounding it, so just remember that it happened
                   and the resume will begin the transition

           Skipping: There was already a skip in progress, remember it and
                     allow no further progress until the PCM from the previous
                     song has finished

           This function will be reentered upon completing the existing
           transition in order to do the one that was just tried (below)
         */
        codec_skip_pending = true;
        codec_skip_status = status;

        /* PCM buffer must know; audio could still be filling and hasn't
           yet reached the play watermark */
        pcmbuf_start_track_change(TRACK_CHANGE_AUTO_PILEUP);
        return;
    }

    codec_skip_pending = false;

#ifdef HAVE_IPOD_UI
    if (status != CODEC_ERROR_SILENT)
        silent_fails = 0;
    else if (++silent_fails >= MIN(playlist_amount(), SILENT_FAIL_MAX))
    {
        /* #281: nothing in this queue plays: end it here, as at its last
         * track (the PCM still queued plays out, then playback stops) */
        ui_log("audio", "unplayable run=%d queue=%d: stop", silent_fails,
               playlist_amount());
        silent_fails = 0;
        unplayable_end = true;  /* the shuffle stops refilling */
        track_event_flags = TEF_AUTO_SKIP;
        audio_monitor_end_of_playlist();
        return;
    }
#endif

    int trackstat = LOAD_TRACK_OK;

    track_event_flags = TEF_AUTO_SKIP;
    skip_pending = TRACK_SKIP_AUTO;
#ifdef HAVE_IPOD_UI
    skip_silent = 0;
#endif

    enum pcm_track_change_type type;
    if (audio_can_change_track(&trackstat, &type))
    {
        audio_begin_track_change(type, trackstat);
    }
}

/* Called when codec completes seek operation
   (usually Q_AUDIO_CODEC_SEEK_COMPLETE) */
static void audio_on_codec_seek_complete(void)
{
    logf("%s()", __func__);
    audio_complete_codec_seek();
    codec_go();
}

/* Called when PCM track change has completed
   (Q_AUDIO_TRACK_CHANGED) */
static void audio_on_track_changed(bool from_pcm)
{
#ifdef HAVE_IPOD_UI
    int skipped = skip_pending == TRACK_SKIP_AUTO ? skip_silent : 0;
    bool by_poll = from_pcm && tc_kicked != track_change.out;
    bool dry = false;
    unsigned long lag_us = from_pcm ? pcmbuf_track_change_lag_us(&dry) : 0;
#else
    (void)from_pcm;
#endif
    /* Finish whatever is pending so that the WPS is in sync */
    audio_finalise_track_change();
#ifdef HAVE_IPOD_UI
    if (from_pcm)
    {
        /* #298, one line per change: lag, the PCM's change (the outgoing
         * track's last chunk done) to this thread taking it up; fin, the
         * switch itself (the playlist, Now Playing's id3, the track
         * events); dry: nothing was queued after that chunk (the audio
         * stopped there); by=poll: the 1 s backstop caught it, not the
         * tick's kick */
        unsigned long all_us = pcmbuf_track_change_lag_us(&dry);

        ui_log("audio", "tc lag_ms=%lu fin_ms=%lu dry=%d skipped=%d by=%s",
               lag_us / 1000, (all_us - lag_us) / 1000, dry ? 1 : 0,
               skipped, by_poll ? "poll" : "kick");
    }
#endif

    if (codec_skip_pending)
    {
        /* Codec got ahead completing a short track - complete the
           codec's skip and begin the next */
        codec_skip_pending = false;
        audio_on_codec_complete(codec_skip_status);
    }
}

/* Begin playback from an idle state, transition to a new playlist or
   invalidate the buffer and resume (if playing).
   (usually Q_AUDIO_PLAY, Q_AUDIO_REMAKE_AUDIO_BUFFER) */
static void audio_start_playback(const struct audio_resume_info *resume_info,
                                 unsigned int flags)
{
/*
 * Refuse to start playback if usb audio is active. See gui_wps_show() for
 * a splash message to the user.
 * NOTE: if USBAudio ever gets its own DSP channel, this block can go away!
 */
#if defined(USB_ENABLE_AUDIO) || defined(HAVE_HOST_USB_AUDIO)
    if (usb_audio_get_active())
    {
        queue_reply(&audio_queue, 0);
        return;
    }
#endif
    static struct audio_resume_info resume = { 0, 0 };
    enum play_status old_status = play_status;

#ifdef HAVE_IPOD_UI
    if (!(flags & AUDIO_START_RESTART))
    {
        silent_fails = 0;       /* #281: a new start, a new count */
        unplayable_end = false;
    }
#endif

    bool skip_resume_adjustments = false;
    if (resume_info)
    {
        resume.elapsed = resume_info->elapsed;
        resume.offset = resume_info->offset;
    }
    else
    {
        resume.elapsed = 0;
        resume.offset = 0;
    }

    if (flags & AUDIO_START_NEWBUF)
    {
        /* Mark the buffer dirty - if not playing, it will be reset next
           time */
        if (buffer_state == AUDIOBUF_STATE_INITIALIZED)
            buffer_state = AUDIOBUF_STATE_TRASHED;
    }

    if (old_status != PLAY_STOPPED)
    {
        logf("%s(%lu, %lu): skipping", __func__, resume.elapsed,
             resume.offset);

        halt_decoding_track(true);

        track_event_flags = TEF_NONE;
        ff_rw_mode = false;

        /*
         * When restarting playback or resuming from a paused state,
         * the PCM buffer should be cleared to ensure crossfade will
         * not be performed.
         */
        if ((flags & AUDIO_START_RESTART) || old_status == PLAY_PAUSED)
            pcmbuf_play_stop();

        if (flags & AUDIO_START_RESTART)
        {
            /* Clear out some stuff to resume the current track where it
               left off */
            resume.elapsed = id3_get(PLAYING_ID3)->elapsed;
            resume.offset = id3_get(PLAYING_ID3)->offset;
            skip_resume_adjustments = id3_get(PLAYING_ID3)->skip_resume_adjustments;

            track_list_clear(TRACK_LIST_CLEAR_ALL);
        }
        else
        {
            /* This is more-or-less treated as manual track transition */
            /* Save resume information for current track */
            audio_playlist_track_finish();
            track_list_clear(TRACK_LIST_CLEAR_ALL);

            /* Indicate manual track change */
            pcmbuf_start_track_change(TRACK_CHANGE_MANUAL);
            wipe_track_metadata(true);
        }

        /* Set after track finish event in case skip was in progress */
        skip_pending = TRACK_SKIP_NONE;
    }
    else
    {
        if (flags & AUDIO_START_RESTART)
            return; /* Must already be playing */

#ifdef HAVE_IPOD_UI
        /* p090-floor3: a library update's memory (an unpublished
         * candidate's RAM cache, the retired library's) goes back
         * before the buffer is sized, when the buffer would otherwise
         * be short (bounded wait; tagcache.c). Its release asks for the
         * regrow below. */
        if (!quiet_restart)
            tagcache_ui_play_release(audio_buffer_size() + core_allocatable());
        /* memory was freed since the buffer was sized: size it anew
         * (audio_fill_file_buffer() resets a trashed buffer) */
        if (audiobuf_regrow && !quiet_restart) /* not the window's restart */
        {
            audiobuf_regrow = false;
            if (buffer_state == AUDIOBUF_STATE_INITIALIZED)
                buffer_state = AUDIOBUF_STATE_TRASHED;
        }
#endif

        /* Cold playback start from a stopped state */
        logf("%s(%lu, %lu): starting", __func__, resume.elapsed,
             resume.offset);

        /* Set audio parameters */
#if INPUT_SRC_CAPS != 0
        audio_set_input_source(AUDIO_SRC_PLAYBACK, SRCF_PLAYBACK);
        audio_set_output_source(AUDIO_SRC_PLAYBACK);
#endif
#ifndef PLATFORM_HAS_VOLUME_CHANGE
        sound_set_volume(global_status.volume);
#endif

        /* Be sure channel is audible */
        pcmbuf_fade(false, true);

        /* Update our state */
#ifdef HAVE_IPOD_UI
        if (quiet_restart)
            play_status = PLAY_PAUSED;  /* never sounds: no PCM start */
        else
#endif
        {
        play_status = PLAY_PLAYING;
        iap_on_play_status(play_status);
        }
    }

    /* Codec's position should be available as soon as it knows it */
    position_key = pcmbuf_get_position_key();
    pcmbuf_sync_position_update();

    /* Start fill from beginning of playlist */
    playlist_peek_offset = -1;
    buf_set_base_handle(-1);

    /* Officially playing */
    queue_reply(&audio_queue, 1);

    /* Add these now - finish event for the first id3 will most likely be sent
       immediately */
    add_event(BUFFER_EVENT_REBUFFER, buffer_event_rebuffer_callback);
    add_event(BUFFER_EVENT_FINISHED, buffer_event_finished_callback);
#ifdef HAVE_IPOD_UI
    add_event(BUFFER_EVENT_FILL_HELD, buffer_event_fill_held_callback);
#endif

    if (old_status == PLAY_STOPPED)
    {
        /* Send coldstart event */
#ifdef HAVE_IPOD_UI
        if (!quiet_restart)
#endif
        send_event(PLAYBACK_EVENT_START_PLAYBACK, NULL);
    }

    /* Fill the buffer */
#ifdef HAVE_IPOD_UI
    audio_start_trace_mark(1);
#endif
    int trackstat = audio_fill_file_buffer();

    if (trackstat >= LOAD_TRACK_OK)
    {
        /* This is the currently playing track - get metadata, stat */
        struct track_info info;
        track_list_current(0, &info);
        playing_id3_sync(&info, &resume, skip_resume_adjustments);

        if (valid_mp3entry(id3_get(PLAYING_ID3)))
        {
            /* Only if actually changing tracks... */
            if (!(flags & AUDIO_START_RESTART))
                audio_playlist_track_change();
        }
    }
    else
    {
        /* Found nothing playable */
        audio_handle_track_load_status(trackstat);
    }
}

/* Stop playback and enter an idle state
   (usually Q_AUDIO_STOP) */
static void audio_stop_playback(void)
{
    logf("%s()", __func__);

    if (play_status == PLAY_STOPPED)
        return;

    bool do_fade = global_settings.fade_on_stop && filling != STATE_ENDED;
#ifdef HAVE_IPOD_UI
    bool quiet = quiet_restart || quiet_stop;

    if (quiet)
        do_fade = false;            /* paused: silent already */
    if (!quiet_restart)             /* a posted give may be dropped now */
        async_give_posted = false;
#endif

    pcmbuf_fade(do_fade, false);

    /* Wait for fade-out */
    audio_wait_fade_complete();

    /* Stop the codec and unload it */
    halt_decoding_track(true);
    pcmbuf_play_stop();
    codec_unload();

    /* Save resume information  - "filling" might have been set to
       "STATE_ENDED" by caller in order to facilitate end of playlist */
#ifdef HAVE_IPOD_UI
    /* #165: the codec's end (audio_on_codec_complete()) sets TEF_AUTO_SKIP
     * while the PCM buffer still holds the track's last seconds. Only the
     * end of the playlist stops with STATE_ENDED; any other stop (USB,
     * MENU, a new queue) cuts the track short and is not its natural end,
     * which would reset its resume point to 0 (tagtree's finish event) */
    if (filling != STATE_ENDED)
        track_event_flags &= ~TEF_AUTO_SKIP;
    if (quiet)                  /* the same spot again in a moment */
        playlist_update_resume_info(valid_mp3entry(id3_get(PLAYING_ID3)));
    else
#endif
    audio_playlist_track_finish();

    skip_pending = TRACK_SKIP_NONE;
    track_event_flags = TEF_NONE;
    track_skip_is_manual = false;

    /* Close all tracks and mark them NULL */
    remove_event(BUFFER_EVENT_REBUFFER, buffer_event_rebuffer_callback);
    remove_event(BUFFER_EVENT_FINISHED, buffer_event_finished_callback);
#ifdef HAVE_IPOD_UI
    remove_event(BUFFER_EVENT_FILL_HELD, buffer_event_fill_held_callback);
#endif
    remove_event_ex(BUFFER_EVENT_BUFFER_LOW, buffer_event_buffer_low_callback, NULL);

    track_list_clear(TRACK_LIST_CLEAR_ALL);

    /* Update our state */
    ff_rw_mode = false;
    play_status = PLAY_STOPPED;
#ifdef HAVE_IPOD_UI
    if (!quiet_restart)         /* iap sees no transient stop */
#endif
    iap_on_play_status(play_status);

#ifdef HAVE_IPOD_UI
    if (quiet_restart)
    {
        /* M-a: readers (Now Playing, header, panels) keep the song while
         * it restarts; its chapter pointers go (the tables move) and come
         * back with the restart's sync */
        struct mp3entry *cur = id3_get(PLAYING_ID3);

        id3_mutex_lock();
        if (ab_keep_slot < 0)       /* a shrink keeps it (audio_on_give()) */
            cur->audiobook = NULL;
        cur->cuesheet = NULL;
        id3_mutex_unlock();
        wipe_track_metadata(false);
    }
    else
#endif
    wipe_track_metadata(true);
#ifdef HAVE_ALBUMART
    clear_last_folder_album_art();
#endif
    /* Go idle */
    filling = STATE_IDLE;
    cancel_cpu_boost();
    add_playbacklog(NULL); /* flush playback log */
#ifdef HAVE_IPOD_UI
    if (!quiet)
        send_event(PLAYBACK_EVENT_STOP_OR_PAUSE, NULL);
#endif
}

/* Pause the playback of the current track
   (Q_AUDIO_PAUSE) */
static void audio_on_pause(bool pause)
{
    logf("%s(%s)", __func__, pause ? "true" : "false");

    if (play_status == PLAY_STOPPED || pause == (play_status == PLAY_PAUSED))
        return;

    play_status = pause ? PLAY_PAUSED : PLAY_PLAYING;
    iap_on_play_status(play_status);

    if (!pause && codec_skip_pending)
    {
        /* Actually do the skip that is due - resets the status flag */
        audio_on_codec_complete(codec_skip_status);
    }

    bool do_fade = global_settings.fade_on_stop;

#ifdef HAVE_IPOD_UI
    if (pause && pause_held)
    {   /* #362: the poster's hold paused the PCM already (its fade may
         * still run, and ends the channel itself); make sure of it */
        pause_held = false;
        if (!ff_rw_mode && !pcmbuf_fading())
            pcmbuf_pause(true);
        send_event(PLAYBACK_EVENT_STOP_OR_PAUSE, NULL);
        return;
    }
    pcmbuf_note_pause(pause);   /* 0.8.3: the pause-to-standby line */
#endif
    pcmbuf_fade(do_fade, !pause);

    if (!ff_rw_mode && !(do_fade && pause))
    {
        /* Not in ff/rw mode - can actually change the audio state now */
        pcmbuf_pause(pause);
    }
#ifdef HAVE_IPOD_UI
    if (pause)
        send_event(PLAYBACK_EVENT_STOP_OR_PAUSE, NULL);
#endif
}

/* Skip a certain number of tracks forwards or backwards
   (Q_AUDIO_SKIP) */
static void audio_on_skip(void)
{
    id3_mutex_lock();

    /* Eat the delta to keep it synced, even if not playing */
    int toskip = skip_offset;
    skip_offset = 0;

    logf("%s(): %d", __func__, toskip);

    id3_mutex_unlock();

    if (play_status == PLAY_STOPPED)
        return;

    /* Force codec to abort this track */
    halt_decoding_track(true);

    /* Kill the ff/rw halt */
    ff_rw_mode = false;

    /* Manual skip */
    track_event_flags = TEF_NONE;

    if (toskip == 1 && global_settings.repeat_mode == REPEAT_ONE)
    {
        audio_reset_and_rebuffer(TRACK_LIST_KEEP_CURRENT, 1);
    }

    /* If there was an auto skip in progress, there will be residual
       advancement of the playlist and/or track list so compensation will be
       required in order to end up in the right spot */
    int track_list_delta = toskip;
    int playlist_delta = toskip;

    if (skip_pending != TRACK_SKIP_NONE)
    {
        if (skip_pending != TRACK_SKIP_AUTO_END_PLAYLIST)
            track_list_delta--;

        if (skip_pending == TRACK_SKIP_AUTO_NEW_PLAYLIST)
            playlist_delta--;
    }
#ifdef HAVE_IPOD_UI
    if (skip_pending == TRACK_SKIP_AUTO)
        track_list_delta -= skip_silent;    /* #298: decoding is past them */
    skip_silent = 0;
#endif

    audio_playlist_track_finish();
    skip_pending = TRACK_SKIP_NONE;

    /* Update the playlist current track now */
    int pl_retval;
    while ((pl_retval = playlist_next(playlist_delta)) < 0)
    {
        if (pl_retval < -1)
        {
            /* Some variety of fatal error while updating playlist */
            filling = STATE_ENDED;
            audio_stop_playback();
            return;
        }

        /* Manual skip out of range (because the playlist wasn't updated
           yet by us and so the check in audio_skip returned 'ok') - bring
           back into range */
        int d = toskip < 0 ? 1 : -1;

        while (!playlist_check(playlist_delta))
        {
            if (playlist_delta == d)
            {
                /* Had to move the opposite direction to correct, which is
                   wrong - this is the end */
                filling = STATE_ENDED;
                audio_stop_playback();
                return;
            }

            playlist_delta += d;
            track_list_delta += d;
        }
    }
    track_skip_is_manual = false;
    /* Adjust things by how much the playlist was manually moved */
    playlist_peek_offset -= playlist_delta;

    int trackstat = LOAD_TRACK_OK;

    struct track_info info;
    if (!track_list_advance_current(track_list_delta, &info)
        || info.audio_hid < 0)
    {
        /* We don't know the next track thus we know we don't have it */
        trackstat = audio_reset_and_rebuffer(TRACK_LIST_CLEAR_ALL, -1);
    }

    audio_begin_track_change(TRACK_CHANGE_MANUAL, trackstat);
}

/* Skip to the next/previous directory
   (Q_AUDIO_DIR_SKIP) */
static void audio_on_dir_skip(int direction)
{
    logf("%s(%d)", __func__, direction);

    id3_mutex_lock();
    skip_offset = 0;
    id3_mutex_unlock();

    if (play_status == PLAY_STOPPED)
        return;

    /* Force codec to abort this track */
    halt_decoding_track(true);

    /* Kill the ff/rw halt */
    ff_rw_mode = false;

    /* Manual skip */
    track_event_flags = TEF_NONE;

    audio_playlist_track_finish();

    /* Unless automatic and gapless, skips do not pend */
    skip_pending = TRACK_SKIP_NONE;

    /* Regardless of the return value we need to rebuffer. If it fails the old
       playlist will resume, else the next dir will start playing. */
    playlist_next_dir(direction);

    wipe_track_metadata(false);

    int trackstat = audio_reset_and_rebuffer(TRACK_LIST_CLEAR_ALL, -1);

    if (trackstat == LOAD_TRACK_ERR_NO_MORE)
    {
        /* The day the music died - finish-off whatever is playing and call it
           quits */
        audio_monitor_end_of_playlist();
        return;
    }

    audio_begin_track_change(TRACK_CHANGE_MANUAL, trackstat);
}

/* Enter seek mode in order to start a seek
   (Q_AUDIO_PRE_FF_REWIND) */
static void audio_on_pre_ff_rewind(void)
{
    logf("%s()", __func__);

    if (play_status == PLAY_STOPPED || ff_rw_mode)
        return;

    ff_rw_mode = true;

    audio_wait_fade_complete();

    if (play_status == PLAY_PAUSED)
        return;

    pcmbuf_pause(true);
}

/* Seek the playback of the current track to the specified time
   (Q_AUDIO_FF_REWIND) */
static void audio_on_ff_rewind(long time)
{
    logf("%s(%ld)", __func__, time);

    if (play_status == PLAY_STOPPED)
        return;

    enum track_skip_type pending = skip_pending;

    switch (pending)
    {
    case TRACK_SKIP_NONE:              /* The usual case */
    case TRACK_SKIP_AUTO:              /* Have to back it out (fun!) */
    case TRACK_SKIP_AUTO_END_PLAYLIST: /* Still have the last codec used */
    {
        struct mp3entry *id3 = id3_get(PLAYING_ID3);
        struct mp3entry *ci_id3 = id3_get(CODEC_ID3);

        track_event_flags = TEF_NONE;

        if (time < 0)
        {
            time = id3->length + time;
            if (time < 0)
                time = 0;
        }
        /* Send event before clobbering the time if rewinding. */
        if (time == 0)
        {
            send_track_event(PLAYBACK_EVENT_TRACK_FINISH,
                             track_event_flags | TEF_REWIND, id3);
        }

        id3->elapsed = time;
        queue_reply(&audio_queue, 1);

        bool haltres = halt_decoding_track(pending == TRACK_SKIP_AUTO);

        /* Need this set in case ff/rw mode + error but _after_ the codec
           halt that will reset it */
        codec_seeking = true;

        /* If in transition, key will have changed - sync to it */
        position_key = pcmbuf_get_position_key();

        if (pending == TRACK_SKIP_AUTO && !track_list_advance_current(-1, NULL))
        {
            /* Not in list - must rebuffer at the current playlist index */
            if (audio_reset_and_rebuffer(TRACK_LIST_CLEAR_ALL, -1)
                    < LOAD_TRACK_OK)
            {
                /* Codec is stopped */
                break;
            }
        }

        /* Set after audio_fill_file_buffer to disable playing id3 clobber if
           rebuffer is needed */
        skip_pending = TRACK_SKIP_NONE;

        struct track_info cur_info;
        track_list_current(0, &cur_info);

        bool finish_load = cur_info.audio_hid < 0;
        if (finish_load)
        {
            // track is not yet loaded so simply update resume details for upcoming finish_load_track and quit
            playing_id3_sync(&cur_info, &(struct audio_resume_info){ time, 0 }, true);
            return;
        }

        if (pending == TRACK_SKIP_AUTO)
        {
            if (!bufreadid3(cur_info.id3_hid, ci_id3) ||
                !audio_init_codec(&cur_info, ci_id3))
            {
                /* We should have still been able to get it - skip it and move
                   onto the next one - like it or not this track is broken */
                break;
            }

            /* Set the codec API to the correct metadata and track info */
            ci.audio_hid = cur_info.audio_hid;
            ci.filesize = buf_filesize(cur_info.audio_hid);
            buf_set_base_handle(cur_info.audio_hid);
        }

        if (!haltres)
        {
            /* If codec must be (re)started, reset the resume info so that
               it doesn't execute resume procedures */
            ci_id3->elapsed = 0;
            ci_id3->offset = 0;
        }

        codec_seek(time);
        return;
        }

    case TRACK_SKIP_AUTO_NEW_PLAYLIST:
    {
        /* We cannot do this because the playlist must be reversed by one
           and it doesn't always return the same song when going backwards
           across boundaries as forwards (either because of randomization
           or inconsistency in deciding what the previous track should be),
           therefore the whole operation would often end up as nonsense -
           lock out seeking for a couple seconds */

        /* Sure as heck cancel seek mode too! */
        audio_ff_rewind_end();
        return;
        }

    default:
        /* Won't see this */
        return;
    }

    if (play_status == PLAY_STOPPED)
    {
        /* Playback ended because of an error completing a track load */
        return;
    }

    /* Always fake it as a codec start error which will handle mode
       cancellations and skip to the next track */
    audio_handle_track_load_status(LOAD_TRACK_ERR_START_CODEC);
}

#ifdef HAVE_IPOD_UI
/* p090-shuffle: the tracks buffered after the current one and their
   buffered bytes (the audio handle's file data in RAM): what a flush
   throws away and reads again, or what an append keeps */
static void ahead_bytes(int *tracks, unsigned long *bytes)
{
    struct track_info info;
    int k;

    *tracks = 0;
    *bytes = 0;
    for (k = 1; track_list_current(k, &info); k++)
    {
        struct mp3entry *id3 = bufgetid3(info.id3_hid);
        off_t rem;

        (*tracks)++;
        if (info.audio_hid < 0 || !id3)
            continue;
        rem = buf_handle_remaining(info.audio_hid);
        if (rem >= 0 && (off_t)id3->filesize > rem)
            *bytes += (unsigned long)((off_t)id3->filesize - rem);
    }
}

/* p090-shuffle: entries were only appended at the end of the playlist
   (playlist_sync_append_ipodui(), a library shuffle's refill). Every
   track already buffered is still the next in play order, so nothing is
   dropped: a fill that stopped at the old end (END_OF_PLAYLIST, or
   FINISHED once its last track was in) is told to go on at the next
   buffer-low event, where it left off (playlist_peek_offset), as a full
   buffer does. An automatic change under way (TRACK_SKIP_AUTO: the next
   track already decoding) keeps it too: nothing buffered became wrong,
   where the flush restarts the playing track. Any other state takes the
   flush (a new playlist's change, the end of the playlist already
   decided, a stopped fill: a frequency switch). Returns whether it was
   handled here. */
static bool audio_on_audio_append(void)
{
    int n;
    unsigned long b;

    if (skip_pending != TRACK_SKIP_NONE && skip_pending != TRACK_SKIP_AUTO)
        return false;
    switch (filling)
    {
    case STATE_FILLING:
    case STATE_FULL:
        break;              /* its next load peeks past the old end */
    case STATE_END_OF_PLAYLIST:
    case STATE_FINISHED:
        /* the main loop registers the buffer-low event again
           (buf_get_watermark() == 0 in END_OF_PLAYLIST) */
        filling = STATE_END_OF_PLAYLIST;
        break;
    default:
        return false;
    }
    ahead_bytes(&n, &b);
    ui_log("audio", "append kept=%d kb=%lu", n, b / 1024);
    return true;
}
#endif /* HAVE_IPOD_UI */

/* Invalidates all but currently playing track
   (Q_AUDIO_FLUSH; data 1: the ipodui append, audio_playlist_appended()) */
static void audio_on_audio_flush(int append)
{
    logf("%s", __func__);

    if (track_list_empty())
        return; /* Nothing to flush out */

#ifdef HAVE_IPOD_UI
    if (append && audio_on_audio_append())
        return;
    {
        int n;
        unsigned long b;

        ahead_bytes(&n, &b);
        ui_log("audio", "flush dropped=%d kb=%lu append=%d fill=%d skip=%d",
               n, b / 1024, append, (int)filling, (int)skip_pending);
    }
#else
    (void)append;
#endif

    switch (skip_pending)
    {
    case TRACK_SKIP_NONE:
    case TRACK_SKIP_AUTO_END_PLAYLIST:
        /* Remove all but the currently playing track from the list and
           refill after that */
        track_list_clear(TRACK_LIST_KEEP_CURRENT);
        playlist_peek_offset = 0;
        id3_write_locked(UNBUFFERED_ID3, NULL);
        audio_update_and_announce_next_track(NULL);

        /* Ignore return since it's about the next track, not this one */
        audio_fill_file_buffer();

        if (skip_pending == TRACK_SKIP_NONE)
            break;

        /* There's now a track after this one now - convert to auto skip -
           no skip should pend right now because multiple flush messages can
           be fired which would cause a restart in the below cases */
        skip_pending = TRACK_SKIP_NONE;
        audio_clear_track_notifications();
        audio_queue_post(Q_AUDIO_CODEC_COMPLETE, CODEC_OK);
        break;

    case TRACK_SKIP_AUTO:
    case TRACK_SKIP_AUTO_NEW_PLAYLIST:
        /* Precisely removing what it already decoded for the next track is
           not possible so a restart is required in order to continue the
           currently playing track without the now invalid future track
           playing */
        audio_start_playback(NULL, AUDIO_START_RESTART);
        break;

    default: /* Nothing else is a state */
        break;
    }
}

/* Called by audio thread when playback is started */
void audio_playback_handler(struct queue_event *ev)
{
    while (1)
    {
        switch (ev->id)
        {
        /** Codec and track change messages **/
        case Q_AUDIO_CODEC_COMPLETE:
            /* Codec is done processing track and has gone idle */
            LOGFQUEUE("playback < Q_AUDIO_CODEC_COMPLETE: %ld",
                      (long)ev->data);
            audio_on_codec_complete(ev->data);
            break;

        case Q_AUDIO_CODEC_SEEK_COMPLETE:
            /* Codec is done seeking */
            LOGFQUEUE("playback < Q_AUDIO_SEEK_COMPLETE");
            audio_on_codec_seek_complete();
            break;

        case Q_AUDIO_TRACK_CHANGED:
            /* PCM track change done */
            LOGFQUEUE("playback < Q_AUDIO_TRACK_CHANGED");
            audio_on_track_changed(ev->data != 0);
            break;

#ifdef HAVE_IPOD_UI
        case Q_AUDIO_TC_KICK:
            /* #298: the tick saw the PCM's notice: the scan below takes
               it (a late or repeated kick finds nothing: harmless) */
            break;
#endif

        /** Control messages **/
        case Q_AUDIO_PLAY:
            LOGFQUEUE("playback < Q_AUDIO_PLAY");
            audio_start_playback((struct audio_resume_info *)ev->data, 0);
            break;

#ifdef HAVE_RECORDING
        /* So we can go straight from playback to recording */
        case Q_AUDIO_INIT_RECORDING:
#endif
        case SYS_USB_CONNECTED:
        case Q_AUDIO_STOP:
            LOGFQUEUE("playback < Q_AUDIO_STOP");
#ifdef HAVE_IPOD_UI
            quiet_stop = ev->data == 2;     /* a paused shrink's stop */
            audio_stop_playback();
            quiet_stop = false;
#else
            audio_stop_playback();
#endif
            if (ev->data != 0)
            {
                queue_clear(&audio_queue);
#ifdef HAVE_IPOD_UI
                pause_posted = false;   /* #345: dropped with the rest */
                pause_held = false;     /* #362: with it */
#endif
            }
            return; /* no more playback */

        case Q_AUDIO_PAUSE:
            LOGFQUEUE("playback < Q_AUDIO_PAUSE");
#ifdef HAVE_IPOD_UI
            if (ev->data == PAUSE_POSTED)
            {   /* #345: the latest wish (no yield between the two) */
                pause_posted = false;
                audio_on_pause(pause_wanted);
                pause_held = false;     /* #362: taken (or stopped) */
                break;
            }
#endif
            audio_on_pause(ev->data);
#ifdef HAVE_IPOD_UI
            if (ev->data)
                pause_held = false;     /* #362: audio_pause()'s hold */
#endif
            break;

        case Q_AUDIO_SKIP:
            LOGFQUEUE("playback < Q_AUDIO_SKIP");
            audio_on_skip();
            break;

        case Q_AUDIO_DIR_SKIP:
            LOGFQUEUE("playback < Q_AUDIO_DIR_SKIP");
            audio_on_dir_skip(ev->data);
            break;

        case Q_AUDIO_PRE_FF_REWIND:
            LOGFQUEUE("playback < Q_AUDIO_PRE_FF_REWIND");
            audio_on_pre_ff_rewind();
            break;

        case Q_AUDIO_FF_REWIND:
            LOGFQUEUE("playback < Q_AUDIO_FF_REWIND");
            audio_on_ff_rewind(ev->data);
            break;

        case Q_AUDIO_FLUSH:
            LOGFQUEUE("playback < Q_AUDIO_FLUSH: %d", (int)ev->data);
            audio_on_audio_flush(ev->data);
            break;

        /** Buffering messages **/
        case Q_AUDIO_BUFFERING:
            /* some buffering event */
            LOGFQUEUE("playback < Q_AUDIO_BUFFERING: %d", (int)ev->data);
            audio_on_buffering(ev->data);
            break;

        case Q_AUDIO_FILL_BUFFER:
            /* continue buffering next track */
            LOGFQUEUE("playback < Q_AUDIO_FILL_BUFFER");
            audio_on_fill_buffer();
            break;

        case Q_AUDIO_FINISH_LOAD_TRACK:
            /* metadata is buffered */
            LOGFQUEUE("playback < Q_AUDIO_FINISH_LOAD_TRACK");
            audio_on_finish_load_track(ev->data);
            break;

        case Q_AUDIO_HANDLE_FINISHED:
            /* some other type is buffered */
            LOGFQUEUE("playback < Q_AUDIO_HANDLE_FINISHED");
            audio_on_handle_finished(ev->data);
            break;

        /** Miscellaneous messages **/
#ifdef HAVE_IPOD_UI
        case Q_AUDIO_FILL_HELD:
            /* #326: the boost goes below (a held fill's state) */
            LOGFQUEUE("playback < Q_AUDIO_FILL_HELD");
            ui_log("audio", "fill held state=%d", (int)filling);
            break;

        case Q_AUDIO_GIVE:
            LOGFQUEUE("playback < Q_AUDIO_GIVE");
            audio_on_give((struct audio_give *)ev->data);
            if (ev->data == (intptr_t)&async_give)
                async_give_posted = false;
            if (play_status == PLAY_STOPPED)
                return;     /* the restart failed: stopped */
            break;
#endif
#ifdef HAVE_HIRATE_OUT
        case Q_AUDIO_RATE_REPICK:
            /* #270: the high rates allowed changed (a fallback, the
               setting): the playing track moves to its new output rate,
               resumed where it was (the remake restarts it) */
            LOGFQUEUE("playback < Q_AUDIO_RATE_REPICK");
            if (play_status != PLAY_STOPPED)
                audio_auto_change_frequency(audio_current_track(), true);
            break;
#endif
#ifdef PCMBUF_FMT_SWITCH
        case Q_AUDIO_FMT_SWITCH:
            /* #214: the output reached the next track's format: re-clock
               and restart, no re-buffer */
            LOGFQUEUE("playback < Q_AUDIO_FMT_SWITCH");
            pcmbuf_fmt_switch();
            break;
#endif
        case Q_AUDIO_REMAKE_AUDIO_BUFFER:
            /* buffer needs to be reinitialized */
            LOGFQUEUE("playback < Q_AUDIO_REMAKE_AUDIO_BUFFER");
            audio_start_playback(NULL, AUDIO_START_RESTART | AUDIO_START_NEWBUF);
            if (play_status == PLAY_STOPPED)
                return; /* just need to change buffer state */
            break;

#ifdef HAVE_DISK_STORAGE
        case Q_AUDIO_UPDATE_WATERMARK:
            /* buffering watermark needs updating */
            LOGFQUEUE("playback < Q_AUDIO_UPDATE_WATERMARK: %d",
                      (int)ev->data);
            audio_update_filebuf_watermark(ev->data);
            if (play_status == PLAY_STOPPED)
                return; /* just need to update setting */
            break;
#endif /* HAVE_DISK_STORAGE */

        case SYS_TIMEOUT:
            LOGFQUEUE_SYS_TIMEOUT("playback < SYS_TIMEOUT");
            break;

        default:
            /* LOGFQUEUE("audio < default : %08lX", ev->id); */
            break;
        } /* end switch */

#ifdef HAVE_DAC_STANDBY
        dac_idle_poll();    /* P15: codec standby once PCM has stopped */
#endif

        switch (filling)
        {
        /* Active states */
        case STATE_FULL:
        case STATE_END_OF_PLAYLIST:
            if (buf_get_watermark() == 0)
            {
                /* End of buffering for now, let's calculate the watermark,
                   register for a low buffer event and unboost */
                audio_update_filebuf_watermark(0);
                add_event_ex(BUFFER_EVENT_BUFFER_LOW, true,
                        buffer_event_buffer_low_callback, NULL);
            }
            /* Fall-through */
        case STATE_FINISHED:
        case STATE_STOPPED:
            /* All data was buffered */
            cancel_cpu_boost();
            /* Fall-through */
        case STATE_FILLING:
        case STATE_ENDING:
#ifdef HAVE_IPOD_UI
            /* #326: a fill held from sleep entry to the wake does not
               end, so it keeps no boost: the next fill boosts again
               (audio_fill_file_buffer()) */
            if (buffering_fill_held())
                cancel_cpu_boost();
#endif
            if (audio_pcmbuf_track_change_scan())
            {
                /* Transfer notification to audio queue event */
                ev->id = Q_AUDIO_TRACK_CHANGED;
                ev->data = 1;
            }
            else
            {
#if defined(HAVE_IPOD_UI)
                /* P19 19-1a: no poll between tracks. The PCM side's
                 * notice (audio_pcmbuf_track_change_post(), from the
                 * FIQ, which can't post) exists only while an automatic
                 * skip is pending; the tick kicks the thread on it
                 * (#298), so that keeps only a 1 s backstop poll;
                 * a paused stream keeps HZ/2 for dac_idle_poll() until
                 * the codec's standby. Everything else here (watermark,
                 * boost, fill state) follows an event that posts. */
                struct qw_audio_in qa = {
                    .skip_pending = skip_pending != TRACK_SKIP_NONE,
                    .paused = play_status == PLAY_PAUSED,
                    .kicked = true,     /* #298: audio_track_change_tick() */
#ifdef HAVE_DAC_STANDBY
                    .dac_pending = dac_idle_pending(),
#endif
                };
                long tmo = qw_audio_wait(&qa, HZ);
                if (tmo == QW_BLOCK)
                    queue_wait(&audio_queue, ev);
                else
                    queue_wait_w_tmo(&audio_queue, ev, tmo);
                DEVSTATS_POLL(DEVSTATS_POLL_AUDIO, ev->id == SYS_TIMEOUT);
#else
                /* If doing auto skip, poll pcmbuf track notifications a bit
                   faster to promply detect the transition */
                queue_wait_w_tmo(&audio_queue, ev,
                    skip_pending == TRACK_SKIP_NONE ? HZ/2 : HZ/10);
#endif
            }
            break;

        /* Idle states */
        default:
#ifdef HAVE_DAC_STANDBY
            /* P15: a timed wait only while a DAC standby is still due */
            if (dac_idle_pending())
            {
                queue_wait_w_tmo(&audio_queue, ev, HZ/2);
                break;
            }
#endif
            queue_wait(&audio_queue, ev);
        }
    } /* end while */
}


/* --- Buffering callbacks --- */

/* Called when fullness is below the watermark level */
static void buffer_event_buffer_low_callback(unsigned short id, void *ev_data, void *user_data)
{
    logf("low buffer callback");
    LOGFQUEUE("buffering > audio Q_AUDIO_BUFFERING: buffer low");
    audio_queue_post(Q_AUDIO_BUFFERING, BUFFER_EVENT_BUFFER_LOW);
    (void)id;
    (void)ev_data;
    (void)user_data;
}

#ifdef HAVE_IPOD_UI
/* #326: sleep entry held the fills (buffering.c): the audio thread's
   fill boost goes at its next pass (the boost is that thread's own) */
static void buffer_event_fill_held_callback(unsigned short id, void *ev_data)
{
    audio_queue_post(Q_AUDIO_FILL_HELD, 0);
    (void)id;
    (void)ev_data;
}
#endif

/* Called when handles must be discarded in order to buffer new data */
static void buffer_event_rebuffer_callback(unsigned short id, void *ev_data)
{
    logf("rebuffer callback");
    LOGFQUEUE("buffering > audio Q_AUDIO_BUFFERING: rebuffer");
    audio_queue_post(Q_AUDIO_BUFFERING, BUFFER_EVENT_REBUFFER);
    (void)id;
    (void)ev_data;
}

/* A handle has completed buffering and all required data is available */
static void buffer_event_finished_callback(unsigned short id, void *ev_data)
{
    (void)id;
    int hid = *(const int *)ev_data;
    int htype = buf_handle_data_type(hid);

    logf("handle %d finished buffering (type:%d)", hid, htype);

    /* Limit queue traffic */
    switch (htype)
    {
    case TYPE_ID3:
        /* The metadata handle for the last loaded track has been buffered.
           We can ask the audio thread to load the rest of the track's data. */
        LOGFQUEUE("buffering > audio Q_AUDIO_FINISH_LOAD_TRACK: %d", hid);
        audio_queue_post(Q_AUDIO_FINISH_LOAD_TRACK, hid);
        break;

    case TYPE_PACKET_AUDIO:
    case TYPE_ATOMIC_AUDIO:
        LOGFQUEUE("buffering > audio Q_AUDIO_HANDLE_FINISHED: %d", hid);
        audio_queue_post(Q_AUDIO_HANDLE_FINISHED, hid);
        break;

    default:
        /* Don't care to know about these */
        break;
    }
}


/** -- Codec callbacks -- **/

/* Update elapsed time for next PCM insert */
void audio_codec_update_elapsed(unsigned long elapsed)
{
    ab_position_report(elapsed);

    /* Save in codec's id3 where it is used at next pcm insert */
    id3_get(CODEC_ID3)->elapsed = elapsed;
}

/* Update offset for next PCM insert */
void audio_codec_update_offset(size_t offset)
{
    /* Save in codec's id3 where it is used at next pcm insert */
    id3_get(CODEC_ID3)->offset = offset;
}

/* Codec has finished running */
void audio_codec_complete(int status)
{
#ifdef AB_REPEAT_ENABLE
    if (status >= CODEC_OK)
    {
        /* Normal automatic skip */
        ab_end_of_track_report();
    }
#endif

    LOGFQUEUE("codec > audio Q_AUDIO_CODEC_COMPLETE: %d", status);
    audio_queue_post(Q_AUDIO_CODEC_COMPLETE, status);
}

/* Codec has finished seeking */
void audio_codec_seek_complete(void)
{
    LOGFQUEUE("codec > audio Q_AUDIO_CODEC_SEEK_COMPLETE");
    audio_queue_post(Q_AUDIO_CODEC_SEEK_COMPLETE, 0);
}


/** --- Pcmbuf callbacks --- **/

/* Update the elapsed and offset from the information cached during the
   PCM buffer insert */
void audio_pcmbuf_position_callback(unsigned long elapsed, off_t offset,
                                    unsigned int key)
{
    if (key == position_key)
    {
        struct mp3entry *id3 = id3_get(PLAYING_ID3);
        id3->elapsed = elapsed;
        id3->offset = offset;
        iap_on_track_time_position(elapsed);
    }
}

/* Synchronize position info to the codec's */
void audio_pcmbuf_sync_position(void)
{
    audio_pcmbuf_position_callback(ci.id3->elapsed, ci.id3->offset,
                                   pcmbuf_get_position_key());
}

#ifdef HAVE_CORE_LAYOUT_A
/* rc.6: the FIQ's notice (on the COP), the counter alone: no queue call
 * from a FIQ on the other core (cop_shared_check.py --fiq) */
void audio_pcmbuf_track_change_fiq(void)
{
    audio_pcmbuf_track_change_post();
}
#endif

/* Post message from pcmbuf that the end of the previous track has just
 * been played */
void audio_pcmbuf_track_change(bool pcmbuf)
{
    if (pcmbuf)
    {
        /* Notify of the change in special-purpose semaphore object */
        LOGFQUEUE("pcmbuf > pcmbuf Q_AUDIO_TRACK_CHANGED");
        audio_pcmbuf_track_change_post();
    }
    else
    {
        /* Safe to post directly to the queue */
        LOGFQUEUE("pcmbuf > audio Q_AUDIO_TRACK_CHANGED");
        audio_queue_post(Q_AUDIO_TRACK_CHANGED, 0);
    }
}

/* May pcmbuf start PCM playback when the buffer is full enough? */
bool audio_pcmbuf_may_play(void)
{
    return play_status == PLAY_PLAYING && !ff_rw_mode && !pause_on_track_change
#ifdef HAVE_IPOD_UI
           && !pause_held           /* #362: a pause the thread owes */
#endif
           ;
}


/** -- External interfaces -- **/

/* Get a copy of the id3 data for the for current track + offset + skip delta */
bool audio_peek_track(struct mp3entry *id3, int offset)
{
    bool retval = false;

    id3_mutex_lock();

    if (play_status != PLAY_STOPPED)
    {
        id3->path[0] = '\0'; /* Null path means it should be filled now */
        retval = audio_get_track_metadata(offset + skip_offset, id3) &&
                id3->path[0] != '\0';
    }

    id3_mutex_unlock();

    return retval;
}

/* Return the mp3entry for the currently playing track */
struct mp3entry * audio_current_track(void)
{
    struct mp3entry *id3;

    id3_mutex_lock();

#ifdef AUDIO_FAST_SKIP_PREVIEW
    if (skip_offset != 0)
    {
        /* This is a peekahead */
        id3 = id3_get(PLAYING_PEEK_ID3);
        audio_peek_track(id3, 0);
    }
    else
#endif
    {
        /* Normal case */
        id3 = id3_get(PLAYING_ID3);
        audio_get_track_metadata(0, id3);
    }

    id3_mutex_unlock();

    return id3;
}

/* Obtains the mp3entry for the next track from the current */
struct mp3entry * audio_next_track(void)
{
    struct mp3entry *id3 = id3_get(NEXTTRACK_ID3);

    id3_mutex_lock();

#ifdef AUDIO_FAST_SKIP_PREVIEW
    if (skip_offset != 0)
    {
        /* This is a peekahead */
        if (!audio_peek_track(id3, 1))
            id3 = NULL;
    }
    else
#endif
    {
        /* Normal case */
        if (!audio_get_track_metadata(1, id3))
            id3 = NULL;
    }

    id3_mutex_unlock();

    return id3;
}

/* Start playback at the specified elapsed time or offset */
void audio_play(unsigned long elapsed, unsigned long offset)
{
    logf("audio_play");
#ifdef HAVE_IPOD_UI
    st_t[0] = st_now();
    st_t[1] = st_t[2] = st_t[3] = 0;
    st_restarts = 0;
    st_load_us = st_tag = st_buf = 0;
    memset(st_s, 0, sizeof(st_s));
    st_in_n = st_in_us = st_in_max = st_ev_us = 0;
    st_on = 1;
#endif

#ifdef PLAYBACK_VOICE
    /* Truncate any existing voice output so we don't have spelling
     * etc. over the first part of the played track */
    talk_force_shutup();
#endif

    LOGFQUEUE("audio >| audio Q_AUDIO_PLAY: %lu %lX", elapsed, offset);
    DEVSTATS_REQUEST(DEVSTATS_REQ_PLAY);    /* ProkBox M0: tap to PCM */
    audio_queue_send(Q_AUDIO_PLAY,
                     (intptr_t)&(struct audio_resume_info){ elapsed, offset });
}

/* Stop playback if playing */
void audio_stop(void)
{
    LOGFQUEUE("audio >| audio Q_AUDIO_STOP");
    audio_queue_send(Q_AUDIO_STOP, 0);
}

/* Pause playback if playing */
void audio_pause(void)
{
    LOGFQUEUE("audio >| audio Q_AUDIO_PAUSE");
#ifdef HAVE_IPOD_UI
    if (quiet_restart)          /* M-a: queue behind the restart, return */
    {
        audio_queue_post(Q_AUDIO_PAUSE, true);
        return;
    }
    pause_pcm_hold(true);   /* #362: quiet now, not after the thread's fill */
#endif
    audio_queue_send(Q_AUDIO_PAUSE, true);
}

#ifdef HAVE_IPOD_UI
/* #362: the PCM half of a pause, from the posting thread, ahead of the
 * audio thread (which may sit in a track load or a fill's storage waits
 * for seconds). pause: hold a playing stream, exactly as audio_on_pause()
 * would (the pause tick, the fade or the channel pause); !pause: undo a
 * hold the thread has not taken yet. The thread's state (play_status, the
 * iap note, the event) stays the thread's: it reconciles from the queued
 * Q_AUDIO_PAUSE. Called on the CPU only (be_dispatch, audio_pause()'s
 * remote call), so it never runs beside the audio thread there: the CPU's
 * threads switch only where they block or yield, and nothing here does
 * (pcm_play_lock guards the FIQ/DMA side, on either core). */
static void pause_pcm_hold(bool pause)
{
    XCORE_ASSERT_CPU("pause_pcm_hold");
    if (pause)
    {
        if (pause_held || play_status != PLAY_PLAYING || ff_rw_mode
            || quiet_restart)
            return;             /* nothing sounds, or already held */
        pause_held = true;
        ui_log("audio", "pause held early");
        pcmbuf_note_pause(true);
        pcmbuf_fade(global_settings.fade_on_stop, false);
        if (!global_settings.fade_on_stop)
            pcmbuf_pause(true);
    }
    else if (pause_held)
    {
        pause_held = false;
        if (play_status != PLAY_PLAYING)
            return;             /* the thread paused or stopped meanwhile
                                   (a pause at a track's end): it stands */
        ui_log("audio", "pause hold undone");
        pcmbuf_note_pause(false);
        pcmbuf_fade(global_settings.fade_on_stop, true);
        if (!ff_rw_mode)
            pcmbuf_pause(false);
    }
}

/* #345: pause (or resume) without waiting for the audio thread */
void audio_pause_post(bool pause)
{
    LOGFQUEUE("audio > audio Q_AUDIO_PAUSE posted %d", (int)pause);
    if (!pause)
        DEVSTATS_REQUEST(DEVSTATS_REQ_RESUME);
    pause_pcm_hold(pause);      /* #362: the sound stops now */
    pause_wanted = pause;
    if (!pause_posted)
    {
        pause_posted = true;
        audio_queue_post(Q_AUDIO_PAUSE, PAUSE_POSTED);
    }
}

int audio_pause_pending(void)
{
    bool posted = pause_posted;
    bool wanted = pause_wanted;

    return posted ? wanted : -1;
}
#endif

/* This sends a stop message and the audio thread will dump all its
   subsequent messages */
void audio_hard_stop(void)
{
    /* Stop playback */
    LOGFQUEUE("audio >| audio Q_AUDIO_STOP: 1");
    audio_queue_send(Q_AUDIO_STOP, 1);
#ifdef PLAYBACK_VOICE
    /* Stop voice */
    voice_stop();
#endif
    /* Stop PCM */
    pcm_play_stop();
    audiobuf_handle = core_free(audiobuf_handle);
}

/* Resume playback if paused */
void audio_resume(void)
{
    LOGFQUEUE("audio >| audio Q_AUDIO_PAUSE resume");
    DEVSTATS_REQUEST(DEVSTATS_REQ_RESUME);
#ifdef HAVE_IPOD_UI
    if (quiet_restart)          /* M-a: queue behind the restart, return */
    {
        audio_queue_post(Q_AUDIO_PAUSE, false);
        return;
    }
#endif
    audio_queue_send(Q_AUDIO_PAUSE, false);
}

/* Internal function used by REPEAT_ONE extern playlist.c */
bool audio_pending_track_skip_is_manual(void)
{
    logf("Track change is: %s", track_skip_is_manual ? "Manual": "Auto");
    return track_skip_is_manual;
}

/* Skip the specified number of tracks forward or backward from the current */
void audio_skip(int offset)
{
    id3_mutex_lock();

    /* If offset has to be backed-out to stay in range, no skip is done */
    int accum = skip_offset + offset;

    while (offset != 0 && !playlist_check(accum))
    {
        offset += offset < 0 ? 1 : -1;
        accum = skip_offset + offset;
    }

    if (offset != 0)
    {
        /* Accumulate net manual skip count since the audio thread last
           processed one */
        skip_offset = accum;

        system_sound_play(SOUND_TRACK_SKIP);

        LOGFQUEUE("audio > audio Q_AUDIO_SKIP %d", offset);

#ifdef AUDIO_FAST_SKIP_PREVIEW
        /* Do this before posting so that the audio thread can correct us
           when things settle down - additionally, if audio gets a message
           and the delta is zero, the Q_AUDIO_SKIP handler (audio_on_skip)
           handler a skip event with the correct info but doesn't skip */
        send_event(PLAYBACK_EVENT_TRACK_SKIP, NULL);
#endif /* AUDIO_FAST_SKIP_PREVIEW */

        /* Playback only needs the final state even if more than one is
           processed because it wasn't removed in time */
        queue_remove_from_head(&audio_queue, Q_AUDIO_SKIP);
        DEVSTATS_REQUEST(DEVSTATS_REQ_SKIP);
        audio_queue_post(Q_AUDIO_SKIP, 0);
    }
    else
    {
        /* No more tracks */
        system_sound_play(SOUND_TRACK_NO_MORE);
    }

    id3_mutex_unlock();
}

/* Skip one track forward from the current */
void audio_next(void)
{
    audio_skip(1);
}

/* Skip one track backward from the current */
void audio_prev(void)
{
    audio_skip(-1);
}

/* Move one directory forward */
void audio_next_dir(void)
{
    LOGFQUEUE("audio > audio Q_AUDIO_DIR_SKIP 1");
    DEVSTATS_REQUEST(DEVSTATS_REQ_SKIP);
    audio_queue_post(Q_AUDIO_DIR_SKIP, 1);
}

/* Move one directory backward */
void audio_prev_dir(void)
{
    LOGFQUEUE("audio > audio Q_AUDIO_DIR_SKIP -1");
    DEVSTATS_REQUEST(DEVSTATS_REQ_SKIP);
    audio_queue_post(Q_AUDIO_DIR_SKIP, -1);
}

/* Pause playback in order to start a seek that flushes the old audio */
void audio_pre_ff_rewind(void)
{
    LOGFQUEUE("audio > audio Q_AUDIO_PRE_FF_REWIND");
    audio_queue_post(Q_AUDIO_PRE_FF_REWIND, 0);
}

/* Seek to the new time in the current track */
void audio_ff_rewind(long time)
{
    LOGFQUEUE("audio > audio Q_AUDIO_FF_REWIND");
    DEVSTATS_REQUEST(DEVSTATS_REQ_SEEK);
    audio_queue_post(Q_AUDIO_FF_REWIND, time);
}

/* Clear all but the currently playing track then rebuffer */
void audio_flush_and_reload_tracks(void)
{
    LOGFQUEUE("audio > audio Q_AUDIO_FLUSH");
    audio_queue_post(Q_AUDIO_FLUSH, 0);
}

#ifdef HAVE_IPOD_UI
/* p090-shuffle: the playlist only grew at its end; what is buffered stays
   (falls back to the flush in a state that needs it) */
void audio_playlist_appended(void)
{
    LOGFQUEUE("audio > audio Q_AUDIO_FLUSH append");
    audio_queue_post(Q_AUDIO_FLUSH, 1);
}
#endif

/** --- Miscellaneous public interfaces --- **/

#ifdef HAVE_ALBUMART
/* Return which album art handle is current for the user in the given slot */
int playback_current_aa_hid(int slot)
{
    if ((unsigned)slot < MAX_MULTIPLE_AA)
    {
        struct track_info user_cur;
        bool have_info = track_list_user_current(skip_offset, &user_cur);

        if (!have_info && abs(skip_offset) <= 1)
        {
            /* Give the actual position a go */
            have_info = track_list_user_current(0, &user_cur);
        }

        if (have_info)
            return user_cur.aa_hid[slot];
    }

    return ERR_HANDLE_NOT_FOUND;
}

/* Find an album art slot that doesn't match the dimensions of another that
   is already claimed - increment the use count if it is */
int playback_claim_aa_slot(struct dim *dim)
{
    /* First try to find a slot already having the size to reuse it since we
       don't want albumart of the same size buffered multiple times */
    FOREACH_ALBUMART(i)
    {
        struct albumart_slot *slot = &albumart_slots[i];

        if (slot->dim.width == dim->width &&
            slot->dim.height == dim->height)
        {
            slot->used++;
            return i;
        }
    }

    /* Size is new, find a free slot */
    FOREACH_ALBUMART(i)
    {
        if (!albumart_slots[i].used)
        {
            albumart_slots[i].used++;
            albumart_slots[i].dim = *dim;
            return i;
        }
    }

    /* Sorry, no free slot */
    return -1;
}

/* Invalidate the albumart_slot - decrement the use count if > 0 */
void playback_release_aa_slot(int slot)
{
    if ((unsigned)slot < MAX_MULTIPLE_AA)
    {
        struct albumart_slot *aa_slot = &albumart_slots[slot];

        if (aa_slot->used > 0)
            aa_slot->used--;
    }
}

void playback_update_aa_dims(void)
{
    LOGFQUEUE("audio >| audio Q_AUDIO_REMAKE_AUDIO_BUFFER");
    audio_queue_send(Q_AUDIO_REMAKE_AUDIO_BUFFER, 0);
}
#endif /* HAVE_ALBUMART */

/* Return file byte offset */
int audio_get_file_pos(void)
{
    return id3_get(PLAYING_ID3)->offset;
}

/* Return total file buffer length after accounting for the talk buf */
size_t audio_get_filebuflen(void)
{
    return buf_length();
}

#ifdef HAVE_IPOD_UI
void audio_buffer_regrow(void)
{
    audiobuf_regrow = true;
}
#endif

/* How many tracks exist on the buffer - full or partial */
unsigned int audio_track_count(void)
#ifndef __APPLE__
    __attribute__((alias("track_list_count")));
#else
{
   return track_list_count();
}
#endif

/* Return total ringbuffer space occupied - ridx to widx */
long audio_filebufused(void)
{
    return buf_used();
}


/** -- Settings -- **/

/* Enable or disable cuesheet support and allocate/don't allocate the
   extra associated resources */
void audio_set_cuesheet(bool enable)
{
    if (play_status == PLAY_STOPPED || !enable != !get_current_cuesheet())
    {
        LOGFQUEUE("audio >| audio Q_AUDIO_REMAKE_AUDIO_BUFFER");
        audio_queue_send(Q_AUDIO_REMAKE_AUDIO_BUFFER, 0);
    }
}

#ifdef HAVE_DISK_STORAGE
/* Set the audio antiskip buffer margin in SECONDS */
void audio_set_buffer_margin(int seconds)
{
    logf("buffer margin: %u", (unsigned) seconds);
    LOGFQUEUE("audio > audio Q_AUDIO_UPDATE_WATERMARK: %u",(unsigned) seconds);
    audio_queue_post(Q_AUDIO_UPDATE_WATERMARK, (unsigned) seconds); /*SECONDS*/
}
#endif /* HAVE_DISK_STORAGE */

#ifdef HAVE_CROSSFADE
/* Take necessary steps to enable or disable the crossfade setting */
void audio_set_crossfade(int enable)
{
    /* Tell it the next setting to use */
    pcmbuf_request_crossfade_enable(enable);

    /* Return if size hasn't changed or this is too early to determine
       which in the second case there's no way we could be playing
       anything at all */
    if (!pcmbuf_is_same_size())
    {
        LOGFQUEUE("audio >| audio Q_AUDIO_REMAKE_AUDIO_BUFFER");
        audio_queue_send(Q_AUDIO_REMAKE_AUDIO_BUFFER, 0);
    }
}
#endif /* HAVE_CROSSFADE */

#ifdef HAVE_PLAY_FREQ
#ifdef HAVE_PCM_24BIT_OUT
/* #289: the decoders that hand the DSP more than 16 bits whatever the
   file says: libmad (MP1/2/3, 28 fraction bits) and libfaad (AAC in MP4,
   RM or ADTS, 29). The DSP's 24-bit output stage keeps them */
static bool audio_codec_deep(int codectype)
{
    switch (codectype)
    {
    case AFMT_MPA_L1:
    case AFMT_MPA_L2:
    case AFMT_MPA_L3:
    case AFMT_MP4_AAC:
    case AFMT_MP4_AAC_HE:
    case AFMT_RM_AAC:
    case AFMT_AAC_BSF:
        return true;
    default:
        return false;
    }
}

/* ProkBox #268: the output depth for a track (apps/audiophile_core.c) */
static int audio_guess_depth(struct mp3entry *id3)
{
    return audiophile_pick_depth(id3->bits_per_sample,
                                 audio_codec_deep(id3->codectype),
#ifdef HAVE_CROSSFADE
                                 global_settings.crossfade != 0,
#else
                                 false,
#endif
                                 pcm_current_sink() == PCM_SINK_BUILTIN);
}
#endif

static unsigned long audio_guess_frequency(struct mp3entry *id3)
{
#ifdef HAVE_PCM_24BIT_OUT
    /* ProkBox #270: each family at its highest enabled rate, 88.2/96 kHz
       only with Settings > Audiophile on and this unit's self-test passed
       (apps/audiophile_core.c, host-tested); a build without it (0.8.3)
       allows none: 44.1/48 kHz, the rule the road-test build ran with
       the setting off */
    if (pcm_current_sink() == PCM_SINK_BUILTIN)
        return audiophile_pick_rate(id3->frequency,
                                    audiophile_hirate_allowed());
#endif
    const struct pcm_sink_caps* caps = pcm_sink_caps(pcm_current_sink());
    bool have_44 = false;
    bool have_48 = false;
    for (size_t i = 0; i < caps->num_samprs; i += 1)
    {
        if (caps->samprs[i] == SAMPR_44)
            have_44 = true;
        if (caps->samprs[i] == SAMPR_48)
            have_48 = true;
        /* Always upscale to 44.1 or better */
        if (id3->frequency >= SAMPR_44 && id3->frequency == caps->samprs[i])
            return id3->frequency;
    }
    unsigned long fallback = (id3->frequency % 4000) ? SAMPR_44 : SAMPR_48;
    if ((fallback == SAMPR_44 && have_44) || (fallback == SAMPR_48 && have_48))
        return fallback;
    else
        return caps->samprs[caps->default_freq];
}

#ifdef PCMBUF_FMT_SWITCH
/* #214: crossfade mixes two tracks at one format, so with it on a format
   change keeps the drain and re-buffer (logged as a rate gap) */
static bool audio_fmt_seamless(void)
{
#ifdef HAVE_CROSSFADE
    return global_settings.crossfade == 0;
#else
    return true;
#endif
}

/* the output rate and depth a track wants */
static unsigned long audio_track_format(struct mp3entry *id3, int *depth)
{
    *depth = audio_guess_depth(id3);
    if (global_settings.play_frequency == 0)
        return audio_guess_frequency(id3);
    return mixer_get_frequency();
}

/* #214: the codec moves on to the next track by itself (an automatic
   change): from here its PCM is written at that track's format, and the
   output switches to it at the boundary (pcmbuf.c) */
static void audio_fmt_next_track(void)
{
    struct track_info info;
    struct mp3entry *id3;
    unsigned long rate;
    int depth, wdepth;

    if (!audio_fmt_seamless() || !track_list_current(0, &info))
        return;
    id3 = valid_mp3entry(bufgetid3(info.id3_hid));
    if (!id3)
        return;
    rate = audio_track_format(id3, &depth);
    if (rate == pcmbuf_write_format(&wdepth) && depth == wdepth)
        return;
    ui_log("audio", "output next %lu/%d for %lu/%u", rate, depth,
           id3->frequency, (unsigned)id3->bits_per_sample);
    pcmbuf_set_write_format(rate, depth);
}

/* pcmbuf.c: the output stopped at another format, or a start found one
   waiting (the tick or the codec's thread) */
void audio_pcmbuf_fmt_switch_post(void)
{
    audio_queue_post(Q_AUDIO_FMT_SWITCH, 0);
}

/* pcmbuf.c: size the PCM buffer for the largest standard format (up to
   48 kHz at the deepest frame) the session may switch to without a
   remake. p090-floor: not for 88.2/96 kHz while the output is not there
   (pcmbuf.c sizes for the current format when that is larger): that
   doubled the buffer, 1.9 MB of the 64 MB unit's audio buffer at every
   rate, and left the paused window's library commit under the floor. A
   track change into 88.2/96 kHz keeps the switch seamless with 1.5 s
   buffered (24-bit); a start that changes the output to such a rate
   remakes the buffer at 3 s of it. */
size_t audio_pcmbuf_size_byterate(void)
{
    return audiophile_max_byterate(0,
                                   !audio_fmt_seamless(),
                                   pcm_current_sink() == PCM_SINK_BUILTIN);
}
#endif /* PCMBUF_FMT_SWITCH */

static bool audio_auto_change_frequency(struct mp3entry *id3, bool play)
{
    if (!valid_mp3entry(id3))
        return false;
#ifdef PCMBUF_FMT_SWITCH
    /* #214: a track buffered ahead keeps buffering whatever its format:
       the switch comes at its boundary, not by a drain and re-buffer */
    if (!play && audio_fmt_seamless())
        return false;
#endif
    unsigned long guessed_frequency = global_settings.play_frequency == 0 ? audio_guess_frequency(id3) : 0;
#ifdef HAVE_PCM_24BIT_OUT
    /* #268: a depth change remakes the buffer as a rate change does */
    int depth = audio_guess_depth(id3);
    if (!guessed_frequency)
        guessed_frequency = mixer_get_frequency();
#ifdef PCMBUF_FMT_SWITCH
    /* #214: a start or a manual skip remakes the buffer where the output
       or the write side (still at a track the codec had moved on to)
       differs from this track's format */
    int wdepth;
    unsigned long wrate = pcmbuf_write_format(&wdepth);
    if (mixer_get_frequency() != guessed_frequency ||
        mixer_get_depth() != depth ||
        wrate != guessed_frequency || wdepth != depth)
#else
    if (mixer_get_frequency() != guessed_frequency ||
        mixer_get_depth() != depth)
#endif
#else
    if (guessed_frequency && mixer_get_frequency() != guessed_frequency)
#endif
    {
        if (!play)
            return true;

#ifdef PLAYBACK_VOICE
        voice_stop();
#endif
#ifdef HAVE_PCM_24BIT_OUT
        ui_log("audio", "output %lu Hz %d-bit for %lu Hz %u-bit (ratio %lu:%lu)",
               guessed_frequency, depth, id3->frequency,
               (unsigned)id3->bits_per_sample,
               id3->frequency >= guessed_frequency ?
                   id3->frequency / guessed_frequency : 1UL,
               id3->frequency >= guessed_frequency ?
                   1UL : guessed_frequency / (id3->frequency ? id3->frequency : 1));
        mixer_set_depth(depth);
#endif
        mixer_set_frequency(guessed_frequency);
        audio_queue_post(Q_AUDIO_REMAKE_AUDIO_BUFFER, 0);
        return true;
    }
    return false;
}

void audio_set_playback_frequency(unsigned int sample_rate_hz)
{
    unsigned int sampr = 0;

    const struct pcm_sink_caps* caps = pcm_sink_caps(pcm_current_sink());
    for (size_t i = 0; i < caps->num_samprs; i += 1)
    {
        if (caps->samprs[i] == sample_rate_hz)
        {
            sampr = caps->samprs[i];
            break;
        }
    }

    if (sampr == 0)
    {
        if (audio_status() & (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE))
        {
            sampr = audio_guess_frequency(audio_current_track());
        }
        else
        {
            logf("could not set sample rate to %u hz", sample_rate_hz);
            return; /* leave as is */
        }
    }

    if (sampr != mixer_get_frequency())
    {
        mixer_set_frequency(sampr);
        LOGFQUEUE("audio >| audio Q_AUDIO_REMAKE_AUDIO_BUFFER");
        audio_queue_send(Q_AUDIO_REMAKE_AUDIO_BUFFER, 0);
    }
}
#endif /* HAVE_PLAY_FREQ */

unsigned int playback_status(void)
{
#ifdef HAVE_UI_THREAD_SPLIT
    /* ProkBox P19: read lock-free from the other core (febe_rpc.list
     * "direct: audio_status"). The audio thread sets quiet_restart before
     * the restart's stop and clears it after its start; one read of each
     * can still pair a status from inside the window (the stop) with the
     * flag read after the window closed. So: the status, the flag, the
     * status again; a status that changed meanwhile retries (ucop-fix2) */
    const volatile enum play_status *ps = &play_status;
    unsigned int st = *ps;
    int tries = 4;

    while (1)
    {
        bool quiet = quiet_restart;
        unsigned int again = *ps;

        if (again == st || --tries == 0)
            return quiet ? PLAY_PAUSED : again; /* paused throughout */
        st = again;
    }
#else
#ifdef HAVE_IPOD_UI
    if (quiet_restart)
        return PLAY_PAUSED;     /* the window's restart: paused throughout */
#endif
    return play_status;
#endif
}

/** -- Startup -- **/
void INIT_ATTR playback_init(void)
{
    logf("playback: initializing");

    /* Initialize the track buffering system */
    mutex_init(&id3_mutex);
    track_list_init();
    buffering_init();
#ifdef HAVE_CROSSFADE
    /* Set crossfade setting for next buffer init which should be about... */
    pcmbuf_request_crossfade_enable(global_settings.crossfade);
#endif
#ifdef HAVE_DISK_STORAGE
    audio_set_buffer_margin(global_settings.buffer_margin);
#endif
#ifdef HAVE_IPOD_UI
    tick_add_task(audio_track_change_tick);     /* #298 */
#endif
}
