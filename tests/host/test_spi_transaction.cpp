#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

#include "testing/unit_test.hpp"

import driver.types;
import driver.spi;
import driver.spi_transaction;
import testing.mock;

using driver::Status;
using testing::MockGpioPin;
using testing::MockSpi;

namespace {
struct ConfigurableMockSpi {
  MockSpi bus;
  driver::SpiConfig lastConfig{};
  Status configureStatus{Status::Ok};
  Status transferStatus{Status::Ok};
  uint32_t configureCount{0};

  Status configure(const driver::SpiConfig &cfg) {
    lastConfig = cfg;
    ++configureCount;
    return configureStatus;
  }
  Status transfer(std::span<const uint8_t> tx, std::span<uint8_t> rx) {
    if (transferStatus != Status::Ok) {
      return transferStatus;
    }
    return bus.transfer(tx, rx);
  }
  Status write(std::span<const uint8_t> tx) { return bus.write(tx); }
  Status read(std::span<uint8_t> rx) { return bus.read(rx); }
};
static_assert(driver::IConfigurableSpi<ConfigurableMockSpi>);
}  // namespace

TEST(spi_devices_share_bus_with_own_config) {
  ConfigurableMockSpi spi;
  MockGpioPin csFlash;
  MockGpioPin csEth;
  driver::SpiBusLock lock;
  constexpr driver::SpiConfig flashCfg{
      .clockHz = 10000000,
      .mode = driver::SpiMode::Mode0,
      .lsbFirst = false,
      .dataSize = driver::SpiDataSize::Bits8,
  };
  constexpr driver::SpiConfig ethCfg{
      .clockHz = 2000000,
      .mode = driver::SpiMode::Mode3,
      .lsbFirst = false,
      .dataSize = driver::SpiDataSize::Bits8,
  };
  driver::SpiDeviceTransaction flash{spi, csFlash, lock, flashCfg};
  driver::SpiDeviceTransaction eth{spi, csEth, lock, ethCfg};
  const uint8_t tx[2] = {0x9F, 0x00};
  uint8_t rx[2] = {0, 0};
  EXPECT_EQ(flash.transfer({tx, 2}, {rx, 2}), Status::Ok);
  EXPECT_EQ(flashCfg.clockHz, spi.lastConfig.clockHz);
  EXPECT_EQ(csFlash.high, true);
  EXPECT_EQ(lock.locked(), false);
  EXPECT_EQ(eth.transfer({tx, 1}, {rx, 1}), Status::Ok);
  EXPECT_EQ(ethCfg.clockHz, spi.lastConfig.clockHz);
  EXPECT_EQ(ethCfg.mode, spi.lastConfig.mode);
  EXPECT_EQ(csEth.resetCount, static_cast<uint32_t>(1));
}

TEST(spi_transaction_busy_and_error_release) {
  ConfigurableMockSpi spi;
  MockGpioPin cs;
  driver::SpiBusLock lock;
  constexpr driver::SpiConfig cfg{
      .clockHz = 1000000,
      .mode = driver::SpiMode::Mode0,
      .lsbFirst = false,
      .dataSize = driver::SpiDataSize::Bits8,
  };
  driver::SpiDeviceTransaction dev{spi, cs, lock, cfg};
  EXPECT_EQ(lock.tryAcquire(), true);
  const uint8_t tx[1] = {0};
  uint8_t rx[1] = {0};
  EXPECT_EQ(dev.transfer({tx, 1}, {rx, 1}), Status::Busy);
  lock.release();
  spi.transferStatus = Status::BusError;
  EXPECT_EQ(dev.transfer({tx, 1}, {rx, 1}), Status::BusError);
  EXPECT_EQ(cs.high, true);
  EXPECT_EQ(lock.locked(), false);
  spi.configureStatus = Status::Timeout;
  EXPECT_EQ(dev.transfer({tx, 1}, {rx, 1}), Status::Timeout);
  EXPECT_EQ(cs.high, true);
  EXPECT_EQ(lock.locked(), false);
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, spi_devices_share_bus_with_own_config);
  RUN_TEST(runner, spi_transaction_busy_and_error_release);
  return runner.summary() ? 0 : 1;
}
