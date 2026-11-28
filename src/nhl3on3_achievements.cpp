// Achievements: what the runtime loaded, and every unlock the game asks for.
//
// The game decides when an achievement is earned in sub_8265E890(context, index, pad): index is
// 0-11 (the game's own order), and a table at 0x820AE9EC turns it into the title's achievement
// ID, which it writes with XUserWriteAchievements (XGI message 0xB0008). The runtime saves the
// unlock to Documents\nhl3on3\achievements\58410975.toml and shows the toast.
//
// The game's order: 0 Let's Play, 1 Team Player, 2 Brick Wall, 3 Race To Victory, 4 Score Big,
// 5 Juggernaut, 6 Super Speed, 7 Laser Beam, 8 Ice Man, 9 Double Up, 10 Over And Out,
// 11 Trickster. Indices 0-3 are only awarded when the pad's bit is set in a mask the game keeps
// at [[0x8317D498] + 24] + 52 (F, every pad, from the title screen on in offline play); the others
// are awarded whenever the game asks. The names, descriptions, gamerscore (200G) and icons come
// from the title's own data (XDBF), so nothing here has to list them.

#include "nhl3on3_achievements.h"

#include <atomic>
#include <cstdint>
#include <string>

#include <fmt/format.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/memory.h>
#include <rex/system/achievement_manager.h>
#include <rex/system/kernel_state.h>

extern "C" void __imp__sub_8265E890(PPCContext& __restrict ctx, uint8_t* base);

namespace {

constexpr uint32_t kIdTable = 0x820AE9EC;
constexpr uint32_t kGateGlobal = 0x8317D498;
constexpr int kAchievementCount = 12;

inline uint32_t Load32(uint8_t* base, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(base + address));
}

}  // namespace

extern "C" REX_FUNC(sub_8265E890) {
  const int32_t index = ctx.r4.s32;
  const int32_t pad = ctx.r5.s32;
  if (index >= 0 && index < kAchievementCount) {
    const uint32_t id = Load32(base, kIdTable + uint32_t(index) * 4);
    bool gated = false;
    uint32_t mask = 0;
    if (index < 4) {
      if (uint32_t context = Load32(base, kGateGlobal)) {
        if (uint32_t users = Load32(base, context + 24)) {
          mask = Load32(base, users + 52);
          const uint32_t bit = pad >= 0 && pad <= 3 ? 1u << pad : 15u;
          gated = !(mask & bit);
        }
      }
    }
    auto* kernel = rex::system::kernel_state();
    const bool already = kernel && kernel->achievements().IsUnlocked(id);
    // Logged once per index and outcome, so a check the game repeats doesn't fill the log.
    static std::atomic<uint32_t> logged[kAchievementCount]{};
    const uint32_t outcome = gated ? 1u : already ? 2u : 4u;
    if (!(logged[index].fetch_or(outcome, std::memory_order_relaxed) & outcome)) {
      REXLOG_INFO("[achievements] game awards #{} (id {}) to pad {}: {}", index, id, pad,
                  gated ? fmt::format("held back, pad not in mask {:X}", mask)
                  : already ? std::string("already unlocked")
                            : std::string("unlocking"));
    }
  }
  __imp__sub_8265E890(ctx, base);
}

namespace nhl3on3 {

void StartAchievements() {
  auto* kernel = rex::system::kernel_state();
  if (!kernel) {
    REXLOG_WARN("[achievements] no kernel; achievements are off");
    return;
  }
  auto& manager = kernel->achievements();
  const auto list = manager.ListAchievements();
  uint32_t total = 0, earned = 0;
  std::string have;
  for (const auto& a : list) {
    total += a.gamerscore;
    if (manager.IsUnlocked(a.id)) {
      earned += a.gamerscore;
      have += fmt::format("{}{}", have.empty() ? "" : ", ", a.label);
    }
  }
  REXLOG_INFO("[achievements] {} loaded, {}G of {}G earned{}{}", list.size(), earned, total,
              have.empty() ? "" : ": ", have);
  // Every ID the game can award should be in the title data, or its unlock is dropped.
  const auto* table = kernel->memory()->TranslateVirtual<const uint8_t*>(kIdTable);
  for (int i = 0; i < kAchievementCount; ++i) {
    const uint32_t id = __builtin_bswap32(*reinterpret_cast<const uint32_t*>(table + i * 4));
    if (!manager.FindAchievement(id)) {
      REXLOG_WARN("[achievements] the game's #{} is id {}, which the title data lacks", i, id);
    }
  }
  manager.RegisterUnlockCallback([](const rex::system::AchievementEvent& event) {
    REXLOG_INFO("[achievements] unlocked {} '{}' ({}G), saved", event.achievement.id,
                event.achievement.label, event.achievement.gamerscore);
  });
}

}  // namespace nhl3on3
