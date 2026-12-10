// Dock UI primitives. See dock_ui.h.

#include "dock_ui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <functional>

namespace dock {
namespace {

Theme g_theme;

struct FontSlot {
  ImFont* font = nullptr;
  float size = 0.0f;
};
FontSlot g_fonts[4];

constexpr float kCaptionTracking = 1.3f;
constexpr float kPi = 3.14159265358979f;

FontSlot Slot(Font font) {
  FontSlot slot = g_fonts[int(font)];
  if (!slot.font) {
    // No Segoe UI (or AddFonts never ran): ImGui's default font, scaled.
    ImGuiIO& io = ImGui::GetIO();
    slot.font = io.FontDefault ? io.FontDefault : io.Fonts->Fonts[0];
    if (!slot.size) {
      static constexpr float kSizes[] = {16.0f, 18.0f, 11.5f, 28.0f};
      slot.size = kSizes[int(font)];
    }
  }
  return slot;
}

}  // namespace

const Theme& GetTheme() { return g_theme; }
void SetTheme(Theme theme) { g_theme = std::move(theme); }

void AddFonts(ImFontAtlas* atlas) {
  for (auto& slot : g_fonts) {
    slot = {};
  }
  // The drawer bakes its own fonts at the UI scale first; bake ours at the same density.
  const float density = atlas->Sources.Size ? atlas->Sources[0].RasterizerDensity : 1.0f;
  static const ImWchar kRanges[] = {
      0x0020, 0x00FF,  // Latin
      0x2010, 0x203A,  // dashes, quotes, bullet, ellipsis, angle quotes
      0x2190, 0x2193,  // arrows
      0,
  };
#ifdef _WIN32
  const std::filesystem::path dir = "C:\\Windows\\Fonts";
  struct Want {
    Font font;
    const char* file;
    float size;
  };
  static constexpr Want kWant[] = {
      {Font::kBody, "segoeui.ttf", 16.0f},
      {Font::kTitle, "seguisb.ttf", 18.0f},
      {Font::kCaption, "seguisb.ttf", 11.5f},
      {Font::kDisplay, "segoeuib.ttf", 28.0f},
  };
  for (const Want& want : kWant) {
    const auto path = dir / want.file;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
      continue;
    }
    ImFontConfig config;
    config.RasterizerDensity = density;
    config.OversampleH = 2;
    config.OversampleV = 1;
    config.PixelSnapH = false;
    if (ImFont* font =
            atlas->AddFontFromFileTTF(path.string().c_str(), want.size, &config, kRanges)) {
      g_fonts[int(want.font)] = {font, want.size};
    }
  }
#else
  (void)density;
  (void)kRanges;
#endif
}

ImFont* GetFont(Font font) { return Slot(font).font; }
float FontSize(Font font) { return Slot(font).size; }

// --- Colour and motion ---------------------------------------------------------------------

ImU32 Col(const ImVec4& c, float alpha) {
  return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, Clamp01(c.w * alpha)));
}

ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
  return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
                a.w + (b.w - a.w) * t);
}

float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

float EaseOutCubic(float t) {
  t = 1.0f - Clamp01(t);
  return 1.0f - t * t * t;
}

float EaseInCubic(float t) {
  t = Clamp01(t);
  return t * t * t;
}

float Rise(float time, float start, float length) {
  return EaseOutCubic((time - start) / length);
}

float Spring(float time) {
  if (time <= 0.0f) return 0.0f;
  // Critically light damping: one small overshoot (about 6%), settled by ~0.5 s.
  return 1.0f - std::exp(-9.0f * time) * std::cos(10.5f * time);
}

float Smooth(float edge0, float edge1, float x) {
  const float t = Clamp01((x - edge0) / (edge1 - edge0));
  return t * t * (3.0f - 2.0f * t);
}

// --- Text ----------------------------------------------------------------------------------

ImVec2 MeasureText(Font font, std::string_view text) {
  const FontSlot s = Slot(font);
  return s.font->CalcTextSizeA(s.size, FLT_MAX, 0.0f, text.data(), text.data() + text.size());
}

namespace {
// Dark text shadow at a fraction of the text's own opacity.
ImU32 ShadowFor(ImU32 color, float strength) {
  const float a = float((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
  return IM_COL32(0, 0, 0, int(255.0f * a * strength));
}
}  // namespace

void DrawLabel(ImDrawList* dl, Font font, ImVec2 pos, ImU32 color, std::string_view text) {
  const FontSlot s = Slot(font);
  const ImVec2 p(std::round(pos.x), std::round(pos.y));
  // A soft shadow keeps text readable over a bright game behind the glass.
  dl->AddText(s.font, s.size, ImVec2(p.x, p.y + 1.0f), ShadowFor(color, 0.35f), text.data(),
              text.data() + text.size());
  dl->AddText(s.font, s.size, p, color, text.data(), text.data() + text.size());
}

std::string FitText(Font font, std::string_view text, float width) {
  if (MeasureText(font, text).x <= width) {
    return std::string(text);
  }
  static constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
  std::string out(text);
  while (!out.empty()) {
    out.pop_back();
    // Don't leave half of a UTF-8 sequence behind.
    while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) {
      out.pop_back();
    }
    if (!out.empty() && (static_cast<unsigned char>(out.back()) & 0x80)) {
      out.pop_back();
    }
    while (!out.empty() && out.back() == ' ') {
      out.pop_back();
    }
    if (MeasureText(font, out + std::string(kEllipsis)).x <= width) {
      break;
    }
  }
  return out + std::string(kEllipsis);
}

namespace {
std::string Upper(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    c = char(std::toupper(static_cast<unsigned char>(c)));
  }
  return out;
}
}  // namespace

float CaptionWidth(std::string_view text) {
  const std::string up = Upper(text);
  const FontSlot s = Slot(Font::kCaption);
  float width = 0.0f;
  for (size_t i = 0; i < up.size(); ++i) {
    width += s.font->CalcTextSizeA(s.size, FLT_MAX, 0.0f, &up[i], &up[i] + 1).x;
  }
  return width + kCaptionTracking * float(up.empty() ? 0 : up.size() - 1);
}

void DrawCaption(ImDrawList* dl, ImVec2 pos, ImU32 color, std::string_view text) {
  const std::string up = Upper(text);
  const FontSlot s = Slot(Font::kCaption);
  float x = std::round(pos.x);
  const float y = std::round(pos.y);
  const ImU32 shadow = ShadowFor(color, 0.3f);
  for (size_t i = 0; i < up.size(); ++i) {
    dl->AddText(s.font, s.size, ImVec2(x, y + 1.0f), shadow, &up[i], &up[i] + 1);
    dl->AddText(s.font, s.size, ImVec2(x, y), color, &up[i], &up[i] + 1);
    x += s.font->CalcTextSizeA(s.size, FLT_MAX, 0.0f, &up[i], &up[i] + 1).x + kCaptionTracking;
  }
}

namespace {

constexpr float kCapPadX = 6.0f;
constexpr float kCapGap = 6.0f;

// Calls `text(segment)` and `cap(label)` for the pieces of a line with {KEY} caps.
template <typename TextFn, typename CapFn>
void SplitRich(std::string_view line, TextFn text, CapFn cap) {
  size_t at = 0;
  while (at < line.size()) {
    const size_t open = line.find('{', at);
    const size_t close = open == std::string_view::npos ? open : line.find('}', open);
    if (close == std::string_view::npos) {
      text(line.substr(at));
      return;
    }
    if (open > at) {
      text(line.substr(at, open - at));
    }
    cap(line.substr(open + 1, close - open - 1));
    at = close + 1;
  }
}

float CapWidth(std::string_view label) {
  return MeasureText(Font::kCaption, label).x + kCapPadX * 2;
}

}  // namespace

float RichLineWidth(Font font, std::string_view line) {
  float width = 0.0f;
  SplitRich(
      line, [&](std::string_view t) { width += MeasureText(font, t).x; },
      [&](std::string_view k) { width += CapWidth(k) + kCapGap; });
  return width;
}

void DrawRichLine(ImDrawList* dl, Font font, ImVec2 pos, float alpha, std::string_view line) {
  const Theme& t = g_theme;
  const float line_h = FontSize(font) * 1.3f;
  float x = pos.x;
  SplitRich(
      line,
      [&](std::string_view text) {
        DrawLabel(dl, font, ImVec2(x, pos.y), Col(t.text, alpha), text);
        x += MeasureText(font, text).x;
      },
      [&](std::string_view key) {
        const float w = CapWidth(key);
        const float h = FontSize(Font::kCaption) + 9.0f;
        const ImVec2 a(x, pos.y + (line_h - h) * 0.5f - 1.0f);
        const ImVec2 b(x + w, a.y + h);
        // A key cap: a small glass chip.
        DrawChip(dl, a, b, alpha, 1.4f, 7.0f);
        const ImVec2 size = MeasureText(Font::kCaption, key);
        DrawLabel(dl, Font::kCaption, ImVec2(a.x + (w - size.x) * 0.5f, a.y + (h - size.y) * 0.5f),
                 Col(t.text, alpha), key);
        x += w + kCapGap;
      });
}

// --- Shapes --------------------------------------------------------------------------------

namespace {

// A rounded rect filled with a vertical gradient: the shape is drawn in horizontal strips, each
// clipped to its band, so the corners stay round (ImGui's gradient fill has square corners).
void FillRoundedGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, int strips,
                         const std::function<ImU32(float)>& color_at) {
  const float h = max.y - min.y;
  for (int i = 0; i < strips; ++i) {
    const float y0 = min.y + h * float(i) / float(strips);
    const float y1 = min.y + h * float(i + 1) / float(strips);
    dl->PushClipRect(ImVec2(min.x - 1, y0), ImVec2(max.x + 1, y1), true);
    dl->AddRectFilled(min, max, color_at((float(i) + 0.5f) / float(strips)), rounding);
    dl->PopClipRect();
  }
}

// An outline whose colour varies over the shape (`color_at(x, y)`, both 0-1 from the top left):
// drawn once per cell of a small grid, each clipped to its cell.
void StrokeRoundedField(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float thickness,
                        int cols, int rows, const std::function<ImU32(float, float)>& color_at) {
  const float w = max.x - min.x;
  const float h = max.y - min.y;
  for (int r = 0; r < rows; ++r) {
    // Only the edge cells hold any outline; skip the middle of the shape.
    for (int c = 0; c < cols; ++c) {
      const bool edge = r == 0 || r == rows - 1 || c == 0 || c == cols - 1;
      if (!edge) continue;
      const float x0 = min.x + w * float(c) / float(cols);
      const float x1 = min.x + w * float(c + 1) / float(cols);
      const float y0 = min.y + h * float(r) / float(rows);
      const float y1 = min.y + h * float(r + 1) / float(rows);
      dl->PushClipRect(ImVec2(c == 0 ? x0 - 2 : x0, r == 0 ? y0 - 2 : y0),
                       ImVec2(c == cols - 1 ? x1 + 2 : x1, r == rows - 1 ? y1 + 2 : y1), true);
      dl->AddRect(min, max, color_at((float(c) + 0.5f) / float(cols), (float(r) + 0.5f) / float(rows)),
                  rounding, 0, thickness);
      dl->PopClipRect();
    }
  }
}

// How much light the rim catches at (x, y): the light comes from the top left, and a little
// bounces back in at the bottom right where the glass curves away.
float RimLight(float x, float y) {
  const float d = (x * 0.55f + y) / 1.55f;
  return 0.07f + 0.43f * (1.0f - Smooth(0.0f, 0.6f, d)) + 0.17f * Smooth(0.72f, 1.0f, d);
}

}  // namespace

void DrawGlass(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, ImVec4 tint, float rounding,
               float depth) {
  const Theme& t = g_theme;
  if (rounding < 0) {
    rounding = t.rounding;
  }
  rounding = std::min(rounding, (max.y - min.y) * 0.5f);
  const float w = max.x - min.x;
  const float h = max.y - min.y;
  const int strips = std::clamp(int(h / 6.0f), 6, 24);
  const float tw = tint.w > 0.0f ? 0.22f : 0.0f;
  const ImVec4 body = Mix(t.surface, ImVec4(tint.x, tint.y, tint.z, t.surface.w), tw);

  if (depth > 0.0f) {
    // Many faint layers rather than a few strong ones, so no contour lines show; a tight
    // contact shadow under the edge, then a wide soft one.
    for (int i = 0; i < 12; ++i) {
      const float e = float(i) * 1.7f;
      dl->AddRectFilled(ImVec2(min.x - e, min.y - e + 7), ImVec2(max.x + e, max.y + e + 7),
                        Col(ImVec4(0, 0, 0, 0.009f * depth), alpha), rounding + e);
    }
    dl->AddRectFilled(ImVec2(min.x + 1, min.y + 2), ImVec2(max.x - 1, max.y + 2),
                      Col(ImVec4(0, 0, 0, 0.12f * depth), alpha), rounding);
  }
  // Body: smoked glass, lighter at the top where it catches the light.
  FillRoundedGradient(dl, min, max, rounding, strips, [&](float y) {
    const float gloss = 0.11f * (1.0f - Smooth(0.0f, 0.55f, y));
    const float bounce = 0.04f * Smooth(0.7f, 1.0f, y);
    const ImVec4 c = Mix(body, ImVec4(1, 1, 1, body.w), gloss + bounce);
    return Col(ImVec4(c.x, c.y, c.z, body.w + gloss * 0.5f), alpha);
  });
  // A tint glow pooled in the top-left corner, under the rim.
  if (tw > 0.0f) {
    const float r = std::min(w, h) * 0.9f;
    const ImVec2 c(min.x + r * 0.35f, min.y + r * 0.25f);
    dl->PushClipRect(min, max, true);
    for (int i = 0; i < 8; ++i) {
      dl->AddCircleFilled(c, r * (1.0f - float(i) / 8.0f),
                          Col(ImVec4(tint.x, tint.y, tint.z, 0.018f), alpha), 40);
    }
    dl->PopClipRect();
  }

  // Specular rim, lit from the top left; then a faint inner rim that gives the edge thickness.
  const ImVec4 rim = Mix(ImVec4(1, 1, 1, 1), ImVec4(tint.x, tint.y, tint.z, 1), tw * 1.4f);
  const int cols = std::clamp(int(w / 40.0f), 4, 10);
  const int rows = std::clamp(int(h / 14.0f), 4, 10);
  StrokeRoundedField(dl, min, max, rounding, 1.0f, cols, rows, [&](float x, float y) {
    return Col(ImVec4(rim.x, rim.y, rim.z, RimLight(x, y)), alpha);
  });
  StrokeRoundedField(dl, ImVec2(min.x + 1.5f, min.y + 1.5f), ImVec2(max.x - 1.5f, max.y - 1.5f),
                     std::max(0.0f, rounding - 1.5f), 1.0f, cols, rows, [&](float x, float y) {
                       return Col(ImVec4(1, 1, 1, RimLight(x, y) * 0.22f), alpha);
                     });

  // The lens line just inside the top edge, brightest left of centre.
  const float inset = rounding * 0.8f;
  if (w > inset * 2.0f + 8.0f) {
    const float peak = min.x + w * 0.38f;
    const ImU32 lit = Col(ImVec4(1, 1, 1, 0.30f), alpha);
    const ImU32 off = Col(ImVec4(1, 1, 1, 0.0f), alpha);
    dl->AddRectFilledMultiColor(ImVec2(min.x + inset, min.y + 2.0f), ImVec2(peak, min.y + 3.0f), off,
                                lit, lit, off);
    dl->AddRectFilledMultiColor(ImVec2(peak, min.y + 2.0f), ImVec2(max.x - inset, min.y + 3.0f), lit,
                                off, off, lit);
  }
}

void DrawCard(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, ImVec4 tint, float rounding) {
  DrawGlass(dl, min, max, alpha, tint, rounding, 1.0f);
}

void DrawChip(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, float strength, float rounding) {
  if (rounding < 0) {
    rounding = (max.y - min.y) * 0.5f;
  }
  rounding = std::min(rounding, (max.y - min.y) * 0.5f);
  const int strips = std::clamp(int((max.y - min.y) / 6.0f), 4, 14);
  FillRoundedGradient(dl, min, max, rounding, strips, [&](float y) {
    return Col(ImVec4(1, 1, 1, (0.045f + 0.05f * (1.0f - y)) * strength), alpha);
  });
  const int cols = std::clamp(int((max.x - min.x) / 50.0f), 3, 8);
  StrokeRoundedField(dl, min, max, rounding, 1.0f, cols, 3, [&](float x, float y) {
    return Col(ImVec4(1, 1, 1, RimLight(x, y) * 0.62f * std::min(strength, 1.8f)), alpha);
  });
}

void DrawGlint(ImDrawList* dl, ImVec2 min, ImVec2 max, ImVec2 at, float radius, float strength) {
  dl->PushClipRect(min, max, true);
  for (int i = 0; i < 10; ++i) {
    dl->AddCircleFilled(at, radius * (1.0f - float(i) / 10.0f),
                        Col(ImVec4(1, 1, 1, 0.012f * strength)), 40);
  }
  dl->PopClipRect();
}

void DrawRing(ImDrawList* dl, ImVec2 center, float radius, float thickness, float fraction,
              ImVec4 color, float alpha) {
  const Theme& t = g_theme;
  dl->AddCircle(center, radius, Col(t.hairline, alpha * 1.4f), 64, thickness);
  fraction = Clamp01(fraction);
  if (fraction <= 0.0f) {
    return;
  }
  const float a0 = -kPi * 0.5f;
  const float a1 = a0 + kPi * 2.0f * fraction;
  const int segments = std::max(8, int(64 * fraction));
  // Glow under the arc.
  dl->PathArcTo(center, radius, a0, a1, segments);
  dl->PathStroke(Col(ImVec4(color.x, color.y, color.z, 0.16f), alpha), 0, thickness * 2.6f);
  dl->PathArcTo(center, radius, a0, a1, segments);
  dl->PathStroke(Col(color, alpha), 0, thickness);
  // Round caps.
  if (fraction < 1.0f) {
    for (const float a : {a0, a1}) {
      dl->AddCircleFilled(ImVec2(center.x + std::cos(a) * radius, center.y + std::sin(a) * radius),
                          thickness * 0.5f, Col(color, alpha), 12);
    }
  }
}

void DrawCheck(ImDrawList* dl, ImVec2 c, float size, ImU32 color, float thickness) {
  const ImVec2 points[] = {
      ImVec2(c.x - size * 0.42f, c.y + size * 0.02f),
      ImVec2(c.x - size * 0.12f, c.y + size * 0.32f),
      ImVec2(c.x + size * 0.44f, c.y - size * 0.30f),
  };
  dl->AddPolyline(points, 3, color, 0, thickness);
}

void DrawLock(ImDrawList* dl, ImVec2 c, float size, ImU32 color) {
  const float w = size * 0.72f;
  const float h = size * 0.52f;
  const ImVec2 a(c.x - w * 0.5f, c.y - h * 0.5f + size * 0.16f);
  dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), color, size * 0.1f);
  const float r = w * 0.32f;
  dl->PathArcTo(ImVec2(c.x, a.y), r, kPi, kPi * 2.0f, 12);
  dl->PathStroke(color, 0, std::max(1.2f, size * 0.13f));
}

void DrawCross(ImDrawList* dl, ImVec2 c, float size, ImU32 color, float thickness) {
  const float h = size * 0.5f;
  dl->AddLine(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), color, thickness);
  dl->AddLine(ImVec2(c.x - h, c.y + h), ImVec2(c.x + h, c.y - h), color, thickness);
}

void DrawBadge(ImDrawList* dl, ImVec2 c, float r, bool done, float alpha) {
  const Theme& t = g_theme;
  dl->AddCircleFilled(c, r + 2.0f, Col(ImVec4(0.05f, 0.06f, 0.08f, 0.9f), alpha), 24);
  if (done) {
    dl->AddCircleFilled(c, r, Col(t.accent, alpha), 24);
    DrawCheck(dl, c, r * 1.05f, Col(ImVec4(0.04f, 0.05f, 0.07f, 1.0f), alpha), std::max(1.5f, r * 0.24f));
  } else {
    dl->AddCircleFilled(c, r, Col(t.raised, alpha), 24);
    DrawLock(dl, c, r * 1.1f, Col(t.text_faint, alpha));
  }
}

void DrawIcon(ImDrawList* dl, ImTextureID texture, ImVec2 min, float size, float alpha,
              float grey) {
  const Theme& t = g_theme;
  const ImVec2 max(min.x + size, min.y + size);
  const float rounding = size * 0.25f;
  if (!texture) {
    dl->AddRectFilled(min, max, Col(t.raised, alpha), rounding);
    return;
  }
  const float tint = 1.0f - 0.62f * Clamp01(grey);
  dl->AddImageRounded(texture, min, max, ImVec2(0, 0), ImVec2(1, 1),
                      Col(ImVec4(tint, tint, tint * 1.03f, 1.0f), alpha), rounding);
  // The icon sits under the same light as the glass around it.
  StrokeRoundedField(dl, min, max, rounding, 1.0f, 3, 3, [&](float x, float y) {
    return Col(ImVec4(1, 1, 1, RimLight(x, y) * 0.7f), alpha);
  });
}

void DrawSheen(ImDrawList* dl, ImVec2 min, ImVec2 max, float t, float strength) {
  if (t <= 0.0f || t >= 1.0f) {
    return;
  }
  const float band = (max.x - min.x) * 0.28f;
  const float cx = min.x - band + (max.x - min.x + band * 2.0f) * EaseOutCubic(t);
  const float a = strength * std::sin(t * kPi);
  const ImU32 clear = Col(ImVec4(1, 1, 1, 0));
  const ImU32 lit = Col(ImVec4(1, 1, 1, a));
  dl->PushClipRect(ImVec2(min.x + 3, min.y + 1), ImVec2(max.x - 3, max.y - 1), true);
  dl->AddRectFilledMultiColor(ImVec2(cx - band, min.y), ImVec2(cx, max.y), clear, lit, lit, clear);
  dl->AddRectFilledMultiColor(ImVec2(cx, min.y), ImVec2(cx + band, max.y), lit, clear, clear, lit);
  dl->PopClipRect();
}

}  // namespace dock
