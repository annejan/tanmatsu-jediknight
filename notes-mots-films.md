## Films of Mysteries of the Sith (branch m-films)

### The files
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

### What there is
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

### Checked on the PC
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

### Cost (the badge's compiler, in the simulator of tanmatsu-gta, tools/rvsim; not measured on the badge)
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

### Lessons
- "The same as the reference" says nothing about faults of the reference. Compare with a second decoder, or with the
  original program, and look at pictures at full size: the specks were too small to see in a reduced picture.
- Read the file's own header before planning for a frame rate: 12, not 15.
- A decoder with two buffers: a block that did not move twice is already right in both. One flag for each block saves
  most of the memory traffic of a codec that copies everything.
- The badge's compiler makes byte loads of an unaligned 4-byte memcpy (`-mstrict-align` is its default). Motion vectors are
  mostly unaligned: read whole words and shift.
- Text over a film's picture must be taken off before the next picture, or the decoder keeps it. Compare a late picture of
  a run with and one without subtitles: they must be the same.

### For the merge
- `main/main.c` does not compile since bcee39a: `jkp_missing_data` has a new argument. The badge build here was made with
  `false` in that place, not committed: the screens part has that file.
- `jkp_files.c`: one line, `.san` is a film as `.smk` is. Without it each look whether a film is there reads all of it.
- `patch_files.py`: two entries more for `World/jkPlayer.c`, the first film in the list.
- `sources.cmake`: `jkp_san.c jkp_reader.c`. `jkp_port.h`: a comment.
