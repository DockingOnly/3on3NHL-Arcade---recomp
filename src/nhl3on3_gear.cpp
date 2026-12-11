// nhl3on3_gear.cpp - see nhl3on3_gear.h.

#include "nhl3on3_gear.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace nhl3on3 {

namespace {

using V3 = std::array<float, 3>;
constexpr float kPi = 3.14159265f;

V3 Add(const V3& a, const V3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 Sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 Mul(const V3& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
float Dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 Cross(const V3& a, const V3& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
V3 Unit(const V3& v) {
  const float l = std::sqrt(Dot(v, v));
  return l > 1e-9f ? Mul(v, 1 / l) : V3{0, 1, 0};
}

// A fixed sequence of numbers in [0, 1), so every build makes the same mop.
struct Random {
  uint32_t state = 0x70C51Eu;
  float Next() {
    state = state * 1664525u + 1013904223u;
    return (state >> 8) / 16777216.0f;
  }
};

rw4::MeshVertex Vertex(const V3& pos, const V3& normal, float u, float v, const rw4::MeshVertex& skin) {
  rw4::MeshVertex x = skin;
  x.pos = pos;
  x.normal = Unit(normal);
  x.uv = {u, v};
  return x;
}

// A tube along `path` with `sides` sides and per-point radius; its vertices and triangles
// go on `mesh`. A zero radius at the end closes it to a point.
void Tube(rw4::Mesh& mesh, const std::vector<V3>& path, const std::vector<float>& radius, int sides, float u,
          float v, const rw4::MeshVertex& skin) {
  const uint32_t first = uint32_t(mesh.vertices.size());
  V3 side = Unit(Cross(Sub(path.back(), path.front()), V3{0, 1, 0}));
  if (Dot(side, side) < 0.5f) side = {1, 0, 0};
  for (size_t i = 0; i < path.size(); ++i) {
    const V3 along = Unit(Sub(path[std::min(i + 1, path.size() - 1)], path[i > 0 ? i - 1 : 0]));
    const V3 a = Unit(Cross(along, side)), b = Unit(Cross(along, a));
    for (int s = 0; s < sides; ++s) {
      const float t = 2 * kPi * s / sides;
      const V3 out = Add(Mul(a, std::cos(t)), Mul(b, std::sin(t)));
      mesh.vertices.push_back(Vertex(Add(path[i], Mul(out, radius[i])), out, u, v, skin));
    }
  }
  for (uint32_t i = 0; i + 1 < path.size(); ++i) {
    for (uint32_t s = 0; s < uint32_t(sides); ++s) {
      const uint32_t s2 = (s + 1) % sides;
      const uint32_t a = first + i * sides + s, b = first + i * sides + s2;
      const uint32_t c = first + (i + 1) * sides + s, d = first + (i + 1) * sides + s2;
      mesh.triangles.insert(mesh.triangles.end(), {a, c, b, b, c, d});
    }
  }
}

}  // namespace

rw4::Mesh MopFromStick(const rw4::Mesh& stick, float white_u, float white_v, float dark_u, float dark_v) {
  const auto& in = stick.vertices;
  if (in.size() < 16) throw std::runtime_error("stick model too small");
  // The shaft runs along +x; the blade sits past its end, reaching out along -z.
  float far = -1e9f;
  for (const auto& v : in) far = std::max(far, v.pos[0]);
  const float blade_from = far - 0.22f;
  auto blade = [&](const rw4::MeshVertex& v) { return v.pos[0] > blade_from || v.pos[2] < -0.06f; };

  rw4::Mesh mesh;
  std::vector<int> keep(in.size(), -1);
  V3 end{-1e9f, 0, 0}, start{1e9f, 0, 0}, blade_middle{0, 0, 0};
  int blade_count = 0;
  for (size_t i = 0; i < in.size(); ++i) {
    if (blade(in[i])) {
      blade_middle = Add(blade_middle, in[i].pos);
      ++blade_count;
      continue;
    }
    keep[i] = int(mesh.vertices.size());
    rw4::MeshVertex v = in[i];
    v.uv = {dark_u, dark_v};
    mesh.vertices.push_back(v);
    if (v.pos[0] > end[0]) end = v.pos;
    if (v.pos[0] < start[0]) start = v.pos;
  }
  if (blade_count == 0 || mesh.vertices.empty()) throw std::runtime_error("stick without a blade");
  blade_middle = Mul(blade_middle, 1.0f / blade_count);
  for (size_t t = 0; t + 2 < stick.triangles.size(); t += 3) {
    const int a = keep[stick.triangles[t]], b = keep[stick.triangles[t + 1]], c = keep[stick.triangles[t + 2]];
    if (a >= 0 && b >= 0 && c >= 0) mesh.triangles.insert(mesh.triangles.end(), {uint32_t(a), uint32_t(b), uint32_t(c)});
  }
  // The end of the shaft, on its axis.
  V3 tip{0, 0, 0};
  int near_end = 0;
  for (const auto& v : mesh.vertices) {
    if (v.pos[0] > end[0] - 0.02f) {
      tip = Add(tip, v.pos);
      ++near_end;
    }
  }
  tip = Mul(tip, 1.0f / near_end);
  const rw4::MeshVertex skin = *std::min_element(mesh.vertices.begin(), mesh.vertices.end(),
                                                 [&](const auto& a, const auto& b) {
                                                   return Dot(Sub(a.pos, tip), Sub(a.pos, tip)) <
                                                          Dot(Sub(b.pos, tip), Sub(b.pos, tip));
                                                 });
  const V3 axis = Unit(Sub(tip, start));
  const V3 toward = Unit(Add(Mul(axis, 0.45f), Mul(Unit(Sub(blade_middle, tip)), 0.55f)));
  const V3 p1 = Unit(Cross(toward, V3{0, 1, 0})), p2 = Unit(Cross(toward, p1));

  // A socket over the shaft's end, then the strings.
  Tube(mesh, {Sub(tip, Mul(axis, 0.03f)), Add(tip, Mul(axis, 0.025f))}, {0.035f, 0.04f}, 10, dark_u, dark_v, skin);
  Random random;
  constexpr int kStrings = 110, kPoints = 6;
  for (int s = 0; s < kStrings; ++s) {
    const float around = 2 * kPi * random.Next(), spread = 0.85f * std::sqrt(random.Next());
    const float length = 0.30f + 0.14f * random.Next(), wave = 2 * kPi * random.Next();
    const V3 out = Add(Mul(p1, std::cos(around)), Mul(p2, std::sin(around)));
    const V3 dir = Unit(Add(toward, Mul(out, std::tan(std::min(spread, 1.2f)))));
    const V3 bend = Unit(Cross(dir, out));
    const V3 root = Add(Add(tip, Mul(axis, 0.02f)), Mul(out, 0.03f * (0.4f + random.Next())));
    std::vector<V3> path;
    std::vector<float> radius;
    for (int i = 0; i < kPoints; ++i) {
      const float t = float(i) / (kPoints - 1);
      V3 p = Add(root, Mul(dir, length * t));
      p = Add(p, Mul(bend, 0.03f * std::sin(t * 2.6f * kPi + wave) * t));
      p = Add(p, Mul(out, 0.06f * t * t));  // strings splay as they go
      path.push_back(p);
      radius.push_back(i == kPoints - 1 ? 0.006f : 0.016f * (1 - 0.25f * t));
    }
    Tube(mesh, path, radius, 4, white_u, white_v, skin);
  }
  return mesh;
}

// `a`'s skin and `b`'s mixed, `f` of the way to `b`: the four heaviest bones, weights summing
// to 65535.
rw4::MeshVertex BlendSkin(const rw4::MeshVertex& a, const rw4::MeshVertex& b, float f) {
  std::vector<std::pair<uint16_t, float>> w;
  auto add = [&](const rw4::MeshVertex& x, float share) {
    for (int c = 0; c < 4; ++c) {
      if (!x.weights[c]) continue;
      const float amount = share * x.weights[c] / 65535.0f;
      auto it = std::find_if(w.begin(), w.end(), [&](const auto& e) { return e.first == x.bones[c]; });
      if (it == w.end()) w.push_back({x.bones[c], amount});
      else it->second += amount;
    }
  };
  add(a, 1 - f);
  add(b, f);
  std::sort(w.begin(), w.end(), [](const auto& l, const auto& r) { return l.second > r.second; });
  if (w.size() > 4) w.resize(4);
  float total = 0;
  for (const auto& e : w) total += e.second;
  rw4::MeshVertex out = a;
  out.bones = {};
  out.weights = {};
  int left = 65535;
  for (size_t c = 0; c < w.size(); ++c) {
    const int share = c + 1 == w.size() ? left : int(std::lround(65535.0 * w[c].second / total));
    out.bones[c] = w[c].first;
    out.weights[c] = uint16_t(std::clamp(share, 0, left));
    left -= out.weights[c];
  }
  return out;
}

rw4::Mesh TutuOnPants(const rw4::Mesh& pants, float u, float v) {
  rw4::Mesh mesh = pants;
  const auto& in = pants.vertices;
  if (in.size() < 64) throw std::runtime_error("pant model too small");
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
  for (const auto& x : in) {
    for (int c = 0; c < 3; ++c) {
      lo[c] = std::min(lo[c], x.pos[c]);
      hi[c] = std::max(hi[c], x.pos[c]);
    }
  }
  const float cx = (lo[0] + hi[0]) / 2, cz = (lo[2] + hi[2]) / 2, height = hi[1] - lo[1];
  // The pelvis: the skin of the waistband's top.
  const rw4::MeshVertex skin = *std::max_element(in.begin(), in.end(), [&](const auto& a, const auto& b) {
    const float da = std::fabs(a.pos[0] - cx), db = std::fabs(b.pos[0] - cx);
    return a.pos[1] - da < b.pos[1] - db;
  });

  // How far the pants reach from the middle, by direction, around a height.
  constexpr int kAround = 72;
  auto girth = [&](float y) {
    std::vector<float> r(kAround, 0);
    for (const auto& x : in) {
      if (std::fabs(x.pos[1] - y) > 0.05f * height) continue;
      const float dx = x.pos[0] - cx, dz = x.pos[2] - cz;
      int bin = int(std::floor((std::atan2(dz, dx) + kPi) / (2 * kPi) * kAround)) % kAround;
      r[bin] = std::max(r[bin], std::sqrt(dx * dx + dz * dz));
    }
    for (int pass = 0; pass < 3; ++pass) {  // fill gaps, then smooth
      std::vector<float> s = r;
      for (int i = 0; i < kAround; ++i) {
        const float a = r[(i + kAround - 1) % kAround], b = r[(i + 1) % kAround];
        s[i] = std::max(r[i], (a + b) / 2);
      }
      r = s;
    }
    return r;
  };

  struct Layer {
    float at, reach, drop;
  };
  // Heights as a share of the pants' height from the bottom.
  // The stock pants run 0.71-1.14 m and the shirt's hem sits at 0.92 m: the top layer starts
  // tucked up under the hem, the rest close below it, all at the hips; the edges droop.
  const Layer layers[] = {{0.54f, 0.38f, 0.17f}, {0.51f, 0.44f, 0.19f}, {0.48f, 0.50f, 0.21f}, {0.45f, 0.54f, 0.22f}};
  constexpr int kRings = 4;
  int layer_index = 0;
  for (const Layer& layer : layers) {
    const float y = lo[1] + layer.at * height;
    const std::vector<float> inner = girth(y);
    const float phase = 1.3f * layer_index++;
    // Each direction's skin: half the pelvis, half the pants where the layer meets them. In the
    // skating crouch the thighs swing forward and up, and a tutu on the pelvis alone sinks into
    // them at the front; following them a little keeps the front out on top.
    std::vector<rw4::MeshVertex> skins(kAround);
    for (int i = 0; i < kAround; ++i) {
      const float a = 2 * kPi * (i + 0.5f) / kAround - kPi;
      const V3 at{cx + inner[i] * std::cos(a), y, cz + inner[i] * std::sin(a)};
      const auto near = std::min_element(in.begin(), in.end(), [&](const auto& l, const auto& r) {
        auto d = [&](const rw4::MeshVertex& x) {
          const float dx = x.pos[0] - at[0], dy = x.pos[1] - at[1], dz = x.pos[2] - at[2];
          return dx * dx + dy * dy + dz * dz;
        };
        return d(l) < d(r);
      });
      skins[i] = BlendSkin(skin, *near, 0.5f);
    }
    for (int side = 0; side < 2; ++side) {  // top, then underside
      const uint32_t first = uint32_t(mesh.vertices.size());
      std::vector<V3> grid;
      for (int ring = 0; ring < kRings; ++ring) {
        const float t = float(ring) / (kRings - 1);
        for (int i = 0; i <= kAround; ++i) {
          const float a = 2 * kPi * i / kAround - kPi;
          const float ruffle = std::sin(a * 13 + phase);
          // The front (+z) reaches further, out past the gloves he holds at his waist, and rises a
          // little: the skating crouch tips the pelvis forward.
          const float front = std::max(0.0f, std::sin(a));
          const float r = inner[i % kAround] + 0.004f +
                          t * layer.reach * height * (1 + 0.07f * ruffle) * (1 + 0.5f * front * front);
          const float yy = y - t * t * layer.drop * height + t * 0.07f * height * ruffle +
                           t * 0.10f * height * front - side * 0.002f;
          grid.push_back({cx + r * std::cos(a), yy, cz + r * std::sin(a)});
        }
      }
      const int row = kAround + 1;
      std::vector<V3> normal(grid.size(), V3{0, 0, 0});
      for (int ring = 0; ring + 1 < kRings; ++ring) {
        for (int i = 0; i < kAround; ++i) {
          const int a = ring * row + i, b = a + 1, c = a + row, d = c + 1;
          const V3 n = Cross(Sub(grid[c], grid[a]), Sub(grid[b], grid[a]));
          for (int k : {a, b, c, d}) normal[k] = Add(normal[k], n);
        }
      }
      for (size_t k = 0; k < grid.size(); ++k) {
        V3 n = Unit(normal[k]);
        if (n[1] < 0) n = Mul(n, -1);  // the top faces up
        if (side == 1) n = Mul(n, -1);
        mesh.vertices.push_back(Vertex(grid[k], n, u, v, skins[(k % row) % kAround]));
      }
      for (int ring = 0; ring + 1 < kRings; ++ring) {
        for (int i = 0; i < kAround; ++i) {
          const uint32_t a = first + ring * row + i, b = a + 1, c = a + row, d = c + 1;
          if (side == 0) mesh.triangles.insert(mesh.triangles.end(), {a, b, c, b, d, c});
          else mesh.triangles.insert(mesh.triangles.end(), {a, c, b, b, c, d});
        }
      }
    }
  }
  return mesh;
}

}  // namespace nhl3on3
