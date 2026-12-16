# Демо 2: контроллер стенда с переносимыми ADC/PWM (черновик статьи)

Статус: контракты, хост-тесты и прикладная QEMU-проверка автоматизированы;
измерения ADC/PWM на реальных сигналах — аппаратная проверка (`HIL-PER`).

## Состав

- Интерфейсы `driver.adc` / `driver.pwm` и реализации F4/G0
  (`sdk/drivers/include/driver/stm32f4/adc.cppm` и др.); хост-контракт
  `tests/host/test_adc_pwm_contract.cpp` покрывает неверный канал, таймаут,
  недопустимый duty и отсутствующую роль.
- Разводка стенда G0: потенциометр PA4 (ADC_IN4), LED0 PA5 (TIM2_CH1 AF2),
  LED1 PC7 (TIM3_CH2 AF1); F4 — USART2 PA2/PA3 и светодиоды Discovery.
- Прикладной сценарий команд по UART общий с группой `examples/printer` и
  проверяется в QEMU (`netduinoplus2`) через `qemu/netduinoplus2.toml`.

```bash
stmtool project create stand-f4 --chip STM32F407VG --template blink
stmtool project create stand-g0 --chip STM32G0B1CC --template g0-blink
cd examples/printer/src/projects/display && stmtool qemu
```

Черновик статьи дополняется реальными логами стенда после `HIL-PER`.
