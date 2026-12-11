// Secret players' own jerseys (nhl3on3_jersey.cpp).

#pragma once

#include <cstdint>
#include <vector>

namespace nhl3on3 {

// A jersey's normal map (`nm`, w x h RGBA8 decoded from DXN: R and G) made ready for a new
// design: the relief of the stock design (`design`, the stock colour map) is smoothed away
// where that design has edges, the cloth folds stay, and the new design's relief is added
// from `height` (grey, 128 = flat) when given.
std::vector<uint8_t> JerseyNormals(const std::vector<uint8_t>& nm, int w, int h,
                                   const std::vector<uint8_t>& design, int dw, int dh,
                                   const std::vector<uint8_t>* height, int hw, int hh);

// `rgba` (w x h RGBA8) blurred with radius r.
std::vector<uint8_t> BlurRgba(const std::vector<uint8_t>& rgba, int w, int h, int r);

// The colours of a secret's own kit: the body, the main trim and the second trim.
struct KitColors {
  float base[3], trim[3], stripe[3];  // 0..255
};

// Recolours one of the Red team's own pant or sock colour maps (RGBA8) into a kit of
// `colors`: the red body takes the base colour, the white trim the trim colour (and, where
// it's shaded grey, the second trim, when `second_trim`), the cloth's shading kept. Small
// white marks (stars, logos) go to the body colour.
std::vector<uint8_t> RecolourKit(const std::vector<uint8_t>& rgba, int w, int h, const KitColors& colors,
                                 bool second_trim);

}  // namespace nhl3on3
