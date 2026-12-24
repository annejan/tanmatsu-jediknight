# NOTES: Jedi Knight (OpenJKDF2) on the Tanmatsu

## The human's answers
- 2026-12-24, in the Dark Forces session: "what is chance of DF2". Told: about 80 % for a playable port, a smooth one
  50/50, 15 to 25 pictures a second expected; start with a small test. "let's go".

## Decisions
- First a speed test, nothing more: a PC build without a window that draws the first level with the engine's own
  software renderer, then the same level on the badge with the time of each part. After that the human decides.
- Engine: OpenJKDF2 11bc28af (2026-12-20), an unchanged submodule. Its Dreamcast settings (single-precision floats
  everywhere, small limits), with the software renderer switched on.
- Data: GOG Jedi Knight 1.01, from the human's own installer: `Episode/*.GOB`, `Resource/*.gob`. Never in the repository.

## The badge
- Shared through the tanmatsu MCP server. Own folders: `/sd/jediknight`, `/sd/apps/com.annejan.jediknight`.

## Open for the human
- The engine is a function-by-function reconstruction of JK.EXE, under a licence of its own that allows free use. A
  release in the app repository is a separate question. No push yet: nobody asked for one.

## Builds
| Build | What | Result |
|---|---|---|
| PC 1 | Engine with the software renderer, no window, 320x200 | First level starts in 0.1 s and draws right: room, enemy, status displays. 1.2 ms a picture on the PC, 90 % of it filling pixels; 90,000 pixels tested for a picture of 64,000 |

## Lessons for the skill
