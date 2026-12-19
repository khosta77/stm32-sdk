#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

#include "testing/unit_test.hpp"

import driver.types;
import driver.spi;
import driver.spi_transaction;
import driver.w5500;
import testing.mock;
import sensor.w25q32;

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
  Status write(std::span<const uint8_t> tx) {
    if (transferStatus != Status::Ok) {
      return transferStatus;
    }
    return bus.write(tx);
  }
  Status read(std::span<uint8_t> rx) {
    if (transferStatus != Status::Ok) {
      return transferStatus;
    }
    return bus.read(rx);
  }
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

TEST(spi_session_spans_command_and_data_under_one_cs) {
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
  using FlashTx =
      driver::SpiDeviceTransaction<ConfigurableMockSpi, MockGpioPin>;
  FlashTx flash{spi, csFlash, lock, flashCfg};
  FlashTx eth{spi, csEth, lock, ethCfg};
  const uint8_t cmd[2] = {0x0B, 0x00};
  const uint8_t data[3] = {0x11, 0x22, 0x33};
  spi.bus.loadResponse({data, 3});
  uint8_t rx[3] = {0, 0, 0};
  {
    FlashTx::Session session{flash};
    EXPECT_EQ(session.begin(), Status::Ok);
    EXPECT_EQ(csFlash.high, false);
    EXPECT_EQ(lock.locked(), true);
    EXPECT_EQ(session.write({cmd, 2}), Status::Ok);
    EXPECT_EQ(session.read({rx, 3}), Status::Ok);
    EXPECT_EQ(csFlash.resetCount, static_cast<uint32_t>(1));
    EXPECT_EQ(csFlash.high, false);
    const uint8_t other[1] = {0x01};
    EXPECT_EQ(eth.write({other, 1}), Status::Busy);
    session.end();
  }
  EXPECT_EQ(csFlash.high, true);
  EXPECT_EQ(lock.locked(), false);
  const uint8_t tx[1] = {0x04};
  EXPECT_EQ(eth.write({tx, 1}), Status::Ok);
  EXPECT_EQ(csEth.resetCount, static_cast<uint32_t>(1));
  EXPECT_EQ(csEth.high, true);
  EXPECT_EQ(ethCfg.mode, spi.lastConfig.mode);
  EXPECT_EQ(rx[0], 0x11);
  EXPECT_EQ(rx[2], 0x33);
}

TEST(spi_session_error_still_deselects_and_releases) {
  ConfigurableMockSpi spi;
  MockGpioPin cs;
  driver::SpiBusLock lock;
  constexpr driver::SpiConfig cfg{
      .clockHz = 1000000,
      .mode = driver::SpiMode::Mode0,
      .lsbFirst = false,
      .dataSize = driver::SpiDataSize::Bits8,
  };
  using DevTx = driver::SpiDeviceTransaction<ConfigurableMockSpi, MockGpioPin>;
  DevTx dev{spi, cs, lock, cfg};
  spi.transferStatus = Status::BusError;
  {
    DevTx::Session session{dev};
    EXPECT_EQ(session.begin(), Status::Ok);
    const uint8_t tx[1] = {0xAA};
    EXPECT_EQ(session.write({tx, 1}), Status::BusError);
  }
  EXPECT_EQ(cs.high, true);
  EXPECT_EQ(lock.locked(), false);
}

TEST(w25q32_and_w5500_share_one_bus_boundary) {
  ConfigurableMockSpi spi;
  MockGpioPin csFlash;
  MockGpioPin csEth;
  driver::SpiBusLock lock;
  constexpr driver::SpiConfig flashCfg{
      .clockHz = 4000000,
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
  using FlashTx =
      driver::SpiDeviceTransaction<ConfigurableMockSpi, MockGpioPin>;
  using EthTx = driver::SpiDeviceTransaction<ConfigurableMockSpi, MockGpioPin>;
  FlashTx flashBus{spi, csFlash, lock, flashCfg};
  EthTx ethBus{spi, csEth, lock, ethCfg};
  sensor::W25q32<ConfigurableMockSpi, MockGpioPin> flash{
      flashBus,
      {.expectedJedecId = sensor::W25q32Spec::JEDEC_W25Q32JV,
       .busyPollLoops = 100}
  };
  constexpr driver::W5500<ConfigurableMockSpi, MockGpioPin>::Config kEthCfg{
      .mac = {0x02, 0, 0, 0, 0, 1},
      .ip = {192, 168, 1, 10},
      .subnet = {255, 255, 255, 0},
      .gateway = {192, 168, 1, 1},
      .busyPollLoops = 100,
  };
  driver::W5500<ConfigurableMockSpi, MockGpioPin> eth{ethBus, kEthCfg};
  const uint8_t responses[4] = {0xEF, 0x40, 0x16, 0x04};
  spi.bus.loadResponse({responses, 4});
  EXPECT_EQ(flash.init(), Status::Ok);
  EXPECT_EQ(flash.jedecId(), sensor::W25q32Spec::JEDEC_W25Q32JV);
  auto ver = eth.version();
  EXPECT_EQ(ver.ok(), true);
  EXPECT_EQ(ver.value(), 0x04);
  EXPECT_EQ(csFlash.high, true);
  EXPECT_EQ(csEth.high, true);
  EXPECT_EQ(lock.locked(), false);
  EXPECT_EQ(lock.locked(), false);
  EXPECT_EQ(ethCfg.clockHz, spi.lastConfig.clockHz);
  EXPECT_EQ(ethCfg.mode, spi.lastConfig.mode);
  EXPECT_EQ(csFlash.resetCount, static_cast<uint32_t>(1));
  EXPECT_EQ(csEth.resetCount, static_cast<uint32_t>(1));
  EXPECT_EQ(spi.configureCount, static_cast<uint32_t>(2));
}

int main() {
  testing::TestRunner runner{[](const char *s) { std::fputs(s, stdout); }};
  RUN_TEST(runner, spi_devices_share_bus_with_own_config);
  RUN_TEST(runner, spi_transaction_busy_and_error_release);
  RUN_TEST(runner, spi_session_spans_command_and_data_under_one_cs);
  RUN_TEST(runner, spi_session_error_still_deselects_and_releases);
  RUN_TEST(runner, w25q32_and_w5500_share_one_bus_boundary);
  return runner.summary() ? 0 : 1;
}
