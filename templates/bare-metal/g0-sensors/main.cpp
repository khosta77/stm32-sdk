#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"

import driver.types;
import driver.gpio;
import driver.i2c;
import driver.spi;
import driver.reg;
import driver.stm32g0.clock;
import driver.stm32g0.gpio;
import driver.stm32g0.i2c;
import driver.stm32g0.spi;
import sensor.tmp100;
import sensor.w25q32;

using driver::gpio;
using driver::i2c;
using driver::I2cConfig;
using driver::OutputSpeed;
using driver::OutputType;
using driver::PinMode;
using driver::PullMode;
using driver::spi;
using driver::SpiConfig;
using driver::SpiDataSize;
using driver::SpiMode;
using driver::Status;
using driver::stm32g0::GpioPin;
using driver::stm32g0::I2c;
using driver::stm32g0::Spi;

namespace {
GpioPin g_scl{
    *GPIOB,
    gpio<
        {.pin = 8,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::Low,
         .type = OutputType::OpenDrain,
         .af = 6}>()
};
GpioPin g_sda{
    *GPIOB,
    gpio<
        {.pin = 9,
         .mode = PinMode::AlternateFunction,
         .pull = PullMode::None,
         .speed = OutputSpeed::Low,
         .type = OutputType::OpenDrain,
         .af = 6}>()
};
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
GpioPin g_sdCs{
    *GPIOB,
    gpio<
        {.pin = 0,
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

I2c g_i2c1{*I2C1, i2c<{.clockSpeed = 100000, .fastMode = false}>()};
Spi g_spi2{
    *SPI2,
    spi<
        {.clockHz = 1000000,
         .mode = SpiMode::Mode0,
         .lsbFirst = false,
         .dataSize = SpiDataSize::Bits8}>()
};
sensor::Tmp100 g_tmp{g_i2c1, {0x4E, 12}};
sensor::W25q32 g_flash{
    g_spi2,
    g_flashCs,
    {sensor::W25q32Spec::JEDEC_W25Q32JV, 100000}
};
}  // namespace

extern "C" void __initialize_hardware() {
  (void) driver::stm32g0::configureHsi16();
  driver::reg::set(RCC->APBENR1, RCC_APBENR1_I2C1EN | RCC_APBENR1_SPI2EN);
  __DSB();
  g_ethCs.set();
  g_sdCs.set();
  g_flashCs.set();
}

int main() {
  (void) g_tmp.init();
  (void) g_tmp.read();
  (void) g_flash.init();
  uint8_t page[16]{};
  (void
  ) g_flash.writePage(0x000000U, std::span<const uint8_t>{page, sizeof(page)});
  uint8_t readback[16]{};
  (void
  ) g_flash.read(0x000000U, std::span<uint8_t>{readback, sizeof(readback)});
  for (;;) {
    __NOP();
  }
}
