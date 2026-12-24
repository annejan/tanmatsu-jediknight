# Sound, music and films

Files: `port/jkp_audio_mix.c` (mixer), `jkp_sound.c` (stdSound), `jkp_music.c`
(stdMci) with `stb_vorbis.c` (v1.25, public domain or MIT, unchanged),
`jkp_film.c` (in place of `Main/jkCutscene.c`), `jkp_smk.c` (Smacker decoder),
`jkp_sound_script.c` (test commands), `jkp_audio_tanmatsu.c` and
`tools/host/host_audio.c` (the machine side). libsmacker and libsmusher are no
longer compiled.

## How it works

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
  not shown. Esc, Enter, Ctrl or the left mouse button ends a film, space holds it.
  A silent part counts as heard. If the mixer takes nothing for half a second (no
  codec), the clock takes over; the film stood still before.
- Level 1 starts with the music's volume at 0 (`01_soundtrack.cog`): the
  cantina band plays in the level itself. That is not a fault.

## Measured on the PC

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

## Cost (badge's compiler, instructions counted in a simulator; not measured on the badge)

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

## Testing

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
