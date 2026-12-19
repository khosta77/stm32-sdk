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
  uint16_t value{2048};
  bool timeout{false};
  [[nodiscard]] uint8_t maxChannel() const { return 18; }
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

struct MockPwm {
  PwmConfig cfg{0, 0};
  bool running{false};
  Status configure(const PwmConfig &next) {
    if (next.frequencyHz == 0 || next.dutyPercent > 100) {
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

Status runStandCycle(MockAdc &adc, MockPwm &pwm, uint8_t channel) {
  const Result<uint16_t> sample = adc.read(channel);
  if (!sample.ok()) {
    (void) pwm.setDuty(0);
    pwm.stop();
    return sample.status();
  }
  uint32_t duty = (static_cast<uint32_t>(sample.value()) * 100U) / 4095U;
  if (duty > 100U) {
    duty = 100U;
  }
  const Status configured = pwm.configure(
      PwmConfig{.frequencyHz = 1000, .dutyPercent = static_cast<uint8_t>(duty)}
  );
  if (configured != Status::Ok) {
    return configured;
  }
  return pwm.start();
}
}  // namespace

TEST(stand_controller_applications_scenario) {
  MockAdc adc;
  MockPwm pwm;
  adc.value = 2048;
  EXPECT_EQ(runStandCycle(adc, pwm, 4), Status::Ok);
  EXPECT_EQ(pwm.cfg.frequencyHz, static_cast<uint32_t>(1000));
  EXPECT_EQ(pwm.cfg.dutyPercent, static_cast<uint8_t>(50));
  EXPECT_EQ(pwm.running, true);

  adc.value = 0;
  EXPECT_EQ(runStandCycle(adc, pwm, 4), Status::Ok);
  EXPECT_EQ(pwm.cfg.dutyPercent, static_cast<uint8_t>(0));
  adc.value = 4095;
  EXPECT_EQ(runStandCycle(adc, pwm, 4), Status::Ok);
  EXPECT_EQ(pwm.cfg.dutyPercent, static_cast<uint8_t>(100));

  adc.timeout = true;
  EXPECT_EQ(runStandCycle(adc, pwm, 4), Status::Timeout);
  EXPECT_EQ(pwm.running, false);
  EXPECT_EQ(pwm.cfg.dutyPercent, static_cast<uint8_t>(0));

  adc.timeout = false;
  EXPECT_EQ(runStandCycle(adc, pwm, 40), Status::InvalidArg);
  EXPECT_EQ(pwm.running, false);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, stand_controller_applications_scenario);
  return runner.summary() ? 0 : 1;
}
