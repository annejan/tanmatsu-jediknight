# Star Wars Jedi Knight: Dark Forces II for Tanmatsu

[OpenJKDF2](https://github.com/shinyquagsire23/OpenJKDF2), the reimplementation
of the engine of Jedi Knight: Dark Forces II (LucasArts, 1997), on the
[Tanmatsu](https://tanmatsu.cloud) badge (ESP32-P4, 800x480, no GPU). Its
expansion, Mysteries of the Sith (1998), is in the same app.

**Status:** playable, both games. Films, sound, music, menus, saving and
loading, keyboard, mouse and game controller were tested by hand on the badge.
A script has run through all levels of both games on the badge, with a save and
a load in each, without a crash. Nobody has played either campaign by hand yet.
The picture is 24 to 41 times a second in the scene that was measured.

Install it from the app store on the badge, or from the
[releases](https://github.com/annejan/tanmatsu-jediknight/releases).

You need your own copy of the game. The app and this repository contain no
game data.

## Game data

Copy these folders from an installed or extracted copy of the game
(`innoextract` opens the GOG installers) to the SD card. One of the two games
is enough.

| Folder on the card | For Jedi Knight: `jediknight` | For Mysteries of the Sith: `jediknight-mots` |
|---|---|---|
| `episode` | `JK1.gob` | `JKM.goo` |
| `resource` | `Res1hi.gob`, `Res2.gob` | `JKMRES.GOO`, `JKMsndLO.goo` |
| `resource/video` | the films, `.smk` | the films, `.san` |
| `MUSIC` | `Track12.ogg` and so on | `Track02.ogg` and so on |

Together 730 MB and 410 MB. The games also run without films and music. Tested
with the files of GOG. When a file is missing or cut off, the app says which
one. With both games on the card it asks which one to play. Players, saved
games and settings go into `player` in the game's folder. Saved games of the
PC game do not work here.

## Keys

| Action | Badge keyboard | USB mouse | USB controller |
|---|---|---|---|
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
| Previous, next Force power | V, G | | Left, right on the pad |
| Use the Force power | F | | X |
| Previous, next item | Y, I | | Down, up on the pad |
| Use the item | U | | X |
| Field light, goggles, bacta tank | F2, F3, F4 | | |
| Map; larger, smaller | Tab; = and - | | Back |
| Camera | F1 | | |
| Quick save, quick load | Fn + F3, Fn + F4 | | |
| Menu | Esc | | Start |
| Volume | Volume keys | | |
| Leave the game | Power button (twice: at once). It does not save | | |

In the menus: arrow keys, Enter and Esc, the mouse, or the controller. The keys
can be changed in Setup, Controls.

**The picture** is a choice in Setup, Display, also during play: *wide* sees
more to the left and right, *stretched* fills the panel and is faster,
*original* is 4:3.

## What is different from OpenJKDF2 on a PC

- The software renderer, 400x200 or 320x200.
- No multiplayer and no mods.

## Build

```
git clone --recursive https://github.com/annejan/tanmatsu-jediknight
make build DEVICE=tanmatsu
make badgelink                 # once: gets the upload tool
make install DEVICE=tanmatsu   # over badgelink, with the launcher running
```

ESP-IDF v6.0.2. `RELEASE=1` builds without log and console. The engine is an
unchanged submodule; `components/jk/patch_*.py` change a copy of it at
configure time and stop when an update does not fit. `tools/host` builds the
same files for a PC and runs scripts of keys. `NOTES.md` has the decisions,
tests and measurements.

## Licence

The engine is under OpenJKDF2's own permissive licence, the port under MIT and
GPL-2.0-or-later. `LICENSE` lists the parts.

Star Wars, Jedi Knight and Dark Forces are trademarks of Lucasfilm Ltd. This
port is not made, endorsed or supported by Lucasfilm, Disney or the OpenJKDF2
contributors.
