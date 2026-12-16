module;
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
export module driver.spi_transaction;

import driver.types;
import driver.spi;
import driver.gpio;

export namespace driver {

template <typename T>
concept IConfigurableSpi = ISpi<T> && requires(T bus, const SpiConfig &cfg) {
  { bus.configure(cfg) } -> std::same_as<Status>;
};

class SpiBusLock {
  bool _locked{false};

public:
  [[nodiscard]] bool tryAcquire() {
    if (_locked) {
      return false;
    }
    _locked = true;
    return true;
  }

  void release() { _locked = false; }
  [[nodiscard]] bool locked() const { return _locked; }
};

// One device on a shared SPI bus: owns CS, applies its own mode/clock before
// the transfer and always deselects + unlocks, including on error.
template <IConfigurableSpi SpiDriver, IGpioPin GpioDriver>
class SpiDeviceTransaction {
  SpiDriver &_spi;
  GpioDriver &_cs;
  SpiBusLock &_lock;
  SpiConfig _cfg;

public:
  SpiDeviceTransaction(
      SpiDriver &spi,
      GpioDriver &cs,
      SpiBusLock &lock,
      const SpiConfig &cfg
  )
      : _spi(spi), _cs(cs), _lock(lock), _cfg(cfg) {
    _cs.set();
  }

  [[nodiscard]] Status
  transfer(std::span<const uint8_t> tx, std::span<uint8_t> rx) {
    if (!_lock.tryAcquire()) {
      return Status::Busy;
    }
    Status st = _spi.configure(_cfg);
    if (st == Status::Ok) {
      _cs.reset();
      st = _spi.transfer(tx, rx);
      _cs.set();
    }
    _lock.release();
    return st;
  }

  [[nodiscard]] const SpiConfig &config() const { return _cfg; }
};

}  // namespace driver
