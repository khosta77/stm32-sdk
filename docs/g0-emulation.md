# G0 emulation coverage (EMU-01)

Checked on 15.12.2026: `qemu-system-arm 11.1.3` supports `microbit`,
`netduino2`, `netduinoplus2`, `olimex-stm32-h405`, `stm32vldiscovery` — there
is no STM32G0 machine. `renode` is not installed in this environment
(`which renode` → not found), so the G0 smoke ELF could not be loaded into
Renode here; this is the reproducible blocker.

| Feature | Host build | QEMU | Renode | Hardware |
| --- | --- | --- | --- | --- |
| G0B1CC ELF/startup/vectors | yes (`g0-blink`, `g0-uart-smoke`, `g0-rtos-smoke`, `g0-sensors`, `g0-flash-smoke`, `g0-network`) | unsupported (no machine) | not run (renode absent) | pending (`HIL-01`) |
| HSI/PLL clock, GPIO | build yes | unsupported | not run | pending |
| USART1 console/loopback | build yes, host contract test | unsupported | not run | pending |
| FreeRTOS ARM_CM0 | build yes | unsupported | not run | pending |
| I2C1/TMP100, SPI2/W25Q32/W5500 | build yes, host tests | unsupported | not run | pending (`HIL-02`, `HIL-NET`) |
| Internal flash erase/write | build yes, host range tests | unsupported | not run | pending (`HIL-BOOT`) |

## Decision

Keep `netduinoplus2` QEMU as the F4 application-level emulation target and
treat G0 emulation as a separate effort. Renode's `stm32g0.repl` model
declares a Cortex-M0 CPU (not M0+) and is not installed in the offline
runner; a reproducible attempt requires pinning Renode and a platform script
for this board. If application-level G-code/UART testing on G0 is needed
before hardware, prefer adding a small QEMU STM32G0B1 model or using the F4
project for shared-library QEMU checks (`QEMU-03` already runs the same
G-code handler on F4).
