cmake_minimum_required(VERSION 3.28)
set(STM32_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../sdk" CACHE PATH "Path to STM32 SDK")
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${STM32_SDK}/cmake/stm32_toolchain.cmake CACHE FILEPATH "Toolchain file")
endif()
project(standalone_f4 LANGUAGES C CXX)
include(${STM32_SDK}/cmake/stm32_sdk.cmake)
set(STM32_APP "app" CACHE STRING "Application name")
add_executable(${STM32_APP}.elf app/${STM32_APP}/main.cpp)
target_link_libraries(${STM32_APP}.elf PRIVATE
    stm32_core stm32_hal stm32_drivers stm32_link)
target_link_options(${STM32_APP}.elf PRIVATE -Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/${STM32_APP}.map)
add_custom_command(TARGET ${STM32_APP}.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${STM32_APP}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${STM32_APP}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${STM32_APP}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${STM32_APP}.bin
)
