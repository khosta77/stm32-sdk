# Демо 1: общая библиотека телеметрии на G0 и F4 (черновик статьи)

Статус: исходники собираются офлайн; аппаратные показания TMP100 и UART-лог
на обеих платах **ещё не проверены** (`HIL-01`/`HIL-02`).

## Воспроизводимые части

- Общий протокол: `examples/printer/src/algorithms/uart_protocol/` (формат
  телеметрии и разбор G-code) используют G0-приложения `controller` и
  F4-приложение `display`.
- G0 TMP100 (верхний 0x4E на I2C1 PB8/PB9 AF6, нижний 0x4A — конфигом) и
  W25Q32 на общей SPI2. Прежний публичный G0-шаблон сенсоров удалён из
  каталога в v0.3; используйте примеры драйверов и host-тесты как справочник.
- F4 использует тот же модуль `sensor.tmp100` поверх `driver.stm32f4.i2c` и
  `driver.uart`. Хост-тесты покрывают драйверы (`tests/host/test_tmp100.cpp`,
  `tests/host/test_w25q32.cpp`, `tests/host/test_spi_transaction.cpp`).

```bash
stmtool project create g0-project --chip STM32G0B1CC --template blink
cd g0-project && stmtool build
```

Ожидаемый UART-лог (снять на железе): `TELEMETRY mv=3300`. Черновик
дополнить реальным логом, ревизией SDK и платы.
