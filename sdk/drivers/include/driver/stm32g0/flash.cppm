module;
#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"
export module driver.stm32g0.flash;

import driver.types;
import driver.flash;
import driver.reg;
import driver.stm32g0.clock;
import driver.flash_ops;

export namespace driver {
namespace stm32g0 {

class InternalFlash {
  static constexpr uint32_t KEY1 = 0x45670123U;
  static constexpr uint32_t KEY2 = 0xCDEF89ABU;
  static constexpr uint32_t ERROR_MASK =
      FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR |
      FLASH_SR_SIZERR | FLASH_SR_PGSERR | FLASH_SR_MISERR | FLASH_SR_FASTERR;

  void unlock() {
    if (reg::read(FLASH->CR, FLASH_CR_LOCK)) {
      reg::write(FLASH->KEYR, KEY1);
      reg::write(FLASH->KEYR, KEY2);
    }
  }

  void lock() { reg::set(FLASH->CR, FLASH_CR_LOCK); }

  [[nodiscard]] static Status waitIdle() {
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (!reg::read(FLASH->SR, FLASH_SR_BSY1 | FLASH_SR_BSY2)) {
        const uint32_t sr = reg::get(FLASH->SR);
        reg::write(FLASH->SR, FLASH_SR_EOP | ERROR_MASK);
        return (sr & ERROR_MASK) != 0U ? Status::HardwareError : Status::Ok;
      }
    }
    return Status::Timeout;
  }

  [[nodiscard]] static bool dualBankEnabled() {
    return reg::read(FLASH->OPTR, FLASH_OPTR_DUAL_BANK);
  }

  [[nodiscard]] static bool banksSwapped() {
    return !reg::read(FLASH->OPTR, FLASH_OPTR_nSWAP_BANK);
  }

public:
  [[nodiscard]] Status read(uint32_t addr, std::span<uint8_t> data) const {
    const Status range = driver::flash_ops::validateRead(
        addr,
        data.size(),
        driver::flash_ops::G0b1Geometry::BASE,
        driver::flash_ops::G0b1Geometry::CAPACITY
    );
    if (range != Status::Ok) {
      return range;
    }
    const volatile uint8_t *src =
        reinterpret_cast<const volatile uint8_t *>(addr);
    for (size_t i = 0; i < data.size(); ++i) {
      data[i] = src[i];
    }
    return Status::Ok;
  }

  [[nodiscard]] Status write(uint32_t addr, std::span<const uint8_t> data) {
    const Status range = driver::flash_ops::validateWrite(
        addr,
        data.size(),
        driver::flash_ops::G0b1Geometry::BASE,
        driver::flash_ops::G0b1Geometry::CAPACITY,
        driver::flash_ops::G0b1Geometry::WRITE_GRANULARITY
    );
    if (range != Status::Ok) {
      return range;
    }
    if (data.empty()) {
      return Status::Ok;
    }
    unlock();
    Status st = waitIdle();
    if (st != Status::Ok) {
      lock();
      return st;
    }
    reg::set(FLASH->CR, FLASH_CR_PG);
    for (size_t i = 0; i < data.size(); i += 8U) {
      uint64_t value = 0;
      for (size_t b = 0; b < 8U; ++b) {
        value |= static_cast<uint64_t>(data[i + b]) << (8U * b);
      }
      *reinterpret_cast<volatile uint64_t *>(addr + static_cast<uint32_t>(i)) =
          value;
      st = waitIdle();
      if (st != Status::Ok) {
        break;
      }
    }
    reg::clear(FLASH->CR, FLASH_CR_PG);
    lock();
    return st;
  }

  [[nodiscard]] Status eraseSector(uint8_t sector) {
    if (driver::flash_ops::validateSector(
            sector,
            static_cast<uint32_t>(sectorCount())
        ) != Status::Ok) {
      return Status::InvalidArg;
    }
    const Result<driver::flash_ops::G0b1PageLocation> location =
        driver::flash_ops::g0b1PageForIndex(
            static_cast<uint32_t>(sector),
            dualBankEnabled(),
            banksSwapped()
        );
    if (!location.ok()) {
      return location.status();
    }
    unlock();
    Status st = waitIdle();
    if (st != Status::Ok) {
      lock();
      return st;
    }
    reg::modify(
        FLASH->CR,
        FLASH_CR_PER | FLASH_CR_PNB | FLASH_CR_BKER,
        FLASH_CR_PER | (location.value().pageNumber << FLASH_CR_PNB_Pos) |
            (location.value().bank != 0U ? FLASH_CR_BKER : 0U)
    );
    reg::set(FLASH->CR, FLASH_CR_STRT);
    st = waitIdle();
    reg::clear(FLASH->CR, FLASH_CR_PER | FLASH_CR_PNB | FLASH_CR_BKER);
    lock();
    return st;
  }

  [[nodiscard]] size_t sectorSize(uint8_t sector) const {
    return sector < sectorCount() ? driver::flash_ops::G0b1Geometry::PAGE_SIZE
                                  : 0U;
  }

  [[nodiscard]] uint8_t sectorCount() const {
    return static_cast<uint8_t>(driver::flash_ops::G0b1Geometry::PAGE_COUNT);
  }
};

static_assert(IFlash<InternalFlash>, "InternalFlash must model driver::IFlash");

}  // namespace stm32g0
}  // namespace driver
