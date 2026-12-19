module;
#include <concepts>
#include <cstdint>
export module driver.pwm;

import driver.types;

export namespace driver {

struct PwmConfig {
  uint32_t frequencyHz;
  uint8_t dutyPercent;
};

struct PwmTiming {
  uint32_t psc;
  uint32_t arr;
  uint32_t achievedHz;
  uint32_t ccr;
};

constexpr Result<PwmTiming>
computePwmTiming(uint32_t timerClockHz, const PwmConfig &cfg) {
  if (timerClockHz == 0U || cfg.frequencyHz == 0U || cfg.dutyPercent > 100U) {
    return Status::InvalidArg;
  }
  const uint64_t clock = static_cast<uint64_t>(timerClockHz);
  const uint64_t target = static_cast<uint64_t>(cfg.frequencyHz);
  const uint64_t totalTicks = (clock + target / 2U) / target;
  if (totalTicks < 2U) {
    return Status::InvalidArg;
  }
  uint64_t divider = (totalTicks + 65535U) / 65536U;
  if (divider == 0U) {
    divider = 1U;
  }
  if (divider > 65536U) {
    return Status::InvalidArg;
  }
  uint64_t arrCount = totalTicks / divider;
  if (arrCount < 2U) {
    divider = 1U;
    arrCount = totalTicks;
  }
  if (arrCount > 65536U) {
    divider = (totalTicks + 65535U) / 65536U;
    if (divider == 0U) {
      divider = 1U;
    }
    if (divider > 65536U) {
      return Status::InvalidArg;
    }
    arrCount = totalTicks / divider;
  }
  if (arrCount < 2U || arrCount > 65536U) {
    return Status::InvalidArg;
  }
  const uint64_t achieved = clock / (divider * arrCount);
  if (achieved == 0U || achieved * 100U < target * 95U ||
      achieved * 100U > target * 105U) {
    return Status::InvalidArg;
  }
  const uint64_t dutyCcr = (arrCount * cfg.dutyPercent) / 100U;
  return PwmTiming{
      static_cast<uint32_t>(divider - 1U),
      static_cast<uint32_t>(arrCount - 1U),
      static_cast<uint32_t>(achieved),
      static_cast<uint32_t>(dutyCcr),
  };
}

constexpr Result<uint32_t> pwmDutyCcr(uint32_t arrRegister, uint8_t duty) {
  if (duty > 100U) {
    return Status::InvalidArg;
  }
  const uint64_t period = static_cast<uint64_t>(arrRegister) + 1U;
  return static_cast<uint32_t>(period * duty / 100U);
}

template <PwmConfig C>
consteval PwmConfig pwm() {
  static_assert(C.frequencyHz > 0, "PwmConfig: frequencyHz must be > 0");
  static_assert(C.dutyPercent <= 100, "PwmConfig: dutyPercent must be <= 100");
  return C;
}

template <typename T>
concept IPwm = requires(T pwm, const PwmConfig &cfg, uint8_t duty) {
  { pwm.configure(cfg) } -> std::same_as<Status>;
  { pwm.setDuty(duty) } -> std::same_as<Status>;
  { pwm.start() } -> std::same_as<Status>;
  { pwm.stop() } -> std::same_as<void>;
};

}  // namespace driver
