/* The unit's own INQUIRY answers (firmware/export/usb_ident.h): a file
 * is taken whole or not at all, and a lookup never leaves it.
 *
 *   cc -I. tests/usb/ident_test.c -o ident_test && ./ident_test [FILE]
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */
#include <stdio.h>
#include <stdlib.h>
#include "firmware/export/usb_ident.h"

static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s (line %d)\n", m, __LINE__); } } while (0)

static uint8_t b[USB_IDENT_MAX + 64];
static int len;

static void rec(int kind, int page, const void *d, int n)
{
    b[len] = kind; b[len + 1] = page; b[len + 2] = n; b[len + 3] = n >> 8;
    memcpy(b + len + 4, d, n);
    len += 4 + n;
}

static void make(void)
{
    uint8_t std[56] = { 0 }, l[8] = { 0, 0, 0, 4, 0x00, 0x80, 0xc0, 0xc2 };
    uint8_t s[35] = { 0, 0x80, 0, 32 }, c0[5] = { 0, 0xc0, 0, 1, 0xc2 };
    uint8_t c2[252] = { 0, 0xc2, 0, 248 };

    memcpy(b, "PBID\1\0\0\0", 8);
    len = 8;
    rec(0, 0, std, sizeof std);
    rec(1, 0x00, l, sizeof l);
    rec(1, 0x80, s, sizeof s);
    rec(1, 0xc0, c0, sizeof c0);
    rec(1, 0xc2, c2, sizeof c2);
    b[len] = 0xff; b[len + 1] = b[len + 2] = b[len + 3] = 0;
    len += 4;
}

/* an exact copy, so that a read past the end is the sanitizer's */
static bool ask(int n)
{
    uint8_t *c = malloc(n ? n : 1);
    unsigned m = 0, i;
    bool ok;

    memcpy(c, b, n);
    ok = usb_ident_valid(c, n);
    for (i = 0; ok && i < 256; i++) {
        const uint8_t *p = usb_ident_find(c, n, USB_IDENT_VPD, i, &m);
        if (p && (p < c || p + m > c + n || m >= USB_IDENT_REPLY))
            fails++;
    }
    free(c);
    return ok;
}

int main(int argc, char **argv)
{
    unsigned n = 0;
    int i, j;

    make();
    CHECK(ask(len), "a good file");
    CHECK(usb_ident_find(b, len, USB_IDENT_STD, 0, &n) == b + 12 && n == 56,
          "the plain reply");
    CHECK(usb_ident_find(b, len, USB_IDENT_VPD, 0xc2, &n) && n == 252,
          "a page");
    CHECK(!usb_ident_find(b, len, USB_IDENT_VPD, 0x83, &n), "no such page");
    for (i = 0; i < len; i++)
        CHECK(!ask(i), "cut short");
    make(); b[4] = 2;
    CHECK(!ask(len), "another version");
    make(); b[len - 4] = 7;
    CHECK(!ask(len), "no end");
    make(); b[8 + 60 + 12 + 39 + 8] = 0x83; /* page 0xc0 names a missing one */
    CHECK(!ask(len), "a page missing");
    srand(1);
    for (i = 0; i < 200000; i++) {
        make();
        for (j = 0; j < 1 + i % 4; j++)
            b[rand() % len] = rand();
        ask(len);
    }
    {
        uint16_t s[17];
        CHECK(usb_ident_string((const uint8_t *)"Maker   ", 8, s) &&
              s[0] == (3 << 8 | 12) && s[1] == 'M' && s[5] == 'r', "a name");
        CHECK(usb_ident_string((const uint8_t *)"Sixteen letters.", 16, s) &&
              s[0] == (3 << 8 | 34) && s[16] == '.', "a full name");
        CHECK(!usb_ident_string((const uint8_t *)"        ", 8, s), "blank");
        CHECK(!usb_ident_string((const uint8_t *)"Ma\0er   ", 8, s), "not text");
    }
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        len = f ? (int)fread(b, 1, sizeof b, f) : 0;
        CHECK(ask(len), "the file given");
    }
    printf("ident_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
