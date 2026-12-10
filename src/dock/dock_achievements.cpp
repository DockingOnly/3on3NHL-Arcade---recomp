// Dock UI achievements panel. See dock_achievements.h.

#include "dock_achievements.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>

#include <fmt/format.h>
#include <imgui.h>
#include <rex/system/achievement_manager.h>
#include <rex/ui/overlay/achievement_icon_cache.h>

#include "dock_ui.h"

namespace dock {
namespace {

constexpr float kPad = 28.0f;
constexpr float kHeader = 124.0f;
constexpr float kTabs = 34.0f;
constexpr float kFooter = 52.0f;
constexpr float kRow = 72.0f;
constexpr float kRowGap = 8.0f;
constexpr float kIcon = 48.0f;

// "Dec 9, 2026" from a FILETIME (100 ns since 1601); empty if unknown.
std::string FormatDay(uint64_t filetime) {
  constexpr uint64_t kUnixEpoch = 116444736000000000ull;
  if (filetime <= kUnixEpoch) {
    return {};
  }
  const std::time_t time = std::time_t((filetime - kUnixEpoch) / 10000000ull);
  std::tm local{};
#ifdef _WIN32
  if (localtime_s(&local, &time)) return {};
#else
  if (!localtime_r(&time, &local)) return {};
#endif
  static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  return fmt::format("{} {}, {}", kMonths[local.tm_mon], local.tm_mday, local.tm_year + 1900);
}

// "20 G": points in the title face, a small G after them, right-aligned at `right`.
void DrawPoints(ImDrawList* dl, float right, float y, uint32_t points, ImU32 color) {
  const std::string text = fmt::format("{}", points);
  const float g = CaptionWidth("G");
  const float w = MeasureText(Font::kTitle, text).x;
  DrawLabel(dl, Font::kTitle, ImVec2(right - g - 3.0f - w, y), color, text);
  DrawCaption(dl, ImVec2(right - g, y + FontSize(Font::kTitle) - FontSize(Font::kCaption) - 2.0f),
              color, "G");
}

}  // namespace

AchievementsPanel::AchievementsPanel(rex::ui::ImGuiDrawer* drawer,
                                     rex::ui::ImmediateDrawer* immediate, rex::Runtime* runtime,
                                     rex::system::AchievementManager* achievements,
                                     std::function<void()> close, std::string close_key)
    : ImGuiDialog(drawer),
      achievements_(achievements),
      icons_(std::make_unique<rex::ui::AchievementIconCache>(immediate, runtime)),
      close_(std::move(close)),
      close_key_(std::move(close_key)) {}

AchievementsPanel::~AchievementsPanel() = default;

void AchievementsPanel::OnDraw(ImGuiIO& io) {
  const Theme& t = GetTheme();
  const float now = float(ImGui::GetTime());
  if (opened_ < 0.0f) {
    opened_ = now;
  }
  const float age = now - opened_;
  const float in = Rise(age, 0.05f, 0.3f);  // content, just behind the glass
  const float glass_in = Rise(age, 0.0f, 0.2f);
  const float spring = Spring(age);

  // Dim the game behind the panel.
  ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize,
                                                Col(ImVec4(0.0f, 0.01f, 0.03f, 0.45f), glass_in));

  const float w = std::round(std::min(680.0f, io.DisplaySize.x - 48.0f));
  const float h = std::round(std::min(640.0f, io.DisplaySize.y - 48.0f));
  const ImVec2 pos(std::round((io.DisplaySize.x - w) * 0.5f),
                   std::round((io.DisplaySize.y - h) * 0.5f + (1.0f - in) * 8.0f));
  ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, kRowGap));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 3.0f);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(1, 1, 1, 0.12f * in));
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(1, 1, 1, 0.22f * in));
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, ImVec4(1, 1, 1, 0.30f * in));

  constexpr ImGuiWindowFlags kFlags =
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav;
  if (ImGui::Begin("##dock_achievements", nullptr, kFlags)) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 min = pos;
    const ImVec2 max(pos.x + w, pos.y + h);
    // The sheet springs open from a little smaller. A big sheet needs more frost than a toast
    // to keep a busy game behind it quiet.
    {
      const float sc = 0.94f + 0.06f * spring;
      const ImVec2 c((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
      const ImVec2 hs(w * 0.5f * sc, h * 0.5f * sc);
      const ImVec2 a(c.x - hs.x, c.y - hs.y), b(c.x + hs.x, c.y + hs.y);
      dl->AddRectFilled(a, b, Col(ImVec4(0.02f, 0.025f, 0.035f, 0.62f), glass_in), 32.0f);
      DrawCard(dl, a, b, glass_in, t.accent, 32.0f);
      if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows)) {
        DrawGlint(dl, a, b, io.MousePos, 260.0f, 0.8f * in);
      }
    }

    const auto list = achievements_->ListAchievements();
    int unlocked = 0;
    uint32_t earned = 0, total = 0;
    for (const auto& a : list) {
      total += a.gamerscore;
      if (achievements_->IsUnlocked(a.id)) {
        ++unlocked;
        earned += a.gamerscore;
      }
    }
    const int count = int(list.size());
    const float fraction = count ? float(unlocked) / float(count) : 0.0f;

    // --- Header: game, title, summary; the ring on the right ---------------------------
    float y = min.y + 26.0f;
    if (!t.product.empty()) {
      DrawCaption(dl, ImVec2(min.x + kPad, y), Col(t.accent, in), t.product);
    }
    y += FontSize(Font::kCaption) * 1.3f + 1.0f;
    DrawLabel(dl, Font::kDisplay, ImVec2(min.x + kPad - 1.0f, y), Col(t.text, in), "Achievements");
    y += FontSize(Font::kDisplay) * 1.3f + 4.0f;
    {
      float x = min.x + kPad;
      const std::string a = fmt::format("{} of {} unlocked", unlocked, count);
      DrawLabel(dl, Font::kBody, ImVec2(x, y), Col(t.text_dim, in), a);
      x += MeasureText(Font::kBody, a).x;
      DrawLabel(dl, Font::kBody, ImVec2(x, y), Col(t.text_faint, in), "   \xE2\x80\xA2   ");
      x += MeasureText(Font::kBody, "   \xE2\x80\xA2   ").x;
      const std::string g = fmt::format("{} / {} G", earned, total);
      DrawLabel(dl, Font::kBody, ImVec2(x, y), Col(t.reward, in), g);
    }

    const ImVec2 ring(max.x - kPad - 34.0f - 40.0f, min.y + kHeader * 0.5f + 4.0f);
    // The ring sits in a round glass well.
    DrawChip(dl, ImVec2(ring.x - 46.0f, ring.y - 46.0f), ImVec2(ring.x + 46.0f, ring.y + 46.0f), in,
             0.9f);
    DrawRing(dl, ring, 34.0f, 5.0f, fraction * Rise(age, 0.1f, 0.9f), t.accent, in);
    {
      const std::string pct = fmt::format("{}%", int(std::round(fraction * 100.0f)));
      const ImVec2 s = MeasureText(Font::kTitle, pct);
      DrawLabel(dl, Font::kTitle, ImVec2(ring.x - s.x * 0.5f, ring.y - s.y * 0.5f - 1.0f),
               Col(t.text, in), pct);
    }

    // Close button.
    {
      const ImVec2 c(max.x - 26.0f, min.y + 26.0f);
      ImGui::SetCursorScreenPos(ImVec2(c.x - 14.0f, c.y - 14.0f));
      const bool clicked = ImGui::InvisibleButton("##close", ImVec2(28, 28));
      const bool hovered = ImGui::IsItemHovered();
      DrawChip(dl, ImVec2(c.x - 14.0f, c.y - 14.0f), ImVec2(c.x + 14.0f, c.y + 14.0f), in,
               hovered ? 2.2f : 1.0f);
      DrawCross(dl, c, 8.0f, Col(hovered ? t.text : t.text_dim, in), 1.6f);
      if (clicked) {
        close_requested_ = true;
      }
    }

    // --- Tabs: a glass segmented control; the selection is a brighter chip that glides --
    const float tabs_y = min.y + kHeader;
    {
      const int counts[] = {count, unlocked, count - unlocked};
      static constexpr const char* kNames[] = {"All", "Unlocked", "Locked"};
      float widths[3];
      float total_w = 0.0f;
      for (int i = 0; i < 3; ++i) {
        widths[i] = MeasureText(Font::kBody, kNames[i]).x + 7.0f +
                    CaptionWidth(fmt::format("{}", counts[i])) + 32.0f;
        total_w += widths[i];
      }
      const ImVec2 track0(min.x + kPad, tabs_y);
      const ImVec2 track1(track0.x + total_w + 8.0f, tabs_y + kTabs);
      DrawChip(dl, track0, track1, in, 0.8f);
      float x = track0.x + 4.0f;
      float sel_x = x, sel_w = widths[0];
      for (int i = 0; i < 3; ++i) {
        if (tab_ == i) {
          sel_x = x;
          sel_w = widths[i];
        }
        x += widths[i];
      }
      if (tab_x_ < 0.0f) {
        tab_x_ = sel_x - min.x;
        tab_w_ = sel_w;
      }
      const float follow = 1.0f - std::exp(-io.DeltaTime * 16.0f);
      tab_x_ += (sel_x - min.x - tab_x_) * follow;
      tab_w_ += (sel_w - tab_w_) * follow;
      {
        const ImVec2 a(min.x + tab_x_, tabs_y + 3.0f);
        const ImVec2 b(min.x + tab_x_ + tab_w_, tabs_y + kTabs - 3.0f);
        dl->AddRectFilled(a, b, Col(ImVec4(t.accent.x, t.accent.y, t.accent.z, 0.14f), in),
                          (b.y - a.y) * 0.5f);
        DrawChip(dl, a, b, in, 2.2f);
      }

      x = track0.x + 4.0f;
      for (int i = 0; i < 3; ++i) {
        const std::string n = fmt::format("{}", counts[i]);
        ImGui::SetCursorScreenPos(ImVec2(x, tabs_y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##tab", ImVec2(widths[i], kTabs))) {
          tab_ = i;
        }
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool on = tab_ == i;
        const float lx = x + 16.0f;
        const float ty = tabs_y + (kTabs - FontSize(Font::kBody) * 1.3f) * 0.5f;
        const float label_w = MeasureText(Font::kBody, kNames[i]).x;
        DrawLabel(dl, Font::kBody, ImVec2(lx, ty),
                  Col(on ? t.text : hovered ? t.text : t.text_dim, in), kNames[i]);
        DrawCaption(dl, ImVec2(lx + label_w + 7.0f, ty + 4.0f),
                    Col(on ? t.text : t.text_dim, in * (on ? 0.8f : 1.0f)), n);
        x += widths[i];
      }
    }

    // --- The list -----------------------------------------------------------------------
    const float list_top = tabs_y + kTabs + 16.0f;
    const float list_h = max.y - kFooter - 4.0f - list_top;
    ImGui::SetCursorScreenPos(ImVec2(min.x + kPad - 8.0f, list_top));
    if (ImGui::BeginChild("##list", ImVec2(w - (kPad - 8.0f) * 2.0f, list_h), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav)) {
      ImDrawList* ldl = ImGui::GetWindowDrawList();
      if (list_tab_ != tab_) {
        list_tab_ = tab_;
        ImGui::SetScrollY(0.0f);
      }
      const float row_w = ImGui::GetContentRegionAvail().x - 10.0f;
      int shown = 0;
      for (const auto& a : list) {
        const bool done = achievements_->IsUnlocked(a.id);
        if ((tab_ == 1 && !done) || (tab_ == 2 && done)) {
          continue;
        }
        // Rows arrive one after another when the panel opens.
        const float ra = Rise(age, 0.06f + float(std::min(shown, 10)) * 0.03f, 0.35f) * in;
        ++shown;
        ImGui::PushID(int(a.id));
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##row", ImVec2(row_w, kRow));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        if (!ImGui::IsItemVisible()) {
          continue;
        }
        const ImVec2 p(p0.x + 8.0f + (1.0f - ra) * 12.0f, p0.y);
        const ImVec2 q(p0.x + row_w, p0.y + kRow);

        // Glass inside glass; earned ones catch a little more light. Corners concentric with
        // the icon's (12 padding + 12).
        DrawChip(ldl, p, q, ra, (done ? 1.25f : 0.8f) * (hovered ? 1.45f : 1.0f), 24.0f);
        if (hovered) {
          DrawGlint(ldl, p, q, io.MousePos, 90.0f, ra);
        }

        const ImVec2 icon(p.x + 12.0f, p.y + (kRow - kIcon) * 0.5f);
        DrawIcon(ldl, reinterpret_cast<ImTextureID>(icons_->GetIcon(a)), icon, kIcon, ra,
                 done ? 0.0f : 1.0f);
        DrawBadge(ldl, ImVec2(icon.x + kIcon - 3.0f, icon.y + kIcon - 3.0f), 8.0f, done, ra);

        // Points (and the day it was earned) on the right.
        const float right = q.x - 18.0f;
        DrawPoints(ldl, right, p.y + 15.0f, a.gamerscore, Col(done ? t.reward : t.text_dim, ra));
        float right_w = 60.0f;
        if (done) {
          const std::string day = FormatDay(achievements_->GetUnlockTime(a.id));
          if (!day.empty()) {
            const float dw = CaptionWidth(day);
            DrawCaption(ldl, ImVec2(right - dw, p.y + 43.0f), Col(t.text_dim, ra * 0.8f), day);
            right_w = std::max(right_w, dw);
          }
        }

        const float tx = icon.x + kIcon + 14.0f;
        const float text_w = right - right_w - 16.0f - tx;
        const std::string& desc = done ? a.description : a.unachieved_description;
        // Locked rows are quieter, but must still read over a busy game behind the glass.
        const ImVec4 locked_title = Mix(t.text_dim, t.text, 0.45f);
        DrawLabel(ldl, Font::kTitle, ImVec2(tx, p.y + 14.0f), Col(done ? t.text : locked_title, ra),
                 FitText(Font::kTitle, a.label, text_w));
        DrawLabel(ldl, Font::kBody, ImVec2(tx, p.y + 39.0f), Col(t.text_dim, ra * (done ? 1.0f : 0.85f)),
                 FitText(Font::kBody, desc.empty() ? std::string("Secret") : desc, text_w));
      }
      if (!shown) {
        const char* empty = tab_ == 1 ? "Nothing unlocked yet. Go play!" : "All unlocked. Nice!";
        const ImVec2 s = MeasureText(Font::kBody, empty);
        const ImVec2 wp = ImGui::GetWindowPos();
        DrawLabel(ldl, Font::kBody, ImVec2(wp.x + (ImGui::GetWindowWidth() - s.x) * 0.5f, wp.y + 40.0f),
                 Col(t.text_faint, in), empty);
      }

    }
    ImGui::EndChild();

    // --- Footer -------------------------------------------------------------------------
    const float fy = max.y - kFooter;
    dl->AddLine(ImVec2(min.x + kPad, fy), ImVec2(max.x - kPad, fy), Col(t.hairline, in));
    const float line_h = FontSize(Font::kBody) * 1.3f;
    const std::string hint = close_key_.empty() ? std::string("Close") : "{" + close_key_ + "} Close";
    DrawRichLine(dl, Font::kBody, ImVec2(min.x + kPad, fy + (kFooter - line_h) * 0.5f), in * 0.8f,
                 hint);
    const char* saved = "Progress saves automatically";
    DrawCaption(dl,
                ImVec2(max.x - kPad - CaptionWidth(saved),
                       fy + (kFooter - FontSize(Font::kCaption)) * 0.5f - 1.0f),
                Col(t.text_faint, in), saved);

    // A click outside the panel closes it too.
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows |
                                ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        age > 0.2f) {
      close_requested_ = true;
    }
  }
  ImGui::End();
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(5);

  // Once: the owner removes the panel on the UI thread's next turn.
  if (close_requested_ && !closing_ && close_) {
    closing_ = true;
    close_();
  }
}

}  // namespace dock
