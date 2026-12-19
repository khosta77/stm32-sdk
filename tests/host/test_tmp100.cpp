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

TEST(tmp100_writes_resolution_config_bits) {
  const uint8_t expected[4] = {0x00, 0x20, 0x40, 0x60};
  for (uint8_t bits = 9; bits <= 12; ++bits) {
    testing::MockI2c bus;
    sensor::Tmp100 dev{bus, {0x4E, bits}};
    EXPECT_EQ(dev.init(), Status::Ok);
    EXPECT_EQ(bus.lastAddr, static_cast<uint8_t>(0x4E));
    EXPECT_EQ(bus.lastReg, static_cast<uint8_t>(0x01));
    auto written = bus.written();
    EXPECT_EQ(written.size(), static_cast<size_t>(2));
    EXPECT_EQ(written[0], static_cast<uint8_t>(0x01));
    EXPECT_EQ(written[1], expected[bits - 9]);
  }
}

TEST(tmp100_decodes_all_four_resolutions) {
  const uint8_t positiveRaw[2] = {0x19, 0x00};
  const uint8_t negativeRaw[2] = {0xE7, 0x00};
  const uint8_t halfStep[4][2] = {
      {0x00, 0x80},
      {0x00, 0x40},
      {0x00, 0x20},
      {0x00, 0x20},
  };
  const int32_t halfStepMilli[4] = {500, 250, 125, 125};
  for (uint8_t bits = 9; bits <= 12; ++bits) {
    testing::MockI2c bus;
    sensor::Tmp100 dev{bus, {0x4E, bits}};
    bus.loadResponse({positiveRaw, 2});
    auto warm = dev.read();
    EXPECT_EQ(warm.ok(), true);
    EXPECT_EQ(warm.value().milliCelsius, 25000);
    bus.loadResponse({negativeRaw, 2});
    auto cold = dev.read();
    EXPECT_EQ(cold.ok(), true);
    EXPECT_EQ(cold.value().milliCelsius, -25000);
    bus.loadResponse({halfStep[bits - 9], 2});
    auto step = dev.read();
    EXPECT_EQ(step.ok(), true);
    EXPECT_EQ(step.value().milliCelsius, halfStepMilli[bits - 9]);
  }
}

TEST(tmp100_rejects_invalid_resolution_config) {
  testing::MockI2c bus;
  sensor::Tmp100 low{bus, {0x4E, 8}};
  EXPECT_EQ(low.init(), Status::InvalidArg);
  auto lowRead = low.read();
  EXPECT_EQ(lowRead.ok(), false);
  EXPECT_EQ(lowRead.status(), Status::InvalidArg);
  sensor::Tmp100 high{bus, {0x4E, 13}};
  EXPECT_EQ(high.init(), Status::InvalidArg);
  EXPECT_EQ(high.read().status(), Status::InvalidArg);
  EXPECT_EQ(bus.written().size(), static_cast<size_t>(0));
}

TEST(tmp100_propagates_bus_error) {
  testing::MockI2c bus;
  bus.nextStatus = Status::Nack;
  sensor::Tmp100 top{bus, kTop};
  auto reading = top.read();
  EXPECT_EQ(reading.ok(), false);
  EXPECT_EQ(reading.status(), Status::Nack);
  EXPECT_EQ(top.init(), Status::Nack);
  bus.nextStatus = Status::Timeout;
  EXPECT_EQ(top.read().status(), Status::Timeout);
  EXPECT_EQ(top.init(), Status::Timeout);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, tmp100_reads_positive_and_negative);
  RUN_TEST(runner, tmp100_writes_resolution_config_bits);
  RUN_TEST(runner, tmp100_decodes_all_four_resolutions);
  RUN_TEST(runner, tmp100_rejects_invalid_resolution_config);
  RUN_TEST(runner, tmp100_propagates_bus_error);
  return runner.summary() ? 0 : 1;
}
