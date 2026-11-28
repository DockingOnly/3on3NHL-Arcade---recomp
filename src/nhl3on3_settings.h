#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace nhl3on3 {

struct ConfigRepair {
  std::string message;  // for the log; empty if the file needed nothing
  bool fixed = false;   // the file was rewritten and now loads
};

// Before the runtime loads the config: a key given more than once in a table
// (a hand edit) makes the whole file fail to load, so each such key is kept
// once, with its last value, where it first appears. A file that loads, or
// fails for another reason, is left alone.
ConfigRepair RepairConfigFile(const std::filesystem::path& path);

// The config file game_settings is written back to when an option changes.
void SetConfigPath(const std::filesystem::path& path);

// Writes `key = toml_value` into that file (toml_value is TOML: true, 3,
// "fsr"), replacing the key's line or adding one; the rest is left alone.
void SaveConfigValue(std::string_view key, std::string_view toml_value);

// Removes the key's line from that file, so the setting is back at its default
// next time.
void RemoveConfigValue(std::string_view key);

// In an online game every console runs the same simulation, so options
// (CPU difficulty, rules, ...) must agree; nothing sends one console's to the
// others. While true, the options game_settings changed are back at the
// game's defaults, the same on every console; false restores the saved ones.
// Takes effect the next time the game uses its settings.
void UseDefaultGameSettings(bool use_defaults);

}  // namespace nhl3on3
