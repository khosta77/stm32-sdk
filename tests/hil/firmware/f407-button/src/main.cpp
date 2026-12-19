#include <cstddef>
#include <cstdint>
#include "cmsis/stm32f4xx.h"
#include "rtos/rtos.hpp"
#include "testing/hil_rtt.hpp"

import driver.types;
import driver.gpio;
import driver.exti;
import driver.reg;
import driver.stm32f4.gpio;
import driver.stm32f4.exti;

using driver::exti;
using driver::ExtiPort;
using driver::ExtiTrigger;
using driver::gpio;
using driver::OutputSpeed;
using driver::OutputType;
using driver::PinMode;
using driver::PullMode;
using driver::Status;
using driver::stm32f4::ExtiLine;
using driver::stm32f4::GpioPin;

namespace {

constexpr uint32_t kDebounceMs = 20;
constexpr uint32_t kHeartbeatPeriodMs = 1000;

GpioPin g_button{
    *GPIOA,
    gpio<{
        .pin = 0,
        .mode = PinMode::Input,
        .pull = PullMode::None,
        .speed = OutputSpeed::None,
        .type = OutputType::None,
    }>(),
};
GpioPin g_pressLed{
    *GPIOD,
    gpio<{
        .pin = 12,
        .mode = PinMode::Output,
        .pull = PullMode::None,
        .speed = OutputSpeed::Low,
        .type = OutputType::PushPull,
    }>(),
};
GpioPin g_heartbeatLed{
    *GPIOD,
    gpio<{
        .pin = 13,
        .mode = PinMode::Output,
        .pull = PullMode::None,
        .speed = OutputSpeed::Low,
        .type = OutputType::PushPull,
    }>(),
};

struct ButtonService {
  rtos::Queue<uint32_t, 8> edges;
  ExtiLine line;

  ButtonService()
      : line(ExtiLine::bind<&ButtonService::onIsr>(
            exti<{
                .line = 0,
                .port = ExtiPort::A,
                .trigger = ExtiTrigger::Rising,
                .priority = 6,
            }>(),
            *this
        )) {}

  void onIsr() {
    BaseType_t woken = pdFALSE;
    (void) edges.sendFromISR(1U, &woken);
    portYIELD_FROM_ISR(woken);
  }
};

ButtonService g_buttonService;
rtos::Mutex g_rttMutex;
testing::hil::RttEventSink g_sink{_SEGGER_RTT};

void emitInfo(const char *message) {
  rtos::LockGuard guard{g_rttMutex};
  (void) g_sink.info(HIL_BUILD_ID, "hil-button", message);
}

void makeMessage(char *buf, size_t cap, const char *kind, uint32_t count) {
  const int len = __builtin_snprintf(
      buf,
      cap,
      "EVENT %s count=%lu",
      kind,
      static_cast<unsigned long>(count)
  );
  if (len > 0 && static_cast<size_t>(len) < cap) {
    buf[len] = '\0';
  }
}

void buttonTaskEntry(void *) {
  uint32_t pressCount = 0;
  bool debouncePending = false;
  TickType_t lastEdge = 0;
  for (;;) {
    const TickType_t wait =
        debouncePending ? pdMS_TO_TICKS(kDebounceMs) : pdMS_TO_TICKS(250);
    uint32_t edge = 0;
    if (g_buttonService.edges.receive(edge, wait)) {
      lastEdge = xTaskGetTickCount();
      debouncePending = true;
      continue;
    }
    if (debouncePending &&
        (xTaskGetTickCount() - lastEdge) >= pdMS_TO_TICKS(kDebounceMs)) {
      debouncePending = false;
      if (g_button.read() == Status::Ok) {
        ++pressCount;
        g_pressLed.toggle();
        char message[64];
        makeMessage(message, sizeof(message), "BUTTON_PRESS", pressCount);
        emitInfo(message);
      }
    }
  }
}

void heartbeatTaskEntry(void *) {
  uint32_t heartbeat = 0;
  for (;;) {
    g_heartbeatLed.toggle();
    char message[48];
    makeMessage(message, sizeof(message), "HEARTBEAT", heartbeat);
    emitInfo(message);
    ++heartbeat;
    rtos::Task::delay(pdMS_TO_TICKS(kHeartbeatPeriodMs));
  }
}

}  // namespace

extern "C" void EXTI0_IRQHandler() {
  g_buttonService.line.irqHandler();
}

extern "C" void __initialize_hardware() {
  SystemCoreClockUpdate();
  driver::reg::set(RCC->AHB1ENR, RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIODEN);
  driver::reg::set(RCC->APB2ENR, RCC_APB2ENR_SYSCFGEN);
  __DSB();
}

int main() {
  (void) g_sink.begin(HIL_BUILD_ID, "hil-button");
  static rtos::Task buttonTask("button", 384, 2, buttonTaskEntry);
  static rtos::Task heartbeatTask("heartbeat", 256, 1, heartbeatTaskEntry);
  rtos::Task::startScheduler();
  for (;;) {
  }
}
