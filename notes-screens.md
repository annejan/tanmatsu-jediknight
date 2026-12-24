# Menus and screens (branch w-screens)

## What there is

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

## Lessons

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

## Tests on the PC

    tools/host/test_menus.sh <data folder> <folder for pictures>

Goes through `scripts/menus-*.txt` and compares with `scripts/menus.log`;
5 seconds. `JKP_MENUS=1` writes each menu picture, with a slow clock so that
the loading screens show all their steps.

## Results

- b01, b03, b09: 122 pictures, faf19c92, d15c087e, 04730ae4: as before.
- Badge build, TEST=1: links, 0x132f10 bytes, 62% free. Not run on a badge.

## For the merge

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
