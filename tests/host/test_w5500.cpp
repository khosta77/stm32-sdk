#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "testing/unit_test.hpp"

import driver.types;
import driver.w5500;
import testing.mock;

using driver::Status;
using driver::W5500;
using testing::MockGpioPin;
using testing::MockSpi;

namespace {
constexpr W5500<MockSpi, MockGpioPin>::Config kCfg{
    .mac = {0x02, 0, 0, 0, 0, 1},
    .ip = {192, 168, 1, 10},
    .subnet = {255, 255, 255, 0},
    .gateway = {192, 168, 1, 1},
    .busyPollLoops = 1000,
};
}  // namespace

TEST(w5500_reads_version_and_check_sequence) {
  MockSpi spi;
  MockGpioPin cs;
  W5500 dev{spi, cs, kCfg};
  const uint8_t versionResponse[1] = {0x04};
  spi.loadResponse({versionResponse, 1});
  auto ver = dev.version();
  EXPECT_EQ(ver.ok(), true);
  EXPECT_EQ(ver.value(), 0x04);
  auto written = spi.written();
  EXPECT_EQ(written.size(), static_cast<size_t>(3));
  EXPECT_EQ(written[0], 0x00);
  EXPECT_EQ(written[1], 0x39);
  EXPECT_EQ(written[2], 0x00);
  EXPECT_EQ(cs.high, true);
  EXPECT_EQ(cs.resetCount, static_cast<uint32_t>(1));
}

TEST(w5500_init_fails_on_wrong_version_and_bus_error) {
  MockSpi spi;
  MockGpioPin cs;
  W5500 dev{spi, cs, kCfg};
  const uint8_t wrongVersion[1] = {0x03};
  spi.loadResponse({wrongVersion, 1});
  EXPECT_EQ(dev.init(), Status::HardwareError);
  spi.nextStatus = Status::Timeout;
  EXPECT_EQ(dev.init(), Status::Timeout);
  auto phy = dev.phyConfig();
  EXPECT_EQ(phy.ok(), false);
  EXPECT_EQ(phy.status(), Status::Timeout);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, w5500_reads_version_and_check_sequence);
  RUN_TEST(runner, w5500_init_fails_on_wrong_version_and_bus_error);
  return runner.summary() ? 0 : 1;
}
