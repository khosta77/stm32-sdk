# Family-specific driver modules for STM32G0 (bring-up: STM32G0B1CC).
#
# Order matters: a module must be listed after every module it imports.
set(STM32_DRIVER_FAMILY_MODULES
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/clock.cppm
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/gpio.cppm
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/uart.cppm
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/i2c.cppm
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/spi.cppm
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/adc.cppm
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/pwm.cppm
    ${_STM32_SDK_DIR}/drivers/include/driver/stm32g0/flash.cppm
)
