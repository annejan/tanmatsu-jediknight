# Mysteries of the Sith: playing all of it

What was done on branch m-play, on the PC (32-bit build). Nothing here ran on the badge; the badge build links.

## Run the tests

    tools/host/check_mots.py <data folder of MotS> [script ...]                                     about 6 s
    tools/host/check_mots.py --game build/host-asan/jediknight <data folder>                        about 20 s
    SHOTS=<folder> tools/host/check_mots.py ...                                                      keeps pictures and logs

16 scripts `tools/host/scripts/mots-*.txt`, 329 conditions: weapons, Force powers, items, scope, cannon, cameras, swimming, doors,
steps to the side, long messages, every actor of the 14 levels (105), all level ends to the credits (by a cheat, and by each level's own cog),
mines, the tour with memory and music, rooms in
view. The new script commands are in `port/jkp_play.c` (list at its top): give, arm, power, item, spawn, target, near, swim, still, room,
cog, say, seen, bins, view, count.

`test_menus.sh` needs a data folder without `resource/video` and with real files, not links: `cp --reflink=always` makes one that costs nothing.

## Faults that were found, all in MotS only

| What | Where it is corrected |
|---|---|
| Steps to the side went the wrong way: MotS turns this axis round | `jkp_binds.c` (the screens part has the same change: take theirs) |
| Scope, infrared goggles, Force seeing, pain and pick-ups had no colour: the engine writes the level's palette over its result | `affected()` in `jkp_platform.c` |
| Long spoken messages were cut at the right edge and at 127 characters | `jkp_message.c`, patch of `Main/jkDev.c` |
| The frame of the security camera's picture was half outside 320x200 | patch of `Main/jkHudCameraView.c` |
| A saved game in the seat of the E-WEB cannon: after loading, the cannon stood in the player's eyes | patch of `Dss/sithGamesave.c` (one more attachment is written, in the format as it is) |
| In halls of many small rooms the search for what is in view did not end: 183,652 openings for one picture in s1l4, 112,899 in s5l4 | `jkp_seen.c` |
| Saved games of up to 797 KB did not fit the 704 KB buffer | `jkp_files.c`: 896 KB in MotS |

**Colours in Jedi Knight.** The same fault is in Jedi Knight: no red flash when hit, no green picture with the infrared goggles. It was left as
it is, because the human knows and likes the game as it is. To have it there too: take `!jkp_config.mots ||` out of `affected()`. A decision for the human.

**What is in view** (`jkp_seen.c`). The engine enters a room again for every way that leads to it. The third walk from a room cannot change anything
when two walks before had frames at least as big and were not stopped by a room that is not on the way now. Those are left out.
Proof: 14,519 views in 26 levels of both games (100 rooms of each, 6 directions; fewer where a room ends the level or kills) have the same rooms in the same order with
the same frames, and the same picture checksums. Most openings for one picture: before 183,652, after 4,963 (s4l3) in that survey. The check looked at 150 rooms of each
MotS level again, with the head up and down and in the air: 11,364 views, the same rooms, frames and pictures, and higher counts: 12,927 (s5l3, before 15,382;
high above the big cave, only for a moment in a jump), 7,855 (s1l4), 5,085 (s4l3), 2,206 (s5l4, before 132,056). In mots-seen.txt 26,752, after 3,241.
More remembered walks for a room (KEEP 16 for 4) give 9,902 in the worst place and 4 to 17 % less on average for nearly four times the memory: not taken. Jedi Knight's most is 8,859
(15maw) and stays, as the short way is on in MotS only; `jkp_seen_on = 1` would bring 15maw to 4,491 with the same pictures.

## Memory (tour, PC)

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

## Values are the same as with upstream's readers

`cmake -DCHECK_PARSE=ON` compares every number that the port's fast readers return with upstream's: tour of MotS 4,326,473 lines, Jedi Knight 4,489,296,
no difference; this includes the scrambled text files. `test_parse`: the same.

## Music

Every level's `00_soundtrack.cog` gives start, end and loop; with the engine's rules the first tracks are 13 6 13 12 10 4 6 10 14 14 10 14 8 9.
Checked by mots-tour.txt. With 2-second tones as tracks: s1l3 plays 13 14, then 7 to 14 again and again (15 does not exist); s4l3 10 to 12, then
6 to 12; s2l2a 4 5 6; s5l3 only 8. MotS's tracks 12 to 14 have the names of Jedi Knight's, so the two games must not share a MUSIC folder.

## Speed

60 rooms of each level in 4 directions, on the PC, time without showing the picture: MotS's median is 0.30 to 0.77 ms, Jedi Knight's 0.28 to 0.60.
Triangles, lines and pixels are about the same. So 30 to 40 pictures a second are expected on the badge, not measured. s5l3 and s5l4 are the slowest.
The 0.87 ms for the scene in s4l1 came from a busy PC: the count of openings there is 140 in each picture, the time 0.04 ms.
Times on a PC that others use are worth little; compare the counts (COUNT and SEEN lines).

## Good to know

- s2l1 empties the pockets at its start: give things from picture 60 on.
- Pull, blinding, grip, push, deadly sight and chain lightning must be held (20 to 40 pictures) on a target.
- The cannon is left by taking another weapon, as in the original. In the scope, pressing both fire keys in the same picture changes the
  zoom twice: also the original.
- Leaving the page of the Force stars by keys: four times right, five times down is Ok.
- Bin 93 (weapons suppressed) is 1 in s5l2, s5l3 and s5l4; in s2l4 all weapons are gone until Mara finds them.

## What the check added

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

## At the merge

- `jkp_binds.c`, `main/main.c`: take the versions of the screens part. `jkp_files.c`: the films part has the same line for .san.
- `sources.cmake`: jkp_play.c, jkp_message.c, jkp_seen.c are new. `patch_jk.py`: entries for sithRender.c, jkDev.c, jkHudCameraView.c, sithGamesave.c.
- After it: check_mots.py (mots-ends.txt goes through the films: more keys may be needed when they play), test_menus.sh, check_input.py, b01 b03 b09.
