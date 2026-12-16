/*
 * Vector table for STM32G0B1xx devices (Cortex-M0+, ARMv6-M).
 *
 * Derived from startup_stm32g0b1xx.s of STMicroelectronics cmsis-device-g0
 * (commit 7c77b7cbcee497dfbb5cc08f9562a80515e78013), converted to the SDK's
 * C++ runtime conventions like the STM32F4 vector tables.
 */

#include "cortexm/exception-handlers.h"

extern "C" {

void __attribute__((weak)) Default_Handler(void);

void __attribute__((weak, alias("Default_Handler"))) WWDG_IRQHandler(void
);  // Window WatchDog
void __attribute__((weak, alias("Default_Handler"))) PVD_VDDIO2_IRQHandler(void
);  // PVD through EXTI line 16, PVM through EXTI line 34
void __attribute__((weak, alias("Default_Handler"))) RTC_TAMP_IRQHandler(void
);  // RTC through the EXTI line
void __attribute__((weak, alias("Default_Handler"))) FLASH_IRQHandler(void
);  // FLASH
void __attribute__((weak, alias("Default_Handler"))) RCC_CRS_IRQHandler(void
);  // RCC and CRS
void __attribute__((weak, alias("Default_Handler"))) EXTI0_1_IRQHandler(void
);  // EXTI Line 0 and 1
void __attribute__((weak, alias("Default_Handler"))) EXTI2_3_IRQHandler(void
);  // EXTI Line 2 and 3
void __attribute__((weak, alias("Default_Handler"))) EXTI4_15_IRQHandler(void
);  // EXTI Line 4 to 15
void __attribute__((weak, alias("Default_Handler"))) USB_UCPD1_2_IRQHandler(void
);  // USB, UCPD1 and UCPD2
void __attribute__((weak, alias("Default_Handler"))) DMA1_Channel1_IRQHandler(
    void
);  // DMA1 Channel 1
void __attribute__((weak, alias("Default_Handler"))) DMA1_Channel2_3_IRQHandler(
    void
);  // DMA1 Channel 2 and 3
void __attribute__((weak, alias("Default_Handler")))
DMA1_Ch4_7_DMA2_Ch1_5_DMAMUX1_OVR_IRQHandler(void
);  // DMA1 Ch4-7, DMA2 Ch1-5, DMAMUX1 overrun
void __attribute__((weak, alias("Default_Handler"))) ADC1_COMP_IRQHandler(void
);  // ADC1, COMP1, COMP2, COMP3
void __attribute__((weak, alias("Default_Handler")))
TIM1_BRK_UP_TRG_COM_IRQHandler(void
);  // TIM1 Break, Update, Trigger and Commutation
void __attribute__((weak, alias("Default_Handler"))) TIM1_CC_IRQHandler(void
);  // TIM1 Capture Compare
void __attribute__((weak, alias("Default_Handler"))) TIM2_IRQHandler(void
);  // TIM2
void __attribute__((weak, alias("Default_Handler"))) TIM3_TIM4_IRQHandler(void
);  // TIM3 and TIM4
void __attribute__((weak, alias("Default_Handler"))) TIM6_DAC_LPTIM1_IRQHandler(
    void
);  // TIM6, DAC and LPTIM1
void __attribute__((weak, alias("Default_Handler"))) TIM7_LPTIM2_IRQHandler(void
);  // TIM7 and LPTIM2
void __attribute__((weak, alias("Default_Handler"))) TIM14_IRQHandler(void
);  // TIM14
void __attribute__((weak, alias("Default_Handler"))) TIM15_IRQHandler(void
);  // TIM15
void __attribute__((weak, alias("Default_Handler"))) TIM16_FDCAN_IT0_IRQHandler(
    void
);  // TIM16 and FDCAN1/2 IT0
void __attribute__((weak, alias("Default_Handler"))) TIM17_FDCAN_IT1_IRQHandler(
    void
);  // TIM17 and FDCAN1/2 IT1
void __attribute__((weak, alias("Default_Handler"))) I2C1_IRQHandler(void
);  // I2C1
void __attribute__((weak, alias("Default_Handler"))) I2C2_3_IRQHandler(void
);  // I2C2 and I2C3
void __attribute__((weak, alias("Default_Handler"))) SPI1_IRQHandler(void
);  // SPI1
void __attribute__((weak, alias("Default_Handler"))) SPI2_3_IRQHandler(void
);  // SPI2 and SPI3
void __attribute__((weak, alias("Default_Handler"))) USART1_IRQHandler(void
);  // USART1
void __attribute__((weak, alias("Default_Handler"))) USART2_LPUART2_IRQHandler(
    void
);  // USART2 and LPUART2
void __attribute__((weak, alias("Default_Handler")))
USART3_4_5_6_LPUART1_IRQHandler(void);  // USART3-6 and LPUART1
void __attribute__((weak, alias("Default_Handler"))) CEC_IRQHandler(void
);  // CEC

extern unsigned int _estack;

typedef void (*const pHandler)(void);

__attribute__((section(".isr_vector"), used)) pHandler __isr_vectors[] = {
    reinterpret_cast<void (*)(void)>(&_estack),
    Reset_Handler,
    NMI_Handler,
    HardFault_Handler,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    SVC_Handler,
    nullptr,
    nullptr,
    PendSV_Handler,
    SysTick_Handler,
    WWDG_IRQHandler,
    PVD_VDDIO2_IRQHandler,
    RTC_TAMP_IRQHandler,
    FLASH_IRQHandler,
    RCC_CRS_IRQHandler,
    EXTI0_1_IRQHandler,
    EXTI2_3_IRQHandler,
    EXTI4_15_IRQHandler,
    USB_UCPD1_2_IRQHandler,
    DMA1_Channel1_IRQHandler,
    DMA1_Channel2_3_IRQHandler,
    DMA1_Ch4_7_DMA2_Ch1_5_DMAMUX1_OVR_IRQHandler,
    ADC1_COMP_IRQHandler,
    TIM1_BRK_UP_TRG_COM_IRQHandler,
    TIM1_CC_IRQHandler,
    TIM2_IRQHandler,
    TIM3_TIM4_IRQHandler,
    TIM6_DAC_LPTIM1_IRQHandler,
    TIM7_LPTIM2_IRQHandler,
    TIM14_IRQHandler,
    TIM15_IRQHandler,
    TIM16_FDCAN_IT0_IRQHandler,
    TIM17_FDCAN_IT1_IRQHandler,
    I2C1_IRQHandler,
    I2C2_3_IRQHandler,
    SPI1_IRQHandler,
    SPI2_3_IRQHandler,
    USART1_IRQHandler,
    USART2_LPUART2_IRQHandler,
    USART3_4_5_6_LPUART1_IRQHandler,
    CEC_IRQHandler,
};

void __attribute__((section(".after_vectors"))) Default_Handler(void) {
#if defined(DEBUG)
  __DEBUG_BKPT();
#endif
  while (1) {
  }
}

}  // extern "C"
