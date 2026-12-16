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

  [[nodiscard]] driver::Status writeReg(uint8_t reg, uint8_t val) {
    return _i2c.writeReg(_cfg.addr, reg, std::span<const uint8_t>(&val, 1));
  }

public:
  Tmp100(I2cDriver &i2c, const Config &cfg) : _i2c(i2c), _cfg(cfg) {}

  [[nodiscard]] driver::Status init() {
    const uint8_t config = (_cfg.resolutionBits == 9U)    ? 0x08U
                           : (_cfg.resolutionBits == 10U) ? 0x10U
                           : (_cfg.resolutionBits == 11U) ? 0x18U
                                                          : 0x20U;
    return writeReg(Regs::CONFIG, config);
  }

  [[nodiscard]] driver::Result<Reading> read() {
    uint8_t raw[2] = {0, 0};
    const driver::Status st =
        _i2c.readReg(_cfg.addr, Regs::TEMP, std::span<uint8_t>(raw, 2));
    if (st != driver::Status::Ok) {
      return st;
    }
    const int16_t value = static_cast<int16_t>(
        (static_cast<uint16_t>(raw[0]) << 8) | static_cast<uint16_t>(raw[1])
    );
    const uint8_t shift = (_cfg.resolutionBits == 9U)    ? 7U
                          : (_cfg.resolutionBits == 10U) ? 6U
                          : (_cfg.resolutionBits == 11U) ? 5U
                                                         : 4U;
    const int32_t right_aligned = static_cast<int32_t>(value) >> shift;
    const int32_t milli = right_aligned * 625 / 10;
    return Reading{milli, value};
  }
};

}  // namespace sensor
