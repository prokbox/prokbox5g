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

/* The H.264 loop filter off, for pictures the chip can't decode in time.

   The filter is about 40 % of a film picture's decode (docs/research/
   bcm2722/decoder.md), and above 320 wide it works in SDRAM. A slice
   header says whether it runs: disable_deblocking_filter_idc 0 and two
   zero offsets are the bits 1 1 1, idc 1 (which has no offsets) is 0 1 0,
   as long. So the host turns it off by changing those bits in a packet's
   first bytes, with nothing moved and no other image on the chip. The
   pictures differ a little from the file's (the filter is in the
   prediction loop), until the next key.

   Pure: no Rockbox headers (tests/video/test_h264nf.c). */
#ifndef H264NF_H
#define H264NF_H

#include <stdbool.h>
#include <stdint.h>

#define H264NF_HEAD     48      /* bytes of a NAL unit always enough */

struct h264nf
{
    bool sps, pps;              /* seen, and of a kind we know */
    uint8_t frame_num_bits, poc_type, poc_lsb_bits;
    bool poc_delta_zero, pic_order_present, redundant;
};

/* The stream's parameter sets, Annex B; true if its slices can be
   changed (one SPS and one PPS, CAVLC, progressive 4:2:0) */
bool h264nf_params(struct h264nf *h, const uint8_t *p, uint32_t n);

/* A NAL unit's first n bytes (its header byte first), whatever its type:
   true if it was a slice with the filter on and it is off now. Never
   makes or breaks a start code or an emulation prevention byte: then, and
   for anything unusual, the slice stays as it was. */
bool h264nf_slice(const struct h264nf *h, uint8_t *nal, uint32_t n);

#endif /* H264NF_H */
