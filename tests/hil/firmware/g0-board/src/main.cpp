#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"
#include "testing/hil_clock.hpp"
#include "testing/hil_rtt.hpp"
#include "testing/hil_uart_check.hpp"

import driver.types;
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
constexpr UartConfig kUartConfig{
    .baudrate = 115200,
    .dataBits = DataBits::Eight,
    .stopBits = StopBits::One,
    .parity = Parity::None,
};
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
Uart<256, 256> g_console{*USART1, USART1_IRQn, kUartConfig};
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
  testing::hil::RttEventSink sink{_SEGGER_RTT};
  (void) sink.begin(HIL_BUILD_ID, "hil-suite");
  const testing::hil::ClockReport report{
      .source = "hsi16",
      .expected_hz = 16000000U,
      .calculated_hz = SystemCoreClock,
      .measured_hz = 0,
      .hsi_ready = driver::reg::read(RCC->CR, RCC_CR_HSIRDY),
      .hse_ready = false,
      .pll_ready = false,
      .switch_ok = true,
  };
  const auto verdict = testing::hil::evaluateClock(report);
  char evidence[192];
  const size_t n =
      testing::hil::formatClockEvidence(evidence, sizeof(evidence), report);
  evidence[n] = '\0';
  (void) sink.info(HIL_BUILD_ID, "hil-suite", evidence);
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      verdict.ok ? "PASS" : "FAIL",
      "clock-hsi16"
  );
  uint8_t pattern[16];
  for (size_t i = 0; i < sizeof(pattern); ++i) {
    pattern[i] = static_cast<uint8_t>(0x41U + i * 3U);
  }
  (void) g_console.write(std::span<const uint8_t>{pattern, sizeof(pattern)});
  uint8_t received[16]{};
  size_t got = 0;
  for (uint32_t attempt = 0; attempt < 4 && got < sizeof(received); ++attempt) {
    got += g_console.read(
        std::span<uint8_t>{received + got, sizeof(received) - got}
    );
  }
  const auto outcome = testing::hil::evaluateUartLoopback(
      std::span<const uint8_t>{pattern, sizeof(pattern)},
      std::span<const uint8_t>{received, got},
      got == 0
  );
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      testing::hil::uartOutcomeStatus(outcome),
      testing::hil::uartOutcomeCheckId(outcome)
  );
  const bool all_ok = verdict.ok && outcome == testing::hil::UartOutcome::Pass;
  (void) sink.end(HIL_BUILD_ID, "hil-suite", all_ok ? "PASS" : "FAIL");
  for (;;) {
    __NOP();
  }
}
