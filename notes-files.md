# Notes of the part "files": settings, saved games, load time, memory

## What there is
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

## Tests on the PC
- `tools/host/scripts/tour.txt`: all 28 single player entries of JK1 and the first again, in one process: load, walk,
  look, shoot, save, load, now and then die or load a save of another level. Ends with `TOUR END: 0 problems`. On the
  badge it can run as it is; each level logs its load time, reads and memory.
- `build/host` target `test_parse`: made-up numbers against the C library. 30 million were the same (5 million now, for speed).
- `-DCHECK_PARSE=ON`: each number of the game's own files against the C library; over the whole tour no difference.
- `-DSANITIZE=ON`: the tour gives no message of the address or undefined-behaviour sanitizer.
- Saves cut off at 5 places, and one flipped bit at 9: "This saved game is damaged.", the game goes on. Only a flip in the
  checksum of the header is let through by a load: the save itself is good (the list of saves does refuse it).
- `ulimit -f 200` with SIGXFSZ ignored: "The game could not be saved. Is the SD card full?", the old save is unchanged.
- `tools/host/fat.c` (preloaded): a card like FAT, with faults. The power cut before each of the 83 changes that a first
  start with two saves makes (44 of them tried): the next start loads the save each time, no `.new` file is left.
  Full card, failing sync, reads that fail once (tried again) or stay failing (named): all with a message.
- 45 made-up damages of a save, a `.plr` and a cvars file with the address sanitizer: no message of it, no crash.
- The keys F9 and F10 (quick save and quick load) work.
- Archives that are missing, empty, cut off, or noise are named; names in another case and a Mac's `._` files are fine.
- b01, b03 and b09: 122 pictures and the same checksums as before (faf19c92, d15c087e, 04730ae4).

## Measured on the PC, estimated for the badge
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

## Builds
| Build | Result |
|---|---|
| Badge, compile and link, `make build TEST=1` | exit 0, application.bin 0x135bd0 bytes, 61 % of the partition free. Not run on a badge |
| The same after the check | exit 0, 0x135e50 bytes, 61 % free. Not run on a badge |

## Lessons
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

## For the merge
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
