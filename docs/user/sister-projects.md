---
title: "Sister projects"
description: "Other people's firmware and tools for the same players: what we learnt from them, and where to find them."
---

ProkBox5g is not the only new software for these players. Other people are building their own, and we read their work, learn from it and say so. When a fix or an idea comes from another project, the change that uses it names that project and its author, and the release notes thank them. Several of these projects use some of our work too, with credit, and we are glad they do.

## The project we are built on

- **[Rockbox](https://www.rockbox.org/)** ([source](https://github.com/Rockbox/rockbox)) is the free music player software that ProkBox5g is built on: its codecs, its file handling and two decades of work by many contributors. Fixes that reach Rockbox keep reaching us, credited to their authors.

## Projects we have learnt from

- **[RockWheel](https://github.com/ssarkisy/RockWheel)**, by Sergei Sarkisian, also builds on Rockbox for the iPod Video, with an interface in the style of the original. It is our closest sister project. Fixes and ideas from RockWheel are in ProkBox5g from 0.9.0 on, more are planned, and reading it found bugs we shared. Reading its 2.2 release led to several items on [What's coming](../roadmap/), among them the radio remote accessory and car stereo support; much of that work began with Rockbox, and with David Codesido for car stereos, and is credited to them.
- **[PodBox](https://github.com/anthonyfletcher/podbox)**, by Anthony Fletcher, builds on Rockbox for the iPod Classic and the iPod Video. Many of its fixes went into Rockbox itself, carried over by Ciro Iriarte, and reached us that way: among them fixes for ALAC files, for seeking in long M4A files and for damaged album art.
- **[AstraPod](https://github.com/gfhdhytghd/AstraPod)** studies how the original iPod software behaves. Album Flow's movement in 0.9.2, the way covers glide and settle, follows the timings it reported. We used the figures only; our code is our own.
- **[Linnet](https://github.com/jspann21/linnet)** is its own firmware for several iPod models, with a start-up program and a media manager. It gave us ideas for our developer USB link and for a recovery mode.
- **[iPod emulator](https://github.com/siggifly/ipod-emulator)**, by siggifly, runs the player's software on a computer. We test ProkBox5g on [our own copy of it](https://github.com/prokbox/video5g-emulator) and offer our improvements back.

## Projects we follow

- **[Knurl](https://github.com/akbyrner/knurl-ipod)** is a firmware for the iPod Video written from scratch, with its own start-up program.
- **[RockPod](https://github.com/nuxcodes/rockpod)**, which PodBox started from, builds on Rockbox for these players. A planned item for 0.9.5, digital sound out to dock accessories, comes from its work.
- **[RepriseOS](https://github.com/lgreitis/osos-lab)** is firmware for the iPod Classic. It and the projects around it study how the Classic's last original software behaves, which is the experience ProkBox5g aims for.

If you build something for these players and would like it listed here, write to us at the address at the foot of this page.
