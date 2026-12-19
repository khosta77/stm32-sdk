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

struct G0b1PageLocation {
  uint32_t logicalPage;
  uint32_t bank;
  uint32_t pageNumber;
  uint32_t address;
};

constexpr Result<G0b1PageLocation>
g0b1PageForAddress(uint32_t addr, bool dualBank, bool swapped) {
  if (addr < G0b1Geometry::BASE ||
      addr - G0b1Geometry::BASE >= G0b1Geometry::CAPACITY ||
      ((addr - G0b1Geometry::BASE) % G0b1Geometry::PAGE_SIZE) != 0U) {
    return Status::InvalidArg;
  }
  const uint32_t offset = addr - G0b1Geometry::BASE;
  const uint32_t logicalPage = offset / G0b1Geometry::PAGE_SIZE;
  if (!dualBank) {
    return G0b1PageLocation{logicalPage, 0U, logicalPage, addr};
  }
  constexpr uint32_t pagesPerBank = G0b1Geometry::PAGE_COUNT / 2U;
  const uint32_t logicalBank = logicalPage / pagesPerBank;
  const uint32_t pageNumber = logicalPage % pagesPerBank;
  const uint32_t physicalBank = swapped ? (1U - logicalBank) : logicalBank;
  return G0b1PageLocation{logicalPage, physicalBank, pageNumber, addr};
}

constexpr Result<G0b1PageLocation>
g0b1PageForIndex(uint32_t pageIndex, bool dualBank, bool swapped) {
  if (pageIndex >= G0b1Geometry::PAGE_COUNT) {
    return Status::InvalidArg;
  }
  return g0b1PageForAddress(
      G0b1Geometry::BASE + pageIndex * G0b1Geometry::PAGE_SIZE,
      dualBank,
      swapped
  );
}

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
