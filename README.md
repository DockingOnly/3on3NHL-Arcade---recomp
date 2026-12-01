# 3 on 3 NHL Arcade Recomp (DockingOnly fork)

[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)
![Windows x64](https://img.shields.io/badge/Windows-x64-blue)
![Status: work in progress](https://img.shields.io/badge/status-work%20in%20progress-yellow)
[![Forked from Wndwsqrrl/3on3NHL-recomp](https://img.shields.io/badge/fork%20of-Wndwsqrrl%2F3on3NHL--recomp-orange)](https://github.com/Wndwsqrrl/3on3NHL-recomp)

The 2009 Xbox Live Arcade hockey game **3 on 3 NHL Arcade**, running natively on PC. The
game's original Xbox 360 (PowerPC) executable is statically recompiled into C++ with the
[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) and built as a normal Windows program,
so no emulator runs while you play.

This repository is a **fork** of [Wndwsqrrl/3on3NHL-recomp](https://github.com/Wndwsqrrl/3on3NHL-recomp),
which did the port itself. This fork works on visuals and performance: higher resolutions,
frame rate, upscaling and controller prompts. See [Credits](#credits) for everyone whose work
this builds on.

> [!WARNING]
> **This fork is in pre-alpha.** Apart from a steady 60 fps at 1x, 2x and 3x internal
> resolution, every feature below is still being worked on and may be incomplete or broken.

> [!IMPORTANT]
> **No game files are included.** This repository and anything built from it contain no code,
> art, audio or other data from 3 on 3 NHL Arcade. To play, you need your own legally obtained
> copy of the game's XBLA package (title ID `58410975`).
>
> **This project is not affiliated with, endorsed by, sponsored by or connected to Electronic
> Arts Inc. (EA), EA Sports, the National Hockey League (NHL), the NHL Players' Association,
> Microsoft or any NHL team.** All trademarks belong to their respective owners.

![Gameplay](docs/images/gameplay.jpg)

---

## Status

Legend: ✅ done · 🚧 work in progress

| Feature | Status |
|---|---|
| 60 fps at native resolution | ✅ |
| Higher internal resolution (2x and 3x at 60 fps) | ✅ |
| Video options in the game's own menu (**Help & Options › Visual**) | ✅ |
| Menus, intro movies and full matches | ✅ |
| Xbox and PlayStation controllers | 🚧 |
| Achievements (**Achievements** menu item or **F7**, saved between sessions) | 🚧 |
| Launcher that builds the game from your own copy (in the pre-alpha releases) | 🚧 |

<p align="center"><img src="docs/images/main-menu.jpg" alt="Main menu" width="720"></p>

---

## How this fork differs from upstream

The upstream project gave up on higher internal resolutions, because they broke the game's
text. Running the game sharper, smoother and on modern hardware is this fork's main goal.

| Area | Upstream | This fork |
|---|---|---|
| Internal resolution above 1x | Not planned (text and some textures break) | ✅ 2x and 3x hold 60 fps in matches, with correct text ([ReXGlue patches](patches/rexglue/README.md) 0004 and 0008–0010) |
| Frame rate | Native 60 fps | 🚧 Live frame stats in the F3 overlay; working toward going above 60 |
| DLSS / upscaling | Not on the roadmap | 🚧 Planned |
| Resolution options | Not on the roadmap | ✅ In the game's own menu, with Upscaling, VSync, Letterbox and Texture Filtering (a launcher reset button is planned) |
| Controller button prompts | Xbox prompts only | ✅ PlayStation prompts when a PlayStation pad is connected at startup (`button_prompts`) |
| Performance | Not on the roadmap | 🚧 The GPU emulation no longer stalls after each resolve; next is lighter hardware |

---

## Playing it

### Option A: this fork's pre-alpha release

Pre-alpha builds are on the [Releases page](https://github.com/DockingOnly/3on3NHL-Arcade---recomp/releases)
(the newest is at the top; they're marked as pre-releases, so GitHub doesn't show them as
"latest"). Expect bugs, and include the version and the `logs` folder when you report one.

A release ships the launcher and a build kit (the port's source and the patched ReXGlue SDK)
instead of a prebuilt game. You point the launcher at your own copy and it does the rest on
your PC:

1. Unzip the release somewhere you can write to and open `NHL 3on3 Launcher.exe`.
2. Drop your game onto it: the `58410975` folder, the package file inside
   `58410975\000D0000\`, or an already unpacked copy.
3. Click **Build game**. The launcher verifies your copy, unpacks it, installs Microsoft's free
   C++ Build Tools if they're missing (Windows asks for permission), recompiles the game and
   builds `nhl3on3.exe`. This takes about 5–30 minutes, once.
4. Click **Play**.

If a build stops, the launcher shows why; **Try again** picks up where it stopped, and the
full log is `logs\build.log`. When a newer release comes out, its launcher offers to rebuild,
and your current build stays in place until the new one is ready.
[BUILDING.md](BUILDING.md#5-assemble-a-release) explains how a release is put together.

To raise the internal resolution, set **Resolution** under **Help & Options › Settings ›
Visual Settings** to 2X (2560x1440) or 3X (3840x2160) and restart, or add
`resolution_scale = 2` or `3` to `nhl3on3.toml` next to `nhl3on3.exe`. Press **F3** in game
for the frame-rate overlay.

### Upstream's prebuilt release

The upstream project publishes prebuilt Windows builds, which do **not** include this fork's
changes: get the [latest upstream release](https://github.com/Wndwsqrrl/3on3NHL-recomp/releases/latest),
put your XBLA package next to it, open `NHL 3on3 Launcher.exe`, click **Set up game**, then
**Play**.

### Option B: build this fork

[BUILDING.md](BUILDING.md) covers the Windows build. In short, you need:

- Clang 20 or newer and CMake (Visual Studio Build Tools with its Clang component works)
- ReXGlue SDK v0.10.0 with the patches in [`patches/rexglue`](patches/rexglue/README.md)
  applied (0001, 0002 and 0004–0012; `0004` fixes text at higher resolutions, 0008–0010
  keep 2x and 3x at 60 fps, 0011 skips copying resolve results the game never reads, and
  0012 sizes the overlays for the screen)
- Your own copy of the game, which codegen reads from

### What your PC needs

| Component | Minimum |
|---|---|
| OS | Windows 10 or 11 (64-bit) |
| CPU | x86-64 with SSE4.2; AVX is not required |
| GPU | Any card with Direct3D 12 |
| RAM | 4 GB |
| Storage | About 350 MB with the game unpacked; building it yourself (Option B or the launcher) also needs Microsoft's C++ Build Tools, about 10 GB, and 4 GB free while building |

Raising the internal resolution takes much more GPU power than 1x. 2x and 3x have only been
tested on a fast recent graphics card (where both hold 60 fps); on slower cards, stay at 1x
or try 2x.

---

## Roadmap

Legend: ✅ done · 🚧 work in progress or planned

[ROADMAP.md](ROADMAP.md) has the same plans as one checklist, with what is finished, what is in
the code but not released, and what hasn't started.

### This fork's milestones (graphics and performance)

These come first, in roughly this order:

1. ✅ **Higher internal resolution.** The text bug is fixed (patch 0004 ports the corrected
   `resolve_downscale` shader from Xenia Canary), and 2x and 3x hold 60 fps in matches
   (patches 0008–0010: the GPU emulation no longer waits for the GPU after every resolve,
   skips copying stencil data that is known to be zero, and sleeps more precisely).
2. 🚧 **Overall performance, aimed at lighter hardware.** Rendered images are now copied back
   to the game only when it actually reads them (patch 0011, since 0.1.0-prealpha.7), which
   skips about 15 MB of copying a frame.
3. 🚧 **Above 60 fps.** The game's logic runs at a fixed 60 steps a second, so uncapping the
   frame rate just speeds the game up. Going above 60 needs interpolated frames or decoupling
   rendering from the logic.
4. ✅ **Video options in the game's own menu** (since 0.1.0-prealpha.6). Fullscreen, VSync,
   Letterbox, Texture Filtering, Resolution and Upscaling are rows under **Help & Options ›
   Visual**, so they work with a controller, and the power-up legend that sat under the rows
   is gone. Changes are saved to `nhl3on3.toml`. Resolution and Upscaling are marked
   "(restart)", and leaving the settings after changing one (from Help & Options, the pause
   menu or a match setup) says to restart. If a new setting stops the game from reaching the
   main menu, the next start puts the old values back; holding Shift (or LB + RB) while the
   game starts resets every video setting.
5. 🚧 **DLSS** (and possibly other upscalers) on supported GPUs.
6. ✅ **Controller-aware button prompts:** with a PlayStation controller connected when the
   game starts, the menus show cross, circle, square, triangle, L1/R1/L2/R2, L/R and L3/R3
   for the sticks, Options, Create and a home button, and the PS3 controller art left on
   the disc (controls diagram, controller icons, help screen) (`button_prompts = "auto"`,
   `"xbox"` or `"playstation"` in `nhl3on3.toml`).

### 2026-27 edition (planned)

Current rosters built into the game rather than installed as a mod:

- 🚧 **2026-27 rosters by default.** Names, numbers, teams, handedness, player types and
  portraits for the 43 arcade-star slots, shipped as a `roster.json` with each release and
  applied to your own copy of the game the first time it starts.
- 🚧 **Classic 2008-09 rosters** as an option in the game's menu (applies on restart). The
  original files are kept, so switching back is always possible.
- 🚧 **Current teams:** Winnipeg and Utah in place of Atlanta and Phoenix, and Seattle and Vegas
  added. The game's team table has room for them.
- 🚧 **Portraits** from openly licensed photos (credited), with a neutral silhouette for anyone
  without one. Your own photos can be dropped in to replace any of them.
- 🚧 **Secret players:** hidden players unlocked with a controller code, an achievement or a
  number of wins, who then take a chosen player's slot (applies on restart; can be turned off
  in the menu).

### Carried over from upstream

- ✅ **Menu patching and saved options:** the front-end patcher (`tools/ui_mod.py`, applied to
  your copy at startup), which the roster loader needs and new menu rows are built on. Options
  changed in the game's menus are saved to `nhl3on3.toml` (the game itself forgets them at
  exit), and online games use the game's defaults so every console agrees. The main menu's
  last item is now **Quit Game** and closes the game. Upstream's Select Sides and Starting
  Lineups patches for team play wait for the online code to catch up.
- 🚧 **Achievements:** all 12 (200G) load from the game's own data, with their names,
  descriptions and icons. Unlocks show a pop-up and are saved between sessions, and the
  **Achievements** menu item or **F7** lists them. Since 0.1.0-prealpha.7 the list and pop-ups
  grow with the window, so they are readable at 4K. The log records every achievement the game
  awards, so a bug report shows where a missing unlock went. Still to confirm: an achievement
  earned in a real match.
- 🚧 **Online play:** bring back the game's online mode through a community server and make
  the two online achievements (*Let's Play* and *Team Player*) earnable.
- 🚧 **Mods:** custom rosters (the same `roster.json` format as the 2026-27 edition), new team
  logos and artwork, more than the original 43 selectable players, and new uses for the
  Xbox Live menu. Mods would only contain changes applied to your own copy, never EA's files.
- 🚧 **Launcher:** mod install and selection, an achievements page that works without starting
  the game, update checks, and a **Reset video settings** button. Other settings move into the
  game's own menu (see milestone 4).
- 🚧 **Platforms:** Windows is the focus. Linux support may follow later.

---

## Known issues

- **Online play is off in the releases.** The Xbox Live menu isn't available yet, and the
  releases contact no server (see the roadmap).
- **SmartScreen warning.** The executables aren't code-signed. Click **More info**, then
  **Run anyway**.
- **PlayStation controller not detected.** Steam Input may have taken it over. Quit Steam and
  start the game again.
- **The launcher can't find your package.** Click **Browse** and select the package file
  itself, inside `58410975\000D0000\`.

**Where files are kept:** settings are in `nhl3on3.toml` next to the executable (command-line
flags override it). Achievements (in `achievements\`) and the shader cache are in
`Documents\nhl3on3\`. Logs are in
the `logs` folder next to the executable.

---

## Credits

This fork would not exist without:

- **[Wndwsqrrl](https://github.com/Wndwsqrrl)**: author of
  [3on3NHL-recomp](https://github.com/Wndwsqrrl/3on3NHL-recomp), the original port. That
  includes the recompilation setup, launcher, achievements, ReXGlue patches 0001 to 0003, the
  Android build and the README this one replaces. This fork keeps their MIT license and
  copyright notice.
- **[startupandhold](https://github.com/startupandhold)**: author of
  [3on3ArcadeRecomp](https://github.com/startupandhold/3on3ArcadeRecomp), which parts of the
  code in `src/` are ported from (MIT). Their license is in
  [`dist/licenses/3on3ArcadeRecomp.txt`](dist/licenses/3on3ArcadeRecomp.txt).
- **[ReXGlue](https://github.com/rexglue/rexglue-sdk)**: the static recompilation SDK and
  runtime the port is built on (BSD 3-Clause).
- **[Xenia](https://xenia.jp)** and **[Xenia Canary](https://github.com/xenia-canary/xenia-canary)**:
  the Xbox 360 emulator projects whose code ReXGlue builds on. Patch 0004's shader comes from
  Xenia Canary (BSD 3-Clause).
- All other third-party libraries (FFmpeg, SDL 3, Dear ImGui, spdlog, stb_image and more) are
  listed with their licenses in [THIRD_PARTY.md](THIRD_PARTY.md).

## License

The source code in this repository is released under the [MIT License](LICENSE). It keeps the
original copyright notice from upstream and adds one for this fork's changes. Third-party
components keep their own licenses: see [THIRD_PARTY.md](THIRD_PARTY.md) and
[`dist/licenses/`](dist/licenses).

**3 on 3 NHL Arcade, its code and all of its assets are the property of Electronic Arts Inc.**
NHL, the NHL Shield and NHL team names and logos are trademarks of the National Hockey League.
Xbox and Xbox Live are trademarks of Microsoft. None of these are included in or licensed by
this project. This is an unofficial, non-commercial fan project. It is **not affiliated with
or endorsed by EA, the NHL or Microsoft in any way**. Please support official releases.
