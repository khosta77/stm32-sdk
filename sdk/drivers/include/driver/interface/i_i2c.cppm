module;
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
export module driver.i2c;

import driver.types;

export namespace driver {

struct I2cConfig {
  uint32_t clockSpeed;
  bool fastMode;
};

struct I2cTiming {
  uint32_t timingr;
  uint32_t achievedHz;
  uint32_t presc;
  uint32_t scll;
  uint32_t sclh;
  uint32_t sdadel;
  uint32_t scldel;
};

constexpr uint64_t i2cCeilDiv(uint64_t value, uint64_t divisor) {
  return (value + divisor - 1U) / divisor;
}

constexpr Result<I2cTiming>
computeI2cTiming(uint32_t pclkHz, const I2cConfig &cfg) {
  if (pclkHz == 0U || cfg.clockSpeed == 0U || cfg.clockSpeed > 400000U) {
    return Status::InvalidArg;
  }
  if (!cfg.fastMode && cfg.clockSpeed > 100000U) {
    return Status::InvalidArg;
  }
  const bool fast = cfg.fastMode || cfg.clockSpeed > 100000U;
  const uint64_t lowMinNs = fast ? 1300U : 4700U;
  const uint64_t highMinNs = fast ? 600U : 4000U;
  const uint64_t periodNs =
      (1000000000ULL + static_cast<uint64_t>(cfg.clockSpeed) - 1U) /
      static_cast<uint64_t>(cfg.clockSpeed);
  for (uint32_t presc = 0; presc < 16U; ++presc) {
    const uint64_t div = static_cast<uint64_t>(presc) + 1U;
    const uint64_t denom = div * 1000000000ULL;
    const uint64_t pclk = static_cast<uint64_t>(pclkHz);
    uint64_t total = i2cCeilDiv(periodNs * pclk, denom);
    const uint64_t lowMin = i2cCeilDiv(lowMinNs * pclk, denom);
    const uint64_t highMin = i2cCeilDiv(highMinNs * pclk, denom);
    if (total < lowMin + highMin) {
      total = lowMin + highMin;
    }
    uint64_t low = total / 2U;
    if (low < lowMin) {
      low = lowMin;
    }
    uint64_t high = total - low;
    if (high < highMin) {
      high = highMin;
      total = low + high;
    }
    if (total == 0U || low == 0U || high == 0U || low > 256U || high > 256U) {
      continue;
    }
    const uint64_t achieved = pclk / (div * total);
    if (achieved == 0U || achieved > static_cast<uint64_t>(cfg.clockSpeed)) {
      continue;
    }
    if (achieved * 100U < static_cast<uint64_t>(cfg.clockSpeed) * 95U) {
      continue;
    }
    const uint64_t tickDiv = div;
    const uint64_t dataHold = (250ULL * pclk) / (tickDiv * 1000000000ULL);
    const uint64_t dataSetup = (250ULL * pclk) / (tickDiv * 1000000000ULL);
    const uint32_t sdadel =
        static_cast<uint32_t>(dataHold > 15ULL ? 15ULL : dataHold);
    const uint32_t scldel =
        static_cast<uint32_t>(dataSetup > 15ULL ? 15ULL : dataSetup);
    const uint32_t scll = static_cast<uint32_t>(low - 1U);
    const uint32_t sclh = static_cast<uint32_t>(high - 1U);
    const uint32_t timingr = (presc << 28U) | (scldel << 20U) |
                             (sdadel << 16U) | (sclh << 8U) | scll;
    return I2cTiming{
        timingr,
        static_cast<uint32_t>(achieved),
        presc,
        scll,
        sclh,
        sdadel,
        scldel,
    };
  }
  return Status::InvalidArg;
}

template <I2cConfig C>
consteval I2cConfig i2c() {
  static_assert(
      C.clockSpeed != 0 && C.clockSpeed <= 400000,
      "I2cConfig: clockSpeed must be in [1, 400000]"
  );
  static_assert(
      C.fastMode || C.clockSpeed <= 100000,
      "I2cConfig: clockSpeed > 100000 requires fastMode"
  );
  return C;
}

// Compile-time contract for an I2C master bus (replaces the former virtual
// II2c base class). A sensor templated on `II2c Bus` calls these directly.
template <typename T>
concept II2c = requires(
    T bus,
    uint8_t addr,
    uint8_t reg,
    std::span<const uint8_t> wr,
    std::span<uint8_t> rd
) {
  { bus.write(addr, wr) } -> std::same_as<Status>;
  { bus.read(addr, rd) } -> std::same_as<Status>;
  { bus.writeReg(addr, reg, wr) } -> std::same_as<Status>;
  { bus.readReg(addr, reg, rd) } -> std::same_as<Status>;
  { bus.probe(addr) } -> std::same_as<Status>;
};

}  // namespace driver
