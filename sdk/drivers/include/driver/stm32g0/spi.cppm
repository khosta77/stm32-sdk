module;
#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"
export module driver.stm32g0.spi;

import driver.types;
import driver.spi;
import driver.reg;
import driver.stm32g0.clock;

export namespace driver {
namespace stm32g0 {

class Spi {
  SPI_TypeDef &_periph;
  SpiConfig _cfg;

  [[nodiscard]] uint32_t pclk() const {
    return (&_periph == SPI1) ? getApb2Clock() : getApb1Clock();
  }

  static constexpr uint32_t kErrorFlags =
      SPI_SR_OVR | SPI_SR_MODF | SPI_SR_CRCERR | SPI_SR_FRE;

  static volatile uint8_t &dataRegister8(SPI_TypeDef &periph) {
    return reinterpret_cast<volatile uint8_t &>(periph.DR);
  }

  [[nodiscard]] Status waitFlag(uint32_t flag) const {
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      const uint32_t sr = reg::get(_periph.SR);
      if ((sr & kErrorFlags) != 0U) {
        return Status::BusError;
      }
      if ((sr & flag) != 0U) {
        return Status::Ok;
      }
    }
    return Status::Timeout;
  }

  void clearOverrun() const {
    if (reg::read(_periph.SR, SPI_SR_OVR)) {
      (void) reg::get8(dataRegister8(_periph));
      (void) reg::get(_periph.SR);
    }
  }

  [[nodiscard]] Status waitTx() const {
    const Status st = waitFlag(SPI_SR_TXE);
    if (st != Status::Ok) {
      clearOverrun();
    }
    return st;
  }

  [[nodiscard]] Status waitRx() const {
    const Status st = waitFlag(SPI_SR_RXNE);
    if (st != Status::Ok) {
      clearOverrun();
    }
    return st;
  }

public:
  Spi(SPI_TypeDef &periph, const SpiConfig &cfg) : _periph(periph), _cfg(cfg) {
    (void) configure(cfg);
  }

  [[nodiscard]] Status configure(const SpiConfig &cfg) {
    _cfg = cfg;
    reg::clear(_periph.CR1, SPI_CR1_SPE | SPI_CR1_SSI | SPI_CR1_SSM);
    uint32_t div = 0;
    uint32_t prescaler = 2;
    while (pclk() / prescaler > cfg.clockHz && div < 7U) {
      prescaler <<= 1U;
      ++div;
    }
    uint32_t cr1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI;
    cr1 |= (div & 0x7U) << SPI_CR1_BR_Pos;
    if (cfg.mode == SpiMode::Mode1 || cfg.mode == SpiMode::Mode3) {
      cr1 |= SPI_CR1_CPHA;
    }
    if (cfg.mode == SpiMode::Mode2 || cfg.mode == SpiMode::Mode3) {
      cr1 |= SPI_CR1_CPOL;
    }
    if (cfg.lsbFirst) {
      cr1 |= SPI_CR1_LSBFIRST;
    }
    reg::write(_periph.CR1, cr1);
    reg::write(
        _periph.CR2,
        SPI_CR2_FRXTH | SPI_CR2_DS_0 | SPI_CR2_DS_1 | SPI_CR2_DS_2
    );
    reg::set(_periph.CR1, SPI_CR1_SPE);
    return Status::Ok;
  }

  [[nodiscard]] Status
  transfer(std::span<const uint8_t> tx, std::span<uint8_t> rx) {
    const size_t len = tx.size() < rx.size() ? tx.size() : rx.size();
    for (size_t i = 0; i < len; ++i) {
      Status st = waitTx();
      if (st != Status::Ok) {
        return st;
      }
      reg::write8(dataRegister8(_periph), tx[i]);
      st = waitRx();
      if (st != Status::Ok) {
        return st;
      }
      rx[i] = reg::get8(dataRegister8(_periph));
    }
    return Status::Ok;
  }

  [[nodiscard]] Status write(std::span<const uint8_t> tx) {
    for (size_t i = 0; i < tx.size(); ++i) {
      Status st = waitTx();
      if (st != Status::Ok) {
        return st;
      }
      reg::write8(dataRegister8(_periph), tx[i]);
      st = waitRx();
      if (st != Status::Ok) {
        return st;
      }
      (void) reg::get8(dataRegister8(_periph));
    }
    return Status::Ok;
  }

  [[nodiscard]] Status read(std::span<uint8_t> rx) {
    const uint8_t dummy = 0xFF;
    for (size_t i = 0; i < rx.size(); ++i) {
      Status st = waitTx();
      if (st != Status::Ok) {
        return st;
      }
      reg::write8(dataRegister8(_periph), dummy);
      st = waitRx();
      if (st != Status::Ok) {
        return st;
      }
      rx[i] = reg::get8(dataRegister8(_periph));
    }
    return Status::Ok;
  }

  [[nodiscard]] const SpiConfig &config() const { return _cfg; }
};

static_assert(ISpi<Spi>, "Spi must model driver::ISpi");

}  // namespace stm32g0
}  // namespace driver
