# Demo 2: stand controller with portable ADC/PWM (draft article)

Status: contracts, host tests and QEMU application check are automated;
ADC/PWM measurements on real signals remain hardware checks (`HIL-PER`).

## Building blocks

- `driver.adc` / `driver.pwm` interfaces with F4 and G0 implementations
  (`sdk/drivers/include/driver/stm32f4/adc.cppm` etc.); host contract tests in
  `tests/host/test_adc_pwm_contract.cpp` cover wrong channel, timeout, invalid
  duty and missing role.
- G0 stand wiring: potentiometer PA4 (ADC_IN4), LED0 PA5 (TIM2_CH1 AF2),
  LED1 PC7 (TIM3_CH2 AF1); F4 stand wiring uses USART2 PA2/PA3 and Discovery
  LEDs.
- Application-level command scenario over UART is shared with the example
  group (`examples/printer`) and checked in QEMU (`netduinoplus2`) through
  `qemu/netduinoplus2.toml`.

```bash
stmtool project create stand-f4 --chip STM32F407VG --template blink
stmtool project create stand-g0 --chip STM32G0B1CC --template g0-blink
cd examples/printer/src/projects/display && stmtool qemu
```

## Article outline (draft)

Explain the role binding (`adc`, `pwm`), adding a new board profile, and the
boundary between emulated UART command flow and real ADC/PWM measurements.
Include one hardware log per board when `HIL-PER` is run.
