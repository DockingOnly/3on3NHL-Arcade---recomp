// Small quality-of-life features around the game window: pause while the window is in the
// background, screenshots (F12), a frame-rate counter (F9) and a one-time hints toast.

#pragma once

#include <filesystem>
#include <functional>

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

// The game window gained or lost focus (UI thread).
void OnFocusChanged(bool focused);

// Called by the game's frame swap: blocks while the game is paused in the background.
void WaitWhilePaused();

}  // namespace nhl3on3
