#pragma once

#include <filesystem>

namespace nhl3on3 {

// Logs the achievements the runtime loaded and every unlock from then on. Call once the game
// module is loaded (the runtime reads the title's achievements then).
// Also writes the list and icons next to the saved unlocks in `user_data_root`/achievements
// (58410975.list.json, icons/<image>.png), so the launcher can show them without the game.
void StartAchievements(const std::filesystem::path& user_data_root);

}  // namespace nhl3on3
