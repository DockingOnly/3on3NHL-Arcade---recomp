// Per-player helmet removal, for the secret players who play bare-headed (roster.json
// "helmet": false; nhl3on3_roster.cpp).
//
// A skater's helmet, chinstrap and visor models are picked by name:
//   sub_826DCCE8(renderable, lod) -> "rendering/helmet_common/helmet_0_0_<style>_<lod>"
//   sub_826DCED8(renderable, lod) -> "rendering/helmet_common/chinstrap_0_0_<style>_0_<lod>"
//   sub_826DD160(renderable, lod) -> "rendering/visor/visor_0_0_<style>_<visor>_<lod>"
// Each returns a static buffer. renderable + 0xB8 is the player's lineup slot: an index into a
// table of 56-byte entries at 0x83185A60 (+8 the player's record in the 426-byte player array,
// +12 the last name in capitals). <style> is byte 2 of that record's appearance block, which
// the match setup fills (every stock player has 0, and only style 0 ships). The hair is drawn
// under the helmet anyway, so a helmet model with no triangles leaves a bare head with the
// player's own hair.
//
// For the players in NoHelmetNames() these wrappers ask for style 1 instead: copies of style 0
// with their index buffers cleared, which the roster loader adds to data0.big whenever that
// list isn't empty.

#include "nhl3on3_roster.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>

namespace {

constexpr int kBareStyle = 1;
constexpr uint32_t kLineup = 0x83185A60;  // 56-byte entries, one per lineup slot.
constexpr uint32_t kLineupSlots = 40;
constexpr size_t kNameBytes = 20;

inline uint8_t* GuestHost(uint8_t* base, uint32_t address) {
  return base + address + (address >= 0xE0000000u ? 0x1000u : 0u);
}
inline uint32_t Load32(uint8_t* base, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(GuestHost(base, address)));
}

// The slot's player, if they play without a helmet (their last name, else empty).
std::string BareHeaded(uint8_t* base, uint32_t slot) {
  const auto& names = nhl3on3::NoHelmetNames();
  if (names.empty() || slot >= kLineupSlots) return {};
  const char* text = reinterpret_cast<const char*>(GuestHost(base, kLineup + slot * 56 + 12));
  const std::string name(text, strnlen(text, kNameBytes));
  return std::find(names.begin(), names.end(), name) != names.end() ? name : std::string();
}

// name = prefix + "<style>" + rest; swaps the style number for kBareStyle.
void UseBareStyle(uint8_t* base, uint32_t name_address, const char* prefix, const std::string& player) {
  char* name = reinterpret_cast<char*>(GuestHost(base, name_address));
  const size_t n = std::strlen(prefix);
  if (std::strncmp(name, prefix, n) != 0) return;
  const char* rest = name + n;
  while (*rest >= '0' && *rest <= '9') ++rest;
  char out[256];
  std::snprintf(out, sizeof(out), "%s%d%s", prefix, kBareStyle, rest);
  std::memcpy(name, out, std::strlen(out) + 1);
  REXLOG_DEBUG("[helmets] {}: {}", player, name);
}

}  // namespace

extern "C" REX_FUNC(__imp__sub_826DCCE8);
extern "C" REX_FUNC(sub_826DCCE8) {
  const uint32_t slot = Load32(base, ctx.r3.u32 + 0xB8);
  __imp__sub_826DCCE8(ctx, base);
  if (const std::string player = BareHeaded(base, slot); !player.empty()) {
    UseBareStyle(base, ctx.r3.u32, "rendering/helmet_common/helmet_0_0_", player);
  }
}

extern "C" REX_FUNC(__imp__sub_826DCED8);
extern "C" REX_FUNC(sub_826DCED8) {
  const uint32_t slot = Load32(base, ctx.r3.u32 + 0xB8);
  __imp__sub_826DCED8(ctx, base);
  if (const std::string player = BareHeaded(base, slot); !player.empty()) {
    UseBareStyle(base, ctx.r3.u32, "rendering/helmet_common/chinstrap_0_0_", player);
  }
}

extern "C" REX_FUNC(__imp__sub_826DD160);
extern "C" REX_FUNC(sub_826DD160) {
  const uint32_t slot = Load32(base, ctx.r3.u32 + 0xB8);
  __imp__sub_826DD160(ctx, base);
  if (const std::string player = BareHeaded(base, slot); !player.empty()) {
    UseBareStyle(base, ctx.r3.u32, "rendering/visor/visor_0_0_", player);
  }
}
