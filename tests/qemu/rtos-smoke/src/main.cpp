#include <cstddef>
#include <cstdint>
#include "cmsis/stm32f4xx.h"
#include "rtos/rtos.hpp"

import driver.types;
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

extern "C" void __initialize_hardware() {
  SystemCoreClockUpdate();
  driver::reg::set(RCC->AHB1ENR, RCC_AHB1ENR_GPIOAEN);
  driver::reg::set(RCC->APB1ENR, RCC_APB1ENR_USART2EN);
  __DSB();
}

namespace {

GpioPin g_tx{
    *GPIOA,
    gpio<{
        .pin = 2,
        .mode = PinMode::AlternateFunction,
        .pull = PullMode::None,
        .speed = OutputSpeed::VeryHigh,
        .type = OutputType::PushPull,
        .af = 7,
    }>(),
};
GpioPin g_rx{
    *GPIOA,
    gpio<{
        .pin = 3,
        .mode = PinMode::AlternateFunction,
        .pull = PullMode::PullUp,
        .speed = OutputSpeed::VeryHigh,
        .type = OutputType::PushPull,
        .af = 7,
    }>(),
};

Uart<> g_uart{
    *USART2,
    USART2_IRQn,
    uart<{
        .baudrate = 115200,
        .dataBits = DataBits::Eight,
        .stopBits = StopBits::One,
        .parity = Parity::None,
    }>(),
};

void writeStr(const char *s) {
  size_t n = 0;
  while (s[n] != '\0') {
    ++n;
  }
  (void) g_uart.write({reinterpret_cast<const uint8_t *>(s), n});
}

#ifndef RTOS_SMOKE_NO_TASK
void smokeTask(void *) {
  writeStr("RTOS_TASK_RUNNING smoke\r\n");
  uint32_t beat = 0;
  while (true) {
    char line[40];
    const int len = __builtin_snprintf(
        line,
        sizeof(line),
        "RTOS_TASK_HEARTBEAT %lu\r\n",
        static_cast<unsigned long>(beat++)
    );
    if (len > 0) {
      (void) g_uart.write(
          {reinterpret_cast<const uint8_t *>(line), static_cast<size_t>(len)}
      );
    }
    rtos::Task::delay(pdMS_TO_TICKS(250));
  }
}
#endif

}  // namespace

extern "C" void USART2_IRQHandler() {
  g_uart.irqHandler();
}

int main() {
  writeStr("rtos-smoke bootstrap\r\n");
#ifdef RTOS_SMOKE_NO_TASK
  writeStr("rtos-smoke negative: task not started\r\n");
  rtos::Task::startScheduler();
  for (;;) {
  }
#else
  static rtos::Task task("smoke", 384, 2, smokeTask);
  rtos::Task::startScheduler();
  for (;;) {
  }
#endif
}
