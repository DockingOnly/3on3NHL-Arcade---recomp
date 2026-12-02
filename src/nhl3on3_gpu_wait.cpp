// Lets the game's main thread sleep while it waits for the GPU, instead of busy-waiting.
//
// Every D3D wait in the game (for room in the ring buffer, for a fence, for a resource the GPU
// still uses: sub_822D1388, sub_822D0248, sub_822D0878, sub_822D5328, sub_822D95F8,
// sub_822DA090) is a loop of "check the condition, then poll": the poll, sub_822C0110(wait),
// spins four times, notes when the GPU's read pointer last moved and reports a hang after
// 5 s without progress (it returns 0, which ends the wait). On the console that loop ran on
// its own hardware thread; here it keeps a whole host core at 100% for as long as the CPU is
// ahead of the GPU, which on a 4- or 6-core PC is a core the command processor and the game's
// worker threads could use.
//
// This is the same poll, followed by a backoff while the wait goes on: it returns at once for
// the first gpu_wait_spin_us, yields the core until gpu_wait_yield_us, then sleeps
// gpu_wait_sleep_us between checks (a high-resolution timer, so well under a millisecond).
// The caller checks its condition after every poll, so nothing about when a wait ends changes
// except how soon it notices: at most about one sleep later.
//
// The wait struct (on the caller's stack) holds the time base the wait started at, at +20, so
// a new wait is told apart from the same one polled again by its address and that value.

#include <atomic>
#include <chrono>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/thread.h>

#if REX_PLATFORM_WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

REXCVAR_DEFINE_UINT32(gpu_wait_spin_us, 50, "NHL3on3/Video",
                      "How long the game's waits for the GPU busy-wait before yielding, in "
                      "microseconds");
REXCVAR_DEFINE_UINT32(gpu_wait_yield_us, 200, "NHL3on3/Video",
                      "Until how far into a wait for the GPU the game yields its core instead of "
                      "sleeping, in microseconds");
REXCVAR_DEFINE_UINT32(gpu_wait_sleep_us, 150, "NHL3on3/Video",
                      "How long a wait for the GPU sleeps between checks once past "
                      "gpu_wait_yield_us, in microseconds (0 = never sleep: the game's own busy "
                      "wait)");
REXCVAR_DEFINE_BOOL(gpu_wait_log, false, "NHL3on3/Video",
                    "Log how many waits for the GPU the game made and how long they took, every "
                    "5 seconds");

extern "C" REX_FUNC(__imp__sub_822C0110);

namespace {

using Clock = std::chrono::steady_clock;

inline uint8_t* GuestHost(uint8_t* base, uint32_t address) {
  return base + address + (address >= 0xE0000000u ? 0x1000u : 0u);
}
inline uint32_t Load32(uint8_t* base, uint32_t address) {
  return __builtin_bswap32(*reinterpret_cast<volatile uint32_t*>(GuestHost(base, address)));
}

// Sleeps for about the duration; a plain Sleep rounds up to the system timer period (1 ms or
// more), which would make the game notice the GPU late.
void PreciseSleep(std::chrono::microseconds duration) {
#if REX_PLATFORM_WIN32
  thread_local HANDLE timer = CreateWaitableTimerExW(
      nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
  if (timer) {
    LARGE_INTEGER due_time;
    due_time.QuadPart = -int64_t(duration.count()) * 10;
    if (SetWaitableTimerEx(timer, &due_time, 0, nullptr, nullptr, nullptr, 0)) {
      WaitForSingleObject(timer, INFINITE);
      return;
    }
  }
#endif
  rex::thread::Sleep(duration);
}

// Statistics for gpu_wait_log, written by whichever threads wait (in practice the main thread).
struct Stats {
  std::atomic<uint64_t> waits{0};
  std::atomic<uint64_t> total_us{0};
  std::atomic<uint64_t> sleeps{0};
  std::atomic<uint64_t> buckets[5]{};  // < 50 us, < 200 us, < 1 ms, < 4 ms, longer
};
Stats g_stats;

void RecordWait(uint64_t us) {
  g_stats.waits.fetch_add(1, std::memory_order_relaxed);
  g_stats.total_us.fetch_add(us, std::memory_order_relaxed);
  const int bucket = us < 50 ? 0 : us < 200 ? 1 : us < 1000 ? 2 : us < 4000 ? 3 : 4;
  g_stats.buckets[bucket].fetch_add(1, std::memory_order_relaxed);
}

void MaybeLogStats(Clock::time_point now) {
  static std::atomic<int64_t> last_log{0};
  const int64_t now_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
  int64_t last = last_log.load(std::memory_order_relaxed);
  if (last == 0) {
    last_log.compare_exchange_strong(last, now_ms, std::memory_order_relaxed);
    return;
  }
  if (now_ms - last < 5000 ||
      !last_log.compare_exchange_strong(last, now_ms, std::memory_order_relaxed)) {
    return;
  }
  const double seconds = (now_ms - last) / 1000.0;
  const uint64_t waits = g_stats.waits.exchange(0, std::memory_order_relaxed);
  const uint64_t total_us = g_stats.total_us.exchange(0, std::memory_order_relaxed);
  const uint64_t sleeps = g_stats.sleeps.exchange(0, std::memory_order_relaxed);
  uint64_t b[5];
  for (int i = 0; i < 5; ++i) {
    b[i] = g_stats.buckets[i].exchange(0, std::memory_order_relaxed);
  }
  REXLOG_INFO(
      "[gpu-wait] {:.0f} waits/s, {:.1f} ms/s waiting, {:.0f} sleeps/s; by length <50us {} "
      "<200us {} <1ms {} <4ms {} longer {}",
      waits / seconds, total_us / 1000.0 / seconds, sleeps / seconds, b[0], b[1], b[2], b[3],
      b[4]);
}

struct WaitState {
  uint32_t address = 0;
  uint32_t start_tb = 0;
  Clock::time_point start;
  Clock::time_point last;
  bool active = false;
};
thread_local WaitState t_wait;

}  // namespace

extern "C" REX_FUNC(sub_822C0110) {
  const uint32_t wait = ctx.r3.u32;
  const uint32_t start_tb = Load32(base, wait + 20);
  __imp__sub_822C0110(ctx, base);

  const bool log = REXCVAR_GET(gpu_wait_log);
  const auto now = Clock::now();
  WaitState& state = t_wait;
  if (!state.active || state.address != wait || state.start_tb != start_tb) {
    if (state.active && log) {
      RecordWait(uint64_t(
          std::chrono::duration_cast<std::chrono::microseconds>(state.last - state.start)
              .count()));
    }
    state.address = wait;
    state.start_tb = start_tb;
    state.start = now;
    state.active = true;
  }
  state.last = now;
  if (log) {
    MaybeLogStats(now);
  }

  // 0: the poll gave up on the GPU (a hang); the caller ends the wait.
  if (ctx.r3.u32 == 0) {
    return;
  }
  const uint32_t sleep_us = REXCVAR_GET(gpu_wait_sleep_us);
  if (sleep_us == 0) {
    return;
  }
  const auto waited =
      std::chrono::duration_cast<std::chrono::microseconds>(now - state.start).count();
  if (waited < int64_t(REXCVAR_GET(gpu_wait_spin_us))) {
    return;
  }
  if (waited < int64_t(REXCVAR_GET(gpu_wait_yield_us))) {
    rex::thread::MaybeYield();
    return;
  }
  if (log) {
    g_stats.sleeps.fetch_add(1, std::memory_order_relaxed);
  }
  PreciseSleep(std::chrono::microseconds(sleep_us));
}
