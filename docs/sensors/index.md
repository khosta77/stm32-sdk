# Sensors overview

The SDK ships drivers for three sensors. Each
sensor implements an interface from `sdk/sensors/include/sensor/` and is built
as part of the `stm32_sensors` library.

| Sensor | Bus | Module | Interface |
|--------|-----|--------|-----------|
| [MPU6050](mpu6050.md) | I2C | `sensor.mpu6050` | `ISensor`-like (custom struct) |
| [SSD1306](ssd1306.md) | I2C | `sensor.ssd1306` | `IDisplay` |
| [W25Q32](w25q32.md) | SPI | `sensor.w25q32` | `IExternalFlash` |

## Importing

```cpp
import sensor.mpu6050;
import sensor.ssd1306;
import sensor.w25q32;
```

## Shared interfaces

Interfaces live in `sdk/sensors/include/sensor/`:

- `display.cppm` — `IDisplay` (init, clear, setPixel, drawChar, drawText, flush, width, height).
- `external_flash.cppm` — `IExternalFlash` (init, read, writePage, eraseSector, chipErase, capacity, sectorSize, pageSize, jedecId).

When writing custom sensors, prefer implementing one of these interfaces so
your code is interchangeable with existing drivers.

## Reference usage

The public template catalog (`f4/blink`, `f4/blink-rtos`, `f4/unit-test-demo`,
`g0/blink`) no longer ships sensor demo projects. Use the driver snippets below
and the host tests under `tests/host/` as the integration reference.
