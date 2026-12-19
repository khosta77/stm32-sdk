function(stm32g0_get_chip_info CHIP)
    string(TOUPPER ${CHIP} CHIP_UPPER)
    string(LENGTH "${CHIP_UPPER}" CHIP_LEN)

    if(CHIP_LEN LESS 11)
        message(FATAL_ERROR "Invalid STM32 chip name: ${CHIP} (expected e.g. STM32G0B1CC)")
    endif()

    string(SUBSTRING "${CHIP_UPPER}" 5 4 FAMILY)
    string(SUBSTRING "${CHIP_UPPER}" 9 1 PACKAGE_LETTER)
    string(SUBSTRING "${CHIP_UPPER}" 10 1 FLASH_LETTER)

    if(NOT FAMILY STREQUAL "G0B1")
        message(FATAL_ERROR "Unsupported STM32G0 family: ${FAMILY} (chip: ${CHIP})\n"
            "Supported: G0B1 (STM32G0B1CC only)")
    endif()

    if(NOT FLASH_LETTER STREQUAL "C" OR NOT PACKAGE_LETTER STREQUAL "C")
        message(FATAL_ERROR "Unsupported STM32G0B1 variant: ${CHIP}\n"
            "Registered variant: STM32G0B1CC (256 KiB flash, LQFP-48)")
    endif()

    set(FLASH "256K")
    set(RAM "144K")
    set(CCM "0K")
    set(DEFINE "STM32G0B1xx")
    set(VECTORS "vectors_stm32g0b1xx.cpp")

    # Cortex-M0+ has no FPU; ignore STM32_FLOAT_ABI from the Kconfig choice.
    set(ARCH_FLAGS "-mcpu=cortex-m0plus;-mthumb")

    set(STM32_FLASH_SIZE ${FLASH} PARENT_SCOPE)
    set(STM32_RAM_SIZE ${RAM} PARENT_SCOPE)
    set(STM32_CCM_SIZE ${CCM} PARENT_SCOPE)
    set(STM32_DEFINE ${DEFINE} PARENT_SCOPE)
    set(STM32_VECTORS_FILE ${VECTORS} PARENT_SCOPE)
    set(STM32_ARCH_FLAGS "${ARCH_FLAGS}" PARENT_SCOPE)
    set(STM32_FAMILY_ID "stm32g0" PARENT_SCOPE)
    set(STM32_SYSTEM_FILE "system_stm32g0xx.cpp" PARENT_SCOPE)

    message(STATUS "STM32 chip: ${CHIP}")
    message(STATUS "  Flash: ${FLASH}, RAM: ${RAM}, CCM: ${CCM}")
    message(STATUS "  Define: ${DEFINE}, Vectors: ${VECTORS}")
    message(STATUS "  Core: Cortex-M0+ (ARMv6-M)")
endfunction()
