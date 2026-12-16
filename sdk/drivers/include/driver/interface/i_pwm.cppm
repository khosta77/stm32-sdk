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
