// A jersey of their own for secret players (roster.json "jersey"; nhl3on3_roster.cpp builds
// the texture library, this file has the game use it for that player alone).
//
// The game names a skater's jersey textures from its team's set t (0 Red, 1 Blue in Play
// Now), each through one formatter (sub_828B7F90, snprintf):
//   sub_826EBC98 / sub_826EBF68  "rendering/jersey/texlib_1_<t>_<t>"   the library to load
//   sub_826DAC60                 "jersey_1_<t>_<t>_cm.Raster", _sm, _0_nm   in it
//   sub_826DAFE0                 "font_1_<t>_<t>_cm.Raster"            name and number letters
//   sub_826ECC58 / sub_826ECE70  each shader texture by kind, and its library: the letters
//                                (kinds 6-8, font_1_<t>_<t>_cm/nm/sm) are named here too
// The secret's library has its font cleared, so their back shows no name or number.
// Each takes the skater (renderable; +0xB8 is its lineup slot, as for the helmet models in
// nhl3on3_helmets.cpp). While one of them runs for a secret player with a jersey, the
// formatter puts that player's own set k (2 on) in place of t, so the game loads
// texlib_1_<k>_<k>: a copy of the Red library with the player's maps, under names of its
// own, built at startup from the user's data0.big. Only that player changes; the rest of the
// team, and their pants and socks, stay as they are.

#include "nhl3on3_jersey.h"

#include "nhl3on3_roster.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>

namespace nhl3on3 {
namespace {

using Bytes = std::vector<uint8_t>;

// Box blur of one float channel, radius r, run twice (close to a Gaussian).
void BoxBlur(std::vector<float>& img, int w, int h, int r) {
  std::vector<float> tmp(img.size());
  for (int pass = 0; pass < 2; ++pass) {
    for (int y = 0; y < h; ++y) {
      double acc = 0;
      int n = 0;
      for (int x = -r; x <= r; ++x) {
        if (x >= 0 && x < w) acc += img[size_t(y) * w + x], ++n;
      }
      for (int x = 0; x < w; ++x) {
        tmp[size_t(y) * w + x] = float(acc / std::max(n, 1));
        const int out = x - r, in = x + r + 1;
        if (out >= 0) acc -= img[size_t(y) * w + out], --n;
        if (in < w) acc += img[size_t(y) * w + in], ++n;
      }
    }
    for (int x = 0; x < w; ++x) {
      double acc = 0;
      int n = 0;
      for (int y = -r; y <= r; ++y) {
        if (y >= 0 && y < h) acc += tmp[size_t(y) * w + x], ++n;
      }
      for (int y = 0; y < h; ++y) {
        img[size_t(y) * w + x] = float(acc / std::max(n, 1));
        const int out = y - r, in = y + r + 1;
        if (out >= 0) acc -= tmp[size_t(out) * w + x], --n;
        if (in < h) acc += tmp[size_t(in) * w + x], ++n;
      }
    }
  }
}

// Bilinear sample of channel c of an RGBA8 image at (u, v) in 0..1.
float Sample(const Bytes& rgba, int w, int h, float u, float v, int c) {
  const float x = std::clamp(u * w - 0.5f, 0.0f, float(w - 1)), y = std::clamp(v * h - 0.5f, 0.0f, float(h - 1));
  const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
  const float fx = x - x0, fy = y - y0;
  auto at = [&](int xx, int yy) { return float(rgba[(size_t(yy) * w + xx) * 4 + c]); };
  return (at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy;
}

}  // namespace

Bytes JerseyNormals(const Bytes& nm, int w, int h, const Bytes& design, int dw, int dh,
                    const Bytes* height, int hw, int hh) {
  // Where the stock design has edges (piping, stars, the collar), its relief is smoothed away;
  // the cloth folds elsewhere stay.
  std::vector<float> mask(size_t(w) * h, 0.0f);
  for (int y = 1; y < h - 1; ++y) {
    for (int x = 1; x < w - 1; ++x) {
      const float u = (x + 0.5f) / w, v = (y + 0.5f) / h, du = 1.0f / w, dv = 1.0f / h;
      float e = 0;
      for (int c = 0; c < 3; ++c) {
        e += std::abs(Sample(design, dw, dh, u + du, v, c) - Sample(design, dw, dh, u - du, v, c));
        e += std::abs(Sample(design, dw, dh, u, v + dv, c) - Sample(design, dw, dh, u, v - dv, c));
      }
      mask[size_t(y) * w + x] = e > 36.0f ? 1.0f : 0.0f;
    }
  }
  BoxBlur(mask, w, h, 3);
  for (float& m : mask) m = std::min(1.0f, m * 4.0f);
  std::vector<float> nx(size_t(w) * h), ny(size_t(w) * h);
  for (size_t i = 0; i < nx.size(); ++i) {
    nx[i] = nm[i * 4 + 0];
    ny[i] = nm[i * 4 + 1];
  }
  std::vector<float> bx = nx, by = ny;
  BoxBlur(bx, w, h, 9);
  BoxBlur(by, w, h, 9);
  for (size_t i = 0; i < nx.size(); ++i) {
    nx[i] += (bx[i] - nx[i]) * mask[i];
    ny[i] += (by[i] - ny[i]) * mask[i];
  }
  // The new design's own relief: slopes of the height map tilt the normal.
  if (height && hw > 0 && hh > 0) {
    constexpr float kStrength = 2.5f;
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const float u = (x + 0.5f) / w, v = (y + 0.5f) / h, du = 1.0f / w, dv = 1.0f / h;
        const float gx = (Sample(*height, hw, hh, u + du, v, 0) - Sample(*height, hw, hh, u - du, v, 0)) * 0.5f;
        const float gy = (Sample(*height, hw, hh, u, v + dv, 0) - Sample(*height, hw, hh, u, v - dv, 0)) * 0.5f;
        const size_t i = size_t(y) * w + x;
        nx[i] -= kStrength * gx;
        ny[i] -= kStrength * gy;
      }
    }
  }
  Bytes out(nm.size());
  for (size_t i = 0; i < nx.size(); ++i) {
    out[i * 4 + 0] = uint8_t(std::clamp(int(std::lround(nx[i])), 0, 255));
    out[i * 4 + 1] = uint8_t(std::clamp(int(std::lround(ny[i])), 0, 255));
    out[i * 4 + 2] = out[i * 4 + 3] = 255;
  }
  return out;
}

Bytes BlurRgba(const Bytes& rgba, int w, int h, int r) {
  Bytes out(rgba.size());
  std::vector<float> channel(size_t(w) * h);
  for (int c = 0; c < 4; ++c) {
    for (size_t i = 0; i < channel.size(); ++i) channel[i] = rgba[i * 4 + c];
    BoxBlur(channel, w, h, r);
    for (size_t i = 0; i < channel.size(); ++i) out[i * 4 + c] = uint8_t(std::clamp(int(std::lround(channel[i])), 0, 255));
  }
  return out;
}

Bytes RecolourKit(const Bytes& rgba, int w, int h, const KitColors& colors, bool second_trim) {
  const size_t n = size_t(w) * h;
  auto smooth = [](float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
  };
  std::vector<float> value(n), white(n);
  for (size_t i = 0; i < n; ++i) {
    const float r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2];
    const float hi = std::max({r, g, b}), lo = std::min({r, g, b});
    const float sat = hi > 0 ? (hi - lo) / hi : 0;
    value[i] = hi;
    // 1 on the white and grey trim, 0 on the red and on its dark creases
    white[i] = (1 - smooth(0.18f, 0.4f, sat)) * smooth(70, 115, hi);
  }
  // Small marks (stars, logos) are trim-coloured blobs narrower than a quarter of the map:
  // they go. The trim lines run across it.
  std::vector<uint8_t> drop(n, 0);
  {
    std::vector<int> label(n, -1), stack;
    for (size_t start = 0; start < n; ++start) {
      if (label[start] >= 0 || white[start] < 0.5f || value[start] < 110) continue;
      std::vector<size_t> members;
      int x0 = w, x1 = -1;
      stack.assign(1, int(start));
      label[start] = 1;
      while (!stack.empty()) {
        const size_t i = size_t(stack.back());
        stack.pop_back();
        members.push_back(i);
        const int x = int(i % w), y = int(i / w);
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
        for (int k = 0; k < 4; ++k) {
          if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h) continue;
          const size_t j = size_t(ny[k]) * w + nx[k];
          if (label[j] < 0 && white[j] >= 0.5f && value[j] >= 110) {
            label[j] = 1;
            stack.push_back(int(j));
          }
        }
      }
      if (x1 - x0 < w / 4) {
        for (const size_t i : members) drop[i] = 1;
      }
    }
    // and their soft edges
    std::vector<uint8_t> grown = drop;
    for (int pass = 0; pass < 3; ++pass) {
      for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
          const size_t i = size_t(y) * w + x;
          if (drop[i]) continue;
          if ((x > 0 && drop[i - 1]) || (x + 1 < w && drop[i + 1]) || (y > 0 && drop[i - w]) ||
              (y + 1 < h && drop[i + w])) {
            grown[i] = 1;
          }
        }
      }
      drop = grown;
    }
  }
  // Shading references: the typical red body and bright trim values.
  auto median = [&](bool trim) {
    std::vector<float> v;
    for (size_t i = 0; i < n; ++i) {
      if ((white[i] > 0.5f) == trim && !drop[i]) v.push_back(value[i]);
    }
    if (v.empty()) return trim ? 230.0f : 128.0f;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return std::max(v[v.size() / 2], 1.0f);
  };
  const float body_ref = median(false), trim_ref = std::max(median(true), 160.0f);
  Bytes out(rgba.size());
  for (size_t i = 0; i < n; ++i) {
    const float wt = drop[i] ? 0.0f : white[i];
    const float body_shade = std::clamp(value[i] / body_ref, 0.4f, 1.6f);
    float trim[3];
    const float bright = smooth(150, 195, value[i]);  // the lit trim; below it, its grey shading
    for (int c = 0; c < 3; ++c) {
      const float lit = colors.trim[c] * std::clamp(value[i] / trim_ref, 0.5f, 1.15f);
      const float shade = second_trim ? colors.stripe[c] * std::clamp(value[i] / 135.0f, 0.5f, 1.1f)
                                      : colors.trim[c] * std::clamp(value[i] / trim_ref, 0.45f, 1.1f);
      trim[c] = shade + (lit - shade) * bright;
    }
    for (int c = 0; c < 3; ++c) {
      const float base = drop[i] ? colors.base[c] : colors.base[c] * body_shade;
      out[i * 4 + c] = uint8_t(std::clamp(int(std::lround(base + (trim[c] - base) * wt)), 0, 255));
    }
    out[i * 4 + 3] = rgba[i * 4 + 3];
  }
  return out;
}

}  // namespace nhl3on3

namespace {

constexpr uint32_t kLineup = 0x83185A60;  // 56-byte entries, one per lineup slot.
constexpr uint32_t kLineupSlots = 40;
constexpr size_t kNameBytes = 20;

inline uint8_t* GuestHost(uint8_t* base, uint32_t address) {
  return base + address + (address >= 0xE0000000u ? 0x1000u : 0u);
}
inline uint32_t Load32(uint8_t* base, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(GuestHost(base, address)));
}

// The jersey set of the player whose names are being built on this thread, or -1.
thread_local int g_set = -1;
// The gear model whose name is being built on this thread for a player who has their own.
thread_local const char* g_gear = nullptr;

// The jersey set the player in lineup slot `slot` wears instead of their team's, or -1.
const nhl3on3::JerseyPlayer* OwnJersey(uint8_t* base, uint32_t slot) {
  const auto& jerseys = nhl3on3::JerseyPlayers();
  if (jerseys.empty() || slot >= kLineupSlots) return nullptr;
  const char* text = reinterpret_cast<const char*>(GuestHost(base, kLineup + slot * 56 + 12));
  const std::string player(text, strnlen(text, kNameBytes));
  for (const auto& jersey : jerseys) {
    if (jersey.last_name == player) return &jersey;
  }
  return nullptr;
}

// "<prefix><t>_<t>..." with t one digit: both digits become `set`.
bool UseSet(char* name, const char* prefix, int set) {
  const size_t n = std::strlen(prefix);
  if (std::strncmp(name, prefix, n) != 0) return false;
  char* t = name + n;
  if (!(t[0] >= '0' && t[0] <= '9' && t[1] == '_' && t[2] == t[0])) return false;
  if (t[3] != 0 && t[3] != '_') return false;
  t[0] = t[2] = char('0' + set);
  return true;
}

// Runs `original` with this player's set in force for the names it formats.
template <typename F>
void WithOwnSet(PPCContext& ctx, uint8_t* base, F original, bool kit = false) {
  const nhl3on3::JerseyPlayer* own = OwnJersey(base, Load32(base, ctx.r3.u32 + 0xB8));
  if (!own || (kit ? !own->kit : !own->jersey)) {
    original(ctx, base);
    return;
  }
  const int outer = g_set;
  g_set = own->set;
  original(ctx, base);
  g_set = outer;
}

}  // namespace

// The name formatter the jersey code uses (snprintf(buffer, size, format, ...)): while a
// secret's jersey names are being built, their set digits become the secret's own.
extern "C" REX_FUNC(__imp__sub_828B7F90);
extern "C" REX_FUNC(sub_828B7F90) {
  const uint32_t out = ctx.r3.u32;
  __imp__sub_828B7F90(ctx, base);
  if (g_gear) {
    // "<g_gear>_<a>_0_...": the stock variant 0 becomes the wearer's 9 (and a jersey's
    // variant 1, the only other one, becomes 8).
    char* name = reinterpret_cast<char*>(GuestHost(base, out));
    const size_t n = std::strlen(g_gear);
    if (std::strncmp(name, g_gear, n) == 0 && name[n] == '_' && name[n + 2] == '_' &&
        (name[n + 3] == '0' || name[n + 3] == '1')) {
      name[n + 3] = char('9' - (name[n + 3] - '0'));
      REXLOG_DEBUG("[gear] {}", name);
    }
    return;
  }
  if (g_set < 0) return;
  char* name = reinterpret_cast<char*>(GuestHost(base, out));
  if (UseSet(name, "rendering/jersey/texlib_1_", g_set) || UseSet(name, "jersey_1_", g_set) ||
      UseSet(name, "font_1_", g_set) || UseSet(name, "rendering/pant/texlib_1_", g_set) ||
      UseSet(name, "pant_1_", g_set) || UseSet(name, "rendering/sock/sock_1_0_", g_set) ||
      UseSet(name, "rendering/sock/sock_1_1_", g_set)) {
    REXLOG_DEBUG("[jersey] {}", name);
  }
}

// The jersey's texture library, by kind (sub_826EBC98, sub_826EBF68).
extern "C" REX_FUNC(__imp__sub_826EBC98);
extern "C" REX_FUNC(sub_826EBC98) { WithOwnSet(ctx, base, __imp__sub_826EBC98); }
extern "C" REX_FUNC(__imp__sub_826EBF68);
extern "C" REX_FUNC(sub_826EBF68) { WithOwnSet(ctx, base, __imp__sub_826EBF68); }
// Its colour, shine and normal maps (jersey_1_<t>_<t>_cm.Raster ...).
extern "C" REX_FUNC(__imp__sub_826DAC60);
extern "C" REX_FUNC(sub_826DAC60) { WithOwnSet(ctx, base, __imp__sub_826DAC60); }
// The letters for the name and number on the back (font_1_<t>_<t>_cm.Raster).
extern "C" REX_FUNC(__imp__sub_826DAFE0);
extern "C" REX_FUNC(sub_826DAFE0) { WithOwnSet(ctx, base, __imp__sub_826DAFE0); }
// The textures the jersey shader samples, by kind (sub_826ECC58); the name and number letters
// (kinds 6 to 8) come from "font_<a>_<t>_<t>_<suffix>.Raster", named here with the team's set
// and not through sub_826DAFE0, so a secret player with a jersey gets their own (clear) font.
extern "C" REX_FUNC(__imp__sub_826ECC58);
extern "C" REX_FUNC(sub_826ECC58) { WithOwnSet(ctx, base, __imp__sub_826ECC58); }
// ... and the library each kind's raster is looked up in (sub_826ECE70): for the letters
// (kinds 6-8) "rendering/jersey/texlib_<a>_<t>_<t>", the team's, unless redirected too.
extern "C" REX_FUNC(__imp__sub_826ECE70);
extern "C" REX_FUNC(sub_826ECE70) { WithOwnSet(ctx, base, __imp__sub_826ECE70); }
// The pants' library and maps (pant_1_<t>_<t>_cm.Raster ...), and the socks' colour maps
// (rendering/sock/sock_1_<v>_<t>_<t>_0_cm). Only a player with "kit_colors" has those built;
// JerseyPlayers() lists only players whose kit was built when it's set.
extern "C" REX_FUNC(__imp__sub_826DB770);
extern "C" REX_FUNC(sub_826DB770) { WithOwnSet(ctx, base, __imp__sub_826DB770, true); }
extern "C" REX_FUNC(__imp__sub_826DB5C8);
extern "C" REX_FUNC(sub_826DB5C8) { WithOwnSet(ctx, base, __imp__sub_826DB5C8, true); }
extern "C" REX_FUNC(__imp__sub_826DBE60);
extern "C" REX_FUNC(sub_826DBE60) { WithOwnSet(ctx, base, __imp__sub_826DBE60, true); }

// Gloves. Each team has 20 glove looks ("styles"), each drawn offscreen into its own
// texture from the stock glove art and the team's colours; a player's gloves show the look
// their key names: "glove_<team>_<style>_<hand>" (sub_826DD470, kind 0). Everyone wears
// style 0 and only style 0 has art, so a player with "kit_colors" wears kKitGloves: drawn
// from style 0's art (sub_826D5728, sub_826D57A0) in the kit's colours (sub_826D5B90).
constexpr uint32_t kKitGloves = 19;

// The kit player on `team`'s side of the lineup, if any.
const nhl3on3::JerseyPlayer* KitPlayer(uint8_t* base, uint32_t team) {
  for (uint32_t slot = team * (kLineupSlots / 2); slot < (team + 1) * (kLineupSlots / 2); ++slot) {
    const nhl3on3::JerseyPlayer* own = OwnJersey(base, slot);
    if (own && own->kit) return own;
  }
  return nullptr;
}

extern "C" REX_FUNC(__imp__sub_826DD470);
extern "C" REX_FUNC(sub_826DD470) {
  const uint32_t kind = ctx.r4.u32;
  const nhl3on3::JerseyPlayer* own = OwnJersey(base, Load32(base, ctx.r3.u32 + 0xB8));
  __imp__sub_826DD470(ctx, base);
  if (kind != 0 || !own || !own->kit || ctx.r3.u32 == 0) return;
  char* key = reinterpret_cast<char*>(GuestHost(base, ctx.r3.u32));
  // "glove_<team>_<style>_<hand>": the style becomes kKitGloves.
  const std::string text(key, strnlen(key, 255));
  const size_t first = text.find('_', 6), last = text.rfind('_');
  if (text.rfind("glove_", 0) != 0 || first == std::string::npos || last <= first) return;
  const std::string own_key = text.substr(0, first + 1) + std::to_string(kKitGloves) + text.substr(last);
  std::memcpy(key, own_key.c_str(), own_key.size() + 1);
}
// The glove art for a style (r4 kind 14-17, r5 style / r4 style).
extern "C" REX_FUNC(__imp__sub_826D57A0);
extern "C" REX_FUNC(sub_826D57A0) {
  if (ctx.r5.u32 == kKitGloves) ctx.r5.u64 = 0;
  __imp__sub_826D57A0(ctx, base);
}
extern "C" REX_FUNC(__imp__sub_826D5728);
extern "C" REX_FUNC(sub_826D5728) {
  if (ctx.r4.u32 == kKitGloves) ctx.r4.u64 = 0;
  __imp__sub_826D5728(ctx, base);
}

// The colours a glove style is drawn in (sub_826D5B90 kind 1, from sub_826E0930: r4 team,
// r5 style): 9 RGBA colours for the art's 3 tint masks' channels. On the glove: 0 the back
// of the hand, 1 the fingers, 5 the cuff, 3 and 4 the cuff's rims, the rest small bits.
// kKitGloves takes the kit's: its body colour, with its trim on the rims.
extern "C" REX_FUNC(__imp__sub_826D5B90);
extern "C" REX_FUNC(sub_826D5B90) {
  const uint32_t kind = ctx.r3.u32, team = ctx.r4.u32, style = ctx.r5.u32, out = ctx.r6.u32,
                 count = ctx.r8.u32;
  __imp__sub_826D5B90(ctx, base);
  if (kind != 1 || count != 9 || team > 1 || style != kKitGloves) return;
  const nhl3on3::JerseyPlayer* own = KitPlayer(base, team);
  if (!own) return;
  auto* colours = reinterpret_cast<uint32_t*>(GuestHost(base, out));  // big-endian RGBA floats
  for (uint32_t i = 0; i < count; ++i) {
    const float* colour = (i == 3 || i == 4) ? own->trim : own->base;
    for (int c = 0; c < 3; ++c) {
      uint32_t bits;
      std::memcpy(&bits, &colour[c], 4);
      colours[i * 4 + c] = __builtin_bswap32(bits);
    }
  }
}

// Gear models (stick, its tape, pants, jersey), by name: a player with their own gear gets variant 9
// (built by nhl3on3_roster.cpp), e.g. rendering/stick/stick_0_9_<hand>_0_0_<lod>.
namespace {
template <typename F>
void WithGear(PPCContext& ctx, uint8_t* base, F original, const char* prefix, bool nhl3on3::JerseyPlayer::*wears) {
  const nhl3on3::JerseyPlayer* own = OwnJersey(base, Load32(base, ctx.r3.u32 + 0xB8));
  if (!own || !(own->*wears)) {
    original(ctx, base);
    return;
  }
  g_gear = prefix;
  original(ctx, base);
  g_gear = nullptr;
}
}  // namespace

extern "C" REX_FUNC(__imp__sub_826CE0B8);
extern "C" REX_FUNC(sub_826CE0B8) {
  WithGear(ctx, base, __imp__sub_826CE0B8, "rendering/stick/stick", &nhl3on3::JerseyPlayer::mop);
}
extern "C" REX_FUNC(__imp__sub_826CE4C0);
extern "C" REX_FUNC(sub_826CE4C0) {
  WithGear(ctx, base, __imp__sub_826CE4C0, "rendering/stick/sticktape", &nhl3on3::JerseyPlayer::mop);
}
extern "C" REX_FUNC(__imp__sub_826DB4F8);
extern "C" REX_FUNC(sub_826DB4F8) {
  WithGear(ctx, base, __imp__sub_826DB4F8, "rendering/pant/pant", &nhl3on3::JerseyPlayer::tutu);
}
// The jersey model ("rendering/jersey/jersey_%i_%i_%i_0_0_%i_%i_0_%i", fmt 0x820E04D4): the
// second digit is 0 or 1, and a player with a bag gets 9 or 8.
extern "C" REX_FUNC(__imp__sub_826DB9F0);
extern "C" REX_FUNC(sub_826DB9F0) {
  WithGear(ctx, base, __imp__sub_826DB9F0, "rendering/jersey/jersey", &nhl3on3::JerseyPlayer::bag);
}
