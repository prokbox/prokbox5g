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
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "artshrink.h"

/* 4x4 ordered dither, 0..15 (artblur.c's) */
static const uint8_t bayer[16] = {
     0,  8,  2, 10,
    12,  4, 14,  6,
     3, 11,  1,  9,
    15,  7, 13,  5,
};

/* A channel's sum to 'max' levels: v = sum * 1 / area is already in the
 * source's levels (31 or 63), so only the part below one level is
 * dithered. A flat source keeps its value exactly. */
static inline unsigned level(uint32_t sum, uint32_t area, unsigned d)
{
    return (sum + (area * (2 * d + 1)) / 32) / area;
}

bool artshrink(uint16_t *dst, int cx, int cy, int cw, int ch, int dw, int dh,
               const uint16_t *src, int sw, int sh, void (*pause)(void))
{
    const uint32_t area = (uint32_t)sw * sh;
    int x, y;

    if (dw <= 0 || dh <= 0 || dw > sw || dh > sh || sw > ARTSHRINK_MAX
        || sh > ARTSHRINK_MAX || cx < 0 || cy < 0 || cx + cw > dw
        || cy + ch > dh)
        return false;
    for (y = cy; y < cy + ch; y++)
    {
        /* in units of 1/dh source row: this row is [y0, y1) */
        const int y0 = y * sh, y1 = y0 + sh;

        for (x = cx; x < cx + cw; x++)
        {
            const int x0 = x * sw, x1 = x0 + sw;
            const unsigned d = bayer[(y & 3) * 4 + (x & 3)];
            uint32_t r = 0, g = 0, b = 0;
            int i, j;

            for (j = y0 / dh; j * dh < y1; j++)
            {
                const uint16_t *p = src + (size_t)j * sw + x0 / dw;
                const int top = j * dh, bot = top + dh;
                const uint32_t wy = (bot < y1 ? bot : y1)
                                    - (top > y0 ? top : y0);
                uint32_t rr = 0, gg = 0, bb = 0;

                for (i = x0 / dw; i * dw < x1; i++, p++)
                {
                    const int l = i * dw, e = l + dw;
                    const uint32_t wx = (e < x1 ? e : x1)
                                        - (l > x0 ? l : x0);

                    rr += wx * (*p >> 11);
                    gg += wx * ((*p >> 5) & 0x3f);
                    bb += wx * (*p & 0x1f);
                }
                r += wy * rr;
                g += wy * gg;
                b += wy * bb;
            }
            *dst++ = level(r, area, d) << 11 | level(g, area, d) << 5
                     | level(b, area, d);
        }
        if (pause)
            pause();
    }
    return true;
}
