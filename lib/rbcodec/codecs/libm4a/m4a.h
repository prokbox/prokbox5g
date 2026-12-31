/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2005 Dave Chapman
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

#ifndef _M4A_H
#define _M4A_H

#include <codecs.h>
#include <inttypes.h>

/* AAC codecdata appears to always be less than 8 bytes - see
   AudioSpecificConfig2 in libfaad/mp4.c

   ALAC codecdata appears to always be 44 bytes (see alac_set_info in
   libalac/alac.c) but my test file contains 56 bytes.

   So we go safe and round up to 64 bytes - if we find more than this,
   we give an error (even though we could possibly continue), so we
   can increase this buffer.
*/

#define MAX_CODECDATA_SIZE  64

typedef struct {
  struct codec_api* ci;
  int eof;
} stream_t;

typedef uint32_t fourcc_t;

typedef struct
{
    uint32_t first_chunk;
    uint32_t num_samples;
} sample_to_chunk_t;

typedef struct
{
    uint32_t sample_count;
    uint32_t sample_duration;
} time_to_sample_t;

typedef struct
{
    uint32_t sample;
    uint32_t offset;
} sample_offset_t;

/* The chunk table of a long video, whose audio lies in very many small
 * chunks between the pictures: lookup_table[] (8 bytes a chunk) doesn't fit
 * the codec's memory then, and a thinned one plays the pictures' bytes as
 * sound. Each chunk is (offset - the last chunk's) << 2 | samples (1-3), 7
 * bits a byte, the lowest first, the last one with bit 7 set. The few chunks
 * with other counts (0 there) are in big_chunks[]. A mark every
 * M4A_MARK_CHUNKS makes a seek short. */
#define M4A_MARK_CHUNKS 256
#define M4A_BIG_CHUNKS  64

typedef struct
{
    uint32_t pos;               /* the chunk's entry in packed[] */
    uint32_t count;             /* its samples */
} big_chunk_t;

typedef struct
{
    uint32_t sample;            /* the chunk's first */
    uint32_t offset;            /* its place in the file */
    uint32_t pos;               /* in packed[]: the next chunk's entry */
    uint32_t count;             /* samples in this chunk */
} chunk_mark_t;

typedef struct
{
    uint16_t num_channels;
    uint16_t sound_sample_size;
    uint32_t sound_sample_rate;
    fourcc_t format;
    void *buf;

    int32_t sample_to_chunk_offset;
    uint32_t num_sample_to_chunks;

    sample_offset_t *lookup_table;
    uint32_t num_lookup_table;

    uint8_t *packed;            /* instead of lookup_table, or NULL */
    uint32_t packed_len;
    big_chunk_t *big_chunks;    /* by pos */
    uint32_t num_big_chunks;
    chunk_mark_t *marks;
    uint32_t num_marks;
    chunk_mark_t chunk;         /* m4a_check_sample_offset()'s place */

    time_to_sample_t *time_to_sample;
    uint32_t num_time_to_samples;
    uint32_t time_to_sample_offset;

    uint32_t *sample_byte_sizes;
    uint32_t num_sample_byte_sizes;
    int32_t sample_byte_sizes_offset;

    uint32_t codecdata_len;
    uint8_t codecdata[MAX_CODECDATA_SIZE];

    int mdat_offset;
    uint32_t mdat_len;
#if 0
    void *mdat;
#endif
} demux_res_t;

int qtmovie_read(stream_t *stream, demux_res_t *demux_res);

#ifndef MAKEFOURCC
#define MAKEFOURCC(ch0, ch1, ch2, ch3) ( \
    ( (int32_t)(char)(ch0) << 24 ) | \
    ( (int32_t)(char)(ch1) << 16 ) | \
    ( (int32_t)(char)(ch2) << 8 ) | \
    ( (int32_t)(char)(ch3) ) )
#endif

#ifndef SLPITFOURCC
/* splits it into ch0, ch1, ch2, ch3 - use for printf's */
#define SPLITFOURCC(code) \
    (char)((int32_t)code >> 24), \
    (char)((int32_t)code >> 16), \
    (char)((int32_t)code >> 8), \
    (char)code
#endif

void stream_read(stream_t *stream, size_t len, void *buf);

int32_t stream_tell(stream_t *stream);
int32_t stream_read_int32(stream_t *stream);
uint32_t stream_read_uint32(stream_t *stream);

uint16_t stream_read_uint16(stream_t *stream);

uint8_t stream_read_uint8(stream_t *stream);

void stream_skip(stream_t *stream, size_t skip);
void stream_seek(stream_t *stream, size_t offset);

int stream_eof(stream_t *stream);

void stream_create(stream_t *stream,struct codec_api* ci);
unsigned int get_sample_offset(demux_res_t *demux_res, uint32_t sample);
unsigned int m4a_seek (demux_res_t* demux_res, stream_t* stream,
    uint64_t sound_sample_loc, uint64_t* sound_samples_done,
    uint32_t* current_sample, uint32_t* lookup_table_idx);
unsigned int m4a_seek_raw (demux_res_t* demux_res, stream_t* stream,
    uint32_t file_loc, uint64_t* sound_samples_done, uint32_t* current_sample, uint32_t* lookup_table_idx);
bool m4a_next_chunk(const demux_res_t *demux_res, chunk_mark_t *c);
int m4a_check_sample_offset(demux_res_t *demux_res, uint32_t frame, uint32_t *start);

#endif /* STREAM_H */
