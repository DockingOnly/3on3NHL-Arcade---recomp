// nhl3on3_gear.cpp - see nhl3on3_gear.h.

#include "nhl3on3_gear.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>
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
          float v, const rw4::MeshVertex& skin, const std::vector<rw4::MeshVertex>* skins = nullptr) {
  const uint32_t first = uint32_t(mesh.vertices.size());
  V3 side = Unit(Cross(Sub(path.back(), path.front()), V3{0, 1, 0}));
  if (Dot(side, side) < 0.5f) side = {1, 0, 0};
  for (size_t i = 0; i < path.size(); ++i) {
    const V3 along = Unit(Sub(path[std::min(i + 1, path.size() - 1)], path[i > 0 ? i - 1 : 0]));
    const V3 a = Unit(Cross(along, side)), b = Unit(Cross(along, a));
    for (int s = 0; s < sides; ++s) {
      const float t = 2 * kPi * s / sides;
      const V3 out = Add(Mul(a, std::cos(t)), Mul(b, std::sin(t)));
      mesh.vertices.push_back(Vertex(Add(path[i], Mul(out, radius[i])), out, u, v, skins ? (*skins)[i] : skin));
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

namespace {

// A box with flat faces: centre, three unit axes and half sizes along them.
void Box(rw4::Mesh& mesh, const V3& centre, const std::array<V3, 3>& axis, const V3& half, const BagColour& c,
         const rw4::MeshVertex& skin) {
  for (int k = 0; k < 3; ++k) {
    for (const float sign : {-1.0f, 1.0f}) {
      const V3 n = Mul(axis[k], sign);
      const V3 a = Mul(axis[(k + 1) % 3], half[(k + 1) % 3]), b = Mul(axis[(k + 2) % 3], half[(k + 2) % 3]);
      const V3 mid = Add(centre, Mul(n, half[k]));
      const uint32_t first = uint32_t(mesh.vertices.size());
      for (const auto& [sa, sb] : {std::pair{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}})
        mesh.vertices.push_back(Vertex(Add(mid, Add(Mul(a, sa), Mul(b, sb))), n, c.u, c.v, skin));
      // Wound so the face looks along n: (a x b) is along +axis[k].
      if (sign > 0) mesh.triangles.insert(mesh.triangles.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
      else mesh.triangles.insert(mesh.triangles.end(), {first, first + 2, first + 1, first, first + 3, first + 2});
    }
  }
}

}  // namespace

rw4::Mesh BagOnJersey(const rw4::Mesh& jersey, const BagColours& colour) {
  rw4::Mesh mesh = jersey;
  const auto& in = jersey.vertices;
  if (in.size() < 64) throw std::runtime_error("jersey model too small");
  // The torso alone: the arms reach out sideways past |x| 0.22.
  std::vector<const rw4::MeshVertex*> torso;
  float bottom = 1e9f;
  for (const auto& x : in) {
    if (std::fabs(x.pos[0]) < 0.22f) torso.push_back(&x);
    bottom = std::min(bottom, x.pos[1]);
  }
  if (torso.size() < 32) throw std::runtime_error("jersey without a torso");
  // The shirt's surface: how far back (or forward) it reaches near (x, y), and its top near x.
  auto surface = [&](float x, float y, float sign) {
    for (float r = 0.04f; r < 0.3f; r *= 1.5f) {
      float best = -1e9f;
      for (const auto* v : torso)
        if (std::fabs(v->pos[0] - x) < r && std::fabs(v->pos[1] - y) < r) best = std::max(best, sign * v->pos[2]);
      if (best > -1e9f) return sign * best;
    }
    return 0.0f;
  };
  auto top = [&](float x) {
    float best = -1e9f;
    for (const auto* v : torso)
      if (std::fabs(v->pos[0] - x) < 0.04f && std::fabs(v->pos[2]) < 0.12f) best = std::max(best, v->pos[1]);
    return best;
  };
  auto side = [&](float y, float sign) {  // the torso's side at height y (sign -1 left, +1 right)
    float best = 0;
    for (const auto* v : torso)
      if (std::fabs(v->pos[1] - y) < 0.04f && std::fabs(v->pos[2]) < 0.06f) best = std::max(best, sign * v->pos[0]);
    return sign * best;
  };
  auto nearest = [&](const V3& p) {
    return **std::min_element(torso.begin(), torso.end(), [&](const auto* a, const auto* b) {
      return Dot(Sub(a->pos, p), Sub(a->pos, p)) < Dot(Sub(b->pos, p), Sub(b->pos, p));
    });
  };

  // The bag: slung across the back from the left hip up to behind the right shoulder.
  const float neck = top(0.0f);
  // Chunky next to the players' big heads, and its top under the shoulder line, so that in
  // the skating crouch what pokes out of it stays clear of the head.
  const float r = 0.115f;
  V3 lo{-0.12f, bottom + 0.09f, 0}, hi{0.12f, neck - 0.11f, 0};
  // Straight, from its foot to its top, resting on the back (the baggy shirt may hide a little
  // of it) and nowhere inside it: the line through the two ends, moved back past the shirt.
  float need[9];
  for (int i = 0; i <= 8; ++i) {
    const float t = i / 8.0f;
    need[i] = surface(lo[0] + t * (hi[0] - lo[0]), lo[1] + t * (hi[1] - lo[1]), -1) - 0.8f * r;
  }
  float zlo = need[0], zhi = need[8], over = 0;
  for (int i = 0; i <= 8; ++i) over = std::max(over, zlo + (zhi - zlo) * i / 8.0f - need[i]);
  zlo -= over;
  zhi -= over;
  lo[2] = zlo;
  hi[2] = zhi;
  const V3 axis = Unit(Sub(hi, lo));
  const rw4::MeshVertex skin = nearest({0.0f, (lo[1] + hi[1]) / 2 + 0.08f, surface(0, (lo[1] + hi[1]) / 2 + 0.08f, -1)});

  {
    std::vector<V3> path;
    std::vector<float> radius;
    path.push_back(Add(lo, Mul(axis, -0.02f)));
    radius.push_back(0.0f);
    for (int i = 0; i <= 8; ++i) {
      path.push_back(Add(lo, Mul(Sub(hi, lo), i / 8.0f)));
      radius.push_back(r * (i == 0 ? 0.92f : 1.0f));
    }
    Tube(mesh, path, radius, 14, colour.bag.u, colour.bag.v, skin);
    // Leather bands at the foot and round the top, the top flaring a little, and its inside.
    const float length = std::sqrt(Dot(Sub(hi, lo), Sub(hi, lo)));
    Tube(mesh, {Add(lo, Mul(axis, 0.02f)), Add(lo, Mul(axis, 0.07f))}, {r + 0.006f, r + 0.006f}, 14, colour.trim.u,
         colour.trim.v, skin);
    Tube(mesh, {Add(lo, Mul(axis, length * 0.55f)), Add(lo, Mul(axis, length * 0.55f + 0.03f))},
         {r + 0.004f, r + 0.004f}, 14, colour.trim.u, colour.trim.v, skin);
    Tube(mesh, {Add(hi, Mul(axis, -0.07f)), Add(hi, Mul(axis, 0.01f))}, {r + 0.007f, r + 0.014f}, 14, colour.trim.u,
         colour.trim.v, skin);
    Tube(mesh, {Add(hi, Mul(axis, -0.015f)), Add(hi, Mul(axis, -0.013f))}, {r + 0.01f, 0.0f}, 14, colour.inside.u,
         colour.inside.v, skin);
  }

  // What's in it, poking out of the top: a baseball bat, a cricket bat and two golf clubs.
  const V3 across = Unit(Cross(axis, V3{0, 0, 1}));   // along the bag's mouth, left-right
  const V3 depth = Unit(Cross(across, axis));         // out from the back
  auto lean = [&](float a, float d) { return Unit(Add(axis, Add(Mul(across, a), Mul(depth, d)))); };
  {  // the baseball bat, handle up: barrel in the bag, taper, grip tape, knob
    const V3 dir = lean(-0.08f, -0.05f);
    const V3 at = Add(hi, Add(Mul(across, -0.045f), Mul(depth, 0.02f)));
    std::vector<V3> path;
    std::vector<float> radius;
    const float rs[] = {0.034f, 0.033f, 0.028f, 0.019f, 0.016f, 0.015f};
    const float ts[] = {-0.30f, -0.10f, 0.0f, 0.08f, 0.14f, 0.22f};
    for (int i = 0; i < 6; ++i) {
      path.push_back(Add(at, Mul(dir, ts[i])));
      radius.push_back(rs[i]);
    }
    Tube(mesh, path, radius, 10, colour.wood.u, colour.wood.v, skin);
    Tube(mesh, {Add(at, Mul(dir, 0.13f)), Add(at, Mul(dir, 0.23f)), Add(at, Mul(dir, 0.235f)), Add(at, Mul(dir, 0.25f)),
                Add(at, Mul(dir, 0.252f))},
         {0.0175f, 0.0175f, 0.024f, 0.024f, 0.0f}, 10, colour.grip.u, colour.grip.v, skin);
  }
  {  // the cricket bat: the top of the flat blade, its shoulders, and a long rubber-gripped handle
    // Straight along the bag, so the blade (its corners at most 0.085 from the bag's middle)
    // stays inside it all the way down.
    const V3 dir = axis;
    const V3 face = Unit(Cross(dir, depth));          // the blade's width runs along the mouth
    const V3 thick = Unit(Cross(face, dir));
    const V3 at = Add(hi, Add(Mul(across, 0.02f), Mul(depth, -0.02f)));
    Box(mesh, Add(at, Mul(dir, -0.19f)), {face, dir, thick}, {0.054f, 0.25f, 0.02f}, colour.willow, skin);
    Box(mesh, Add(at, Mul(dir, 0.065f)), {face, dir, thick}, {0.045f, 0.012f, 0.017f}, colour.willow, skin);
    Tube(mesh, {Add(at, Mul(dir, 0.05f)), Add(at, Mul(dir, 0.09f))}, {0.017f, 0.017f}, 8, colour.willow.u,
         colour.willow.v, skin);
    Tube(mesh, {Add(at, Mul(dir, 0.09f)), Add(at, Mul(dir, 0.27f)), Add(at, Mul(dir, 0.275f))}, {0.02f, 0.02f, 0.0f},
         8, colour.grip.u, colour.grip.v, skin);
  }
  for (int club = 0; club < 2; ++club) {  // golf clubs, heads up
    const V3 dir = lean(club ? 0.02f : -0.02f, club ? 0.10f : 0.12f);
    const V3 at = Add(hi, Add(Mul(across, club ? 0.01f : -0.05f), Mul(depth, club ? 0.06f : 0.055f)));
    const float reach = club ? 0.17f : 0.21f;
    Tube(mesh, {Add(at, Mul(dir, -0.2f)), Add(at, Mul(dir, reach))}, {0.0075f, 0.0075f}, 6, colour.shaft.u,
         colour.shaft.v, skin);
    const V3 head = Add(at, Mul(dir, reach));
    if (club == 0) {  // a driver: a round head off to the side
      const V3 out = Unit(Add(across, Mul(dir, 0.15f)));
      Tube(mesh, {Sub(head, Mul(out, 0.012f)), Add(head, Mul(out, 0.0f)), Add(head, Mul(out, 0.04f)),
                  Add(head, Mul(out, 0.075f)), Add(head, Mul(out, 0.09f))},
           {0.0f, 0.026f, 0.034f, 0.03f, 0.0f}, 10, colour.metal.u, colour.metal.v, skin);
    } else {  // an iron: a flat blade
      const V3 out = Unit(Sub(Mul(across, -1.0f), Mul(dir, 0.2f)));
      const V3 up = Unit(Cross(out, depth));
      Box(mesh, Add(head, Mul(out, 0.03f)), {out, up, depth}, {0.035f, 0.022f, 0.007f}, colour.metal, skin);
    }
  }

  // The strap: from the bag's top over the right shoulder, down across the chest to the left
  // hip, round the side and back to the bag's foot. Each point follows the shirt there.
  {
    const float ox = 0.17f;  // over the shoulder, clear of the collar
    const float hip = bottom + 0.12f;
    struct Point { float x, y; int where; };  // where: -1 back, +1 front, 0 over the top, 2 left side
    const Point marks[] = {{0.10f, hi[1] - 0.10f, -1}, {ox, top(ox) - 0.06f, -1}, {ox, 0, 0}, {ox, top(ox) - 0.06f, 1},
                           {0.0f, (neck + hip) / 2 + 0.05f, 1}, {-0.12f, hip + 0.06f, 1}, {0, hip, 2},
                           {-0.12f, hip + 0.02f, -1}, {lo[0] + 0.03f, lo[1] + 0.06f, -1}};
    auto place = [&](const Point& p) -> V3 {
      if (p.where == 0) return {p.x, top(p.x) + 0.016f, 0.0f};
      if (p.where == 2) return {side(p.y, -1) - 0.014f, p.y, 0.0f};
      return {p.x, p.y, surface(p.x, p.y, float(p.where)) + 0.016f * p.where};
    };
    std::vector<V3> path;
    std::vector<float> radius;
    std::vector<rw4::MeshVertex> skins;
    constexpr int kSteps = 5;
    const int count = int(std::size(marks));
    for (int m = 0; m + 1 < count; ++m) {
      for (int k = 0; k < kSteps; ++k) {
        const float t = float(k) / kSteps;
        const Point &a = marks[m], &b = marks[m + 1];
        V3 p;
        if (a.where == b.where && a.where != 0 && a.where != 2) {
          p = place({a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a.where});
        } else {
          p = Add(Mul(place(a), 1 - t), Mul(place(b), t));
          // Bulge out round the shoulder and the side, so the straight line clears the shirt.
          const V3 mid = Mul(Add(place(a), place(b)), 0.5f);
          const V3 out = a.where == 0 || b.where == 0 ? V3{0, 1, 0} : V3{-1, 0, 0};
          (void)mid;
          p = Add(p, Mul(out, 0.03f * std::sin(t * kPi)));
        }
        path.push_back(p);
      }
    }
    path.push_back(place(marks[count - 1]));
    for (const V3& p : path) {
      radius.push_back(0.016f);
      skins.push_back(BlendSkin(nearest(p), skin, 0.3f));
    }
    Tube(mesh, path, radius, 5, colour.strap.u, colour.strap.v, skin, &skins);
  }
  return mesh;
}

rw4::Mesh MaskOnHead(const rw4::Mesh& head, const rw4::Mesh& mask) {
  if (mask.vertices.empty() || mask.triangles.size() % 3) throw std::runtime_error("empty mask model");
  rw4::Mesh mesh = head;
  // The head bone: the one most vertices are bound to alone. The mask moves with it only.
  std::vector<int> alone(65536, 0);
  for (const auto& v : head.vertices)
    if (v.weights[0] == 0xFFFF) ++alone[v.bones[0]];
  const auto most = std::max_element(alone.begin(), alone.end());
  if (*most == 0) throw std::runtime_error("no head bone found");
  const uint16_t bone = uint16_t(most - alone.begin());
  rw4::MeshVertex skin{};
  skin.bones = {bone, bone, bone, bone};
  skin.weights = {0xFFFF, 0, 0, 0};

  // The face under the mask moves with the head bone too, so the jaw and cheeks can't push
  // through it; the eye holes and slots keep their own (eyelids still blink in them).
  auto covered = [&](float x, float y) {
    for (size_t t = 0; t + 2 < mask.triangles.size(); t += 3) {
      const auto& a = mask.vertices[mask.triangles[t]].pos;
      const auto& b = mask.vertices[mask.triangles[t + 1]].pos;
      const auto& c = mask.vertices[mask.triangles[t + 2]].pos;
      const float d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
      if (std::fabs(d) < 1e-12f) continue;
      const float w0 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d;
      const float w1 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d;
      if (w0 >= 0 && w1 >= 0 && w0 + w1 <= 1) return true;
    }
    return false;
  };
  float front = -1e9f;
  for (const auto& v : mask.vertices) front = std::max(front, v.pos[2]);
  for (auto& v : mesh.vertices) {
    if (v.pos[2] > 0.02f && v.pos[2] < front && covered(v.pos[0], v.pos[1])) {
      v.bones = skin.bones;
      v.weights = skin.weights;
    }
  }

  const uint32_t first = uint32_t(mesh.vertices.size());
  for (const auto& m : mask.vertices) mesh.vertices.push_back(Vertex(m.pos, m.normal, m.uv[0], m.uv[1], skin));
  for (const uint32_t t : mask.triangles) mesh.triangles.push_back(first + t);
  return mesh;
}

}  // namespace nhl3on3
