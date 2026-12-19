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
- Portable controller behavior: read ADC channel 4, map 0..4095 to 0..100 %
  duty and configure 1 kHz PWM through `driver::stm32g0::{Adc,Pwm}` or
  `driver::stm32f4::{Adc,Pwm}`. G0 binds PA4 (potentiometer) and PA5
  (TIM2_CH1 LED0); F4 binds ADC1 channel 4 and PD12 (TIM4_CH1).
- The application scenario is checked on host with
  `tests/host/test_stand_controller.cpp` (ADC->PWM mapping boundaries
  0/2048/4095, timeout and invalid channel handling). The former public
  template for this demo was removed from the catalog in v0.3; add the
  controller to a project created from `--template blink` or use the host test
  as the integration reference. The QEMU network demo remains
  `examples/printer` display.

```bash
cd examples/printer/src/projects/display && stmtool qemu
```

## Article outline (draft)

Explain the role binding (`adc`, `pwm`), adding a new board profile, and the
boundary between emulated UART command flow and real ADC/PWM measurements.
Include one hardware log per board when `HIL-PER` is run.
