/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2005 Dave Chapman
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

#ifndef _METADATA_H
#define _METADATA_H

#include "platform.h"

struct audiobook_chapters;

/* Metadata extras for the iPod UI shell (ID3 CHAP chapters, UTF-16 chapter
 * titles, embedded lyrics locator, per-chapter artwork; see chapters.h and
 * lyrics.h). Compiled into the shell build and the host tests (warble) only,
 * so the stock build is byte-identical. */
#if defined(HAVE_IPOD_UI) || defined(WARBLE)
#define HAVE_METADATA_EXTRAS
#endif

#define METADATA_EXCLUDE_ID3_PATH  (0x01) /* don't copy filename path to the id3 path buffer */
#define METADATA_CLOSE_FD_ON_EXIT  (0x02) /* close the filedescriptor when finished */
#define METADATA_EXCLUDE_NORMALIZE (0x04) /* don't normalize id3 text entries */
/* Audio file types. */
/* NOTE: The values of the AFMT_* items are used for the %fc tag in the WPS
         - so new entries MUST be added to the end to maintain compatibility.
 */
enum
{
    AFMT_UNKNOWN = 0,  /* Unknown file format */

    /* start formats */
    AFMT_MPA_L1,       /* MPEG Audio layer 1 */
    AFMT_MPA_L2,       /* MPEG Audio layer 2 */
    AFMT_MPA_L3,       /* MPEG Audio layer 3 */

    AFMT_AIFF,         /* Audio Interchange File Format */
    AFMT_PCM_WAV,      /* Uncompressed PCM in a WAV file */
    AFMT_OGG_VORBIS,   /* Ogg Vorbis */
    AFMT_FLAC,         /* FLAC */
    AFMT_MPC_SV7,      /* Musepack SV7 */
    AFMT_A52,          /* A/52 (aka AC3) audio */
    AFMT_WAVPACK,      /* WavPack */
    AFMT_MP4_ALAC,     /* Apple Lossless Audio Codec */
    AFMT_MP4_AAC,      /* Advanced Audio Coding (AAC) in M4A container */
    AFMT_SHN,          /* Shorten */
    AFMT_SID,          /* SID File Format */
    AFMT_ADX,          /* ADX File Format */
    AFMT_NSF,          /* NESM (NES Sound Format) */
    AFMT_SPEEX,        /* Ogg Speex speech */
    AFMT_SPC,          /* SPC700 save state */
    AFMT_APE,          /* Monkey's Audio (APE) */
    AFMT_WMA,          /* WMAV1/V2 in ASF */
    AFMT_WMAPRO,       /* WMA Professional in ASF */
    AFMT_MOD,          /* Amiga MOD File Format */
    AFMT_SAP,          /* Atari 8Bit SAP Format */
    AFMT_RM_COOK,      /* Cook in RM/RA */
    AFMT_RM_AAC,       /* AAC in RM/RA */
    AFMT_RM_AC3,       /* AC3 in RM/RA */
    AFMT_RM_ATRAC3,    /* ATRAC3 in RM/RA */
    AFMT_CMC,          /* Atari 8bit cmc format */
    AFMT_CM3,          /* Atari 8bit cm3 format */
    AFMT_CMR,          /* Atari 8bit cmr format */
    AFMT_CMS,          /* Atari 8bit cms format */
    AFMT_DMC,          /* Atari 8bit dmc format */
    AFMT_DLT,          /* Atari 8bit dlt format */
    AFMT_MPT,          /* Atari 8bit mpt format */
    AFMT_MPD,          /* Atari 8bit mpd format */
    AFMT_RMT,          /* Atari 8bit rmt format */
    AFMT_TMC,          /* Atari 8bit tmc format */
    AFMT_TM8,          /* Atari 8bit tm8 format */
    AFMT_TM2,          /* Atari 8bit tm2 format */
    AFMT_OMA_ATRAC3,   /* Atrac3 in Sony OMA container */
    AFMT_SMAF,         /* SMAF */
    AFMT_AU,           /* Sun Audio file */
    AFMT_VOX,          /* VOX */
    AFMT_WAVE64,       /* Wave64 */
    AFMT_TTA,          /* True Audio */
    AFMT_WMAVOICE,     /* WMA Voice in ASF */
    AFMT_MPC_SV8,      /* Musepack SV8 */
    AFMT_MP4_AAC_HE,   /* Advanced Audio Coding (AAC-HE) in M4A container */
    AFMT_AY,             /* AY (ZX Spectrum, Amstrad CPC Sound Format) */
#ifdef HAVE_FPU
    AFMT_VTX,            /* VTX (ZX Spectrum Sound Format) */
#endif
    AFMT_GBS,          /* GBS (Game Boy Sound Format) */
    AFMT_HES,          /* HES (Hudson Entertainment System Sound Format) */
    AFMT_SGC,          /* SGC (Sega Master System, Game Gear, Coleco Vision Sound Format) */
    AFMT_VGM,         /* VGM (Video Game Music Format) */
    AFMT_KSS,          /* KSS (MSX computer KSS Music File) */
    AFMT_OPUS,         /* Opus (see http://www.opus-codec.org ) */
    AFMT_AAC_BSF,

    /* add new formats at any index above this line to have a sensible order -
       specified array index inits are used */
    /* format arrays defined in id3.c */

    AFMT_NUM_CODECS,

#if defined(HAVE_RECORDING)
    /* masks to decompose parts */
    CODEC_AFMT_MASK    = 0x0fff,
    CODEC_TYPE_MASK    = 0x7000,

    /* switch for specifying codec type when requesting a filename */
    CODEC_TYPE_DECODER = (0 << 12), /* default */
    CODEC_TYPE_ENCODER = (1 << 12),
#endif /* defined(HAVE_RECORDING) */
};

#if (CONFIG_PLATFORM & PLATFORM_ANDROID)
#define CODEC_EXTENSION "so"
#define CODEC_PREFIX "lib"
#else
#define CODEC_EXTENSION "codec"
#define CODEC_PREFIX ""
#endif

#ifdef HAVE_RECORDING
enum rec_format_indexes
{
    __REC_FORMAT_START_INDEX = -1,

    /* start formats */

    REC_FORMAT_PCM_WAV,
    REC_FORMAT_AIFF,
    REC_FORMAT_WAVPACK,
    REC_FORMAT_MPA_L3,

    /* add new formats at any index above this line to have a sensible order -
       specified array index inits are used
       REC_FORMAT_CFG_NUM_BITS should allocate enough bits to hold the range
       REC_FORMAT_CFG_VALUE_LIST should be in same order as indexes
    */

    REC_NUM_FORMATS,

    REC_FORMAT_DEFAULT = REC_FORMAT_PCM_WAV,
    REC_FORMAT_CFG_NUM_BITS = 2
};

#define REC_FORMAT_CFG_VAL_LIST "wave,aiff,wvpk,mpa3"

/* get REC_FORMAT_* corresponding AFMT_* */
extern const int rec_format_afmt[REC_NUM_FORMATS];
/* get AFMT_* corresponding REC_FORMAT_* */
/* unused: extern const int afmt_rec_format[AFMT_NUM_CODECS]; */

#define AFMT_ENTRY(label, root_fname, enc_root_fname, func, ext_list) \
    { label, root_fname, func, ext_list }
#define AFMT_ENTRY_ENC(label, root_fname, enc_root_fname, func, ext_list) enc_root_fname
const char *get_codec_enc_root_fn(int type);
#else /* !HAVE_RECORDING */
#define AFMT_ENTRY(label, root_fname, enc_root_fname, func, ext_list) \
    { label, root_fname, func, ext_list }
#endif /* HAVE_RECORDING */

/** Database of audio formats **/
/* record describing the audio format */
struct mp3entry;
struct afmt_entry
{
    const char *label;      /* format label */
    const char *codec_root_fn; /* root codec filename (sans _enc and .codec) */
    bool (*parse_func)(int fd, struct mp3entry *id3); /* return true on success */
    const char *ext_list;    /* NULL terminated extension
                               list for type with the first as
                               the default for recording */
};

/* database of labels and codecs. add formats per above enum */
extern const struct afmt_entry audio_formats[AFMT_NUM_CODECS];

#if MEMORYSIZE > 8
#define ID3V2_BUF_SIZE 1800
#define ID3V2_MAX_ITEM_SIZE 500
#elif MEMORYSIZE > 2
#define ID3V2_BUF_SIZE 900
#define ID3V2_MAX_ITEM_SIZE 240
#else
#define ID3V2_BUF_SIZE 300
#define ID3V2_MAX_ITEM_SIZE 90
#endif

enum {
    ID3_VER_1_0 = 1,
    ID3_VER_1_1,
    ID3_VER_2_2,
    ID3_VER_2_3,
    ID3_VER_2_4
};

#ifdef HAVE_ALBUMART

#define AA_FLAGS_SHIFT 4
#define AA_CLEAR_FLAGS_MASK ~(-1UL << AA_FLAGS_SHIFT)

enum mp3_aa_type {
    AA_TYPE_UNKNOWN,
    AA_TYPE_BMP,
    AA_TYPE_PNG,
    AA_TYPE_JPG,

    AA_FLAG_ID3_UNSYNC = 1 << (AA_FLAGS_SHIFT + 0),
    AA_FLAG_VORBIS_BASE64 = 1 << (AA_FLAGS_SHIFT + 1),
};

struct mp3_albumart {
    enum mp3_aa_type type;
    int size;
    off_t pos;
};
#endif

enum character_encoding {
    CHAR_ENC_ISO_8859_1 = 1,
    CHAR_ENC_UTF_8,
    CHAR_ENC_UTF_16_LE,
    CHAR_ENC_UTF_16_BE,
};

/* cache embedded cuesheet details */
struct embedded_cuesheet {
    int size;
    off_t pos;
    enum character_encoding encoding;
};

#ifdef HAVE_METADATA_EXTRAS
/* Where a track's embedded lyrics are (ID3 USLT, MP4 (c)lyr). Only the
 * location is kept: the text is read on demand with metadata_read_lyrics()
 * (lyrics.h) into a caller-supplied buffer. size == 0: no lyrics. */
struct embedded_lyrics {
    uint32_t pos;           /* file offset of the frame body / text */
    uint32_t size : 24;     /* bytes at pos, see enum lyrics_format */
    uint32_t format : 8;    /* enum lyrics_format (lyrics.h) */
};
#endif

struct mp3entry {
    char path[MAX_PATH];
    char* title;
    char* artist;
    char* album;
    char* genre_string;
    char* disc_string;
    char* track_string;
    char* year_string;
    char* composer;
    char* comment;
    char* albumartist;
    char* grouping;
    int discnum;
    int tracknum;
    int layer;
    int year;
    unsigned char id3version;
    unsigned int codectype;
    unsigned int bitrate;
    unsigned long frequency;
    /* ProkBox #268/#277: the source's bits a sample (FLAC, WAV, AIFF,
       WavPack, ALAC; 0 unknown); playback plays sources above 16 bits
       at 24, and the Now Playing info page shows it */
    unsigned char bits_per_sample;
    unsigned long id3v2len;
    unsigned long id3v1len;
    unsigned long first_frame_offset; /* Byte offset to first real MP3 frame.
                                         Used for skipping leading garbage to
                                         avoid gaps between tracks. */
    unsigned long filesize; /* without headers; in bytes */
    unsigned long length;   /* song length in ms */
    unsigned long elapsed;  /* ms played */

    int lead_trim;          /* Number of samples to skip at the beginning */
    int tail_trim;          /* Number of samples to remove from the end */

    /* Added for Vorbis, used by mp4 parser as well. */
    uint64_t samples;  /* number of samples in track */

    /* MP3 stream specific info */
    unsigned long frame_count; /* number of frames in the file (if VBR) */

    /* Used for A52/AC3 */
    unsigned long bytesperframe; /* number of bytes per frame (if CBR) */

    /* Xing VBR fields */
    bool vbr;
    bool has_toc;           /* True if there is a VBR header in the file */
    unsigned char toc[100]; /* table of contents */

    /* Added for AAC HE SBR */
    bool needs_upsampling_correction; /* flag used by aac codec */

    /* these following two fields are used for local buffering */
    char id3v2buf[ID3V2_BUF_SIZE];
    char id3v1buf[4][92];

    /* resume related */
    unsigned long offset;  /* bytes played */
    int index;             /* playlist index */
    bool skip_resume_adjustments;

#ifdef HAVE_TAGCACHE
    unsigned char autoresumable; /* caches result of autoresumable() */

    /* runtime database fields */
    long tagcache_idx;     /* 0=invalid, otherwise idx+1 */
#ifdef HAVE_IPOD_UI
    /* ProkBox: the library snapshot tagcache_idx was found in (opaque,
     * 0 = none); a statistic for another snapshot binds by path instead */
    int32_t tagcache_bind;
#endif
    int rating;
    int score;
    long playcount;
    long lastplayed;
    long playtime;
#endif

    /* replaygain support */
    long track_level;   /* holds the level in dB * (1<<FP_BITS) */
    long album_level;
    long track_gain;    /* s19.12 signed fixed point. 0 for no gain. */
    long album_gain;
    long track_peak;    /* s19.12 signed fixed point. 0 for no peak. */
    long album_peak;

#ifdef HAVE_ALBUMART
    bool has_embedded_albumart;
    struct mp3_albumart albumart;
#endif

    /* Cuesheet support */
    bool has_embedded_cuesheet;
    struct embedded_cuesheet embedded_cuesheet;
    struct cuesheet *cuesheet;

    /* Musicbrainz Track ID */
    char* mb_track_id;

    /* For ASF files with MP3 audio stream */
    bool is_asf_stream;

    /* Audiobook chapter support (see chapters.h). The parser only sets
     * is_audiobook and chapter_count; the chapter table is read on demand
     * with metadata_read_chapters(). 'audiobook' is owned by playback (like
     * 'cuesheet') and points at its copy of the current track's chapters. */
    bool is_audiobook;
    int chapter_count;
    struct audiobook_chapters *audiobook;

    /* ProkBox #167: several artists, album artists or composers (repeated
     * Vorbis/APE fields, an ID3v2.4 NUL-separated list) are joined with
     * ", " for display; these hold the byte length of the first (primary)
     * value, 0 = a single value. The library indexes the primary only
     * (metadata_keep_primary()). */
    uint16_t artist_len1;
    uint16_t albumartist_len1;
    uint16_t composer_len1;

#if defined(HAVE_IPOD_UI) || defined(HAVE_BCMFW_VIDEO)
    /* Classification must work even when the Videos UI/player is omitted:
     * a real video track never belongs to the Music library. Chapter-image
     * sample tracks (jpeg/png) are excluded by the MP4 parser. */
    bool     is_video;
#endif
#ifdef HAVE_BCMFW_VIDEO
    /* iPod UI Videos (docs/phase14a-brief.md 3.2, 4.1): filled by the MP4
     * parser at scan time (mp4.c); classified by apps/ipodui/vclass_core.c.
     * A video is never an audiobook: the parser clears is_audiobook and
     * lead_trim for it but keeps chapter_count (playback loads chapters
     * on it). tv_show points into id3v2buf like the other strings and is
     * relocated by adjust_mp3entry(). */
    bool     video_avc;     /* the video is avc1/avc3: the player plays it
                               (is_video alone: any moving picture) */
    bool     is_podcast;    /* 'pcst' = 1 (iTunes files; ffmpeg can't write it) */
    uint8_t  stik;          /* iTunes media kind, 0 = none */
    uint8_t  tv_season;     /* 'tvsn', 0 = none */
    uint16_t tv_episode;    /* 'tves', 0 = none */
    char    *tv_show;       /* 'tvsh' (id3v2buf), NULL = none */
#endif

#ifdef HAVE_METADATA_EXTRAS
    struct embedded_lyrics lyrics;
#endif

#ifdef HAVE_IPOD_UI
    /* ProkBox 0.9.0 (#235): the sort values ("Sort Artist", "Sort Album",
     * "Sort Album Artist": ID3 TSOP/TSOA/TSO2, MP4 soar/soal/soaa, Vorbis
     * and APE ARTISTSORT/ALBUMSORT/ALBUMARTISTSORT, ASF WM/...SortOrder),
     * in id3v2buf like the display strings and relocated by
     * adjust_mp3entry(); NULL = none. The library sorts by them and shows
     * the display strings. Only the first of several values is kept.
     * Sort Title and Sort Composer are not read (owner, #235 Q: not
     * stored). */
    char *sortartist;
    char *sortalbum;
    char *sortalbumartist;
    /* ProkBox 0.9.0 (#286): why this file can't play, from its own
     * headers at index time (enum unplayable_reason; 0 = it plays). Set
     * by the format's parser; get_metadata() clears the entry first, so a
     * parser that knows nothing leaves NONE. The LAST member on purpose:
     * every other field keeps its offset (codecs and plugins reach the
     * entry through a pointer; nothing outside this tree sizes it). */
    uint8_t unplayable_reason;
#endif
};

#ifdef HAVE_IPOD_UI
/* ProkBox 0.9.0 (#286): mp3entry.unplayable_reason. Append-only: the
 * values are stored in the database (apps/tagcache.h,
 * TAGCACHE_UI_UNPLAYABLE_*: four bits, so at most 15 reasons) and never
 * renumbered; a new value is added before UNPLAYABLE_COUNT. A file of a
 * format we play but whose particular stream we refuse at decode time
 * only (a rate too high for real time) is not on this list: the reason
 * must come from headers read at index time. 32-bit FLAC is not on it
 * either: 0.9.0 plays it (#318). */
enum unplayable_reason {
    UNPLAYABLE_NONE = 0,        /* plays */
    UNPLAYABLE_DRM,             /* encrypted store purchase (.m4p: drms/p608) */
    UNPLAYABLE_PROTECTED,       /* Audible's .aa / .aax / .aaxc: never decrypted */
    UNPLAYABLE_CODEC,           /* a container we read, a stream we can't
                                   decode (an audio codec, or for a video a
                                   profile, level or size the player refuses) */
    UNPLAYABLE_COUNT
};
#define METADATA_SET_UNPLAYABLE(id3, why) \
    ((id3)->unplayable_reason = (uint8_t)(why))
#define METADATA_UNPLAYABLE(id3) ((id3)->unplayable_reason)
#else
#define METADATA_SET_UNPLAYABLE(id3, why) ((void)(id3), (void)(why))
#define METADATA_UNPLAYABLE(id3) ((void)(id3), 0)
#endif

unsigned int probe_file_format(const char *filename); /* returns audio_fmt */
bool get_metadata(struct mp3entry* id3, int fd, const char* trackname);
bool get_metadata_ex(struct mp3entry* id3, int fd, const char* trackname, int flags);
bool get_metadata_afmt(struct mp3entry* id3, int fd, const char* trackname, int audio_fmt, int flags);
void adjust_mp3entry(struct mp3entry *entry, void *dest, const void *orig);
void copy_mp3entry(struct mp3entry *dest, const struct mp3entry *orig);
void wipe_mp3entry(struct mp3entry *id3);
/* ProkBox #167: the byte length of the primary (first) value of 's', a
 * string a joined multi-value tag may have produced with length 'len1'
 * (its *_len1 field); strlen(s) for a single value, 0 for NULL. */
size_t metadata_primary_len(const char *s, unsigned len1);
/* ProkBox #167: cut artist, album artist and composer back to their
 * primary value, in place (for an indexer's own copy: the library keys
 * its Artists and Composers on the primary). */
void metadata_keep_primary(struct mp3entry *id3);
#ifdef HAVE_IPOD_UI
/* Set by the app (NULL: none): asked for the names of a file without a
 * title. Writes 'what' of 'path' to buf (UTF-8, cut to size); false: not
 * known. */
enum { METADATA_LOOKUP_TITLE, METADATA_LOOKUP_ARTIST, METADATA_LOOKUP_ALBUM,
       METADATA_LOOKUP_ALBUMARTIST };
extern bool (*metadata_lookup)(const char *path, int what, char *buf,
                               size_t size);
#endif

void fill_metadata_from_path(struct mp3entry *id3, const char *trackname);
int get_audio_base_codec_type(int type);
const char * get_codec_string(int type);
bool rbcodec_format_is_atomic(int afmt);
bool format_buffers_with_offset(int afmt);

#endif
