module;
#include <cstdint>
#include "cmsis/stm32g0xx.h"
export module driver.stm32g0.clock;

import driver.reg;
import driver.types;

export namespace driver {
namespace stm32g0 {

inline constexpr uint32_t HSI_CLOCK_HZ = 16000000U;
inline constexpr uint32_t PLL64_CLOCK_HZ = 64000000U;

[[nodiscard]] inline uint32_t getApb1Clock() {
  uint32_t ppre = (reg::get(RCC->CFGR) >> RCC_CFGR_PPRE_Pos) & 0x7U;
  uint32_t div = (ppre < 4U) ? 1U : (2U << (ppre - 4U));
  return SystemCoreClock / div;
}

[[nodiscard]] inline uint32_t getApb2Clock() {
  uint32_t ppre = (reg::get(RCC->CFGR) >> RCC_CFGR_PPRE_Pos) & 0x7U;
  uint32_t div = (ppre < 4U) ? 1U : (2U << (ppre - 4U));
  return SystemCoreClock / div;
}

[[nodiscard]] inline uint32_t getTimeoutLoops() {
  return SystemCoreClock / 10U;
}

[[nodiscard]] inline uint32_t getTimerClock(TIM_TypeDef &) {
  const uint32_t ppre = (reg::get(RCC->CFGR) >> RCC_CFGR_PPRE_Pos) & 0x7U;
  const uint32_t div = (ppre < 4U) ? 1U : (2U << (ppre - 4U));
  const uint32_t pclk = SystemCoreClock / div;
  return (div == 1U) ? pclk : pclk * 2U;
}

// Select HSISYS /1 (16 MHz) as SYSCLK with AHB/APB prescalers at /1.
// No HSE crystal exists on the G0 board, so this is the base profile.
inline Status configureHsi16() {
  reg::modify(RCC->CR, RCC_CR_HSIDIV, 0U);
  reg::set(RCC->CR, RCC_CR_HSION);
  for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
    if (reg::read(RCC->CR, RCC_CR_HSIRDY)) {
      break;
    }
    if (i + 1U == n) {
      return Status::Timeout;
    }
  }
  reg::modify(RCC->CFGR, RCC_CFGR_SW, RCC_CFGR_SW_HSISYS);
  for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
    if ((reg::get(RCC->CFGR) & RCC_CFGR_SWS) == RCC_CFGR_SWS_HSISYS) {
      SystemCoreClock = HSI_CLOCK_HZ;
      return Status::Ok;
    }
  }
  return Status::Timeout;
}

[[nodiscard]] inline Status configurePll64FromHsi16() {
  if (!reg::read(RCC->CR, RCC_CR_HSIRDY)) {
    return Status::Timeout;
  }
  reg::clear(RCC->CR, RCC_CR_PLLON);
  for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
    if (!reg::read(RCC->CR, RCC_CR_PLLRDY)) {
      break;
    }
    if (i + 1U == n) {
      return Status::Timeout;
    }
  }
  reg::write(
      RCC->PLLCFGR,
      RCC_PLLCFGR_PLLREN | (1U << RCC_PLLCFGR_PLLR_Pos) |
          (8U << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLSRC_HSI
  );
  reg::set(RCC->CR, RCC_CR_PLLON);
  for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
    if (reg::read(RCC->CR, RCC_CR_PLLRDY)) {
      break;
    }
    if (i + 1U == n) {
      return Status::Timeout;
    }
  }
  reg::modify(FLASH->ACR, FLASH_ACR_LATENCY_Msk, 2U);
  reg::modify(RCC->CFGR, RCC_CFGR_SW, RCC_CFGR_SW_PLLRCLK);
  for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
    if ((reg::get(RCC->CFGR) & RCC_CFGR_SWS) == RCC_CFGR_SWS_PLLRCLK) {
      SystemCoreClock = PLL64_CLOCK_HZ;
      return Status::Ok;
    }
  }
  return Status::Timeout;
}

}  // namespace stm32g0
}  // namespace driver
