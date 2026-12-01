3 on 3 NHL Arcade - PC port
===========================

This is a native PC port of 3 on 3 NHL Arcade (Xbox 360, XBLA). It contains no game
code or data: you need your own copy of the game's Xbox Live Arcade package. The
launcher builds the PC version from your copy, on your PC. Nothing is uploaded.

This is version 1.0: the whole offline game, with 2026-27 rosters. Online play
comes in the next update. If you find a bug, include the version shown in the
launcher and the files in the logs folder when you report it.

Setup
-----
1. Unzip this folder somewhere you can write to (not Program Files), such as
   Documents or another drive.
2. Run "NHL 3on3 Launcher.exe".
3. Drop your game onto the launcher window, or use "Browse for file" /
   "Choose folder". Any of these works:
     - the whole "58410975" folder,
     - the package file inside 58410975\000D0000\ (its name is a long string of
       letters and digits),
     - an already unpacked copy (a folder with default.xex in it).
   A package next to the launcher is found on its own.
4. Click "Build game". The launcher checks your copy, unpacks it into a "game"
   folder, recompiles it and builds nhl3on3.exe. This takes about 5-30 minutes,
   once, and you can keep using your PC meanwhile.
   The game is compiled with Microsoft's free C++ Build Tools. If they aren't
   installed, the launcher installs them first: Windows asks for permission and
   Microsoft's installer shows its progress (a few GB to download, about 10 GB on
   disk). The build also needs about 4 GB free on your system drive while it runs.
5. Click Play. Afterwards you can also start nhl3on3.exe directly.

If the build stops, the launcher shows why. "Try again" picks up where it
stopped; the full log is logs\build.log.

Keep the "buildkit" folder: the launcher needs it to rebuild the game, for
example after you update to a new release.

Controls
--------
Xbox and PlayStation controllers work. If a PlayStation controller is not detected,
close Steam (Steam Input can take over the controller) and start the game again.

Rosters and portraits
---------------------
The game uses the 2026-27 rosters in the roster folder: 43 of today's NHL stars.
The game writes them into your copy every time it starts; the original files are
kept. To play with the original 2008-09 players, turn on "Switch to the original
2008-09 rosters" in the launcher (or set roster_edition = "original" in
nhl3on3.toml). The change applies the next time the game starts.

New players show a neutral silhouette. To use your own portrait for a player, put
a PNG in roster\headshots-user\ named like that player's "headshot" in
roster\roster.json (for example mcdavid.png). Any landscape picture works;
934 x 506 pixels looks best. Your portraits only change your copy of the game.

Achievements
------------
Choose Achievements in the main menu, or press F7 in-game, to see them. Unlocks are saved in Documents\nhl3on3\achievements.
The two online achievements (Let's Play, Team Player) can be earned once online
play arrives in the next update.

Settings
--------
nhl3on3.toml holds the settings the game needs; command-line flags override it.

Video settings are in the game: Help and Options > Settings > Visual Settings has
Fullscreen, VSync, Letterbox, Texture Filtering, Resolution and Upscaling. Changes
are saved to nhl3on3.toml. Resolution and Upscaling apply the next time the game
starts.

Resolution 2X renders at 2560x1440 instead of 1280x720, and 3X at 3840x2160. In
testing on a fast recent graphics card, 2X and 3X both hold 60 fps. Press F3
in-game to show the frame rate.

If a video setting stops the game from starting: if the game doesn't reach its main
menu after you change Resolution or Upscaling, the next start goes back to the
previous values on its own. To put every video setting back to its default, hold
Shift (or LB + RB on a controller) while the game starts.

Known issues
------------
- Online play (Online Multiplayer menu) is not available yet; it comes in the
  next update. This version contacts no server.

Licenses are in the licenses folder.

Legal
-----
This is an unofficial fan project. It is not affiliated with or endorsed by
Electronic Arts, EA Sports, the NHL or Microsoft. 3 on 3 NHL Arcade and all of
its assets belong to Electronic Arts; NHL names and logos are trademarks of the
National Hockey League. No game files are included.
