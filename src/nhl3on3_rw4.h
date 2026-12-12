// RenderWare 4 (RW4, "RW4xb2") files from data0.big: the player face and hair textures, and
// the helmet models. Used by the roster loader for the secret players (nhl3on3_roster.cpp);
// tools/rw4_texture.py is the same texture code in Python.

#pragma once

#include <cstdint>
#include <array>
#include <string>
#include <vector>

namespace nhl3on3::rw4 {

// The texture in an RW4 texture file: DXT1, DXT3 or DXT5, with its mips. Returns false if
// `file` holds no such texture.
bool TextureSize(const std::vector<uint8_t>& file, int& width, int& height);

// Replaces every level of the texture in `file` with `rgba` (width x height RGBA8, resized
// to the texture's size if it differs); each mip is rebuilt from it. Throws
// std::runtime_error if `file` holds no texture this can write.
void EncodeTexture(std::vector<uint8_t>& file, const std::vector<uint8_t>& rgba, int width,
                   int height);

// Copies the pixel data (every level) of texture `from` into `to`, which keeps its own
// header and name. Throws std::runtime_error unless both hold the same kind of texture.
void CopyTexturePixels(const std::vector<uint8_t>& from, std::vector<uint8_t>& to);

// Texture libraries (texlib_*.rx2) hold several named textures ("rasters"), DXT1/3/5 or DXN
// (two-channel normal maps: R and G, with B and A 255 when decoded).
std::vector<std::string> RasterNames(const std::vector<uint8_t>& file);
// The base level of raster `name` as RGBA8. Throws std::runtime_error if there's no such raster.
std::vector<uint8_t> DecodeRaster(const std::vector<uint8_t>& file, const std::string& name,
                                  int& width, int& height);
// Replaces every level of raster `name` with `rgba` (resized to fit; mips rebuilt from it).
void EncodeRaster(std::vector<uint8_t>& file, const std::string& name,
                  const std::vector<uint8_t>& rgba, int width, int height);
// Replaces `from` with `to` (same length) in the file's header, where the raster names are;
// returns how many. Throws if the lengths differ.
int RenameInHeader(std::vector<uint8_t>& file, const std::string& from, const std::string& to);

// Recolours a texture with alpha (a hair map) to (r, g, b), 0..1: its average opaque colour
// becomes that colour and lighter and darker strands keep their brightness relative to it.
// Throws std::runtime_error if `file` holds no DXT3/DXT5 texture.
void TintTexture(std::vector<uint8_t>& file, float r, float g, float b);

// A copy of an RW4 model with every index buffer cleared: it loads as before and draws
// nothing. Throws std::runtime_error if the model has no index buffer.
std::vector<uint8_t> BlankModel(const std::vector<uint8_t>& file);

// Turns the face of a player head model (head_<id>.rx2) into a hard mask shell where `rgba`
// (a mask shape over the face map's UVs, width x height RGBA8: red = shell, green = the
// mask's sculpt, 255 for 2.4 cm out) covers it: the face is pushed onto a smooth surface
// 1 cm in front of it (keeping a tenth of its features) plus the sculpt, its normals are
// rebuilt, the shell is bound to the head bone alone and the inside of the mouth is hidden. Returns the vertices moved. Throws
// std::runtime_error if `file` isn't a player head this understands.
int MaskShell(std::vector<uint8_t>& file, const std::vector<uint8_t>& rgba, int width, int height);

// One vertex of a single-mesh skinned model (a stick, pants): position (metres), normal,
// UV (0..1), 4 bone registers and their weights (summing to 65535).
struct MeshVertex {
  std::array<float, 3> pos{}, normal{};
  std::array<float, 2> uv{};
  std::array<uint16_t, 4> bones{}, weights{};
};
struct Mesh {
  std::vector<MeshVertex> vertices;
  std::vector<uint32_t> triangles;  // 3 vertex indices each
};

// The mesh of an RW4 model with one mesh (stick_*.rx2, pant_*.rx2). Throws
// std::runtime_error if the model isn't one.
Mesh ReadMesh(const std::vector<uint8_t>& file);

// Replaces the mesh of a model ReadMesh reads with `mesh`, which may have more or fewer
// vertices and triangles; tangents are rebuilt from the UVs. Throws std::runtime_error if
// the model isn't one or the mesh has more than 65535 vertices.
void WriteMesh(std::vector<uint8_t>& file, const Mesh& mesh);

// The same for the mesh called `name` ("geo_<name>Shape") of a model with several, such as a
// player head's "head" (the others: leye, reye, mouthbag). Throws std::runtime_error if
// there is no such mesh.
Mesh ReadMesh(const std::vector<uint8_t>& file, const std::string& name);
void WriteMesh(std::vector<uint8_t>& file, const Mesh& mesh, const std::string& name);

// Draws the mesh called `name` as nothing (its indices cleared).
void HideMesh(std::vector<uint8_t>& file, const std::string& name);

}  // namespace nhl3on3::rw4
