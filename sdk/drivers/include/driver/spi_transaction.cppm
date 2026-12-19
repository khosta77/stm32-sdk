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

template <IConfigurableSpi SpiDriver, IGpioPin GpioDriver>
class SpiDeviceTransaction {
  SpiDriver &_spi;
  GpioDriver &_cs;
  SpiBusLock &_lock;
  SpiConfig _cfg;
  bool _active{false};

  [[nodiscard]] Status beginOwned() {
    if (_active || !_lock.tryAcquire()) {
      return Status::Busy;
    }
    const Status st = _spi.configure(_cfg);
    if (st != Status::Ok) {
      _lock.release();
      return st;
    }
    _cs.reset();
    _active = true;
    return Status::Ok;
  }

  void endOwned() {
    if (!_active) {
      return;
    }
    _cs.set();
    _active = false;
    _lock.release();
  }

public:
  class Session {
    SpiDeviceTransaction &_owner;
    bool _begun{false};

  public:
    explicit Session(SpiDeviceTransaction &owner) : _owner(owner) {}
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    ~Session() { end(); }

    [[nodiscard]] Status begin() {
      if (_begun) {
        return Status::Busy;
      }
      const Status st = _owner.beginOwned();
      if (st == Status::Ok) {
        _begun = true;
      }
      return st;
    }

    void end() {
      if (_begun) {
        _owner.endOwned();
        _begun = false;
      }
    }

    [[nodiscard]] bool active() const { return _begun; }

    [[nodiscard]] Status
    transfer(std::span<const uint8_t> tx, std::span<uint8_t> rx) {
      return _owner.transfer(tx, rx);
    }

    [[nodiscard]] Status write(std::span<const uint8_t> tx) {
      return _owner.write(tx);
    }

    [[nodiscard]] Status read(std::span<uint8_t> rx) { return _owner.read(rx); }
  };

  SpiDeviceTransaction(
      SpiDriver &spi,
      GpioDriver &cs,
      SpiBusLock &lock,
      const SpiConfig &cfg
  )
      : _spi(spi), _cs(cs), _lock(lock), _cfg(cfg) {
    _cs.set();
  }

  SpiDeviceTransaction(const SpiDeviceTransaction &) = delete;
  SpiDeviceTransaction &operator=(const SpiDeviceTransaction &) = delete;
  ~SpiDeviceTransaction() { endOwned(); }

  [[nodiscard]] Status
  transfer(std::span<const uint8_t> tx, std::span<uint8_t> rx) {
    if (_active) {
      return _spi.transfer(tx, rx);
    }
    const Status st = beginOwned();
    if (st != Status::Ok) {
      return st;
    }
    const Status result = _spi.transfer(tx, rx);
    endOwned();
    return result;
  }

  [[nodiscard]] Status write(std::span<const uint8_t> tx) {
    if (_active) {
      return _spi.write(tx);
    }
    const Status st = beginOwned();
    if (st != Status::Ok) {
      return st;
    }
    const Status result = _spi.write(tx);
    endOwned();
    return result;
  }

  [[nodiscard]] Status read(std::span<uint8_t> rx) {
    if (_active) {
      return _spi.read(rx);
    }
    const Status st = beginOwned();
    if (st != Status::Ok) {
      return st;
    }
    const Status result = _spi.read(rx);
    endOwned();
    return result;
  }

  [[nodiscard]] const SpiConfig &config() const { return _cfg; }
};

}  // namespace driver
