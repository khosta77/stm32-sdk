#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

#include "testing/unit_test.hpp"

import driver.types;
import driver.uart;
import testing.mock;

using driver::Status;
using testing::MockUart;

namespace {

struct RoleEntry {
  const char *role;
  MockUart *uart;
};

MockUart *resolveRole(std::span<RoleEntry> roles, const char *name) {
  for (size_t i = 0; i < roles.size(); ++i) {
    if (roles[i].role == name) {
      return roles[i].uart;
    }
  }
  return nullptr;
}

}  // namespace

TEST(uart_satisfies_concept) {
  static_assert(driver::IUart<MockUart>);
  EXPECT_EQ(static_cast<int>(sizeof(MockUart) > 0), 1);
}

TEST(uart_partial_read_returns_available_bytes) {
  MockUart uart;
  const uint8_t scripted[3] = {'a', 'b', 'c'};
  uart.loadRx({scripted, 3});

  uint8_t out[8] = {0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE};
  size_t n = uart.read({out, 8});
  EXPECT_EQ(n, static_cast<size_t>(3));
  EXPECT_EQ(out[0], 'a');
  EXPECT_EQ(out[2], 'c');
  EXPECT_EQ(out[3], 0xEE);
  EXPECT_EQ(uart.rxAvailable(), static_cast<size_t>(0));
}

TEST(uart_read_without_input_returns_zero) {
  MockUart uart;
  uint8_t out[4] = {0, 0, 0, 0};
  EXPECT_EQ(uart.read({out, 4}), static_cast<size_t>(0));
  EXPECT_EQ(uart.rxAvailable(), static_cast<size_t>(0));
}

TEST(uart_write_and_nonblocking_capture_bytes) {
  MockUart uart;
  const uint8_t msg[5] = {'h', 'e', 'l', 'l', 'o'};
  EXPECT_EQ(uart.write({msg, 5}), static_cast<size_t>(5));
  const uint8_t more[2] = {'!', '\n'};
  EXPECT_EQ(uart.writeNonBlocking({more, 2}), static_cast<size_t>(2));
  auto sent = uart.transmitted();
  EXPECT_EQ(sent.size(), static_cast<size_t>(7));
  EXPECT_EQ(sent[0], 'h');
  EXPECT_EQ(sent[6], '\n');
  EXPECT_EQ(uart.txFree(), static_cast<size_t>(testing::kMockCapacity - 7));
}

TEST(uart_missing_role_is_reported) {
  MockUart console;
  RoleEntry roles[1] = {{"console", &console}};
  MockUart *telemetry = resolveRole({roles, 1}, "telemetry");
  EXPECT_EQ(telemetry == nullptr, true);
  MockUart *found = resolveRole({roles, 1}, "console");
  EXPECT_EQ(found == &console, true);
}

TEST(uart_nonblocking_roundtrip) {
  MockUart uart;
  const uint8_t tx[4] = {0x11, 0x22, 0x33, 0x44};
  EXPECT_EQ(uart.writeNonBlocking({tx, 4}), static_cast<size_t>(4));
  uint8_t rx[4] = {0, 0, 0, 0};
  uart.loadRx(uart.transmitted());
  EXPECT_EQ(uart.readNonBlocking({rx, 4}), static_cast<size_t>(4));
  for (size_t i = 0; i < 4; ++i) {
    EXPECT_EQ(rx[i], tx[i]);
  }
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, uart_satisfies_concept);
  RUN_TEST(runner, uart_partial_read_returns_available_bytes);
  RUN_TEST(runner, uart_read_without_input_returns_zero);
  RUN_TEST(runner, uart_write_and_nonblocking_capture_bytes);
  RUN_TEST(runner, uart_missing_role_is_reported);
  RUN_TEST(runner, uart_nonblocking_roundtrip);
  return runner.summary() ? 0 : 1;
}
