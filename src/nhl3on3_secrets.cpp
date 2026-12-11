// Unlocking the secret players. Each one in roster.json says how:
//   "code":        a controller code entered anywhere outside a match ("UP UP DOWN DOWN B A"),
//                  watched on every pad the game reads. The game reads pads only through
//                  sub_82971460(user, X_INPUT_STATE*), its XInputGetState, so this sees the
//                  controller, the keyboard (mnk_mode) and the remote pad alike.
//   "achievement": one of the game's 12 achievements ("overandout" for Over And Out), when
//                  it's earned or if it already was.
//   "wins":        not watched yet (the match result isn't mapped).
// An unlock is saved in nhl3on3.toml (unlocked_secrets) and takes effect at the next start,
// when the roster loader puts the player in their slot.

#include "nhl3on3_secrets.h"

#include "nhl3on3_discord.h"
#include "nhl3on3_overlay.h"
#include "nhl3on3_roster.h"
#include "nhl3on3_settings.h"
#include "nhl3on3_video_settings.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/system/achievement_manager.h>
#include <rex/system/kernel_state.h>

REXCVAR_DECLARE(std::string, unlocked_secrets);
REXCVAR_DECLARE(bool, secret_players);

namespace nhl3on3 {
namespace {

using Clock = std::chrono::steady_clock;

// XInput buttons, plus the triggers as two more.
struct Button {
  const char* name;
  uint32_t mask;
};
constexpr Button kButtons[] = {
    {"UP", 0x0001},   {"DOWN", 0x0002}, {"LEFT", 0x0004},    {"RIGHT", 0x0008}, {"START", 0x0010},
    {"BACK", 0x0020}, {"LB", 0x0100},   {"RB", 0x0200},      {"A", 0x1000},     {"B", 0x2000},
    {"X", 0x4000},    {"Y", 0x8000},    {"LT", 0x10000},     {"RT", 0x20000}};
constexpr uint8_t kTriggerThreshold = 30;  // XINPUT_GAMEPAD_TRIGGER_THRESHOLD
constexpr int16_t kStickThreshold = 16000;
constexpr auto kCodeGap = std::chrono::milliseconds(2500);  // a longer pause starts over
constexpr size_t kMaxCode = 16;

struct Pad {
  uint32_t held = 0;
  std::deque<std::string> presses;
  Clock::time_point last{};
};

std::mutex g_mutex;
std::set<std::string> g_unlocked;  // ids, as saved
std::array<Pad, 4> g_pads;
bool g_started = false;

std::vector<std::string> SplitCode(const std::string& code) {
  std::vector<std::string> out;
  std::istringstream in(code);
  for (std::string word; in >> word;) {
    for (char& c : word) {
      if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    }
    out.push_back(word);
  }
  return out;
}

// "Over And Out" / "overandout" -> "overandout".
std::string Squash(const std::string& text) {
  std::string out;
  for (const unsigned char c : text) {
    if (c >= 'A' && c <= 'Z') out.push_back(char(c - 'A' + 'a'));
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out.push_back(char(c));
  }
  return out;
}

void LoadUnlocked() {
  if (g_started) return;
  g_started = true;
  std::istringstream in(REXCVAR_GET(unlocked_secrets));
  for (std::string id; std::getline(in, id, ',');) {
    while (!id.empty() && id.front() == ' ') id.erase(id.begin());
    while (!id.empty() && id.back() == ' ') id.pop_back();
    if (!id.empty()) g_unlocked.insert(id);
  }
}

// Caller holds g_mutex.
void Unlock(const SecretPlayer& secret, const std::string& how) {
  LoadUnlocked();
  if (!g_unlocked.insert(secret.id).second) return;
  std::string list;
  for (const auto& id : g_unlocked) list += (list.empty() ? "" : ",") + id;
  rex::cvar::SetFlagByName("unlocked_secrets", list);
  SaveConfigValue("unlocked_secrets", "\"" + list + "\"");
  REXLOG_INFO("[secrets] {} unlocked ({})", secret.name, how);
  const std::string next = REXCVAR_GET(secret_players)
                               ? fmt::format("Restart the game to play as {}.", secret.name)
                               : std::string("Turn secret players on (secret_players) to play as them.");
  ShowUnlockNotice("Secret player unlocked", fmt::format("{}\n{}", secret.name, next), 8);
  std::string ticker = fmt::format("SECRET PLAYER UNLOCKED: {}. {}", secret.name, next);
  for (char& c : ticker) {
    if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
  }
  SetMenuNotice(ticker);
}

void OnPress(Pad& pad, const std::string& button, Clock::time_point now) {
  if (pad.last != Clock::time_point{} && now - pad.last > kCodeGap) pad.presses.clear();
  pad.last = now;
  pad.presses.push_back(button);
  while (pad.presses.size() > kMaxCode) pad.presses.pop_front();
  for (const auto& secret : SecretPlayers()) {
    if (secret.method != "code" || g_unlocked.contains(secret.id)) continue;
    const auto code = SplitCode(secret.value);
    if (code.empty() || code.size() > pad.presses.size()) continue;
    if (std::equal(code.rbegin(), code.rend(), pad.presses.rbegin())) {
      pad.presses.clear();
      Unlock(secret, "code");
    }
  }
}

void OnPadState(uint32_t user, const uint8_t* state) {
  bool any_code = false;
  for (const auto& secret : SecretPlayers()) any_code |= secret.method == "code";
  if (!any_code || user > 3) return;
  auto be16 = [&](int at) { return uint16_t((state[at] << 8) | state[at + 1]); };
  uint32_t held = be16(4);
  if (state[6] > kTriggerThreshold) held |= 0x10000;
  if (state[7] > kTriggerThreshold) held |= 0x20000;
  // The left stick counts as the d-pad.
  const int16_t lx = int16_t(be16(8)), ly = int16_t(be16(10));
  if (ly > kStickThreshold) held |= 0x0001;
  if (ly < -kStickThreshold) held |= 0x0002;
  if (lx < -kStickThreshold) held |= 0x0004;
  if (lx > kStickThreshold) held |= 0x0008;

  std::lock_guard lock(g_mutex);
  LoadUnlocked();
  Pad& pad = g_pads[user];
  const uint32_t pressed = held & ~pad.held;
  pad.held = held;
  if (!pressed || FrontEndState() == "GameState") return;
  const auto now = Clock::now();
  for (const auto& button : kButtons) {
    if (pressed & button.mask) OnPress(pad, button.name, now);
  }
}

}  // namespace

void StartSecretUnlocks() {
  const auto& secrets = SecretPlayers();
  if (secrets.empty()) return;
  std::lock_guard lock(g_mutex);
  LoadUnlocked();
  size_t locked = 0;
  for (const auto& secret : secrets) {
    if (g_unlocked.contains(secret.id)) continue;
    ++locked;
    if (secret.method == "wins") {
      REXLOG_WARN("[secrets] {} unlocks by wins, which the game doesn't count yet", secret.name);
    }
  }
  auto* kernel = rex::system::kernel_state();
  if (kernel) {
    auto& manager = kernel->achievements();
    for (const auto& achievement : manager.ListAchievements()) {
      if (!manager.IsUnlocked(achievement.id)) continue;
      for (const auto& secret : secrets) {
        if (secret.method == "achievement" && Squash(secret.value) == Squash(achievement.label) &&
            !g_unlocked.contains(secret.id)) {
          Unlock(secret, "achievement " + achievement.label + ", earned before");
          --locked;
        }
      }
    }
  }
  REXLOG_INFO("[secrets] {} secret players, {} still locked", secrets.size(), locked);
}

void OnAchievementUnlocked(const std::string& title) {
  std::lock_guard lock(g_mutex);
  for (const auto& secret : SecretPlayers()) {
    if (secret.method == "achievement" && Squash(secret.value) == Squash(title)) {
      Unlock(secret, "achievement " + title);
    }
  }
}

}  // namespace nhl3on3

// The game's XInputGetState(user, X_INPUT_STATE*): {u32 packet; u16 buttons; u8 left
// trigger, right trigger; s16 thumbs LX, LY, RX, RY}, big-endian.
extern "C" REX_FUNC(__imp__sub_82971460);
extern "C" REX_FUNC(sub_82971460) {
  const uint32_t user = ctx.r3.u32;
  const uint32_t state = ctx.r4.u32;
  __imp__sub_82971460(ctx, base);
  if (ctx.r3.u32 == 0 && state) {
    nhl3on3::OnPadState(user, base + state + (state >= 0xE0000000u ? 0x1000u : 0u));
  }
}

// The game's short player name, sub_826625B8(player, last name, out): "%s. %s" with the first
// name's initial, so a player with no first name (KC) came out as ". KC". Drops the ". ".
extern "C" REX_FUNC(__imp__sub_826625B8);
extern "C" REX_FUNC(sub_826625B8) {
  const uint32_t out = ctx.r5.u32;
  __imp__sub_826625B8(ctx, base);
  if (!out) return;
  char* text = reinterpret_cast<char*>(base + out + (out >= 0xE0000000u ? 0x1000u : 0u));
  if (text[0] == '.' && text[1] == ' ') {
    std::memmove(text, text + 2, std::strlen(text + 2) + 1);
  }
}

// Menu screens show a player's initial with script, FIRST_NAME_INITIAL + "." (an Apt add2), so
// a secret player with no first name showed ". KC" on the lineup and roster screens. Every
// other "." the front end adds has text on its left, so only that case is "" + "."; its
// result is made "" instead.
// Apt values: the low 7 bits of +4 are the type (1 = string) and +8 is the string, a pointer
// to a shared copy-on-write buffer {u16 references, u16 length, ..., chars at +8}; kAptEmpty
// is the static empty buffer. The add2 handler is sub_82C228C0(vm), vm = {u32 count; u32;
// u32 stack}; sub_82C0A2F0(buffer) drops a reference to a buffer.
namespace {

constexpr uint32_t kAptEmpty = 0x8302605C;

uint8_t* GuestAt(uint8_t* base, uint32_t at) {
  return base + at + (at >= 0xE0000000u ? 0x1000u : 0u);
}

uint32_t Load32(uint8_t* base, uint32_t at) {
  const uint8_t* p = GuestAt(base, at);
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

uint16_t Load16(uint8_t* base, uint32_t at) {
  const uint8_t* p = GuestAt(base, at);
  return uint16_t(p[0] << 8 | p[1]);
}

// The string buffer of the stack entry `from_top` places below the top, or 0 if that entry
// isn't a string.
uint32_t AptStackString(uint8_t* base, uint32_t vm, uint32_t from_top) {
  const uint32_t count = Load32(base, vm), stack = Load32(base, vm + 8);
  if (count <= from_top || !stack) return 0;
  const uint32_t value = Load32(base, stack + 4 * (count - 1 - from_top));
  if (!value || (Load32(base, value + 4) & 0x7F) != 1) return 0;
  return Load32(base, value + 8);
}

bool AptEmpty(uint8_t* base, uint32_t buffer) {
  return buffer == kAptEmpty || (buffer && Load16(base, buffer + 2) == 0);
}

bool AptDot(uint8_t* base, uint32_t buffer) {
  return buffer && buffer != kAptEmpty && Load16(base, buffer + 2) == 1 &&
         *GuestAt(base, buffer + 8) == '.';
}

}  // namespace

extern "C" REX_FUNC(sub_82C0A2F0);
extern "C" REX_FUNC(__imp__sub_82C228C0);
extern "C" REX_FUNC(sub_82C228C0) {
  const uint32_t vm = ctx.r3.u32;
  const bool initial_dot =
      AptEmpty(base, AptStackString(base, vm, 1)) && AptDot(base, AptStackString(base, vm, 0));
  __imp__sub_82C228C0(ctx, base);
  if (!initial_dot) return;
  const uint32_t buffer = AptStackString(base, vm, 0);
  if (!AptDot(base, buffer)) return;
  const uint32_t count = Load32(base, vm), stack = Load32(base, vm + 8);
  const uint32_t value = Load32(base, stack + 4 * (count - 1));
  PPCContext call = ctx;
  call.r3.u64 = buffer;
  sub_82C0A2F0(call, base);
  uint8_t* slot = GuestAt(base, value + 8);
  slot[0] = uint8_t(kAptEmpty >> 24);
  slot[1] = uint8_t(kAptEmpty >> 16);
  slot[2] = uint8_t(kAptEmpty >> 8);
  slot[3] = uint8_t(kAptEmpty);
}
