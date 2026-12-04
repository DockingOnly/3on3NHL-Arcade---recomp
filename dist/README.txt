3 on 3 NHL Arcade - PC port
===========================

This is a native PC port of 3 on 3 NHL Arcade (Xbox 360, XBLA). It contains no game
code or data: you need your own copy of the game's Xbox Live Arcade package. The
launcher builds the PC version from your copy, on your PC. Nothing is uploaded.

This is version 1.2.6: the whole offline game, with the original 2008-09 rosters
or today's 2026-27 ones, and online play through a server one of you runs over
Tailscale (see "Online play" below).
If you find a bug, click "Report a problem" at the top of the launcher: it saves
one zip with the logs, the newest crash report and your PC's details. Attach it
to a new issue at
https://github.com/DockingOnly/3on3NHL-Arcade---recomp/issues/new

Setup
-----
1. Unzip this folder somewhere you can write to (not Program Files), such as
   Documents or another drive.
   Tip: before unzipping, right-click the downloaded zip, choose Properties,
   tick "Unblock" and click OK. Then Windows SmartScreen doesn't warn about the
   launcher. (Otherwise click "More info", then "Run anyway": the launcher isn't
   code-signed yet.)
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
example after an update.

Updates
-------
The launcher asks GitHub for a new release when it opens (at most twice a day)
and shows "Version X is out" when there is one; "Check for updates" at the top
asks right away. "Update now" downloads the release, checks it against the
checksum GitHub lists, installs it in this folder and restarts the launcher,
which then offers to rebuild the game (5-30 minutes). Your game folder,
nhl3on3.toml, achievements and your own portraits (roster\headshots-user) stay
as they are, and the game you built keeps working until you rebuild. Close the
game before updating. To stop the automatic check, set "CheckForUpdates": false
in launcher.json. Updating by hand works too: unzip the new release over this
folder and click "Rebuild now" on the launcher's main screen.

Controls
--------
Xbox and PlayStation controllers work, also while Steam is running.

Rosters and portraits
---------------------
The game plays with its own 2008-09 rosters by default. For the 2026-27 rosters
in the roster folder (43 of today's NHL stars), set Help & Options > Settings >
Visual Settings > Rosters to 2026-27 in the game (or set roster_edition =
"current" in nhl3on3.toml). The change applies the next time the game starts;
the game then writes the new rosters into your copy at every start, and the
original files are kept.

With the 2026-27 rosters, new players show a neutral silhouette. To use your own
portrait for a player, put a PNG in roster\headshots-user\ named like that
player's "headshot" in roster\roster.json (for example mcdavid.png). Any
landscape picture works; 934 x 506 pixels looks best. Your portraits only change
your copy of the game, and only show with the 2026-27 rosters.

Achievements
------------
Choose Achievements in the main menu, or press F7 in-game, to see them. Unlocks are saved in Documents\nhl3on3\achievements.
The two online achievements (Let's Play, Team Player) are earned in online play.

Online play
-----------
One player (the host) runs the server in the "server" folder on their PC, and
everyone reaches it over Tailscale (https://tailscale.com), a free private
network. Nobody forwards ports. Quick Ranked Versus Play (1 vs 1) works; Online
Team Play and Create Session / Custom Match are experimental (the other player
can drop out at Starting Lineups).

The host, once:
1. Install Tailscale (https://tailscale.com/download) and sign in. Install
   Python 3.9 or newer (https://www.python.org/downloads/, tick "Add python.exe
   to PATH").
2. Open PowerShell as administrator in this folder and run:
     powershell -ExecutionPolicy Bypass -File server\deploy\windows\open-firewall.ps1
   It allows the server's ports from Tailscale addresses only.
3. In the Tailscale admin console (https://login.tailscale.com/admin/machines),
   open your PC's "..." menu > Share... and send the link to each player. Share
   only with people you trust.

Each player, once:
4. Install Tailscale, sign in with your own account and open the host's share
   link. The host's PC shows up with a 100.x.y.z address.

Every time you play:
5. The host runs, in a normal PowerShell window in this folder:
     powershell -ExecutionPolicy Bypass -File server\deploy\windows\start-server.ps1
   It prints the 100.x.y.z address to use. Keep the window open; Ctrl+C stops it.
6. Everyone, the host too: click "Settings file" in the launcher (nhl3on3.toml)
   and set
     online = true
     online_server = "100.x.y.z"      (the address the server printed)
     online_tunnel = true
     online_gamertag = "YourName"     (up to 15 characters, different for each)
   then save and start the game.
7. Main menu > Online Multiplayer > Quick Ranked Versus Play on both PCs.

If it doesn't connect: check both PCs show Tailscale as connected, then run
  python server\selftest.py 100.x.y.z
from the player's PC while nobody is playing; it should end with PASS. Send the
logs folder and what the server window showed when you report a problem.
server\README.md has more, including hosting on a free Oracle Cloud server.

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
- Online play is off until you turn it on (online = true and a server address in
  nhl3on3.toml, see "Online play" above). Online Team Play and Create Session are
  experimental; Quick Ranked Versus Play (1 vs 1) is the mode that works.
- The launcher isn't code-signed yet, so SmartScreen may warn about it. See the
  Unblock tip in Setup step 1. The game itself is built on your PC and never
  gets the warning.
- The launcher checks GitHub for a newer release at most twice a day (see
  "Updates" above). To turn that off, set "CheckForUpdates": false in
  launcher.json.

Licenses are in the licenses folder.

Legal
-----
This is an unofficial fan project. It is not affiliated with or endorsed by
Electronic Arts, EA Sports, the NHL or Microsoft. 3 on 3 NHL Arcade and all of
its assets belong to Electronic Arts; NHL names and logos are trademarks of the
National Hockey League. No game files are included.
