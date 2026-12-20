// nhl3on3 - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <filesystem>
#include <functional>
#include <optional>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/achievement_manager.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/window.h>

#include "dock/dock_achievements.h"
#include "dock/dock_perf.h"
#include "dock/dock_performance.h"
#include "dock/dock_toasts.h"
#include "dock/dock_ui.h"
#include "kernel_stubs.h"
#include "nhl3on3_achievements.h"
#include "nhl3on3_crash.h"
#include "nhl3on3_discord.h"
#include "nhl3on3_frame_rate.h"
#include "nhl3on3_overlay.h"
#include "nhl3on3_roster.h"
#include "nhl3on3_secrets.h"
#include "nhl3on3_settings.h"
#include "nhl3on3_ui_patch.h"
#include "nhl3on3_video_settings.h"

class Nhl3on3App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Nhl3on3App>(new Nhl3on3App(ctx, "nhl3on3",
        PPCImageConfig));
  }

  // Use the Xenos GPU plugin unless --gpu_plugin says otherwise.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    if (config.gpu_plugin.empty()) {
      config.gpu_plugin = "xenos";
    }
  }

  // Find the game files when --game_data_root is not given: a "game" folder next to the
  // executable (release layout), else "game/extracted" in any parent folder (repo layout).
  // In-game options are saved to the config file (nhl3on3.toml next to the executable unless
  // given), see nhl3on3_settings.cpp.
  // The runtime loads the config right after this, so a key given twice (which would make it
  // ignore the whole file) is mended here; it is logged once logging is up.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    nhl3on3::SetConfigPath(paths.config_path);
    config_path_ = paths.config_path;
    config_repair_ = nhl3on3::RepairConfigFile(paths.config_path);
    if (!paths.game_data_root.empty()) {
      return;
    }
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (std::filesystem::exists(exe_dir / "game" / "default.xex")) {
      paths.game_data_root = exe_dir / "game";
      return;
    }
    for (auto dir = exe_dir; dir.has_parent_path() && dir != dir.parent_path();
         dir = dir.parent_path()) {
      if (std::filesystem::exists(dir / "game" / "extracted" / "default.xex")) {
        paths.game_data_root = dir / "game" / "extracted";
        return;
      }
    }
  }

  // The config is loaded and the window and renderer do not exist yet: crash reports
  // (nhl3on3_crash.cpp), then the boot key's reset,
  // or the rollback of restart-only video settings that never reached the main menu
  // (nhl3on3_video_settings.cpp).
  void OnPostInitLogging() override {
    nhl3on3::InstallCrashHandler();
    if (!config_repair_.message.empty()) {
      REXLOG_WARN("[settings] {}", config_repair_.message);
    }
    nhl3on3::StartVideoSettings(config_path_, nhl3on3::BootKeyHeld());
    if (config_repair_.fixed) {
      nhl3on3::SetMenuNotice("NHL3ON3.TOML HAD A SETTING TWICE: THE LAST ONE IS KEPT");
    }
  }

  // Patch the front-end screens in data0.big, then apply the roster on top (or put the
  // original rosters back), before the runtime opens the game files (logging is up by now;
  // see nhl3on3_ui_patch.cpp and nhl3on3_roster.cpp).
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)>) override {
    nhl3on3::ApplyUiPatches(defaults.game_data_root);
    nhl3on3::ApplyRoster(defaults.game_data_root);
    return defaults;
  }

  // The game's Achievements menu item opens the achievements overlay, the same as its hotkey
  // (bind_achievements, F7 by default).
  void OnPostSetup() override {
    SetGuestFrameStats(nhl3on3::GuestFrameStats);
    nhl3on3::SetOverlayRuntime(runtime(), user_data_root());
    nhl3on3::SetAchievementsOpener([this] { ToggleAchievements(); });
    // Toasts (Dock UI, thirdparty/dock-ui) wait for the game's first frame.
    dock::SetupToasts(
        imgui_drawer(), immediate_drawer(), runtime(),
        [this](std::function<void()> work) { app_context().CallInUIThreadDeferred(std::move(work)); },
        [] { return nhl3on3::GuestFrameStats().frame_count > 0; });
    // The performance overlay (F9): frame counter, then the window with frame times, pacing and
    // input latency (nhl3on3_overlay.cpp).
    nhl3on3::SetupPerformance(
        imgui_drawer(), immediate_drawer(),
        [this](std::function<void()> work) { app_context().CallInUIThreadDeferred(std::move(work)); });
    // The SDK's rule for when the game reads its controllers (not while the window is in the
    // background or an overlay has the mouse), which also marks each read for the performance
    // window's input latency. The drivers ask it on every controller read.
    if (auto* input = static_cast<rex::input::InputSystem*>(runtime()->input_system());
        input && imgui_drawer()) {
      input->SetActiveCallback([this] {
        dock::perf::InputRead();
        if (rex::ui::Window* w = window(); w && !w->HasFocus()) {
          return false;
        }
        return !imgui_drawer()->GetIO().WantCaptureMouse;
      });
    }
    // Window changes from the Visual settings rows (fullscreen) run on the UI thread.
    nhl3on3::SetUiThreadCaller(
        [this](std::function<void()> work) { app_context().CallInUIThreadDeferred(std::move(work)); });
    // The mouse cursor stays out of the way while playing with a controller: hidden from the
    // start, shown again when the mouse moves, hidden after 2 s without mouse movement.
    // Mouse-and-keyboard capture (mnk_mode) hides it and restores this when released.
    app_context().CallInUIThreadDeferred([this] {
      if (rex::ui::Window* w = window()) {
        w->SetCursorAutoHideDelayMs(2000);
        w->SetCursorVisibility(rex::ui::Window::CursorVisibility::kAutoHidden);
      }
    });
  }

  // The runtime has read the title's achievements and the saved unlocks by now. The hotkey
  // hints show once per config, from the game's first frame (nhl3on3_overlay.cpp).
  void OnPreLaunchModule() override {
    achievements().RegisterNotificationCallback(
        [](const rex::system::AchievementEvent& event) { dock::ShowAchievement(event.achievement); });
    nhl3on3::StartAchievements(user_data_root());
    nhl3on3::StartSecretUnlocks();
    nhl3on3::ShowFirstRunHints();
    nhl3on3::StartDiscordPresence();
  }

  // Screenshots (F12) and the paused banner.
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    nhl3on3::SetupOverlay(drawer, [this](std::function<void()> work) {
      app_context().CallInUIThreadDeferred(std::move(work));
    });
  }

  // The game pauses while its window is in the background (pause_on_focus_loss).
  void OnWindowFocusChanged(bool focused) override { nhl3on3::OnFocusChanged(focused); }

  // --- Dock UI (thirdparty/dock-ui): the overlays' shared look --------------------------------------

  // Segoe UI in four faces, baked at the UI scale (this runs again when the scale changes).
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    dock::SetTheme({.product = "NHL 3on3 Arcade"});
    dock::AddFonts(atlas);
  }

  // The achievements list (F7, or the game's Achievements menu item).
  std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override {
    if (!runtime() || !runtime()->kernel_state() || !imgui_drawer() || !immediate_drawer()) {
      return nullptr;
    }
    return std::make_unique<dock::AchievementsPanel>(
        imgui_drawer(), immediate_drawer(), runtime(), &achievements(),
        [this] { ToggleAchievements(); }, rex::cvar::GetFlagByName("bind_achievements"));
  }

  // Unlock toasts come from dock::ShowAchievement (OnPreLaunchModule) instead of the SDK's
  // dialog, which would stay attached (and the UI layer drawn) all game long.
  std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementNotificationDialog()
      override {
    return nullptr;
  }

  void OnShutdown() override {
    dock::ShutdownPerformanceOverlay();
    dock::ShutdownToasts();
  }

 private:
  // The SDK owns the achievements overlay and toggles it with its hotkey, so opening or closing
  // it from elsewhere presses that key (on the UI thread's next turn).
  void ToggleAchievements() {
    app_context().CallInUIThreadDeferred([] {
      rex::ui::KeyEvent press(nullptr,
                              rex::ui::ParseVirtualKey(rex::cvar::GetFlagByName("bind_achievements")),
                              0, false, false, false, false, false);
      rex::ui::ProcessKeyEvent(press);
    });
  }

 public:
  // Other hooks available for customization:
  // void OnLoadXexImage(std::string& xex_image) override {}
  // void OnPostLoadXexImage() override {}

 private:
  std::filesystem::path config_path_;
  nhl3on3::ConfigRepair config_repair_;
};
