// Unlocking the secret players (roster.json "secret_players"; the roster loader applies the
// unlocked ones at the next start, nhl3on3_roster.cpp).

#pragma once

#include <string>

namespace nhl3on3 {

// Unlocks the secret players whose achievement is already earned. Call once the runtime
// has loaded the achievements and the roster loader has run.
void StartSecretUnlocks();

// An achievement was just unlocked (its title as the title data names it, "Over And Out").
void OnAchievementUnlocked(const std::string& title);

}  // namespace nhl3on3
