<p align="center"><img src="docs/banner.jpg" alt="Dead to Rights: Retribution Recompiled, native PC port" width="100%"></p>

<h1 align="center">Dead to Rights: Retribution Recompiled</h1>

<p align="center">A native Windows port of <b>Dead to Rights: Retribution</b> (Xbox 360), built from your own disc.</p>

<p align="center">
  <a href="https://github.com/zonehammer/DeadToRightsR-Recomp/releases/latest"><img src="https://img.shields.io/github/v/release/zonehammer/DeadToRightsR-Recomp?label=release&color=b3121d" alt="Latest release"></a>
  <a href="https://github.com/zonehammer/DeadToRightsR-Recomp/actions/workflows/windows.yml"><img src="https://img.shields.io/github/actions/workflow/status/zonehammer/DeadToRightsR-Recomp/windows.yml?branch=main&label=build" alt="Build status"></a>
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-3c3c40" alt="Windows 10 and 11">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-8a929c" alt="MIT licence"></a>
</p>

<p align="center">
  <a href="https://github.com/zonehammer/DeadToRightsR-Recomp/releases/latest"><b>Download</b></a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#features">Features</a> ·
  <a href="#installing-windows-1011-64-bit">Installing</a> ·
  <a href="https://github.com/zonehammer/DeadToRightsR-Recomp/issues">Report a problem</a>
</p>

> [!WARNING]
> **Please read first:** this is a very early test build, so expect bugs, rough edges and things that don't work yet.
>
> This recomp, like the others in the series, is made by one person. It's shared as it is, for anyone who'd like to try
> it, and there are no promises about what gets fixed or added, or when.
>
> Clear bug reports are welcome, but the direction of the project is already decided, so please don't send demands or
> criticism of how it's being done. If it isn't for you yet, that's completely fine. Thanks for understanding, and have fun.

> [!IMPORTANT]
> **This repository contains no game data.** You need your own copy of Dead to Rights: Retribution
> for Xbox 360. Setup copies your disc's files, and the first start prepares the game from them on your PC.

## Screenshots

The launcher:

| | |
|:---:|:---:|
| <img src="docs/screenshots/launcher-general.jpg" alt="Launcher, General page"> | <img src="docs/screenshots/launcher-display.jpg" alt="Launcher, Display page"> |
| <img src="docs/screenshots/launcher-graphics.jpg" alt="Launcher, Graphics page"> | <img src="docs/screenshots/launcher-effects.jpg" alt="Launcher, Effects page"> |
| <img src="docs/screenshots/launcher-performance.jpg" alt="Launcher, Performance page"> | <img src="docs/screenshots/launcher-help.jpg" alt="Launcher, Help page with Go back to version 0.2.1"> |

The F1 menu over the running game, and the game itself (taken in earlier versions):

| | |
|:---:|:---:|
| <img src="docs/screenshots/f1-menu.jpg" alt="The F1 menu over the game"> | <img src="docs/screenshots/gameplay.jpg" alt="Jack at the station by the 87th Precinct"> |
| <img src="docs/screenshots/prompts.jpg" alt="Keyboard prompts in the game's own style"> | <img src="docs/screenshots/chapter.jpg" alt="Jack in disguise at the GAC base"> |

The GAC Pack's missions, with your own DLC and title update:

| | |
|:---:|:---:|
| <img src="docs/screenshots/dlc-87th-precinct.jpg" alt="Assault on the 87th Precinct, its title card"> | <img src="docs/screenshots/dlc-riot-control.jpg" alt="Riot Control"> |

At 21:9:

<img src="docs/screenshots/ultrawide.jpg" alt="The game at 21:9">

## Features

| | |
|---|---|
| **Frame rate** | 60 by default; 30 (the game's own), 40, 120 and up to your monitor's rate. The game's world keeps its original 30 steps a second, with blended pictures in between |
| **Renderer** | Direct3D 12, Vulkan or Direct3D 11, or picked for you |
| **Resolution** | 720p, 1440p or 4K |
| **Ultrawide** | 21:9 and 32:9 with a wider view and nothing stretched, fitted to your screen or window, or chosen by hand (with bars on a 16:9 screen). The HUD and menus keep their shape in the middle. Story scenes are wide too, or stay 16:9 if you prefer |
| **Field of view** | 60 to 110 degrees (the game's own is 65), changes straight away; cutscenes keep their framing. How much you see while aiming has a slider of its own |
| **V-Sync and pacing** | Each frame is shown for the same number of screen refreshes when the frame rate divides evenly into your monitor's |
| **Handheld preset** | One button: 720p with upscaling at an even 40 FPS |
| **Mouse aim** | The mouse turns the view directly for Jack and Shadow, not through a pretend stick; play with WASD or your own key bindings. The left button strikes, and shoots while you hold aim |
| **Button prompts** | A B X Y, PlayStation or keyboard / mouse, drawn in the style of the game's own; they follow what you are using, or you pick |
| **Game effects** | Strength of the game's glow, motion blur, distance blur, colour effects and camera shake, from none to as designed |
| **Picture** | FXAA and SMAA, AMD FSR and CAS, NVIDIA NIS, 16x texture filtering, brightness, contrast, gamma, colour and screen filters |
| **Controls** | Controllers with adjustable stick dead zones, vibration, and a controller test |
| **Cheats** | God mode, one-hit kills, endless ammo and endless focus, all off unless you turn them on |
| **Launcher and F1 menu** | In the game's own style, with the game's own lettering read from your disc; both work with a controller (Back + Start opens the F1 menu) |
| **Saves** | Backed up when you start the game, and brought along from version 0.2.1 |
| **Going back** | The launcher's Help page takes you back to version 0.2.1 |
| **DLC** | The GAC Pack, from your own files: GAC Armor Jack, Noir Mode, Stealth Shadow, Action Mode and, with Title Update #1, the missions Assault on the 87th Precinct and Riot Control ([how to add it](#adding-the-gac-pack-and-the-title-update)) |
| **Languages** | English, French, Spanish and Italian (what the disc has) |

## Status

**Version 0.3.0, a very early build on a new base.** Only the early part of chapter 1 has been played by a person on a
build like this one.

Not tested yet: the rest of the game and the bosses, the DLC missions to their end, long sessions, other graphics cards
than the one it was made on (an RTX 4090), a real ultrawide monitor and handheld PCs.

Known: the frame rate can drop in busy fights (from 240 to about 136 to 180 FPS at 4K on that card).

**Linux and Steam Deck:** please stay on version 0.2.1, which `tools/setup_linux.py` still installs. Version 0.3.0 is for
Windows, and running it through Proton hasn't been tried.

Only the European / US disc with English, French, Spanish and Italian is supported (title ID 4E4D07F5).

## What's new in 0.3.0

- **A new base.** The game draws through your PC's own Direct3D or Vulkan. Up to and including 0.2.1 the console's
  graphics chip was emulated with parts of Xenia, which cost a lot of graphics card time.
- **Less work for the graphics card.** In the one scene that was measured (the Riot Control fight, 1440p, RTX 4090, before the
  change to 30 steps a second), the card's load went from 77 to 78% down to 47%, and video memory from 1.6 to 0.7 GB, at a
  slightly higher frame rate.
- **The game's world moves at its original 30 steps a second,** and the picture at the frame rate you choose. Above 30 FPS,
  sidesteps in fist fights were too short. The picture runs up to 1/30 of a second behind, and snow, sparks and the HUD
  still move at 30.
- **Police lights flash at the original speed.** They flashed faster the higher the frame rate was.
- **Button prompts no longer flip** between controller and keyboard when both are in use.
- **Setup is much simpler.** It no longer compiles the whole program (10 to 30 minutes). The first start prepares the game,
  from about a minute to a few minutes.
- **Choose the renderer**, if one gives you trouble.
- **Go back to version 0.2.1** from the launcher's Help page.
- New artwork.

Older versions: see the [releases](https://github.com/zonehammer/DeadToRightsR-Recomp/releases).

## Installing (Windows 10/11, 64-bit)

You need your own Dead to Rights: Retribution disc image, or the folder of an already extracted disc, and about 8 GB of
free space besides the disc image itself.

1. Download **DTRSetup.exe** from the
   [latest release](https://github.com/zonehammer/DeadToRightsR-Recomp/releases/latest).
2. Run it, choose your disc image (or extracted folder) and a folder to install to, and press **Install**.
3. Start **Dead to Rights: Retribution Recompiled** from the desktop shortcut: the launcher has the settings,
   then press **Play**. The first start prepares the game, which takes from about a minute to a few minutes. In game, F1
   (or Back + Start on a controller) opens the settings overlay.

### Adding the GAC Pack and the title update

Both are optional, and neither is included here: you need your own files.

- **The GAC Pack**: the DLC package file from your console's drive (its name is a long row of letters and numbers). If yours
  is in a zip, unpack it first.
- **Title Update #1**: the package file, or a zip of it. Only the two missions need it.

**In the launcher:** General > DLC and title update > **Add**, and pick your file. After a title update, the next start
prepares the game again.

**In a new install:** add both files under "Title update and DLC" in Setup before you press Install.

In the game's main menu they are under **Downloadable Content**: the extras in Evidence locker, the missions in Case files.

### Updating, and going back

The launcher's **Check for updates** / **Update now** gets new releases. Coming from version 0.2.1, your saves, settings,
achievements, DLC and title update come along, and 0.2.1 is kept beside the new version.

**Help > Go back to version 0.2.1** returns to the older one, with your saves, DLC and title update. If 0.2.1 is no longer
kept on your PC it has to be built again, which takes as long as its first install did. The launcher says so before it starts.

## Building by hand

You need Visual Studio 2022 with "Desktop development with C++", CMake, Ninja, Python 3 and
[llvm-mingw 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215) (`ucrt-x86_64`).
In its `bin` folder, make a copy of `ld.lld.exe` called `lld-link.exe`. In a Visual Studio x64
command prompt, with `LLVM` set to llvm-mingw's `bin` folder written with forward slashes:

```bat
git clone https://github.com/zonehammer/DeadToRightsR-Recomp.git
cd DeadToRightsR-Recomp
cmake --preset release -DXEX_TABLES=%CD:\=/%/config/tables ^
  -DCMAKE_C_COMPILER=%LLVM%/clang.exe -DCMAKE_CXX_COMPILER=%LLVM%/clang++.exe ^
  -DCMAKE_C_COMPILER_TARGET=x86_64-pc-windows-msvc -DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc ^
  -DCMAKE_RC_COMPILER=%LLVM%/llvm-rc.exe
cmake --build out/build/release --target DTRRetribution DTRLauncher
cmake --build out/build/release --target DTRSetup
```

This makes `out\build\release\DTRSetup.exe` without any game files, the same way GitHub does
([windows.yml](.github/workflows/windows.yml)). To change the hooks into the game's code you need your extracted disc in
`assets`; see [docs/HANDOVER.md](docs/HANDOVER.md).

## How it works

The game is made native by **static recompilation**: its PowerPC code is translated to C++ and compiled for x64, then run
on a small runtime that plays the part of the console.

1. Setup copies the files of your disc.
2. The first start translates `default.xex` into C++ and compiles it on your PC, with the compiler Setup brought along, into
   `DTRRetribution.dll`. No release contains the game's code.
3. The runtime in `sdk/` provides what the console did: memory, threads, files, input, sound and the system functions. The
   game's calls to its own Direct3D become calls to Direct3D 12, Vulkan or Direct3D 11.
4. `src/` has what this port adds: frame rates, mouse aim, field of view, ultrawide, prompts, effects, cheats and the F1 menu.

## Credits

- [Xbox 360 XEX Recomp](https://github.com/TGP482/Xbox360XEXRecomp) (TGP482): the recompiler and runtime this version is
  built on. It is in `sdk/`, with changes for this game.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) (hedge-dev) and [Xenia](https://github.com/xenia-project/xenia) /
  [Xenia Canary](https://github.com/xenia-canary/xenia-canary): what this port ran on up to version 0.2.1.
- [SDL](https://www.libsdl.org/), [Dear ImGui](https://github.com/ocornut/imgui), [toml++](https://github.com/marzer/tomlplusplus),
  [FFmpeg](https://ffmpeg.org/), [DirectX Shader Compiler](https://github.com/microsoft/DirectXShaderCompiler),
  [LLVM](https://llvm.org/) and [llvm-mingw](https://github.com/mstorsjo/llvm-mingw).
- FXAA and [NVIDIA Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling) (NVIDIA),
  [SMAA](https://github.com/iryoku/smaa), and FSR 1 and CAS (AMD).

The launcher, the F1 menu and many features come from the earlier recomps:
[Afro Samurai](https://github.com/zonehammer/AfroSamurai-Recomp),
[Blades of Time](https://github.com/zonehammer/BladesOfTime-Recomp),
[Viking: Battle for Asgard](https://github.com/zonehammer/VickingsBFA-Recomp),
[Quantum Theory](https://github.com/zonehammer/QuantumTheory-Recomp),
[Dynasty Warriors: Gundam 3](https://github.com/zonehammer/DWGundam3-Recomp),
[Lost Planet 2](https://github.com/zonehammer/LostPlanet2-Recomp),
[Stranglehold](https://github.com/zonehammer/Stranglehold-recomp),
[Fracture](https://github.com/zonehammer/Fracture-recomp),
[Dark Sector](https://github.com/zonehammer/darksector-recomp),
[Fight Night Champion](https://github.com/zonehammer/fightnight-recomp),
[Conan](https://github.com/zonehammer/conan-recomp) and
[WET](https://github.com/zonehammer/wet-recomp).

## Legal

The project's own code is released under the [MIT licence](LICENSE); the third-party projects keep their own
licences ([list](sdk/THIRD_PARTY.txt)). It contains no game code or assets, and the icon, launcher background and banner aren't taken from the
game's files (they are AI-generated); the screenshots show the running game. It is intended for people who own a legitimate copy of Dead to Rights: Retribution. It is not
affiliated with or endorsed by the game's developer or publisher. Dead to Rights: Retribution is a trademark of its
respective owner.

<p align="center">
  Enjoying this port? You can help fuel the next one.<br><br>
  <a href="https://ko-fi.com/zonehammer"><img src="docs/ko-fi-small.svg" alt="Support me on Ko-fi" width="230"></a>
</p>
