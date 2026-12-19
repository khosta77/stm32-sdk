# HIL tests and local runner

- `profiles/` — rig profiles (`f4-discovery.toml`, `g0-board.toml`).
- `rtt.py` — RTT/1 stream parser and JSON/JUnit reports.
- `swd.py` — OpenOCD adapter (probe by serial, flash/verify, bounded RTT capture, cleanup; injectable for host tests).
- `runner.py` — local/CI pipeline: fixture runs without boards, physical runs through `swd.OpenOcdAdapter`.
- `firmware/f407-discovery/` — F407 HIL ELF (RTT control block, HSI/PLL168 clock checks, hardware CRC check value/software comparison/chunked streaming, USART2 loopback).
- `firmware/f407-button/` — compact F407 button HIL ELF (USER button PA0 via EXTI rising -> FreeRTOS queue -> debounced task handler toggling LED and emitting RTT `BUTTON_PRESS` events; background `HEARTBEAT` task).
- `fixtures/rtt/` — recorded success/error/timeout logs.

```bash
python3 -m unittest discover -s tests/hil
python3 tests/hil/runner.py --profile tests/hil/profiles/f4-discovery.toml \
  --firmware build/f407_hil.elf --fixture tests/hil/fixtures/rtt/success.log \
  --build-id a1b2c3d4 --artifacts hil-artifacts/success
```
