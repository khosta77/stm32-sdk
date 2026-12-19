#include <cstdint>
#include <cstdio>
#include <cstring>

#include "testing/hil_clock.hpp"
#include "testing/unit_test.hpp"

using testing::hil::ClockReport;
using testing::hil::evaluateClock;
using testing::hil::formatClockEvidence;

TEST(hil_clock_accepts_hsi_and_pll_profiles) {
  ClockReport hsi{"hsi16", 16000000U, 16000000U, 0U, true, false, false, true};
  EXPECT_EQ(evaluateClock(hsi).ok, true);
  ClockReport
      pll{"hse-pll168", 168000000U, 168000000U, 0U, true, true, true, true};
  EXPECT_EQ(evaluateClock(pll).ok, true);
  EXPECT_EQ(std::strcmp(evaluateClock(pll).check_id, "clock"), 0);
  ClockReport
      g0pll{"hsi16-pll64", 64000000U, 64000000U, 0U, true, false, true, true};
  EXPECT_EQ(evaluateClock(g0pll).ok, true);
  ClockReport g0pll_not_ready{
      "hsi16-pll64",
      64000000U,
      64000000U,
      0U,
      true,
      false,
      false,
      true
  };
  EXPECT_EQ(evaluateClock(g0pll_not_ready).ok, false);
}

TEST(hil_clock_rejects_mismatch_not_ready_and_switch_fail) {
  ClockReport
      mismatch{"hsi16", 16000000U, 8000000U, 0U, true, false, false, true};
  EXPECT_EQ(evaluateClock(mismatch).ok, false);
  EXPECT_EQ(
      std::strcmp(evaluateClock(mismatch).check_id, "clock-frequency"),
      0
  );
  ClockReport not_ready{
      "hse-pll168",
      168000000U,
      168000000U,
      0U,
      true,
      false,
      true,
      true
  };
  EXPECT_EQ(evaluateClock(not_ready).ok, false);
  EXPECT_EQ(std::strcmp(evaluateClock(not_ready).check_id, "clock-ready"), 0);
  ClockReport
      locked{"hsi16", 16000000U, 16000000U, 0U, true, false, false, false};
  EXPECT_EQ(evaluateClock(locked).ok, false);
  EXPECT_EQ(std::strcmp(evaluateClock(locked).check_id, "clock-switch"), 0);
}

TEST(hil_clock_measured_field_is_independent) {
  ClockReport report{
      "hsi16",
      16000000U,
      16000000U,
      15999000U,
      true,
      false,
      false,
      true
  };
  EXPECT_EQ(evaluateClock(report).ok, true);
  char buffer[256];
  const size_t n = formatClockEvidence(buffer, sizeof(buffer), report);
  buffer[n] = '\0';
  EXPECT_EQ(std::strstr(buffer, "calculated=16000000") != nullptr, true);
  EXPECT_EQ(std::strstr(buffer, "measured=15999000") != nullptr, true);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, hil_clock_accepts_hsi_and_pll_profiles);
  RUN_TEST(runner, hil_clock_rejects_mismatch_not_ready_and_switch_fail);
  RUN_TEST(runner, hil_clock_measured_field_is_independent);
  return runner.summary() ? 0 : 1;
}
