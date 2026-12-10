// Small quality-of-life features around the game window: pause while the window is in the
// background, screenshots (F12), a frame-rate counter (F9) and a one-time hints toast.

#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace rex {
class Runtime;
namespace ui {
class ImGuiDrawer;
}  // namespace ui
}  // namespace rex

namespace nhl3on3 {

// Registers the hotkeys. Called once the ImGui drawer exists (UI thread). `ui_thread` runs
// work later on the UI thread.
void SetupOverlay(rex::ui::ImGuiDrawer* drawer,
                  std::function<void(std::function<void()>)> ui_thread);

// The runtime (for screenshots and audio) and where screenshots go
// (Documents\nhl3on3\screenshots). Called once the runtime is set up.
void SetOverlayRuntime(rex::Runtime* runtime, const std::filesystem::path& user_data_root);

// Shows the hints toast if this config has never shown it. UI thread.
void ShowFirstRunHints();

// Shows `text` as a toast for `seconds` (from any thread). {KEY} in the text draws a key cap.
void ShowNotice(std::string text, int seconds = 6);

// The same in the reward colour, with `caption` above it, for something the player earned.
void ShowUnlockNotice(std::string caption, std::string text, int seconds = 8);

// The game window gained or lost focus (UI thread).
void OnFocusChanged(bool focused);

// Called by the game's frame swap: blocks while the game is paused in the background.
void WaitWhilePaused();

}  // namespace nhl3on3
