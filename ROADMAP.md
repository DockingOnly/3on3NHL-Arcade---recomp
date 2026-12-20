# Roadmap

The README's milestones and planned work as one checklist, with where each item stands as of
v1.2.8 (Dec 8, 2026). Anything marked 🟡 is in the code but not
finished or not in a release yet.

Legend: ✅ done · 🟡 started (in the code, not finished or not released) · ⬜ not started

## Graphics and performance

This fork's main goal: running the game sharper, smoother and on modern hardware.

- ✅ **Higher internal resolution.** 2x and 3x show correct text and hold 60 fps in matches
  (ReXGlue patches 0004 and 0008–0010), since 0.1.0-prealpha.4.
- 🟡 **Overall performance, aimed at lighter hardware.** Patch 0011 copies rendered images back
  to the game only when it reads them (about 15 MB less copying a frame), since
  0.1.0-prealpha.7. Since 1.2: the game's waits for the GPU sleep instead of spinning
  (`src/nhl3on3_gpu_wait.cpp`, about one CPU core freed), an Anti-Aliasing row (4X or 2X,
  patch 0015) and Low / Medium / High quality presets in Visual Settings. Shader compiling
  was measured (1.2.2, `hitch_log_ms` logs long frames): shaders compile in the background,
  so a first run with an empty shader cache only adds about 20 ms to the two long frames
  every run has between the warm-up, Starting Lineups and the face-off.
- ⬜ **Above 60 fps.** The game's logic runs at a fixed 60 steps a second, so this needs
  interpolated frames or rendering decoupled from the logic.
- ✅ **Video options in the game's own menu** (Help & Options › Visual), since
  0.1.0-prealpha.6: Fullscreen, VSync, Letterbox, Texture Filtering, Resolution and Upscaling,
  saved to `nhl3on3.toml`, with a restart prompt (also from the pause menu and match setup), a
  rollback and a boot key to reset them.
- ⬜ **DLSS** (and possibly other upscalers) on supported GPUs.
- ✅ **Controller-aware button prompts** (since 1.0.0). With a PlayStation pad connected as the game starts
  (or `button_prompts = "playstation"`), the face buttons, bumpers, triggers, sticks (L/R,
  L3/R3), Start (Options), Back (Create) and Guide (a home button) are redrawn as
  PlayStation ones (`tools/button_prompts.py`). The PS3 art left on the disc is used for the
  controls diagram, the controller icons (`nhlcontrollers.big`, `stdcontroller.big`), the
  loading screen's BUTTON CONTROLS (`05_warmup.big`) and How to Play's diagrams
  (`helpscreen.big`): those movies' PS3 checks are patched, the other PS3 checks (saves,
  input, online) are not. The controller on the "ADVANCE" banner and the other Xbox pad
  icons are repainted or pointed at the PS3 pad. Checked in game (menus, help bar, team
  select, lineups, loading screen, ADVANCE banner, pause menu, How to Play); How to Play's
  skill-stick page is not checked yet. Still Xbox art: the D-pad, which looks alike on both pads. The choice is
  made once at startup.

## Achievements

- ✅ **The 12 achievements (200G)** load from the game's own data, with names, descriptions
  and icons. Unlocks are saved to `Documents\nhl3on3\achievements\` and kept between sessions.
  The game's **Achievements** menu item and **F7** open the overlay; an unlock shows a toast.
- ✅ **Logging** (`src/nhl3on3_achievements.cpp`): what is earned at startup, and every award
  the game makes, so a tester's log shows where an unlock went missing.
- ✅ **Confirmed in real matches:** achievements, the online ones included, unlock in play.
- ✅ **Overlays sized for the screen** (ReXGlue patch 0012), since 0.1.0-prealpha.7: the
  achievements list, pop-ups and other overlays grow with the window (2x at 4K) with sharp
  text, and `ui_scale` in `nhl3on3.toml` overrides it.

## Quality of life

All since 1.2.8:

- ✅ **Pauses in the background** (`pause_on_focus_loss`, `src/nhl3on3_overlay.cpp`): the frame
  swap waits and the sound is muted while the window isn't in front; never in online play.
- ✅ **F12 screenshots** of the game's own picture at its internal resolution (2560×1440 at 2x)
  to `Documents\nhl3on3\screenshots\`, and a Screenshots link in the launcher.
- ✅ **F9 frame-rate counter** (`show_fps`, remembered) and a one-time hotkey hint at the first start.
- ✅ **Discord Rich Presence** (`src/nhl3on3_discord.cpp`): menus, match or online with a timer
  and the roster edition, from the front end's state manager, over Discord's local pipe. Uses
  the project's Discord application (`discord_app_id`); `discord_presence = false` turns it off.

## Online play

The game's online mode used Xbox Live sign-in plus EA's Blaze servers, both of which are gone.
The plan is to report a signed-in profile to the game and point it at a community server.

- ✅ **Report a signed-in Xbox LIVE profile and emulate XNet** (`src/nhl3on3_net.cpp`). Off
  until the player sets `online = true` in `nhl3on3.toml`.
- 🟡 **Matchmaking and gameplay through a community server:** a tunnel client, a lockstep relay
  (`src/nhl3on3_lockstep_relay.cpp`) and a team lobby (`src/nhl3on3_team_lobby.cpp`), using
  `nhl3on3-turtle.fly.dev` by default, so no port forwarding is needed. Ported from
  startupandhold/3on3ArcadeRecomp (MIT), which reports a full 1v1 played end to end.
- ✅ **Our own dedicated server.** Upstream's server (`server/`, MIT) is in the repo and in
  releases, with a setup for a free Oracle Cloud ARM instance (`server/deploy/oracle/`) and
  for hosting on your own PC over Tailscale (`server/deploy/windows/`). A ranked 1v1 between
  two PCs played through on a Tailscale-hosted server (1.1). `online_server` still defaults to upstream's
  `nhl3on3-turtle.fly.dev`.
- ✅ **Matches start whoever hosts.** A console that asked for its XUID before the lobby
  sent it kept a zero XUID in its match session, so it could neither host (no session was
  published) nor join (stuck searching); the session now gets the profile's XUID.
- 🟡 **Team play screens.** Select Sides and Starting Lineups are patched in and answered by
  the team lobby (1.1), but the other console can still drop out at Starting Lineups.
- ✅ **Earnable online achievements.** *Let's Play* (play an online game) and *Team Player*
  (play a quick ranked match with 2 guests), confirmed in online play.
- ✅ **Ship it.** 1.1, with Tailscale steps in the README.

## 2026-27 edition

Current rosters built into the game rather than installed as a mod.

- ✅ **2026-27 rosters** (optional since 1.2.5; the default up to 1.2.4) for the 43 arcade-star
  slots, shipped as a `roster.json`.
  The loader (`src/nhl3on3_roster.cpp`, `ApplyRoster`) runs at every startup right after the
  front-end patch, so a rebuilt `data0.big` (new patch, or a button-prompt switch) gets the
  roster back straight away. The 43-player `roster/roster.json` covers (all 32 teams; VGK
  and SEA players use stand-in team codes, real team in `nhl_team`). Players with no portrait
  get `roster/headshots/_silhouette.png`; original stars keeping their own slot (Crosby,
  Ovechkin) keep their 2009 portrait. The release zip ships `roster/` since 1.0.0.
- ✅ **Classic 2008-09 rosters** (since 1.0.0; the default since 1.2.5, and the first start of
  1.2.5 moves an older `current` config over once, recorded as `roster_original_default`):
  the Rosters row in the game's Help & Options > Settings > Visual Settings (borrowed Dynasty
  Starting Rosters row, `src/nhl3on3_video_settings.cpp`) sets `roster_edition` in `nhl3on3.toml`, and the game applies it at the next start. It moved
  there from the launcher, which RecompLauncher's `--play` never shows. It's the only control
  that changes the roster.
- ✅ **Your own portraits** (since 1.0.0): a PNG in `roster/headshots-user/` named like a shipped headshot
  wins over it, in your copy only (never packed, not part of the online roster id).
- ⬜ **Current teams:** Winnipeg and Utah in place of Atlanta and Phoenix, plus Seattle and Vegas.
- ⬜ **Portraits** from openly licensed photos (credited). The neutral silhouette fallback is in.
- 🟡 **Secret players:** Happy, KC and Toxie, each in a star's slot with no helmet, unlocked
  with a controller code or an achievement (wins aren't counted yet). Their own painted faces
  are in, KC's mask is a hard shell on his head, and all three have lineup portraits.
  Still to come: hair, then their gear (the tutu, the mop and the golf bag).

## Carried over from upstream

- ✅ **Menu patching and saved options:** the front-end patcher (`tools/ui_mod.py`, applied to
  your copy at startup), options saved to `nhl3on3.toml`, and **Quit Game** as the main
  menu's last item.
- ⬜ **Mods:** custom rosters, new team logos and artwork, more than the original 43 selectable
  players, and new uses for the Xbox Live menu. Mods contain only changes applied to your own
  copy, never EA's files.

## Launcher

- ✅ Sets the game up from your XBLA package.
- ✅ **Listed on RecompLauncher** as `3on3nhl-arcade-recomp` (since 1.2.4): `recomplauncher.json`
  drives its Easy Setup (`--prepare`), start (`--play`), settings page, crash message (exit code 3)
  and folders. It validates against RecompLauncher's schema.
- ⬜ Installing and choosing mods.
- ✅ **An achievements page** that works without starting the game (since 1.2.8): the game writes
  its list and icons next to the saved unlocks at every start (`58410975.list.json`), and
  **Achievements** under the Play button shows them with unlock dates (Dock UI's page,
  `AchievementsView`, since the launcher moved onto it).
- 🟡 **Dock UI's look** (branch `claude/dock-wpf-launcher`, not tried on Windows yet): the launcher
  builds on Dock UI's WPF library (`thirdparty/dock-ui`, `Dock.Wpf`) as nbajam's does. Frosted
  glass cards over a dark backdrop with the ice blue and the goal light, Dock's buttons and type,
  its achievements page in place of the launcher's own, and toasts for a finished or failed
  build, a new release, "you're up to date" and a finished update.
- ✅ **Updates itself** (since 1.2.7): the Play screen says when a newer version is out, and
  **Update now** (or **Check for updates** in the title bar) downloads the release from GitHub,
  checks its checksum, installs it in place with a rollback if a file is in use, restarts and
  offers the rebuild (`launcher/Updater.cs`). Off under RecompLauncher, which updates the game
  itself.
- ✅ A **Reset video settings** button. Other settings move into the game's own menu.
- ✅ **Report a problem:** one zip with the latest logs, the newest crash report, the settings file
  and the PC's Windows, CPU, memory and GPU. The game writes a crash report when it goes down.

## Platforms

- Windows is the focus. Android is dropped.
- ⬜ Linux support, possibly later.
