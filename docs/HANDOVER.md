# Hand-over notes

Dead to Rights: Retribution, disc for USA and Europe (En, Fr, Es, It), title ID 4E4D07F5, media ID 5ECF6978. Since 0.3.0 the
port is built on Xbox 360 XEX Recomp (`sdk/`, see `sdk/MODIFIED.md`). The notes of the older base are in
`docs/HANDOVER.md` of tag v0.2.1; its addresses are the same, because the disc's program is.

## Parts
- `DTRRetribution.exe`: runtime, hooks and menus, no game code. `DTRRetribution.dll`: the game's code, made on the player's
  PC at the first start from `default.xex` by `compiler\`. The .dll has to be newer than the .exe and carry its stamp, or it is
  made again. A title update makes it again too.
- `src/game`: hooks into the game. `src/dtr`: options, input, prompts, picture, F1 menu. `launcher/`: launcher and Setup.
- The head of each file in `src/game` says how it works and where the values are.

| File | What it does |
|---|---|
| dtr_world.cpp | the world at 30 steps a second; camera cuts |
| dtr_fps.cpp | frame rate; things that turn by a set angle a picture (sub_82605950, police lights) |
| dtr_camera.cpp | mouse 1:1, field of view, aiming view, ultrawide cameras |
| dtr_cheats.cpp, dtr_effects.cpp, dtr_words.cpp, dtr_movies.cpp, dtr_dlc.cpp | as their names say |
| dtr_tests.cpp | scripted tests |

## The world at 30, with pictures in between
- On a step, every draw's float constants are stored. Each picture shows a mix of the step before and the newest one
  (`between::at`), so it is up to 1/30 s behind. Without a match a draw uses the newest step's constants.
- Draws are matched by shaders, primitive, count, start and vertex address. Objects with a place in the world go through
  `BlendPlaced` (`sdk/runtime/gpu/threaded.cpp`): closest by place and turn. Only view, place and bones are mixed. Light
  values always come from the newest step: the game picks lights and shadows anew for every object at each step, in any order,
  and mixing them made shadows flicker.
- Pieces of one round room share a middle and differ only in their turn, so the turn has to be compared as well.
- `cut` turns mixing off for a whole step (camera cuts, and the first step after one, which still has the old shot's lights).
- Motion blur: pixel shader 0x6d07048b0eaacd49, matrix in c5 to c8, scaled by picture time * 30 towards "no movement", which
  is worked out from the matrix itself.
- 8306CF3C / 8309FEFC is the frame's seconds, not frames a second. The code for even steps in dtr_fps.cpp takes it for a
  rate, so it never worked, in 0.2.1 either.

## Prompts
`NoteDevice` in `src/dtr/input.cpp`: the shown device changes only after it has been left alone for half a second. With both
in use, each read used to set one and then the other.

## Building
- With the extracted disc in `assets`: `cmake --preset release -DGAME_XEX=default.xex` and the compiler options from the
  README, then `cmake --build out/build/release`. This also builds the .dll.
- Without the game (GitHub): `-DXEX_TABLES=<repository>/config/tables`. Those lists hold function addresses only.
  **After a new hook or a change to `sdk/`**, build with the game and run `python tools/tables.py update
  generated/game`, or GitHub's build no longer fits. `tables.py check` compares them.
- `tools/check_setup.py out/build/release` lists what is in Setup, and fails if a licence is missing or something of the game is in it.
- GitHub puts Setup into the draft release of the version in `VERSION`, never into a published one. `VERSION` and
  `src/dtr/version.h` have to agree.

## Updating and going back
- 0.2.1 updates by checking out the newest release's tag and running its `tools/build.py`. That one downloads
  `DTRSetup.exe` of the release and runs it with `--prepare`. So every release needs that file from its first minute.
- On anything but Windows `tools/build.py` switches the source back to v0.2.1 and builds that; `tools/setup_linux.py` is
  fixed to v0.2.1. ZoneLauncher reads some of its lines: keep "Set up and build ... on Linux", `--dir` and `repo = `.
- Help > Go back to version 0.2.1 uses the kept copy (`old-0.2.1`, `old-0.2.1-tu1`), or downloads 0.2.1's Setup, checks its
  SHA-256 and builds it again. Going back by rebuild was tested with the title update, which came along.

## Switches for tests
`DTR_OLD_WORLD=1` (world at the picture's rate), `DTRX_NO_BETWEEN=1` (30 without pictures in between), `DTRX_OLD_MIX=1`,
`DTRX_OLD_CUTS=1`, `DTRX_OLD_SLOW=1`, `DTRX_NO_LATE=1`, `DTR_OLD_TURNING=1`, `DTR_CHAPTER=n`, `DTRX_PRESS`, `DTRX_FRAMES=1`,
`DTRX_WHERE=1`, `DTRX_VOLUME=n`, `DTR_SETUP_EXE=<file>` (an update with a Setup that is on the PC already).

## Not checked
Anything past the early part of chapter 1 by a person; bosses; long play; other graphics cards than an RTX 4090; real
ultrawide; handhelds; Proton; an update of an install without the title update. The compiler crashes now and then while the
first start prepares the game (cause not found); it is tried again by itself.
