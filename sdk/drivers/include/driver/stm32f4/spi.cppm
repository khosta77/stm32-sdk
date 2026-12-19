module;
#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32f4xx.h"
#ifdef STM32_USE_FREERTOS
#include "FreeRTOS.h"
#include "semphr.h"
#endif
export module driver.stm32f4.spi;

import driver.types;
import driver.spi;
import driver.reg;
import driver.stm32f4.clock;

export namespace driver {
namespace stm32f4 {

// SPI DMA stream IDs are reserved in driver.stm32f4.dma (dmaMap::spi1_tx etc.).
// Async transfer via DMA will land in a follow-up PR.

class Spi {
private:
  SPI_TypeDef &_periph;
  SpiConfig _cfg;

#ifdef STM32_USE_FREERTOS
  SemaphoreHandle_t _mutex = nullptr;
#endif

  bool waitTxe() const {
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (reg::read(_periph.SR, SPI_SR_TXE)) {
        return true;
      }
    }
    return false;
  }

  bool waitRxne() const {
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (reg::read(_periph.SR, SPI_SR_RXNE)) {
        return true;
      }
    }
    return false;
  }

  bool waitNotBusy() const {
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (!reg::read(_periph.SR, SPI_SR_BSY)) {
        return true;
      }
    }
    return false;
  }

  void lockBus() {
#ifdef STM32_USE_FREERTOS
    xSemaphoreTake(_mutex, portMAX_DELAY);
#endif
  }

  void unlockBus() {
#ifdef STM32_USE_FREERTOS
    xSemaphoreGive(_mutex);
#endif
  }

public:
  Spi(SPI_TypeDef &periph, const SpiConfig &cfg) : _periph(periph), _cfg(cfg) {
#ifdef STM32_USE_FREERTOS
    _mutex = xSemaphoreCreateMutex();
    configASSERT(_mutex);
#endif
    (void) configure(cfg);
  }

  ~Spi() {
    waitNotBusy();
    reg::write(_periph.CR1, 0);

#ifdef STM32_USE_FREERTOS
    if (_mutex) {
      vSemaphoreDelete(_mutex);
    }
#endif
  }

  Spi(const Spi &) = delete;
  Spi &operator=(const Spi &) = delete;

  [[nodiscard]] Status configure(const SpiConfig &cfg) {
    _cfg = cfg;
    (void) waitNotBusy();
    reg::clear(_periph.CR1, SPI_CR1_SPE);
    reg::write(_periph.CR1, 0);

    uint32_t cr1 = SPI_CR1_MSTR | SPI_CR1_SSI | SPI_CR1_SSM;
    uint32_t pclk = 0;
    if (&_periph == SPI2 || &_periph == SPI3) {
      pclk = getApb1Clock();
    } else {
      pclk = getApb2Clock();
    }
    const uint32_t div = pclk / cfg.clockHz;
    uint32_t br = 0;
    while ((1U << (br + 1)) < div && br < 7) {
      ++br;
    }
    cr1 |= (br << SPI_CR1_BR_Pos);

    const uint8_t mode = static_cast<uint8_t>(cfg.mode);
    if ((mode & 0x01) != 0U) {
      cr1 |= SPI_CR1_CPHA;
    }
    if ((mode & 0x02) != 0U) {
      cr1 |= SPI_CR1_CPOL;
    }
    if (cfg.lsbFirst) {
      cr1 |= SPI_CR1_LSBFIRST;
    }
    reg::write(_periph.CR1, cr1);
    reg::set(_periph.CR1, SPI_CR1_SPE);
    return Status::Ok;
  }

  [[nodiscard]] const SpiConfig &config() const { return _cfg; }

  [[nodiscard]] Status
  transfer(std::span<const uint8_t> txData, std::span<uint8_t> rxData) {
    lockBus();

    Status result = Status::Ok;
    for (size_t i = 0, I = txData.size(); i < I; ++i) {
      if (!waitTxe()) {
        result = Status::Timeout;
        break;
      }
      reg::write(_periph.DR, txData[i]);
      if (!waitRxne()) {
        result = Status::Timeout;
        break;
      }
      uint8_t rx = static_cast<uint8_t>(reg::get(_periph.DR));
      if (i < rxData.size()) {
        rxData[i] = rx;
      }
    }
    waitNotBusy();

    unlockBus();
    return result;
  }

  [[nodiscard]] Status write(std::span<const uint8_t> data) {
    lockBus();

    Status result = Status::Ok;
    for (size_t i = 0, I = data.size(); i < I; ++i) {
      if (!waitTxe()) {
        result = Status::Timeout;
        break;
      }
      reg::write(_periph.DR, data[i]);
      if (!waitRxne()) {
        result = Status::Timeout;
        break;
      }
      (void) static_cast<uint8_t>(reg::get(_periph.DR));
    }
    waitNotBusy();

    unlockBus();
    return result;
  }

  [[nodiscard]] Status read(std::span<uint8_t> data) {
    lockBus();

    Status result = Status::Ok;
    for (size_t i = 0, I = data.size(); i < I; ++i) {
      if (!waitTxe()) {
        result = Status::Timeout;
        break;
      }
      reg::write(_periph.DR, 0xFF);
      if (!waitRxne()) {
        result = Status::Timeout;
        break;
      }
      data[i] = static_cast<uint8_t>(reg::get(_periph.DR));
    }
    waitNotBusy();

    unlockBus();
    return result;
  }
};

static_assert(ISpi<Spi>, "Spi must model driver::ISpi");

}  // namespace stm32f4
}  // namespace driver
