#pragma once

namespace nhl3on3 {

// Writes a crash report when the game goes down: a minidump in the logs folder
// next to the executable (nhl3on3-crash-<date>-<time>.dmp, the five newest are
// kept), a line in the log, and a message that says where it is. The launcher's
// "Report a problem" gathers it with the logs. Call once logging is up (Windows;
// does nothing elsewhere).
void InstallCrashHandler();

}  // namespace nhl3on3
