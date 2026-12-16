#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"

import driver.gpio;
import driver.uart;
import driver.reg;
import driver.stm32g0.clock;
import driver.stm32g0.gpio;
import driver.stm32g0.uart;

using driver::DataBits;
using driver::gpio;
using driver::OutputSpeed;
using driver::OutputType;
using driver::Parity;
using driver::PinMode;
using driver::PullMode;
using driver::StopBits;
using driver::uart;
using driver::UartConfig;
using driver::stm32g0::GpioPin;
using driver::stm32g0::Uart;

namespace {

GpioPin g_tx{
    *GPIOA,
    gpio<{
        .pin = 9,
        .mode = PinMode::AlternateFunction,
        .pull = PullMode::None,
        .speed = OutputSpeed::VeryHigh,
        .type = OutputType::PushPull,
        .af = 1,
    }>(),
};
GpioPin g_rx{
    *GPIOA,
    gpio<{
        .pin = 10,
        .mode = PinMode::AlternateFunction,
        .pull = PullMode::None,
        .speed = OutputSpeed::VeryHigh,
        .type = OutputType::PushPull,
        .af = 1,
    }>(),
};

Uart<256, 256> g_console{
    *USART1,
    USART1_IRQn,
    uart<{
        .baudrate = 115200,
        .dataBits = DataBits::Eight,
        .stopBits = StopBits::One,
        .parity = Parity::None,
    }>(),
};

constexpr char kMessage[] = "g0 uart smoke ready\n";

}  // namespace

extern "C" void USART1_IRQHandler() {
  g_console.irqHandler();
}

extern "C" void __initialize_hardware() {
  (void) driver::stm32g0::configureHsi16();
  driver::reg::set(RCC->APBENR2, RCC_APBENR2_USART1EN);
  __DSB();
}

int main() {
  uint8_t message[] = "g0 uart smoke ready\n";
  (void) g_console.write(std::span<const uint8_t>{message, sizeof(kMessage) - 1}
  );

  uint8_t rx[32]{};
  const size_t n = g_console.read(std::span<uint8_t>{rx, sizeof(rx)});
  if (n > 0) {
    (void) g_console.write(std::span<const uint8_t>{rx, n});
  }
  for (;;) {
    __NOP();
  }
}
