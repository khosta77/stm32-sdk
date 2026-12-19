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
using driver::Status;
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

testing::hil::ClockReport
makeReport(const char *source, uint32_t expected, bool switch_ok) {
  return testing::hil::ClockReport{
      .source = source,
      .expected_hz = expected,
      .calculated_hz = SystemCoreClock,
      .measured_hz = 0,
      .hsi_ready = driver::reg::read(RCC->CR, RCC_CR_HSIRDY),
      .hse_ready = false,
      .pll_ready = driver::reg::read(RCC->CR, RCC_CR_PLLRDY),
      .switch_ok = switch_ok,
  };
}

bool emitClock(
    testing::hil::RttEventSink &sink,
    const testing::hil::ClockReport &report,
    char *evidence,
    size_t evidence_cap
) {
  const testing::hil::ClockVerdict verdict =
      testing::hil::evaluateClock(report);
  const size_t n =
      testing::hil::formatClockEvidence(evidence, evidence_cap, report);
  evidence[n] = '\0';
  const bool ok = sink.info(HIL_BUILD_ID, "hil-suite", evidence);
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      verdict.ok ? "PASS" : "FAIL",
      report.source
  );
  if (!verdict.ok) {
    (void) sink.result(HIL_BUILD_ID, "hil-suite", "FAIL", verdict.check_id);
  }
  return ok && verdict.ok;
}

bool runUartHostEcho(testing::hil::RttEventSink &sink) {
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
  const testing::hil::UartOutcome outcome = testing::hil::evaluateUartLoopback(
      std::span<const uint8_t>{pattern, sizeof(pattern)},
      std::span<const uint8_t>{received, got},
      got == 0
  );
  const bool ok = outcome == testing::hil::UartOutcome::Pass;
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      testing::hil::uartOutcomeStatus(outcome),
      "uart-echo"
  );
  if (!ok) {
    (void) sink.info(
        HIL_BUILD_ID,
        "hil-suite",
        testing::hil::uartOutcomeCheckId(outcome)
    );
  }
  return ok;
}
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
  char evidence[192];

  const Status hsi_status = driver::stm32g0::configureHsi16();
  const bool hsi_switched =
      (driver::reg::get(RCC->CFGR) & RCC_CFGR_SWS_Msk) == RCC_CFGR_SWS_HSISYS;
  const testing::hil::ClockReport hsi = makeReport(
      "hsi16",
      driver::stm32g0::HSI_CLOCK_HZ,
      hsi_status == Status::Ok && hsi_switched
  );
  const bool hsi_pass = emitClock(sink, hsi, evidence, sizeof(evidence));

  const Status pll_status = driver::stm32g0::configurePll64FromHsi16();
  const bool pll_switched =
      (driver::reg::get(RCC->CFGR) & RCC_CFGR_SWS_Msk) == RCC_CFGR_SWS_PLLRCLK;
  g_console.reconfigure(kUartConfig);
  const testing::hil::ClockReport pll = makeReport(
      "hsi16-pll64",
      driver::stm32g0::PLL64_CLOCK_HZ,
      pll_status == Status::Ok && pll_switched
  );
  const bool pll_pass = emitClock(sink, pll, evidence, sizeof(evidence));

  const bool uart_pass = runUartHostEcho(sink);
  const bool all_ok = hsi_pass && pll_pass && uart_pass;
  (void) sink.end(HIL_BUILD_ID, "hil-suite", all_ok ? "PASS" : "FAIL");
  for (;;) {
    __NOP();
  }
}
