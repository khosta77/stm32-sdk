cmake_minimum_required(VERSION 3.28)

set(STM32_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../../../sdk" CACHE PATH "Path to STM32 SDK")
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${STM32_SDK}/cmake/stm32_toolchain.cmake CACHE FILEPATH "Toolchain file")
endif()

project(f407_hil LANGUAGES C CXX)
include(${STM32_SDK}/cmake/stm32_sdk.cmake)

add_executable(f407_hil.elf src/main.cpp)
target_link_libraries(f407_hil.elf PRIVATE
    stm32_core stm32_hal stm32_drivers stm32_testing stm32_hil stm32_link)
set(HIL_BUILD_ID "f4hil001" CACHE STRING "Build id emitted in RTT events")
target_compile_definitions(f407_hil.elf PRIVATE
    HIL_BUILD_ID="${HIL_BUILD_ID}")
target_link_options(f407_hil.elf PRIVATE -Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/f407_hil.map)
add_custom_command(TARGET f407_hil.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:f407_hil.elf> ${CMAKE_CURRENT_BINARY_DIR}/f407_hil.bin)
