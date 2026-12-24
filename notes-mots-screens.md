# Mysteries of the Sith: the menus and the choice of the game

Part "screens". To be merged into NOTES.md; the table is for the README.

## The choice at the start (port/jkp_choice.c)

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

## The badge's start

- The log, `autorun.txt`, the profile and the pictures of a test belong to the
  app: `jkp_app_file()`. That is `/sd/jediknight`, or `/sd/jediknight-mots`
  when only that folder exists.
- `set game mots` at the start of a line in `autorun.txt` chooses the game;
  the default is Jedi Knight, or the only game that is whole. A script never
  sees the choice. Its players are in `player-test` of that game's folder.

## Faults found in the menus of MotS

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

## Keys in Mysteries of the Sith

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

## Tests

- `tools/host/test_menus.sh` sees by `episode/JKM.goo` which game it has:
  `mots-menus-*.txt` and `mots-menus.log`. Use data without `resource/video`.
- `tools/host/check_input.py` does the same with `mots-input-*.txt`: each weapon
  key twice, each power, the steps to the side.
- The benchmarks need a fresh or unused player folder: after the menu test the
  same folder gave another checksum for b03 (a setting of the player changed).

## Second look (the check of this part)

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
