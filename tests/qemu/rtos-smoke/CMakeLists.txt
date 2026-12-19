cmake_minimum_required(VERSION 3.28)

set(STM32_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../../sdk" CACHE PATH "Path to STM32 SDK")
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${STM32_SDK}/cmake/stm32_toolchain.cmake CACHE FILEPATH "Toolchain file")
endif()

project(rtos_smoke LANGUAGES C CXX)
include(${STM32_SDK}/cmake/stm32_sdk.cmake)

function(add_rtos_smoke target)
    add_executable(${target}.elf src/main.cpp)
    target_link_libraries(${target}.elf PRIVATE
        stm32_core stm32_hal stm32_rtos stm32_drivers stm32_link)
endfunction()

add_rtos_smoke(rtos_smoke)
add_rtos_smoke(rtos_smoke_negative)
target_compile_definitions(rtos_smoke_negative.elf PRIVATE RTOS_SMOKE_NO_TASK=1)
