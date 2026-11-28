#pragma once

namespace nhl3on3 {

// Logs the achievements the runtime loaded and every unlock from then on. Call once the game
// module is loaded (the runtime reads the title's achievements then).
void StartAchievements();

}  // namespace nhl3on3
