#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "testing/unit_test.hpp"

import driver.i2c;
import driver.types;

using driver::computeI2cTiming;
using driver::I2cConfig;
using driver::Status;

namespace {
constexpr I2cConfig kStandard100{
    .clockSpeed = 100000,
    .fastMode = false,
};
constexpr I2cConfig kFast400{
    .clockSpeed = 400000,
    .fastMode = true,
};
}  // namespace

TEST(i2c_timing_contract_for_16_and_64_mhz) {
  const uint32_t clocks[2] = {16000000U, 64000000U};
  for (size_t i = 0; i < 2U; ++i) {
    const uint32_t pclk = clocks[i];
    const auto stdTiming = computeI2cTiming(pclk, kStandard100);
    EXPECT_EQ(stdTiming.ok(), true);
    const auto stdValue = stdTiming.value();
    EXPECT_EQ(stdValue.achievedHz <= 100000U, true);
    EXPECT_EQ(stdValue.achievedHz >= 95000U, true);
    EXPECT_EQ(stdValue.presc <= 15U, true);
    EXPECT_EQ(stdValue.scll <= 255U, true);
    EXPECT_EQ(stdValue.sclh <= 255U, true);
    EXPECT_EQ(stdValue.sdadel <= 15U, true);
    EXPECT_EQ(stdValue.scldel <= 15U, true);

    const auto fastTiming = computeI2cTiming(pclk, kFast400);
    EXPECT_EQ(fastTiming.ok(), true);
    const auto fastValue = fastTiming.value();
    EXPECT_EQ(fastValue.achievedHz <= 400000U, true);
    EXPECT_EQ(fastValue.achievedHz >= 380000U, true);
    EXPECT_EQ(fastValue.timingr & 0xF0000000U, fastValue.presc << 28U);
    EXPECT_EQ(fastValue.timingr & 0x000000FFU, fastValue.scll);
  }
}

TEST(i2c_timing_rejects_unsupported_config_and_clock) {
  const I2cConfig tooFast{.clockSpeed = 500000, .fastMode = true};
  EXPECT_EQ(computeI2cTiming(16000000U, tooFast).status(), Status::InvalidArg);
  const I2cConfig fastWithoutFlag{.clockSpeed = 200000, .fastMode = false};
  EXPECT_EQ(
      computeI2cTiming(16000000U, fastWithoutFlag).status(),
      Status::InvalidArg
  );
  EXPECT_EQ(computeI2cTiming(0U, kStandard100).status(), Status::InvalidArg);
  const I2cConfig zero{.clockSpeed = 0, .fastMode = false};
  EXPECT_EQ(computeI2cTiming(16000000U, zero).status(), Status::InvalidArg);
  EXPECT_EQ(computeI2cTiming(100000U, kFast400).status(), Status::InvalidArg);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, i2c_timing_contract_for_16_and_64_mhz);
  RUN_TEST(runner, i2c_timing_rejects_unsupported_config_and_clock);
  return runner.summary() ? 0 : 1;
}
