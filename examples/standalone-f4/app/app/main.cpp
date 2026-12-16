#include <cstdint>
#include <span>
#include "cmsis/stm32f4xx.h"

import driver.gpio;
import driver.uart;
import driver.reg;
import driver.stm32f4.gpio;
import driver.stm32f4.uart;

using driver::DataBits;
using driver::gpio;
using driver::OutputSpeed;
using driver::OutputType;
using driver::Parity;
using driver::PinMode;
using driver::PullMode;
using driver::StopBits;
using driver::uart;
using driver::stm32f4::GpioPin;
using driver::stm32f4::Uart;

namespace {
GpioPin g_tx{
    *GPIOA,
    gpio<
        {.pin = 2,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::VeryHigh,
         .type = OutputType::PushPull,
         .af = 7}>()
};
GpioPin g_rx{
    *GPIOA,
    gpio<
        {.pin = 3,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::VeryHigh,
         .type = OutputType::PushPull,
         .af = 7}>()
};
Uart<256, 256> g_console{
    *USART2,
    USART2_IRQn,
    uart<
        {.baudrate = 115200,
         .dataBits = DataBits::Eight,
         .stopBits = StopBits::One,
         .parity = Parity::None}>()
};
}  // namespace

extern "C" void USART2_IRQHandler() {
  g_console.irqHandler();
}

extern "C" void __initialize_hardware() {
  driver::reg::set(RCC->AHB1ENR, RCC_AHB1ENR_GPIOAEN);
  driver::reg::set(RCC->APB1ENR, RCC_APB1ENR_USART2EN);
  __DSB();
  SystemCoreClockUpdate();
}

int main() {
  const char msg[] = "standalone ready\r\n";
  (void) g_console.write(std::span<const uint8_t>{
      reinterpret_cast<const uint8_t *>(msg),
      sizeof(msg) - 1
  });
  for (;;) {
    __NOP();
  }
}
