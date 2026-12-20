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
// The overlay (the paused card) is an ImGui dialog that only exists while it has something to
// show: with any dialog up the presenter draws the UI layer every frame, which the game shouldn't
// pay for when nothing is there. Toasts and the performance overlay (F9) are Dock UI's
// (thirdparty/dock-ui), which work the same way.

#include "nhl3on3_overlay.h"

#include <algorithm>
#include <atomic>
#include <cmath>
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

#include "dock/dock_perf.h"
#include "dock/dock_performance.h"
#include "dock/dock_toasts.h"
#include "dock/dock_ui.h"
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
                    "Up to 1.2.8: the frame rate counter on F9. Now performance_overlay: moved "
                    "there (1) at the next start, then taken out of the config");

REXCVAR_DEFINE_BOOL(hints_shown, false, "NHL3on3/General",
                    "Set once the hotkey hints have been shown at the first start");

REXCVAR_DECLARE(bool, online);
REXCVAR_DECLARE(bool, audio_mute);

namespace nhl3on3 {
namespace {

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

// UI thread only.
bool g_refresh_queued = false;
std::atomic<bool> g_capturing{false};

void Refresh();

class Overlay final : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const dock::Theme& t = dock::GetTheme();
    ImDrawList* dl = ImGui::GetForegroundDrawList();

    if (g_paused.load(std::memory_order_relaxed)) {
      // The game behind is frozen: dim it and show a card in the middle.
      if (paused_at_ < 0.0f) {
        paused_at_ = float(ImGui::GetTime());
      }
      const float in = dock::Rise(float(ImGui::GetTime()) - paused_at_, 0.0f, 0.3f);
      ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize,
                                                    dock::Col(ImVec4(0, 0.01f, 0.03f, 0.5f), in));
      const char* line = "Click the game window to continue";
      const float w = std::max(dock::MeasureText(dock::Font::kBody, line).x,
                               dock::MeasureText(dock::Font::kDisplay, "Paused").x) +
                      28.0f + 32.0f;
      const float h = 112.0f;
      const ImVec2 min(std::round((io.DisplaySize.x - w) * 0.5f),
                       std::round((io.DisplaySize.y - h) * 0.5f + (1.0f - in) * 10.0f));
      const ImVec2 max(min.x + w, min.y + h);
      dock::DrawCard(dl, min, max, in, t.accent, 26.0f);
      dock::DrawCaption(dl, ImVec2(min.x + 28.0f, min.y + 20.0f), dock::Col(t.accent, in),
                        t.product.empty() ? std::string("Game") : t.product);
      dock::DrawLabel(dl, dock::Font::kDisplay, ImVec2(min.x + 27.0f, min.y + 34.0f),
                     dock::Col(t.text, in), "Paused");
      dock::DrawLabel(dl, dock::Font::kBody, ImVec2(min.x + 28.0f, min.y + 74.0f),
                     dock::Col(t.text_dim, in), line);
    } else {
      paused_at_ = -1.0f;
    }
  }

 private:
  float paused_at_ = -1.0f;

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
  const bool needed = g_paused.load();
  if (needed && !g_overlay && g_drawer) {
    g_overlay = std::make_unique<Overlay>(g_drawer);
  } else if (!needed && g_overlay) {
    g_overlay.reset();
  }
}

void ShowToast(std::string caption, std::string text, float seconds, bool reward = false) {
  dock::ShowNotice({std::move(caption), std::move(text), seconds, reward});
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
    ShowToast("Screenshot", "Nothing to capture yet", 2.5f);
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
      if (ok) {
        ShowToast("Screenshot saved", "Documents\\nhl3on3\\screenshots\\" + name, 3.5f);
      } else {
        ShowToast("Screenshot", "Could not be saved", 3.0f);
      }
    });
  }).detach();
}

}  // namespace

void ShowNotice(std::string text, int seconds) {
  ShowToast({}, std::move(text), float(seconds));
}

void ShowUnlockNotice(std::string caption, std::string text, int seconds) {
  ShowToast(std::move(caption), std::move(text), float(seconds), /*reward=*/true);
}

void SetupOverlay(rex::ui::ImGuiDrawer* drawer,
                  std::function<void(std::function<void()>)> ui_thread) {
  g_drawer = drawer;
  g_ui_thread = std::move(ui_thread);
  rex::ui::RegisterBind("bind_screenshot", "F12", "Save a screenshot", [] { TakeScreenshot(); });
}

void SetupPerformance(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate,
                      std::function<void(std::function<void()>)> ui_thread) {
  // The counter the game had up to 1.2.8 (show_fps, on bind_fps) was on: Dock UI's counter.
  if (REXCVAR_GET(show_fps)) {
    rex::cvar::SetFlagByName("performance_overlay", "1");
    SaveConfigValue("performance_overlay", "1");
    rex::cvar::SetFlagByName("show_fps", "false");
    RemoveConfigValue("show_fps");
    REXLOG_INFO("[overlay] show_fps moved to performance_overlay = 1");
  }
  // The game presents every vblank (nhl3on3_frame_rate.cpp): pacing is measured against 60.
  dock::perf::SetTargetFps(60.0);
  dock::SetupPerformanceOverlay(drawer, immediate, ui_thread);
  // The game saves its settings line by line rather than the whole config, so the mode F9 picks
  // is saved as it changes. The setting's callbacks run under the settings lock: the write waits
  // for the UI thread's next turn.
  rex::cvar::RegisterChangeCallback(
      "performance_overlay", [ui_thread](std::string_view, std::string_view value) {
        ui_thread([value = std::string(value)] { SaveConfigValue("performance_overlay", value); });
      });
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
  ShowToast("Shortcuts",
            fmt::format("{{{}}} Achievements     {{{}}} Performance     {{{}}} Screenshot\n"
                        "Video and quality: Help & Options \xE2\x80\xBA Settings \xE2\x80\xBA "
                        "Visual Settings",
                        KeyName("bind_achievements"), KeyName("bind_performance"),
                        KeyName("bind_screenshot")),
            12.0f);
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

bool WaitWhilePaused() {
  if (!g_paused.load(std::memory_order_relaxed)) {
    return false;
  }
  std::unique_lock lock(g_pause_mutex);
  g_pause_cv.wait(lock, [] { return !g_paused.load(); });
  return true;
}

}  // namespace nhl3on3
