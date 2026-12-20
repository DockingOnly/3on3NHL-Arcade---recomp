// Small quality-of-life features around the game window: pause while the window is in the
// background, screenshots (F12), the performance overlay (F9) and a one-time hints toast.

#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace rex {
class Runtime;
namespace ui {
class ImGuiDrawer;
class ImmediateDrawer;
}  // namespace ui
}  // namespace rex

namespace nhl3on3 {

// Registers the hotkeys. Called once the ImGui drawer exists (UI thread). `ui_thread` runs
// work later on the UI thread.
void SetupOverlay(rex::ui::ImGuiDrawer* drawer,
                  std::function<void(std::function<void()>)> ui_thread);

// Dock UI's performance overlay on F9 (bind_performance): a frame counter, then the window with
// frame times, pacing and input latency, then off. The mode is saved as performance_overlay; an
// old show_fps = true becomes the counter. Called once the drawers exist (UI thread); the swap
// (dock::perf::FrameSwapped) and the input reads (dock::perf::InputRead) feed it.
void SetupPerformance(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate,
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

// Called by the game's frame swap: blocks while the game is paused in the background. Returns
// whether it waited.
bool WaitWhilePaused();

}  // namespace nhl3on3
