module;
#include <cstddef>
#include <cstdint>
#include <span>
export module driver.w5500;

import driver.types;
import driver.spi;
import driver.spi_transaction;
import driver.gpio;

export namespace driver {

template <IConfigurableSpi SpiDriver, IGpioPin CsDriver>
class W5500 {
public:
  struct Config {
    uint8_t mac[6];
    uint8_t ip[4];
    uint8_t subnet[4];
    uint8_t gateway[4];
    uint32_t busyPollLoops;
  };

private:
  using Transaction = SpiDeviceTransaction<SpiDriver, CsDriver>;
  using Session = typename Transaction::Session;

  struct Reg {
    static constexpr uint16_t MR = 0x0000;
    static constexpr uint16_t GAR = 0x0001;
    static constexpr uint16_t SUBR = 0x0005;
    static constexpr uint16_t SHAR = 0x0009;
    static constexpr uint16_t SIPR = 0x000F;
    static constexpr uint16_t PHYCFGR = 0x002E;
    static constexpr uint16_t VERSIONR = 0x0039;
  };

  Transaction &_bus;
  Config _cfg;

  [[nodiscard]] Status
  writeReg16(uint16_t addr, std::span<const uint8_t> data) {
    const uint8_t header[3] = {
        static_cast<uint8_t>(addr >> 8),
        static_cast<uint8_t>(addr & 0xFFU),
        0x04U,
    };
    Session session{_bus};
    Status st = session.begin();
    if (st == Status::Ok) {
      st = session.write({header, 3});
      if (st == Status::Ok && !data.empty()) {
        st = session.write(data);
      }
    }
    session.end();
    return st;
  }

  [[nodiscard]] Status readReg16(uint16_t addr, std::span<uint8_t> data) {
    const uint8_t header[3] = {
        static_cast<uint8_t>(addr >> 8),
        static_cast<uint8_t>(addr & 0xFFU),
        0x00U,
    };
    Session session{_bus};
    Status st = session.begin();
    if (st == Status::Ok) {
      st = session.write({header, 3});
      if (st == Status::Ok) {
        st = session.read(data);
      }
    }
    session.end();
    return st;
  }

public:
  W5500(Transaction &bus, const Config &cfg) : _bus(bus), _cfg(cfg) {}

  [[nodiscard]] Result<uint8_t> version() {
    uint8_t value = 0;
    const Status st = readReg16(Reg::VERSIONR, {&value, 1});
    if (st != Status::Ok) {
      return st;
    }
    return Result<uint8_t>{value};
  }

  [[nodiscard]] Status init() {
    const uint8_t swReset = 0x80U;
    Status st = writeReg16(Reg::MR, {&swReset, 1});
    if (st != Status::Ok) {
      return st;
    }
    st = writeReg16(Reg::SHAR, {_cfg.mac, 6});
    if (st != Status::Ok) {
      return st;
    }
    st = writeReg16(Reg::GAR, {_cfg.gateway, 4});
    if (st != Status::Ok) {
      return st;
    }
    st = writeReg16(Reg::SUBR, {_cfg.subnet, 4});
    if (st != Status::Ok) {
      return st;
    }
    st = writeReg16(Reg::SIPR, {_cfg.ip, 4});
    if (st != Status::Ok) {
      return st;
    }
    const auto ver = version();
    if (!ver.ok()) {
      return ver.status();
    }
    return ver.value() == 0x04U ? Status::Ok : Status::HardwareError;
  }

  [[nodiscard]] Result<uint8_t> phyConfig() {
    uint8_t value = 0;
    const Status st = readReg16(Reg::PHYCFGR, {&value, 1});
    if (st != Status::Ok) {
      return st;
    }
    return Result<uint8_t>{value};
  }

  [[nodiscard]] Result<bool> linkUp() {
    const Result<uint8_t> phy = phyConfig();
    if (!phy.ok()) {
      return phy.status();
    }
    return Result<bool>{(phy.value() & 0x01U) != 0U};
  }

  [[nodiscard]] Status waitLink(uint32_t pollLoops) {
    for (uint32_t i = 0; i < pollLoops; ++i) {
      const Result<bool> link = linkUp();
      if (!link.ok()) {
        return link.status();
      }
      if (link.value()) {
        return Status::Ok;
      }
    }
    return Status::Timeout;
  }

  [[nodiscard]] const Config &config() const { return _cfg; }
};

}  // namespace driver
