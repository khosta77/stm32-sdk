# Семейство STM32G0

Bring-up цель: `STM32G0B1CC` (LQFP-48, 256 КиБ flash, 144 КиБ SRAM,
Cortex-M0+). FPU отсутствует. SDK регистрирует только этот вариант остальные
комбинации корпуса/flash G0B1 отклоняются файлом семейства до проверки.

## Источник и версия

- Заголовки CMSIS Device, `system_stm32g0xx.c` и список векторов взяты из
  [`cmsis-device-g0`](https://github.com/STMicroelectronics/cmsis-device-g0),
  коммит `7c77b7cbcee497dfbb5cc08f9562a80515e78013`. Лицензия лежит в
  `sdk/hal/stm32g0/LICENSE-ST.md`.
- Заголовки ARM CMSIS Core — копия CMSIS 5.1 SDK в
  `sdk/core/include/cmsis/`.

## Карта памяти

- Flash: `0x08000000`, 256 КиБ.
- SRAM: `0x20000000`, 144 КиБ.
- CCM RAM отсутствует.

`mem.ld.in` использует общий `sections.ld`; `.isr_vector` начинается с
`0x08000000` и содержит 16 исключений Cortex-M0+ и 31 внешнее прерывание (до
`CEC_IRQn`).

## Флаги ядра и startup

`-mcpu=cortex-m0plus -mthumb` выбирает ARMv6-M. `initialize-hardware.cpp`
записывает `SCB->VTOR`, если заголовок устройства объявляет
`__VTOR_PRESENT` (для STM32G0 это так). У Cortex-M0+ нет ITM/SWO;
`STM32_CORE_HAS_ITM` равен `n` в сгенерированном фрагменте Kconfig, поэтому
ITM-бэкенд логов недоступен.

## Тактирование и профиль платы

У платы G0 нет внешнего кварца HSE; базовая частота — HSI 16 МГц, PLL
настраивается приложением при необходимости
(`sdk/drivers/include/driver/stm32g0/clock.cppm`). USART1 на PA9/PA10 (AF1),
светодиоды PA5/PC7, кнопка USER на PC13. PA13/PA14 остаются SWD и не
переназначаются профилями платы.

## Документация

См. [Datasheets](datasheets.md) и `stm32g0-dev-board/docs/stm32-sdk.md` в
репозитории платы.
