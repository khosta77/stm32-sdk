module;
#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"
#ifdef STM32_USE_FREERTOS
#include "FreeRTOS.h"
#include "semphr.h"
#endif
export module driver.stm32g0.uart;

import driver.types;
import driver.uart;
import driver.reg;
import driver.circular_buffer;
import driver.stm32g0.clock;

namespace driver::stm32g0::detail {

void dsb() {
  __DSB();
}

void nvicSetPriority(IRQn_Type irq, uint32_t prio) {
  NVIC_SetPriority(irq, prio);
}

void nvicEnableIRQ(IRQn_Type irq) {
  NVIC_EnableIRQ(irq);
}

void nvicDisableIRQ(IRQn_Type irq) {
  NVIC_DisableIRQ(irq);
}

}  // namespace driver::stm32g0::detail

export namespace driver {
namespace stm32g0 {

enum class UartMode : uint8_t {
  Interrupt,
  Dma,
};

template <
    size_t RxBufSize = 256,
    size_t TxBufSize = 256,
    UartMode Mode = UartMode::Interrupt>
class Uart {
  static_assert(
      (RxBufSize & (RxBufSize - 1)) == 0,
      "RxBufSize must be power of 2"
  );
  static_assert(
      (TxBufSize & (TxBufSize - 1)) == 0,
      "TxBufSize must be power of 2"
  );
  static_assert(RxBufSize >= 16, "RxBufSize too small");
  static_assert(TxBufSize >= 16, "TxBufSize too small");
  static_assert(
      Mode == UartMode::Interrupt,
      "STM32G0 UART driver supports interrupt mode only (no DMA port yet)"
  );

  USART_TypeDef &_periph;
  IRQn_Type const _irqn;
  CircularBuffer<uint8_t, RxBufSize> _rxBuf;
  CircularBuffer<uint8_t, TxBufSize> _txBuf;

#ifdef STM32_USE_FREERTOS
  SemaphoreHandle_t _rxSem = nullptr;
  SemaphoreHandle_t _txSem = nullptr;
  SemaphoreHandle_t _mutex = nullptr;
#endif

public:
  Uart(USART_TypeDef &periph, IRQn_Type irqn, const UartConfig &cfg)
      : _periph(periph), _irqn(irqn) {
    const uint32_t pclk =
        (&_periph == USART1) ? getApb2Clock() : getApb1Clock();
    reg::write(_periph.CR1, 0);
    reg::write(_periph.CR2, 0);
    reg::write(_periph.CR3, 0);
    reg::write(_periph.BRR, (pclk + cfg.baudrate / 2U) / cfg.baudrate);

    uint32_t cr1 =
        USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE;
    if (cfg.dataBits == DataBits::Nine) {
      cr1 |= USART_CR1_M;
    }
    if (cfg.parity == Parity::Even) {
      cr1 |= USART_CR1_PCE;
    } else if (cfg.parity == Parity::Odd) {
      cr1 |= USART_CR1_PCE | USART_CR1_PS;
    }
    if (cfg.stopBits == StopBits::Two) {
      reg::modify(_periph.CR2, USART_CR2_STOP_Msk, USART_CR2_STOP_1);
    }
    reg::write(_periph.CR1, cr1);
    detail::nvicSetPriority(_irqn, 2);
    detail::nvicEnableIRQ(_irqn);
#ifdef STM32_USE_FREERTOS
    _rxSem = xSemaphoreCreateBinary();
    _txSem = xSemaphoreCreateBinary();
    _mutex = xSemaphoreCreateMutex();
    configASSERT(_rxSem);
    configASSERT(_txSem);
    configASSERT(_mutex);
    xSemaphoreGive(_txSem);
#endif
  }

  ~Uart() {
    detail::nvicDisableIRQ(_irqn);
    reg::write(_periph.CR1, 0);
#ifdef STM32_USE_FREERTOS
    if (_rxSem != nullptr) {
      vSemaphoreDelete(_rxSem);
    }
    if (_txSem != nullptr) {
      vSemaphoreDelete(_txSem);
    }
    if (_mutex != nullptr) {
      vSemaphoreDelete(_mutex);
    }
#endif
  }

  Uart(const Uart &) = delete;
  Uart &operator=(const Uart &) = delete;

  void reconfigure(const UartConfig &cfg) {
    const uint32_t pclk =
        (&_periph == USART1) ? getApb2Clock() : getApb1Clock();
    reg::clear(_periph.CR1, USART_CR1_UE);
    reg::write(_periph.BRR, (pclk + cfg.baudrate / 2U) / cfg.baudrate);
    reg::set(_periph.CR1, USART_CR1_UE);
  }

  [[nodiscard]] size_t write(std::span<const uint8_t> data) {
#ifdef STM32_USE_FREERTOS
    xSemaphoreTake(_mutex, portMAX_DELAY);
#endif
    size_t sent = 0;
    while (sent < data.size()) {
      if (_txBuf.push(data[sent]) == Status::Ok) {
        reg::set(_periph.CR1, USART_CR1_TXEIE_TXFNFIE);
        ++sent;
      } else {
        reg::set(_periph.CR1, USART_CR1_TXEIE_TXFNFIE);
#ifdef STM32_USE_FREERTOS
        xSemaphoreTake(_txSem, portMAX_DELAY);
#else
        uint32_t guard = getTimeoutLoops();
        while (_txBuf.full() && guard > 0) {
          --guard;
        }
        if (_txBuf.full()) {
          break;
        }
#endif
      }
    }
#ifdef STM32_USE_FREERTOS
    xSemaphoreGive(_mutex);
#endif
    return sent;
  }

  [[nodiscard]] size_t read(std::span<uint8_t> data) {
    size_t received = 0;
    while (received < data.size()) {
      uint8_t byte = 0;
      if (_rxBuf.pop(byte) == Status::Ok) {
        data[received++] = byte;
      } else {
#ifdef STM32_USE_FREERTOS
        if (xSemaphoreTake(_rxSem, portMAX_DELAY) != pdTRUE) {
          break;
        }
#else
        if (received > 0) {
          break;
        }
        uint32_t guard = getTimeoutLoops();
        while (_rxBuf.empty() && guard > 0) {
          --guard;
        }
        if (_rxBuf.empty()) {
          break;
        }
#endif
      }
    }
    return received;
  }

  [[nodiscard]] size_t writeNonBlocking(std::span<const uint8_t> data) {
    const size_t written = _txBuf.write(data.data(), data.size());
    if (written > 0) {
      reg::set(_periph.CR1, USART_CR1_TXEIE_TXFNFIE);
    }
    return written;
  }

  [[nodiscard]] size_t readNonBlocking(std::span<uint8_t> data) {
    return _rxBuf.read(data.data(), data.size());
  }

  [[nodiscard]] size_t rxAvailable() const { return _rxBuf.size(); }

  [[nodiscard]] size_t txFree() const { return _txBuf.free_space(); }

  void irqHandler() {
    const uint32_t isr = reg::get(_periph.ISR);
#ifdef STM32_USE_FREERTOS
    BaseType_t woken = pdFALSE;
#endif
    if (isr & USART_ISR_RXNE_RXFNE) {
      const uint8_t byte = static_cast<uint8_t>(reg::get(_periph.RDR));
      (void) _rxBuf.push(byte);
#ifdef STM32_USE_FREERTOS
      BaseType_t w = pdFALSE;
      if (_rxSem != nullptr) {
        xSemaphoreGiveFromISR(_rxSem, &w);
      }
      woken |= w;
#endif
    }
    if (isr & USART_ISR_TXE_TXFNF) {
      uint8_t byte = 0;
      if (_txBuf.pop(byte) == Status::Ok) {
        reg::write(_periph.TDR, byte);
      } else {
        reg::clear(_periph.CR1, USART_CR1_TXEIE_TXFNFIE);
#ifdef STM32_USE_FREERTOS
        BaseType_t w = pdFALSE;
        if (_txSem != nullptr) {
          xSemaphoreGiveFromISR(_txSem, &w);
        }
        woken |= w;
#endif
      }
    }
    if (isr & (USART_ISR_ORE | USART_ISR_NE | USART_ISR_FE | USART_ISR_PE)) {
      reg::write(
          _periph.ICR,
          USART_ICR_ORECF | USART_ICR_NECF | USART_ICR_FECF | USART_ICR_PECF
      );
    }
#ifdef STM32_USE_FREERTOS
    portYIELD_FROM_ISR(woken);
#endif
  }
};

static_assert(IUart<Uart<>>, "Uart must model driver::IUart");

}  // namespace stm32g0
}  // namespace driver
