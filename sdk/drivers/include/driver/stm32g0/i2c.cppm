module;
#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"
export module driver.stm32g0.i2c;

import driver.types;
import driver.i2c;
import driver.reg;
import driver.stm32g0.clock;

export namespace driver {
namespace stm32g0 {

class I2c {
  I2C_TypeDef &_periph;
  I2cConfig _cfg;
  I2cTiming _timing{0, 0, 0, 0, 0, 0, 0};
  bool _valid{false};

  [[nodiscard]] static uint32_t maxNbytes(std::span<const uint8_t> data) {
    return data.size() > 255U ? 0U : static_cast<uint32_t>(data.size());
  }

  [[nodiscard]] Status waitFlag(uint32_t mask, uint32_t timeout) {
    for (uint32_t i = 0; i < timeout; ++i) {
      const uint32_t isr = reg::get(_periph.ISR);
      if ((isr & I2C_ISR_NACKF) != 0U) {
        reg::write(_periph.ICR, I2C_ICR_NACKCF);
        return Status::Nack;
      }
      if ((isr & I2C_ISR_BERR) != 0U) {
        reg::write(_periph.ICR, I2C_ICR_BERRCF);
        return Status::BusError;
      }
      if ((isr & I2C_ISR_ARLO) != 0U) {
        reg::write(_periph.ICR, I2C_ICR_ARLOCF);
        return Status::BusError;
      }
      if ((isr & I2C_ISR_OVR) != 0U) {
        reg::write(_periph.ICR, I2C_ICR_OVRCF);
        return Status::BusError;
      }
      if ((isr & I2C_ISR_TIMEOUT) != 0U) {
        reg::write(_periph.ICR, I2C_ICR_TIMOUTCF);
        return Status::Timeout;
      }
      if ((isr & mask) != 0U) {
        return Status::Ok;
      }
    }
    return Status::Timeout;
  }

  void recover() {
    reg::clear(_periph.CR1, I2C_CR1_PE);
    reg::set(_periph.CR1, I2C_CR1_SWRST);
    reg::clear(_periph.CR1, I2C_CR1_SWRST);
    reg::write(
        _periph.ICR,
        I2C_ICR_ADDRCF | I2C_ICR_NACKCF | I2C_ICR_STOPCF | I2C_ICR_BERRCF |
            I2C_ICR_ARLOCF | I2C_ICR_OVRCF | I2C_ICR_PECCF | I2C_ICR_TIMOUTCF |
            I2C_ICR_ALERTCF
    );
    if (_valid) {
      reg::write(_periph.TIMINGR, _timing.timingr);
      reg::set(_periph.CR1, I2C_CR1_PE);
    }
  }

  [[nodiscard]] Status fail(Status st) {
    if (st != Status::Ok) {
      recover();
    }
    return st;
  }

  [[nodiscard]] Status
  sendAddress(uint8_t addr, bool read, uint32_t nbytes, bool autoEnd) {
    if (nbytes > 255U) {
      return Status::InvalidArg;
    }
    uint32_t cr2 = (static_cast<uint32_t>(addr) << 1U) & I2C_CR2_SADD_Msk;
    if (read) {
      cr2 |= I2C_CR2_RD_WRN;
    }
    cr2 |= (nbytes << I2C_CR2_NBYTES_Pos) | I2C_CR2_START;
    if (autoEnd) {
      cr2 |= I2C_CR2_AUTOEND;
    }
    reg::write(_periph.CR2, cr2);
    return Status::Ok;
  }

  [[nodiscard]] Status finish() {
    const Status st = waitFlag(I2C_ISR_STOPF, getTimeoutLoops());
    reg::write(_periph.ICR, I2C_ICR_STOPCF);
    return fail(st);
  }

public:
  I2c(I2C_TypeDef &periph, const I2cConfig &cfg) : _periph(periph), _cfg(cfg) {
    reg::clear(_periph.CR1, I2C_CR1_PE);
    const Result<I2cTiming> timing = computeI2cTiming(getApb1Clock(), cfg);
    if (timing.ok()) {
      _timing = timing.value();
      _valid = true;
      reg::write(_periph.TIMINGR, _timing.timingr);
      reg::set(_periph.CR1, I2C_CR1_PE);
    }
  }

  [[nodiscard]] bool configured() const { return _valid; }
  [[nodiscard]] uint32_t achievedClockHz() const { return _timing.achievedHz; }
  [[nodiscard]] const I2cTiming &timing() const { return _timing; }

  [[nodiscard]] Status write(uint8_t addr, std::span<const uint8_t> data) {
    if (!_valid) {
      return Status::InvalidArg;
    }
    if (data.size() > 255U) {
      return Status::InvalidArg;
    }
    (void) sendAddress(addr, false, maxNbytes(data), true);
    for (size_t i = 0; i < data.size(); ++i) {
      const Status st = waitFlag(I2C_ISR_TXIS, getTimeoutLoops());
      if (st != Status::Ok) {
        return fail(st);
      }
      reg::write(_periph.TXDR, data[i]);
    }
    return finish();
  }

  [[nodiscard]] Status read(uint8_t addr, std::span<uint8_t> data) {
    if (!_valid) {
      return Status::InvalidArg;
    }
    if (data.size() > 255U) {
      return Status::InvalidArg;
    }
    (void) sendAddress(addr, true, maxNbytes(data), true);
    for (size_t i = 0; i < data.size(); ++i) {
      const Status st = waitFlag(I2C_ISR_RXNE, getTimeoutLoops());
      if (st != Status::Ok) {
        return fail(st);
      }
      data[i] = static_cast<uint8_t>(reg::get(_periph.RXDR));
    }
    return finish();
  }

  [[nodiscard]] Status
  writeReg(uint8_t addr, uint8_t regAddr, std::span<const uint8_t> data) {
    if (!_valid) {
      return Status::InvalidArg;
    }
    const uint32_t total = 1U + maxNbytes(data);
    if (data.size() > 254U || total > 255U) {
      return Status::InvalidArg;
    }
    (void) sendAddress(addr, false, total, true);
    Status st = waitFlag(I2C_ISR_TXIS, getTimeoutLoops());
    if (st != Status::Ok) {
      return fail(st);
    }
    reg::write(_periph.TXDR, regAddr);
    for (size_t i = 0; i < data.size(); ++i) {
      st = waitFlag(I2C_ISR_TXIS, getTimeoutLoops());
      if (st != Status::Ok) {
        return fail(st);
      }
      reg::write(_periph.TXDR, data[i]);
    }
    return finish();
  }

  [[nodiscard]] Status
  readReg(uint8_t addr, uint8_t regAddr, std::span<uint8_t> data) {
    if (!_valid) {
      return Status::InvalidArg;
    }
    if (data.empty() || data.size() > 255U) {
      return Status::InvalidArg;
    }
    (void) sendAddress(addr, false, 1U, false);
    Status st = waitFlag(I2C_ISR_TXIS, getTimeoutLoops());
    if (st != Status::Ok) {
      return fail(st);
    }
    reg::write(_periph.TXDR, regAddr);
    st = waitFlag(I2C_ISR_TC, getTimeoutLoops());
    if (st != Status::Ok) {
      return fail(st);
    }
    (void) sendAddress(addr, true, maxNbytes(data), true);
    for (size_t i = 0; i < data.size(); ++i) {
      st = waitFlag(I2C_ISR_RXNE, getTimeoutLoops());
      if (st != Status::Ok) {
        return fail(st);
      }
      data[i] = static_cast<uint8_t>(reg::get(_periph.RXDR));
    }
    return finish();
  }

  [[nodiscard]] Status probe(uint8_t addr) {
    if (!_valid) {
      return Status::InvalidArg;
    }
    (void) sendAddress(addr, false, 0U, true);
    return finish();
  }

  [[nodiscard]] const I2cConfig &config() const { return _cfg; }
};

static_assert(II2c<I2c>, "I2c must model driver::II2c");

}  // namespace stm32g0
}  // namespace driver
