module;
#include <cstddef>
#include <cstdint>
#include <span>
export module driver.flash_ops;

import driver.types;

export namespace driver::flash_ops {

struct G0b1Geometry {
  static constexpr uint32_t BASE = 0x08000000U;
  static constexpr uint32_t CAPACITY = 256U * 1024U;
  static constexpr uint32_t PAGE_SIZE = 2048U;
  static constexpr uint32_t PAGE_COUNT = CAPACITY / PAGE_SIZE;
  static constexpr uint32_t WRITE_GRANULARITY = 8U;
};

using driver::Status;

inline Status
validateRead(uint32_t addr, size_t len, uint32_t base, uint32_t capacity) {
  if (len == 0) {
    return Status::Ok;
  }
  if (addr < base || addr - base >= capacity ||
      len > capacity - (addr - base)) {
    return Status::InvalidArg;
  }
  return Status::Ok;
}

inline Status validateErasePage(
    uint32_t addr,
    uint32_t base,
    uint32_t capacity,
    uint32_t pageSize
) {
  if (addr < base || addr - base >= capacity ||
      ((addr - base) % pageSize) != 0) {
    return Status::InvalidArg;
  }
  return Status::Ok;
}

inline Status validateWrite(
    uint32_t addr,
    size_t len,
    uint32_t base,
    uint32_t capacity,
    uint32_t granularity
) {
  if (len == 0) {
    return Status::Ok;
  }
  if (addr < base || addr - base >= capacity ||
      len > capacity - (addr - base)) {
    return Status::InvalidArg;
  }
  if ((addr % granularity) != 0 || (len % granularity) != 0) {
    return Status::InvalidArg;
  }
  return Status::Ok;
}

inline Status validateSector(uint8_t sector, uint32_t sectorCount) {
  if (sector >= sectorCount) {
    return Status::InvalidArg;
  }
  return Status::Ok;
}

}  // namespace driver::flash_ops
