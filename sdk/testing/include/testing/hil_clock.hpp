#ifndef STM32_SDK_TESTING_HIL_CLOCK_HPP
#define STM32_SDK_TESTING_HIL_CLOCK_HPP

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace testing::hil {

struct ClockReport {
  const char *source;
  uint32_t expected_hz;
  uint32_t calculated_hz;
  uint32_t measured_hz;
  bool hsi_ready;
  bool hse_ready;
  bool pll_ready;
  bool switch_ok;
};

struct ClockVerdict {
  bool ok;
  const char *check_id;
  const char *reason;
};

inline bool sourceContains(const char *source, const char *needle) {
  if (source == nullptr || needle == nullptr) {
    return false;
  }
  for (size_t i = 0; source[i] != '\0'; ++i) {
    size_t j = 0;
    while (needle[j] != '\0' && source[i + j] == needle[j]) {
      ++j;
    }
    if (needle[j] == '\0') {
      return true;
    }
  }
  return false;
}

// calculated_hz is the SDK/register-derived frequency; measured_hz is a
// separate, independently acquired value (0 when not measured) and never
// changes the calculated verdict.
inline ClockVerdict evaluateClock(const ClockReport &report) {
  bool ready = false;
  if (report.source != nullptr) {
    if (sourceContains(report.source, "pll")) {
      const bool source_ready = sourceContains(report.source, "hse")
                                    ? report.hse_ready
                                    : report.hsi_ready;
      ready = source_ready && report.pll_ready;
    } else if (sourceContains(report.source, "hse")) {
      ready = report.hse_ready;
    } else {
      ready = report.hsi_ready;
    }
  }
  if (!report.switch_ok) {
    return {false, "clock-switch", "clock switch failed"};
  }
  if (!ready) {
    return {false, "clock-ready", "clock source not ready"};
  }
  if (report.calculated_hz != report.expected_hz) {
    return {false, "clock-frequency", "calculated frequency differs"};
  }
  return {true, "clock", "calculated frequency matches"};
}

inline size_t
formatClockEvidence(char *out, size_t cap, const ClockReport &report) {
  if (cap == 0) {
    return 0;
  }
  int n = __builtin_snprintf(
      out,
      cap,
      "source=%s expected=%lu calculated=%lu measured=%lu hsi_ready=%u "
      "hse_ready=%u pll_ready=%u switch_ok=%u",
      report.source != nullptr ? report.source : "none",
      static_cast<unsigned long>(report.expected_hz),
      static_cast<unsigned long>(report.calculated_hz),
      static_cast<unsigned long>(report.measured_hz),
      report.hsi_ready ? 1U : 0U,
      report.hse_ready ? 1U : 0U,
      report.pll_ready ? 1U : 0U,
      report.switch_ok ? 1U : 0U
  );
  return n > 0 ? static_cast<size_t>(n) : 0;
}

}  // namespace testing::hil

#endif  // STM32_SDK_TESTING_HIL_CLOCK_HPP
