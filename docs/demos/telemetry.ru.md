# Демо 1: общая библиотека телеметрии на G0 и F4 (черновик статьи)

Статус: исходники собираются офлайн; аппаратные показания TMP100 и UART-лог
на обеих платах **ещё не проверены** (`HIL-01`/`HIL-02`).

## Воспроизводимые части

- Общий протокол: `examples/printer/src/algorithms/uart_protocol/` (формат
  телеметрии и разбор G-code) используют G0-приложения `controller` и
  F4-приложение `display`.
- G0 TMP100 (верхний 0x4E на I2C1 PB8/PB9 AF6, нижний 0x4A — конфигом) и
  W25Q32 на общей SPI2: `templates/bare-metal/g0-sensors/` (собран для
  STM32G0B1CC с `CONFIG_STM32_USE_SENSOR_TMP100=y`, `MPU6050/SSD1306=n`).
- F4 использует тот же модуль `sensor.tmp100` поверх `driver.stm32f4.i2c` и
  `driver.uart`; хост-тест драйвера — `tests/host/test_tmp100.cpp`.

```bash
stmtool project create g0-temp --chip STM32G0B1CC --template g0-sensors
cd g0-temp && stmtool build
```

Ожидаемый UART-лог (снять на железе): `TELEMETRY mv=3300`. Черновик
дополнить реальным логом, ревизией SDK и платы.
