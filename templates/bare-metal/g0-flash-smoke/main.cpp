#include <cstddef>
#include <cstdint>
#include <span>
#include "cmsis/stm32g0xx.h"
#include "storage/project_layout.hpp"

import driver.types;
import driver.stm32g0.flash;
import driver.stm32g0.clock;

using driver::Status;
using driver::stm32g0::InternalFlash;

int main() {
  (void) driver::stm32g0::configureHsi16();
  const uint32_t storageBase =
      storage::layout::g0b1ccTwoSlotLayout.base +
      storage::layout::g0b1ccTwoSlotLayout.regions[3].offset;
  const uint8_t page = static_cast<uint8_t>(
      storage::layout::g0b1ccTwoSlotLayout.regions[3].offset / 2048U
  );
  InternalFlash flash;
  (void) flash.eraseSector(page);
  const uint8_t data[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  (void) flash.write(storageBase + 16U, std::span<const uint8_t>{data, 8});
  uint8_t readback[8]{};
  (void) flash.read(storageBase + 16U, std::span<uint8_t>{readback, 8});
  for (;;) {
    __NOP();
  }
}
