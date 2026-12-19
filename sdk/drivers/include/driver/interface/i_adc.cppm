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

constexpr Result<uint8_t> adcResolutionCode(uint8_t bits) {
  if (bits == 12U) {
    return uint8_t{0};
  }
  if (bits == 10U) {
    return uint8_t{1};
  }
  if (bits == 8U) {
    return uint8_t{2};
  }
  if (bits == 6U) {
    return uint8_t{3};
  }
  return Status::InvalidArg;
}

constexpr Result<uint8_t> g0AdcSampleCode(uint32_t sampleCycles) {
  if (sampleCycles == 0U || sampleCycles > 79U) {
    return Status::InvalidArg;
  }
  if (sampleCycles <= 1U) {
    return uint8_t{0};
  }
  if (sampleCycles <= 2U) {
    return uint8_t{1};
  }
  if (sampleCycles <= 4U) {
    return uint8_t{2};
  }
  if (sampleCycles <= 7U) {
    return uint8_t{3};
  }
  if (sampleCycles <= 12U) {
    return uint8_t{4};
  }
  if (sampleCycles <= 19U) {
    return uint8_t{5};
  }
  if (sampleCycles <= 39U) {
    return uint8_t{6};
  }
  return uint8_t{7};
}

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
