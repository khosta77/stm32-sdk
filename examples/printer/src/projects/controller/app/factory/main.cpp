#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"
#include "uart_protocol.hpp"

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
using driver::stm32g0::GpioPin;
using driver::stm32g0::Uart;

namespace {
GpioPin g_tx{
    *GPIOA,
    gpio<
        {.pin = 9,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::VeryHigh,
         .type = OutputType::PushPull,
         .af = 1}>()
};
GpioPin g_rx{
    *GPIOA,
    gpio<
        {.pin = 10,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::VeryHigh,
         .type = OutputType::PushPull,
         .af = 1}>()
};
Uart<256, 256> g_console{
    *USART1,
    USART1_IRQn,
    uart<
        {.baudrate = 115200,
         .dataBits = DataBits::Eight,
         .stopBits = StopBits::One,
         .parity = Parity::None}>()
};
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
  char out[64];
  size_t out_len = 0;
  const bool ok =
      uart_protocol::parseCommand("G0 SELF", 7, out, sizeof(out), out_len);
  const char verdict_ok[] = "FACTORY SELF-TEST PASS\r\n";
  const char verdict_fail[] = "FACTORY SELF-TEST FAIL\r\n";
  const char *verdict = ok ? verdict_ok : verdict_fail;
  const size_t verdict_len =
      ok ? sizeof(verdict_ok) - 1 : sizeof(verdict_fail) - 1;
  (void) g_console.write(std::span<const uint8_t>{
      reinterpret_cast<const uint8_t *>(verdict),
      verdict_len
  });
  (void) g_console.write(
      std::span<const uint8_t>{reinterpret_cast<const uint8_t *>(out), out_len}
  );
  for (;;) {
    __NOP();
  }
}
