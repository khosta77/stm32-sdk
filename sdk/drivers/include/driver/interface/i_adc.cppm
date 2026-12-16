module;
#include <concepts>
#include <cstdint>
export module driver.adc;

import driver.types;

export namespace driver {

struct AdcConfig {
  uint8_t resolutionBits;
  uint16_t sampleCycles;
};

template <AdcConfig C>
consteval AdcConfig adc() {
  static_assert(
      C.resolutionBits == 12 || C.resolutionBits == 10 ||
          C.resolutionBits == 8 || C.resolutionBits == 6,
      "AdcConfig: resolutionBits must be 6, 8, 10 or 12"
  );
  static_assert(C.sampleCycles > 0, "AdcConfig: sampleCycles must be > 0");
  return C;
}

template <typename T>
concept IAdc = requires(T adc, uint8_t channel) {
  { adc.read(channel) } -> std::same_as<Result<uint16_t>>;
  { adc.maxChannel() } -> std::same_as<uint8_t>;
};

}  // namespace driver
