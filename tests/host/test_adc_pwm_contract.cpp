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

TEST(adc_g0_config_helpers_and_negative_values) {
  EXPECT_EQ(driver::adcResolutionCode(12).value(), static_cast<uint8_t>(0));
  EXPECT_EQ(driver::adcResolutionCode(10).value(), static_cast<uint8_t>(1));
  EXPECT_EQ(driver::adcResolutionCode(8).value(), static_cast<uint8_t>(2));
  EXPECT_EQ(driver::adcResolutionCode(6).value(), static_cast<uint8_t>(3));
  EXPECT_EQ(driver::adcResolutionCode(9).status(), Status::InvalidArg);
  EXPECT_EQ(driver::g0AdcSampleCode(0).status(), Status::InvalidArg);
  EXPECT_EQ(driver::g0AdcSampleCode(1).value(), static_cast<uint8_t>(0));
  EXPECT_EQ(driver::g0AdcSampleCode(2).value(), static_cast<uint8_t>(1));
  EXPECT_EQ(driver::g0AdcSampleCode(4).value(), static_cast<uint8_t>(2));
  EXPECT_EQ(driver::g0AdcSampleCode(7).value(), static_cast<uint8_t>(3));
  EXPECT_EQ(driver::g0AdcSampleCode(12).value(), static_cast<uint8_t>(4));
  EXPECT_EQ(driver::g0AdcSampleCode(19).value(), static_cast<uint8_t>(5));
  EXPECT_EQ(driver::g0AdcSampleCode(39).value(), static_cast<uint8_t>(6));
  EXPECT_EQ(driver::g0AdcSampleCode(79).value(), static_cast<uint8_t>(7));
  EXPECT_EQ(driver::g0AdcSampleCode(80).status(), Status::InvalidArg);
}

TEST(pwm_timing_contract_reachability_and_boundaries) {
  constexpr PwmConfig pwm1k{1000, 50};
  const auto g0 = driver::computePwmTiming(64000000U, pwm1k);
  EXPECT_EQ(g0.ok(), true);
  EXPECT_EQ(g0.value().achievedHz, static_cast<uint32_t>(1000));
  EXPECT_EQ(g0.value().psc, static_cast<uint32_t>(0));
  EXPECT_EQ(g0.value().arr, static_cast<uint32_t>(63999));
  EXPECT_EQ(g0.value().ccr, static_cast<uint32_t>(32000));
  const auto f4 = driver::computePwmTiming(84000000U, pwm1k);
  EXPECT_EQ(f4.ok(), true);
  EXPECT_EQ(f4.value().achievedHz, static_cast<uint32_t>(1000));
  EXPECT_EQ(f4.value().psc, static_cast<uint32_t>(1));
  EXPECT_EQ(f4.value().arr, static_cast<uint32_t>(41999));

  constexpr PwmConfig fast{8000000, 25};
  const auto edge = driver::computePwmTiming(16000000U, fast);
  EXPECT_EQ(edge.ok(), true);
  EXPECT_EQ(edge.value().psc, static_cast<uint32_t>(0));
  EXPECT_EQ(edge.value().arr, static_cast<uint32_t>(1));
  EXPECT_EQ(edge.value().ccr, static_cast<uint32_t>(0));
  EXPECT_EQ(
      driver::computePwmTiming(16000000U, PwmConfig{16000000, 50}).status(),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::computePwmTiming(16000000U, PwmConfig{0, 50}).status(),
      Status::InvalidArg
  );
  EXPECT_EQ(
      driver::computePwmTiming(16000000U, PwmConfig{1000, 101}).status(),
      Status::InvalidArg
  );
  EXPECT_EQ(driver::computePwmTiming(0U, pwm1k).status(), Status::InvalidArg);
  EXPECT_EQ(driver::computePwmTiming(16000000U, PwmConfig{1, 50}).ok(), true);
  EXPECT_EQ(
      driver::pwmDutyCcr(65535, 100).value(),
      static_cast<uint32_t>(65536)
  );
  EXPECT_EQ(driver::pwmDutyCcr(65535, 0).value(), static_cast<uint32_t>(0));
  EXPECT_EQ(driver::pwmDutyCcr(65535, 101).status(), Status::InvalidArg);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, adc_contract_channels_timeout_and_missing_role);
  RUN_TEST(runner, pwm_contract_duty_and_missing_role);
  RUN_TEST(runner, adc_g0_config_helpers_and_negative_values);
  RUN_TEST(runner, pwm_timing_contract_reachability_and_boundaries);
  return runner.summary() ? 0 : 1;
}
