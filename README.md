# 3 on 3 NHL Arcade Recomp

<a href="https://recomplauncher.com/game/3on3nhl-arcade-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)
![Windows x64](https://img.shields.io/badge/Windows-x64-blue)
![Version 1.2.8](https://img.shields.io/badge/version-1.2.8-brightgreen)
![Online: via Tailscale](https://img.shields.io/badge/online-via%20Tailscale-blue)
[![Forked from Wndwsqrrl/3on3NHL-recomp](https://img.shields.io/badge/fork%20of-Wndwsqrrl%2F3on3NHL--recomp-orange)](https://github.com/Wndwsqrrl/3on3NHL-recomp)

The 2009 Xbox Live Arcade hockey game **3 on 3 NHL Arcade**, running natively on PC with
its original 2008-09 rosters or today's 2026-27 rosters, up to 4K at 60 fps, and achievements. The game's original Xbox 360 (PowerPC)
executable is statically recompiled into C++ with the
[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) and built as a normal Windows program,
so no emulator runs while you play.

> [!IMPORTANT]
> **No game files are included.** This repository and anything built from it contain no code,
> art, audio or other data from 3 on 3 NHL Arcade. To play, you need your own legally obtained
> copy of the game's XBLA package (title ID `58410975`).
>
> **This project is not affiliated with, endorsed by, sponsored by or connected to Electronic
> Arts Inc. (EA), EA Sports, the National Hockey League (NHL), the NHL Players' Association,
> Microsoft or any NHL team.** All trademarks belong to their respective owners.

![A match at 2x internal resolution](docs/images/gameplay.jpg)

> [!NOTE]
> **The original 2008-09 rosters are the default again (since 1.2.5).** The game starts with
> its own players and their original portraits. For today's NHL stars, set **Help & Options >
> Settings > Visual Settings > Rosters (Restart)** to **2026-27** and restart the game. When you
> update, the first start switches your install to 2008-09 once; pick 2026-27 again in that row
> if you want it, and it stays. With RecompLauncher, the same choice is under the game's
> settings there.

**Version 1.2.8** adds the little things: the game **pauses when you switch windows**, **F12**
saves screenshots, **F9** shows the frame rate, the launcher lists your **achievements**, and
Discord shows what you're playing. Since 1.2.7 the launcher **updates itself**: **Update now** downloads the new release from
GitHub and installs it in place, keeping your game, settings and portraits. It's listed on RecompLauncher
and starts with the game's **original 2008-09 rosters**, with **2026-27** one switch
away in the game's Visual Settings, which works however you start the game, RecompLauncher
included. 1.2.2 and 1.2.3 made problems easy to report and fix:
the game writes a **crash report** when it goes down, **Report a problem** in the launcher packs everything a bug report needs
into one zip, the launcher tells you when an **update** is out, and the mouse cursor hides
while you play. 1.2 made the game lighter on your PC with **quality presets** (Low, Medium,
High), an **anti-aliasing** option and a game that no longer keeps a CPU core busy while it
waits for the GPU. **Online play** has been back since 1.1: one player runs the included server on their
PC and friends join over [Tailscale](https://tailscale.com), with no port forwarding. See
[Online play](#online-play-11) for the steps. The whole offline game, from the menus and intro
movies to full matches, has played on PC since 1.0.

---

## Features

| Feature | What you get |
|---|---|
| 🏒 **The full offline game** | Play Now, practice, every menu and intro movie, and full matches against the CPU or with friends on one PC |
| 🖥️ **Up to 4K at 60 fps** | 2x (1440p) and 3x (2160p) internal resolution with sharp, correct text |
| ⚙️ **Video settings in the game's own menu** | Quality presets, Resolution, Anti-Aliasing, Upscaling, Fullscreen, VSync, Letterbox and Texture Filtering, all usable with a controller |
| 🗓️ **2008-09 or 2026-27 rosters** | The game's own 2008-09 players by default, or 43 of today's NHL stars with one switch in the game's Visual Settings |
| 🖼️ **Portraits you can replace** | With 2026-27 rosters, new players get a neutral silhouette; drop in your own picture of any player |
| 🎮 **Xbox and PlayStation controllers** | PlayStation button prompts and controller art when a PlayStation pad is connected |
| 🌐 **Online play** | Ranked 1 vs 1 against friends through your own server over Tailscale; team play is experimental |
| 🏆 **Achievements** | All 12 (200G), with pop-ups, a list on **F7**, and unlocks saved between sessions |
| 🚀 **Launcher** | Builds the game from your own copy in a few clicks, updates itself from GitHub and rebuilds the game |
| 🩺 **Bug reports in one click** | Crash reports, and a **Report a problem** button that packs logs and PC details into one zip |

<table>
  <tr>
    <td width="50%"><img src="docs/images/main-menu.jpg" alt="Main menu"></td>
    <td width="50%"><img src="docs/images/visual-settings.jpg" alt="Visual Settings in Help and Options"></td>
  </tr>
  <tr>
    <td align="center"><sub>The main menu, with <b>Quit Game</b> as its last item</sub></td>
    <td align="center"><sub>Video settings live in <b>Help and Options › Settings › Visual Settings</b></sub></td>
  </tr>
</table>

### Graphics and performance

- **Higher internal resolution.** Set **Resolution** to 2X (2560x1440) or 3X (3840x2160) and
  both hold 60 fps in matches. The upstream port stopped at 1x because higher resolutions broke
  the game's text; this fork fixes that (ReXGlue patch 0004 ports the corrected
  `resolve_downscale` shader from Xenia Canary).
- **Video settings in the game's menu.** **Help and Options › Settings › Visual Settings** has
  Quality Preset, Fullscreen, VSync, Letterbox, Texture Filtering, Resolution, Upscaling and
  Anti-Aliasing next to the game's own camera options. Changes are saved to `nhl3on3.toml`.
  Resolution, Upscaling and Anti-Aliasing need a restart, and the game tells you so when you
  leave the menu, whether from Help and Options, the pause menu or a match setup.
- **Quality presets.** **Low** (1X, 2X anti-aliasing, FSR) is for integrated and older
  graphics, **Medium** (2X, 2X anti-aliasing, FSR) for mid-range cards and **High** (3X, 4X
  anti-aliasing, CAS) for 4K. Change any row afterwards and the preset shows **Custom**.
- **Anti-aliasing.** 4X is the game's own; 2X takes about a sixth off the GPU load at 3X with
  slightly rougher edges (ReXGlue patch 0015).
- **Safe to experiment.** If a new video setting stops the game from reaching the main menu,
  the next start puts the old values back. Holding **Shift** (or **LB + RB**) while the game
  starts resets every video setting.
- **Lighter on your hardware.** The GPU emulation no longer waits after each rendered image is
  copied, copies images back to the game only when the game actually reads them (about 15 MB
  less a frame), and no longer holds the game up while those copies are in flight. The game's
  main thread now sleeps while it waits for the GPU instead of keeping a CPU core at 100%,
  which frees about one core for the GPU emulation on 4- and 6-core CPUs.
- **Performance overlay.** Press **F9** in game for a small frame counter in the corner, again
  for the performance window (a frame time graph, 1% lows, frame pacing and input latency), and
  again to hide it. It comes back as you left it next time. **F3** still opens the debug
  overlay, and the log records the frame rate and where the frame time goes, which helps with
  bug reports.
- **Screenshots.** Press **F12** to save the game's picture at its full internal resolution
  (up to 4K, without overlays) to `Documents\nhl3on3\screenshots\`. The launcher's
  **Screenshots** link opens that folder.
- **Overlays sized for your screen.** The achievements list, pop-ups and other overlays grow
  with the window (twice the size at 4K) and stay sharp. `ui_scale` in `nhl3on3.toml` sets your
  own size.

### 2026-27 rosters (optional)

<p align="center"><img src="docs/images/starting-lineups.jpg" alt="Starting lineups with 2026-27 players" width="820"></p>

The game plays with its own 2008-09 rosters by default. Switch to 2026-27 and the game's 43
arcade-star slots are filled with today's NHL: Connor McDavid, Nathan MacKinnon,
Auston Matthews, Cale Makar, Macklin Celebrini, Connor Bedard, Igor Shesterkin and 36 more,
from all 32 teams.

- **Up-to-date details.** Names, jersey numbers, positions, handedness and player types (fast,
  strong or all-around) are set for every player, and the roster ships as a readable
  [`roster/roster.json`](roster/roster.json).
- **One switch in the game.** Set **Help & Options > Settings > Visual Settings > Rosters** to
  **2026-27** (or set `roster_edition = "current"` in `nhl3on3.toml`), and the game uses the
  new rosters from the next start. Set it back to **2008-09** (the default) for the game's own
  players. The switch is in the game itself, so it works however you start it, RecompLauncher
  included.
- **Applied to your own copy.** With 2026-27 picked, the game writes the roster into your copy
  every time it starts, so it is always in place, even after a rebuild. The original files are
  kept.
- **Teams the 2009 game doesn't have.** Winnipeg and Utah players use Atlanta's and Phoenix's
  slots, and Seattle and Vegas players stand in for other teams, until the current teams are
  added.

### Player portraits

Every player in the lineup screens and the player switch list has a portrait. With the default
2008-09 rosters, those are the game's own portraits. With 2026-27:

- **New players show a neutral silhouette** framed like the game's own
  portraits (above). Sidney Crosby and Alexander Ovechkin, who were in the 2009 game, keep
  their original portraits.
- **Add your own portrait for any player.** Put a PNG in `roster\headshots-user\` with the same
  file name as that player's `headshot` in `roster.json` (for example `mcdavid.png` for Connor
  McDavid). The next time the game starts, your picture replaces the silhouette in the lineup
  screens and the switch list.
- **Any landscape picture works.** The game scales it to the portrait's height and crops the
  sides evenly. For the cleanest result use 934 x 506 pixels (twice the size of the large
  in-game portrait), or let
  [`tools/roster_mod.py`](tools/roster_mod.py) crop a photo for you:

  ```powershell
  python tools/roster_mod.py headshot photo.jpg roster/headshots-user/mcdavid.png --preview
  ```

  `--top` and `--left` move the crop, `--preview` shows both in-game sizes, and
  `--style ink`, `duotone` or `poster` (with `--team EDM`) gives a set of portraits one shared
  look.
- **Your portraits stay yours.** They only change your copy of the game: they are never packed
  or shared, and they don't change which roster you match with online.

### Secret players

Three secret players hide in the game: **Happy**, **KC** and **Toxie**. Each one unlocks with
an achievement or a controller code entered in the menus. `roster/roster.json` has a hint for
each one, and the answers if you'd rather not hunt.

- **Unlocking.** A notice appears when one unlocks; restart the game to play as them. Unlocks
  are saved in `nhl3on3.toml` (`unlocked_secrets`). An achievement you earned before unlocks
  its player the next time the game starts.
- **Where they play.** Each one takes a star's place on their team, with both the 2008-09 and
  the 2026-27 rosters, and plays without a helmet.
- **Turning them off.** Set `secret_players = false` in `nhl3on3.toml`.
- **Online.** Unlocked secret players are part of your roster, so online you're matched with
  players who have the same ones unlocked (or turned off).
- **Making your own.** The `secret_players` notes in
  [`tools/roster_mod.py`](tools/roster_mod.py) list the fields, and
  `python tools/roster_mod.py check roster` checks them.

### Controllers

<p align="center"><img src="docs/images/playstation-controls.jpg" alt="Loading screen with the PlayStation controller layout" width="820"></p>

- **Xbox controllers** work out of the box.
- **PlayStation controllers** get their own prompts. With one connected when the game starts,
  the menus show cross, circle, square and triangle, L1/R1/L2/R2, the sticks, Options and
  Create, and the controls diagram, loading screen and How to Play use the PlayStation
  controller art that was left on the disc. Set `button_prompts = "xbox"` or `"playstation"`
  in `nhl3on3.toml` to choose yourself.
- **Steam can stay open.** PlayStation controllers work while Steam is running.
- **The mouse cursor stays out of the way.** It hides while you play and comes back when you
  move the mouse.
- **Pauses in the background.** Switch to another window and the game stops, clock, sound and
  all, until you click back on it. Online play never pauses. `pause_on_focus_loss = false` in
  `nhl3on3.toml` turns this off.
- **Hotkey hints.** The first start shows the hotkeys (F7, F9, F12) for a few seconds.

### Achievements

<p align="center"><img src="docs/images/achievements.jpg" alt="Achievements list" width="820"></p>

- All **12 achievements (200G)** load from the game's own data, with their names,
  descriptions and icons.
- Earning one shows a pop-up, and unlocks are saved to `Documents\nhl3on3\achievements\` and
  kept between sessions.
- Open the list from the **Achievements** item in the main menu or pause menu, or press
  **F7** anywhere.
- The two online achievements, *Let's Play* and *Team Player*, are earned in online play.
- The launcher shows them too: **Achievements** under the Play button lists what you've
  unlocked and when, without starting the game (after the game has run once).

### Menus and options

- **Quit Game** replaces the console's "Return to Game Library" and closes the game.
- Options changed in the game's menus (camera, volumes, rules and so on) are saved to
  `nhl3on3.toml`. The original game forgot them at exit.
- **Visual Settings > Rosters** picks the 2008-09 rosters (the default) or 2026-27; it applies
  the next time the game starts.
- `skip_intro = true` in `nhl3on3.toml` skips the EA Sports intro movie.
- **Discord.** With the Discord app running, your profile shows *In the menus* or *In a
  match* and for how long. `discord_presence = false` in `nhl3on3.toml` turns it off.

---

## Online play (1.1)

The game's online mode used Xbox Live and EA's servers, both of which are gone. 1.1 replaces
them with a small community server that ships with the release (the `server` folder). One
player, the host, runs it on their PC; everyone connects to it over
[Tailscale](https://tailscale.com), a free private network, so nobody forwards ports and the
server is never open to the internet.

| Mode | Status |
|---|---|
| **Quick Ranked Versus Play** (1 vs 1) | ✅ Works: two PCs linked up, readied up and played a full match on a Tailscale-hosted server |
| **Online Team Play** (unranked, 3–8 players) and **Create Session / Custom Match** | 🧪 Experimental: Select Sides and Starting Lineups now show, but the other player can still drop out at Starting Lineups |

### Get playing over Tailscale

Everyone needs 1.1 or newer built from the launcher and their own copy of the game. The host also
needs [Python](https://www.python.org/downloads/) 3.9 or newer (tick **Add python.exe to
PATH** in its installer).

**The host, once:**

1. **Install Tailscale** from [tailscale.com/download](https://tailscale.com/download) and
   sign in.
2. **Allow the server's ports** from Tailscale addresses (`100.64.0.0/10`) only. In the
   release folder, open PowerShell **as administrator** and run:

   ```powershell
   powershell -ExecutionPolicy Bypass -File server\deploy\windows\open-firewall.ps1
   ```

3. **Share your PC with each player.** In the
   [Tailscale admin console](https://login.tailscale.com/admin/machines), open your PC's
   **⋯** menu › **Share…** and send each player the link. Share only with people you trust:
   they can reach anything else Windows Firewall lets in from Tailscale.

**Each player, once:**

4. **Install Tailscale**, sign in with your own account, and open the share link the host
   sent you. The host's PC then shows up in your Tailscale with a `100.x.y.z` address.

**Every time you play:**

5. **The host starts the server.** In the release folder, in a normal PowerShell window:

   ```powershell
   powershell -ExecutionPolicy Bypass -File server\deploy\windows\start-server.ps1
   ```

   It prints the `100.x.y.z` address to use and listens on Tailscale only. Leave the window
   open while you play; **Ctrl+C** stops it.
6. **Everyone, the host too, points the game at it.** In the launcher click **Settings file**
   (or open `nhl3on3.toml` next to `nhl3on3.exe`) and set:

   ```toml
   online = true
   online_server = "100.x.y.z"   # the address the host's server printed
   online_tunnel = true
   online_gamertag = "YourName"  # up to 15 characters, different for each player
   ```

   Save the file and start the game.
7. **Find each other.** In the main menu choose **Online Multiplayer**, then
   **Quick Ranked Versus Play** on both PCs. The game pairs you, you both ready up, and the
   match starts.

**If it doesn't connect:**

- Check Tailscale shows as connected on both PCs and the player can see the host's PC in it.
- From the player's PC, run the server's self-test while nobody is playing (it needs Python
  and the release's `server` folder). It should end with `PASS`:

  ```powershell
  python server\selftest.py 100.x.y.z
  ```

- `logs\` next to `nhl3on3.exe` has each game's log, and the server window shows every
  sign-in and match. Include both when you report a problem.

[server/README.md](server/README.md) also covers hosting the server around the clock on a free
Oracle Cloud instance, with Docker, or with port forwarding.

After online play, the plans include the current teams (Winnipeg, Utah, Seattle and Vegas),
more portraits, secret players, DLSS and mods. [ROADMAP.md](ROADMAP.md) has the full list.

---

## Playing it

### Download

Get **1.2.8** from the [Releases page](https://github.com/DockingOnly/3on3NHL-Arcade---recomp/releases).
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
full log is `logs\build.log`. The launcher says when a newer release is out, and **Update now**
(or **Check for updates** at the top) downloads it from GitHub, checks it against the checksum
GitHub lists and installs it in place; your game files, settings, achievements and portraits stay.
The new launcher then offers to rebuild, and your current build stays in place until the new one
is ready. Under RecompLauncher, RecompLauncher brings the updates instead.
**Reset video settings** puts resolution, upscaling, anti-aliasing and the other video settings
back to their defaults, the same as holding Shift while the game starts.

**Or install it with [RecompLauncher](https://recomplauncher.com/game/3on3nhl-arcade-recomp).**
Search for *NHL3on3 Recomp* (the one by DockingOnly), pick your copy of the game when it asks,
and its Easy Setup runs the same build without opening this launcher. RecompLauncher installs
updates itself and starts the game directly. Its settings page has the video options, rosters,
button prompts and the intro movie, and the same options are in the game's own Help & Options.
Under RecompLauncher your achievements, saves and shader cache are kept in the game's data
folder there (its **Saves** button opens it) instead of `Documents\nhl3on3\`.

### Build it yourself

[BUILDING.md](BUILDING.md) covers the Windows build. In short, you need:

- Clang 20 or newer and CMake (Visual Studio Build Tools with its Clang component works)
- ReXGlue SDK v0.10.0 with the patches in [`patches/rexglue`](patches/rexglue/README.md)
  applied
- Your own copy of the game, which codegen reads from

[BUILDING.md](BUILDING.md#5-assemble-a-release) also explains how a release is put together.

### What your PC needs

| | Minimum | Recommended |
|---|---|---|
| **Plays at** | 1X (720p), **Low** preset | 2X (1440p) or 3X (4K), **Medium** or **High** preset |
| **OS** | Windows 10, 64-bit | Windows 11 |
| **CPU** | 4 cores, x86-64 with SSE4.2 (AVX not needed) | 8 cores or more: the one-time build takes about 2 minutes on 8 cores, up to 30 on 4 |
| **GPU** | Direct3D 12, feature level 11_0 (GeForce GTX 600, Radeon HD 7000, Intel HD 4600 or newer) | GeForce RTX 3060 / Radeon RX 6600 class for 2X; RTX 4070 / RX 7800 XT class for 3X |
| **RAM** | 8 GB | 16 GB |
| **Storage** | 15 GB free: about 500 MB for the game, 10 GB for Microsoft's C++ Build Tools and 4 GB on the system drive while it builds | The same, on an SSD |
| **Controller** | An Xbox or PlayStation controller | One per player, up to four |
| **Internet** | For the one-time Build Tools download (a few GB) | Also for updates and online play |

Tested on: a **GeForce RTX 4080 with a Ryzen 7 9800X3D** holds 60 fps in matches at 1X, 2X and
3X; a **GeForce RTX 3070 with a Core i9-10850K** holds 60 at 1X. The minimum and the other
recommended cards are estimates: if you play on hardware like them, a frame rate report (press
**F3**) in an issue helps. On older or laptop graphics cards, start with the **Low** preset and
check the frame rate before going higher.

---|---|
| OS | Windows 10 or 11 (64-bit) |
| CPU | x86-64 with SSE4.2; AVX is not required |
| GPU | Any card with Direct3D 12 |
| RAM | 4 GB |
| Storage | About 350 MB with the game unpacked, plus Microsoft's C++ Build Tools (about 10 GB) and 4 GB free while building |

2x and 3x take much more GPU power than 1x. On older or laptop graphics cards, start at 1x
and press **F3** to check the frame rate before going higher.

---

## How this fork differs from upstream

This repository is a **fork** of [Wndwsqrrl/3on3NHL-recomp](https://github.com/Wndwsqrrl/3on3NHL-recomp),
which did the port itself. This fork adds the higher resolutions, performance work, in-game
video settings, PlayStation prompts, 2026-27 rosters, online play and crash reporting.

| Area | Upstream | This fork |
|---|---|---|
| Internal resolution | 1x (higher breaks text and some textures) | 2x and 3x at 60 fps with correct text |
| Video settings | Not in the game's menu | In the game's own menu, with a restart prompt, rollback and reset key |
| Performance | Native 60 fps | Fewer GPU stalls and less copying, aimed at lighter hardware |
| Rosters | 2008-09 | 2008-09 by default, 2026-27 one switch away |
| Portraits | Original 2009 portraits | Original 2009 portraits by default; with 2026-27, a silhouette fallback and your own portraits |
| Controller prompts | Xbox only | Xbox or PlayStation, picked automatically |
| Overlays | Sized by Windows display scaling | Sized for the window, sharp at 4K |
| Online play | Not available | Ranked 1 vs 1 through your own server over Tailscale |
| Bug reports | Logs | Crash reports, and one zip from **Report a problem** |

---

## Known issues

- **Online play is off until you turn it on.** It needs `online = true` and a server address
  in `nhl3on3.toml`; see [Online play](#online-play-11).
- **Online Team Play and created sessions are experimental.** The other player can drop out
  at Starting Lineups. Quick Ranked Versus Play (1 vs 1) is the mode that works.
- **SmartScreen warning.** The launcher isn't code-signed yet (see
  [Code signing policy](#code-signing-policy)). Either click **More info**, then **Run anyway**, or
  before unzipping, right-click the downloaded zip, choose **Properties**, tick **Unblock** and
  click **OK**: then nothing in the folder is flagged. The game itself is built on your PC, so it
  never gets the warning.
- **The launcher can't find your package.** Click **Browse** and select the package file
  itself, inside `58410975\000D0000\`.

**Where files are kept:** settings are in `nhl3on3.toml` next to the executable (command-line
flags override it). Rosters and your portraits are in the `roster` folder. Achievements (in
`achievements\`) and the shader cache are in `Documents\nhl3on3\`, or in the game's data folder
under RecompLauncher. Logs are in the `logs` folder next to the executable.

**Reporting a problem:** click **Report a problem** at the top of the launcher. It saves one zip
with the latest logs, the newest crash report, your settings file and your PC's Windows version,
processor, memory and graphics card. Attach it to a
[new issue](https://github.com/DockingOnly/3on3NHL-Arcade---recomp/issues/new). When the game
crashes it says so and writes a crash report to the `logs` folder, and the launcher points it out
the next time it opens.

---

## Credits

This fork would not exist without:

- **[Wndwsqrrl](https://github.com/Wndwsqrrl)**: author of
  [3on3NHL-recomp](https://github.com/Wndwsqrrl/3on3NHL-recomp), the original port. That
  includes the recompilation setup, launcher, achievements and ReXGlue patches 0001 to 0003.
  This fork keeps their MIT license and copyright notice.
- **[startupandhold](https://github.com/startupandhold)**: author of
  [3on3ArcadeRecomp](https://github.com/startupandhold/3on3ArcadeRecomp), which parts of the
  code in `src/` are ported from (MIT), including the front-end patcher and the online
  groundwork. Their license is in
  [`dist/licenses/3on3ArcadeRecomp.txt`](dist/licenses/3on3ArcadeRecomp.txt).
- **[ReXGlue](https://github.com/rexglue/rexglue-sdk)**: the static recompilation SDK and
  runtime the port is built on (BSD 3-Clause).
- **[Xenia](https://xenia.jp)** and **[Xenia Canary](https://github.com/xenia-canary/xenia-canary)**:
  the Xbox 360 emulator projects whose code ReXGlue builds on. Patch 0004's shader comes from
  Xenia Canary (BSD 3-Clause).
- All other third-party libraries (FFmpeg, SDL 3, Dear ImGui, spdlog, stb_image and more) are
  listed with their licenses in [THIRD_PARTY.md](THIRD_PARTY.md).

## Code signing policy

The launcher in each release is built from this repository by GitHub Actions
([launcher.yml](.github/workflows/launcher.yml)). Signing it through the free SignPath Foundation
program has been applied for; until then releases are unsigned. Once approved, every signature
is approved by hand and the signed launcher shows SignPath Foundation as its publisher. The game
executable is never signed or shipped: the launcher builds it on your PC from your own copy.

- Committers and reviewers: [DockingOnly](https://github.com/DockingOnly)
- Approvers: [DockingOnly](https://github.com/DockingOnly)

**Privacy:** the launcher and the game send nothing anywhere unless you ask them to, with one
exception. The launcher asks GitHub for the newest release at most twice a day, to tell you when
an update is out, and downloads it from GitHub only when you click **Update now**; GitHub sees your IP address, as with any visit (see
[GitHub's privacy statement](https://docs.github.com/site-policy/privacy-policies/github-general-privacy-statement)).
Turn it off with `"CheckForUpdates": false` in `launcher.json`; it's also off when the game runs
from RecompLauncher. Online play contacts the server you set in `nhl3on3.toml`, and only once
you turn it on. **Report a problem** saves a zip on your PC and uploads nothing.

## License

The source code in this repository is released under the [MIT License](LICENSE). It keeps the
original copyright notice from upstream and adds one for this fork's changes. Third-party
components keep their own licenses: see [THIRD_PARTY.md](THIRD_PARTY.md) and
[`dist/licenses/`](dist/licenses).

**3 on 3 NHL Arcade, its code and all of its assets are the property of Electronic Arts Inc.**
NHL, the NHL Shield and NHL team names and logos are trademarks of the National Hockey League.
Xbox and Xbox Live are trademarks of Microsoft. None of these are included in or licensed by
this project. This is an unofficial, non-commercial fan project. It is **not affiliated with or
endorsed by EA, the NHL or Microsoft in any way**. Please support official releases.
