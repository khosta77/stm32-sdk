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
      FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR | FLASH_SR_SIZERR |
      FLASH_SR_PGSERR | FLASH_SR_MISERR | FLASH_SR_FASTERR;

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
        reg::write(FLASH->SR, FLASH_SR_EOP | ERROR_MASK);
        return reg::read(FLASH->SR, ERROR_MASK) ? Status::HardwareError
                                                : Status::Ok;
      }
    }
    return Status::Timeout;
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
    unlock();
    reg::set(FLASH->CR, FLASH_CR_PG);
    for (size_t i = 0; i < data.size(); ++i) {
      const uint32_t word = addr + static_cast<uint32_t>(i);
      if (i + 8 <= data.size()) {
        uint64_t value = 0;
        for (size_t b = 0; b < 8; ++b) {
          value |= static_cast<uint64_t>(data[i + b]) << (8U * b);
        }
        *reinterpret_cast<volatile uint64_t *>(
            addr + static_cast<uint32_t>(i)
        ) = value;
        i += 7;
      } else {
        volatile uint8_t *dst = reinterpret_cast<volatile uint8_t *>(word);
        *dst = data[i];
      }
      const Status st = waitIdle();
      if (st != Status::Ok) {
        reg::clear(FLASH->CR, FLASH_CR_PG);
        lock();
        return st;
      }
    }
    reg::clear(FLASH->CR, FLASH_CR_PG);
    lock();
    return Status::Ok;
  }

  [[nodiscard]] Status eraseSector(uint8_t sector) {
    if (driver::flash_ops::validateSector(
            sector,
            static_cast<uint32_t>(sectorCount())
        ) != Status::Ok) {
      return Status::InvalidArg;
    }
    const uint32_t addr = driver::flash_ops::G0b1Geometry::BASE +
                          static_cast<uint32_t>(sector) *
                              driver::flash_ops::G0b1Geometry::PAGE_SIZE;
    if (driver::flash_ops::validateErasePage(
            addr,
            driver::flash_ops::G0b1Geometry::BASE,
            driver::flash_ops::G0b1Geometry::CAPACITY,
            driver::flash_ops::G0b1Geometry::PAGE_SIZE
        ) != Status::Ok) {
      return Status::InvalidArg;
    }
    unlock();
    reg::clear(FLASH->CR, FLASH_CR_PER | FLASH_CR_PNB);
    reg::set(
        FLASH->CR,
        FLASH_CR_PER | (static_cast<uint32_t>(sector) << FLASH_CR_PNB_Pos)
    );
    reg::set(FLASH->CR, FLASH_CR_STRT);
    Status st = waitIdle();
    if (st == Status::Ok) {
      for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
        if (!reg::read(FLASH->SR, FLASH_SR_BSY1 | FLASH_SR_BSY2)) {
          break;
        }
        if (i + 1U == n) {
          st = Status::Timeout;
        }
      }
    }
    reg::clear(FLASH->CR, FLASH_CR_PER);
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
