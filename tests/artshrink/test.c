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
 * iPod UI shell: the blurred-cover fill behind a fitted thumbnail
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
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "artshrink.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static double chan(uint16_t p, int c)
{
    return c == 0 ? p >> 11 : c == 1 ? (p >> 5) & 0x3f : p & 0x1f;
}

/* the exact area average of result pixel (x, y) */
static double want(const uint16_t *s, int sw, int sh, int dw, int dh, int x,
                   int y, int c)
{
    double x0 = (double)x * sw / dw, x1 = (double)(x + 1) * sw / dw;
    double y0 = (double)y * sh / dh, y1 = (double)(y + 1) * sh / dh, t = 0;
    int i, j;

    for (j = (int)y0; j < sh && j < y1; j++)
        for (i = (int)x0; i < sw && i < x1; i++)
            t += (fmin(i + 1, x1) - fmax(i, x0))
                 * (fmin(j + 1, y1) - fmax(j, y0)) * chan(s[j * sw + i], c);
    return t / ((x1 - x0) * (y1 - y0));
}

static int pauses;
static void pause_cb(void) { pauses++; }

static void one(int sw, int sh, int dw, int dh, int cx, int cy, int cw, int ch)
{
    uint16_t *s = malloc(sw * sh * 2), *d = malloc(cw * ch * 2);
    double worst = 0, mean = 0;
    int i, c, x, y;

    for (i = 0; i < sw * sh; i++)
        s[i] = rand();
    pauses = 0;
    CHECK(artshrink(d, cx, cy, cw, ch, dw, dh, s, sw, sh, pause_cb));
    CHECK(pauses == ch);
    for (y = 0; y < ch; y++)
        for (x = 0; x < cw; x++)
            for (c = 0; c < 3; c++)
            {
                double e = chan(d[y * cw + x], c)
                           - want(s, sw, sh, dw, dh, x + cx, y + cy, c);

                worst = fmax(worst, fabs(e));
                mean += e;
            }
    mean /= cw * ch * 3;
    CHECK(worst < 1.0);             /* dithered: never a level off */
    if (ch >= 16)                   /* whole dither cells */
        CHECK(fabs(mean) < 0.05);   /* ... and neither lighter nor darker */
    for (i = 0; i < 65536; i += 257)
    {
        for (x = 0; x < sw * sh; x++)
            s[x] = i;
        artshrink(d, cx, cy, cw, ch, dw, dh, s, sw, sh, NULL);
        for (x = 0; x < cw * ch && d[x] == i; x++)
            ;
        if (x < cw * ch)
            break;
    }
    CHECK(i >= 65536);              /* flat colours exact */
    free(s);
    free(d);
}

int main(void)
{
    uint16_t a[4] = { 0 }, b[4] = { 7, 7, 7, 7 };

    srand(1);
    one(142, 142, 55, 55, 0, 0, 55, 55);    /* a square cover */
    one(142, 140, 56, 55, 0, 0, 55, 55);    /* nearly: cropped */
    one(142, 80, 55, 31, 0, 0, 55, 31);     /* a video's still */
    one(95, 142, 37, 55, 0, 0, 37, 55);     /* a poster */
    one(142, 142, 57, 57, 1, 1, 55, 55);
    one(110, 110, 55, 55, 0, 0, 55, 55);    /* whole pixels */
    one(55, 55, 55, 55, 0, 0, 55, 55);      /* one to one */
    one(142, 1, 55, 1, 0, 0, 55, 1);
    CHECK(!artshrink(b, 0, 0, 2, 2, 2, 2, a, 1, 1, NULL));  /* never up */
    CHECK(!artshrink(b, 1, 0, 2, 1, 2, 2, a, 2, 2, NULL));  /* off it */
    CHECK(!artshrink(b, 0, 0, 1, 1, 1, 1, a, 4096, 1, NULL));
    CHECK(b[0] == 7 && b[3] == 7);
    printf("artshrink: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
