cmake_minimum_required(VERSION 3.28)
project(stm32_sdk_host_tests LANGUAGES CXX)

# Host (x86) build of the CMSIS-free portable layer plus the reusable mock
# buses, so driver/sensor logic runs as native unit tests with no hardware
# (issues #34, #35). Built and executed inside the SDK Docker image, which
# provides g++-14 (C++20 module scanning needs GCC >= 14).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)  # gnu++20: mpu6050 uses __asm volatile("nop")

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

enable_testing()

# Same exception/RTTI dialect as the firmware build (#86). GCC stores it in
# every module BMI, so producer and consumer must agree or the import fails
# with "language dialect differs".
set(SDK_CXX_DIALECT_FLAGS
  -fno-exceptions
  -fno-rtti
  -fno-unwind-tables
  -fno-asynchronous-unwind-tables
)

get_filename_component(SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../sdk" ABSOLUTE)

add_library(sdk_portable STATIC)
target_sources(sdk_portable PUBLIC
  FILE_SET modules TYPE CXX_MODULES BASE_DIRS ${SDK} FILES
    ${SDK}/drivers/include/driver/types.cppm
    ${SDK}/drivers/include/driver/log.cppm
    ${SDK}/drivers/include/driver/circular_buffer.cppm
    ${SDK}/drivers/include/driver/interface/i_i2c.cppm
    ${SDK}/drivers/include/driver/interface/i_spi.cppm
    ${SDK}/drivers/include/driver/interface/i_uart.cppm
    ${SDK}/drivers/include/driver/interface/i_gpio.cppm
    ${SDK}/drivers/include/driver/interface/i_flash.cppm
    ${SDK}/drivers/include/driver/interface/i_crc.cppm
    ${SDK}/drivers/include/driver/interface/i_adc.cppm
    ${SDK}/drivers/include/driver/interface/i_pwm.cppm
    ${SDK}/drivers/include/driver/soft_crc.cppm
    ${SDK}/drivers/include/driver/flash_ops.cppm
    ${SDK}/system/include/system/work_queue.cppm
    ${SDK}/drivers/include/driver/spi_transaction.cppm
    ${SDK}/drivers/include/driver/w5500.cppm
    ${SDK}/storage/include/storage/geometry.cppm
    ${SDK}/storage/include/storage/partition.cppm
    ${SDK}/storage/include/storage/flash_device.cppm
    ${SDK}/sensors/include/sensor/imu.cppm
    ${SDK}/sensors/include/sensor/display.cppm
    ${SDK}/sensors/include/sensor/external_flash.cppm
    ${SDK}/sensors/accelerometers/mpu6050/mpu6050.cppm
    ${SDK}/sensors/displays/ssd1306/font5x7.cppm
    ${SDK}/sensors/displays/ssd1306/ssd1306.cppm
    ${SDK}/sensors/storage/w25q32/w25q32.cppm
    ${SDK}/sensors/temperature/tmp100/tmp100.cppm
    ${SDK}/testing/mock/mock_bus.cppm
)
target_compile_features(sdk_portable PUBLIC cxx_std_20)
target_include_directories(sdk_portable PUBLIC
  ${SDK}/drivers/include
  ${SDK}/core/include
  ${SDK}/storage/include
  ${SDK}/testing/include
)
target_compile_options(sdk_portable PUBLIC ${SDK_CXX_DIALECT_FLAGS})
target_compile_definitions(sdk_portable PUBLIC STM32_HOST_TESTS)
target_compile_options(sdk_portable PRIVATE -Wall -Wextra)

function(add_host_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE sdk_portable)
  target_compile_options(${name} PRIVATE -Wall -Wextra)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

add_host_test(test_result)
add_host_test(test_mock)
add_host_test(test_sensor_mock)
add_host_test(test_log)
add_host_test(test_circular_buffer)
add_host_test(test_w25q32)
add_host_test(test_ssd1306)
add_host_test(test_crc)
add_host_test(test_partition)
add_host_test(test_uart_contract)
add_host_test(test_hil_rtt)
add_host_test(test_hil_clock)
add_host_test(test_hil_uart)
add_host_test(test_gcode)
add_host_test(test_tmp100)
add_host_test(test_i2c_timing)
add_host_test(test_spi_transaction)
add_host_test(test_system_queue)
add_host_test(test_adc_pwm_contract)
add_host_test(test_stand_controller)
add_host_test(test_boot_layout)
add_host_test(test_flash_ops)
add_host_test(test_w5500)
target_include_directories(test_gcode PRIVATE ${SDK}/../examples/printer/src/algorithms/uart_protocol)
target_sources(test_gcode PRIVATE ${SDK}/../examples/printer/src/algorithms/uart_protocol/uart_protocol.cpp)
