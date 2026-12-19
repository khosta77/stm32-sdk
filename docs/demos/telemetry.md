# Demo 1: shared telemetry library across G0 and F4 (draft article)

Status: sources build offline; hardware TMP100 readings and UART capture on
both boards are **not yet verified** (`HIL-01`/`HIL-02`).

## Reproducible pieces

- Shared protocol: `examples/printer/src/algorithms/uart_protocol/` (telemetry
  formatting and G-code parsing) is used by the G0 `controller` apps and the F4
  `display` app.
- G0 TMP100 source (top sensor 0x4E on I2C1 PB8/PB9 AF6, bottom 0x4A via
  config) plus W25Q32 on shared SPI2. A firmware prints the real TMP100 reading
  or error over USART1 (PA9/PA10, FT232RL J301), reads the 12-bit value in m°C
  and reports initialization/read failures instead of a fixed string.
- F4 equivalent uses the same `sensor.tmp100` module over `driver.stm32f4.i2c`
  and `driver.uart`. Host tests cover the drivers (`tests/host/test_tmp100.cpp`,
  `tests/host/test_w25q32.cpp`, `tests/host/test_spi_transaction.cpp`). The
  former public G0 sensor template was removed from the catalog in v0.3; use
  the driver snippets and host tests as the reference, and create projects from
  `--template blink`.

```bash
stmtool project create g0-project --chip STM32G0B1CC --template blink
cd g0-project && stmtool build
stmtool project create f4-temp --chip STM32F407VG --template blink
```

## Expected UART log (to be captured on hardware)

```text
TMP100 t_mC=25000 raw=0x1900 init=0
```

or on a sensor/bus error (`Status` numeric value):

```text
TMP100 error read=3 init=0
```

The same library formats telemetry on both projects; only the board UART/I2C
bindings and TMP100 address config differ. The draft should quote the captured
log and the SDK/board revision once hardware is available.
