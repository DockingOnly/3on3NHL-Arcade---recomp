// Discord Rich Presence: "In the menus" / "In a match" on the player's Discord profile.

#pragma once

#include <string>
#include <string_view>

namespace nhl3on3 {

// Starts the presence thread when discord_presence is on and discord_app_id is set. It talks
// to the Discord desktop app over its local pipe and quietly retries while Discord is closed.
void StartDiscordPresence();

// A front-end trace line (nhl3on3_ui.cpp). The state manager's "OnStateActivated = X" lines
// say whether the game is in the menus or a match.
void OnFrontEndTrace(std::string_view text);

// The front end's current state as the traces last said: "BootflowState", "MenuState",
// "GameState" (a match), "LoginState", ...
std::string FrontEndState();

}  // namespace nhl3on3
