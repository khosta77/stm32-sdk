#ifndef STM32_SDK_TESTING_HIL_UART_CHECK_HPP
#define STM32_SDK_TESTING_HIL_UART_CHECK_HPP

#include <cstddef>
#include <cstdint>
#include <span>

namespace testing::hil {

enum class UartOutcome : uint8_t {
  Pass,
  Mismatch,
  Timeout,
};

inline UartOutcome evaluateUartLoopback(
    std::span<const uint8_t> sent,
    std::span<const uint8_t> received,
    bool timed_out
) {
  if (timed_out || received.empty()) {
    return UartOutcome::Timeout;
  }
  if (sent.size() != received.size()) {
    return UartOutcome::Mismatch;
  }
  for (size_t i = 0; i < sent.size(); ++i) {
    if (sent[i] != received[i]) {
      return UartOutcome::Mismatch;
    }
  }
  return UartOutcome::Pass;
}

inline const char *uartOutcomeCheckId(UartOutcome outcome) {
  switch (outcome) {
    case UartOutcome::Pass:
      return "uart-echo";
    case UartOutcome::Mismatch:
      return "uart-mismatch";
    case UartOutcome::Timeout:
    default:
      return "uart-timeout";
  }
}

inline const char *uartOutcomeStatus(UartOutcome outcome) {
  return outcome == UartOutcome::Pass ? "PASS" : "FAIL";
}

}  // namespace testing::hil

#endif  // STM32_SDK_TESTING_HIL_UART_CHECK_HPP
