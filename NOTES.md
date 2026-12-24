# NOTES: Jedi Knight (OpenJKDF2) on the Tanmatsu

## The human's answers
- 2026-12-24, in the Dark Forces session: "what is chance of DF2". Told: about 80 % for a playable port, a smooth one
  50/50, 15 to 25 pictures a second expected; start with a small test. "let's go".
- 2026-12-24, after the measured speed (about 40 pictures a second) and the question to build the full port, starting with
  controls and sound: "then on to DF2".
- 2026-12-24, room in app storage: "you can remove blood or any other app with SD copy". Blood was removed from AppFS;
  its copy in `/sd/apps` stays.
- 2026-12-24, watching the first unattended run of the whole game (build bd6ee04): "yes .. that is going great !!" and
  "sounded and looked great". So sound and picture are right on the real speaker and panel.
- 2026-12-24, during the test runs of the same build: "mousing and walking worked" (USB mouse: Telink wireless).

## Decisions
- First a speed test, nothing more: a PC build without a window that draws the first level with the engine's own
  software renderer, then the same level on the badge with the time of each part. After that the human decides.
- Engine: OpenJKDF2 11bc28af (2026-12-20), an unchanged submodule. Its Dreamcast settings (single-precision floats
  everywhere, small limits), with the software renderer switched on.
- Data: GOG Jedi Knight 1.01, from the human's own installer: `Episode/*.GOB`, `Resource/*.gob`. Never in the repository.

## The badge
- 2026-12-24: the human put the card in the PC. On it now, complete and compared: `/sd/jediknight` (episode, resource with
  VIDEO, MUSIC; 729 MB) and `/sd/jediknight-mots` (Mysteries of the Sith, the same layout; 410 MB). No multiplayer files.
- Shared through the tanmatsu MCP server. Own folders: `/sd/jediknight`, `/sd/apps/com.annejan.jediknight`.

## After the main game works
- Mysteries of the Sith (the human has the GOG installer): the engine's `Main_bMotsCompat`, data in `/sd/jediknight-mots`,
  films in SAN format, a choice at the start. Memory and speed of its levels not known.

## Open for the human
- The engine is a function-by-function reconstruction of JK.EXE, under a licence of its own that allows free use. A
  release in the app repository is a separate question. No push yet: nobody asked for one.

## Builds
| Build | What | Result |
|---|---|---|
| PC 1 | Engine with the software renderer, no window, 320x200 | First level starts in 0.1 s and draws right: room, enemy, status displays. 1.2 ms a picture on the PC, 90 % of it filling pixels; 90,000 pixels tested for a picture of 64,000 |
| Badge 1 | Same engine on the badge, upstream's polygons and the port's (`port/jkp_ngon.h`) in turn, 320x200, no sound | Levels 01, 03 and 09, 8 view directions each, standing still. The port's: 24 to 27 ms a picture on average, 18 to 36 at the extremes (41, 39 and 38 pictures a second on average, worst 28). Upstream's: 33 to 36 ms on average, worst 46. Walking in level 03: 19 to 42 ms. Drawing pixels takes 9 to 11 ms, the game itself 6, finding what is visible 1 to 12, showing the picture 2. Loading a level takes 11 to 14 s, plus 8 s start-up. 13 MB PSRAM and 60 KB internal RAM stay free |
| Badge 2 (bd6ee04) | All parts: menus, controls, files, sound, music, films | A script went from the opening film through the menus, a film and level 01 to a save, a load and the Escape menu; no crash. Level load 3.5 s (was 11 to 14), save 0.4 s, load of a save 0.2 s in the same level. In level 01 with sound and music 32 to 37 pictures a second. Mixer 176 us for a block of 11.6 ms (1.5 % of a core). Film picture 3.5 ms, at most 12.4. Free: internal 64 KB, PSRAM 12.9 to 13.8 MB. Film 25a in full: 257 of 257 pictures shown, none late, decoded in 6.5 ms, at most 14.5. |

## Lessons for the skill
- Upstream's z-buffered polygons search all edges on each line and divide for each pixel. Stepping the two sides, dividing every 16 pixels and a 16-bit depth buffer took the pixel drawing from 15-18 to 9-11 ms, with the picture and depth in PSRAM. Source: components/jk/port/jkp_ngon.h, Badge 1. Badge: yes. Belongs: symptoms/6-slow.md.
- After app_start the P4's console port needs some seconds to appear: a console_read at once fails with "no tty on the P4's port". Wait, or read the log from the card. Badge: yes. Belongs: tanmatsu references/unattended.md.
- Data that a test does not use need not go to the card: archives with only the opened files, and only the headers of sounds, were 35 MB in place of about 150. Source: tools/host/trim_gob.py. Badge: yes. Belongs: storage-memory.md.
