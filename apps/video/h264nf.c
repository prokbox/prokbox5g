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

/* The H.264 loop filter off, by the slice header (see h264nf.h). */

#include <string.h>
#include "h264nf.h"

/* bits of a NAL unit's payload, its emulation prevention bytes skipped */
struct bits
{
    const uint8_t *p;
    uint32_t n, at;             /* bytes; the byte being read */
    uint32_t zeros;             /* zero bytes in a row before it */
    int left;                   /* bits left in it */
    bool bad;
};

static void next_byte(struct bits *b)
{
    b->zeros = b->p[b->at] ? 0 : b->zeros + 1;
    b->at++;
    if (b->zeros >= 2 && b->at < b->n && b->p[b->at] == 3)
    {
        b->at++;
        b->zeros = 0;
    }
    b->left = 8;
}

static uint32_t bit(struct bits *b)
{
    if (!b->left)
        next_byte(b);
    if (b->at >= b->n)
    {
        b->bad = true;
        b->left = 1;
        return 1;               /* ends every ue() */
    }
    return b->p[b->at] >> --b->left & 1;
}

static uint32_t u(struct bits *b, uint32_t n)
{
    uint32_t v = 0;

    while (n--)
        v = v << 1 | bit(b);
    return v;
}

static uint32_t ue(struct bits *b)
{
    uint32_t z = 0;

    while (!bit(b))
        if (++z > 31)
        {
            b->bad = true;
            return 0;
        }
    return ((uint32_t)1 << z) - 1 + u(b, z);
}

static void start(struct bits *b, const uint8_t *nal, uint32_t n)
{
    memset(b, 0, sizeof(*b));
    b->p = nal;
    b->n = n;
    b->at = 1;                  /* past the header byte */
    b->left = 8;
}

static bool sps(struct h264nf *h, const uint8_t *nal, uint32_t n)
{
    struct bits b;
    uint32_t v;

    start(&b, nal, n);
    v = u(&b, 8);
    if (v != 66 && v != 77 && v != 88)
        return false;           /* High and up carry more fields here */
    u(&b, 16);
    ue(&b);
    v = ue(&b) + 4;
    if (v > 16)
        return false;
    h->frame_num_bits = v;
    v = ue(&b);
    if (v > 2)
        return false;
    h->poc_type = v;
    if (v == 0)
    {
        v = ue(&b) + 4;
        if (v > 16)
            return false;
        h->poc_lsb_bits = v;
    }
    else if (v == 1)
    {
        h->poc_delta_zero = bit(&b);
        ue(&b);
        ue(&b);
        v = ue(&b);
        if (v > 255)
            return false;
        while (v-- && !b.bad)
            ue(&b);
    }
    ue(&b);                     /* reference frames */
    bit(&b);
    ue(&b);                     /* width, height */
    ue(&b);
    return bit(&b) && !b.bad;   /* frame_mbs_only_flag */
}

static bool pps(struct h264nf *h, const uint8_t *nal, uint32_t n)
{
    struct bits b;

    start(&b, nal, n);
    ue(&b);
    ue(&b);
    if (bit(&b))                /* CABAC */
        return false;
    h->pic_order_present = bit(&b);
    if (ue(&b))                 /* slice groups */
        return false;
    ue(&b);
    ue(&b);
    if (u(&b, 3))               /* weighted prediction */
        return false;
    ue(&b);                     /* se(v) reads as many bits */
    ue(&b);
    ue(&b);
    if (!bit(&b))               /* deblocking_filter_control_present */
        return false;
    bit(&b);
    h->redundant = bit(&b);
    return !b.bad;
}

bool h264nf_params(struct h264nf *h, const uint8_t *p, uint32_t n)
{
    uint32_t i = 0, ns = 0, np = 0;

    memset(h, 0, sizeof(*h));
    while (i + 3 < n)
    {
        uint32_t e;

        if (p[i] || p[i + 1] || p[i + 2] != 1)
        {
            i++;
            continue;
        }
        i += 3;
        for (e = i; e < n && !(e + 2 < n && !p[e] && !p[e + 1] &&
                               p[e + 2] <= 1); e++)
            ;
        if ((p[i] & 31) == 7 && !ns++)
            h->sps = sps(h, p + i, e - i);
        else if ((p[i] & 31) == 8 && !np++)
            h->pps = pps(h, p + i, e - i);
        i = e;
    }
    if (ns != 1 || np != 1)
        h->sps = h->pps = false;
    return h->sps && h->pps;
}

/* Up to the bits of disable_deblocking_filter_idc; false: leave it */
static bool to_filter(const struct h264nf *h, struct bits *b, uint8_t head)
{
    bool idr = (head & 31) == 5;
    uint32_t type, k = 0, v;

    ue(b);                      /* first macroblock */
    type = ue(b) % 5;
    if (type != 0 && type != 2)
        return false;           /* P and I */
    ue(b);
    u(b, h->frame_num_bits);
    if (idr)
        ue(b);
    if (h->poc_type == 0)
    {
        u(b, h->poc_lsb_bits);
        if (h->pic_order_present)
            ue(b);
    }
    else if (h->poc_type == 1 && !h->poc_delta_zero)
    {
        ue(b);
        if (h->pic_order_present)
            ue(b);
    }
    if (h->redundant)
        ue(b);
    if (type == 0)
    {
        if (bit(b))
            ue(b);              /* active references */
        if (bit(b))             /* the list's order */
            while ((v = ue(b)) != 3)
            {
                if (v > 2 || ++k > 32 || b->bad)
                    return false;
                ue(b);
            }
    }
    if (head >> 5 & 3)
    {
        if (idr)
            u(b, 2);
        else if (bit(b))
            for (k = 0; (v = ue(b)) != 0; k++)
            {
                if (v > 6 || k > 32 || b->bad)
                    return false;
                if (v != 5)
                    ue(b);
                if (v == 3)
                    ue(b);
            }
    }
    ue(b);                      /* the quantiser */
    return !b->bad;
}

/* zeros before p[i], at most 2 */
static uint32_t zeros_before(const uint8_t *p, uint32_t i)
{
    return i && !p[i - 1] ? i > 1 && !p[i - 2] ? 2 : 1 : 0;
}

bool h264nf_slice(const struct h264nf *h, uint8_t *nal, uint32_t n)
{
    static const uint8_t off[3] = { 0, 1, 0 };
    uint32_t at[3], k, i, first, last;
    uint8_t mask[3], was[3];
    struct bits b;

    if (!h->sps || !h->pps || n < 2 ||
        ((nal[0] & 31) != 1 && (nal[0] & 31) != 5))
        return false;
    if (n > H264NF_HEAD)
        n = H264NF_HEAD;
    start(&b, nal, n);
    if (!to_filter(h, &b, nal[0]))
        return false;
    for (k = 0; k < 3; k++)
    {
        if (!bit(&b) || b.bad)
            return false;       /* off already, or its offsets not 0 */
        at[k] = b.at;
        mask[k] = 1 << b.left;
    }
    first = at[0];
    last = at[2];
    if (last + 3 > n)
        return false;           /* what follows isn't in sight */
    for (k = 0; k < 3; k++)
        was[k] = nal[at[k]];
    for (k = 0; k < 3; k++)
        if (!off[k])
            nal[at[k]] &= ~mask[k];
    /* a byte that is new must not end or begin 00 00 0x: a start code, or
       an emulation prevention byte the reader would take or miss */
    for (i = first; i <= last + 2; i++)
        if (nal[i] <= 3 && zeros_before(nal, i) == 2)
        {
            for (k = 3; k--; )
                nal[at[k]] = was[k];
            return false;
        }
    return true;
}
