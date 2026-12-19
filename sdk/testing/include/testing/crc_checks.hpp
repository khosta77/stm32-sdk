#ifndef STM32_SDK_TESTING_CRC_CHECKS_HPP
#define STM32_SDK_TESTING_CRC_CHECKS_HPP

#include <cstddef>
#include <cstdint>
#include <span>

namespace testing::crc_checks {

/// Standard CRC-32/IEEE check value for the ASCII string "123456789".
inline constexpr uint32_t kStandardCheckValue = 0xCBF43926U;

/// Standard CRC-32/IEEE check vector ("123456789").
inline constexpr uint8_t kCheckData[] =
    {'1', '2', '3', '4', '5', '6', '7', '8', '9'};

/// Twelve-byte alphabet used for every-length hardware/software comparison.
inline constexpr uint8_t kAlphabet[] =
    {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l'};

/// Return the standard check vector as a span.
inline std::span<const uint8_t> checkData() {
  return {kCheckData, sizeof(kCheckData)};
}

/// Verify that ``hardware`` computes the standard CRC-32/IEEE check value.
template <typename HardwareCrc>
bool matchesStandardCheckValue(HardwareCrc &hardware) {
  return hardware.compute(checkData()) == kStandardCheckValue;
}

/// Compare hardware and software CRC on short lengths and word/tail boundaries.
template <typename HardwareCrc, typename SoftwareCrc>
bool matchesSoftwareOnLengths(HardwareCrc &hardware, SoftwareCrc &software) {
  const std::span<const uint8_t> alphabet{kAlphabet, sizeof(kAlphabet)};
  for (size_t length = 0; length <= alphabet.size(); ++length) {
    const auto sample = alphabet.first(length);
    if (hardware.compute(sample) != software.compute(sample)) {
      return false;
    }
  }
  uint8_t pattern[64];
  for (size_t i = 0; i < sizeof(pattern); ++i) {
    pattern[i] = static_cast<uint8_t>(0x20U + i * 7U);
  }
  const std::span<const uint8_t> fullPattern{pattern};
  constexpr size_t kBoundaryLengths[] =
      {0, 1, 2, 3, 5, 7, 8, 9, 15, 16, 31, 32, 52, 63, 64};
  for (size_t length : kBoundaryLengths) {
    const auto sample = fullPattern.first(length);
    if (hardware.compute(sample) != software.compute(sample)) {
      return false;
    }
  }
  return true;
}

/// Verify that every split of the standard vector streams to the same CRC.
template <typename HardwareCrc>
bool streamsInChunks(HardwareCrc &hardware) {
  const auto check = checkData();
  for (size_t cut = 0; cut <= check.size(); ++cut) {
    hardware.reset();
    hardware.update(check.first(cut));
    hardware.update(check.subspan(cut));
    if (hardware.value() != kStandardCheckValue) {
      return false;
    }
  }
  return true;
}

}  // namespace testing::crc_checks

#endif  // STM32_SDK_TESTING_CRC_CHECKS_HPP
