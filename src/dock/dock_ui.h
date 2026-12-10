// Dock UI: the look shared by our recomp overlays (toasts, the achievements panel, small
// status cards). Nothing in src/dock knows about any one game: a game picks its accent colour
// and name with SetTheme() and calls the pieces from its ReXApp hooks.
//
// The style in one line: liquid glass. Smoked, see-through panels with deep rounding, a
// specular rim that is bright along the top and fades down the sides, a thin lens line just
// inside the top edge, a soft floating shadow, Segoe UI type with small tracked capitals for
// labels, and motion that eases out (things arrive quickly and settle; nothing bounces).
// A tint colour (the game's accent, or the reward gold) washes lightly into the glass.
//
// Everything is in ImGui units; the drawer scales them with the window (1 unit = 1 pixel at
// 1080p). Drawing helpers take an `alpha` that multiplies every colour, for fades.

#pragma once

#include <string>
#include <string_view>

#include <imgui.h>

namespace dock {

struct Theme {
  // The game's name, shown above panel titles (e.g. "NHL 3on3 Arcade").
  std::string product;
  // The game's colour: the pip, progress, selection. Everything else is shared.
  ImVec4 accent{0.36f, 0.80f, 1.00f, 1.0f};
  // Achievements and gamerscore.
  ImVec4 reward{1.00f, 0.79f, 0.36f, 1.0f};
  // The glass itself: dark, and see-through enough for the game to show.
  ImVec4 surface{0.075f, 0.088f, 0.110f, 0.72f};
  ImVec4 raised{0.090f, 0.106f, 0.133f, 1.0f};
  ImVec4 hairline{1.0f, 1.0f, 1.0f, 0.08f};
  ImVec4 text{0.95f, 0.96f, 0.98f, 1.0f};
  ImVec4 text_dim{0.64f, 0.68f, 0.75f, 1.0f};
  ImVec4 text_faint{0.52f, 0.56f, 0.63f, 1.0f};
  float rounding = 22.0f;
};

const Theme& GetTheme();
void SetTheme(Theme theme);

enum class Font {
  kBody,     // 16, regular
  kTitle,    // 18, semibold
  kCaption,  // 11.5, semibold, drawn in tracked capitals
  kDisplay,  // 28, bold
};

// Adds the fonts to the atlas. Call from ReXApp::OnConfigureFonts (it runs again when the UI
// scale changes, which rebuilds the atlas). Without Segoe UI, ImGui's default font stands in.
void AddFonts(ImFontAtlas* atlas);
ImFont* GetFont(Font font);
float FontSize(Font font);

// --- Colour and motion ---------------------------------------------------------------------

ImU32 Col(const ImVec4& color, float alpha = 1.0f);
ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t);
float Clamp01(float v);
float EaseOutCubic(float t);
float EaseInCubic(float t);
// 0 before `start`, rising to 1 over `length` seconds, eased out.
float Rise(float time, float start, float length);
// A soft spring from 0 to 1 over about half a second (one small overshoot): how glass arrives.
float Spring(float time);
float Smooth(float edge0, float edge1, float x);

// --- Text ----------------------------------------------------------------------------------

ImVec2 MeasureText(Font font, std::string_view text);
void DrawLabel(ImDrawList* dl, Font font, ImVec2 pos, ImU32 color, std::string_view text);
// Cuts `text` to fit `width`, ending it with an ellipsis.
std::string FitText(Font font, std::string_view text, float width);

// Small tracked capitals ("ACHIEVEMENT UNLOCKED"). The text is upper-cased here.
float CaptionWidth(std::string_view text);
void DrawCaption(ImDrawList* dl, ImVec2 pos, ImU32 color, std::string_view text);

// A line that may hold key caps written as {F7}: "{F12} Screenshot".
float RichLineWidth(Font font, std::string_view line);
void DrawRichLine(ImDrawList* dl, Font font, ImVec2 pos, float alpha, std::string_view line);

// --- Shapes --------------------------------------------------------------------------------

// A glass panel. `tint` (alpha 0 for none) washes into the body and rim; `depth` scales the
// floating shadow (0 for none, e.g. glass inside glass). Rounding is capped at a capsule.
void DrawGlass(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, ImVec4 tint = ImVec4(0, 0, 0, 0),
               float rounding = -1.0f, float depth = 1.0f);
// DrawGlass with its shadow: a floating card.
void DrawCard(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, ImVec4 tint = ImVec4(0, 0, 0, 0),
              float rounding = -1.0f);
// A light glass chip for things sitting on glass (key caps, rows, tab thumbs). Capsule by
// default; `strength` scales its brightness (hover, selection).
void DrawChip(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, float strength = 1.0f,
              float rounding = -1.0f);
// A soft round highlight at `at` (the pointer), clipped to the rectangle: glass answering a
// finger or a cursor.
void DrawGlint(ImDrawList* dl, ImVec2 min, ImVec2 max, ImVec2 at, float radius, float strength = 1.0f);
// Progress ring, `fraction` 0-1, starting at 12 o'clock.
void DrawRing(ImDrawList* dl, ImVec2 center, float radius, float thickness, float fraction,
              ImVec4 color, float alpha);
void DrawCheck(ImDrawList* dl, ImVec2 center, float size, ImU32 color, float thickness);
void DrawLock(ImDrawList* dl, ImVec2 center, float size, ImU32 color);
void DrawCross(ImDrawList* dl, ImVec2 center, float size, ImU32 color, float thickness);
// A round badge (check for done, lock for locked) sitting on an icon's corner.
void DrawBadge(ImDrawList* dl, ImVec2 center, float radius, bool done, float alpha);
// An image with rounded corners; `grey` > 0 darkens it towards the surface (locked).
void DrawIcon(ImDrawList* dl, ImTextureID texture, ImVec2 min, float size, float alpha,
              float grey = 0.0f);
// A light band that sweeps across a rectangle once as `t` goes 0 to 1.
void DrawSheen(ImDrawList* dl, ImVec2 min, ImVec2 max, float t, float strength);

}  // namespace dock
