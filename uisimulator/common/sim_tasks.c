/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2009 by Jens Arnold
 * Copyright (C) 2011 by Thomas Martitz
 * Modified for ProkBox5g (2026); see docs/changes-from-rockbox.md.
 *
 * Rockbox simulator specific tasks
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
#include "kernel.h"
#include "screendump.h"
#include "thread.h"
#include "debug.h"
#include "usb.h"
#include "button.h"
#include "mv.h"
#include "ata_idle_notify.h"
#include "storage.h"           /* storage_last_disk_activity() (#230) */
#include "sim_tasks.h"

#ifdef WIN32
#include <windows.h>
#endif

static void sim_thread(void);
static long sim_thread_stack[DEFAULT_STACK_SIZE/sizeof(long)];
            /* stack isn't actually used in the sim */
static const char sim_thread_name[] = "sim";
static struct event_queue sim_queue;

/* possible events for the sim thread */
enum {
    SIM_SCREENDUMP,
    SIM_USB_INSERTED,
    SIM_USB_EXTRACTED,
#ifdef HAVE_HOTSWAP
    SIM_EXT_INSERTED,
    SIM_EXT_EXTRACTED,
#endif
};

#ifdef HAVE_STORAGE_POWEROFF
#include "stor_pwr.h"
#endif

#ifdef HAVE_HOTSWAP
extern void sim_ext_extracted(int drive);
#endif
#ifdef HAVE_IPOD_UI
extern void sim_usb_host_window(bool open);    /* filesystem-sim.c, #118 */
#include "core_alloc.h"
#include "usb_buf_alloc.h"
/* The device's USB storage buffer (usb_storage.c ALLOCATE_BUFFER_SIZE +
 * its CBW + alignment, about 130 KB), taken as the device takes it: by a
 * thread that is not the audio thread, at SET_CONFIGURATION, before the
 * SYS_USB_CONNECTED broadcast; freed at the unplug (its disconnect) */
#define SIM_USB_STORAGE_BUF (2 * 64 * 1024 + 2048 + 512 + 31)
static int sim_usb_buf;
#endif

void sim_thread(void)
{
    struct queue_event ev;
    long last_broadcast_tick = current_tick;
    int num_acks_to_expect = 0;
#ifdef HAVE_IPOD_UI
    long usb_insert_tick = 0;   /* #118: connect -> last ack latency */
#endif

    while (1)
    {
        queue_wait_w_tmo(&sim_queue, &ev, 5*HZ);
        switch(ev.id)
        {
            case SYS_TIMEOUT:
#ifdef HAVE_IPOD_UI
                /* #118: as the device's storage thread (storage.c:
                 * usb_mode), no idle callbacks while the host has the disk */
                if (usb_detect() == USB_INSERTED)
                    break;
#endif
#ifdef HAVE_STORAGE_POWEROFF
                /* #114: as the device's storage tick, the notice comes
                 * before the drive goes idle, while it still has power;
                 * never a power-up of its own */
                if (!storage_powered())
                    break;
#endif
#if defined(SIMULATOR) && defined(HAVE_IPOD_UI)
                /* #230: as the device's storage thread, only when the
                 * drive goes idle after real I/O (storage.c: a driver's
                 * sleep trigger), not every 30 s: the notice's own writes
                 * (the shell's log flush) are not new activity, else the
                 * simulator's idle power-off never comes
                 * (powermgmt.c waits for storage to be quiet) */
                {
                    static long notified_upto = -1;
                    long last = storage_last_disk_activity();

                    if (last == notified_upto)
                        break;
                    if (call_storage_idle_notifys(false))
                        notified_upto = storage_last_disk_activity();
                }
#else
                call_storage_idle_notifys(false);
#endif
                break;

            case SIM_SCREENDUMP:
                screen_dump();
#ifdef HAVE_REMOTE_LCD
                remote_screen_dump();
#endif
                break;
            case SIM_USB_INSERTED:
            /* from firmware/usb.c: */
                /* Tell all threads that they have to back off the storage.
                   We subtract one for our own thread. Expect an ACK for every
                   listener for each broadcast they received. If it has been too
                   long, the user might have entered a screen that didn't ACK
                   when inserting the cable, such as a debugging screen. In that
                   case, reset the count or else USB would be locked out until
                   rebooting because it most likely won't ever come. Simply
                   resetting to the most recent broadcast count is racy. */
                if(TIME_AFTER(current_tick, last_broadcast_tick + HZ*5))
                {
                    num_acks_to_expect = 0;
                    last_broadcast_tick = current_tick;
                }

#ifdef HAVE_STORAGE_POWEROFF
                /* ProkBox #114: the adapter is powered up before anyone
                 * (the host) is told, as the storage thread does */
                sim_stor_usb(true);
#endif
                /* NOTE: Unlike the USB code, we do not subtract one here
                 * because the sim_queue is not registered for broadcasts! */
#ifdef HAVE_IPOD_UI
                usb_insert_tick = current_tick;
                /* the host's SET_CONFIGURATION: usb_storage.c's buffer */
                if (sim_usb_buf <= 0)
                {
                    sim_usb_buf = usb_buf_alloc(SIM_USB_STORAGE_BUF,
                                                &buflib_ops_locked,
                                                "storage");
                    if (sim_usb_buf <= 0)
                    {
                        /* the device's driver then fails its
                         * configuration: no exclusive storage, no
                         * broadcast, the cable only charges */
                        sim_usb_buf = 0;
                        break;
                    }
                }
#endif
                num_acks_to_expect += queue_broadcast(SYS_USB_CONNECTED, 0);
                DEBUGF("USB inserted. Waiting for %d acks...\n",
                       num_acks_to_expect);
                break;
            case SYS_USB_CONNECTED_ACK:
                if(num_acks_to_expect > 0 && --num_acks_to_expect == 0)
                {
                    DEBUGF("All threads have acknowledged the connect.\n");
#ifdef HAVE_IPOD_UI
                    /* the device's usb.c enters slave mode here (only
                     * with the host still there): the host owns the disk
                     * until the unplug */
                    DEBUGF("ipodui: usb ack ms=%ld\n",
                           (current_tick - usb_insert_tick) * 1000 / HZ);
                    if (usb_detect() == USB_INSERTED)
                        sim_usb_host_window(true);
#endif
                }
                else
                {
                    DEBUGF("usb: got ack, %d to go...\n",
                           num_acks_to_expect);
                }
                break;
            case SIM_USB_EXTRACTED:
                /* in usb.c, this is only done for exclusive storage
                 * do it here anyway but don't depend on the acks */
#ifdef HAVE_IPOD_UI
                sim_usb_host_window(false); /* usb.c: slave mode off first */
                if (sim_usb_buf > 0)        /* usb_storage_disconnect() */
                    sim_usb_buf = core_free(sim_usb_buf);
#endif
                queue_broadcast(SYS_USB_DISCONNECTED, 0);
#ifdef HAVE_STORAGE_POWEROFF
                sim_stor_usb(false);
#endif
                break;
#ifdef HAVE_HOTSWAP
            case SIM_EXT_INSERTED:
            case SIM_EXT_EXTRACTED:
                sim_ext_extracted(ev.data);
                queue_broadcast(ev.id == SIM_EXT_INSERTED ?
                                SYS_HOTSWAP_INSERTED : SYS_HOTSWAP_EXTRACTED, 0);
                sleep(HZ/20);
                queue_broadcast(SYS_FS_CHANGED, 0);
                break;
#endif /* HAVE_MULTIDRIVE */
            default:
                DEBUGF("sim_tasks: unhandled event: %ld\n", ev.id);
                break;
        }
    }
}

void sim_tasks_init(void)
{
    queue_init(&sim_queue, false);

    create_thread(sim_thread, sim_thread_stack, sizeof(sim_thread_stack), 0,
                  sim_thread_name IF_PRIO(,PRIORITY_BACKGROUND) IF_COP(,CPU));

    sim_script_init();
}

void sim_trigger_screendump(void)
{
    queue_post(&sim_queue, SIM_SCREENDUMP, 0);
}

#ifdef HAVE_HEADPHONE_DETECTION
static bool is_hp_inserted = true;
bool headphones_inserted(void)
{
    return is_hp_inserted;
}
void sim_trigger_hp(bool inserted)
{
    is_hp_inserted = inserted;
    DEBUGF("Headphone %s.\n", inserted ? "inserted":"removed");
}
#endif

#ifdef HAVE_LINEOUT_DETECTION
static bool is_lo_inserted = false;
bool lineout_inserted(void)
{
    return is_lo_inserted;
}
void sim_trigger_lo(bool inserted)
{
    is_lo_inserted = inserted;
    DEBUGF("Lineout %s.\n", inserted ? "inserted":"removed");
}
#endif

static bool is_usb_inserted;
#ifdef HAVE_USB_IDENT
/* ProkBox: firmware/usb.c's question, on the simulated cable */
static bool ask_on, ask_open;
static long ask_end;

void usb_ask_enable(bool on)
{
    ask_on = on;
}

long usb_ask_left(void)
{
    return !ask_open ? -1 : TIME_BEFORE(current_tick, ask_end) ?
           ask_end - current_tick : 0;
}

void usb_ask_answer(bool sync)
{
    if (!ask_open)
        return;
    ask_open = false;
    DEBUGF("USB asked: sync=%d.\n", sync);
    queue_post(&sim_queue, SIM_USB_INSERTED, 0);
}
#endif

void sim_trigger_usb(bool inserted)
{
    int usbmode = -1;
    if (inserted)
    {
        send_event(SYS_EVENT_USB_INSERTED, &usbmode);
#ifdef HAVE_USB_IDENT
        if (ask_on)
        {
            is_usb_inserted = true;
            ask_open = true;
            ask_end = current_tick + USB_ASK_TICKS;
            button_queue_post(SYS_USB_ASK, 0);
            return;
        }
#endif
        queue_post(&sim_queue, SIM_USB_INSERTED, 0);
    }
    else
    {
#ifdef HAVE_USB_IDENT
        ask_open = false;
#endif
        send_event(SYS_EVENT_USB_EXTRACTED, NULL);
        queue_post(&sim_queue, SIM_USB_EXTRACTED, 0);
        DEBUGF("USB %s.\n", inserted ? "inserted":"removed");
    }
    is_usb_inserted = inserted;

}

int usb_detect(void)
{
    return is_usb_inserted ? USB_INSERTED : USB_EXTRACTED;
}

bool usb_inserted(void)
{
    return is_usb_inserted;
}

#ifdef HAVE_IPOD_UI
/* the sim's "USB" is always a host */
bool usb_storage_host_present(void)
{
    return is_usb_inserted;
}
#endif

void usb_init(void)
{
}

void usb_start_monitoring(void)
{
}

void usb_acknowledge(long id, intptr_t seqnum)
{
    queue_post(&sim_queue, id, seqnum);
}

void usb_wait_for_disconnect(struct event_queue *q)
{
    struct queue_event ev;

    /* Don't return until we get SYS_USB_DISCONNECTED */
    while(1)
    {
        queue_wait(q, &ev);
        if(ev.id == SYS_USB_DISCONNECTED)
            return;
    }
}

static bool is_ext_inserted;

#ifdef HAVE_HOTSWAP
void sim_trigger_external(bool inserted)
{
    is_ext_inserted = inserted;

    int drive = 1; /* Can do others! */
    if (inserted)
        queue_post(&sim_queue, SIM_EXT_INSERTED, drive);
    else
        queue_post(&sim_queue, SIM_EXT_EXTRACTED, drive);

    DEBUGF("Ext %s\n", inserted ? "inserted":"removed");
}
#endif

bool hostfs_present(int drive)
{
    return drive > 0  ? is_ext_inserted : true;
}

bool hostfs_removable(int drive)
{
    return drive > 0;
}

#ifdef HAVE_HOTSWAP
bool volume_removable(int volume)
{
    /* volume == drive for now */
    return hostfs_removable(volume);
}

bool volume_present(int volume)
{
    /* volume == drive for now */
    return hostfs_present(volume);
}
#endif /* HAVE_HOTSWAP */

#ifdef HAVE_MULTIDRIVE
int volume_drive(int volume)
{
    /* volume == drive for now */
    return volume;
}
#endif

int volume_partition(int volume)
{
    (void)volume;
    /* Sims only implement a single parition per drive */
    return 0;
}

#if (CONFIG_STORAGE & STORAGE_MMC)
bool mmc_touched(void)
{
    return hostfs_present(1);
}
#endif

#ifdef CONFIG_STORAGE_MULTI
int hostfs_driver_type(int drive)
{
    /* Hack alert */
#if (CONFIG_STORAGE & STORAGE_ATA)
 #define SIMEXT1_TYPE_NUM   STORAGE_ATA_NUM
#elif (CONFIG_STORAGE & STORAGE_SD)
 #define SIMEXT1_TYPE_NUM   STORAGE_SD_NUM
#elif (CONFIG_STORAGE & STORAGE_MMC)
 #define SIMEXT1_TYPE_NUM   STORAGE_MMC_NUM
#elif (CONFIG_STORAGE & STORAGE_NAND)
 #define SIMEXT1_TYPE_NUM   STORAGE_NAND_NUM
#elif (CONFIG_STORAGE & STORAGE_RAMDISK)
 #define SIMEXT1_TYPE_NUM   STORAGE_RAMDISK_NUM
#elif (CONFIG_STORAGE & STORAGE_USB)
 #define SIMEXT1_TYPE_NUM   STORAGE_USB_NUM
#else
#error Unknown storage driver
#endif /* CONFIG_STORAGE */

    return drive > 0 ? SIMEXT1_TYPE_NUM : STORAGE_HOSTFS_NUM;
}
#endif /* CONFIG_STORAGE_MULTI */
