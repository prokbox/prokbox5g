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
#include "config.h"
#include "system.h"
#include "file.h"
#include "rbpaths.h"
#include "usb.h"
#include "usb_ident.h"
#include "ipodui/usbident.h"
#include "ipodui/uilog.h"

/* the storage driver reads it while the disk is the computer's */
static uint8_t blob[USB_IDENT_MAX];
static bool ready;

void ui_usbident_load(void)
{
    int fd = open(UI_USBIDENT_FILE, O_RDONLY), n;

    if (ready || fd < 0) {
        if (fd >= 0)
            close(fd);
        return;
    }
    n = lseek(fd, 0, SEEK_END) <= USB_IDENT_MAX &&
        lseek(fd, 0, SEEK_SET) == 0 ? read(fd, blob, USB_IDENT_MAX) : -1;
    close(fd);
    ready = usb_ident_valid(blob, n);
    ui_log("usb", "ident n=%d ok=%d", n, ready);
    if (!ready)
        return;
#ifndef SIMULATOR
    usb_storage_set_ident(blob, n);
    usb_core_set_plain_serial(true);
#endif
    usb_ask_enable(true);
}
