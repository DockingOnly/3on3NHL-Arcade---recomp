// RW4 textures and models (see nhl3on3_rw4.h). The texture layout, worked out from the
// files and matching every player texture: a 4 KB header holding a Xenos texture fetch
// constant, then the base level, then the mips at the fetch constant's mip address. Data is
// tiled in 32x32-block macro tiles with every 16-bit word byte-swapped (endian mode 1).
// Mips 1.. each get their own 32x32-block aligned, 4 KB aligned slot until the shorter side
// reaches 16 texels; that level and all smaller ones share one packed tile, placed as Xenia
// places packed mips.
//
// Models: the header holds the section count (0x20), the section table's offset (0x30,
// 24-byte entries: offset, ?, size, alignment, type index, type code) and where the data
// body starts (0x44). An index buffer section (0x20007) names its index data, a blob
// section (0x10031, stored at body + offset), in its word 6.

#include "nhl3on3_rw4.h"

#include <algorithm>
#include <cctype>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <stdexcept>
#include <utility>

namespace nhl3on3::rw4 {
namespace {

using Bytes = std::vector<uint8_t>;

constexpr size_t kHeader = 0x1000;
constexpr int kDxt1 = 0x12, kDxt3 = 0x13, kDxt5 = 0x14, kDxn = 0x31;
constexpr uint32_t kRaster = 0x20003;
constexpr uint32_t kIndexBuffer = 0x20007, kBlob = 0x10031;

uint32_t Be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

int Log2Ceil(int v) {
  int n = 0;
  while ((1 << n) < v) ++n;
  return n;
}

int Align32(int blocks) { return (blocks + 31) & ~31; }

struct Level {
  int level, width, height;
  size_t offset;   // the level's slot, from the base level
  int bx, by;      // where in the slot (packed mips), in blocks
  int pitch;       // the slot's pitch in blocks
};

struct Texture {
  int format = 0, width = 0, height = 0, mip_max = 0;
  bool packed = false;
  size_t mip_address = 0;
  size_t base = kHeader;  // where the base level starts in the file

  int bpb() const { return format == kDxt1 ? 8 : 16; }

  std::pair<int, int> LevelSize(int level) const {
    if (level == 0) return {width, height};
    return {std::max(1, (1 << Log2Ceil(width)) >> level),
            std::max(1, (1 << Log2Ceil(height)) >> level)};
  }

  int PackedBase() const { return std::max(0, std::min(Log2Ceil(width), Log2Ceil(height)) - 4); }

  size_t Storage(int level) const {
    const auto [w, h] = LevelSize(level);
    const size_t size = size_t(Align32((w + 3) / 4)) * size_t(Align32((h + 3) / 4)) * size_t(bpb());
    return (size + 4095) & ~size_t(4095);
  }

  std::pair<int, int> PackedOffset(int packed_mip, int packed_base) const {
    const int lw = Log2Ceil(width), lh = Log2Ceil(height);
    if (packed_mip < 3) {
      return lw > lh ? std::pair{0, 16 >> packed_mip} : std::pair{16 >> packed_mip, 0};
    }
    if (lw > lh) return {(1 << (lw - packed_base)) >> (packed_mip - 2), 0};
    return {0, (1 << (lh - packed_base)) >> (packed_mip - 2)};
  }

  std::vector<Level> Layout() const {
    std::vector<Level> out;
    size_t offset = 0;
    const int pb = packed ? PackedBase() : 99;
    bool have_tail = false;
    size_t tail = 0;
    int tail_pitch = 0;
    for (int level = 0; level <= mip_max; ++level) {
      const auto [w, h] = LevelSize(level);
      if (level == 0) {
        out.push_back({0, w, h, 0, 0, 0, Align32((w + 3) / 4)});
        offset = mip_address;
        continue;
      }
      if (level < pb || !packed) {
        out.push_back({level, w, h, offset, 0, 0, Align32((w + 3) / 4)});
        offset += Storage(level);
        continue;
      }
      if (!have_tail) {
        have_tail = true;
        tail = offset;
        tail_pitch = Align32((LevelSize(pb).first + 3) / 4);
      }
      const auto [x, y] = PackedOffset(level - pb, pb);
      out.push_back({level, w, h, tail, x / 4, y / 4, tail_pitch});
    }
    return out;
  }

  // Bytes after the header: the base level, then every mip slot.
  size_t TotalBytes() const {
    const auto layout = Layout();
    if (layout.size() == 1) return Storage(0);
    size_t last_slot = 0;
    for (const auto& l : layout) last_slot = std::max(last_slot, l.offset);
    int last_level = mip_max;
    for (const auto& l : layout) {
      if (l.offset == last_slot) last_level = std::min(last_level, l.level);
    }
    return last_slot + Storage(last_level);
  }
};

bool Parse(const Bytes& data, Texture& tex) {
  const size_t end = std::min(data.size(), kHeader);
  for (size_t o = 0; o + 24 < end; o += 4) {
    uint32_t w[6];
    for (int i = 0; i < 6; ++i) w[i] = Be32(data.data() + o + 4 * i);
    const int format = int(w[1] & 0x3F);
    if ((w[0] & 3) != 2 || !(w[0] >> 31)) continue;
    if (format != kDxt1 && format != kDxt3 && format != kDxt5) continue;
    Texture t;
    t.format = format;
    t.width = int(w[2] & 0x1FFF) + 1;
    t.height = int((w[2] >> 13) & 0x1FFF) + 1;
    if (t.width < 4 || t.height < 4 || ((w[1] >> 6) & 3) != 1) continue;
    t.mip_max = int((w[4] >> 6) & 0xF);
    t.packed = (w[5] >> 11) & 1;
    t.mip_address = size_t(w[5] >> 12) * 4096;
    if (kHeader + t.TotalBytes() == data.size()) {
      tex = t;
      return true;
    }
  }
  return false;
}

// Block index (in units of bpb bytes) of block (x, y) in a tiled level.
size_t TiledIndex(int x, int y, int pitch_blocks, int bpb) {
  const int log_bpp = bpb == 8 ? 3 : 4;
  const int aligned = (pitch_blocks + 31) & ~31;
  const int macro = ((x >> 5) + (y >> 5) * (aligned >> 5)) << (log_bpp + 7);
  const int micro = ((x & 7) + ((y & 0xE) << 2)) << log_bpp;
  const int off = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return size_t((((off & ~0x1FF) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2) +
                 (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (off & 0x3F)) >>
                log_bpp);
}

int To565(const float rgb[3]) {
  auto q = [](float v, int levels) {
    const int c = std::clamp(int(std::lround(v)), 0, 255);
    return (c * levels + 127) / 255;
  };
  return (q(rgb[0], 31) << 11) | (q(rgb[1], 63) << 5) | q(rgb[2], 31);
}

void From565(int c, int rgb[3]) {
  rgb[0] = (c >> 11) * 255 / 31;
  rgb[1] = ((c >> 5) & 63) * 255 / 63;
  rgb[2] = (c & 31) * 255 / 31;
}

// An 8-value ramp between the block's highest and lowest value of channel `c` (DXT5
// alpha, and each half of a DXN block), 8 bytes.
void EncodeRamp(const uint8_t px[16][4], int c, uint8_t* out) {
  int a0 = 0, a1 = 255;
  for (int k = 0; k < 16; ++k) {
    a0 = std::max(a0, int(px[k][c]));
    a1 = std::min(a1, int(px[k][c]));
  }
  int ramp[8] = {a0, a1};
  for (int k = 1; k <= 6; ++k) ramp[1 + k] = ((7 - k) * a0 + k * a1) / 7;
  uint64_t abits = 0;
  if (a0 != a1) {
    for (int k = 0; k < 16; ++k) {
      int best = 0, best_d = 256;
      for (int j = 0; j < 8; ++j) {
        const int d = std::abs(ramp[j] - px[k][c]);
        if (d < best_d) {
          best_d = d;
          best = j;
        }
      }
      abits |= uint64_t(best) << (3 * k);
    }
  }
  out[0] = uint8_t(a0);
  out[1] = uint8_t(a1);
  for (int j = 0; j < 6; ++j) out[2 + j] = uint8_t(abits >> (8 * j));
}

// One 8-byte ramp block back to 16 values.
void DecodeRamp(const uint8_t* in, uint8_t out[16]) {
  const int a0 = in[0], a1 = in[1];
  int ramp[8] = {a0, a1};
  if (a0 > a1) {
    for (int k = 1; k <= 6; ++k) ramp[1 + k] = ((7 - k) * a0 + k * a1) / 7;
  } else {
    for (int k = 1; k <= 4; ++k) ramp[1 + k] = ((5 - k) * a0 + k * a1) / 5;
    ramp[6] = 0;
    ramp[7] = 255;
  }
  uint64_t bits = 0;
  for (int j = 0; j < 6; ++j) bits |= uint64_t(in[2 + j]) << (8 * j);
  for (int k = 0; k < 16; ++k) out[k] = uint8_t(ramp[(bits >> (3 * k)) & 7]);
}

// One block (little-endian, as DXT defines it) back to 16 RGBA texels. DXN: R and G are
// the two channels, B and A 255.
void DecodeBlock(const uint8_t* in, int format, uint8_t px[16][4]) {
  if (format == kDxn) {
    uint8_t r[16], g[16];
    DecodeRamp(in, r);
    DecodeRamp(in + 8, g);
    for (int k = 0; k < 16; ++k) {
      px[k][0] = r[k];
      px[k][1] = g[k];
      px[k][2] = px[k][3] = 255;
    }
    return;
  }
  const uint8_t* color = in + (format == kDxt1 ? 0 : 8);
  const int c0 = color[0] | (color[1] << 8), c1 = color[2] | (color[3] << 8);
  int pal[4][3];
  From565(c0, pal[0]);
  From565(c1, pal[1]);
  const bool four = c0 > c1 || format != kDxt1;
  for (int c = 0; c < 3; ++c) {
    pal[2][c] = four ? (2 * pal[0][c] + pal[1][c]) / 3 : (pal[0][c] + pal[1][c]) / 2;
    pal[3][c] = four ? (pal[0][c] + 2 * pal[1][c]) / 3 : 0;
  }
  const uint32_t bits = color[4] | (color[5] << 8) | (color[6] << 16) | (uint32_t(color[7]) << 24);
  uint8_t alpha[16];
  if (format == kDxt5) {
    DecodeRamp(in, alpha);
  } else {
    for (int k = 0; k < 16; ++k) {
      alpha[k] = format == kDxt3 ? uint8_t(((in[k / 2] >> (4 * (k & 1))) & 15) * 17) : 255;
    }
  }
  for (int k = 0; k < 16; ++k) {
    const int i = (bits >> (2 * k)) & 3;
    for (int c = 0; c < 3; ++c) px[k][c] = uint8_t(pal[i][c]);
    px[k][3] = (format == kDxt1 && !four && i == 3) ? 0 : alpha[k];
  }
}

// One 4x4 block (px: 16 RGBA texels) to `bpb` bytes, little-endian as DXT defines it.
// Colour endpoints come from the block's principal axis. DXN takes R and G.
void EncodeBlock(const uint8_t px[16][4], int format, uint8_t* out) {
  if (format == kDxn) {
    EncodeRamp(px, 0, out);
    EncodeRamp(px, 1, out + 8);
    return;
  }
  float mean[3] = {};
  for (int k = 0; k < 16; ++k) {
    for (int c = 0; c < 3; ++c) mean[c] += px[k][c] / 16.0f;
  }
  float cov[3][3] = {};
  for (int k = 0; k < 16; ++k) {
    float d[3];
    for (int c = 0; c < 3; ++c) d[c] = px[k][c] - mean[c];
    for (int i = 0; i < 3; ++i) {
      for (int j = 0; j < 3; ++j) cov[i][j] += d[i] * d[j];
    }
  }
  float axis[3] = {1, 1, 1};
  for (int it = 0; it < 6; ++it) {
    float next[3];
    for (int i = 0; i < 3; ++i) next[i] = cov[i][0] * axis[0] + cov[i][1] * axis[1] + cov[i][2] * axis[2];
    const float norm = std::sqrt(next[0] * next[0] + next[1] * next[1] + next[2] * next[2]);
    if (norm < 1e-6f) {
      axis[0] = axis[1] = axis[2] = 0.57735f;
      break;
    }
    for (int i = 0; i < 3; ++i) axis[i] = next[i] / norm;
  }
  float lo_t = 1e9f, hi_t = -1e9f;
  for (int k = 0; k < 16; ++k) {
    float t = 0;
    for (int c = 0; c < 3; ++c) t += (px[k][c] - mean[c]) * axis[c];
    lo_t = std::min(lo_t, t);
    hi_t = std::max(hi_t, t);
  }
  float lo[3], hi[3];
  for (int c = 0; c < 3; ++c) {
    lo[c] = mean[c] + axis[c] * lo_t;
    hi[c] = mean[c] + axis[c] * hi_t;
  }
  int c0 = To565(hi), c1 = To565(lo);
  if (c0 < c1) std::swap(c0, c1);
  if (c0 == c1) {
    // 4-colour mode needs c0 > c1; every texel then picks the exact colour anyway.
    if (c0 > 0) c1 = c0 - 1;
    else c0 = 1;
  }
  bool clear[16] = {};
  bool any_clear = false;
  if (format == kDxt1) {
    for (int k = 0; k < 16; ++k) any_clear |= (clear[k] = px[k][3] < 128);
  }
  int pal[4][3];
  if (any_clear) {
    // 3-colour mode (c0 <= c1): index 3 is transparent.
    std::swap(c0, c1);
    From565(c0, pal[0]);
    From565(c1, pal[1]);
    for (int c = 0; c < 3; ++c) pal[2][c] = (pal[0][c] + pal[1][c]) / 2;
  } else {
    From565(c0, pal[0]);
    From565(c1, pal[1]);
    for (int c = 0; c < 3; ++c) {
      pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
      pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
    }
  }
  uint32_t bits = 0;
  for (int k = 0; k < 16; ++k) {
    int best = 0;
    if (clear[k]) {
      best = 3;
    } else {
      int best_d = 1 << 30;
      for (int j = 0; j < (any_clear ? 3 : 4); ++j) {
        int d = 0;
        for (int c = 0; c < 3; ++c) d += (pal[j][c] - px[k][c]) * (pal[j][c] - px[k][c]);
        if (d < best_d) {
          best_d = d;
          best = j;
        }
      }
    }
    bits |= uint32_t(best) << (2 * k);
  }
  uint8_t color[8] = {uint8_t(c0), uint8_t(c0 >> 8), uint8_t(c1), uint8_t(c1 >> 8),
                      uint8_t(bits), uint8_t(bits >> 8), uint8_t(bits >> 16), uint8_t(bits >> 24)};
  if (format == kDxt1) {
    std::memcpy(out, color, 8);
    return;
  }
  if (format == kDxt3) {
    for (int j = 0; j < 8; ++j) {
      const int a = std::min(15, (px[2 * j][3] + 8) / 17), b = std::min(15, (px[2 * j + 1][3] + 8) / 17);
      out[j] = uint8_t(a | (b << 4));
    }
    std::memcpy(out + 8, color, 8);
    return;
  }
  EncodeRamp(px, 3, out);
  std::memcpy(out + 8, color, 8);
}

// Area-average resize (also fine for the 2:1 steps between mips).
Bytes Resize(const Bytes& src, int sw, int sh, int dw, int dh) {
  if (sw == dw && sh == dh) return src;
  Bytes out(size_t(dw) * size_t(dh) * 4);
  const double sx = double(sw) / dw, sy = double(sh) / dh;
  for (int y = 0; y < dh; ++y) {
    const double y0 = y * sy, y1 = (y + 1) * sy;
    for (int x = 0; x < dw; ++x) {
      const double x0 = x * sx, x1 = (x + 1) * sx;
      double acc[4] = {}, area = 0;
      for (int j = int(y0); j < sh && j < y1; ++j) {
        const double wy = std::min(y1, j + 1.0) - std::max(y0, double(j));
        if (wy <= 0) continue;
        for (int i = int(x0); i < sw && i < x1; ++i) {
          const double wx = std::min(x1, i + 1.0) - std::max(x0, double(i));
          if (wx <= 0) continue;
          const uint8_t* p = src.data() + (size_t(j) * sw + i) * 4;
          for (int c = 0; c < 4; ++c) acc[c] += p[c] * wx * wy;
          area += wx * wy;
        }
      }
      uint8_t* o = out.data() + (size_t(y) * dw + x) * 4;
      for (int c = 0; c < 4; ++c) o[c] = area > 0 ? uint8_t(std::lround(acc[c] / area)) : 0;
    }
  }
  return out;
}

Texture ParseOrThrow(const Bytes& data) {
  Texture tex;
  if (!Parse(data, tex)) throw std::runtime_error("no DXT texture this can read in the RW4 file");
  return tex;
}

}  // namespace

bool TextureSize(const Bytes& file, int& width, int& height) {
  Texture tex;
  if (!Parse(file, tex)) return false;
  width = tex.width;
  height = tex.height;
  return true;
}

void EncodeTexture(Bytes& file, const Bytes& rgba, int width, int height) {
  const Texture tex = ParseOrThrow(file);
  if (width <= 0 || height <= 0 || rgba.size() != size_t(width) * size_t(height) * 4) {
    throw std::runtime_error("bad image size");
  }
  const int bpb = tex.bpb();
  Bytes image = Resize(rgba, width, height, tex.width, tex.height);
  int iw = tex.width, ih = tex.height;
  for (const Level& level : tex.Layout()) {
    if (level.level) {
      image = Resize(image, iw, ih, level.width, level.height);
      iw = level.width;
      ih = level.height;
    }
    const int wb = (level.width + 3) / 4, hb = (level.height + 3) / 4;
    for (int by = 0; by < hb; ++by) {
      for (int bx = 0; bx < wb; ++bx) {
        uint8_t px[16][4];
        for (int k = 0; k < 16; ++k) {
          const int x = std::min(bx * 4 + k % 4, iw - 1), y = std::min(by * 4 + k / 4, ih - 1);
          std::memcpy(px[k], image.data() + (size_t(y) * iw + x) * 4, 4);
        }
        uint8_t block[16];
        EncodeBlock(px, tex.format, block);
        for (int i = 0; i < bpb; i += 2) std::swap(block[i], block[i + 1]);
        const size_t at = tex.base + level.offset +
                          TiledIndex(bx + level.bx, by + level.by, level.pitch, bpb) * size_t(bpb);
        if (at + size_t(bpb) > file.size()) throw std::runtime_error("texture level out of range");
        std::memcpy(file.data() + at, block, size_t(bpb));
      }
    }
  }
}

void CopyTexturePixels(const Bytes& from, Bytes& to) {
  const Texture a = ParseOrThrow(from), b = ParseOrThrow(to);
  if (a.format != b.format || a.width != b.width || a.height != b.height || a.mip_max != b.mip_max ||
      a.packed != b.packed || a.mip_address != b.mip_address || from.size() != to.size()) {
    throw std::runtime_error("the textures differ in size or format");
  }
  std::memcpy(to.data() + kHeader, from.data() + kHeader, from.size() - kHeader);
}

namespace {

// The named textures in a texture library: each raster section's fetch constant (at +0x1C)
// describes the blob section just before it. Names ("<name>.Raster") are listed in the
// header in the same order as the raster sections.
struct NamedRaster {
  std::string name;
  Texture tex;
};

std::vector<NamedRaster> ListRasters(const Bytes& file) {
  if (file.size() < 0x48 || std::memcmp(file.data() + 1, "RW4", 3) != 0) {
    throw std::runtime_error("not an RW4 file");
  }
  const uint32_t count = Be32(file.data() + 0x20);
  const size_t table = Be32(file.data() + 0x30), body = Be32(file.data() + 0x44);
  std::vector<std::string> names;
  {
    const std::string head(reinterpret_cast<const char*>(file.data()), std::min(body, file.size()));
    size_t at = 0;
    while ((at = head.find(".Raster", at)) != std::string::npos) {
      size_t start = at;
      while (start > 0 && (std::isalnum(uint8_t(head[start - 1])) || head[start - 1] == '_')) --start;
      names.push_back(head.substr(start, at - start));
      at += 7;
    }
  }
  std::vector<NamedRaster> out;
  for (uint32_t i = 1; i < count; ++i) {
    const uint8_t* e = file.data() + table + 24 * i;
    if (table + 24 * (i + 1) > file.size() || Be32(e + 20) != kRaster) continue;
    const uint8_t* blob = e - 24;
    if (Be32(blob + 20) != kBlob) continue;
    const size_t off = Be32(e);
    if (off + 0x1C + 24 > file.size()) continue;
    uint32_t w[6];
    for (int k = 0; k < 6; ++k) w[k] = Be32(file.data() + off + 0x1C + 4 * k);
    Texture t;
    t.format = int(w[1] & 0x3F);
    if (t.format != kDxt1 && t.format != kDxt3 && t.format != kDxt5 && t.format != kDxn) continue;
    t.width = int(w[2] & 0x1FFF) + 1;
    t.height = int((w[2] >> 13) & 0x1FFF) + 1;
    t.mip_max = int((w[4] >> 6) & 0xF);
    t.packed = (w[5] >> 11) & 1;
    t.mip_address = size_t(w[5] >> 12) * 4096;
    t.base = body + Be32(blob);
    if (t.base + t.TotalBytes() > file.size()) continue;
    const size_t n = out.size();
    out.push_back({n < names.size() ? names[n] : std::string(), t});
  }
  return out;
}

const Texture& FindRaster(const std::vector<NamedRaster>& rasters, const std::string& name) {
  for (const auto& r : rasters) {
    if (r.name == name) return r.tex;
  }
  throw std::runtime_error("no raster " + name + " in the texture library");
}

void EncodeLevels(Bytes& file, const Texture& tex, const Bytes& rgba, int width, int height) {
  if (width <= 0 || height <= 0 || rgba.size() != size_t(width) * size_t(height) * 4) {
    throw std::runtime_error("bad image size");
  }
  const int bpb = tex.bpb();
  Bytes image = Resize(rgba, width, height, tex.width, tex.height);
  int iw = tex.width, ih = tex.height;
  for (const Level& level : tex.Layout()) {
    if (level.level) {
      image = Resize(image, iw, ih, level.width, level.height);
      iw = level.width;
      ih = level.height;
    }
    const int wb = (level.width + 3) / 4, hb = (level.height + 3) / 4;
    for (int by = 0; by < hb; ++by) {
      for (int bx = 0; bx < wb; ++bx) {
        uint8_t px[16][4];
        for (int k = 0; k < 16; ++k) {
          const int x = std::min(bx * 4 + k % 4, iw - 1), y = std::min(by * 4 + k / 4, ih - 1);
          std::memcpy(px[k], image.data() + (size_t(y) * iw + x) * 4, 4);
        }
        uint8_t block[16];
        EncodeBlock(px, tex.format, block);
        for (int i = 0; i < bpb; i += 2) std::swap(block[i], block[i + 1]);
        const size_t at = tex.base + level.offset +
                          TiledIndex(bx + level.bx, by + level.by, level.pitch, bpb) * size_t(bpb);
        if (at + size_t(bpb) > file.size()) throw std::runtime_error("texture level out of range");
        std::memcpy(file.data() + at, block, size_t(bpb));
      }
    }
  }
}

}  // namespace

std::vector<std::string> RasterNames(const Bytes& file) {
  std::vector<std::string> out;
  for (const auto& r : ListRasters(file)) out.push_back(r.name);
  return out;
}

Bytes DecodeRaster(const Bytes& file, const std::string& name, int& width, int& height) {
  const auto rasters = ListRasters(file);
  const Texture& tex = FindRaster(rasters, name);
  const Level level = tex.Layout().front();
  const int bpb = tex.bpb();
  width = tex.width;
  height = tex.height;
  Bytes out(size_t(width) * size_t(height) * 4);
  const int wb = (width + 3) / 4, hb = (height + 3) / 4;
  for (int by = 0; by < hb; ++by) {
    for (int bx = 0; bx < wb; ++bx) {
      const size_t at = tex.base + TiledIndex(bx, by, level.pitch, bpb) * size_t(bpb);
      if (at + size_t(bpb) > file.size()) throw std::runtime_error("texture level out of range");
      uint8_t block[16];
      std::memcpy(block, file.data() + at, size_t(bpb));
      for (int i = 0; i < bpb; i += 2) std::swap(block[i], block[i + 1]);
      uint8_t px[16][4];
      DecodeBlock(block, tex.format, px);
      for (int k = 0; k < 16; ++k) {
        const int x = bx * 4 + k % 4, y = by * 4 + k / 4;
        if (x < width && y < height) std::memcpy(out.data() + (size_t(y) * width + x) * 4, px[k], 4);
      }
    }
  }
  return out;
}

void EncodeRaster(Bytes& file, const std::string& name, const Bytes& rgba, int width, int height) {
  const auto rasters = ListRasters(file);
  EncodeLevels(file, FindRaster(rasters, name), rgba, width, height);
}

int RenameInHeader(Bytes& file, const std::string& from, const std::string& to) {
  if (from.size() != to.size() || from.empty()) throw std::runtime_error("names must keep their length");
  const size_t body = file.size() >= 0x48 ? std::min<size_t>(Be32(file.data() + 0x44), file.size()) : 0;
  int n = 0;
  for (size_t i = 0; i + from.size() <= body; ++i) {
    if (std::memcmp(file.data() + i, from.data(), from.size()) == 0) {
      std::memcpy(file.data() + i, to.data(), to.size());
      i += from.size() - 1;
      ++n;
    }
  }
  return n;
}

void TintTexture(Bytes& file, float r, float g, float b) {
  const Texture tex = ParseOrThrow(file);
  if (tex.format == kDxt1) throw std::runtime_error("only textures with alpha can be tinted");
  const int bpb = tex.bpb();
  // Every block's two colour endpoints (big-endian RGB565 at +8 and +10); the colours
  // between them follow, as they're mixed from the endpoints.
  std::vector<size_t> blocks;
  for (const Level& level : tex.Layout()) {
    const int wb = (level.width + 3) / 4, hb = (level.height + 3) / 4;
    for (int by = 0; by < hb; ++by) {
      for (int bx = 0; bx < wb; ++bx) {
        const size_t at = tex.base + level.offset +
                          TiledIndex(bx + level.bx, by + level.by, level.pitch, bpb) * size_t(bpb);
        if (at + size_t(bpb) > file.size()) throw std::runtime_error("texture level out of range");
        blocks.push_back(at);
      }
    }
  }
  auto unpack = [](uint16_t c, float rgb[3]) {
    rgb[0] = float(c >> 11) / 31.0f;
    rgb[1] = float((c >> 5) & 63) / 63.0f;
    rgb[2] = float(c & 31) / 31.0f;
  };
  auto luma = [](const float rgb[3]) { return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2]; };
  // The mean brightness of the opaque blocks (DXT3 alpha: 4 bits a pixel at +0..7).
  double sum = 0, count = 0;
  for (const size_t at : blocks) {
    int opaque = 0;
    for (int j = 0; j < 8; ++j) opaque += ((file[at + j] & 15) >= 12) + ((file[at + j] >> 4) >= 12);
    if (tex.format == kDxt3 && opaque < 12) continue;
    for (int e = 0; e < 2; ++e) {
      float rgb[3];
      unpack(uint16_t(file[at + 8 + 2 * e] << 8 | file[at + 9 + 2 * e]), rgb);
      sum += luma(rgb);
      count += 1;
    }
  }
  const float mean = count ? std::max(0.02f, float(sum / count)) : 0.25f;
  const float target[3] = {r, g, b};
  for (const size_t at : blocks) {
    for (int e = 0; e < 2; ++e) {
      uint8_t* p = file.data() + at + 8 + 2 * e;
      float rgb[3];
      unpack(uint16_t(p[0] << 8 | p[1]), rgb);
      const float k = luma(rgb) / mean;
      const int cr = std::clamp(int(std::lround(target[0] * k * 31)), 0, 31);
      const int cg = std::clamp(int(std::lround(target[1] * k * 63)), 0, 63);
      const int cb = std::clamp(int(std::lround(target[2] * k * 31)), 0, 31);
      const uint16_t c = uint16_t(cr << 11 | cg << 5 | cb);
      p[0] = uint8_t(c >> 8);
      p[1] = uint8_t(c);
    }
  }
}

Bytes BlankModel(const Bytes& file) {
  if (file.size() < 0x48 || std::memcmp(file.data() + 1, "RW4", 3) != 0) {
    throw std::runtime_error("not an RW4 file");
  }
  const uint32_t count = Be32(file.data() + 0x20);
  const size_t table = Be32(file.data() + 0x30);
  const size_t body = Be32(file.data() + 0x44);
  if (table + size_t(count) * 24 > file.size()) throw std::runtime_error("bad RW4 section table");
  auto entry = [&](uint32_t i, int word) { return Be32(file.data() + table + size_t(i) * 24 + 4 * word); };
  Bytes out = file;
  int cleared = 0;
  for (uint32_t i = 0; i < count; ++i) {
    if (entry(i, 5) != kIndexBuffer) continue;
    const size_t header = entry(i, 0);
    if (header + 28 > file.size()) throw std::runtime_error("bad RW4 index buffer");
    const uint32_t blob = Be32(file.data() + header + 24);
    if (blob >= count || entry(blob, 5) != kBlob) throw std::runtime_error("index buffer without data");
    const size_t at = body + entry(blob, 0), size = entry(blob, 2);
    if (at + size > out.size()) throw std::runtime_error("index data out of range");
    std::memset(out.data() + at, 0, size);
    ++cleared;
  }
  if (!cleared) throw std::runtime_error("model has no index buffer");
  return out;
}


// --- Mask shells -----------------------------------------------------------------------------
//
// Player heads (rendering/player/head_<id>.rx2): one vertex descriptor (0x20004) shared by
// the meshes (0x20009: ?, vertex count, ?, index count, index buffer section, vertex buffer
// section; the vertex data is the blob just before the vertex buffer section). Meshes are
// named in file order by "geo_<name>Shape.VertexBuffer" strings: leye, reye, head, mouthbag.
// Vertex: float3 position (y up, +z forward), DEC3N normal and tangent, ushort2n UV,
// 4 x u16 bone registers and 4 x u16 weights (summing to 65535).

namespace {

constexpr uint32_t kVertexDesc = 0x20004, kMeshSection = 0x20009;
constexpr uint32_t kFloat3 = 0x2A23B9, kDec3n = 0x2A2187, kUshort2n = 0x2C2059;

uint32_t Get32(const Bytes& b, size_t at) {
  if (at + 4 > b.size()) throw std::runtime_error("model data out of range");
  return Be32(b.data() + at);
}
void Put32(Bytes& b, size_t at, uint32_t v) {
  b[at] = uint8_t(v >> 24); b[at + 1] = uint8_t(v >> 16); b[at + 2] = uint8_t(v >> 8); b[at + 3] = uint8_t(v);
}
uint16_t Get16(const Bytes& b, size_t at) { return uint16_t(b[at] << 8 | b[at + 1]); }
void Put16(Bytes& b, size_t at, uint16_t v) { b[at] = uint8_t(v >> 8); b[at + 1] = uint8_t(v); }
float GetF(const Bytes& b, size_t at) {
  const uint32_t u = Get32(b, at);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
void PutF(Bytes& b, size_t at, float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  Put32(b, at, u);
}

using Vec3 = std::array<double, 3>;
Vec3 Sub(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3 Cross(const Vec3& a, const Vec3& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double Dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3 Normalized(const Vec3& v) {
  const double l = std::sqrt(Dot(v, v));
  return l > 1e-12 ? Vec3{v[0] / l, v[1] / l, v[2] / l} : v;
}

Vec3 FromDec3n(uint32_t w) {
  Vec3 out;
  for (int i = 0; i < 3; ++i) {
    int v = int((w >> (10 * i)) & 0x3FF);
    if (v >= 512) v -= 1024;
    out[i] = v / 511.0;
  }
  return out;
}
uint32_t ToDec3n(const Vec3& v, uint32_t old) {
  uint32_t w = old & 0xC0000000u;
  for (int i = 0; i < 3; ++i) {
    const int q = int(std::lround(std::clamp(v[i], -1.0, 1.0) * 511.0));
    w |= (uint32_t(q) & 0x3FF) << (10 * i);
  }
  return w;
}

struct Section {
  uint32_t type;
  size_t at, size;
};

std::vector<Section> Sections(const Bytes& file) {
  if (file.size() < 0x48 || std::memcmp(file.data() + 1, "RW4", 3) != 0) throw std::runtime_error("not an RW4 file");
  const uint32_t count = Be32(file.data() + 0x20);
  const size_t table = Be32(file.data() + 0x30), body = Be32(file.data() + 0x44);
  if (table + size_t(count) * 24 > file.size()) throw std::runtime_error("bad RW4 section table");
  std::vector<Section> out;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* e = file.data() + table + size_t(i) * 24;
    const uint32_t type = Be32(e + 20);
    const size_t at = Be32(e) + (type == kBlob ? body : 0), size = Be32(e + 8);
    if (at + size > file.size()) throw std::runtime_error("RW4 section out of range");
    out.push_back({type, at, size});
  }
  return out;
}

// Least squares: the coefficients c minimising |A c - z|, from the normal equations.
template <size_t N>
std::array<double, N> Fit(const std::vector<std::array<double, N>>& rows, const std::vector<double>& z) {
  double m[N][N + 1] = {};
  for (size_t r = 0; r < rows.size(); ++r) {
    for (size_t i = 0; i < N; ++i) {
      for (size_t j = 0; j < N; ++j) m[i][j] += rows[r][i] * rows[r][j];
      m[i][N] += rows[r][i] * z[r];
    }
  }
  for (size_t c = 0; c < N; ++c) {
    size_t pivot = c;
    for (size_t r = c + 1; r < N; ++r) {
      if (std::fabs(m[r][c]) > std::fabs(m[pivot][c])) pivot = r;
    }
    if (std::fabs(m[pivot][c]) < 1e-18) throw std::runtime_error("mask fit is singular");
    for (size_t j = 0; j <= N; ++j) std::swap(m[c][j], m[pivot][j]);
    for (size_t r = 0; r < N; ++r) {
      if (r == c) continue;
      const double f = m[r][c] / m[c][c];
      for (size_t j = c; j <= N; ++j) m[r][j] -= f * m[c][j];
    }
  }
  std::array<double, N> out;
  for (size_t i = 0; i < N; ++i) out[i] = m[i][N] / m[i][i];
  return out;
}

std::array<double, 7> ShellBasis(double x, double y) { return {1, x * x, y, y * y, x * x * y, x * x * x * x, y * y * y}; }

}  // namespace

int MaskShell(Bytes& file, const Bytes& rgba, int width, int height) {
  if (width < 2 || height < 2 || rgba.size() < size_t(width) * height * 4) throw std::runtime_error("bad mask shape image");
  const auto secs = Sections(file);

  // The vertex layout.
  size_t pos_off = SIZE_MAX, nrm_off = SIZE_MAX, tan_off = SIZE_MAX, uv_off = SIZE_MAX, bone_off = SIZE_MAX,
         wgt_off = SIZE_MAX;
  int descs = 0;
  for (const auto& s : secs) {
    if (s.type != kVertexDesc) continue;
    ++descs;
    for (size_t i = 4; i + 2 < s.size / 4; i += 3) {
      const uint32_t off = Get32(file, s.at + 4 * i), type = Get32(file, s.at + 4 * i + 4),
                     usage = Get32(file, s.at + 4 * i + 8) >> 16;
      if (type == kFloat3 && usage == 0) pos_off = off;
      else if (type == kDec3n && usage == 3) nrm_off = off;
      else if (type == kDec3n && usage == 6) tan_off = off;
      else if (type == kUshort2n && usage == 5) uv_off = off;
      else if (usage == 2) bone_off = off;  // blend indices
      else if (usage == 1) wgt_off = off;   // blend weights
    }
  }
  if (descs != 1 || pos_off == SIZE_MAX || nrm_off == SIZE_MAX || uv_off == SIZE_MAX || bone_off == SIZE_MAX ||
      wgt_off == SIZE_MAX) {
    throw std::runtime_error("not a player head model");
  }

  // Mesh names, in file order.
  std::vector<std::string> names;
  {
    const std::string text(file.begin(), file.end());
    const std::string tail = "Shape.VertexBuffer";
    for (size_t at = text.find(tail); at != std::string::npos; at = text.find(tail, at + 1)) {
      const size_t geo = text.rfind("geo_", at);
      if (geo != std::string::npos && at - geo < 64) names.push_back(text.substr(geo + 4, at - geo - 4));
    }
  }

  struct Mesh {
    std::string name;
    size_t verts, vcount, stride, indices, icount, index_size;
  };
  std::vector<Mesh> meshes;
  for (const auto& s : secs) {
    if (s.type != kMeshSection) continue;
    const uint32_t vcount = Get32(file, s.at + 4), icount = Get32(file, s.at + 12), ib = Get32(file, s.at + 16),
                   vb = Get32(file, s.at + 20);
    if (vb == 0 || vb >= secs.size() || ib >= secs.size() || secs[vb - 1].type != kBlob || secs[ib].type != kIndexBuffer) {
      throw std::runtime_error("unexpected mesh layout");
    }
    const size_t stride = Get32(file, secs[vb].at + 32) >> 16;
    const uint32_t iblob = Get32(file, secs[ib].at + 24);
    if (iblob >= secs.size() || secs[iblob].type != kBlob) throw std::runtime_error("index buffer without data");
    if (size_t(vcount) * stride > secs[vb - 1].size || size_t(icount) * 2 > secs[iblob].size) {
      throw std::runtime_error("mesh data out of range");
    }
    meshes.push_back({meshes.size() < names.size() ? names[meshes.size()] : "", secs[vb - 1].at, vcount, stride,
                      secs[iblob].at, icount, secs[iblob].size});
  }
  const auto head = std::find_if(meshes.begin(), meshes.end(), [](const Mesh& m) { return m.name == "head"; });
  if (head == meshes.end()) throw std::runtime_error("model has no head mesh");
  const Mesh& m = *head;

  // How much of the mask covers each vertex, from the shape's red channel at its UV.
  const size_t n = m.vcount;
  std::vector<Vec3> pos(n);
  std::vector<double> u(n), v(n), cover(n), relief(n);
  auto shape = [&](int x, int y) { return rgba[(size_t(y) * width + x) * 4] / 255.0; };
  auto sculpt = [&](int x, int y) { return rgba[(size_t(y) * width + x) * 4 + 1] / 255.0; };
  for (size_t i = 0; i < n; ++i) {
    const size_t at = m.verts + i * m.stride;
    pos[i] = {GetF(file, at + pos_off), GetF(file, at + pos_off + 4), GetF(file, at + pos_off + 8)};
    u[i] = Get16(file, at + uv_off) / 65535.0;
    v[i] = Get16(file, at + uv_off + 2) / 65535.0;
    const double fx = std::clamp(u[i] * width - 0.5, 0.0, width - 1.001), fy = std::clamp(v[i] * height - 0.5, 0.0, height - 1.001);
    const int x0 = int(fx), y0 = int(fy);
    const double ax = fx - x0, ay = fy - y0;
    cover[i] = pos[i][2] > 0 ? shape(x0, y0) * (1 - ax) * (1 - ay) + shape(x0 + 1, y0) * ax * (1 - ay) +
                                   shape(x0, y0 + 1) * (1 - ax) * ay + shape(x0 + 1, y0 + 1) * ax * ay
                             : 0.0;
    relief[i] = sculpt(x0, y0) * (1 - ax) * (1 - ay) + sculpt(x0 + 1, y0) * ax * (1 - ay) +
                sculpt(x0, y0 + 1) * (1 - ax) * ay + sculpt(x0 + 1, y0 + 1) * ax * ay;
  }

  // The shell: a smooth surface z = f(x, y), symmetric left to right, fitted to the face
  // under the mask. It stands 1 cm out from the face, keeps a tenth of the face's features,
  // and takes the mask's own sculpt (brows, nose, a jutting muzzle) from the shape's green
  // channel, up to 2.4 cm further out. The eye holes stay on the face, as deep sockets.
  std::vector<std::array<double, 7>> rows;
  std::vector<double> zs;
  for (size_t i = 0; i < n; ++i) {
    if (cover[i] <= 0.5) continue;
    rows.push_back(ShellBasis(pos[i][0], pos[i][1]));
    zs.push_back(pos[i][2]);
  }
  if (rows.size() < 50) throw std::runtime_error("the mask shape covers too little of this head");
  const auto c = Fit(rows, zs);
  std::vector<Vec3> moved = pos;
  int count = 0;
  for (size_t i = 0; i < n; ++i) {
    if (cover[i] <= 0) continue;
    const auto b = ShellBasis(pos[i][0], pos[i][1]);
    double f = 0;
    for (size_t k = 0; k < b.size(); ++k) f += b[k] * c[k];
    const double target = f + 0.010 + 0.024 * relief[i] + 0.1 * (pos[i][2] - f);
    moved[i][2] = pos[i][2] + cover[i] * (target - pos[i][2]);
    ++count;
  }

  // Triangles (strips, 0xFFFF restarts) for the new normals, welded across UV seams.
  std::vector<std::array<uint32_t, 3>> tris;
  {
    std::vector<uint32_t> run;
    for (size_t k = 0; k < m.icount; ++k) {
      const uint16_t idx = Get16(file, m.indices + 2 * k);
      if (idx == 0xFFFF) {
        run.clear();
        continue;
      }
      if (idx >= n) throw std::runtime_error("index out of range");
      run.push_back(idx);
      if (run.size() < 3) continue;
      const uint32_t a = run[run.size() - 3], b = run[run.size() - 2], d = run[run.size() - 1];
      if (a == b || b == d || a == d) continue;
      tris.push_back(run.size() % 2 ? std::array<uint32_t, 3>{a, b, d} : std::array<uint32_t, 3>{b, a, d});
    }
  }
  std::map<std::array<long long, 3>, size_t> weld;
  std::vector<size_t> group(n);
  for (size_t i = 0; i < n; ++i) {
    const std::array<long long, 3> key = {std::llround(pos[i][0] * 1e5), std::llround(pos[i][1] * 1e5),
                                          std::llround(pos[i][2] * 1e5)};
    group[i] = weld.emplace(key, weld.size()).first->second;
  }
  std::vector<Vec3> acc(weld.size(), Vec3{0, 0, 0});
  for (const auto& t : tris) {
    const Vec3 fn = Cross(Sub(moved[t[1]], moved[t[0]]), Sub(moved[t[2]], moved[t[0]]));
    for (const uint32_t i : t) {
      Vec3& a = acc[group[i]];
      a = {a[0] + fn[0], a[1] + fn[1], a[2] + fn[2]};
    }
  }
  // The strip winding's sign, from the model's own normals.
  double agree = 0;
  std::vector<Vec3> old_normal(n);
  for (size_t i = 0; i < n; ++i) {
    old_normal[i] = FromDec3n(Get32(file, m.verts + i * m.stride + nrm_off));
    agree += Dot(Normalized(acc[group[i]]), old_normal[i]);
  }
  const double sign = agree < 0 ? -1.0 : 1.0;

  // The head bone: the one most vertices are bound to alone. The shell moves with it only,
  // so the jaw and brows don't bend it.
  std::unordered_map<uint16_t, int> alone;
  for (size_t i = 0; i < n; ++i) {
    const size_t at = m.verts + i * m.stride;
    if (Get16(file, at + wgt_off) == 0xFFFF) ++alone[Get16(file, at + bone_off)];
  }
  if (alone.empty()) throw std::runtime_error("no head bone found");
  const uint16_t head_bone =
      std::max_element(alone.begin(), alone.end(), [](const auto& a, const auto& b) { return a.second < b.second; })->first;

  for (size_t i = 0; i < n; ++i) {
    if (cover[i] <= 0) continue;
    const size_t at = m.verts + i * m.stride;
    PutF(file, at + pos_off + 8, float(moved[i][2]));
    const Vec3 fresh = Normalized(acc[group[i]]);
    const Vec3 nn = Normalized({old_normal[i][0] * (1 - cover[i]) + sign * fresh[0] * cover[i],
                                old_normal[i][1] * (1 - cover[i]) + sign * fresh[1] * cover[i],
                                old_normal[i][2] * (1 - cover[i]) + sign * fresh[2] * cover[i]});
    Put32(file, at + nrm_off, ToDec3n(nn, Get32(file, at + nrm_off)));
    if (tan_off != SIZE_MAX) {
      const Vec3 t = FromDec3n(Get32(file, at + tan_off));
      const double d = Dot(t, nn);
      Put32(file, at + tan_off, ToDec3n(Normalized({t[0] - nn[0] * d, t[1] - nn[1] * d, t[2] - nn[2] * d}),
                                        Get32(file, at + tan_off)));
    }
    if (cover[i] >= 0.5) {
      for (int k = 0; k < 4; ++k) {
        Put16(file, at + bone_off + 2 * k, head_bone);
        Put16(file, at + wgt_off + 2 * k, k == 0 ? 0xFFFF : 0);
      }
    }
  }

  // The inside of the mouth has nothing to show behind a mask: drawn as nothing.
  for (const Mesh& mesh : meshes) {
    if (mesh.name == "mouthbag") std::memset(file.data() + mesh.indices, 0, mesh.index_size);
  }
  return count;
}

// Single-mesh models (sticks, pants): the same layout as the heads, one 0x20009 mesh whose
// vertex buffer (0x20005: words 6-7 a fetch constant whose second word holds the blob's
// byte size, word 8 the stride << 16, word 9 the vertex count) and index buffer (0x20007:
// word 6 its blob, word 7 the byte size, word 8 the index count; 16-bit strips, 0xFFFF
// restarting) point at blobs in the body (header 0x44 its offset, 0x54 its size).

namespace {

constexpr uint32_t kVertexBuffer = 0x20005;

struct MeshLayout {
  size_t stride = 0, pos = 0, nrm = 0, tan = 0, uv = 0, bones = 0, weights = 0;
  size_t mesh_at = 0, vb_index = 0, ib_index = 0;
  size_t vblob_index = 0, iblob_index = 0;
  uint32_t vcount = 0, icount = 0;
};

// The names of a model's meshes, in file order ("geo_<name>Shape.VertexBuffer").
std::vector<std::string> MeshNames(const Bytes& file) {
  std::vector<std::string> names;
  const std::string text(file.begin(), file.end());
  const std::string tail = "Shape.VertexBuffer";
  for (size_t at = text.find(tail); at != std::string::npos; at = text.find(tail, at + 1)) {
    const size_t geo = text.rfind("geo_", at);
    if (geo != std::string::npos && at - geo < 64) names.push_back(text.substr(geo + 4, at - geo - 4));
  }
  return names;
}

// The layout of the model's only mesh, or (with `name`) of its mesh of that name.
MeshLayout Layout(const Bytes& file, const std::vector<Section>& secs, const std::string* name = nullptr) {
  MeshLayout l;
  size_t meshes = 0;
  bool desc = false;
  size_t want = 0;
  if (name) {
    const auto names = MeshNames(file);
    const auto it = std::find(names.begin(), names.end(), *name);
    if (it == names.end()) throw std::runtime_error("model has no " + *name + " mesh");
    want = size_t(it - names.begin());
  }
  for (size_t k = 0; k < secs.size(); ++k) {
    const Section& s = secs[k];
    if (s.type == kVertexDesc) {
      desc = true;
      for (size_t i = 4; i + 2 < s.size / 4; i += 3) {
        const uint32_t off = Get32(file, s.at + 4 * i), type = Get32(file, s.at + 4 * i + 4),
                       usage = Get32(file, s.at + 4 * i + 8) >> 16;
        if (type == kFloat3 && usage == 0) l.pos = off;
        else if (type == kDec3n && usage == 3) l.nrm = off;
        else if (type == kDec3n && usage == 6) l.tan = off;
        else if (type == kUshort2n && usage == 5) l.uv = off;
        else if (usage == 2) l.bones = off;
        else if (usage == 1) l.weights = off;
      }
    } else if (s.type == kMeshSection) {
      if (name && meshes++ != want) continue;
      if (!name) ++meshes;
      l.mesh_at = s.at;
      l.vcount = Get32(file, s.at + 4);
      l.icount = Get32(file, s.at + 12);
      l.ib_index = Get32(file, s.at + 16);
      l.vb_index = Get32(file, s.at + 20);
    }
  }
  if (!desc || (name ? meshes <= want : meshes != 1) || l.vb_index == 0 || l.vb_index >= secs.size() || l.ib_index >= secs.size() ||
      secs[l.vb_index].type != kVertexBuffer || secs[l.ib_index].type != kIndexBuffer ||
      secs[l.vb_index - 1].type != kBlob) {
    throw std::runtime_error("not a single-mesh model");
  }
  l.vblob_index = l.vb_index - 1;
  l.iblob_index = Get32(file, secs[l.ib_index].at + 24);
  if (l.iblob_index >= secs.size() || secs[l.iblob_index].type != kBlob) throw std::runtime_error("index buffer without data");
  l.stride = Get32(file, secs[l.vb_index].at + 32) >> 16;
  if (l.stride < 40 || l.nrm == 0 || l.uv == 0) throw std::runtime_error("unexpected vertex layout");
  if (size_t(l.vcount) * l.stride > secs[l.vblob_index].size || size_t(l.icount) * 2 > secs[l.iblob_index].size) {
    throw std::runtime_error("mesh larger than its data");
  }
  return l;
}

size_t Align(size_t v, size_t a) { return (v + a - 1) / a * a; }

}  // namespace

Mesh ReadMesh(const Bytes& file) { return ReadMesh(file, std::string()); }
void WriteMesh(Bytes& file, const Mesh& mesh) { WriteMesh(file, mesh, std::string()); }

void HideMesh(Bytes& file, const std::string& name) {
  const auto secs = Sections(file);
  const MeshLayout l = Layout(file, secs, &name);
  std::memset(file.data() + secs[l.iblob_index].at, 0, secs[l.iblob_index].size);
}

Mesh ReadMesh(const Bytes& file, const std::string& name) {
  const auto secs = Sections(file);
  const MeshLayout l = Layout(file, secs, name.empty() ? nullptr : &name);
  Mesh mesh;
  const size_t vb = secs[l.vblob_index].at, ib = secs[l.iblob_index].at;
  for (uint32_t v = 0; v < l.vcount; ++v) {
    const size_t at = vb + size_t(v) * l.stride;
    MeshVertex x;
    for (int c = 0; c < 3; ++c) x.pos[c] = GetF(file, at + l.pos + 4 * c);
    const Vec3 n = FromDec3n(Get32(file, at + l.nrm));
    for (int c = 0; c < 3; ++c) x.normal[c] = float(n[c]);
    for (int c = 0; c < 2; ++c) x.uv[c] = Get16(file, at + l.uv + 2 * c) / 65535.0f;
    for (int c = 0; c < 4; ++c) {
      x.bones[c] = Get16(file, at + l.bones + 2 * c);
      x.weights[c] = Get16(file, at + l.weights + 2 * c);
    }
    mesh.vertices.push_back(x);
  }
  std::vector<uint32_t> run;
  for (uint32_t i = 0; i < l.icount; ++i) {
    const uint16_t index = Get16(file, ib + 2 * size_t(i));
    if (index == 0xFFFF) {
      run.clear();
      continue;
    }
    run.push_back(index);
    if (run.size() < 3) continue;
    const uint32_t a = run[run.size() - 3], b = run[run.size() - 2], c = run.back();
    if (a == b || b == c || a == c || c >= l.vcount || a >= l.vcount || b >= l.vcount) continue;
    if (run.size() % 2) mesh.triangles.insert(mesh.triangles.end(), {a, b, c});
    else mesh.triangles.insert(mesh.triangles.end(), {b, a, c});
  }
  return mesh;
}

void WriteMesh(Bytes& file, const Mesh& mesh, const std::string& name) {
  const auto secs = Sections(file);
  const MeshLayout l = Layout(file, secs, name.empty() ? nullptr : &name);
  if (mesh.vertices.size() >= 0xFFFF || mesh.triangles.size() % 3) throw std::runtime_error("mesh too large");

  // Tangents from the UVs, per vertex.
  std::vector<Vec3> tangent(mesh.vertices.size(), Vec3{0, 0, 0});
  for (size_t t = 0; t + 2 < mesh.triangles.size(); t += 3) {
    const MeshVertex& a = mesh.vertices[mesh.triangles[t]];
    const MeshVertex& b = mesh.vertices[mesh.triangles[t + 1]];
    const MeshVertex& c = mesh.vertices[mesh.triangles[t + 2]];
    const Vec3 e1{b.pos[0] - a.pos[0], b.pos[1] - a.pos[1], b.pos[2] - a.pos[2]};
    const Vec3 e2{c.pos[0] - a.pos[0], c.pos[1] - a.pos[1], c.pos[2] - a.pos[2]};
    const double du1 = b.uv[0] - a.uv[0], dv1 = b.uv[1] - a.uv[1], du2 = c.uv[0] - a.uv[0], dv2 = c.uv[1] - a.uv[1];
    const double det = du1 * dv2 - du2 * dv1;
    if (std::fabs(det) < 1e-12) continue;
    const Vec3 tan{(e1[0] * dv2 - e2[0] * dv1) / det, (e1[1] * dv2 - e2[1] * dv1) / det, (e1[2] * dv2 - e2[2] * dv1) / det};
    for (int k = 0; k < 3; ++k) {
      Vec3& acc = tangent[mesh.triangles[t + k]];
      for (int c2 = 0; c2 < 3; ++c2) acc[c2] += tan[c2];
    }
  }

  Bytes vertices(Align(mesh.vertices.size() * l.stride, 32), 0);
  const Bytes old_vertex(file.begin() + secs[l.vblob_index].at, file.begin() + secs[l.vblob_index].at + l.stride);
  for (size_t v = 0; v < mesh.vertices.size(); ++v) {
    const MeshVertex& x = mesh.vertices[v];
    const size_t at = v * l.stride;
    std::memcpy(vertices.data() + at, old_vertex.data(), l.stride);  // fields this doesn't know
    for (int c = 0; c < 3; ++c) PutF(vertices, at + l.pos + 4 * c, x.pos[c]);
    const Vec3 n = Normalized(Vec3{x.normal[0], x.normal[1], x.normal[2]});
    Vec3 t = tangent[v];
    t = Sub(t, Vec3{n[0] * Dot(t, n), n[1] * Dot(t, n), n[2] * Dot(t, n)});
    if (Dot(t, t) < 1e-12) t = Cross(n, std::fabs(n[1]) < 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    Put32(vertices, at + l.nrm, ToDec3n(n, Get32(old_vertex, l.nrm)));
    Put32(vertices, at + l.tan, ToDec3n(Normalized(t), Get32(old_vertex, l.tan)));
    for (int c = 0; c < 2; ++c) {
      Put16(vertices, at + l.uv + 2 * c, uint16_t(std::lround(std::clamp(x.uv[c], 0.0f, 1.0f) * 65535.0f)));
    }
    for (int c = 0; c < 4; ++c) {
      Put16(vertices, at + l.bones + 2 * c, x.bones[c]);
      Put16(vertices, at + l.weights + 2 * c, x.weights[c]);
    }
  }
  Bytes indices;
  uint32_t icount = 0;
  for (size_t t = 0; t < mesh.triangles.size(); t += 3) {
    if (t) {
      indices.insert(indices.end(), {0xFF, 0xFF});
      ++icount;
    }
    for (int k = 0; k < 3; ++k) {
      indices.insert(indices.end(), {uint8_t(mesh.triangles[t + k] >> 8), uint8_t(mesh.triangles[t + k])});
      ++icount;
    }
  }
  indices.resize(Align(indices.size(), 4), 0);

  // The body again, blob by blob, with the two new ones.
  const size_t body = Be32(file.data() + 0x44), table = Be32(file.data() + 0x30);
  Bytes out(file.begin(), file.begin() + body);
  Bytes new_body;
  for (size_t k = 0; k < secs.size(); ++k) {
    if (secs[k].type != kBlob) continue;
    const Bytes* data = nullptr;
    Bytes old;
    if (k == l.vblob_index) data = &vertices;
    else if (k == l.iblob_index) data = &indices;
    else {
      old.assign(file.begin() + secs[k].at, file.begin() + secs[k].at + secs[k].size);
      data = &old;
    }
    new_body.resize(Align(new_body.size(), 32), 0);
    Put32(out, table + 24 * k, uint32_t(new_body.size()));
    Put32(out, table + 24 * k + 8, uint32_t(data->size()));
    new_body.insert(new_body.end(), data->begin(), data->end());
  }
  Put32(out, 0x54, uint32_t(new_body.size()));
  const size_t vb = secs[l.vb_index].at, ib = secs[l.ib_index].at;
  Put32(out, vb + 28, (Get32(out, vb + 28) & 0xFF000003u) | uint32_t(vertices.size()));
  Put32(out, vb + 36, uint32_t(mesh.vertices.size()));
  Put32(out, ib + 28, uint32_t(indices.size()));
  Put32(out, ib + 32, icount);
  Put32(out, l.mesh_at + 4, uint32_t(mesh.vertices.size()));
  Put32(out, l.mesh_at + 12, icount);
  out.insert(out.end(), new_body.begin(), new_body.end());
  file = std::move(out);
}

}  // namespace nhl3on3::rw4
