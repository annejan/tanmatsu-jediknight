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
- 2026-12-24, after playing level 1 for a minute (build bd6ee04): "the videos are not fullscreen", "game works great :-)
  love it . . I quit via menu". The films are now as wide as the panel.
- 2026-12-24, on build 6935ca4 (films full width): "yes that looked, sounded and played great !". Not named in the answer,
  so still open: save and load by hand, the end of level 1 with the Force stars. (A controller: done, see below.)
- 2026-12-25, watching the tour of Mysteries of the Sith on the badge: "looks and sounds great", "might do with wider screen
  even (widening)", then "could be nice to PPA widen as an option". On the result: "yes .. looks great", "perfect", "wow this
  is all awesome".
- 2026-12-25, asked whether to prepare the release and put the source in a public GitHub repository as with Dark Forces, with
  the engine's licence explained: "yes prepare". And: "played gerat with controller". During the tour of 14tower to 19A: "looks
  and sounds great".
- 2026-12-25, on the release build (choose each game and play; quick save and load; the power button; the end of level 1), and
  asked whether to tag, publish and open the pull request once it works: "1 done / 2 ok .. yes / 3 ok / 4 no .. too lazy". So
  the end of level 1 with the Force stars is still open. The pull request to the app repository waits until they have played more.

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

## Mysteries of the Sith
- One app for both games: `Main_bMotsCompat`, data in `/sd/jediknight-mots`, a choice at the start when both are on the card.
- Each game has its own player folder and settings.

## Open for the human
- Mysteries of the Sith has no button for its films, as in the original. The page behind it works, but its titles are the
  makers' own ("4 - s1l2e").

## Builds
| Build | What | Result |
|---|---|---|
| PC 1 | Engine with the software renderer, no window, 320x200 | First level starts in 0.1 s and draws right: room, enemy, status displays. 1.2 ms a picture on the PC, 90 % of it filling pixels; 90,000 pixels tested for a picture of 64,000 |
| Badge 1 | Same engine on the badge, upstream's polygons and the port's (`port/jkp_ngon.h`) in turn, 320x200, no sound | Levels 01, 03 and 09, 8 view directions each, standing still. The port's: 24 to 27 ms a picture on average, 18 to 36 at the extremes (41, 39 and 38 pictures a second on average, worst 28). Upstream's: 33 to 36 ms on average, worst 46. Walking in level 03: 19 to 42 ms. Drawing pixels takes 9 to 11 ms, the game itself 6, finding what is visible 1 to 12, showing the picture 2. Loading a level takes 11 to 14 s, plus 8 s start-up. 13 MB PSRAM and 60 KB internal RAM stay free |
| Badge 2 (bd6ee04) | All parts: menus, controls, files, sound, music, films | A script went from the opening film through the menus, a film and level 01 to a save, a load and the Escape menu; no crash. Level load 3.5 s (was 11 to 14), save 0.4 s, load of a save 0.2 s in the same level. In level 01 with sound and music 32 to 37 pictures a second. Mixer 176 us for a block of 11.6 ms (1.5 % of a core). Film picture 3.5 ms, at most 12.4. Free: internal 64 KB, PSRAM 12.9 to 13.8 MB. Film 25a in full: 257 of 257 pictures shown, none late, decoded in 6.5 ms, at most 14.5. |
| Badge 3 (6935ca4) | Films 800 pixels wide; 13 faults from a check of the whole by four testers and four doubters; a typed name replaces the offered one; test runs write in `player-test/` | Tour of all 28 level entries (build 5528c0a): 0 problems, with saves, loads, deaths and restarts. Level load 1.5 to 4.3 s, at most 23.2 MB used, 128 KB lost over the tour. Film 25a in the new size. Not tried on the badge: the power button during a load, a full card. |
| Badge 4 (e7b5837) | Mysteries of the Sith: levels, films, menus, choice of the game. Jedi Knight has its colour effects (red flash of a hit) and the faster search for rooms. The picture is 400x200 over the whole panel; the setup has the page "Display" (wide, stretched by the PPA, original) | Tour of all 14 levels of Mysteries of the Sith (build f031bc7): 0 problems, load 3.4 to 5.2 s, at most 22.4 MB, 266 KB lost. One film in full: 130 of 130 shown, 0 late, 1.8 ms a picture, 19 at most. Walk in 03katarn, ms a picture, first and second half: 320x200 36.8 and 24.0, stretched 34.7 and 27.8, wide 41.3 and 34.0 (the way walked differs a little with the speed). Switching four times in a level works. Not tried on the badge by hand: the choice screen, the new keys, the new weapons |
| Release 0.1.0, revision 1 (GitHub's build of the first push) | No log, no console, no test scripts. The repository is public: github.com/annejan/tanmatsu-jediknight | Before it, with the test build at 400x200: tour of 14tower to 19A, 0 problems, at most 19.3 MB, 189 KB lost; the human's own play with a controller, films included: nothing wrong in the log. The human tried it on the badge: both games start and play, quick save and load, the power button. Tag v0.1.0 on 8afe4a5, GitHub release, pull request Nicolai-Electronics/app-repository#360, merged 2026-12-25. The published file differs from the one that was tried only in version, build time and checksums; it is not on the badge itself, which another session had |

## Lessons for the skill
- An engine with a fixed sideways view angle loses the top and bottom in a wide picture. Keep the focal length of the 320x200
  picture and add the sides. Proof: the middle 320 columns are nearly the same as before. Badge: yes. Belongs: display.md.
- "The same as the library" is no proof when the library is wrong: libsmusher mixes the wrong neighbours in codec 48, and every
  film had wrong specks. The second agent found it with another decoder's source. Badge: no. Belongs: delegation.md.
- A film's turns are 5 ms and a level's 30 ms: a test that quits after N turns stops a film early. Badge: yes. Belongs: playtest.md.
- A test run must not use the player's own saves: give it its own folder. The tour wrote 26 saved games into the human's
  player, because the engine takes the last player. Source: `jkp_config.players`, 6935ca4. Badge: yes. Belongs: playtest.md.
- Merging parts that were each tested alone: the file layer read a whole 50 MB film to see whether it was there, so every
  film was "missing". Test the merged whole with the full game data. Badge: no, found on the PC. Belongs: delegation.md.
- Tests that count pictures run at another speed on the badge: a wait of 110 pictures was 3.6 s on the PC and 2.7 s there.
  Wait by the clock. Badge: yes. Belongs: diagnostics.md.
- App storage: tell the other sessions when the human plays. An upload of another session was cut off at 22 % because the
  human started the game after my release. Badge: yes. Belongs: shared-badge.md.
- Upstream's z-buffered polygons search all edges on each line and divide for each pixel. Stepping the two sides, dividing every 16 pixels and a 16-bit depth buffer took the pixel drawing from 15-18 to 9-11 ms, with the picture and depth in PSRAM. Source: components/jk/port/jkp_ngon.h, Badge 1. Badge: yes. Belongs: symptoms/6-slow.md.
- After app_start the P4's console port needs some seconds to appear: a console_read at once fails with "no tty on the P4's port". Wait, or read the log from the card. Badge: yes. Belongs: tanmatsu references/unattended.md.
- Data that a test does not use need not go to the card: archives with only the opened files, and only the headers of sounds, were 35 MB in place of about 150. Source: tools/host/trim_gob.py. Badge: yes. Belongs: storage-memory.md.

## Menus and screens (branch w-screens)

### What there is

- Without a level in the configuration the engine starts as the real game:
  main menu, players, new game, level, tally, stars, next level, quit.
  `jkp_engine_run` returns 0 after Quit. On the badge that is the normal
  start; with an `autorun.txt` it starts in a level as before
  (`set level none` in a script starts in the menus).
- Enter, Enter, Enter from an empty card is a new game: the name "Player" is
  there, and each menu has a first focus that makes sense.
- `port/jkp_screens.c`: the picture, focus, keys, mouse pointer, names, error
  boxes. `port/jkp_input_min.c`: only for tests before the merge.
- Menus, films, credits and loading screens are 640x480 with their own
  palette and go through `jkp_show_menu`, only when they changed. On the badge
  they are 1:1 in the middle of the panel. The game's three pictures and the
  menu's one share one block of 614,400 bytes in PSRAM.
- The game's size is a parameter: 320x200 and 400x240 were both looked at.
  The status display is drawn into the game's picture; upstream's 640x480
  overlay is not made at all, so it costs nothing.

### Lessons

- A menu is a loop inside `jkMain_GuiAdvance`. One turn counter for menus and
  game (`jkp_next_turn`), and `longjmp` out of a menu when the program must
  end, kept test scripts and the main loop simple.
- Upstream's own Enter presses a menu's OK, whatever has the focus. Its focus
  search with the arrows was replaced: the nearest item ahead, with checks
  that a high list beside a button is not "below" it.
- The PC build looks in each menu it opens whether the arrows can get to every
  item, and logs UNREACHABLE. It found five Cancel buttons at once.
- After a level the menu's buffer kept the game's size: always set the mode.
- The stall detector needs `tpk_crashlog_progress` also while a menu waits.
- `TARGET_RETRO_HOMEBREW` cuts item names to 7 letters ("bactata"), and the
  engine shows them when an item is chosen: `jkp_item_name` has the names.
- `scandir` with DT_REG does not list links: a test folder needs a real (or
  hard linked) `episode/JK1.gob`, or New Game has no episode.
- Cheats for tests: `thereisnotry` ends a level, `kill` kills (not in the
  opening scene of level 1, about 150 pictures). Stars come after level 4.
- JK1 has no subtitles in its levels; those are for films.
- Upstream takes `Windows_GdiHandler` away only after `Windows_InitGdi`, which
  this build never calls. It stayed after a level, and Escape in the credits
  or a film opened the menu of a level that was gone: a crash. Random keys
  (400 steps, 60 runs) found it; the tests by hand had no game before the
  credits.
- A menu keeps its Escape item from the last time it was shown. The page of
  the Force powers is used in a level and between levels: set it each time.
  The PC build logs NO ESCAPE for a menu without one; only the first player's
  page may do that, because there is nothing to go back to.
- With fixed addresses (gdb, `setarch -R`) the PC build cannot load a level:
  `_sprintf` gives `vsnprintf` a size of 0x7FFF, the stack ends less than that
  below 4 GB, and glibc drops the last letter. In gdb use `set
  disable-randomization off`. The badge's memory is not near 4 GB.

### Tests on the PC

    tools/host/test_menus.sh <data folder> <folder for pictures>

Goes through `scripts/menus-*.txt` and compares with `scripts/menus.log`;
5 seconds. `JKP_MENUS=1` writes each menu picture, with a slow clock so that
the loading screens show all their steps.

### Results

- b01, b03, b09: 122 pictures, faf19c92, d15c087e, 04730ae4: as before.
- Badge build, TEST=1: links, 0x132f10 bytes, 62% free. Not run on a badge.

### For the merge

- `jkp_input.c` takes the place of `jkp_input_min.c`: drop that file, its line
  in `sources.cmake` and `jkp_min_command` (`jkp_engine.c`, `jkp_internal.h`).
  `jkp_menu_min.c` of the input branch goes too: `jkp_screens.c` has the same
  functions. Both branches make `jkGuiRend_activeMenu` not static: keep one.
- `jkp_port.h`: the event contract and some prototypes are in both.
- `jkp_engine.c`: input has the same turn functions (`turn_begin`, `turn_end`,
  `jkp_next_turn`, `jkp_leave`, `loop`). Keep the version here: it can start
  without a level, and it shows menus (`jkp_menu_present`).
- Per-turn calls of the others (settings, sound) belong in `turn_end`, so that
  they also run in menus.
- The scripts use `down fire`, `tap mouse1`, `char`, `mouse`: these names are
  in the input branch as well. `console` and `state` are from here.
- `jkp_film.c` shows its pictures with `jkp_show` at 640x480: on the badge that
  call refuses more than 400x240. Use `jkp_show_menu`.
- The missing film's text and the skipped film are in `patch_jk.py`
  (`jkGUIMain.c`, `jkMain.c`): they test the same path as the player does.
- `General/stdFileUtil.c` is patched here (paths for mkdir and delete): files
  may have the same.
- The files branch has its own test for missing archives (`jkp_data_missing`);
  `main.c` uses `jkp_missing_data`, which names all missing files at once,
  before the engine starts.
- After the merge look at each line of a changed `menus.log`.

## Input

### Controls (for the README)

The keys are the defaults. Setup > Controls in the game shows and changes them, and they are kept with the player.

| Action | Badge keyboard | USB mouse | USB controller |
| --- | --- | --- | --- |
| Walk | Up, Down (or W, S) | | Left stick |
| Turn | Left, Right | Move | Right stick |
| Step aside | A, D (or Alt + Left, Right) | | Left stick |
| Walk slowly | hold Shift | | Left stick, a little |
| Fire | Left space bar | Left button | Right trigger |
| Second fire | Right space bar (or Z) | Right button | Left trigger |
| Jump | Middle space bar (or X) | Middle button | A |
| Crouch | Ctrl | | B |
| Open, use | Enter (or E) | | Y |
| Look up, down | O, L (or Fn + Up, Down) | Move | Right stick |
| Look ahead | C | | Press the left stick |
| Weapon 1 to 9 | 1 to 9 | | |
| Lightsaber | 0 | | Press the right stick |
| Previous, next weapon | Q, R | Wheel | Shoulder buttons |
| Previous, next Force power | V, G (or ; and ') | | Left, right on the pad |
| Use the Force power | F | | X |
| Force jump, speed, seeing, pull | F5, F6, Fn + F1, Fn + F2 | | |
| Previous, next item | Y, I (or [ and ]) | | Down, up on the pad |
| Use the item | U | | X |
| Field light, IR goggles, bacta tank | F2, F3, F4 | | |
| Map | Tab | | Back |
| Map larger, smaller | = and - | | |
| Camera | F1 | | |
| Quick save | Fn + F3 (F9) | | |
| Quick load | Fn + F4 (F10) | | |
| Brightness | Fn + F5 (F11) | | |
| Type a command or cheat | T | | |
| Menu | Esc | | Start |
| Volume | Volume keys | | |
| Leave the game | Power button; twice: at once | | |

X on the controller uses what was chosen last, a Force power or an item.
"Always run" is on, so Shift walks. With "always run" off (Setup > Controls > Options) Shift runs.

In menus: the arrows choose, Enter or a space bar presses, Esc goes back. A mouse works too. Controller: pad or left stick,
A presses, B goes back.

Fn makes the keys that the badge does not have: Fn + F1 to F6 is F7 to F12, Fn + Up and Down is Page Up and Page Down,
Fn + Left and Right is Home and End, Fn + Backspace is Delete, Fn + C is Caps Lock.

### How it works

- `jkp_event_next()` is the only door. On the badge it is `jkp_keys.c` (keyboard task and queue), `jkp_usb.c` (mouse, controller:
  what changed since the last look, also a button that went down and up between two looks) and then the test script; on the PC only the script (`jkp_script.c`).
- `jkp_input.c` takes the events and has the engine's `stdControl_*` functions. A key changes at most once in a picture; what came
  faster waits, so a tap shorter than a picture counts. `stdControl_Flush()` and a change of activation block what is held until it
  is released. The end of a death and the opening and closing of the chat line do the same.
- `jkp_binds.c` has the defaults. The engine makes real bindings of them. There is no fixed translation but Start and Esc (menu).
  The outer space bars are DIK_NOCONVERT and DIK_CONVERT, with their names in the list of keys.
- The machine sends no JKP_EV_CHAR. `jkp_input.c` makes characters of keys, with Shift, for a US keyboard.

### Tests

`python3 tools/host/check_input.py <data folder>` plays `tools/host/scripts/input-*.txt` and compares the player's position, view,
weapon, energy, health, item and menu state before and after each action (63 comparisons). New script commands are in the head of
`jkp_script.c`: down, up, tap, hit, text, char, mouse, wheel, axis, hurt, player, binds, leave.

`jkp_keys.c` and `jkp_usb.c` were also run on the PC with stand-ins for FreeRTOS, the BSP and tpk_badge_hid: Fn let go before its
key, a key's own repeat, a full queue (everything is let go), clicks between two looks, unplugging with a button held.
Nothing of this part has run on a badge yet.

### Checksums of the benchmarks

| | before | now |
| --- | --- | --- |
| b01 | faf19c92 | 5cf17bd0 |
| b03 | d15c087e | 96c4a98a |
| b09 | 04730ae4 | 57529bfc |

Only pictures 101 to 121 differ: the scripts hold "left" there, and a key now turns at another speed (`jkp_key_as_axis`). Upstream
returns 1.5 for a held key, 300 degrees a second; the original game's formula gives 1, which is 200. The first quarter of a second
starts at half of that, so that a tap turns 3 degrees and not 15. With `return 1.5f` there the old checksums come back.

### Lessons

- Upstream's TARGET_RETRO_HOMEBREW throws the player's own controls away each time that it reads them ("HACK" in jkPlayer.c).
- Bindings of axes are only kept when the axis is registered: register the controller's axes at the start, also without one.
- The engine has two dead zones and a "raw" flag. One dead zone in the port and 0 in the engine is easier to understand.
- A weapon key does nothing while the last weapon is still being drawn (about a second), and a level starts with that. Test scripts wait.
- "Press FIRE to restore" comes 3 seconds after a death. Before that no key counts.
- A page of the setup does not lead to another page: first Ok or Cancel. That is the original's way, not a lost click.
- F11 changed a number and no picture: upstream's software display has no gamma. `brighter()` in `jkp_platform.c` applies the
  engine's own table to the palette when a picture of the game is shown. The level is not kept with the player.
- F12 said "Screenshot Taken" and wrote nothing. It has no key now.
- Test with an empty player folder: a player file of an earlier build keeps that build's keys (`ServerDed` in play without menus).
- "Configure" on the joystick page starts Windows' control panel; here it hit an assert. The button is hidden.

### Builds

| Build | Size |
| --- | --- |
| before (7ae8201), TEST=1 | 0x1307e0 |
| with input, USB host and HID, TEST=1 | 0x1429a0 (60% of 0x320000 free) |

### Merging

- `jkp_menu_min.c` is a stand-in for the menu functions of `jkp_screens.c` (`jkp_in_game`, `jkp_menu_event`, `jkp_menu_key`,
  `jkp_menu_turn`). With the screens part: delete it, take it out of `sources.cmake`, delete the "Gui/jkGUIRend.c" entry of
  `patch_input.py` (screens has the same two patches) and take "Gui/jkGUIRend.c" out of its HEADER_AFTER.
- `jkp_input_min.c` of the screens part goes away: `jkp_script.c` knows its commands. Take `jkp_min_command` out of `jkp_engine.c`,
  but keep the call of `jkp_screens_command` there ("state" and "console" of the menu scripts): behind `jkp_script_command`, only when not `after`.
- `patch_jk.py` loads `patch_input.py` with the same loop that the files part has for `patch_files.py`: one loop, all names in it.
- `jkp_volume_step(1 or -1)` is weak in `jkp_keys.c`: the sound part makes the real one.
- A trial merge with w-screens (33d82b4) was built on the PC and passes check_input.py. In it these were also tried: binding a key,
  the pages for mouse and controller, a key held from one level into the next, and leaving from play, the Esc menu and the main menu.
- With the screens part, `test_menus.sh` differs from its `menus.log` in the keyboard page only: the key that it binds, U, already
  has a use in the new defaults, so the game asks first. Take a free key (B, H, J, K, M, N or P) in `menus-setup.txt`.
- `show()` in `jkp_platform.c`: keep the screens part's version, with `rgb = brighter(rgb)` for a picture of the game.

## Notes of the part "files": settings, saved games, load time, memory

### What there is
- `port/jkp_files.c`: the engine's file functions. Archives (`.gob`) are read in aligned blocks of 16 KB through a cache
  of 96 blocks (1.5 MB PSRAM); all other files are read or written whole, in memory. A written file goes to
  `<name>.new`, is synced, read back and compared, and only then takes the place of the old one. A complete `.new` that
  a power cut left is put in place at the next start, an incomplete one is deleted.
- `port/jkp_json.c`: the settings (registry, cvars, player options, keys). They live in memory and go to
  `player/*.json` about a second after the last change, and at the end.
- `port/jkp_parse.c`: `sscanf`, `atof`, `atoi` and the line reader for the text files, without double or a C library
  call for the usual formats. Unknown formats still go to the C library.
- `port/jkp_tour.c`: script commands `save`, `load`, `level`, `die`, `health`, `cvar` and `tour`.
- `patch_files.py`: the exact-match patches of this part; `patch_jk.py` merges them (loop over `part`).
- Saved games end with a length and a checksum that the engine does not see. So saved games of the original PC game, or
  of another OpenJKDF2, are refused as damaged. A player's `.plr` ends with a comment line that has its checksum, and
  the one before it is kept as `.bak`.
- Autosave is on again (`set autosave 0` in a script switches it off).

### Tests on the PC
- `tools/host/scripts/tour.txt`: all 28 single player entries of JK1 and the first again, in one process: load, walk,
  look, shoot, save, load, now and then die or load a save of another level. Ends with `TOUR END: 0 problems`. On the
  badge it can run as it is; each level logs its load time, reads and memory.
- `build/host` target `test_parse`: made-up numbers against the C library. 30 million were the same (5 million now, for speed).
- `-DCHECK_PARSE=ON`: each number of the game's own files against the C library; over the whole tour no difference.
- `-DSANITIZE=ON`: the tour gives no message of the address or undefined-behaviour sanitizer.
- Saves cut off at 5 places, and one flipped bit at 9: "This saved game is damaged.", the game goes on. Only a flip in the
  checksum of the header is let through by a load: the save itself is good (the list of saves does refuse it).
- `ulimit -f 200` with SIGXFSZ ignored: "The game could not be saved. Is the SD card full?", the old save is unchanged.
- `tools/host/fat.c` (preloaded): a card like FAT, with faults. The power cut at 34 places of a start with two saves
  (all renames and removes, some of the writes): the next start loads the save each time, no `.new` file is left.
  Full card, failing sync, reads that fail once (tried again) or stay failing (named): all with a message.
- 45 made-up damages of a save, a `.plr` and a cvars file with the address sanitizer: no message of it, no crash.
- The keys F9 and F10 (quick save and quick load) work.
- Archives that are missing, empty, cut off, or noise are named; names in another case and a Mac's `._` files are fine.
- b01, b03 and b09: 122 pictures and the same checksums as before (faf19c92, d15c087e, 04730ae4).

### Measured on the PC, estimated for the badge
| | before | now |
|---|---|---|
| x86 instructions, start and level 01 | 1484 million | 539 million |
| start, from the card | 13.7 MB | 7.4 MB in 357 reads, about 0.9 s |
| level 01, from the card | 25.4 MB, 1375 jumps | 17 MB in 756 reads, about 1.9 s |

The largest levels take about 2.1 s of reading, the small ones 0.8. The badge's 21 s for start and level 01 fit about 4
cycles per x86 instruction. With the same ratio a large level takes 5 to 6 s and the start 2.5 to 4 s. **Not measured on
the badge.** The card model is 0.7 ms a command and 12.3 MB/s.

Memory (32-bit PC build, with the 1.5 MB cache): 7.8 to 14.5 MB during play, 18.2 MB at the highest moment (loading level
09). 27 KB more after 28 levels than after the first. Sound is not in it.

### Builds
| Build | Result |
|---|---|
| Badge, compile and link, `make build TEST=1` | exit 0, application.bin 0x135bd0 bytes, 61 % of the partition free. Not run on a badge |
| The same after the check | exit 0, 0x135e50 bytes, 61 % free. Not run on a badge |

### Lessons
- Most loading time was not the card: `sscanf` with soft double and a line reader that reads a byte at a time were more
  than half. Badge: no, instruction counts on the PC.
- Text can be parsed where it is, in a block of memory with the whole file, without one copy per line. Badge: no.
- Loaded models asked for the same materials again and again, because a name was only kept in debug builds: the material was read each
  time. Look for a cache that never hits. Badge: no.
- Upstream loads nine menu backgrounds at the start and throws them away when the first menu closes. Badge: no.
- 128 AI actors are too few for level 6 (06bbarons): loading a saved game failed and fell back to the main menu. 256 now.
- A hash table with a fixed small number of buckets made the 1000s of archive names a linear search. Badge: no.
- Test links to the archives must be hard links or real files: the engine's folder search skips symbolic links to files.
- FAT cannot rename over a file, and `fclose` can hide a failed last write: write to a new name, sync, read back, remove, rename.
- The engine's message box was an `assert(0)`: the reason was lost. It is now a named fatal message.
- `r_fov` has no effect: upstream sets 98 degrees for each picture on small machines (`Main/sithMain.c`).

- picolibc on the badge has no `nanosleep`: the PC build does not see that, only the link of the badge does.
- A table of open archives that is too small hides episodes without a word: the menu opens each one on the card.
- Keys that are bound with other flags than the reader of the player's file expects are lost at the next start (crouch on the pad).
- Level 15 (15maw) stops at upstream's limit of a million steps in the first picture after a load: 16 ms on a PC against 0.2,
  so perhaps half a second to a second on the badge. Later pictures are normal.

### For the merge
- `quit_to_launcher` calls `jkp_files_close`: it waits up to 3 s for a write that is busy, and after it nothing is written
  any more. So `jkp_settings_write` must come before it.
- One line of `sithControl_MapDefaultsJoystick` is patched here (`KEY_JOY1_B2`, crouch). Drop it if the input part replaces that block.
- `jkp_engine_run` must keep, in this order: `jkp_data_missing`, `jkp_files_start`, the engine's start, `jkp_tour_turn` and
  `jkp_settings_turn` after each picture, `jkp_settings_write` at the end. Menus that have a loop of their own must call
  `jkp_settings_turn` too, and the power button must reach `jkp_settings_write` on the game task.
- Only the game task may use the engine's file functions: the cache has no lock.
- The line that set the standard keys after the player's were read is gone, or no changed key would last. New axes or
  buttons must be registered before the player is loaded.
- `jkp_tour.c` writes `jkp_keys[]` itself (up 0xC8, use 0x39, fire 0x1D). It fails to walk if the input part replaces that array.
- `jkGui_InitMenu` no longer loads the background; the menu does when it is drawn. A menu that uses the palette of its
  background before that must call `stdBitmap_EnsureData` first.
- The bar while loading is drawn at most ten times a second.

## Sound, music and films

Files: `port/jkp_audio_mix.c` (mixer), `jkp_sound.c` (stdSound), `jkp_music.c`
(stdMci) with `stb_vorbis.c` (v1.25, public domain or MIT, unchanged),
`jkp_film.c` (in place of `Main/jkCutscene.c`), `jkp_smk.c` (Smacker decoder),
`jkp_sound_script.c` (test commands), `jkp_audio_tanmatsu.c` and
`tools/host/host_audio.c` (the machine side). libsmacker and libsmusher are no
longer compiled.

### How it works

- Three threads. The game (core 0) starts and stops sounds. The mixer runs in
  tpk_audio's task (core 1, priority 10), 512 frames at a time. The worker
  (core 1, priority 3, stack in PSRAM) reads sounds and decodes music. One
  mutex, held for one block of mixing at most; never while reading.
- Effects and films are added at 22050 Hz, the rate of 642 of the 644 files,
  then doubled with four points. Music comes in at 44100 Hz.
- The archive's sounds are not read when they are opened (only the headers, at
  the start of a level). `sithSound_LoadFileData` puts a sample in the worker's
  queue; the sound starts when its first 64 KB are in. The voices start at odd
  places in the archive: the worker moves them down by one byte.
- A sample belongs to all buffers made from it. The worker frees one that was
  released while it was being read.
- The engine works out distance and pan itself (`jkGuiSound_b3DSound = 0`). The
  far side keeps 20 % at full pan, for headphones.
- Music: 1.5 s ahead in a ring, 64 KB reads. When the last track of a range is
  over, the engine starts it again within 5 s: that silence is the original's.
  Without the files `stdMci_CheckStatus` says "playing", or the engine would
  look for them on the card every 5 s.
- Films: the sound is the clock. A Smacker file carries its sound about a
  second ahead of the picture. Every picture is decoded; one that is late is
  not shown. Esc or Enter ends a film, space holds it.
  A silent part counts as heard. If the mixer takes nothing for half a second (no
  codec), the clock takes over; the film stood still before.
- Level 1 starts with the music's volume at 0 (`01_soundtrack.cog`): the
  cantina band plays in the level itself. That is not a fault.

### Measured on the PC

| Check | Result |
| --- | --- |
| Effect against the file (pan 0, 0.5, -1; half speed; 11025 Hz) | difference at most 4 of 32768; starts in the block that belongs to its picture |
| Side | pan has the sign of the sound's place in the picture (`sounds` command) |
| Tracks 12 and 22 against ffmpeg, 9 s each | difference 0.3 rms |
| Films 25A, 41DA, 46A against ffmpeg | all 712 pictures and all sound identical; sound also identical after the mixer |
| Film against the real clock | 102 pictures in 6.793 s (6.799 wanted) |
| Two runs | the same WAV file |
| Address sanitizer, sounds freed while they play, with real threads | nothing in the port's files (four older reads outside arrays in the engine: `stdHashtbl_Find`, `jkHudInv_LoadItemRes`, `_memcpy` from `jkMain_SetVideoMode`) |
| 150 damaged film files | refused or played, no bad access |

Sounds of a level, if all were kept: 01 10.5 MB, 03 8.2 MB, 09 13.7 MB (4 to
14 MB). The engine keeps 2 MB (`sithSound_maxDataLoaded`). 90 s of walking and
shooting in six levels read 39 to 80 sounds, 1.5 to 4.1 MB, and never had more
than 2050 KB: 2 MB is enough.

### Cost (badge's compiler, instructions counted in a simulator; not measured on the badge)

| Part | Instructions | Of a 360 MHz core, one per cycle |
| --- | --- | --- |
| Mixer, 16 voices | 5.9 million for a second (12 for a mono frame, 22 at another speed) | 1.6 % |
| Mixer, 16 voices and music | 6.5 million for a second | 1.8 % |
| Vorbis, 44.1 kHz stereo | 18.3 million for a second; opening a track 21 million | 5 % |
| Film, without showing it | 0.5 to 1.5 million for a picture, 2300 to 2900 L2 misses; opening 8.4 million | 2 to 5 ms of 66 |

The PC needs 0.1 to 0.6 ms for a second of sound.

Memory, internal: 4 KB stack (`CONFIG_TPK_AUDIO_TASK_STACK`, was 12 KB), 2 KB
block, 0.1 KB statics. An open file (the track, the archive) costs none: its
512-byte sector buffer and its cluster map come from `malloc`, which takes
everything above 128 bytes from PSRAM. PSRAM: sounds up to 2 MB, music 256 KB ring + 288
KB decoder + 64 KB buffer, worker's stack 24 KB; during a film about 1.7 MB
(256 KB ring, 0.6 to 0.85 MB trees and buffers, the menus' two 640x480 pictures).

Badge build (TEST=1): 0x132bc0 bytes, was 0x1307e0.

### Testing

`JKP_WAV=out.wav build/host/jediknight ...` writes what the mixer plays.
`JKP_THREADS=1` runs mixer and worker as threads, to look for races. Script
commands: `song`, `film`, `subtitle`, `char`, `wav`, `wavstop`, `sounds` (see
`jkp_sound_script.c`). To hear one sound alone, subtract the WAV of the same
script without it. Films are looked for in `video/` and `resource/video/`.

A run that needs fixed addresses (gdb, `setarch -R`) stops with "Could not load
level!" on the PC only: `_sprintf` in `jk.c` is `vsnprintf(s, 0x7FFF, ...)`, and
with the stack in the last 32 KB below 4 GB that range wraps, so glibc cuts the
last letter of each name ("rydefault.a"). In gdb: `set disable-randomization off`.
The badge's stacks are far from there.

### Films of Mysteries of the Sith (branch m-films)

#### The files
There are 23 films, not 24, and each name in the episode and in the levels' scripts is there: `jkmintro.san`, 9 that open a
level (`s1l1ocs.san`: a script calls `jkStartupCutscene`, after the level is loaded) and 13 that follow one (`s1l1ecs.san`,
`finale.san`). They are SMUSH files, "ANIM" version 2:

- 12 pictures a second (the header says so, and the sound's length fits), not 15. 640x350; only `jkmintro.san` is 640x300.
- Pictures in codec 48: whole ones (kinds 0 and 2) at a new scene, blocks of 8x8 (kind 3) after it. 380 KB for the largest,
  16 KB on average. Three quarters of all blocks do not move. `s5l2ocs.san` has three pictures in codec 1 too, each below one
  in codec 48 that covers it: not decoded, here and in libsmusher.
- Sound (IACT): 22050 Hz stereo, in pieces of 1024 frames: a length, one byte with a shift for each side, then a byte for each
  value, or 0x80 and the value in full. 2.2 seconds of it come with the first picture, so 1 to 2.2 seconds are always in hand.
- STOR keeps a picture, FTCH shows it again: `jkmintro.san`, `s1l1ecs.san`, `s2l2aecs.san`, `s4l2ocs.san`.
- TRES has the number of the subtitle, with each picture. These texts are not in `ui/cutStrings.uni` (that is Jedi Knight's)
  but in `misc/cogStrings.uni`: 25001 is COG_95001. All 148 are there. A text that begins with `|` shows also without
  "full subtitles" (aliens who speak their own language), as upstream.

#### What there is
- libsmusher has a fault, and the first version here had it too. In the blocks that are mixed from one or four colours
  (codes 0xFF and 0xFD) the points to the left are those beside rows 0, 2, 4 and 6. libsmusher takes rows 0, 2, 3 and 4.
  JKM.EXE of the GOG version (0x56b71d and 0x56b7ef: the pointer goes down two rows, three times) and ScummVM's codec48.cpp
  agree. The fault changes 6988 of the 11745 pictures, in all 23 films: specks of a wrong colour that stay and move along,
  up to 839 clearly wrong points in a picture (`s4l2ocs.san`, picture 245). JKM.EXE also confirms the rest: the table of
  motions, the change of buffers, the table of mixed colours. The films use no other flags.
- `port/jkp_san.c`: the decoder, from libsmusher's knowledge (MIT, named in the file). `port/jkp_reel.h`: what the player asks
  from a decoder, one structure for both. `port/jkp_reader.c`: reads the card in whole blocks; it was a part of `jkp_smk.c`.
  `jkp_smk.h` is gone.
- The next picture's chunk is read while the present one waits (`ahead`), 64 KB in a turn, because 380 KB take the card 40 ms.
  Smacker films read as before.
- A block that did not move costs nothing when both buffers have it, and the shown picture gets only the blocks that changed.
- 350 lines leave 34 for texts, which is two lines of the subtitle's font. So a subtitle lies as low as it can: up to two
  lines are below the picture, three (6 of the 148) begin over its lower edge, with a black outline. "Paused" is at the top
  of the picture. The rows under a text are kept and put back before the next picture is decoded. In all palettes of these
  films 255 is white and 0 is black, also while a film fades.
- Films of 300 lines are as before, also `jkmintro.san`.
- Only Esc and Enter end a film (on a controller B, Back, A and Start, which are these keys in menus). The handler still had the left mouse button and Ctrl in it; no event got there.
- A new player of Mysteries of the Sith gets `jkmintro.san` in the list of films he has seen. It was `01-02a.smk`, which that
  game does not have.
- The original has no "Cutscenes" button in its main menu (`jkGUIMain.c`, `Main_bDevMode`). The page behind it works, tried
  with all 23 films; its names are the developers' ("4 - s1l2e"). To show it: element 4 visible.

#### Checked on the PC
| Check | Result |
| --- | --- |
| All 23 films against libsmusher with its fault corrected (rows 3 and 4 made 4 and 6 in `codec48.c`): picture, palette, subtitle number, sound | 11745 pictures and all sound identical, also with a wider picture buffer |
| All 25 Smacker films, decoder before and after | 29493 pictures and their sound identical; player's shots and WAV of two films too |
| Sound of `jkmintro.san` after the mixer, 23 s | identical |
| 2190 damaged or cut copies of seven films, address and undefined-behaviour sanitizer | they end or are refused; no bad access, no memory lost |
| Each piece of the decoder's memory refused in turn | the film is skipped, or plays without STOR; nothing lost |
| All 9 films that open a level, each started by its own level | they open, Esc goes to the level; sound of `s1l1ocs.san` equals the file's, no sound of the level in it |
| Memory while a film plays over its level (32-bit PC) | 15.7 to 19.2 MB; Jedi Knight's level 9 needs 20.4 MB while it loads |
| The game with both sanitizers: three films with pause, subtitles and skip | no message |
| `s2l2aecs.san` against the real clock | 10.835 s (10.833 wanted), none late |
| Pause, Esc, Enter, power button in a film, missing film, cut film, film - level - film - Force page - film - level | right |
| test_menus.sh, check_input.py, b01, b03, b09 | as before: 63 right; 5cf17bd0, 96c4a98a, 57529bfc |

Not tried on a badge.

#### Cost (the badge's compiler, in the simulator of tanmatsu-gta, tools/rvsim; not measured on the badge)
| Film | Instructions for a picture | L2 misses | Most, after the first picture |
| --- | --- | --- | --- |
| 25a.smk, 46a.smk | 1.20, 1.08 million | 3846, 3538 | 1.9 million, 8295 |
| s1l1ocs.san | 0.29 | 2396 | 1.0 million, 22719 |
| s1l3ocs.san (most instructions) | 0.69 | 6353 | 1.2 million, 22677 |
| s2l4ecs.san (most misses) | 0.58 | 8647 | 1.6 million, 22199 |

25a.smk took 6.5 ms on the badge, with its reading. With the same ratio a .san takes 2 to 5 ms, and 15 to 20 at a new scene,
of the 83 ms that a picture has.

PSRAM during a film: 1.5 MB (sound ring 256 KB, file 630 KB, two pictures 440 KB, table of mixed colours 64 KB, texts 60 KB),
and 220 KB more in the four films with STOR. The films that open a level play while that level is in memory.

#### Lessons
- "The same as the reference" says nothing about faults of the reference. Compare with a second decoder, or with the
  original program, and look at pictures at full size: the specks were too small to see in a reduced picture.
- Read the file's own header before planning for a frame rate: 12, not 15.
- A decoder with two buffers: a block that did not move twice is already right in both. One flag for each block saves
  most of the memory traffic of a codec that copies everything.
- The badge's compiler makes byte loads of an unaligned 4-byte memcpy (`-mstrict-align` is its default). Motion vectors are
  mostly unaligned: read whole words and shift.
- Text over a film's picture must be taken off before the next picture, or the decoder keeps it. Compare a late picture of
  a run with and one without subtitles: they must be the same.

#### For the merge
- `main/main.c` does not compile since bcee39a: `jkp_missing_data` has a new argument. The badge build here was made with
  `false` in that place, not committed: the screens part has that file.
- `jkp_files.c`: one line, `.san` is a film as `.smk` is. Without it each look whether a film is there reads all of it.
- `patch_files.py`: two entries more for `World/jkPlayer.c`, the first film in the list.
- `sources.cmake`: `jkp_san.c jkp_reader.c`. `jkp_port.h`: a comment.

## Mysteries of the Sith: the menus and the choice of the game

Part "screens". To be merged into NOTES.md; the table is for the README.

### The choice at the start (port/jkp_choice.c)

- One program, two folders on the card: `/jediknight` and `/jediknight-mots`,
  each with `resource`, `episode`, `MUSIC` and its own `player`.
- `jkp_data_look()` looks at the three archives of each game. An archive is
  *missing*, *cut off* (the last entry of its table goes beyond the end of the
  file) or *there*. In all six GOG archives the last entry ends exactly at the
  end of the file. Damage in the middle is not seen here.
- Files of one game only: it starts with no question. Files of both: the
  choice. When one of the two is not whole, it is dark, its missing files are
  named, and it cannot be chosen. No whole game: the text screen names all six
  files and what is wrong with each.
- Missing films or music do not stop a game; one line says so.
- Keys: arrows or Tab, Enter or a space bar, Esc to the launcher. Mouse: point
  and click on a picture. Controller: d-pad or left stick, A or Start, B.
- The last choice is in `/jediknight/last-game.txt` and written only when it changes.
- The pictures and letters are the games' own: `bkmain.bm` and three fonts,
  read from the player's archives. Without them (a cut archive) there is an
  empty frame. Nothing of the games is in the repository. The picture is 800x480 in
  16 bits, in PSRAM, and everything is freed before the engine starts.
- `main/message.c` draws the text screen, without anything of the badge, so
  that a PC can draw it too. It breaks long lines: 58 letters fit.

- A read that fails once is tried again, for the check as well as for the
  pictures, as in the engine's own reader. If one game's pictures stay
  unreadable, the texts take the other game's letters.
- The badge starts USB 3 seconds after the app, so a mouse or controller works
  in the choice only after that. The keyboard works at once.
- About 1.2 MB are read for the two pictures and the letters. With the card
  model of NOTES.md, and 2 KB for each command, that is about half a second.
  **Not measured on the badge.**

On the PC:

    build/host/jediknight choose <card folder> "right shot:name enter" [script] [level]
    tools/host/test_choice.sh <Jedi Knight's data> <MotS data> <folder for pictures>
    cmake -G Ninja -S tools/host -B build/hostmsg -DMESSAGE=ON && cmake --build build/hostmsg --target message

### The badge's start

- The log, `autorun.txt`, the profile and the pictures of a test belong to the
  app: `jkp_app_file()`. That is `/sd/jediknight`, or `/sd/jediknight-mots`
  when only that folder exists.
- `set game mots` at the start of a line in `autorun.txt` chooses the game;
  the default is Jedi Knight, or the only game that is whole. A script never
  sees the choice. Its players are in `player-test` of that game's folder.

### Faults found in the menus of MotS

- The steps to the side were turned round: the engine negates this axis in
  MotS, so its keys need the other flag. Tested by position with A, D and the stick.
- The main menu showed upstream's version text; it is gone, and the gap of
  the multiplayer button is closed.
- The sound page had a line about the sounds that MotS took away.
- The names of weapons ran into the keys in the list of controls: that column is wider now.
- Items 43 and 52 to 57 had no name in the message when they are chosen.
- No fault, as in the original: MotS has no button for the films (upstream
  shows it only in developer mode; the titles are the makers' own names), and
  in a level the powers can only be looked at.
- Farsight takes all controls. It ends with Activate, with its own key held for
  more than one picture, or by itself after some seconds. `tap` in a script is
  one picture, which is too short to end it.

### Keys in Mysteries of the Sith

All keys of Jedi Knight stay the same, except that the numbers choose this
game's weapons. The same number again takes the other weapon of a pair.

| Key | Weapon | Key | Weapon |
|---|---|---|---|
| 1 | Lightsaber / fists | 6 | Repeater |
| 2 | Bryar / BlasTech pistol | 7 | Rail / seeking detonator |
| 3 | Stormtrooper rifle / with scope | 8 | Automatic / manual sequencer |
| 4 | Thermal / flash detonator | 9 | Concussion rifle |
| 5 | Bowcaster | 0 | Carbonite gun |

| Key | Force power | Key | Force power |
|---|---|---|---|
| F5 | Jump | K | Grip |
| F6 | Speed | \ | Destruction |
| Fn + F1 (F7) | Seeing | Fn + Right (End) | Deadly sight |
| Fn + F2 (F8) | Pull | / | Farsight |
| H | Healing | N | Projection |
| M | Persuasion | J | Saber throw |
| B | Blinding | P | Push |
| , | Absorb | Fn + F6 (F12) | Chain lightning |
| . | Protection | Fn + Backspace (Delete) | What was chosen last |

F2 field light, F3 IR goggles, F4 bacta tank. V, F and G choose and use any
power, as in Jedi Knight. The right stick of a controller, pressed, is key 1.
No default key, as in Jedi Knight: Free Look (it is always on), Screenshot, Debug.

### Tests

- `tools/host/test_menus.sh` sees by `episode/JKM.goo` which game it has:
  `mots-menus-*.txt` and `mots-menus.log`. Use data without `resource/video`.
- `tools/host/check_input.py` does the same with `mots-input-*.txt`: each weapon
  key twice, each power, the steps to the side.
- The benchmarks need a fresh or unused player folder: after the menu test the
  same folder gave another checksum for b03 (a setting of the player changed).

### Second look (the check of this part)

Run on the PC, all right unless it says otherwise:

- All tests above again, for both games; b01, b03 and b09 have the same checksums.
- Each of the first 30 reads of the choice failing once: before, 16 of the 30 lost a picture, the title,
  the line with the keys or other text. Now none does.
- 120 pairs of small archives with damaged tables, pictures and letters, with the address and
  undefined-behaviour sanitizers: no message, no crash.
- A new player, quit, a new process: every key of the table still works, also the steps to the side.
- Removing the only player leads to "New Player"; the credits run to their end and go back to the menu.
- The stars screen with all four columns open: the arrows get to them. A column with "Choose 2" locks
  its other powers when two are taken; that is the game's rule.
- The power button in the choice leaves.
- The dark blue credits are the makers' colours, the same as in Jedi Knight.
- The names of the items are those of the game's own texts (COG_00043, COG_00052 to 57).
- Both badge builds link: `TEST=1` and `RELEASE=1`.
- Not looked at by anybody: the choice on a real panel, its time from a real card, the keys with Fn, USB in the choice.

## Mysteries of the Sith: playing all of it

What was done on branch m-play, on the PC (32-bit build). Nothing here ran on the badge; the badge build links.

### Run the tests

    tools/host/check_mots.py <data folder of MotS> [script ...]                                     about 6 s
    tools/host/check_mots.py --game build/host-asan/jediknight <data folder>                        about 20 s
    SHOTS=<folder> tools/host/check_mots.py ...                                                      keeps pictures and logs

16 scripts `tools/host/scripts/mots-*.txt`, 329 conditions: weapons, Force powers, items, scope, cannon, cameras, swimming, doors,
steps to the side, long messages, every actor of the 14 levels (105), all level ends to the credits (by a cheat, and by each level's own cog),
mines, the tour with memory and music, rooms in
view. The new script commands are in `port/jkp_play.c` (list at its top): give, arm, power, item, spawn, target, near, swim, still, room,
cog, say, seen, bins, view, count.

`test_menus.sh` needs a data folder without `resource/video` and with real files, not links: `cp --reflink=always` makes one that costs nothing.

### Faults that were found, all in MotS only

| What | Where it is corrected |
|---|---|
| Steps to the side went the wrong way: MotS turns this axis round | `jkp_binds.c` (the screens part has the same change: take theirs) |
| Scope, infrared goggles, Force seeing, pain and pick-ups had no colour: the engine writes the level's palette over its result | `affected()` in `jkp_platform.c` |
| Long spoken messages were cut at the right edge and at 127 characters | `jkp_message.c`, patch of `Main/jkDev.c` |
| The frame of the security camera's picture was half outside 320x200 | patch of `Main/jkHudCameraView.c` |
| A saved game in the seat of the E-WEB cannon: after loading, the cannon stood in the player's eyes | patch of `Dss/sithGamesave.c` (one more attachment is written, in the format as it is) |
| In halls of many small rooms the search for what is in view did not end: 183,652 openings for one picture in s1l4, 112,899 in s5l4 | `jkp_seen.c` |
| Saved games of up to 797 KB did not fit the 704 KB buffer | `jkp_files.c`: 896 KB in MotS |

**Colours in Jedi Knight.** Done in both games since f031bc7; before: the same fault is in Jedi Knight: no red flash when hit, no green picture with the infrared goggles. It was left as
it is, because the human knows and likes the game as it is. To have it there too: take `!jkp_config.mots ||` out of `affected()`. A decision for the human.

**What is in view** (`jkp_seen.c`). The engine enters a room again for every way that leads to it. The third walk from a room cannot change anything
when two walks before had frames at least as big and were not stopped by a room that is not on the way now. Those are left out.
Proof: 14,519 views in 26 levels of both games (100 rooms of each, 6 directions; fewer where a room ends the level or kills) have the same rooms in the same order with
the same frames, and the same picture checksums. Most openings for one picture: before 183,652, after 4,963 (s4l3) in that survey. The check looked at 150 rooms of each
MotS level again, with the head up and down and in the air: 11,364 views, the same rooms, frames and pictures, and higher counts: 12,927 (s5l3, before 15,382;
high above the big cave, only for a moment in a jump), 7,855 (s1l4), 5,085 (s4l3), 2,206 (s5l4, before 132,056). In mots-seen.txt 26,752, after 3,241.
More remembered walks for a room (KEEP 16 for 4) give 9,902 in the worst place and 4 to 17 % less on average for nearly four times the memory: not taken. Jedi Knight's most is 8,859
(15maw) and stays, as the short way is on in MotS only; `jkp_seen_on = 1` would bring 15maw to 4,491 with the same pictures.

### Memory (tour, PC)

MotS: most 19,729 KB, lost over the tour 572 KB (352 KB are the music's buffers, made once). Jedi Knight in the same build: 18,041 KB, lost 104.
Highest while loading and in play:

| Level | after load | most | reads | KB read |
|---|---|---|---|---|
| s1l1 | 16,330 | 17,774 | 888 | 19,100 |
| s1l2 | 16,769 | 18,089 | 887 | 18,670 |
| s1l3 | 15,463 | 17,364 | 839 | 18,088 |
| s1l4 | 15,309 | 16,664 | 782 | 16,699 |
| s2l1 | 17,808 | 19,487 | 838 | 20,131 |
| s2l2a | 17,343 | 18,709 | 950 | 21,675 |
| s2l2b | 18,084 | 19,668 | 929 | 21,426 |
| s2l4 | 16,876 | 18,376 | 853 | 19,515 |
| s4l1 | 15,965 | 17,584 | 859 | 19,671 |
| s4l2 | 15,749 | 16,963 | 838 | 16,294 |
| s4l3 | 17,330 | 19,026 | 822 | 19,510 |
| s5l2 | 14,279 | 18,290 | 682 | 16,171 |
| s5l3 | 14,951 | 16,332 | 710 | 16,135 |
| s5l4 | 16,954 | 18,474 | 786 | 18,369 |

"most" of a level includes the level before it, while both are partly there. The worst is s2l2b. On the badge Jedi Knight took about 2.8 MB more
than on the PC, so 22.5 to 23 MB of 28 is expected: about 5 MB free. That is an estimate, to be measured. The buffers of a film come on top.
`jkp_seen.c` takes 108 bytes for each room (at most about 120 KB, PSRAM).

Loading reads 1.1 times what Jedi Knight's biggest levels read (at most 21.7 MB against 19.3) in 1 to 5 opens, so perhaps 4 s on the badge (not measured)
where Jedi Knight's take 3.5.

### Values are the same as with upstream's readers

`cmake -DCHECK_PARSE=ON` compares every number that the port's fast readers return with upstream's: tour of MotS 4,326,473 lines, Jedi Knight 4,489,296,
no difference; this includes the scrambled text files. `test_parse`: the same.

### Music

Every level's `00_soundtrack.cog` gives start, end and loop; with the engine's rules the first tracks are 13 6 13 12 10 4 6 10 14 14 10 14 8 9.
Checked by mots-tour.txt. With 2-second tones as tracks: s1l3 plays 13 14, then 7 to 14 again and again (15 does not exist); s4l3 10 to 12, then
6 to 12; s2l2a 4 5 6; s5l3 only 8. MotS's tracks 12 to 14 have the names of Jedi Knight's, so the two games must not share a MUSIC folder.

### Speed

60 rooms of each level in 4 directions, on the PC, time without showing the picture: MotS's median is 0.30 to 0.77 ms, Jedi Knight's 0.28 to 0.60.
Triangles, lines and pixels are about the same. So 30 to 40 pictures a second are expected on the badge, not measured. s5l3 and s5l4 are the slowest.
The 0.87 ms for the scene in s4l1 came from a busy PC: the count of openings there is 140 in each picture, the time 0.04 ms.
Times on a PC that others use are worth little; compare the counts (COUNT and SEEN lines).

### Good to know

- s2l1 empties the pockets at its start: give things from picture 60 on.
- Pull, blinding, grip, push, deadly sight and chain lightning must be held (20 to 40 pictures) on a target.
- The cannon is left by taking another weapon, as in the original. In the scope, pressing both fire keys in the same picture changes the
  zoom twice: also the original.
- Leaving the page of the Force stars by keys: four times right, five times down is Ok.
- Bin 93 (weapons suppressed) is 1 in s5l2, s5l3 and s5l4; in s2l4 all weapons are gone until Mara finds them.

### What the check added

- `mots-goals.txt`: each level ends by its own cog (`cog NAME 27 -1 2` sends a message to the cog itself), with the voice, ship or camera that it waits for; the last
  level by taking the fists with key 1, which gives the credits. s1l2 ends where the player walks into sector 281: seen in a random run, in the script it is the cheat.
- Losing works too: in s1l3 three wrong shots of the cannon start the level again.
- `mots-mines.txt`: mines of the levels go off (tried in s2l2a, s2l2b, s4l1, s4l2, s5l2).
- By hand, with the sanitizer build and no report: every kind of thing to pick up in every level (183 of 188 were still there to take), doors and lifts with all keys (71 of 105 door, lift and
  switch cogs moved something; the other 34 were not looked into one by one, some of their names say locked or broken), death, load, save and a new level while in the scope, in the cannon's seat, in
  the security camera, with goggles and with Force powers, and random keys in all 14 levels (28 runs, more than 110,000 pictures).
- One crash found by that: the script's own `save` between two levels, where there is no player. The game's own saves are not called there. Corrected in `jkp_tour.c`.
- `jkp_seen.c` forgets its rooms also when a new level's first picture has the same number as the last one of the level before.
- The game's real tracks go on to the next one and start again (s1l1, s2l2a, s4l3, s5l3, 465 s each).
- Jedi Knight's whole tour gives the same picture checksum as before this branch (a225baff); it needs 2.4 MB less while loading, as its level texts are read in parts too.

### At the merge

- `jkp_binds.c`, `main/main.c`: take the versions of the screens part. `jkp_files.c`: the films part has the same line for .san.
- `sources.cmake`: jkp_play.c, jkp_message.c, jkp_seen.c are new. `patch_jk.py`: entries for sithRender.c, jkDev.c, jkHudCameraView.c, sithGamesave.c.
- After it: check_mots.py (mots-ends.txt goes through the films: more keys may be needed when they play), test_menus.sh, check_input.py, b01 b03 b09.
