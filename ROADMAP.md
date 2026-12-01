# Roadmap

The README's milestones and planned work as one checklist, with where each item stands as of
`59bb720` (Nov 28, 2026) on `release/0.1.0-prealpha`. The latest release is
v0.1.0-prealpha.7, so anything marked 🟡 is in the code but not in a release yet, or not finished.

Legend: ✅ done · 🟡 started (in the code, not finished or not released) · ⬜ not started

## Graphics and performance

This fork's main goal: running the game sharper, smoother and on modern hardware.

- ✅ **Higher internal resolution.** 2x and 3x show correct text and hold 60 fps in matches
  (ReXGlue patches 0004 and 0008–0010), since 0.1.0-prealpha.4.
- 🟡 **Overall performance, aimed at lighter hardware.** Patch 0011 copies rendered images back
  to the game only when it reads them (about 15 MB less copying a frame), since
  0.1.0-prealpha.7. More is still to do, such as an option to lower the anti-aliasing.
- ⬜ **Above 60 fps.** The game's logic runs at a fixed 60 steps a second, so this needs
  interpolated frames or rendering decoupled from the logic.
- ✅ **Video options in the game's own menu** (Help & Options › Visual), since
  0.1.0-prealpha.6: Fullscreen, VSync, Letterbox, Texture Filtering, Resolution and Upscaling,
  saved to `nhl3on3.toml`, with a restart prompt (also from the pause menu and match setup), a
  rollback and a boot key to reset them.
- ⬜ **DLSS** (and possibly other upscalers) on supported GPUs.
- 🟡 **Controller-aware button prompts.** With a PlayStation pad connected as the game starts
  (or `button_prompts = "playstation"`), the face buttons, bumpers, triggers, sticks (L/R,
  L3/R3), Start (Options), Back (Create) and Guide (a home button) are redrawn as
  PlayStation ones (`tools/button_prompts.py`). The PS3 art left on the disc is used for the
  controls diagram, the controller icons (`nhlcontrollers.big`, `stdcontroller.big`), the
  loading screen's BUTTON CONTROLS (`05_warmup.big`) and How to Play's diagrams
  (`helpscreen.big`): those movies' PS3 checks are patched, the other PS3 checks (saves,
  input, online) are not. The controller on the "ADVANCE" banner and the other Xbox pad
  icons are repainted or pointed at the PS3 pad. Checked in game (menus, help bar, team
  select, lineups, loading screen, ADVANCE banner, pause menu, How to Play); How to Play's
  skill-stick page is not checked yet. Not released yet. Still Xbox art: the D-pad, which looks alike on both pads. The choice is
  made once at startup.

## Achievements

- ✅ **The 12 achievements (200G)** load from the game's own data, with names, descriptions
  and icons. Unlocks are saved to `Documents\nhl3on3\achievements\` and kept between sessions.
  The game's **Achievements** menu item and **F7** open the overlay; an unlock shows a toast.
- ✅ **Logging** (`src/nhl3on3_achievements.cpp`): what is earned at startup, and every award
  the game makes, so a tester's log shows where an unlock went missing.
- ⬜ **Confirm an unlock earned in a real match.** The path from the game to the save is traced
  and the save and toast are tested, but no achievement has been earned in play yet.
- ✅ **Overlays sized for the screen** (ReXGlue patch 0012), since 0.1.0-prealpha.7: the
  achievements list, pop-ups and other overlays grow with the window (2x at 4K) with sharp
  text, and `ui_scale` in `nhl3on3.toml` overrides it.

## Online play

The game's online mode used Xbox Live sign-in plus EA's Blaze servers, both of which are gone.
The plan is to report a signed-in profile to the game and point it at a community server.

- 🟡 **Report a signed-in Xbox LIVE profile and emulate XNet** (`src/nhl3on3_net.cpp`). Off in
  releases (`online = false` in `nhl3on3.toml`).
- 🟡 **Matchmaking and gameplay through a community server:** a tunnel client, a lockstep relay
  (`src/nhl3on3_lockstep_relay.cpp`) and a team lobby (`src/nhl3on3_team_lobby.cpp`), using
  `nhl3on3-turtle.fly.dev` by default, so no port forwarding is needed. Ported from
  startupandhold/3on3ArcadeRecomp (MIT), which reports a full 1v1 played end to end.
- ⬜ **Team play screens.** Upstream's Select Sides and Starting Lineups patches wait for the
  team lobby to answer their requests.
- ⬜ **Earnable online achievements.** *Let's Play* (play an online game) and *Team Player*
  (play a quick ranked match with 2 guests).
- ⬜ **Ship it.** Update the README's feature table and Online section, and release.

## 2026-27 edition

Current rosters built into the game rather than installed as a mod.

- 🟡 **2026-27 rosters by default** for the 43 arcade-star slots, shipped as a `roster.json`.
  The loader (`src/nhl3on3_roster.cpp`, `ApplyRoster`) runs at every startup right after the
  front-end patch, so a rebuilt `data0.big` (new patch, or a button-prompt switch) gets the
  roster back straight away. A draft 43-player `roster/roster.json` exists (all 32 teams; VGK
  and SEA players use stand-in team codes, real team in `nhl_team`). Players with no portrait
  get `roster/headshots/_silhouette.png`; original stars keeping their own slot (Crosby,
  Ovechkin) keep their 2009 portrait. Still to do: ship `roster/` in the release zip.
- 🟡 **Classic 2008-09 rosters:** the launcher's "Switch to the original 2008-09 rosters"
  switch sets `roster_edition = "original"` in `nhl3on3.toml`, and the game puts its own
  rosters back at the next start. It's the only control that changes the roster.
- 🟡 **Your own portraits:** a PNG in `roster/headshots-user/` named like a shipped headshot
  wins over it, in your copy only (never packed, not part of the online roster id).
- ⬜ **Current teams:** Winnipeg and Utah in place of Atlanta and Phoenix, plus Seattle and Vegas.
- ⬜ **Portraits** from openly licensed photos (credited). The neutral silhouette fallback is in.
- ⬜ **Secret players** unlocked with a controller code, an achievement or a number of wins.

## Carried over from upstream

- ✅ **Menu patching and saved options:** the front-end patcher (`tools/ui_mod.py`, applied to
  your copy at startup), options saved to `nhl3on3.toml`, and **Quit Game** as the main
  menu's last item.
- ⬜ **Mods:** custom rosters, new team logos and artwork, more than the original 43 selectable
  players, and new uses for the Xbox Live menu. Mods contain only changes applied to your own
  copy, never EA's files.

## Launcher

- ✅ Sets the game up from your XBLA package (in the pre-alpha releases).
- ⬜ Installing and choosing mods.
- ⬜ An achievements page that works without starting the game.
- ⬜ Update checks for new releases.
- ⬜ A **Reset video settings** button. Other settings move into the game's own menu.

## Platforms

- Windows is the focus. Android is dropped.
- ⬜ Linux support, possibly later.
