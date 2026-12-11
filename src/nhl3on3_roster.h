#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace nhl3on3 {

// If roster/roster.json is found beside the executable (or in a parent) and
// roster/headshots/ has images for it, edits the extracted game so those
// players are on the arcade switch list. No-op once that exact roster and
// the current front-end patch are already applied; re-applies after the
// front-end patch rebuilds data0.big. With roster_edition = "original" it
// puts the game's own rosters back instead. Must run after ApplyUiPatches
// and before the runtime opens the game files.
void ApplyRoster(const std::filesystem::path& game_dir);

// Short id shared in the team-play lobby. "stock" when no custom roster and no
// secret player is applied; otherwise a content hash of version.txt +
// roster.json + headshots (+ the applied secret players and their textures).
// Peers that disagree will desync if they start a match.
std::string RosterOnlineId();

// A secret player from roster.json, as ApplyRoster found it.
struct SecretPlayer {
  std::string id;      // what unlocked_secrets stores
  std::string name;    // as shown in the game ("KC")
  std::string method;  // how it's unlocked: "code", "achievement" or "wins"
  std::string value;   // the code ("UP UP ..."), achievement ("overandout") or wins ("10")
  std::string hint;
  bool applied = false;  // in the game this session (unlocked, enabled, applied)
};

// Every secret player in roster.json (empty if there are none). Set by ApplyRoster.
const std::vector<SecretPlayer>& SecretPlayers();

// Last names, in capitals as the game stores them, of the players drawn without a
// helmet this session (nhl3on3_helmets.cpp). Set by ApplyRoster.
const std::vector<std::string>& NoHelmetNames();

}  // namespace nhl3on3
