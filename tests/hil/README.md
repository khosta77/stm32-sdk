# HIL tests and local runner

- `profiles/` — rig profiles (`f4-discovery.toml`, `g0-board.toml`).
- `rtt.py` — RTT/1 stream parser and JSON/JUnit reports.
- `swd.py` — OpenOCD adapter (explicit interface/transport/target/serial, flash/verify, RTT TCP capture with bounded waits and cleanup; offline integration tests use a controlled process and TCP).
- `runner.py` — local/CI pipeline: fixture runs without boards, physical runs through `swd.OpenOcdAdapter`.
- `firmware/f407-discovery/` — F407 HIL ELF (RTT control block, HSI16 and HSE-PLL168 clock checks via real status bits, hardware CRC check value/software comparison/chunked streaming, USART2 dedicated loopback).
- `firmware/f407-button/` — compact F407 button HIL ELF (USER button PA0 via EXTI rising -> FreeRTOS queue -> debounced task handler toggling LED and emitting RTT `BUTTON_PRESS` events; background `HEARTBEAT` task).
- `firmware/g0-board/` — G0 HIL ELF (RTT control block, HSI16 16 MHz and HSI16-PLL64 64 MHz clock checks via real status bits with UART reconfiguration, USART1 FT232RL J301 host-echo).
- `uart_transport.py` — offline UART frame checks for F407 loopback and G0 host-echo (correct frame, corrupted frame, no response).
- `fixtures/rtt/` — recorded success/error/timeout logs; build IDs in CI are rewritten to the ID derived from the built ELF sources.

```bash
python3 -m unittest discover -s tests/hil
openocd --version  # command building checked against OpenOCD 0.12 docs
python3 tests/hil/runner.py --profile tests/hil/profiles/f4-discovery.toml \
  --firmware build/f407_hil.elf --fixture tests/hil/fixtures/rtt/success.log \
  --build-id a1b2c3d4 --artifacts hil-artifacts/success
```
