// Crash reports (nhl3on3_crash.h).
//
// The runtime's vectored handler sees every exception first and resumes the ones
// it owns (guest memory-mapped I/O); only what nobody handles reaches the
// unhandled-exception filter here. The dump is written from a fresh thread, so a
// stack overflow still leaves room to write it. std::terminate, abort, pure
// virtual calls and CRT invalid parameters end the game without reaching the
// filter, so they write a dump of their own (without an exception record).

#include "nhl3on3_crash.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstring>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <rex/filesystem.h>
#include <rex/logging.h>

namespace nhl3on3 {
namespace {

constexpr size_t kDumpsKept = 5;
constexpr wchar_t kDumpPrefix[] = L"nhl3on3-crash-";

std::filesystem::path g_logs_dir;
std::atomic<bool> g_crashing{false};

struct DumpJob {
  EXCEPTION_POINTERS* exception;  // may be null
  DWORD thread_id;
  std::wstring path;
  bool written;
};

DWORD WINAPI WriteDumpThread(void* param) {
  auto& job = *static_cast<DumpJob*>(param);
  HANDLE file = CreateFileW(job.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return 0;
  }
  MINIDUMP_EXCEPTION_INFORMATION info{};
  info.ThreadId = job.thread_id;
  info.ExceptionPointers = job.exception;
  info.ClientPointers = FALSE;
  // Thread stacks plus the memory they point at. No full memory: the guest address
  // space alone is several gigabytes.
  const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules |
                                               MiniDumpWithIndirectlyReferencedMemory);
  job.written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
                                  job.exception ? &info : nullptr, nullptr, nullptr) != FALSE;
  CloseHandle(file);
  if (!job.written) {
    DeleteFileW(job.path.c_str());
  }
  return 0;
}

std::wstring NewDumpPath() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t name[64];
  swprintf_s(name, L"%s%04u%02u%02u-%02u%02u%02u.dmp", kDumpPrefix, t.wYear, t.wMonth, t.wDay,
             t.wHour, t.wMinute, t.wSecond);
  return (g_logs_dir / name).wstring();
}

// Writes the dump; returns its path, or empty if it could not be written.
std::wstring WriteDump(EXCEPTION_POINTERS* exception) {
  DumpJob job{exception, GetCurrentThreadId(), NewDumpPath(), false};
  HANDLE thread = CreateThread(nullptr, 256 * 1024, WriteDumpThread, &job, 0, nullptr);
  if (thread) {
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
  } else {
    WriteDumpThread(&job);
  }
  return job.written ? job.path : std::wstring();
}

// "nhl3on3.exe+0x1234" for a code address.
std::string DescribeAddress(const void* address) {
  HMODULE module = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          static_cast<LPCWSTR>(address), &module)) {
    return fmt::format("{}", address);
  }
  char path[MAX_PATH] = {};
  GetModuleFileNameA(module, path, MAX_PATH);
  const char* name = std::max(std::strrchr(path, '\\'), std::strrchr(path, '/'));
  return fmt::format("{}+0x{:X}", name ? name + 1 : path,
                     reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(module));
}

void Report(const std::string& what, const std::wstring& dump) {
  REXLOG_CRITICAL("[crash] {}", what);
  if (dump.empty()) {
    REXLOG_CRITICAL("[crash] no crash dump could be written to {}", g_logs_dir.string());
  } else {
    REXLOG_CRITICAL("[crash] crash dump: {}", std::filesystem::path(dump).string());
  }
  rex::FlushLogging();
  const wchar_t* message =
      dump.empty()
          ? L"3 on 3 NHL Arcade stopped working.\n\n"
            L"The log in the logs folder says what happened. To report it, open the launcher and "
            L"choose Report a problem."
          : L"3 on 3 NHL Arcade stopped working.\n\n"
            L"A crash report was saved in the logs folder. To report it, open the launcher and "
            L"choose Report a problem: it puts the report and the logs into one zip file.";
  MessageBoxW(nullptr, message, L"3 on 3 NHL Arcade",
              MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
}

LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* exception) {
  if (g_crashing.exchange(true)) {
    return EXCEPTION_EXECUTE_HANDLER;
  }
  const auto* record = exception->ExceptionRecord;
  std::string what = fmt::format("unhandled exception 0x{:08X} at {} on thread {}",
                                 record->ExceptionCode, DescribeAddress(record->ExceptionAddress),
                                 GetCurrentThreadId());
  if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
    const auto op = record->ExceptionInformation[0];
    what += fmt::format(" ({} 0x{:X})", op == 0 ? "reading" : op == 8 ? "executing" : "writing",
                        record->ExceptionInformation[1]);
  }
  Report(what, WriteDump(exception));
  return EXCEPTION_EXECUTE_HANDLER;
}

[[noreturn]] void FatalWithoutException(const char* what) {
  if (!g_crashing.exchange(true)) {
    Report(fmt::format("{} on thread {}", what, GetCurrentThreadId()), WriteDump(nullptr));
  }
  TerminateProcess(GetCurrentProcess(), 3);
  std::_Exit(3);
}

void RemoveOldDumps() {
  std::error_code ec;
  std::vector<std::filesystem::path> dumps;
  for (const auto& entry : std::filesystem::directory_iterator(g_logs_dir, ec)) {
    const auto name = entry.path().filename().wstring();
    if (entry.is_regular_file(ec) && name.starts_with(kDumpPrefix) &&
        entry.path().extension() == L".dmp") {
      dumps.push_back(entry.path());
    }
  }
  if (dumps.size() < kDumpsKept) {
    return;
  }
  // The names sort by time. Keep room for this session's.
  std::sort(dumps.begin(), dumps.end());
  for (size_t i = 0; i + kDumpsKept - 1 < dumps.size(); ++i) {
    std::filesystem::remove(dumps[i], ec);
  }
}

}  // namespace

void InstallCrashHandler() {
  g_logs_dir = rex::filesystem::GetExecutableFolder() / "logs";
  std::error_code ec;
  std::filesystem::create_directories(g_logs_dir, ec);
  RemoveOldDumps();

  SetUnhandledExceptionFilter(OnUnhandledException);
  std::set_terminate([] { FatalWithoutException("std::terminate (uncaught C++ exception)"); });
  _set_purecall_handler([] { FatalWithoutException("pure virtual function call"); });
  _set_invalid_parameter_handler(
      [](const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
        FatalWithoutException("invalid parameter passed to a C runtime function");
      });
  std::signal(SIGABRT, [](int) { FatalWithoutException("abort"); });
  // Leave the message to the handler above instead of the CRT's own abort dialog.
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
}

}  // namespace nhl3on3

#else

namespace nhl3on3 {
void InstallCrashHandler() {}
}  // namespace nhl3on3

#endif
