#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "testing/unit_test.hpp"

import driver.types;
import driver.spi;
import driver.spi_transaction;
import driver.w5500;
import testing.mock;

using driver::SpiBusLock;
using driver::SpiConfig;
using driver::SpiDataSize;
using driver::SpiDeviceTransaction;
using driver::SpiMode;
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
constexpr SpiConfig kSpiConfig{
    .clockHz = 2000000,
    .mode = SpiMode::Mode0,
    .lsbFirst = false,
    .dataSize = SpiDataSize::Bits8,
};
}  // namespace

TEST(w5500_reads_version_and_check_sequence) {
  MockSpi spi;
  MockGpioPin cs;
  SpiBusLock lock;
  SpiDeviceTransaction<MockSpi, MockGpioPin> bus{spi, cs, lock, kSpiConfig};
  W5500 dev{bus, kCfg};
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
  EXPECT_EQ(lock.locked(), false);
}

TEST(w5500_init_fails_on_wrong_version_and_bus_error) {
  MockSpi spi;
  MockGpioPin cs;
  SpiBusLock lock;
  SpiDeviceTransaction<MockSpi, MockGpioPin> bus{spi, cs, lock, kSpiConfig};
  W5500 dev{bus, kCfg};
  const uint8_t wrongVersion[1] = {0x03};
  spi.loadResponse({wrongVersion, 1});
  EXPECT_EQ(dev.init(), Status::HardwareError);
  spi.nextStatus = Status::Timeout;
  EXPECT_EQ(dev.init(), Status::Timeout);
  auto phy = dev.phyConfig();
  EXPECT_EQ(phy.ok(), false);
  EXPECT_EQ(phy.status(), Status::Timeout);
  EXPECT_EQ(cs.high, true);
  EXPECT_EQ(lock.locked(), false);
}

TEST(w5500_link_scenario_and_status_errors) {
  MockSpi spi;
  MockGpioPin cs;
  SpiBusLock lock;
  SpiDeviceTransaction<MockSpi, MockGpioPin> bus{spi, cs, lock, kSpiConfig};
  W5500 dev{bus, kCfg};
  const uint8_t upResponses[3] = {0x04, 0x01, 0x01};
  spi.loadResponse({upResponses, 3});
  EXPECT_EQ(dev.init(), Status::Ok);
  auto link = dev.linkUp();
  EXPECT_EQ(link.ok(), true);
  EXPECT_EQ(link.value(), true);
  EXPECT_EQ(dev.waitLink(4), Status::Ok);
  EXPECT_EQ(cs.high, true);
  EXPECT_EQ(lock.locked(), false);

  const uint8_t downResponses[1] = {0x00};
  spi.loadResponse({downResponses, 1});
  EXPECT_EQ(dev.linkUp().value(), false);
  EXPECT_EQ(dev.waitLink(3), Status::Timeout);

  spi.nextStatus = Status::Timeout;
  const auto error = dev.linkUp();
  EXPECT_EQ(error.ok(), false);
  EXPECT_EQ(error.status(), Status::Timeout);
  EXPECT_EQ(dev.waitLink(2), Status::Timeout);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, w5500_reads_version_and_check_sequence);
  RUN_TEST(runner, w5500_init_fails_on_wrong_version_and_bus_error);
  RUN_TEST(runner, w5500_link_scenario_and_status_errors);
  return runner.summary() ? 0 : 1;
}
