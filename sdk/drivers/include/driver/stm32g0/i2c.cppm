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

  [[nodiscard]] static uint32_t timingFor(uint32_t clockHz, bool fastMode) {
    if (fastMode || clockHz > 100000U) {
      return 0x00602173U;
    }
    return 0x10707DBCU;
  }

  [[nodiscard]] Status waitFlag(uint32_t mask, uint32_t timeout) const {
    for (uint32_t i = 0; i < timeout; ++i) {
      const uint32_t isr = reg::get(_periph.ISR);
      if (isr & I2C_ISR_NACKF) {
        reg::write(_periph.ICR, I2C_ICR_NACKCF);
        return Status::Nack;
      }
      if (isr & I2C_ISR_BERR) {
        reg::write(_periph.ICR, I2C_ICR_BERRCF);
        return Status::BusError;
      }
      if (isr & mask) {
        return Status::Ok;
      }
    }
    return Status::Timeout;
  }

  [[nodiscard]] Status sendAddress(uint8_t addr, bool read, uint32_t nbytes) const {
    uint32_t cr2 = (static_cast<uint32_t>(addr) << 1U) & I2C_CR2_SADD_Msk;
    if (read) {
      cr2 |= I2C_CR2_RD_WRN;
    }
    cr2 |= (nbytes << I2C_CR2_NBYTES_Pos) | I2C_CR2_START | I2C_CR2_AUTOEND;
    reg::write(_periph.CR2, cr2);
    return Status::Ok;
  }

  [[nodiscard]] Status finish() {
    const Status st = waitFlag(I2C_ISR_STOPF, getTimeoutLoops());
    reg::write(_periph.ICR, I2C_ICR_STOPCF);
    return st;
  }

public:
  I2c(I2C_TypeDef &periph, const I2cConfig &cfg)
      : _periph(periph), _cfg(cfg) {
    reg::clear(_periph.CR1, I2C_CR1_PE);
    reg::write(_periph.TIMINGR, timingFor(cfg.clockSpeed, cfg.fastMode));
    reg::set(_periph.CR1, I2C_CR1_PE);
  }

  [[nodiscard]] Status write(uint8_t addr, std::span<const uint8_t> data) {
    (void) sendAddress(addr, false, static_cast<uint32_t>(data.size()));
    for (size_t i = 0; i < data.size(); ++i) {
      const Status st = waitFlag(I2C_ISR_TXIS, getTimeoutLoops());
      if (st != Status::Ok) {
        reg::write(_periph.ICR, I2C_ICR_STOPCF);
        return st;
      }
      reg::write(_periph.TXDR, data[i]);
    }
    return finish();
  }

  [[nodiscard]] Status read(uint8_t addr, std::span<uint8_t> data) {
    (void) sendAddress(addr, true, static_cast<uint32_t>(data.size()));
    for (size_t i = 0; i < data.size(); ++i) {
      const Status st = waitFlag(I2C_ISR_RXNE, getTimeoutLoops());
      if (st != Status::Ok) {
        reg::write(_periph.ICR, I2C_ICR_STOPCF);
        return st;
      }
      data[i] = static_cast<uint8_t>(reg::get(_periph.RXDR));
    }
    return finish();
  }

  [[nodiscard]] Status writeReg(
      uint8_t addr, uint8_t regAddr, std::span<const uint8_t> data
  ) {
    const uint32_t total = 1U + static_cast<uint32_t>(data.size());
    (void) sendAddress(addr, false, total);
    Status st = waitFlag(I2C_ISR_TXIS, getTimeoutLoops());
    if (st != Status::Ok) {
      reg::write(_periph.ICR, I2C_ICR_STOPCF);
      return st;
    }
    reg::write(_periph.TXDR, regAddr);
    for (size_t i = 0; i < data.size(); ++i) {
      st = waitFlag(I2C_ISR_TXIS, getTimeoutLoops());
      if (st != Status::Ok) {
        reg::write(_periph.ICR, I2C_ICR_STOPCF);
        return st;
      }
      reg::write(_periph.TXDR, data[i]);
    }
    return finish();
  }

  [[nodiscard]] Status readReg(
      uint8_t addr, uint8_t regAddr, std::span<uint8_t> data
  ) {
    Status st = write(addr, std::span<const uint8_t>(&regAddr, 1));
    if (st != Status::Ok) {
      return st;
    }
    return read(addr, data);
  }

  [[nodiscard]] Status probe(uint8_t addr) {
    (void) sendAddress(addr, false, 0U);
    return finish();
  }

  [[nodiscard]] const I2cConfig &config() const { return _cfg; }
};

static_assert(II2c<I2c>, "I2c must model driver::II2c");

}  // namespace stm32g0
}  // namespace driver
