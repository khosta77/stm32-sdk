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
- Переносимая логика контроллера: чтение ADC канала 4, перевод 0..4095 в
  duty 0..100 % и настройка PWM 1 кГц через `driver::stm32g0::{Adc,Pwm}` или
  `driver::stm32f4::{Adc,Pwm}`. G0: PA4 (потенциометр) и PA5 (TIM2_CH1 LED0);
  F4: ADC1 канал 4 и PD12 (TIM4_CH1).
- Прикладной сценарий проверяется host-тестом
  `tests/host/test_stand_controller.cpp` (границы ADC->PWM 0/2048/4095,
  таймаут и неверный канал). Прежний публичный шаблон этого демо удалён из
  каталога в v0.3; добавьте контроллер в проект из `--template blink` или
  используйте host-тест как справочник интеграции. Сетевой QEMU-сценарий
  остаётся у `examples/printer` display.

```bash
cd examples/printer/src/projects/display && stmtool qemu
```

Черновик статьи дополняется реальными логами стенда после `HIL-PER`.
