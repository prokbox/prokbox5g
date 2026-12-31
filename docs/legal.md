# Legal and licensing: the compliance record

This file is the single record of what ProkBox5g owes, legally, and how each obligation is met and checked. The release gate (`scripts/validate.sh --release`) runs `scripts/legal_audit.py`. Every public release is checked against this list. It is our own working record, not legal advice.

**Owner decisions, 2026-10-24 (later):**
- **No IP-lawyer consult** (Q18 reversed). This is a small, free, volunteer project without the resources for one. We rely on the measures in this file: no Apple assets or code, no Apple marks in any name, explicit disclaimers everywhere, our own artwork and fonts, and a fast takedown response (§3 L14). The remaining risk is the 7G *look* (trade dress), which wording alone doesn't address; L14 is how we would handle a complaint.
- **The licence stays GPL-2.0-or-later.** We considered GPL-3.0 and kept v2-or-later for three reasons. Our code can still go back into Rockbox (`docs/upstream-backports.md`). About 200 upstream files say only "subject to the GNU GPL, see COPYING" (the v2 text), so a v3-only combined work would rest on a reading of v2 §9 we would rather not depend on. And "or later" already lets anyone take the whole work under v3. Revisiting is one-way: v2+ can become v3 later, but not back.

Owner decisions (2026-10-24):
- ProkBox5g is a community-driven project, not an Apple product, and not endorsed by Apple.
- Apple's marks are named only to identify the hardware.
- We comply with GPL v2 for the Rockbox base.
- We never remove a licence or legal notice.
- Our own code is GPL-2.0-or-later.
- We use no Apple trade dress.
- Code that is never compiled is stripped from the public tree only.
- A notice is shown on first boot after every new build.

## 1. Name

| | |
|---|---|
| Brand | **ProkBox** |
| This build line | **ProkBox5g**: *a device-tuned fork of Rockbox for the iPod Video (5G/5.5G)* |
| On screen | The device title, header and default name stay **ProkBox**. About and the version string show **ProkBox5g &lt;ver&gt;**. |
| Files and places | Public repo `prokbox5g`; assets `ProkBox5g-<ver>.zip`, `ProkBox5g-<ver>-source.tar.gz`, `ProkBox5g-Installer-<ver>-<os>` |
| GitHub organization | **`prokbox`** (owner, 2026-10-26): the single home for every ProkBox project, not just this build line: `prokbox5g` now, builds for other models later (6G/7G), and the hardware references (PP5022, BCM2722, WM8758) as repos of their own. Org-wide files (profile, `SECURITY.md`, `SUPPORT.md`) live in `prokbox/.github` and stay model-neutral; each project repo carries its own issue forms. Org texts say **ProkBox**, project texts say **ProkBox5g** |
| Contact | **prokbox.project@gmail.com** (owner, 2026-10-26): the one public project address for questions, takedown and trademark complaints, and the Reddit/forum account sign-ups. Never the owner's personal address |

The "5g" suffix leaves room for builds for other hardware later. Apple's marks appear only after "for the", to say which hardware the build runs on (nominative use). They never appear in a product, feature, repo, file, asset or release name. So we write "ProkBox5g for the iPod Video", never "ProkBox iPod firmware". Feature names avoid Apple's marks: Cover Flow ships as *Album Flow*. On-screen text never calls the device "iPod": messages are worded so they need no device name (owner, 2026-10-24); the only on-screen Apple marks are in Settings › Legal and the first-boot notice. The *Parachute* game became *Chute*: *Airdrop* was rejected because *AirDrop* is an Apple mark, and *Parachute* was a Nintendo Game & Watch title.

### Internal names (package F, owner 2026-10-24)
The shell's internal names still say "ipod": `HAVE_IPOD_UI`, `--ipodui`, `apps/ipodui/`, `tests/ipodui/`, `ipodui-*.script`, the `ipodui:` feature tag and `LANG_IPODUI_*` in `apps/lang/`, and "iPod UI shell" in comments. That reads as hardware description, like upstream's own `firmware/target/arm/ipod/`. But they are our own names and they will be public, so they move to the brand: **`HAVE_PROKBOX_UI`, `--prokbox-ui`, `apps/prokbox/`, `LANG_PB_*`** (confirmed by the owner, 2026-10-24; brand-level rather than `5G`, so a future build line can reuse the shell). In 2026-10-24 terms that is about 938 tracked files and 7,600 occurrences, with 318 LANG IDs. It runs as one scripted, mechanical commit (`scripts/rename_shell.py`, `git mv` plus a word-boundary rewrite, then the full gate) in the same quiet window as package D, after P12 and P19 merge. Upstream's hardware names (`ipod` targets, `IPOD_VIDEO`, `ipodpatcher`) stay as they are. Names stored on a unit change too: the data folder under the hidden folder, the log file and 16 settings' config names. The owner chose to move them on the **first boot after the renamed build is installed**: rename the folder once, read the old config names once as aliases and save under the new ones, and start the log under its new name. `scripts/rename_shell.py`'s report lists the exact old → new pairs; `scripts/mark_modified.py` is package D's tool. Both have a dry run (the default) and `--apply`.

## 2. Disclaimer texts

These are written in our own words. Use them verbatim, and change them only here.

**Translations** of the on-device texts (`LANG_IPODUI_NOTICE_*`, `LANG_IPODUI_LEGAL_*` in `apps/lang/`) say the same thing as the English here, in each language's usual legal terms, and change only when the English does or a review finds a mistranslation. German (0.9.0 review): "warranty" is "Gewährleistung" in both the notice and Legal (it was "Garantie" in the notice), and the sentences no longer address the reader as "Sie"; the meaning is unchanged.

Every text opens with the same plain statement, **"ProkBox5g is not Apple software."** (owner, 2026-10-24: disavow any suggestion that Apple made, approved or supports it). Nothing comes before it except the name.

**Short** (release notes, site footer, announcements):
> ProkBox5g is not Apple software. It is an independent, community-driven fork of Rockbox, and Apple Inc. has not made, approved, endorsed or supported it in any way. It contains no Apple software. iPod is a trademark of Apple Inc.

**Long** (README, the site's Credits and licences page, the user guide):
> ProkBox5g is not Apple software and not an Apple product. It is free, open-source, community-driven firmware: a fork of Rockbox, tuned for the iPod Video (5th generation and 5.5). Apple Inc. did not make it, has not approved or endorsed it, does not support it, and has no connection with this project. If something goes wrong with ProkBox5g, ask the ProkBox community, not Apple. iPod, iPod classic, iTunes, Click Wheel, Cover Flow and Apple are trademarks of Apple Inc., registered in the U.S. and other countries. We use those names only to say which hardware ProkBox5g runs on. ProkBox5g contains no Apple software, fonts, logos or artwork.

**On device: the first-boot notice** (`LANG_IPODUI_NOTICE_*`; owner, 2026-10-26: the contact address, the way back to Apple's software, a countdown while Select is held off, UK spelling, one screen):
> **This is not Apple software**
> ProkBox5g &lt;ver&gt; is independent firmware, built by the community on Rockbox. Apple Inc. did not make, approve, endorse or support it, and it contains no Apple software.
> For help: prokbox.project@gmail.com, not Apple. Hold Menu at start-up for Apple's software.
> iPod is a trademark of Apple Inc., used here only to name the hardware.
> © the Rockbox and ProkBox contributors. Free software (GNU GPL v2 or later), no warranty.
> Licence and source: github.com/prokbox/prokbox5g
> Press Select to continue. *(for its first 3 s: "Press Select to continue (3)", counting down; `LANG_IPODUI_NOTICE_WAIT`)*

How the notice is shown:
- **When:** on the first boot after each new build is installed, before anything else in the shell. Nothing plays or appears behind it.
- **The heading:** "This is not Apple software" is its own heading line, in the large list face (Bold 15), above everything else. The version string goes in the body, not the heading.
- **Dismissing it:** only Select dismisses it, and Select is ignored for the first 3 seconds, so a habitual click can't skip it unread. The wheel scrolls it if it is longer than the screen; the other buttons do nothing. Select saves the acknowledgement once; nothing is written before then.
- **Reading it again:** the same text is the top of Settings › Legal, so it can be reread at any time.

**On device: Settings › Legal**, which can be read at any time: `LANG_IPODUI_LEGAL_1..4`, `_7` (the Noto Sans CJK credit, 0.9.0), then `_5` and `_6`. It opens with the notice's heading and first paragraph; the independence and trademark paragraphs follow the long text.

### Wording we deliberately avoid
- **"Theme" or "skin":** ProkBox5g is a fork of the whole firmware.
- **"Fair use" or "replication":** a disclaimer shouldn't argue a legal conclusion or describe the work as copying. We say what the names are for: identifying the hardware.
- **"Official", "update", "iPod firmware" as a name,** or anything else that implies Apple made or approved it.
- **Mixing trademark and copyright:** Apple's *names* are trademarks. Apple's *software, art and fonts* are copyrighted works, and we include none of them.

## 3. Obligations

Status values: **met** (in place and checked), **partial**, or **todo**. "Audit n" is item n of `scripts/legal_audit.py`.

| # | Obligation | How we meet it | Check | Status |
|---|---|---|---|---|
| L1 | **GPL v2 §1**: keep the copyright notices, licence references and no-warranty statements intact | Upstream headers are never edited, only added to. `docs/COPYING`, `docs/CREDITS` and `docs/LICENSES` are kept | Audit 1 compares each kept upstream file's header block with the merge-base | todo (audit) |
| L2 | **GPL v2 §2(a)**: modified files carry prominent notices that they were changed, and when | One line inside each edited upstream file's header: `Modified for ProkBox5g (2026–<year>); see docs/changes-from-rockbox.md.` The ledger in `docs/changes-from-rockbox.md` says what changed | Audit 4; `scripts/mark_modified.py` (package D, run after P12/P19 merge) | todo |
| L3 | **GPL v2 §2(b)**: the whole work is licensed under the GPL | Every new file has the ProkBox header (GPL-2.0-or-later, `docs/templates/prokbox-header.txt`) | Audit 3 | met for `apps/ipodui/`; audit pending for the rest |
| L4 | **GPL v2 §2(c)**: an interactive program shows a copyright notice, the no-warranty notice and where to find the licence | The first-boot notice (above) and Settings › Legal (package C: `apps/ipodui/notice.c`, `screens/legal.c`, `LANG_IPODUI_NOTICE_*`) | UI script `tests/ui/ipodui-legal-notice.script` | met (2026-10-26): `LANG_IPODUI_NOTICE_URL` = "github.com/prokbox/prokbox5g"; the notice still fits one screen (sim shot, `ipodui-legal-notice.script`). The release workflow refuses a tag while the placeholder is back |
| L5 | **GPL v2 §3(a)**: binaries come with the complete corresponding source | Every release carries `ProkBox5g-<ver>-source.tar.gz` next to the binaries, built by CI from the same tag. It includes the build scripts, `tools/`, the font sources and converter, the BCM2722 image sources and the installer source | Release-day clean-room rebuild from the tarball matches the published zip | todo (#127) |
| L5a | **Prebuilt ipodpatcher** (#127) | `ProkBox5g-<ver>-ipodpatcher-{macos-universal,linux-x86_64,windows-x86_64.exe}` are built by CI from the tagged tree's unmodified `utils/ipodpatcher` (Dave Chapman and Rockbox contributors; `arc4.c` by PeerSec Networks; all GPL v2 or later, headers kept in the files). Same release, same `SHA256SUMS`, same corresponding source (§3(a)): the source tarball contains `utils/ipodpatcher/` and `utils/libtools.make`. The tool is built without embedded bootloaders, so it carries no third-party firmware. Its own output says "Rockbox" and Dave Chapman's copyright; that is the tool's required notice, not our shell (rule 1 covers the firmware UI). The guide credits it and gives the source location | Release workflow job `ipodpatcher`; guide getting-started | met in the workflow; verify on the first tag |
| L6 | **Rockbox credit** | README, the site, Settings › Legal, the first-boot notice and every announcement. Upstream history is kept in the public repo | Review | partial (README, Legal) |
| L7 | **Third-party licences** (`lib/`, `docs/LICENSES`) | Kept in the tree and the source tarball; the licence texts the binary zip needs are copied into it | Audit 5 | todo (audit) |
| L8 | **Fonts** | The three "ShellSans" text fonts are cut from Source Sans 3 (3.052R) under the SIL OFL 1.1 (`apps/ipodui/fonts/OFL-SHELLSANS.txt`, shipped beside them): every glyph is Source Sans', so no other licence applies to those files, and the name avoids the Reserved Font Name "Source". The quick-scroll letters (`35-ShellSans-Letters`), the search letters and the calendar digits stay TeX Gyre Heros under the GUST Font License (`apps/ipodui/fonts/GUST-FONT-LICENSE.txt`), in files of their own. No DejaVu glyphs ship any more. No Apple fonts, Podium Sans included. From 0.9.0 the ShellCJK companion fonts (kana, kanji, Hangul and level-1 hanzi for names and the Japanese menus) are cut from Noto Sans CJK JP, SC and TC 2.004 under the SIL OFL 1.1 (`apps/ipodui/fonts/README.md`, "ShellCJK"); they are separate font files, and the release zip carries their licence text as `.rockbox/fonts/OFL-NOTO-CJK.txt` (`scripts/release_flags.sh` requires it). Settings › Legal credits exactly what ships: Source Sans 3 under the SIL Open Font License (`LANG_IPODUI_LEGAL_3`), the Heros letters under the GUST licence (`LANG_IPODUI_LEGAL_4`) and Noto Sans CJK under the SIL Open Font License (`LANG_IPODUI_LEGAL_7`) | Audit 5, `apps/ipodui/fonts/MANIFEST` | met |
| L9 | **Trademarks** | §1 naming rules; §2 texts | Audit 6 covers names and LANG strings | partial |
| L10 | **Trade dress**: no Apple logo, icons, fonts, artwork, marketing images or firmware | Our own boot glyph and icons, generated from our own geometry. Screenshots come from our simulator or our own devices, framed so Apple's logo isn't shown. `docs/reference/*/` stays private (gitignored) | Audit 7 (image provenance) and 8 (Apple firmware bytes) | partial (no consult, owner 2026-10-24; L14) |
| L11 | **Non-commercial posture** | Free only. No donation link in v1.0 | Review | met |
| L12 | **Docs and site prose** | CC BY-SA 4.0 (Q19), stated on the site | Review | todo (#129) |
| L14 | **Takedown and complaints** | A published contact address (Q13: `prokbox.project@gmail.com`) on the site and README. A trademark or trade-dress complaint gets an answer within a few days, and we change or remove what it names rather than argue: rename, redraw or withdraw. We record it here | Review | todo (#131) |
| L13 | **Test media** | The *Sintel* clips (CC BY 3.0) are developer-only and absent from release zips | Audit 7 | met |
| L13a | **Owner media and data** | Owner rules, 2026-10-26: no copyrighted content or private data from the owner's iPod in the repo, even privately; art caches and database files only if synthetic; screenshots and goldens use open or synthetic media only. Test names are synthetic (no real artists or titles). `scripts/check_no_owner_media.py` guards commits; `scripts/release_tree.py` drops the owner-derived directories and fails closed on private names | Owner | met |
| L13b | **Public copyright holder** | The exported tree shows "prokopto-dev" as holder; the owner's surname is a fail-closed pattern there (the first name and initial are public on the GitHub profile). The private tree keeps the full attribution | Owner | met |

## 4. The public tree

Code that is never compiled is stripped **from the public tree only** (owner, 2026-10-24). The private development repo keeps the full upstream tree, so upstream merges and the backport list (`docs/upstream-backports.md`) stay easy. `scripts/release_tree.py` builds the public tree:

1. **Collect.** Build every release configuration (firmware, codecs, shipped plugins, bootloader if shipped, BCM images, installer). Collect every file read, using the `-MMD` dependency files and a make trace of the Makefiles and host tools.
2. **Keep.** Always keep every licence and notice file, `docs/`, `scripts/`, `tests/` and the simulator sources, so contributors can build and test.
3. **Scrub.** Apply the release-plan §3.2 scrub list: private hosts, paths and serials.
4. **Publish** as a labelled commit sequence: upstream Rockbox history up to our merge-base, then **"strip: remove code ProkBox5g never compiles"**, then one **"ProkBox5g <ver>"** import commit per release, then normal public development. The strip commit only deletes. Every remaining upstream file keeps its header. `scripts/release_import.py` makes the import commit (one commit, fixed public author, no trailers) and refuses any history that carries private data; it prints the push and tag commands and never pushes.

Stripping never removes a notice the remaining code needs. If a kept file's licence text sits in a file that would otherwise be stripped, that licence file is kept (audit 2 and 5).

### 4.1 The licences audit 3 accepts in files we added (#483)

Audit 3 reads the licence grant in the header of every source file we added, not just whether a header is there. A file with the ProkBox banner must carry the GPL-2.0-or-later grant of `docs/templates/prokbox-header.txt` ("... either version 2 of the License, or (at your option) any later version", or an `SPDX-License-Identifier: GPL-2.0-or-later` line). So must a file without the banner, unless it is listed below. The dual licence is accepted only on the files listed for it, and a third-party licence only on the files listed with it. A banner with no grant, a grant in another wording ("GPL v2 or later"), or any other licence fails. A file joins this table only with the owner's decision or the third-party source that sets its licence, and the reason goes in the row. The audit reads the table between the markers; keep one file glob per backtick pair.

<!-- audit3-licences-begin -->
| Files | Licence | Why |
|---|---|---|
| `apps/ipodui/sdk/sdk.h`, `apps/ipodui/sdk/sdk_abi.h`, `apps/ipodui/sdk/sdk.sym`, `apps/ipodui/sdk/sdk_stubs.S`, `apps/ipodui/modules/module.lds`, `tools/modpak.py`, `tools/sdk/game.mk`, `tools/sdk/template/*`, `tools/sdk/README.md`, `tools/sdk_export.py` | `MIT OR GPL-2.0-or-later` | The game SDK's shipped files (owner, 2026-11-15; §8.1), and its exporter, dual since the same change (commit `afcc2d8bb9`) though §8.1's table does not list it |
| `bcmfw/r3d/*.c`, `bcmfw/r3d/*.h`, `bcmfw/r3d/host/*.c`, `bcmfw/tests/r3d_test.py` | `MIT OR GPL-2.0-or-later` | The r3d renderer (owner, 2026-11-17; the files change header on branch `lic-r3d-mit`, which records the provenance). Allowed, not yet applied on this line |
| `bcmfw/mpeg4/idct.c`, `bcmfw/mpeg4/vlc_data.py`, `bcmfw/mpeg4/vlc_tables.c` | `LGPL-2.1-or-later` | FFmpeg's arithmetic and tables (n7.1), ported with FFmpeg's notice kept (#185) |
<!-- audit3-licences-end -->

The reflective surface (owner, 2026-11-17, #476) joins the dual row when it moves into its own files and they take the dual header.

**LGPL files in a GPL release (owner, 2026-11-19, #509).** The firmware, its zips and the public tree are distributed as a whole under the GNU GPL, version 2 or later (`docs/COPYING`); we ship no separate LGPL text. Section 3 of the LGPL 2.1 lets anyone distribute LGPL-2.1 code under the ordinary GPL instead, and the combined work takes the GPL's terms. That covers our three FFmpeg-derived files above and the LGPL files that came with upstream Rockbox (about 112 under `lib/rbcodec`, which upstream has always shipped with the GPL text alone). Each of those files keeps its own LGPL notice and copyright lines unchanged: we never alter a licence or copyright notice (CLAUDE.md rule 6), so the files still say where they came from, and this paragraph is the record of the terms the release is distributed under.

## 5. Asset provenance

Every image, font or binary blob in the public tree is either:
- **generated** by a script in the tree, which is listed below; or
- **listed** here with its source and licence.

Anything else fails audit 7.

| Path | Origin | Licence |
|---|---|---|
| `apps/ipodui/fonts/*.fnt` | `apps/ipodui/fonts/gen.sh` from TeX Gyre Heros, plus ten glyphs and Cyrillic letters from DejaVu Sans (listed in `apps/ipodui/fonts/README.md`, "Glyph sources") | GUST Font License; Bitstream Vera Fonts licence for the DejaVu glyphs |
| `docs/design/usb/*.png`, `apps/ipodui/usbscreen_data.h` | `art/usb/usbscreen.py` | GPL-2.0-or-later |
| `tests/ui/golden/**` | our simulator renders | GPL-2.0-or-later |
| `bcmfw/video/*.bin` | built from our BCM2722 sources in `bcmfw/` | GPL-2.0-or-later |
| `bcmfw/video/stage6-real.mp4` | *Sintel* trailer excerpt, © Blender Foundation | CC BY 3.0, developer-only |
| `bcmfw/video/stage7-conv.m4v` | *Sintel* trailer excerpt (40 s), © Blender Foundation | CC BY 3.0, developer-only |
| `docs/diagrams/*.png` | rendered from our D2 sources beside them (`*.d2`) | GPL-2.0-or-later |
| `docs/research/bcm2722/*.png` | photos and captures of our own bench sessions (test patterns on our own unit) | GPL-2.0-or-later |
| `bcmfw/video/stage6-clip.mp4` | synthetic clip generated for the stage 6 bench test | GPL-2.0-or-later |
| `tests/ui/fixtures/**` | generated test fixtures (flat test art, leftover-file cases) | GPL-2.0-or-later |
| `tests/fixtures/*.m4b`, `tests/fixtures/*.mp3` | generated by ffmpeg from synthetic sources (sine tones, silence, flat colour art) with synthetic chapter titles: `tests/fixtures/make_fixtures.sh` (`nero_chapters.m4b`, `apple_chapters.m4b`, `plain.mp3`), `make_chapcap_fixtures.py` (`chapters_*`), `make_meta_fixtures.py` (`rich_chapters.m4b`, `id3v2*.mp3`), `make_short_chpl_fixture.py` (`short_chpl.m4b`); `rich_chapters_badjpg.m4b` is `rich_chapters.m4b` with bytes of its art deliberately overwritten (`tests/ui/ipodui-art-chap-retry.script`) | GPL-2.0-or-later |
| `tests/fixtures/sim-art/*.jpg`, `tests/fixtures/sim-art/*.png` | encoded by `tests/fixtures/sim-art/export.sh` from synthetic art only (procedural patterns and gradients drawn by `tests/ui/setup_library.py` and ffmpeg filters), checked by its `SHA256SUMS` | GPL-2.0-or-later |
| `tests/fixtures/f1/*.mp4` | generated by ffmpeg from synthetic sources (testsrc video, sine audio): `tests/fixtures/make_p090f1_fixtures.py` (`base.mp4` Baseline, `high.mp4` High profile) | GPL-2.0-or-later |
| `tests/gate/mutants/**` | our simulator renders, deliberately altered as gate self-test mutants (`scripts/gate_mutants.sh`) | GPL-2.0-or-later |
| `docs/design/logo/`, `docs/design/unlit/` | our own design work | GPL-2.0-or-later (to confirm generator per file in the audit) |
| `docs/user/images/getting-started-main-menu.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/readme/readme-stills.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures' posters (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/getting-started-legal-notice.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/docs/docs-notice.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/music-music-menu.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/readme/readme-stills.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures' posters (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/music-now-playing.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/readme/readme-stills.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures' posters (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/music-visualiser.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/docs/docs-visualiser.script` on the release-shaped sim), of a generated sine tone in the synthetic mini library (`tests/ui/setup_music.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/audiobooks-audiobook-chapters.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/docs/docs-audiobooks.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/audiobooks-audiobook-now-playing.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/docs/docs-audiobooks.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/settings-settings.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/readme/readme-stills.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures' posters (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/usb-and-syncing-usb-connected.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/readme/readme-stills.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures' posters (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/troubleshooting-save-diagnostics.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/docs/docs-diagnostics.script` on the release-shaped sim), of the synthetic test library only (`tests/ui/setup_library.py`): no owner media | GPL-2.0-or-later |
| `docs/user/images/video-videos-menu.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/readme/readme-stills.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures' posters (`tests/fixtures/videos/mkvideos.sh`): no owner media | GPL-2.0-or-later |
| `docs/user/images/readme/*.png` (main-menu, albums, now-playing, videos, settings, usb) | our simulator renders (`scripts/docs_shots.sh` or `scripts/readme_visuals.sh`, running `tests/ui/readme/readme-stills.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures' posters (`tests/fixtures/videos/mkvideos.sh`, art from `tests/fixtures/sim-art`): no owner media, no real names; 2x nearest-neighbour, written without metadata chunks | GPL-2.0-or-later |
| `docs/user/images/releases/0.8.3-battery.png`, `docs/user/images/releases/0.8.3-alarms.png` | our simulator renders (`scripts/docs_shots.sh`: `tests/ui/docs/docs-battery.script` and `tests/ui/docs/docs-alarms.script` on the release-shaped sim), of the synthetic test library (`tests/ui/setup_library.py`) and the generated video fixtures (`tests/fixtures/videos/mkvideos.sh`); our own alarm clock art: no owner media | GPL-2.0-or-later |
| `docs/user/images/preview/*.png` (audiophile, now-playing-format) | our simulator renders of features not released yet (`scripts/docs_shots.sh`: `tests/ui/docs/preview-audiophile.script` and `tests/ui/docs/preview-npinfo.script` on the preview sim built by `tests/ui/docs/preview_sim.sh`), of the synthetic test library (`tests/ui/setup_library.py`), the generated video fixtures (`tests/fixtures/videos/mkvideos.sh`) and a generated 24-bit FLAC with made-up tags and the synthetic cover `tests/fixtures/sim-art/music-cover.jpg` (`tests/ui/docs/make_preview_fixtures.sh`): no owner media, no real names | GPL-2.0-or-later |
| `docs/user/images/readme/navigation.gif` | our simulator recording (`scripts/readme_visuals.sh`, running `tests/ui/readme/readme-nav.script`: 20 fps frame dump via `record_start`), of the synthetic test library only (`tests/ui/setup_library.py`): no owner media, no real names; no video frames | GPL-2.0-or-later |
| `docs/user/images/video-video-play.png` | our simulator render (`scripts/docs_shots.sh`: `tests/ui/docs/docs-video.script` on the release-shaped sim, the panel as shown) of a frame of the generated video fixtures, whose only picture source is `bcmfw/video/stage6-real.mp4`: *Sintel* trailer, © Blender Foundation, durian.blender.org | CC BY 3.0 (the frame; credit as given here), GPL-2.0-or-later (the rest) |

## 6. Release-day checklist

Each step is also in release-plan §6.3 and §7.4.
- [ ] `scripts/validate.sh --release` prints `GATE PASSED` and `LEGAL PASSED`.
- [ ] Public tree exported. A clean-room rebuild from the source tarball matches the release zip.
- [ ] The short disclaimer is in the release notes; the long one is in the README and on the site.
- [ ] The owner has read the first-boot notice on a real unit.
- [x] `LANG_IPODUI_NOTICE_URL` in `apps/lang/english.lang` holds the real public licence and source address, github.com/prokbox/prokbox5g (L4; 2026-10-26).
- [ ] Binaries and source tarball are attached to the same release, with `SHA256SUMS`.
- [ ] Trademark search for "ProkBox" (and "ProkBox5g") is done. There is no IP consult (owner, 2026-10-24).
- [ ] A contact and takedown address is published (Q13): `prokbox.project@gmail.com` in the README (done), on the site and in the release notes.

## 7. Interoperability

Decisions that let ProkBox5g work with other people's hardware and software. Each entry is dated and says what we do and what we never do. Not legal advice; recorded so the reasoning stays with the decision.

### 7.1 USB identity for digital audio (#144; owner, 2026-11-05)

**Decision.** In the owner's words: *"We'll present whatever ID we need to, in order to simulate this feature. If we can derive and get that working, lets do it."* The USB vendor and product ID the unit presents are chosen for interoperability with accessories. Today every build presents `05AC:1209`, the iPod Video's own ID, which Rockbox has always used. If car head units or docks only stream digital audio to IDs they know, a later build may present the classic's `05AC:1261` (RockPod does). `docs/pp5022-reference/usb.md` §7.1 lists the IDs and why.

**Why.** Digital audio over USB (`docs/research/usb-digital-audio.md`) lets the iPod feed a computer, a DAC or a car head unit without the analogue stage. Head units and docks recognise an iPod by its USB ID before they offer digital audio; without a recognised ID the feature cannot interoperate at all.

**What is and is not used.**
- **No Apple keys, certificates or code.** Nothing is copied from Apple's firmware; descriptor shapes were read from it only to learn what the hardware has done (`[apple-RE]` notes, no bytes reused) and are rebuilt from the public USB Audio Class specification.
- **The accessory authenticates, not the iPod.** In iAP the accessory carries Apple's authentication coprocessor and proves itself to the iPod; the iPod side only checks. ProkBox5g holds no secret and needs none, so nothing is circumvented. The protocol work follows public, clean-room reverse engineering (Rockbox `apps/iap/`, GPL).
- **Names stay ours.** The ID is a number on the bus, nothing more. The USB strings say "ProkBox"; only in a session in which the user chose to sync are they the names in the unit's own INQUIRY reply, from the file its owner read from it (`firmware/export/usb_ident.h`; none are in the source); product, feature, file and repo names and every on-screen text still never use Apple marks (§1). Nothing on screen says the unit is an Apple product.

### 7.2 Apple's music database for the fail-back (#137; owner, 2026-11-05)

**Decision.** So that a user who boots Apple's own firmware (hold MENU) still finds their songs, ProkBox writes the music database file Apple firmware 1.3 reads (`iPod_Control/iTunes/iTunesDB`) and keeps hidden links to the user's files under `iPod_Control/Music` (developer switch for now).

**What is and is not used.**
- **No Apple code, keys or data.** The writer, its verifier and the reference tool (`tools/itunesdb/mkitdb.py`) are our own, written from public format descriptions (the iPodLinux notes and independent open-source readers, used as documents only; no LGPL or GPL v3 code copied) and from databases our own writer produced and the owner's unit accepted [silicon, 2026-11-05]. The 5G/5.5G format has no checksum or signature, so nothing is circumvented.
- **The user's data stays theirs.** A database another program wrote is kept once, unchanged, in ProkBox's folder before ours replaces it; Apple's play counts are moved there too, never discarded.
- **Names stay ours.** The folder is `PKB`, the playlist is named "ProkBox"; no Apple mark in any file, feature or on-screen name (§1).
