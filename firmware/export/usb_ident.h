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
 * Copyright (C) 2026 the ProkBox5g contributors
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
#ifndef USB_IDENT_H
#define USB_IDENT_H

/* What this very unit answers to SCSI INQUIRY under its original firmware,
 * so that a computer's sync software knows it. The answers are the unit's
 * own, read from it by its owner (tools/usbident) into a file on its disk;
 * none are in the source. Used only for a session in which the user chose
 * to sync (ui_usb_choose()); without the file nothing changes.
 *
 * The file: "PBID", version 1, three zero bytes, then records of
 * { kind, page, length (LE16), data }. Kind 0 is the plain INQUIRY reply,
 * kind 1 the vital product data page 'page', kind 0xff the end. Pure
 * (tests/usb/ident_test.c). */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define USB_IDENT_MAX   12288   /* the file's size, at most */
#define USB_IDENT_REPLY 256     /* one answer: an INQUIRY asks for 255 */

enum { USB_IDENT_STD = 0, USB_IDENT_VPD = 1, USB_IDENT_END = 0xff };

/* the record { kind, page }: its data and length, or NULL */
static inline const uint8_t *usb_ident_find(const uint8_t *b, int len,
                                            unsigned kind, unsigned page,
                                            unsigned *n)
{
    int at = 8;

    while (at + 4 <= len && b[at] != USB_IDENT_END) {
        unsigned sz = b[at + 2] | b[at + 3] << 8;
        if (at + 4 + (int)sz > len)
            return NULL;
        if (b[at] == kind && (kind == USB_IDENT_STD || b[at + 1] == page)) {
            *n = sz;
            return b + at + 4;
        }
        at += 4 + sz;
    }
    return NULL;
}

/* whole, every answer of a legal size, the plain reply and the description
 * there: page 0xc0 lists its pages, and each must be present (page 0 may
 * name more than the unit has) */
static inline bool usb_ident_valid(const uint8_t *b, int len)
{
    static const uint8_t head[8] = { 'P', 'B', 'I', 'D', 1, 0, 0, 0 };
    const uint8_t *p;
    unsigned n, m, i;
    int at = 8;

    if (len < 12 || len > USB_IDENT_MAX || memcmp(b, head, 8))
        return false;
    while (b[at] != USB_IDENT_END) {
        n = b[at + 2] | b[at + 3] << 8;
        if (b[at] > USB_IDENT_VPD || n < 4 || n >= USB_IDENT_REPLY ||
            at + 4 + (int)n + 4 > len)
            return false;
        /* a page says which one it is, and at least its length (the 5.5G
         * sends its serial number's page one byte short) */
        if (b[at] == USB_IDENT_VPD &&
            (b[at + 5] != b[at + 1] || b[at + 7] + 4u < n))
            return false;
        at += 4 + n;
    }
    p = usb_ident_find(b, len, USB_IDENT_STD, 0, &n);
    if (!p || n < 36)
        return false;
    p = usb_ident_find(b, len, USB_IDENT_VPD, 0xc0, &n);
    if (!p)
        return false;
    for (i = 4; i < n; i++)
        if (!usb_ident_find(b, len, USB_IDENT_VPD, p[i], &m))
            return false;
    return true;
}

/* a name of the plain reply, padded with spaces, as a USB string
 * descriptor: its length and type in the first unit, then the characters.
 * 'out' has room for 'len' + 1. False: no name, or not plain text */
static inline bool usb_ident_string(const uint8_t *name, int len,
                                    uint16_t *out)
{
    int i;

    while (len > 0 && name[len - 1] == ' ')
        len--;
    for (i = 0; i < len; i++) {
        if (name[i] < 0x20 || name[i] > 0x7e)
            return false;
        out[1 + i] = name[i];
    }
    out[0] = 3 << 8 | (2 + 2 * len);    /* USB_DT_STRING */
    return len > 0;
}

/* usb_storage.c: 'blob' (valid, kept by the caller) or NULL; then whether
 * this session answers with it */
void usb_storage_set_ident(const uint8_t *blob, int len);
void usb_storage_use_ident(bool on);
/* usb_core.c: the serial number string is the unit's 16 digits alone, as
 * under its original firmware, from the next connection on */
void usb_core_set_plain_serial(bool on);
/* usb_core.c: the maker's and the product's name as in this plain INQUIRY
 * reply; NULL: our own. macOS lists a player for syncing by these too */
void usb_core_set_names(const uint8_t *std);

#endif /* USB_IDENT_H */
