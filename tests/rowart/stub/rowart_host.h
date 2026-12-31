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

#ifndef ROWART_HOST_H
#define ROWART_HOST_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef uint16_t fb_data;
struct bitmap { int width, height; };
struct artcache_dim { int w, h; };
enum { ARTCACHE_THUMB };
enum artcache_result { ARTCACHE_OK, ARTCACHE_NOART, ARTCACHE_PENDING, ARTCACHE_ERR };
extern const struct artcache_dim artcache_sizes[];
struct ui_theme { int art_box, list_bg, sel_fg; };
extern struct ui_theme *ui_theme;
struct ui_gloss { unsigned top, bot; int hi_top, hi_mid, split, flags; };
#define LCD_RGBPACK(r, g, b) ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
#define ALIGN_UP(n, a) (((n) + (a) - 1) / (a) * (a))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define STRIDE_MAIN(a, b) (a)
#define logf(...) ((void)0)
#define PT_VAR(x) unsigned long x = 0
#define PT_LAP(x) ((void)(x))
#define PT_TRACE(...) ((void)0)
#define ui_gloss_color(g, y, h) ((g)->top)
#define ui_paint_blend(a, b, c) (b)
#define ui_paint_selection_row(y, h) 0
#define lcd_set_foreground(c) ((void)(c))
#define lcd_fillrect(a, b, c, d) ((void)0)
#define lcd_drawpixel(a, b) ((void)0)
#define ui_anim_idle() ((void)0)
#define core_pin(h) ((void)0)
#define core_unpin(h) ((void)0)
int core_alloc(size_t n); void *core_get_data(int h); size_t core_allocatable(void);
long tagcache_ui_disk_entries(void); int artcache_commit_seq(void);
int artcache_state(uint64_t k); int artcache_get(uint64_t k, int s, struct bitmap *bm, void *buf, size_t n);
void lcd_bitmap_part(const fb_data *src, int a, int b, int st, int x, int y, int w, int h);
#include "ipodui/rowart.h"
#endif
