# STM32G0 family

Bring-up target: `STM32G0B1CC` (LQFP-48, 256 KiB flash, 144 KiB SRAM,
Cortex-M0+). No FPU. The SDK only registers this one variant; other G0B1
package/flash combinations are rejected by the family file until verified.

## Source and version

- Vendor CMSIS device headers, `system_stm32g0xx.c` and the vector list come
  from STMicroelectronics [`cmsis-device-g0`](https://github.com/STMicroelectronics/cmsis-device-g0),
  commit `7c77b7cbcee497dfbb5cc08f9562a80515e78013`. The license is kept in
  `sdk/hal/stm32g0/LICENSE-ST.md`.
- ARM CMSIS Core headers are the SDK's `CMSIS 5.1` copy under
  `sdk/core/include/cmsis/`.

## Memory layout

- Flash: `0x08000000`, 256 KiB.
- SRAM: `0x20000000`, 144 KiB.
- No CCM RAM.

`mem.ld.in` uses the common `sections.ld`; `.isr_vector` starts at
`0x08000000` and contains the 16 Cortex-M0+ exceptions plus 31 external
interrupts (up to `CEC_IRQn`).

## Core flags and startup

`-mcpu=cortex-m0plus -mthumb` selects ARMv6-M. `initialize-hardware.cpp`
writes `SCB->VTOR` when the device header declares `__VTOR_PRESENT`, which is
true for STM32G0. The Cortex-M0+ has no ITM/SWO; `STM32_CORE_HAS_ITM` is `n`
in the generated Kconfig fragment, so the ITM log backend is unavailable.

## Clocks and board profile

The G0 board has no HSE crystal; start from HSI 16 MHz and configure PLL in
the application when needed (`sdk/drivers/include/driver/stm32g0/clock.cppm`).
USART1 is on PA9/PA10 (AF1), LEDs on PA5/PC7, USER button on PC13. PA13/PA14
remain SWD and are never reassigned by board profiles.

## Datasheets

See [Datasheets](datasheets.md) and
`stm32g0-dev-board/docs/stm32-sdk.md` in the board repository.
