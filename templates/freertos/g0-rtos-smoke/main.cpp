#include "cmsis/stm32g0xx.h"
#include "rtos/rtos.hpp"

import driver.gpio;
import driver.stm32g0.gpio;
import driver.stm32g0.clock;

using driver::gpio;
using driver::OutputSpeed;
using driver::OutputType;
using driver::PinMode;
using driver::PullMode;
using driver::stm32g0::GpioPin;

namespace {

GpioPin g_led{
    *GPIOA,
    gpio<{
        .pin = 5,
        .mode = PinMode::Output,
        .pull = PullMode::None,
        .speed = OutputSpeed::Low,
        .type = OutputType::PushPull,
    }>(),
};

void taskBlink(void *) {
  while (true) {
    g_led.toggle();
    rtos::Task::delay(pdMS_TO_TICKS(500));
  }
}

}  // namespace

extern "C" void __initialize_hardware() {
  (void) driver::stm32g0::configureHsi16();
}

int main() {
  static rtos::Task blink("blink", 128, 1, taskBlink);
  rtos::Task::startScheduler();
  for (;;) {
  }
}
