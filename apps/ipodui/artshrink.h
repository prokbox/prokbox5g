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
#ifndef _IPODUI_ARTSHRINK_H_
#define _IPODUI_ARTSHRINK_H_

#include <stdbool.h>
#include <stdint.h>

/* The largest side of a source artshrink() takes: its sums stay in 32 bits
 * (255 * ARTSHRINK_MAX^2 + rounding). */
#define ARTSHRINK_MAX   2048

/* src (sw x sh, RGB565, rows contiguous) shrunk to dw x dh by area
 * averaging: every source pixel weighs what it covers, so nothing aliases.
 * Only the window cw x ch at (cx, cy) of the result is written, to dst,
 * rows contiguous; dithered at the whole result's columns and rows.
 * dw <= sw and dh <= sh (false otherwise, nothing written). Integer maths.
 * dst and src must not overlap. 'pause' (may be NULL) runs between rows. */
bool artshrink(uint16_t *dst, int cx, int cy, int cw, int ch, int dw, int dh,
               const uint16_t *src, int sw, int sh, void (*pause)(void));

#endif /* _IPODUI_ARTSHRINK_H_ */
