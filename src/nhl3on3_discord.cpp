// Discord Rich Presence over Discord's local IPC pipe (\\.\pipe\discord-ipc-0..9).
//
// The protocol: frames of { uint32 opcode, uint32 length, JSON } in little endian. A HANDSHAKE
// (0) with the application ID gets a READY frame back; each SET_ACTIVITY command (FRAME, 1) gets
// a reply. PING (3) is answered with PONG (4); CLOSE (2) ends the connection. Nothing is sent
// to any server by this code: the Discord app on this PC does that, if it is running.
//
// What the game is doing comes from the front end's state manager, whose trace says
// "OnStateActivated = MenuState" / "GameState" / ... (nhl3on3_ui.cpp passes every trace here).

#include "nhl3on3_discord.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/logging.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(discord_presence, true, "NHL3on3/General",
                    "Show what you're doing in the game on your Discord profile (needs the "
                    "Discord app running on this PC)");

// The project's own Discord application ("3 on 3 NHL Arcade"); a public identifier.
REXCVAR_DEFINE_STRING(discord_app_id, "1581822356920213554", "NHL3on3/General",
                      "Discord application ID used for Rich Presence (empty = off)");

REXCVAR_DECLARE(bool, online);
REXCVAR_DECLARE(std::string, roster_edition);

namespace nhl3on3 {
namespace {

using Clock = std::chrono::system_clock;

struct Presence {
  std::mutex mutex;
  std::condition_variable changed;
  std::string state = "BootflowState";  // the front end's state manager's current state
  int64_t since = 0;                    // unix seconds the state started
  uint64_t version = 1;
};

Presence& GetPresence() {
  static Presence presence;
  return presence;
}

int64_t NowUnix() {
  return std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count();
}

std::string JsonString(std::string_view text) {
  std::string out = "\"";
  for (const unsigned char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += char(c);
    } else if (c < 0x20) {
      out += fmt::format("\\u{:04x}", c);
    } else {
      out += char(c);
    }
  }
  return out + "\"";
}

// Discord shows `details` on the first line and `state` on the second.
std::string ActivityJson(const std::string& game_state, int64_t since) {
  std::string details;
  if (game_state == "GameState") {
    details = REXCVAR_GET(online) ? "In an online match" : "In a match";
  } else if (game_state == "OnlineGameModeState" || game_state == "LoginState" ||
             game_state.starts_with("Invite")) {
    details = "Online";
  } else if (game_state == "BootflowState") {
    details = "Starting up";
  } else {
    details = "In the menus";
  }
  const std::string state =
      REXCVAR_GET(roster_edition) == "current" ? "2026-27 rosters" : "2008-09 rosters";
  return fmt::format(
      "{{\"details\":{},\"state\":{},\"timestamps\":{{\"start\":{}}},"
      "\"assets\":{{\"large_image\":\"logo\",\"large_text\":\"3 on 3 NHL Arcade\"}}}}",
      JsonString(details), JsonString(state), since);
}

#ifdef _WIN32

class Pipe {
 public:
  ~Pipe() { Close(); }

  bool Open() {
    for (int i = 0; i < 10 && handle_ == INVALID_HANDLE_VALUE; ++i) {
      const std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
      handle_ = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            0, nullptr);
    }
    return handle_ != INVALID_HANDLE_VALUE;
  }

  void Close() {
    if (handle_ != INVALID_HANDLE_VALUE) {
      CloseHandle(handle_);
      handle_ = INVALID_HANDLE_VALUE;
    }
  }

  bool Write(uint32_t opcode, const std::string& json) {
    std::string frame(8 + json.size(), '\0');
    const uint32_t length = uint32_t(json.size());
    std::memcpy(frame.data(), &opcode, 4);
    std::memcpy(frame.data() + 4, &length, 4);
    std::memcpy(frame.data() + 8, json.data(), json.size());
    DWORD written = 0;
    return WriteFile(handle_, frame.data(), DWORD(frame.size()), &written, nullptr) &&
           written == frame.size();
  }

  // Reads the next frame that isn't a PING (those are answered here).
  bool Read(uint32_t& opcode, std::string& json) {
    for (;;) {
      uint32_t header[2];
      if (!ReadAll(header, sizeof(header)) || header[1] > 64 * 1024) {
        return false;
      }
      json.assign(header[1], '\0');
      if (header[1] && !ReadAll(json.data(), header[1])) {
        return false;
      }
      opcode = header[0];
      if (opcode == 3) {
        if (!Write(4, json)) return false;
        continue;
      }
      return opcode != 2;
    }
  }

 private:
  bool ReadAll(void* buffer, DWORD size) {
    auto* p = static_cast<char*>(buffer);
    while (size) {
      DWORD got = 0;
      if (!ReadFile(handle_, p, size, &got, nullptr) || !got) {
        return false;
      }
      p += got;
      size -= got;
    }
    return true;
  }

  HANDLE handle_ = INVALID_HANDLE_VALUE;
};

void PresenceThread(std::string app_id) {
  Presence& presence = GetPresence();
  Pipe pipe;
  bool connected = false;
  bool logged_absent = false;
  uint64_t sent_version = 0;
  uint32_t nonce = 0;
  for (bool first = true;; first = false) {
    std::string game_state;
    int64_t since = 0;
    uint64_t version = 0;
    {
      std::unique_lock lock(presence.mutex);
      // Wake on a change, or every 15 s to find Discord if it wasn't running.
      if (!first) {
        presence.changed.wait_for(lock, std::chrono::seconds(15),
                                  [&] { return presence.version != sent_version && connected; });
      }
      game_state = presence.state;
      since = presence.since;
      version = presence.version;
    }
    if (!connected) {
      if (!pipe.Open()) {
        if (!logged_absent) {
          REXLOG_INFO("[discord] Discord isn't running; presence will start when it is");
          logged_absent = true;
        }
        continue;
      }
      uint32_t op = 0;
      std::string reply;
      if (!pipe.Write(0, fmt::format("{{\"v\":1,\"client_id\":{}}}", JsonString(app_id))) ||
          !pipe.Read(op, reply) || reply.find("\"READY\"") == std::string::npos) {
        REXLOG_WARN("[discord] handshake refused: {}", reply.substr(0, 200));
        pipe.Close();
        // A wrong app ID won't get better by retrying every 15 s; try again much later.
        std::this_thread::sleep_for(std::chrono::minutes(5));
        continue;
      }
      REXLOG_INFO("[discord] connected; showing presence");
      connected = true;
      logged_absent = false;
      sent_version = 0;
    }
    if (version == sent_version) {
      continue;
    }
    const std::string command = fmt::format(
        "{{\"cmd\":\"SET_ACTIVITY\",\"args\":{{\"pid\":{},\"activity\":{}}},\"nonce\":\"{}\"}}",
        GetCurrentProcessId(), ActivityJson(game_state, since), ++nonce);
    uint32_t op = 0;
    std::string reply;
    if (!pipe.Write(1, command) || !pipe.Read(op, reply)) {
      REXLOG_INFO("[discord] connection closed");
      pipe.Close();
      connected = false;
      continue;
    }
    if (reply.find("\"evt\":\"ERROR\"") != std::string::npos) {
      REXLOG_WARN("[discord] SET_ACTIVITY failed: {}", reply.substr(0, 300));
    }
    sent_version = version;
  }
}

#endif

}  // namespace

void StartDiscordPresence() {
  const std::string app_id = REXCVAR_GET(discord_app_id);
  if (!REXCVAR_GET(discord_presence) || app_id.empty()) {
    REXLOG_INFO("[discord] presence off ({})",
                app_id.empty() ? "no discord_app_id" : "discord_presence = false");
    return;
  }
  {
    Presence& presence = GetPresence();
    std::lock_guard lock(presence.mutex);
    presence.since = NowUnix();
  }
#ifdef _WIN32
  std::thread(PresenceThread, app_id).detach();
#endif
}

void OnFrontEndTrace(std::string_view text) {
  constexpr std::string_view kPrefix = "[ion.manager.StateManager] OnStateActivated = ";
  if (!text.starts_with(kPrefix)) {
    return;
  }
  std::string_view state = text.substr(kPrefix.size());
  while (!state.empty() && (state.back() == ' ' || state.back() == '\r' || state.back() == '\n')) {
    state.remove_suffix(1);
  }
  // The transition states only pass between the real ones.
  if (state.empty() || state.ends_with("TransitionModeState")) {
    return;
  }
  Presence& presence = GetPresence();
  {
    std::lock_guard lock(presence.mutex);
    if (presence.state == state) {
      return;
    }
    presence.state = std::string(state);
    presence.since = NowUnix();
    ++presence.version;
  }
  presence.changed.notify_all();
  REXLOG_INFO("[discord] game state: {}", state);
}

std::string FrontEndState() {
  Presence& presence = GetPresence();
  std::lock_guard lock(presence.mutex);
  return presence.state;
}

}  // namespace nhl3on3
