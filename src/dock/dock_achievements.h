// Dock UI achievements panel: a centred card over a dimmed game, with the game's name, a
// progress ring, gamerscore, All / Unlocked / Locked tabs and one row per achievement (icon,
// name, description, points, the day it was earned). Return it from
// ReXApp::CreateAchievementsOverlay.

#pragma once

#include <functional>
#include <memory>
#include <string>

#include <rex/system/achievement_store.h>
#include <rex/ui/imgui_dialog.h>

namespace rex {
class Runtime;
namespace system {
class AchievementManager;
}  // namespace system
namespace ui {
class AchievementIconCache;
class ImmediateDrawer;
}  // namespace ui
}  // namespace rex

namespace dock {

class AchievementsPanel final : public rex::ui::ImGuiDialog {
 public:
  // `close` asks the owner to remove the panel (the close button and a click outside it);
  // `close_key` names the key that toggles it, for the hint at the bottom.
  AchievementsPanel(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate,
                    rex::Runtime* runtime, rex::system::AchievementManager* achievements,
                    std::function<void()> close, std::string close_key);
  ~AchievementsPanel() override;

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  rex::system::AchievementManager* achievements_;
  std::unique_ptr<rex::ui::AchievementIconCache> icons_;
  std::function<void()> close_;
  std::string close_key_;
  float opened_ = -1.0f;  // seconds, for the opening animation
  int tab_ = 0;           // 0 all, 1 unlocked, 2 locked
  int list_tab_ = 0;      // the tab the list was last scrolled for
  float tab_x_ = -1.0f;   // the selection underline, eased between tabs
  float tab_w_ = 0.0f;
  bool close_requested_ = false;
  bool closing_ = false;
};

}  // namespace dock
