#ifndef STM32_SDK_STORAGE_PROJECT_LAYOUT_HPP
#define STM32_SDK_STORAGE_PROJECT_LAYOUT_HPP

#include <cstddef>
#include <cstdint>

namespace storage::layout {

struct Region {
  const char *name;
  uint32_t offset;
  uint32_t size;
  uint32_t alignment;
};

struct Layout {
  uint32_t base;
  uint32_t capacity;
  Region regions[4];
  size_t count;
};

enum class LayoutError : uint8_t {
  Ok,
  Overlap,
  OutOfCapacity,
  Misaligned,
  Empty,
};

inline constexpr Layout g0b1ccTwoSlotLayout{
    0x08000000U,
    256U * 1024U,
    {
        {"boot", 0U, 32U * 1024U, 2048U},
        {"app-a", 32U * 1024U, 96U * 1024U, 2048U},
        {"app-b", 128U * 1024U, 96U * 1024U, 2048U},
        {"storage", 224U * 1024U, 32U * 1024U, 2048U},
    },
    4U,
};

inline constexpr Layout g0b1ccDirectLayout{
    0x08000000U,
    256U * 1024U,
    {{"firmware", 0U, 256U * 1024U, 2048U}},
    1U,
};

inline constexpr LayoutError validate(const Layout &layout) {
  if (layout.count == 0 || layout.count > 4) {
    return LayoutError::Empty;
  }
  for (size_t i = 0; i < layout.count; ++i) {
    const Region &r = layout.regions[i];
    if (r.alignment == 0U || (r.offset % r.alignment) != 0U) {
      return LayoutError::Misaligned;
    }
    if (r.offset > layout.capacity || r.size > layout.capacity - r.offset) {
      return LayoutError::OutOfCapacity;
    }
    for (size_t j = i + 1; j < layout.count; ++j) {
      const Region &o = layout.regions[j];
      if (r.offset < o.offset + o.size && o.offset < r.offset + r.size) {
        return LayoutError::Overlap;
      }
    }
  }
  return LayoutError::Ok;
}

}  // namespace storage::layout

#endif  // STM32_SDK_STORAGE_PROJECT_LAYOUT_HPP
