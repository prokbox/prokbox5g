---
title: "USB and syncing"
weight: 50
description: "Drag music on and off over USB, eject safely and let the library update."
---

You don't need a sync program. The player shows up on your computer as an ordinary drive, and you move files by dragging them.

## Put music on the player

1. Connect the player to your computer.
2. The player shows a **Connected** screen with the words "Eject it from your computer before you unplug it." Your computer shows a new drive.
3. Open the drive and drag in your music, audiobooks and converted videos. Folders are fine; you don't need a special layout.
4. **Eject** the drive from your computer (right-click it, or use the eject button).
5. Unplug the cable.

![USB connected](../images/usb-and-syncing-usb-connected.png)
<!-- screenshot: scripts/docs_shots.sh; generator in tests/ui/docs/images.tsv -->

While files are being copied, the symbol on the screen turns into two spinning arrows. When it settles, the copy is finished.

## Copy music back off, or share it

It works the same way in reverse. Connect the player, open the drive, and drag the files to your computer. There is no hidden or protected copy to worry about.

## The library updates itself

After you unplug, the player notices the new files and updates its lists. A small "Updating Library..." row shows while it works. You can keep using the player, and playback is not interrupted. The first update after a big copy takes longest.

New cover pictures appear a little after the songs do.

## Let the computer sync the player

This is optional, and tried so far on one 5.5G with macOS only. The player can answer the computer as it did under its original software, so that the Finder syncs songs, playlists, covers and star ratings to it. For that it needs its own description, which you read from it once:

1. Start the player in its original Disk Mode and connect it to a Mac.
2. In a copy of the source code, run these. The first one builds the reader, which only reads:

   ```sh
   cc tools/usbident/ipod_id.c -o ipod_id -framework IOKit -framework CoreFoundation
   mkdir ident && ./ipod_id ident
   python3 tools/usbident/pack.py ident usbident.dat
   ```

3. Copy `usbident.dat` into the `.rockbox` folder on the player and restart it.

From then on the player asks **Connect As** when a computer is connected: **Sync with Computer** or **Disk**. Turn the wheel and press the centre button; after 10 seconds it chooses Sync. Until then it only charges. Without the file nothing changes: the player is a drive, as above.

- The file holds your player's serial numbers. Keep it to yourself, and use it only on the player it came from.
- If the computer offers to **restore** or **update** the player, refuse: a restore erases it.
- A sync manages the `iPod_Control` folder. Keep the music you copy yourself outside it.

## Good habits

- Always eject before unplugging. Pulling the cable early can leave a file half-copied.
- If you are listening to music while you plug in, that is fine; the player takes care of it.
- The player charges over USB while connected.
- A video you paused keeps its place through a USB connection.

If a song doesn't show up, see [Troubleshooting](troubleshooting.md).
