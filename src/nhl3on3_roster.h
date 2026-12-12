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

// A player with a jersey of their own this session (nhl3on3_jersey.cpp).
struct JerseyPlayer {
  std::string last_name;  // in capitals, as the game stores it
  int set;                // wears rendering/jersey/texlib_1_<set>_<set> (or -1)
  bool kit;               // and pants and socks of that set too
  float base[3], trim[3];  // when kit: its body and trim colours (0..1), for the gloves
  bool jersey = false;     // wears the set's jersey (else only its kit)
  bool mop = false;        // a mop for a stick (stick_0_9_*, sticktape_0_9_* blank)
  bool tutu = false;       // a tutu over the pants (pant_0_9_*)
  bool bag = false;        // a bag of bats on the back (jersey_<a>_9_* / _8_* for variants 0 / 1)
};
// Set by ApplyRoster.
const std::vector<JerseyPlayer>& JerseyPlayers();

}  // namespace nhl3on3
