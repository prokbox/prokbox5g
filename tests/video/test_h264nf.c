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

/* Host test of apps/video/h264nf.c with the chip's own decoder (bcmfw/
   h264): every slice of an Annex B file has its loop filter turned off,
   and the pictures go out as I420 for run.sh to compare with FFmpeg's
   decode without the filter (-skip_loop_filter all).

     test_h264nf FILE.264 OUT.yuv [plain]   (plain: nothing changed)

   Prints slices, slices changed, pictures, errors and the decode time. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "video/h264nf.h"
#include "../../bcmfw/h264/h264.h"

static void out(FILE *f, const struct h264_picture *p)
{
    int r;

    for (r = 0; r < p->height; r++)
        fwrite(p->y + r * p->stride_y, 1, p->width, f);
    for (r = 0; r < p->height / 2; r++)
        fwrite(p->u + r * p->stride_c, 1, p->width / 2, f);
    for (r = 0; r < p->height / 2; r++)
        fwrite(p->v + r * p->stride_c, 1, p->width / 2, f);
}

/* start code prefixes and 00 00 03 in p, as a hash of their places */
static uint32_t marks(const uint8_t *p, int n)
{
    uint32_t h = 0;
    int i;

    for (i = 0; i + 2 < n; i++)
        if (!p[i] && !p[i + 1] && p[i + 2] <= 3)
            h = h * 31 + (uint32_t)i * 4 + p[i + 2];
    return h;
}

int main(int argc, char **argv)
{
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : NULL;
    FILE *o = argc > 2 ? fopen(argv[2], "wb") : NULL;
    uint32_t slices = 0, changed = 0, pics = 0, errors = 0, broke = 0;
    int plain = argc > 3, len, pos = 0, nal, n, next, r;
    size_t asize = h264_arena_size(40, 30, 4) + 4096;
    struct h264_dec *d = h264_open(malloc(asize), asize);
    double t = 0;
    struct h264nf h;
    uint8_t *b;

    if (!f || !o || !d)
        return 2;
    fseek(f, 0, SEEK_END);
    len = (int)ftell(f);
    rewind(f);
    b = malloc(len + 64);
    memset(b + len, 0, 64);
    if (fread(b, 1, len, f) != (size_t)len)
        return 2;
    memset(&h, 0, sizeof(h));
    {
        /* up to the first slice, as the player has them (avcC) */
        int end = 0, p2 = 0;

        while (h264_annexb_next(b, len, p2, &nal, &n, &next) &&
               (b[nal] & 31) != 5 && (b[nal] & 31) != 1)
        {
            p2 = next;
            end = nal + n;
        }
        if (!h264nf_params(&h, b, end) && !plain)
            printf("parameter sets not taken\n");
    }
    while (h264_annexb_next(b, len, pos, &nal, &n, &next))
    {
        int type = b[nal] & 31;

        pos = next;
        if (type == 1 || type == 5)
        {
            slices++;
            if (!plain)
            {
                uint32_t was = marks(b + nal, n);

                changed += h264nf_slice(&h, b + nal, (uint32_t)n);
                broke += was != marks(b + nal, n);
            }
        }
        do
        {
            clock_t t0 = clock();

            r = h264_decode_nal(d, b + nal, n);
            t += (double)(clock() - t0) / CLOCKS_PER_SEC;
            errors += r < 0;
            if (r > 0)
            {
                pics++;
                out(o, h264_frame(d));
            }
        } while (r == H264_FRAME_AGAIN);
    }
    if (h264_flush(d) == H264_FRAME)
    {
        pics++;
        out(o, h264_frame(d));
    }
    fclose(o);
    printf("%u slices, %u changed, %u pictures, %u errors, %u broken, "
           "%.2f s\n", slices, changed, pics, errors, broke, t);
    return errors || broke || (!plain && !changed);
}
