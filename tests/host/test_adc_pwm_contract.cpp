#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "testing/unit_test.hpp"

import driver.types;
import driver.adc;
import driver.pwm;

using driver::PwmConfig;
using driver::Result;
using driver::Status;

namespace {
struct MockAdc {
  bool timeout{false};
  uint16_t value{2048};
  uint8_t maxChannel() const { return 15; }
  Result<uint16_t> read(uint8_t channel) {
    if (channel > maxChannel()) {
      return Status::InvalidArg;
    }
    if (timeout) {
      return Status::Timeout;
    }
    return Result<uint16_t>{value};
  }
};
static_assert(driver::IAdc<MockAdc>);

struct MockPwm {
  PwmConfig cfg{0, 0};
  bool running{false};
  Status configure(const PwmConfig &next) {
    if (next.dutyPercent > 100 || next.frequencyHz == 0) {
      return Status::InvalidArg;
    }
    cfg = next;
    return Status::Ok;
  }
  Status setDuty(uint8_t duty) {
    if (duty > 100) {
      return Status::InvalidArg;
    }
    cfg.dutyPercent = duty;
    return Status::Ok;
  }
  Status start() {
    running = true;
    return Status::Ok;
  }
  void stop() { running = false; }
};
static_assert(driver::IPwm<MockPwm>);
}  // namespace

TEST(adc_contract_channels_timeout_and_missing_role) {
  MockAdc adc;
  auto ok = adc.read(4);
  EXPECT_EQ(ok.ok(), true);
  EXPECT_EQ(ok.value(), 2048);
  EXPECT_EQ(adc.read(16).status(), Status::InvalidArg);
  adc.timeout = true;
  EXPECT_EQ(adc.read(4).status(), Status::Timeout);
  MockAdc *role = nullptr;
  auto missing =
      role == nullptr ? Result<uint16_t>{Status::None} : role->read(0);
  EXPECT_EQ(missing.status(), Status::None);
}

TEST(pwm_contract_duty_and_missing_role) {
  static constexpr PwmConfig cfg =
      driver::pwm<{.frequencyHz = 1000, .dutyPercent = 50}>();
  MockPwm pwm;
  EXPECT_EQ(pwm.configure(cfg), Status::Ok);
  EXPECT_EQ(pwm.setDuty(25), Status::Ok);
  EXPECT_EQ(pwm.cfg.dutyPercent, 25);
  EXPECT_EQ(pwm.setDuty(101), Status::InvalidArg);
  EXPECT_EQ(pwm.start(), Status::Ok);
  EXPECT_EQ(pwm.running, true);
  pwm.stop();
  EXPECT_EQ(pwm.running, false);
  MockPwm *role = nullptr;
  auto missing = role == nullptr ? Status::None : role->setDuty(10);
  EXPECT_EQ(missing, Status::None);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, adc_contract_channels_timeout_and_missing_role);
  RUN_TEST(runner, pwm_contract_duty_and_missing_role);
  return runner.summary() ? 0 : 1;
}
