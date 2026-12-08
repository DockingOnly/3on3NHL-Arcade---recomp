// Small quality-of-life features around the game window.
//
// Pause in the background: when the window loses focus the game's frame swap (sub_822D4C00,
// nhl3on3_frame_rate.cpp) waits until it comes back. The game advances one fixed step per frame,
// so holding the swap holds the whole game, clock and all; the sound is muted meanwhile. Off in
// online play, where the other console would wait on this one.
//
// Screenshots: the runtime's copy of the last frame the game showed (the presenter's guest
// output, at the internal resolution, without overlays or letterbox) saved as a PNG through
// Windows Imaging Component, in Documents\nhl3on3\screenshots.
//
// The overlay (frame rate, toasts, the paused banner) is an ImGui dialog that only exists while
// it has something to show: with any dialog up the presenter draws the UI layer every frame,
// which the game shouldn't pay for when nothing is there.

#include "nhl3on3_overlay.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <fmt/format.h>
#include <imgui.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/presenter.h>

#include "nhl3on3_frame_rate.h"
#include "nhl3on3_settings.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#endif

REXCVAR_DEFINE_BOOL(pause_on_focus_loss, true, "NHL3on3/General",
                    "Pause the game and mute it while its window is in the background "
                    "(never in online play)");

REXCVAR_DEFINE_BOOL(show_fps, false, "NHL3on3/General",
                    "Show the frame rate in the top right corner (toggled with bind_fps)");

REXCVAR_DEFINE_BOOL(hints_shown, false, "NHL3on3/General",
                    "Set once the hotkey hints have been shown at the first start");

REXCVAR_DECLARE(bool, online);
REXCVAR_DECLARE(bool, audio_mute);

namespace nhl3on3 {
namespace {

using Clock = std::chrono::steady_clock;

rex::ui::ImGuiDrawer* g_drawer = nullptr;
std::function<void(std::function<void()>)> g_ui_thread;
rex::Runtime* g_runtime = nullptr;
std::filesystem::path g_shots_dir;

// --- Pause ---------------------------------------------------------------------------------

std::atomic<bool> g_paused{false};
std::mutex g_pause_mutex;
std::condition_variable g_pause_cv;
bool g_muted_by_pause = false;  // UI thread

// --- Overlay -------------------------------------------------------------------------------

struct Toast {
  std::string text;
  std::chrono::milliseconds length{0};
  Clock::time_point until{};  // zero until the game shows its first frame
};

// UI thread only.
Toast g_toast;
bool g_refresh_queued = false;
std::atomic<bool> g_capturing{false};

void Refresh();

class Overlay final : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const auto frames = GuestFrameStats();
    constexpr ImGuiWindowFlags kFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoFocusOnAppearing;
    const float margin = io.DisplaySize.y * 0.02f;

    // While paused no frames come, so the last rate would be stale.
    const bool paused = g_paused.load(std::memory_order_relaxed);
    if (REXCVAR_GET(show_fps) && frames.frame_count > 0 && !paused) {
      ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - margin, margin), ImGuiCond_Always,
                              ImVec2(1, 0));
      ImGui::SetNextWindowBgAlpha(0.45f);
      if (ImGui::Begin("##nhl3on3_fps", nullptr, kFlags)) {
        ImGui::Text("%.0f FPS  %.1f ms", frames.fps, frames.frame_time_ms);
      }
      ImGui::End();
    }

    if (paused) {
      ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                              ImGuiCond_Always, ImVec2(0.5f, 0.5f));
      ImGui::SetNextWindowBgAlpha(0.7f);
      if (ImGui::Begin("##nhl3on3_paused", nullptr, kFlags)) {
        ImGui::SetWindowFontScale(2.0f);
        ImGui::TextUnformatted("PAUSED");
        ImGui::SetWindowFontScale(1.0f);
        ImGui::TextUnformatted("Click the game window to continue");
      }
      ImGui::End();
    }

    if (!g_toast.text.empty()) {
      const auto now = Clock::now();
      // A toast waits for the game's first frame, so it isn't spent on a black window.
      if (g_toast.until == Clock::time_point{} && frames.frame_count > 0) {
        g_toast.until = now + g_toast.length;
      }
      if (g_toast.until != Clock::time_point{}) {
        const float left = std::chrono::duration<float>(g_toast.until - now).count();
        if (left <= 0) {
          g_toast = Toast{};
          QueueRefresh();
        } else {
          const float alpha = left < 0.5f ? left / 0.5f : 1.0f;
          ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
          // Top centre: the game's help bar and menus sit at the bottom.
          ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, margin * 2), ImGuiCond_Always,
                                  ImVec2(0.5f, 0.0f));
          ImGui::SetNextWindowBgAlpha(0.75f);
          if (ImGui::Begin("##nhl3on3_toast", nullptr, kFlags)) {
            ImGui::SetWindowFontScale(1.25f);
            ImGui::TextUnformatted(g_toast.text.c_str());
          }
          ImGui::End();
          ImGui::PopStyleVar();
        }
      }
    }
  }

 private:
  // The dialog can't remove itself while it draws; do it from the UI thread's next turn.
  static void QueueRefresh() {
    if (g_refresh_queued || !g_ui_thread) {
      return;
    }
    g_refresh_queued = true;
    g_ui_thread([] {
      g_refresh_queued = false;
      Refresh();
    });
  }
};

std::unique_ptr<Overlay> g_overlay;

// Creates the overlay when something needs showing and removes it when nothing does.
void Refresh() {
  const bool needed = REXCVAR_GET(show_fps) || g_paused.load() || !g_toast.text.empty();
  if (needed && !g_overlay && g_drawer) {
    g_overlay = std::make_unique<Overlay>(g_drawer);
  } else if (!needed && g_overlay) {
    g_overlay.reset();
  }
}

void ShowToast(std::string text, std::chrono::milliseconds length) {
  g_toast = Toast{std::move(text), length, {}};
  Refresh();
}

std::string KeyName(const char* bind) {
  std::string key = rex::cvar::GetFlagByName(bind);
  return key.empty() ? std::string("?") : key;
}

// --- Screenshots ---------------------------------------------------------------------------

#ifdef _WIN32
// Writes R8 G8 B8 X8 rows as a 24-bit PNG.
bool WritePng(const std::filesystem::path& path, const rex::ui::RawImage& image) {
  using Microsoft::WRL::ComPtr;
  const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct Uninit {
    bool on;
    ~Uninit() {
      if (on) CoUninitialize();
    }
  } uninit{SUCCEEDED(init)};

  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&factory))) ||
      FAILED(factory->CreateStream(&stream)) ||
      FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
      FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
      FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
      FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
      FAILED(frame->SetSize(image.width, image.height))) {
    return false;
  }
  WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
  if (FAILED(frame->SetPixelFormat(&format)) || format != GUID_WICPixelFormat24bppBGR) {
    return false;
  }
  const UINT row_bytes = image.width * 3;
  std::vector<uint8_t> bgr(size_t(row_bytes) * image.height);
  for (uint32_t y = 0; y < image.height; ++y) {
    const uint8_t* in = image.data.data() + y * image.stride;
    uint8_t* out = bgr.data() + size_t(y) * row_bytes;
    for (uint32_t x = 0; x < image.width; ++x, in += 4, out += 3) {
      out[0] = in[2];
      out[1] = in[1];
      out[2] = in[0];
    }
  }
  return SUCCEEDED(frame->WritePixels(image.height, row_bytes, UINT(bgr.size()), bgr.data())) &&
         SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}
#else
bool WritePng(const std::filesystem::path&, const rex::ui::RawImage&) { return false; }
#endif

std::filesystem::path NextScreenshotPath() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char stamp[32];
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", &local);
  std::filesystem::path path = g_shots_dir / fmt::format("nhl3on3_{}.png", stamp);
  std::error_code ec;
  for (int i = 2; std::filesystem::exists(path, ec); ++i) {
    path = g_shots_dir / fmt::format("nhl3on3_{}_{}.png", stamp, i);
  }
  return path;
}

// UI thread (the hotkey).
void TakeScreenshot() {
  if (!g_runtime || g_shots_dir.empty() || g_capturing.exchange(true)) {
    return;
  }
  auto* graphics = g_runtime->graphics_system();
  rex::ui::Presenter* presenter = graphics ? graphics->presenter() : nullptr;
  rex::ui::RawImage image;
  if (!presenter || !presenter->CaptureGuestOutput(image) || !image.width || !image.height) {
    g_capturing = false;
    REXLOG_WARN("[screenshot] no frame to capture");
    ShowToast("Screenshot failed: no frame yet", std::chrono::milliseconds(2500));
    return;
  }
  std::error_code ec;
  std::filesystem::create_directories(g_shots_dir, ec);
  const auto path = NextScreenshotPath();
  // Encoding a 4K frame takes a moment; keep it off the UI thread.
  std::thread([image = std::move(image), path] {
    const bool ok = WritePng(path, image);
    if (ok) {
      REXLOG_INFO("[screenshot] saved {} ({}x{})", path.string(), image.width, image.height);
    } else {
      REXLOG_WARN("[screenshot] could not write {}", path.string());
    }
    g_ui_thread([ok, name = path.filename().string()] {
      g_capturing = false;
      ShowToast(ok ? "Screenshot saved: Documents\\nhl3on3\\screenshots\\" + name
                   : std::string("Screenshot could not be saved"),
                std::chrono::milliseconds(ok ? 3000 : 2500));
    });
  }).detach();
}

}  // namespace

void SetupOverlay(rex::ui::ImGuiDrawer* drawer,
                  std::function<void(std::function<void()>)> ui_thread) {
  g_drawer = drawer;
  g_ui_thread = std::move(ui_thread);
  rex::ui::RegisterBind("bind_screenshot", "F12", "Save a screenshot", [] { TakeScreenshot(); });
  rex::ui::RegisterBind("bind_fps", "F9", "Show or hide the frame rate", [] {
    const bool on = !REXCVAR_GET(show_fps);
    rex::cvar::SetFlagByName("show_fps", on ? "true" : "false");
    SaveConfigValue("show_fps", on ? "true" : "false");
    Refresh();
  });
  Refresh();  // show_fps from the config
}

void SetOverlayRuntime(rex::Runtime* runtime, const std::filesystem::path& user_data_root) {
  g_runtime = runtime;
  g_shots_dir = user_data_root.empty() ? std::filesystem::path() : user_data_root / "screenshots";
}

void ShowFirstRunHints() {
  if (REXCVAR_GET(hints_shown)) {
    return;
  }
  rex::cvar::SetFlagByName("hints_shown", "true");
  SaveConfigValue("hints_shown", "true");
  ShowToast(fmt::format("{}  Achievements      {}  Frame rate      {}  Screenshot\n"
                        "Video and quality: Help & Options > Settings > Visual Settings",
                        KeyName("bind_achievements"), KeyName("bind_fps"),
                        KeyName("bind_screenshot")),
            std::chrono::milliseconds(12000));
}

void OnFocusChanged(bool focused) {
  if (!focused) {
    if (!REXCVAR_GET(pause_on_focus_loss) || REXCVAR_GET(online) || g_paused.load()) {
      return;
    }
    {
      std::lock_guard lock(g_pause_mutex);
      g_paused = true;
    }
    if (!REXCVAR_GET(audio_mute)) {
      rex::cvar::SetFlagByName("audio_mute", "true");
      g_muted_by_pause = true;
    }
    REXLOG_INFO("[pause] window in the background: game paused");
  } else {
    if (!g_paused.load()) {
      return;
    }
    if (g_muted_by_pause) {
      rex::cvar::SetFlagByName("audio_mute", "false");
      g_muted_by_pause = false;
    }
    {
      std::lock_guard lock(g_pause_mutex);
      g_paused = false;
    }
    g_pause_cv.notify_all();
    REXLOG_INFO("[pause] window back in front: game resumed");
  }
  Refresh();
}

void WaitWhilePaused() {
  if (!g_paused.load(std::memory_order_relaxed)) {
    return;
  }
  std::unique_lock lock(g_pause_mutex);
  g_pause_cv.wait(lock, [] { return !g_paused.load(); });
}

}  // namespace nhl3on3
