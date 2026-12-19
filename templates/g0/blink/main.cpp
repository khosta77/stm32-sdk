#include <cstdint>
#include "cmsis/stm32g0xx.h"

import driver.types;
import driver.gpio;
import driver.stm32g0.gpio;
import driver.stm32g0.clock;

using driver::gpio;
using driver::OutputSpeed;
using driver::OutputType;
using driver::PinMode;
using driver::PullMode;
using driver::Status;
using driver::stm32g0::GpioPin;

namespace {

GpioPin g_led0{
    *GPIOA,
    gpio<{
        .pin = 5,
        .mode = PinMode::Output,
        .pull = PullMode::None,
        .speed = OutputSpeed::Low,
        .type = OutputType::PushPull,
    }>(),
};
GpioPin g_led1{
    *GPIOC,
    gpio<{
        .pin = 7,
        .mode = PinMode::Output,
        .pull = PullMode::None,
        .speed = OutputSpeed::Low,
        .type = OutputType::PushPull,
    }>(),
};
GpioPin g_userButton{
    *GPIOC,
    gpio<{
        .pin = 13,
        .mode = PinMode::Input,
        .pull = PullMode::PullUp,
        .speed = OutputSpeed::None,
        .type = OutputType::None,
    }>(),
};

}  // namespace

extern "C" void __initialize_hardware() {
  (void) driver::stm32g0::configureHsi16();
}

int main() {
  for (;;) {
    g_led0.set();
    g_led1.reset();
    while (g_userButton.read() == Status::None) {
      __NOP();
    }
    g_led0.reset();
    g_led1.set();
  }
}
