#pragma once

#include <cstdarg>
#include <cstdio>
#include <string>

#include <hilog/log.h>

namespace demo {

constexpr unsigned int kDomain = 0x0001;
constexpr const char* kTag = "NativeMenuDemo";

inline std::string FormatText(const char* format, ...) {
  char buffer[512];
  va_list args;
  va_start(args, format);
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  return std::string(buffer);
}

struct Tally {
  int32_t passed = 0;
  int32_t failed = 0;
};

inline void AppendCheck(std::string& log, Tally& tally, bool ok, const std::string& detail) {
  log += ok ? "[PASS] " : "[FAIL] ";
  log += detail;
  log += "\n";
  if (ok) {
    ++tally.passed;
  } else {
    ++tally.failed;
  }
}

inline std::string TallyText(const Tally& tally) {
  return FormatText("汇总 pass=%d fail=%d", tally.passed, tally.failed);
}

}  // namespace demo