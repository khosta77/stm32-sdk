# UART behavioural contract

`driver::IUart` stays a C++20 concept; existing call sites
(`Uart<Rx, Tx, Mode>`, `write/read/writeNonBlocking/readNonBlocking`,
`rxAvailable/txFree`, `irqHandler`) require no migration.

## Roles

Applications refer to roles, not peripheral instances:

| Role | Board binding (F407 Discovery) | Board binding (G0 dev board) |
| --- | --- | --- |
| `console` | USART2 (PD5/PD6, AF7), 115200 8N1 | USART1 (PA9/PA10, AF1) via FT232RL |
| `telemetry` | USART-occupied spare pins / external FTDI | any verified pair; never PA13/PA14 (SWD) |

A role is resolved by the composition root (`main.cpp` / project profile)
and passed to components as a reference. A missing role is a configuration
error: the composition root fails to build/select it, and host tests observe
the failure as `driver::Status::InvalidArg`/`None` from a `Result<...>` or an
explicit `static_assert`/compilation failure when using a typed role wrapper.
Components never probe pins at runtime to discover a role.

## Behaviour table

| Operation | Semantics | Result |
| --- | --- | --- |
| `write(span)` | Send all bytes, waiting for TX space with a bounded wait in bare-metal mode (DMA/interrupt implementation may block on RTOS). On timeout, returns the number of bytes accepted so far (partial operation). | `0..span.size()`; `< size` means partial/timeout. |
| `read(span)` | Return available bytes; block only for the first byte in bare-metal mode with a bounded timeout, then return partial count. Never discards bytes already received. | `0..span.size()`; `0` means timeout/no data. |
| `writeNonBlocking(span)` | Accept as many bytes as fit in the TX buffer without waiting. | accepted count; `0` if full or busy. |
| `readNonBlocking(span)` | Drain up to `span.size()` already-buffered bytes. | count. |
| `rxAvailable()` | Bytes currently buffered in RX. | count. |
| `txFree()` | Free space in TX path; for DMA `SIZE_MAX` when idle, `0` while busy. | count. |
| `irqHandler()` | Platform interrupt handler; drains flags, feeds RX buffer, refills TX. Never blocks. | void. |

Overflow of the RX ring buffer drops new bytes (counted as loss on the
platform side); a partial frame stays available for the consumer. Error flags
(ORE/NE/FE/PE) are cleared by reading DR in `irqHandler()`.

## DMA and interrupts

Interrupt mode is the baseline and works without DMA and without FreeRTOS.
DMA TX exists only on families that provide it (F4 `DmaStream`); the G0
driver implements interrupt mode and reports DMA mode as unsupported
(`static_assert` on the mode template parameter). IRQ numbers, DMA streams
and NVIC priorities stay in the platform binding, not in the role contract.

## Shared test scenario

`tests/host/test_uart_contract.cpp` runs the common scenario on a host double
(`testing::MockUart`):

1. partial `read`: request 8 bytes, only 3 scripted -> returns 3, rest untouched;
2. no input: `read` returns 0 without blocking forever, `rxAvailable() == 0`;
3. `write`: all bytes captured; `writeNonBlocking` honours free space;
4. missing role: a role table lookup returns `Status::None` and no UART is called;
5. the F4 API (`Uart<>` signature, `IUart` concept) is checked by compilation of
   existing templates (no migration).
