module;
#include <cstddef>
#include <cstdint>
#include <span>
export module sensor.tmp100;

import driver.i2c;
import driver.types;

export namespace sensor {

template <driver::II2c I2cDriver>
class Tmp100 {
public:
  struct Config {
    uint8_t addr;
    uint8_t resolutionBits;
  };

  struct Reading {
    int32_t milliCelsius;
    int16_t raw;
  };

private:
  struct Regs {
    static constexpr uint8_t TEMP = 0x00;
    static constexpr uint8_t CONFIG = 0x01;
  };

  I2cDriver &_i2c;
  Config _cfg;

  [[nodiscard]] static bool validResolution(uint8_t bits) {
    return bits >= 9U && bits <= 12U;
  }

  [[nodiscard]] static uint8_t configBits(uint8_t bits) {
    return static_cast<uint8_t>((bits - 9U) << 5U);
  }

  [[nodiscard]] driver::Status writeReg(uint8_t reg, uint8_t val) {
    return _i2c.writeReg(_cfg.addr, reg, std::span<const uint8_t>(&val, 1));
  }

public:
  Tmp100(I2cDriver &i2c, const Config &cfg) : _i2c(i2c), _cfg(cfg) {}

  [[nodiscard]] driver::Status init() {
    if (!validResolution(_cfg.resolutionBits)) {
      return driver::Status::InvalidArg;
    }
    return writeReg(Regs::CONFIG, configBits(_cfg.resolutionBits));
  }

  [[nodiscard]] driver::Result<Reading> read() {
    if (!validResolution(_cfg.resolutionBits)) {
      return driver::Status::InvalidArg;
    }
    uint8_t raw[2] = {0, 0};
    const driver::Status st =
        _i2c.readReg(_cfg.addr, Regs::TEMP, std::span<uint8_t>(raw, 2));
    if (st != driver::Status::Ok) {
      return st;
    }
    const int16_t value = static_cast<int16_t>(
        (static_cast<uint16_t>(raw[0]) << 8) | static_cast<uint16_t>(raw[1])
    );
    const uint8_t shift = static_cast<uint8_t>(16U - _cfg.resolutionBits);
    const int32_t rightAligned = static_cast<int32_t>(value) / (1 << shift);
    const int64_t scaled = static_cast<int64_t>(rightAligned) * 1000;
    const int64_t divisor = static_cast<int64_t>(1)
                            << (_cfg.resolutionBits - 8U);
    const int32_t milli = static_cast<int32_t>(scaled / divisor);
    return Reading{milli, value};
  }
};

}  // namespace sensor
