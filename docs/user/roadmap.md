---
title: "What's coming"
description: "What we are working on for ProkBox5g, release by release, and what has changed."
roadmap_version: "0.9.0"
page_class: "roadmap"
---

This page lists what we plan for each coming release of ProkBox5g, and where each item stands. It is a plan, not a promise: items can move, and we say so here when they do. Finished work leaves this page when its release comes out, and appears in the [changelog](../changelog/).

## Release plan

| Release | What it brings | Where it stands | Items under way |
|---|---|---|---|
| [0.9.2](#release-092) | Sleep and battery life, the full Album Flow, sharper album art, crossfade, and the first kit for making your own games, with a Sudoku game. | _Under way_ | 7 of 22 |
| [0.9.3](#release-093) | Video: more formats, a better video player, and fixes. | _Under way_ | 5 of 22 |
| [0.9.4](#release-094) | Your library and USB, and the second game kit, with a short role-playing game. | _Under way_ | 1 of 28 |
| [0.9.5](#release-095) | Docks, cars and connections: the radio remote accessory, car stereos and TV out. | _Under way_ | 1 of 12 |
| [0.9.6](#release-096) | Extras, games and more ways to shape your sound, and the third game kit, with an arcade racing game. | _Under way_ | 1 of 9 |
| [0.9.7](#release-097) | Polish: a careful clean-up of the whole player, making everything as lean and refined as we can, with no new features. | _Planned_ | - |
| [0.9.8](#release-098) | Interoperability Mode, and the last test version before 1.0. | _Planned_ | 0 of 2 |
| [1.0](#release-10) | Independence: our own start-up software, Disk Mode, recovery and an installer, so you can fully replace the original software. | _Planned_ | 0 of 3 |
| [Later](#later) | Ideas for later, in no fixed order. | _Under way_ | 1 of 8 |

**Where it stands** says *Planned* until work on any of the release's items has started, *Under way* after that, and *Done* when every item is finished. **Items under way** counts the items that are in design, in development, in testing or done.

Each item has a status: **Considering** (an idea we are looking at, not designed yet), **Planned** (agreed, not started), **In design** (working out how it should look and behave), **In development** (being built), **In testing** (built, being checked), **Done** (finished, arrives with that release), **Postponed** and **Cancelled** (each with a short reason).

> [!NOTE] Words on this page
>
> - **Second processor core**: the player has two processor cores. Giving the music to the second one keeps the menus smooth on the first.
> - **Video chip**: a separate chip in the player that is good at drawing and handling pictures. Using it takes work off the main processor.
> - **Start-up software**: the small program that starts the player before anything else runs (often called a bootloader).
> - **Disk Mode**: a mode in which the player shows up on your computer as a drive, even when its main software cannot start.
> - **Sample rate**: how many times a second the sound is measured, such as 44.1 kHz or 96 kHz.
> - **Bit depth**: how finely each of those measurements is stored, such as 16-bit or 24-bit.

## Release 0.9.2

Sleep and battery life, the full Album Flow, sharper album art, crossfade, and the first kit for making your own games, with a Sudoku game.

> [!NOTE]
> Version 0.9.1 was a developer-only build and was never published, so everything planned for it now comes in 0.9.2. 0.9.2 comes out once low-power sleep has been proven on real players.

- _Done:_ Album Flow: flip through your albums by their cover art, from the first row of the Music menu. [](#item-album-flow)
- _Done:_ The video chip does the work of preparing album art, instead of the main processor, so songs start quickly even while art is being built. [](#item-video-chip-prepares-album-art)
- _Done:_ The Now Playing row on the main menu shows sharp album art more often, instead of a blurry small copy. [](#item-sharper-art-on-the-main-menu)
- _In testing:_ A small E badge marks explicit songs and albums. [](#item-badge-for-explicit-songs)
- _In testing:_ Holding the play button puts the player to sleep at every backlight setting. [](#item-hold-play-to-sleep-at-every-setting)
- _In development:_ Sleep and instant wake, like the original software, so the player rarely needs a full start-up. [](#item-sleep-and-instant-wake)
- _In design:_ The player raises and lowers its speed and power to match what you are doing, to save battery. [](#item-speed-and-power-matched-to-what-you-do)
- _Planned:_ In the visualiser, the volume bar slides up and looks like the one in the video player. [](#item-visualiser-volume-bar-like-video-s)
- _Planned:_ Damaged cover images no longer show as garbled pictures. [](#item-no-garbled-damaged-covers)
- _Planned:_ When the player does a full start-up, the start screen shows a progress bar. [](#item-progress-bar-at-full-start-up)
- _Planned:_ The player can switch itself off when idle, even while plugged into a weak USB power source such as a car charger. [](#item-switch-off-when-idle-on-weak-usb-power)
- _Planned:_ The first kit for making your own small games and apps, with a guide. It comes with an original Sudoku game built with the kit. [](#item-first-game-kit-with-sudoku)
- _Planned:_ Crossfade Songs: an optional setting that blends the end of one song into the start of the next. Albums played in order stay gapless. [](#item-crossfade-between-songs)
- _Planned:_ No click when you pause or resume a song. [](#item-no-click-on-pause-and-resume)
- _Planned:_ Long song details in FLAC and Ogg files, such as a long list of artists, are kept in full instead of being cut short. [](#item-long-song-details-kept-in-full)
- _Planned:_ Starting a song from an album or a playlist plays it in order, even if shuffle was on. You can turn shuffle back on at any time. [](#item-albums-and-playlists-play-in-order)
- _Planned:_ Keep holding Play after the player goes to sleep to switch it fully off, or use a new Turn Off row in Settings. [](#item-turn-the-player-fully-off)
- _Planned:_ Unplugging your headphones reliably pauses the music. [](#item-unplugging-headphones-pauses-the-music)
- _Planned:_ In Album Flow, pressing the centre button turns a cover over to show the album's songs. [](#item-album-flow-turn-a-cover-to-its-songs)
- _Planned:_ Low-power sleep: a sleeping player uses far less battery, and still wakes instantly. [](#item-low-power-sleep)
- _Planned:_ Album Flow moves like the original: covers glide, slow down and settle with the same feel. [](#item-album-flow-moves-like-the-original)
- _Considering:_ We are looking at showing covers saved as progressive JPEGs, which show no art today. [](#item-progressive-jpeg-covers)

## Release 0.9.3

Video: more formats, a better video player, and fixes.

- _In testing:_ Subtitles for widescreen videos, from the video file or a .srt file beside it. Turn them on in Videos › Settings. [](#item-subtitles-for-widescreen-videos)
- _In testing:_ While you watch a widescreen video, a black bar with the title, time and battery slides down from the top along with the progress bar. [](#item-title-and-battery-bar-over-widescreen-video)
- _In testing:_ A simple, documented way to give your videos posters, by placing picture files beside them. [](#item-video-posters-from-picture-files)
- _In testing:_ No white flash when you wake the screen while a video is paused: the screen stays dark until the picture is ready. [](#item-no-white-flash-waking-a-paused-video)
- _In development:_ MPEG-4 videos (up to 320 × 240) play, as well as H.264. These are the two video formats the original player supported. [](#item-mpeg-4-video-up-to-320-240)
- _Planned:_ We are working on better Opus support: loudness tags for volume levelling, and Opus files that end in .ogg. We are also checking that gapless endings are clean. [](#item-better-opus-support)
- _Planned:_ AVI video files play, when the video inside is a kind the player can decode. [](#item-avi-video-files)
- _Planned:_ MKV and WebM video files play, once the player can decode the kinds of video they usually hold. [](#item-mkv-and-webm-video-files)
- _Planned:_ A clearer message when a video is too large to play: it says what is wrong and how to convert it. [](#item-clearer-message-for-too-large-videos)
- _Planned:_ Some videos no longer start with glitches and a pause of a few seconds. [](#item-clean-video-starts-no-glitches)
- _Planned:_ The volume and progress bars respond straight away while a video plays. [](#item-quick-volume-and-progress-bars-in-video)
- _Planned:_ Photos: browse your pictures by album, view them full screen, and play slideshows with music. Copy photos over by drag-and-drop, with no app. [](#item-photos)
- _Planned:_ Scrolling speeds up the longer you turn the wheel, and more so in long lists. [](#item-faster-scrolling-in-long-lists)
- _Planned:_ High-efficiency AAC files play with their full, bright treble instead of a duller sound. [](#item-full-quality-he-aac)
- _Planned:_ Night Mode: a warm evening tint over the whole screen, on a schedule or by a switch. [](#item-night-mode)
- _Planned:_ The video converter can add a small travel copy inside a large video file, so the player plays that copy while the full-quality original stays in the same file. [](#item-travel-copies-inside-large-videos)
- _Planned:_ Videos in AVI and MKV files play too. [](#item-videos-in-avi-and-mkv-files-play-too)
- _Planned:_ Very long playlists, with more than 2,000 songs, play in full. [](#item-very-long-playlists)
- _Considering:_ We are looking at playing MPEG-4 videos larger than 320 × 240. [](#item-mpeg-4-video-larger-than-320-240)
- _Considering:_ We are looking at playing MPEG-1 and MPEG-2 videos (.mpg files). [](#item-mpeg-1-and-mpeg-2-video)
- _Considering:_ We are looking at H.265 (HEVC) video, as an experiment. It ships only if it works well, and is marked experimental if it does. [](#item-h-265-video-as-an-experiment)
- _Considering:_ We are looking at letting the sound chip mute itself during silent stretches, to cut faint hiss in quiet passages and while paused. [](#item-quieter-silence)

## Release 0.9.4

Your library and USB, and the second game kit, with a short role-playing game.

- _In design:_ We are working on making library updates quick after you add a few songs, even for a big library. [](#item-quick-library-updates-after-small-changes)
- _Planned:_ The player shows up on a Mac by itself when you plug it in, with no extra software. [](#item-shows-up-on-a-mac-without-extra-software)
- _Planned:_ Podcast episodes are ordered by their release date, even when you copied them all at once. [](#item-podcasts-ordered-by-release-date)
- _Planned:_ A genre's list of artists opens faster. [](#item-faster-genre-artist-lists)
- _Planned:_ On the first library build, hold the centre button for 5 seconds to skip waiting and use the menus while it finishes. [](#item-use-the-menus-during-the-first-library-build)
- _Planned:_ An optional tool for your computer that builds the library before the player's first start, for very large collections. [](#item-library-builder-for-your-computer)
- _Planned:_ We are working on keeping play counts, resume points and tags when you move or rename files. [](#item-keep-play-counts-when-files-move)
- _Planned:_ We are checking whether songs waiting in your computer's Bin or Trash still show in the library. If they do, we will fix it. [](#item-songs-in-the-bin-or-trash)
- _Planned:_ The second game kit, for bigger games. It comes with an original short role-playing game built with the kit. [](#item-second-game-kit-with-a-role-playing-game)
- _Planned:_ Long files such as DJ mixes and podcasts show their sections: the current section is named on Now Playing, and next and previous move between sections. [](#item-sections-in-dj-mixes-and-podcasts)
- _Planned:_ Spoken menus: the player can read out menu items and song, artist and album names. [](#item-spoken-menus)
- _Planned:_ Adding a few songs to a large library updates it faster. [](#item-faster-library-updates)
- _Planned:_ Removing many songs at once updates the library faster. [](#item-faster-removal-of-many-songs)
- _Planned:_ Songs copied by the old sync software show their details sooner, read from its own library. [](#item-faster-details-for-synced-songs)
- _Planned:_ Songs you play can be logged on the player for Last.fm, ready to send when you connect it to your computer. [](#item-last-fm-play-logging)
- _Planned:_ Your computer's music app recognises the player when you plug it in. [](#item-recognised-by-your-computer)
- _Planned:_ Play counts and On-The-Go playlists made on the player go back to your computer's music library at the next sync. [](#item-play-counts-and-playlists-sync-back)
- _Planned:_ Smart playlists that fill themselves in: Favourites, Top Rated, Top 25 Most Played and Recently Added. [](#item-smart-playlists)
- _Planned:_ Jumping to a point in a long audiobook or mix responds sooner. [](#item-quicker-jumps-in-long-files)
- _Planned:_ If one damaged file stops a library update, the player skips that file next time, finishes starting, and tells you which file it was. [](#item-damaged-files-skipped-in-library-updates)
- _Planned:_ Each playlist shows a collage of four album covers. Opening it shows the number of songs and the total playing time. [](#item-cover-collages-for-playlists)
- _Planned:_ From Now Playing, you can open the playing album in Album Flow, and go back to the song with Menu. [](#item-open-the-playing-album-in-album-flow)
- _Planned:_ Delete a podcast episode on the player, and choose how episodes are sorted. [](#item-delete-and-sort-podcast-episodes)
- _Planned:_ If the player ever stops responding, a plain screen tells you how to restart it. [](#item-restart-help-if-the-player-freezes)
- _Planned:_ Album art stored as PNG pictures inside your music files shows, as JPEG art does. [](#item-png-album-art)
- _Planned:_ About shows your player's serial number and model. [](#item-serial-number-and-model-in-about)
- _Considering:_ We are looking at automatic Top 25 Most Played and Recently Played playlists. [](#item-top-25-and-recently-played-playlists)
- _Considering:_ We are looking at showing lyrics from a .lrc file next to a song, as plain text on Now Playing. [](#item-lyrics-from-lrc-files)

## Release 0.9.5

Docks, cars and connections: the radio remote accessory, car stereos and TV out.

- _In development:_ We are working on dock support that behaves like the original player's, with a fixed line-out level and no volume swings through a dock. [](#item-docks-that-behave-like-the-original-s)
- _Planned:_ We are working on making car stereos that play music from a USB drive work with the player too. [](#item-car-stereos-that-read-usb-drives)
- _Planned:_ We are working on digital audio over USB: first to a computer, later to cars and docks that accept it. [](#item-digital-audio-over-usb)
- _Planned:_ We are checking that a simple USB-C headphone adapter works on modded players whose USB-C port carries audio. Adapters with their own sound chip won't work. [](#item-usb-c-headphone-adapters)
- _Planned:_ While connected to a computer, the screen stays lit. On a charger alone, the player can still sleep. [](#item-screen-stays-lit-while-connected)
- _Planned:_ The player is recognised by more modern car stereos over USB. [](#item-works-with-more-car-stereos)
- _Planned:_ The music pauses when the player leaves a dock, a car cable or another output, and carries on when it comes back. [](#item-pause-when-an-output-goes-away)
- _Planned:_ Digital sound out to dock accessories that support it, over USB. [](#item-digital-sound-to-dock-accessories)
- _Planned:_ Car stereos and other accessories that control the player through the dock connector work with it. [](#item-car-stereos-and-dock-accessories)
- _Planned:_ The radio remote accessory works: listen to FM radio, with station names. [](#item-the-radio-remote-accessory)
- _Considering:_ We are looking at letting newer car stereos, which no longer accept older players, play music from your player. [](#item-newer-car-stereos)
- _Considering:_ Watch your videos on a TV, through the dock or an AV cable. [](#item-tv-out)

## Release 0.9.6

Extras, games and more ways to shape your sound, and the third game kit, with an arcade racing game.

- _In development:_ Extras: clocks, alarms, sleep timer, stopwatch, screen lock, notes, contacts, calendars and games. [](#item-extras-clocks-alarms-notes-and-more)
- _Planned:_ For game makers: building blocks and tools for drawing with the video chip, with a guide. [](#item-drawing-tools-for-game-makers)
- _Planned:_ The third game kit, for games that take over the whole player, the way video does. It comes with an original arcade racing game built with the kit. [](#item-third-game-kit-with-a-racing-game)
- _Planned:_ More ways to shape your sound in Settings, such as crossfeed, which makes music on headphones sound less closed-in. [](#item-crossfeed-and-other-sound-options)
- _Planned:_ Equaliser presets for popular headphones, plus a larger set made from openly published headphone measurements. [](#item-equaliser-presets-for-headphones)
- _Planned:_ Sound Check keeps an album's own loudness balance when the album plays in order, and evens out songs when you shuffle. [](#item-sound-check-that-respects-albums)
- _Considering:_ We are looking at automatic mixes, made on the player from your own music by genre and by songs that sound alike. [](#item-automatic-mixes-from-your-music)
- _Considering:_ We are looking at playing DSD files (.dsf and .dff) by converting them to standard audio as they play. [](#item-dsd-files)
- _Considering:_ We are looking at a rhythm game: tap the wheel in time with the music, using step-chart files. [](#item-a-rhythm-game)

## Release 0.9.7

Polish: a careful clean-up of the whole player, making everything as lean and refined as we can, with no new features.

Nothing is listed here yet.

## Release 0.9.8

Interoperability Mode, and the last test version before 1.0.

- _Planned:_ Interoperability Mode: an optional mode that keeps your library in the format the original software uses, so songs and covers you add with ProkBox5g show up there too. It is off by default, warns you before it changes anything, and offers to back up the original library first. [](#item-interoperability-mode)
- _Planned:_ A page showing where ProkBox5g has improved on Rockbox in ways that could be offered back to the Rockbox project. [](#item-improvements-that-could-go-back-to-rockbox)

## Release 1.0

Independence: our own start-up software, Disk Mode, recovery and an installer, so you can fully replace the original software.

- _Planned:_ Our own start-up software, so your player no longer needs the original software at all. It comes only after our own recovery is proven to work. [](#item-our-own-start-up-software)
- _Planned:_ Our own Disk Mode and recovery: hold a button combination as the player starts, or let it start this way after a failed start, and copy working software back from your computer. [](#item-our-own-disk-mode-and-recovery)
- _Planned:_ An installer for Mac, Windows and Linux that installs, updates, removes and recovers ProkBox5g, and backs up your player first. [](#item-an-installer-for-every-computer)

## Later

Ideas for later, in no fixed order.

- _In design:_ In long lists, when you stop the wheel on a letter while scrolling fast, the list glides to the first item for that letter. [](#item-lists-glide-to-the-letter-you-stop-on)
- _Planned:_ Spinning arrows on the screen while your computer copies music to the player. [](#item-spinning-arrows-while-copying-music)
- _Considering:_ We are looking at an optional dark look for the whole player, modelled on the dark screens of the original. [](#item-a-dark-look)
- _Considering:_ We are looking at a companion app, or an add-on for an existing music app, to copy music, podcasts and audiobooks to the player easily. [](#item-a-companion-app)
- _Considering:_ We are looking at making MP3 and AAC playback faster, which would save battery. [](#item-faster-mp3-and-aac-playback)
- _Considering:_ We are looking at languages as separate packs you can add, and more alphabets, such as Greek, Cyrillic and right-to-left scripts. [](#item-language-packs-and-more-alphabets)
- _Considering:_ We are looking at starting the hard drive just before you need it, so browsing waits less on hard-drive players. [](#item-hard-drive-starts-before-you-need-it)
- _Considering:_ We are looking at making a smaller copy of a video the player cannot play, on the player itself, while it charges. [](#item-convert-videos-on-the-player)

## Not planned

These are things we have decided not to build, each with the reason. It is a list of decisions, not a list of gaps: if the reason changes, we will say so here.

- **Skins and themes.** Letting you restyle the player with skins or themes would mean rebuilding that whole system, which is prohibitively difficult when the interface is tuned so closely to the look and behaviour of the original player. [](#notplanned-skins-and-themes)
- **Choosing the output sample rate.** The player always picks the best rate for each file itself, so there is no setting to get wrong. This does not affect the optional high-rate output planned under Audiophile in Settings. [](#notplanned-output-sample-rate)
- **Unlocking copy-protected files.** We will not decrypt copy-protected audiobooks or songs, such as Audible files or protected AAC. They show greyed out in your library, and a guide page (planned) explains your options. [](#notplanned-copy-protected-files)
- **Plugins from other firmware.** Existing plugins will not run here as they are. Games and apps come through our own game kits, which run in a sandbox so a faulty one cannot harm the player. [](#notplanned-plugins-as-they-are)
- **System-level settings menus.** Settings stays a short, curated list in the original style. Options that change how the player works underneath are not shown. [](#notplanned-system-settings-menus)
- **Other iPod models.** ProkBox5g is tuned only for the iPod Video (5th generation and 5.5G). Support for other players would be a separate project, not a setting in this firmware. [](#notplanned-other-ipod-models)
