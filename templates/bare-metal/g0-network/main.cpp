#include <cstddef>
#include <cstdint>
#include "cmsis/stm32g0xx.h"

import driver.types;
import driver.gpio;
import driver.spi;
import driver.w5500;
import driver.reg;
import driver.stm32g0.clock;
import driver.stm32g0.gpio;
import driver.stm32g0.spi;

using driver::gpio;
using driver::OutputSpeed;
using driver::OutputType;
using driver::PinMode;
using driver::PullMode;
using driver::spi;
using driver::SpiDataSize;
using driver::SpiMode;
using driver::W5500;
using driver::stm32g0::GpioPin;
using driver::stm32g0::Spi;

namespace {
GpioPin g_sck{
    *GPIOB,
    gpio<
        {.pin = 13,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::High,
         .type = OutputType::PushPull,
         .af = 0}>()
};
GpioPin g_miso{
    *GPIOB,
    gpio<
        {.pin = 14,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::High,
         .type = OutputType::PushPull,
         .af = 0}>()
};
GpioPin g_mosi{
    *GPIOB,
    gpio<
        {.pin = 15,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::High,
         .type = OutputType::PushPull,
         .af = 0}>()
};
GpioPin g_ethCs{
    *GPIOA,
    gpio<
        {.pin = 12,
         .mode = PinMode::Output,
         .pull = PullMode::PullUp,
         .speed = OutputSpeed::Low,
         .type = OutputType::PushPull}>()
};
GpioPin g_flashCs{
    *GPIOB,
    gpio<
        {.pin = 1,
         .mode = PinMode::Output,
         .pull = PullMode::PullUp,
         .speed = OutputSpeed::Low,
         .type = OutputType::PushPull}>()
};
GpioPin g_sdCs{
    *GPIOB,
    gpio<
        {.pin = 0,
         .mode = PinMode::Output,
         .pull = PullMode::PullUp,
         .speed = OutputSpeed::Low,
         .type = OutputType::PushPull}>()
};
Spi g_spi2{
    *SPI2,
    spi<
        {.clockHz = 8000000,
         .mode = SpiMode::Mode0,
         .lsbFirst = false,
         .dataSize = SpiDataSize::Bits8}>()
};
W5500<Spi, GpioPin> g_eth{
    g_spi2,
    g_ethCs,
    {
        .mac = {0x02, 0, 0, 0, 0, 1},
        .ip = {192, 168, 1, 10},
        .subnet = {255, 255, 255, 0},
        .gateway = {192, 168, 1, 1},
        .busyPollLoops = 100000,
    }
};
}  // namespace

extern "C" void __initialize_hardware() {
  (void) driver::stm32g0::configureHsi16();
  driver::reg::set(RCC->APBENR1, RCC_APBENR1_SPI2EN);
  driver::reg::set(RCC->APBENR2, RCC_APBENR2_SYSCFGEN);
  __DSB();
  g_ethCs.set();
  g_flashCs.set();
  g_sdCs.set();
}

int main() {
  (void) g_eth.version();
  (void) g_eth.init();
  (void) g_eth.phyConfig();
  for (;;) {
    __NOP();
  }
}
