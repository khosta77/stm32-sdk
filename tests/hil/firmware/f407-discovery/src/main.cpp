#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32f4xx.h"
#include "testing/crc_checks.hpp"
#include "testing/hil_clock.hpp"
#include "testing/hil_rtt.hpp"
#include "testing/hil_uart_check.hpp"

import driver.types;
import driver.crc;
import driver.gpio;
import driver.soft_crc;
import driver.uart;
import driver.reg;
import driver.stm32f4.clock;
import driver.stm32f4.crc;
import driver.stm32f4.gpio;
import driver.stm32f4.uart;

using driver::DataBits;
using driver::gpio;
using driver::OutputSpeed;
using driver::OutputType;
using driver::Parity;
using driver::PinMode;
using driver::PullMode;
using driver::SoftCrc;
using driver::StopBits;
using driver::uart;
using driver::UartConfig;
using driver::stm32f4::Crc;
using driver::stm32f4::GpioPin;
using driver::stm32f4::Uart;

namespace {

constexpr UartConfig kUartConfig{
    .baudrate = 115200,
    .dataBits = DataBits::Eight,
    .stopBits = StopBits::One,
    .parity = Parity::None,
};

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

Uart<256, 256> g_uart{*USART2, USART2_IRQn, kUartConfig};
SoftCrc g_softwareCrc;
Crc g_hardwareCrc{*CRC};

bool configureHsi16() {
  driver::reg::modify(RCC->CFGR, RCC_CFGR_SW, 0U);
  for (uint32_t i = 0, n = driver::stm32f4::getTimeoutLoops(); i < n; ++i) {
    if ((driver::reg::get(RCC->CFGR) & RCC_CFGR_SWS) == 0U) {
      SystemCoreClockUpdate();
      return true;
    }
  }
  return false;
}

bool configurePll168FromHse() {
  driver::reg::set(RCC->CR, RCC_CR_HSEON);
  for (uint32_t i = 0, n = driver::stm32f4::getTimeoutLoops(); i < n; ++i) {
    if (driver::reg::read(RCC->CR, RCC_CR_HSERDY)) {
      break;
    }
    if (i + 1U == n) {
      return false;
    }
  }
  driver::reg::modify(RCC->CFGR, RCC_CFGR_HPRE, 0U);
  driver::reg::modify(RCC->CFGR, RCC_CFGR_PPRE1, RCC_CFGR_PPRE1_DIV4);
  driver::reg::modify(RCC->CFGR, RCC_CFGR_PPRE2, RCC_CFGR_PPRE2_DIV2);
  driver::reg::write(
      RCC->PLLCFGR,
      (8U << RCC_PLLCFGR_PLLM_Pos) | (336U << RCC_PLLCFGR_PLLN_Pos) |
          (0U << RCC_PLLCFGR_PLLP_Pos) | (7U << RCC_PLLCFGR_PLLQ_Pos) |
          RCC_PLLCFGR_PLLSRC_HSE
  );
  driver::reg::set(RCC->CR, RCC_CR_PLLON);
  for (uint32_t i = 0, n = driver::stm32f4::getTimeoutLoops(); i < n; ++i) {
    if (driver::reg::read(RCC->CR, RCC_CR_PLLRDY)) {
      break;
    }
    if (i + 1U == n) {
      return false;
    }
  }
  driver::reg::modify(FLASH->ACR, FLASH_ACR_LATENCY_Msk, FLASH_ACR_LATENCY_5WS);
  driver::reg::modify(RCC->CFGR, RCC_CFGR_SW, RCC_CFGR_SW_PLL);
  for (uint32_t i = 0, n = driver::stm32f4::getTimeoutLoops(); i < n; ++i) {
    if ((driver::reg::get(RCC->CFGR) & RCC_CFGR_SWS) == RCC_CFGR_SWS_PLL) {
      SystemCoreClockUpdate();
      return true;
    }
  }
  return false;
}

testing::hil::ClockReport
makeReport(const char *source, uint32_t expected, bool switch_ok) {
  return testing::hil::ClockReport{
      .source = source,
      .expected_hz = expected,
      .calculated_hz = SystemCoreClock,
      .measured_hz = 0,
      .hsi_ready = driver::reg::read(RCC->CR, RCC_CR_HSIRDY),
      .hse_ready = driver::reg::read(RCC->CR, RCC_CR_HSERDY),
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
  const char *check_id = report.source;
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      verdict.ok ? "PASS" : "FAIL",
      check_id
  );
  char status[16];
  __builtin_snprintf(
      status,
      sizeof(status),
      "%s-%s",
      report.source,
      verdict.ok ? "ok" : "fail"
  );
  (void) sink
      .result(HIL_BUILD_ID, "hil-suite", verdict.ok ? "PASS" : "FAIL", status);
  return ok && verdict.ok;
}

bool runCrcChecks(testing::hil::RttEventSink &sink) {
  const bool check_ok =
      testing::crc_checks::matchesStandardCheckValue(g_hardwareCrc);
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      check_ok ? "PASS" : "FAIL",
      "crc-check-value"
  );
  const bool software_ok = testing::crc_checks::matchesSoftwareOnLengths(
      g_hardwareCrc,
      g_softwareCrc
  );
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      software_ok ? "PASS" : "FAIL",
      "crc-software-match"
  );
  const bool chunks_ok = testing::crc_checks::streamsInChunks(g_hardwareCrc);
  (void) sink.result(
      HIL_BUILD_ID,
      "hil-suite",
      chunks_ok ? "PASS" : "FAIL",
      "crc-stream-chunks"
  );
  return check_ok && software_ok && chunks_ok;
}

bool runUartLoopback(testing::hil::RttEventSink &sink) {
  uint8_t pattern[16];
  for (size_t i = 0; i < sizeof(pattern); ++i) {
    pattern[i] = static_cast<uint8_t>(0x31U + i * 5U);
  }
  (void) g_uart.write(std::span<const uint8_t>{pattern, sizeof(pattern)});
  uint8_t received[16]{};
  size_t got = 0;
  while (got < sizeof(received)) {
    const size_t count = g_uart.read(std::span{received}.subspan(got));
    if (count == 0) {
      break;
    }
    got += count;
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

extern "C" void USART2_IRQHandler() {
  g_uart.irqHandler();
}

extern "C" void __initialize_hardware() {
  driver::reg::set(RCC->AHB1ENR, RCC_AHB1ENR_GPIOAEN);
  driver::reg::set(RCC->APB1ENR, RCC_APB1ENR_USART2EN);
  __DSB();
  SystemCoreClockUpdate();
}

int main() {
  testing::hil::RttEventSink sink{_SEGGER_RTT};
  (void) sink.begin(HIL_BUILD_ID, "hil-suite");

  const bool hsi_ok = configureHsi16();
  g_uart.reconfigure(kUartConfig);
  const testing::hil::ClockReport hsi = makeReport("hsi16", 16000000U, hsi_ok);
  char evidence[192];
  const bool hsi_pass = emitClock(sink, hsi, evidence, sizeof(evidence));

  const bool pll_ok = configurePll168FromHse();
  g_uart.reconfigure(kUartConfig);
  const testing::hil::ClockReport pll =
      makeReport("hse-pll168", 168000000U, pll_ok);
  const bool pll_pass = emitClock(sink, pll, evidence, sizeof(evidence));

  const bool crc_pass = runCrcChecks(sink);
  const bool uart_pass = runUartLoopback(sink);
  const bool all_ok = hsi_pass && pll_pass && crc_pass && uart_pass;
  (void) sink.end(HIL_BUILD_ID, "hil-suite", all_ok ? "PASS" : "FAIL");
  for (;;) {
    __NOP();
  }
}
