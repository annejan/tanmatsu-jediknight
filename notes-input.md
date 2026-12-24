# Input

## Controls (for the README)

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

## How it works

- `jkp_event_next()` is the only door. On the badge it is `jkp_keys.c` (keyboard task and queue), `jkp_usb.c` (mouse, controller:
  what changed since the last look, also a button that went down and up between two looks) and then the test script; on the PC only the script (`jkp_script.c`).
- `jkp_input.c` takes the events and has the engine's `stdControl_*` functions. A key changes at most once in a picture; what came
  faster waits, so a tap shorter than a picture counts. `stdControl_Flush()` and a change of activation block what is held until it
  is released. The end of a death and the opening and closing of the chat line do the same.
- `jkp_binds.c` has the defaults. The engine makes real bindings of them. There is no fixed translation but Start and Esc (menu).
  The outer space bars are DIK_NOCONVERT and DIK_CONVERT, with their names in the list of keys.
- The machine sends no JKP_EV_CHAR. `jkp_input.c` makes characters of keys, with Shift, for a US keyboard.

## Tests

`python3 tools/host/check_input.py <data folder>` plays `tools/host/scripts/input-*.txt` and compares the player's position, view,
weapon, energy, health, item and menu state before and after each action (63 comparisons). New script commands are in the head of
`jkp_script.c`: down, up, tap, hit, text, char, mouse, wheel, axis, hurt, player, binds, leave.

`jkp_keys.c` and `jkp_usb.c` were also run on the PC with stand-ins for FreeRTOS, the BSP and tpk_badge_hid: Fn let go before its
key, a key's own repeat, a full queue (everything is let go), clicks between two looks, unplugging with a button held.
Nothing of this part has run on a badge yet.

## Checksums of the benchmarks

| | before | now |
| --- | --- | --- |
| b01 | faf19c92 | 5cf17bd0 |
| b03 | d15c087e | 96c4a98a |
| b09 | 04730ae4 | 57529bfc |

Only pictures 101 to 121 differ: the scripts hold "left" there, and a key now turns at another speed (`jkp_key_as_axis`). Upstream
returns 1.5 for a held key, 300 degrees a second; the original game's formula gives 1, which is 200. The first quarter of a second
starts at half of that, so that a tap turns 3 degrees and not 15. With `return 1.5f` there the old checksums come back.

## Lessons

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

## Builds

| Build | Size |
| --- | --- |
| before (7ae8201), TEST=1 | 0x1307e0 |
| with input, USB host and HID, TEST=1 | 0x1429a0 (60% of 0x320000 free) |

## Merging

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
