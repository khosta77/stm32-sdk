#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "testing/unit_test.hpp"

import driver.types;
import sensor.tmp100;
import testing.mock;

using driver::Status;

namespace {
constexpr sensor::Tmp100<testing::MockI2c>::Config kTop{0x4E, 12};
constexpr sensor::Tmp100<testing::MockI2c>::Config kBottom{0x4A, 12};
}  // namespace

TEST(tmp100_reads_positive_and_negative) {
  testing::MockI2c bus;
  const uint8_t positive[2] = {0x19, 0x00};
  bus.loadResponse({positive, 2});
  sensor::Tmp100 top{bus, kTop};
  auto reading = top.read();
  EXPECT_EQ(reading.ok(), true);
  EXPECT_EQ(bus.lastAddr, 0x4E);
  EXPECT_EQ(bus.lastReg, 0x00);
  EXPECT_EQ(reading.value().milliCelsius, 25000);

  const uint8_t negative[2] = {0xE7, 0x00};
  bus.loadResponse({negative, 2});
  sensor::Tmp100 bottom{bus, kBottom};
  auto cold = bottom.read();
  EXPECT_EQ(cold.ok(), true);
  EXPECT_EQ(bus.lastAddr, 0x4A);
  EXPECT_EQ(cold.value().milliCelsius, -25000);
}

TEST(tmp100_propagates_bus_error) {
  testing::MockI2c bus;
  bus.nextStatus = Status::Nack;
  sensor::Tmp100 top{bus, kTop};
  auto reading = top.read();
  EXPECT_EQ(reading.ok(), false);
  EXPECT_EQ(reading.status(), Status::Nack);
  EXPECT_EQ(top.init(), Status::Nack);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, tmp100_reads_positive_and_negative);
  RUN_TEST(runner, tmp100_propagates_bus_error);
  return runner.summary() ? 0 : 1;
}
