#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "testing/hil_uart_check.hpp"
#include "testing/unit_test.hpp"

import testing.mock;

using testing::hil::evaluateUartLoopback;
using testing::hil::UartOutcome;
using testing::hil::uartOutcomeCheckId;
using testing::hil::uartOutcomeStatus;

namespace {
uint8_t g_rx[16];
}  // namespace

TEST(hil_uart_loopback_pass) {
  testing::MockUart uart;
  const uint8_t pattern[8] = {0x31, 0x36, 0x3B, 0x40, 0x45, 0x4A, 0x4F, 0x54};
  EXPECT_EQ(uart.write({pattern, 8}), static_cast<size_t>(8));
  uart.loadRx(uart.transmitted());
  const size_t n = uart.read({g_rx, sizeof(g_rx)});
  EXPECT_EQ(n, static_cast<size_t>(8));
  UartOutcome outcome = evaluateUartLoopback({pattern, 8}, {g_rx, n}, false);
  EXPECT_EQ(outcome == UartOutcome::Pass, true);
  EXPECT_EQ(std::strcmp(uartOutcomeCheckId(outcome), "uart-echo"), 0);
  EXPECT_EQ(std::strcmp(uartOutcomeStatus(outcome), "PASS"), 0);
}

TEST(hil_uart_loopback_corrupted_and_timeout) {
  const uint8_t pattern[4] = {1, 2, 3, 4};
  const uint8_t corrupted[4] = {1, 2, 9, 4};
  EXPECT_EQ(
      evaluateUartLoopback({pattern, 4}, {corrupted, 4}, false) ==
          UartOutcome::Mismatch,
      true
  );
  uint8_t none[1] = {0};
  EXPECT_EQ(
      evaluateUartLoopback({pattern, 4}, {none, 0}, true) ==
          UartOutcome::Timeout,
      true
  );
  EXPECT_EQ(
      std::strcmp(uartOutcomeCheckId(UartOutcome::Timeout), "uart-timeout") ==
          0,
      true
  );
  EXPECT_EQ(
      std::strcmp(uartOutcomeCheckId(UartOutcome::Mismatch), "uart-mismatch") ==
          0,
      true
  );
  EXPECT_EQ(
      std::strcmp(uartOutcomeStatus(UartOutcome::Mismatch), "FAIL") == 0,
      true
  );
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, hil_uart_loopback_pass);
  RUN_TEST(runner, hil_uart_loopback_corrupted_and_timeout);
  return runner.summary() ? 0 : 1;
}
