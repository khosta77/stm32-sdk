module;
#include <cstdint>
export module driver.reg;

export namespace driver::reg {

inline void set(volatile uint32_t &reg, uint32_t bits) {
  reg |= bits;
}

inline void clear(volatile uint32_t &reg, uint32_t bits) {
  reg &= ~bits;
}

[[nodiscard]] inline bool read(volatile uint32_t &reg, uint32_t bits) {
  return (reg & bits) != 0;
}

[[nodiscard]] inline uint32_t get(volatile uint32_t &reg) {
  return reg;
}

inline void write(volatile uint32_t &reg, uint32_t val) {
  reg = val;
}

inline void modify(volatile uint32_t &reg, uint32_t clrMask, uint32_t setMask) {
  reg = (reg & ~clrMask) | setMask;
}

[[nodiscard]] inline uint8_t get8(volatile uint8_t &reg) {
  return reg;
}

inline void write8(volatile uint8_t &reg, uint8_t val) {
  reg = val;
}

[[nodiscard]] inline uint32_t positionVal(uint32_t val) {
  uint32_t pos = 0;
  while (pos < 32 && !(val & (1U << pos))) {
    ++pos;
  }
  return pos;
}

}  // namespace driver::reg
