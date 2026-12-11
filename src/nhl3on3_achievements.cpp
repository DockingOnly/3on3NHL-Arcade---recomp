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
#include "nhl3on3_secrets.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/memory.h>
#include <rex/system/achievement_manager.h>
#include <rex/system/kernel_state.h>
#include <rex/system/util/xdbf_utils.h>

extern "C" void __imp__sub_8265E890(PPCContext& __restrict ctx, uint8_t* base);

namespace {

constexpr uint32_t kIdTable = 0x820AE9EC;
constexpr uint32_t kGateGlobal = 0x8317D498;
constexpr int kAchievementCount = 12;

inline uint32_t Load32(uint8_t* base, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(base + address));
}

std::string JsonString(const std::string& text) {
  std::string out = "\"";
  for (const unsigned char c : text) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          out += fmt::format("\\u{:04x}", c);
        } else {
          out += char(c);
        }
    }
  }
  return out + "\"";
}

// The launcher's achievements page reads this; the unlocks stay in the runtime's own
// <title>.toml beside it. Written at every start, so a new release's data replaces the old.
void ExportAchievements(rex::system::KernelState& kernel,
                        const std::vector<rex::system::AchievementInfo>& list,
                        const std::filesystem::path& user_data_root) {
  if (user_data_root.empty()) {
    return;
  }
  namespace fs = std::filesystem;
  const fs::path dir = user_data_root / "achievements";
  std::error_code ec;
  fs::create_directories(dir / "icons", ec);
  const auto db = kernel.title_xdbf();
  std::string json = fmt::format("{{\n  \"title_id\": \"{:08X}\",\n  \"achievements\": [",
                                 kernel.title_id());
  bool first = true;
  int icons = 0;
  for (const auto& a : list) {
    std::string icon;
    if (a.image_id && db.is_valid()) {
      if (const auto block = db.GetEntry(rex::system::util::XdbfSection::kImage, a.image_id)) {
        icon = fmt::format("icons/{}.png", a.image_id);
        std::ofstream file(dir / icon, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(block.buffer), std::streamsize(block.size));
        icons += file.good() ? 1 : 0;
      }
    }
    json += fmt::format(
        "{}\n    {{\"id\": {}, \"name\": {}, \"description\": {}, \"locked_description\": {}, "
        "\"gamerscore\": {}, \"icon\": {}}}",
        first ? "" : ",", a.id, JsonString(a.label), JsonString(a.description),
        JsonString(a.unachieved_description), a.gamerscore, JsonString(icon));
    first = false;
  }
  json += "\n  ]\n}\n";
  const fs::path path = dir / fmt::format("{:08X}.list.json", kernel.title_id());
  fs::path temp = path;
  temp += ".tmp";
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    file << json;
    if (!file.good()) {
      REXLOG_WARN("[achievements] could not write {}", temp.string());
      return;
    }
  }
  fs::rename(temp, path, ec);
  if (ec) {
    REXLOG_WARN("[achievements] could not write {}: {}", path.string(), ec.message());
    return;
  }
  REXLOG_INFO("[achievements] list for the launcher: {} ({} icons)", path.string(), icons);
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

void StartAchievements(const std::filesystem::path& user_data_root) {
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
  ExportAchievements(*kernel, list, user_data_root);
  manager.RegisterUnlockCallback([](const rex::system::AchievementEvent& event) {
    REXLOG_INFO("[achievements] unlocked {} '{}' ({}G), saved", event.achievement.id,
                event.achievement.label, event.achievement.gamerscore);
    nhl3on3::OnAchievementUnlocked(event.achievement.label);  // secret players
  });
}

}  // namespace nhl3on3
