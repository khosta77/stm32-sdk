# Upgrade notes

This page lists what to change in your project's source when you bump the SDK
version. The project is still pre-1.0 — public APIs may be refined between
releases. Pin a specific tag in `stmproject.toml` (instead of `develop`) and
upgrade deliberately.

## Recommended workflow

1. On a feature branch of your project, bump `[sdk] version` to the new tag.
2. Run `stmtool sdk update --version <tag>`.
3. Re-run formatter: `clang-format -i src/**/*.cpp src/**/*.cppm`.
4. Try `stmtool build --clean`. Address compiler errors one by one.
5. Flash to hardware and verify the smoke-test for your scenario.
6. Merge back once green.

## Unreleased: review fixes

- **Breaking: `W25q32` / `W5500` construction.** Both sensors/drivers now accept
  a `driver::SpiDeviceTransaction<Bus, Cs>` (which owns CS, lock and device SPI
  config) instead of separate bus/CS references. Create a `SpiBusLock` and
  `SpiDeviceTransaction` per device on a shared bus; command and data stay in
  one CS transaction. `MockSpi` now also provides `configure()`.
- **Breaking: `stmtool flash` requires `--probe <serial>`** (MCP flash/flash_plan
  also require `probe` and strict boolean `confirm=true`). The plan validates
  manifest hashes, board/chip, memory-map address and selected BIN; execution
  re-checks the BIN hash and passes `st-flash --serial`.
- **Corrected behaviour:** TMP100 resolution bits/scaling for 9–12 bits;
  G0 I2C timing is computed from PCLK and rejects unsupported modes, uses
  repeated START for register reads and recovers after errors; G0 SPI uses
  byte-wide DR access with FRXTH=1; G0 ADC applies validated resolution/sample
  settings and reports ADRDY timeout; F4/G0 PWM validate timer clock,
  frequency reachability and counter limits; G0 flash reads error flags before
  W1C clearing and selects bank/page for dual/swapped banks.
- **Boot layout:** SDK CMake accepts `STM32_APP_OFFSET`/`STM32_APP_SIZE`; G0
  projects with `[boot] enabled = true` link apps at `0x08008000` (app-a) and
  the bootloader in its 32 KiB region. `stmtool boot` uses project-level
  `.config` and includes layout/config in the cache key. MCUboot v2.5.0 was
  inspected; CMSIS-only STM32G0 port remains an external blocker.
- **MCP:** build/QEMU/programmer output goes to stderr (stdout is JSON-RPC only);
  `stmtool_build` timeout kills the child process without publishing;
  `stmtool_validate` checks Kconfig compatibility, chip/board catalog and the
  actually resolved SDK revision.

## New in v0.2.4

v0.2.4 is a **breaking** release. It contains no new firmware functionality --
it removes `throw` from the SDK, turns off exceptions and RTTI, and unpicks the
F4 hardcode from family-neutral code. Two source changes are required.

### 1. Config validators take the config as a template argument

`gpio()`, `exti()`, `i2c()`, `spi()` and `uart()` used to signal an invalid
config with `throw`, which is what blocked `-fno-exceptions`: GCC rejects the
token even inside a `consteval` function, and the exception dialect is baked
into every module BMI, so the flag could not be applied to part of the tree.

The config is now a template parameter and every rule is a `static_assert`.
Move the braces inside the angle brackets and add `()`:

```cpp
// before
GpioPin g_led{*GPIOD, gpio({.pin = 12, .mode = PinMode::Output,
                            .speed = OutputSpeed::Low,
                            .type = OutputType::PushPull})};

// after
GpioPin g_led{*GPIOD, gpio<{.pin = 12, .mode = PinMode::Output,
                            .speed = OutputSpeed::Low,
                            .type = OutputType::PushPull}>()};
```

The change is mechanical: `name({...})` becomes `name<{...}>()`. Field names,
values and validation rules are all unchanged.

Diagnostics improve. `throw` produced
`error: expression '<throw-expression>' is not a constant expression`, with the
message readable only because GCC echoes the source line. A `static_assert`
carries the text as the diagnostic itself, GCC adds a note with the substituted
values, and **every** violated rule is reported in one pass instead of only the
first:

```
error: static assertion failed: GpioConfig: pin must be in [0, 15]
note: the comparison reduces to '(42 <= 15)'
error: static assertion failed: GpioConfig: OutputSpeed required for Output/AlternateFunction
```

### 2. The partition map is a type

For the same reason, `storage::partitionTable()` and `PartitionTable<N>` are
replaced by `storage::PartitionMap`. A partition name is now stored inline
(max 15 characters) instead of as a `const char *`, because a pointer to a
string literal is not a valid template argument.

```cpp
// before
constexpr auto kPartitions = storage::partitionTable<sensor::W25q32Spec>({
    {.name = "boot",   .offset = 0x000000, .size = 0x010000},
    {.name = "config", .offset = 0x010000, .size = 0x001000},
});
storage::Partition config{device, kPartitions.find("config")};
for (size_t i = 0; i < kPartitions.count(); ++i) { use(kPartitions[i]); }

// after
using Partitions = storage::PartitionMap<
    sensor::W25q32Spec,
    {.name = "boot",   .offset = 0x000000, .size = 0x010000},
    {.name = "config", .offset = 0x010000, .size = 0x001000}>;
storage::Partition config{device, Partitions::find<"config">()};
for (size_t i = 0; i < Partitions::count(); ++i) { use(Partitions::at(i)); }
```

`operator[]` became `at(i)`, and `PartitionSpec::name` is a `PartitionName`
rather than a `const char *` -- use `.name.c_str()` where you printed it.
`Partition::name()` is unchanged and still returns `const char *`.

### 3. Exceptions and RTTI are off everywhere

`-fno-exceptions -fno-rtti -fno-unwind-tables -fno-asynchronous-unwind-tables`
now apply to `stm32_core` and to every SDK library, and therefore to your
firmware too. `try` / `catch` / `throw` / `dynamic_cast` / `typeid` in
application code stop compiling. Nothing in the SDK threw at runtime, so this
removes only dead weight:

| historical template | flash before | after |
|---|---|---|
| F4 blink | 5892 | 1724 (-71%) |
| signal-bus demo | 21796 | 14236 (-35%) |
| W25Q32 flash demo | 23796 | 16344 (-31%) |
| IMU/flash/OLED demo | 25812 | 18016 (-30%) |

The flags cannot be applied selectively: GCC stores the dialect in each module
BMI, and a mismatch fails with
`error: module ...: language dialect differs 'C++20', expected 'C++20/no-exceptions'`.

### 4. New, no action required

- `out/generated/version.hpp` is generated from your project's `git describe`
  and is on the include path of every project. `firmware::VERSION`,
  `VERSION_MAJOR/MINOR/PATCH`, `VERSION_TAGGED`, `VERSION_DIRTY`. A project
  with no tag reports `v0.0.0-untagged` -- a fallback, not an error.
- `sdk/chips.json` is the chip index; the sixteen "not yet supported" family
  stubs under `sdk/cmake/families/` are gone. An unsupported chip now reports
  the supported list from that one file.
- `STM32_LOG_BACKEND_SEL_ITM` depends on `STM32_CORE_HAS_ITM`, so on a
  Cortex-M0/M0+ part it is rejected at configure time rather than failing
  inside a module. No effect on F4.
- CI gained a QEMU runtime smoke gate -- see [Emulation](emulation.md).

## New in v0.2.3

v0.2.3 adds CRC-32 and the flash partition layer. It is **additive** — no
existing symbol changed, and no project needs edits to upgrade.

### Flash partitions (`STM32_USE_STORAGE`)

The gate that shipped empty in v0.2.2 now has content. Enable it in `.config`
(it depends on `STM32_USE_DRIVERS`) and add `stm32_storage` to
`target_link_libraries` in your `CMakeLists.txt`:

```cpp
import storage.flash_device;
import storage.partition;

constexpr auto kPartitions = storage::partitionTable<sensor::W25q32Spec>({
    {.name = "boot",    .offset = 0x000000, .size = 0x010000},
    {.name = "config",  .offset = 0x010000, .size = 0x001000},
    {.name = "storage", .offset = 0x011000, .size = 0x3EF000},
});

storage::ExternalFlashDevice device{flash};
storage::Partition config{device, kPartitions.find("config")};
(void) config.write(0, {data, len});   // offset 0 == start of "config"
```

Overlaps, unaligned boundaries, out-of-range entries and misspelled names are
compile errors. Offsets are relative to the partition; anything past its end
returns `Status::InvalidArg`. `checksum()` hashes a partition through any
`driver::ICrc` engine. Full guide: [Storage](modules/storage.md).

The `STM32_USE_STORAGE` symbol moved from `sdk/drivers/Kconfig` into its own
`sdk/storage/Kconfig` fragment. The name and its `depends on
STM32_USE_DRIVERS` are unchanged, so existing `.config` files keep working.

### CRC-32

New surface, available whenever `STM32_USE_DRIVERS` is on (no new Kconfig
symbol):

1. **CRC-32 concept and constants** (`driver.crc`): `driver::ICrc` — the
   streaming triplet `reset()` / `update(span)` / `value()` plus a one-shot
   `compute(span)` — and `driver::Crc32Spec` with the algorithm parameters and
   the `CHECK` value `0xCBF43926`.
2. **Portable implementation** (`driver.soft_crc`): `driver::SoftCrc`,
   CMSIS-free, `constexpr` and reentrant, so it works on the host, inside
   `consteval` and on chips without a CRC block. Also exports
   `softCrcStep(state, byte)`.
3. **Hardware driver** (`driver.stm32f4.crc`): `driver::stm32f4::Crc{*CRC}` —
   enables its own AHB1 clock in the constructor, so no
   `__initialize_hardware()` entry is needed.

The variant is CRC-32/IEEE (zlib, gzip, PNG, Ethernet), so a checksum from the
board matches `zlib.crc32` on a workstation. Note that the F4 peripheral is a
single global resource: own one `Crc` instance and serialise access, or use
`SoftCrc`, which has no shared state.

See [Drivers](modules/drivers.md#crc-32-drivercrc-driversoft_crc-driverstm32f4crc-v023).

## New in v0.2.2

v0.2.2 introduces **Kconfig** as the single source of truth for firmware
configuration ([full guide](configuration.md)). This is a **hard cut**: the
old configuration path was removed, every project must migrate when bumping
the SDK.

### Action: create a `.config` (mandatory)

A project without `.config` no longer configures — CMake stops with an error.
Two ways to create one:

```bash
stmtool config     # opens menuconfig with the tree defaults; save -> .config
```

or copy the defconfig of the template your project started from:

```bash
cp <sdk>/templates/f4/blink-rtos/defconfig .config
```

Commit `.config` to git — it is part of the project, like `prj.conf` in
Zephyr.

### Action: strip the old configuration from `CMakeLists.txt`

Delete the `set(STM32_CHIP ...)` and every `set(STM32_USE_* ...)` line —
those values now come from `stmproject.toml` (chip) and `.config` (gates).
Passing `-DSTM32_USE_*` or `-DSTM32_LOG_LEVEL/-DSTM32_LOG_BACKEND` on the
command line has no effect anymore; move those choices into `.config`.

### Action: clean up `stmproject.toml`

The dead sections `[project]`, `[build]` and `[serial]` were never read by
any tool — delete them. What remains is the manifest: `[sdk] version`,
`[target] chip`, `[flash] tool`. (Project versioning returns properly with
issue #90: git tag → generated `version.hpp`.)

### Behavior change: FreeRTOS tunables are now configurable

Heap size, tick rate, priority count and stack sizes were hardcoded in the
SDK's `FreeRTOSConfig.h`; they are now Kconfig symbols (`FREERTOS_*`) with
the historic values as defaults. A default `.config` builds **binary
identical** firmware — no action needed unless you want to change them.

### Toolchain: update stmtool and the Docker image

The generation step needs `kconfiglib`, which ships in the updated build
image; `stmtool config` needs an updated tool:

```bash
pipx upgrade stmtool
docker pull ghcr.io/khosta77/stm32-sdk-build:latest
```

## New in v0.2.1

v0.2.1 moves `stmtool` out of the SDK monorepo into its own repository,
[`khosta77/stmtool`](https://github.com/khosta77/stmtool). There are **no
source-visible SDK changes** — only how you install and update the tool.

### Action: reinstall `stmtool` from its new repository

`pip install ./tools/stmtool` no longer works (the directory is gone). Reinstall
from the standalone repo:

```bash
pipx uninstall stmtool 2>/dev/null || true
pipx install git+https://github.com/khosta77/stmtool.git
```

`./install.sh` in the SDK still works and now points at the new repository. The
CLI, commands, and `STMSDK_PATH` / `STMTOOL_DOCKER_IMAGE` behavior are unchanged;
the tool resolves this SDK checkout exactly as before. `stmtool` now versions
itself as `v0.N` independently of the SDK release tags. The version command is
`stmtool show-version`.

## New in v0.2.0

v0.2.0 is a cross-cutting stabilization release: a driver/sensor/framework bug
audit, closing accumulated debt, and routing every peripheral through the
`reg::` helpers. Most changes are internal, but three are **source-visible** for
downstream projects.

### Breaking: `SpiDataSize::Bits16` is now rejected at compile time

The STM32F4 SPI driver only ever drove the data register one byte at a time, so
`SpiDataSize::Bits16` produced corrupt framing. `spi({...})` now rejects it with
a compile-time error. If you passed `Bits16`, switch to `Bits8`:

```cpp
Spi g_spi{*SPI2, spi({.clockHz = 10000000,
                      .mode = SpiMode::Mode0,
                      .lsbFirst = false,
                      .dataSize = SpiDataSize::Bits8})};  // was Bits16
```

### Breaking: more methods are `[[nodiscard]]`

Every value-returning driver/RTOS/util method now carries `[[nodiscard]]`
(`CircularBuffer::{read,write,size,free_space,empty,full,capacity}`,
`reg::{read,get}`, the `DmaStream` status getters, `rtos::{Mutex,BinarySemaphore,
Queue,Task}` methods, `clock::get*`). Under the SDK's `-Werror`, ignoring one of
these returns now fails to compile. Consume the value or mark the discard
explicit:

```cpp
(void) uart.write(data);  // fire-and-forget is now explicit
```

### Breaking: `IImu` range setters return `driver::Status`

`setAccelRange` / `setGyroRange` changed from `void` to `driver::Status` so a
bus NACK during `init()` is no longer swallowed. The `sensor::IImu` concept was
updated to match. Custom IMU implementations must update both method signatures;
the `static_assert(IImu<...>)` in your driver enforces it at compile time.

### Non-breaking fixes worth knowing

- **GPIO clock** is now enabled for ports F–I (previously only A–E), so pins on
  those ports work on 100/144/176-pin parts.
- **`postFromISR`** now yields to a woken higher-priority task instead of waiting
  up to a tick — lower ISR-to-task latency for the executor and signal bus.
- **Peripheral busy-waits** (DMA enable, UART DMA transfer/TC) are now bounded
  and return `Status::Timeout` instead of spinning forever on a stuck peripheral.
- **UART DMA `writeNonBlocking`** now actually returns immediately instead of
  blocking for the whole transfer.
- All MMIO in the drivers now goes through `driver::reg::*`; behaviour is
  byte-identical.

> Known gap: `system.work_queue` and `system.signal_bus` still pull in CMSIS /
> FreeRTOS, so they are not yet covered by host tests. Extracting a portable
> critical-section shim is tracked for a later release.

## New in v0.1.16

v0.1.16 completes the C→C++ migration started in v0.1.15: the newlib glue and
the CMSIS `system_*` / vector-table sources are now C++. **No breaking changes,
nothing to do on upgrade** — symbol names, linkage and behaviour are
byte-for-byte identical.

- **Nothing to change.** `core/src/newlib/*.c`, `system_stm32f4xx.c` and the
  per-family `vectors_*.c` became `.cpp`, but `_start`, `_sbrk`, `_exit`,
  `SystemInit`, `Default_Handler`, every IRQ handler and the `__isr_vectors`
  table keep their `extern "C"` name and linkage.
- **Weak overrides still work.** Redefining `_sbrk`, `_write`, a weak IRQ
  handler, `SystemInit` or `__assert_func` from your application (`.cpp` or
  `.c`) overrides the SDK default exactly as before.
- **Vendor headers stay C headers.** The CMSIS device headers (`stm32f4xx.h`
  and the family headers it pulls in) remain `.h` and pristine so they stay
  diffable against ST upstream; only the `.c` runtime sources moved to `.cpp`.

## New in v0.1.15

v0.1.15 migrates the SDK's own low-level runtime glue from C to idiomatic C++.
**No breaking changes, nothing to do on upgrade** — symbol names, linkage and
behaviour are byte-for-byte identical.

- **Nothing to change.** `trace.c`/`trace-impl.c`, `initialize-hardware.c`,
  `reset-hardware.c`, `exception-handlers.c` and `freertos_hooks.c` became
  `.cpp`, but every symbol the vector table, newlib startup and the FreeRTOS
  kernel reference stays `extern "C"` with the same name.
- **Overrides still work.** If your application redefines the weak
  `__initialize_hardware`, `__initialize_hardware_early`, `__reset_hardware`, an
  exception handler, or a `vApplication*` hook — from a `.cpp` or a `.c` file —
  it keeps overriding the SDK default exactly as before.
- **Vendor code is untouched.** The CMSIS `system_*` files, the per-family
  vector tables and the newlib runtime remain C and pristine.

## New in v0.1.14

v0.1.14 adds logging and a multi-arch build image. **No breaking changes** —
everything below is opt-in.

- **Logging facility.** `import driver.log;` plus `#include "driver/log.hpp"`
  give the `LOG_*` macros; install a backend (`driver::log::ItmBackend` or
  `driver::log::UartBackend<UartDriver>`) once at startup. Tune it with the
  `STM32_LOG_LEVEL` and `STM32_LOG_BACKEND` cache variables. Defaults
  (`INFO` / `none`) emit nothing until you install a backend, so existing
  projects are unaffected. See [Logging](modules/logging.md).
- **Apple Silicon: `docker pull` once.** The build image is now multi-arch
  (`linux/amd64,linux/arm64`). If you have an amd64 image cached from v0.1.13,
  pull again to get the arm64 layer with a native toolchain — `stmtool build`
  and `stmtool test` then run without the Rosetta crash. No flags or CLI change.

## New in v0.1.13

v0.1.13 is a **quality / infrastructure** release. There are no SDK API changes,
but the build workflow changes in a breaking way:

- **`stmtool build --native` is removed.** All builds now run inside the SDK
  Docker image; there is no host-toolchain path. Drop `--native` from any
  scripts. Docker is now required. If you relied on a local `arm-none-eabi-gcc`,
  install Docker instead — the image ships the pinned toolchain (15.2).
- **Artifacts move from `build/` to `out/`.** `stmtool build` configures into
  `out/`, `stmtool flash` reads the `.bin` from `out/`, and `--clean` wipes
  `out/`. Add `out/` to your project `.gitignore` (SDK templates already do). Any
  CI or scripts that referenced `build/*.elf` should use `out/*.elf`.
- **`stmtool test`** is new: it builds and runs the SDK host unit tests in the
  image. Reusable mock buses (`testing::MockI2c` / `MockSpi` / `MockUart` /
  `MockGpioPin` / `MockFlash`, module `testing.mock`) let you unit-test
  driver/sensor logic on the host — see the testing module docs.
- **GCC >= 14 is enforced.** `stm32_sdk.cmake` fails configuration if the ARM
  compiler is older than GCC 14 (C++20 module scanning needs it). Inside the
  image this is always satisfied; `stmtool doctor` flags a stale local toolchain.
- **FreeRTOS-Kernel is baked into the image** and no longer re-cloned per build,
  so builds are offline. Outside Docker, `stm32_rtos.cmake` still honours
  `FETCHCONTENT_SOURCE_DIR_FREERTOS_KERNEL` for an offline checkout.

## New in v0.1.12

v0.1.12 is a **formatting and tooling** release — no source-behaviour or API
changes. There is nothing to change in your project's C++ source. Two things
affect your local workflow:

- **The SDK style is now Google 2-space / 80-column** (`Cpp11BracedListStyle:
  true`). If your project reuses the SDK `.clang-format`, re-run `clang-format -i`
  and expect a whitespace-only reflow. Vendor / third-party files you keep in
  your project can be excluded with your own `.clang-format-ignore` (needs
  clang-format 18+).
- **Optional pre-commit hooks.** The SDK now ships `.pre-commit-config.yaml`
  (clang-format pinned to 19.1.3 + Conventional Commits + `poe ci`). To adopt the
  same gates in your project:

  ```bash
  pip install pre-commit
  pre-commit install --hook-type pre-commit --hook-type commit-msg
  ```

  Use clang-format 19 to match the pinned version; older majors may reflow
  differently.

## New in v0.1.11

v0.1.11 introduces compile-time validation for the I2C / SPI / UART configs.
This is a **breaking change** for any code that constructs an `I2c`, `Spi`, or
`Uart<>`. The thread-safety (#57) and unit-test (#58) additions are purely
additive — new headers, nothing to change in existing code.

### Breaking: I2C / SPI / UART configs (#56)

Three things changed for these drivers:

1. **Wrap the config in its validator.** The config must now go through the free
   `consteval` validator `i2c()` / `spi()` / `uart()`, exactly like `gpio()` /
   `exti()`. An invalid config is now a compile error instead of silently wrong.
2. **SPI / UART fields are now strong enums**, not bare integers: `.mode`,
   `.dataSize`, `.dataBits`, `.stopBits`.
3. **The config type moved out of the implementation.** `I2c::Config` is now the
   free `driver::I2cConfig` (and likewise `driver::SpiConfig` /
   `driver::UartConfig`), living in the interface module. The implementation no
   longer re-exports the interface, so add `import driver.i2c;` (resp.
   `driver.spi` / `driver.uart`) next to `import driver.stm32f4.i2c;`.

Before:

```cpp
import driver.stm32f4.i2c;
import driver.stm32f4.spi;
import driver.stm32f4.uart;

I2c g_i2c1{*I2C1, {.clockSpeed = 400000, .fastMode = true}};
Spi g_spi1{*SPI1, {.mode = 0, .dataSize = 8, ...}};
Uart<> g_uart2{
    *USART2,
    USART2_IRQn,
    {.baudrate = 115200, .dataBits = 8, .stopBits = 1, .parity = Parity::None}
};
```

After:

```cpp
import driver.i2c;
import driver.spi;
import driver.uart;
import driver.stm32f4.i2c;
import driver.stm32f4.spi;
import driver.stm32f4.uart;

I2c g_i2c1{*I2C1, i2c({.clockSpeed = 400000, .fastMode = true})};
Spi g_spi1{
    *SPI1,
    spi({.mode = SpiMode::Mode0, .dataSize = SpiDataSize::Bits8, ...})
};
Uart<> g_uart2{
    *USART2,
    USART2_IRQn,
    uart(
        {.baudrate = 115200,
         .dataBits = DataBits::Eight,
         .stopBits = StopBits::One,
         .parity = Parity::None}
    )
};
```

Field mapping for the enum conversion:

- `.mode = 0` → `.mode = SpiMode::Mode0` (likewise `Mode1`..`Mode3`).
- `.dataSize = 8` → `.dataSize = SpiDataSize::Bits8` (`16` → `Bits16`).
- `.dataBits = 8` → `.dataBits = DataBits::Eight` (`9` → `Nine`).
- `.stopBits = 1` → `.stopBits = StopBits::One` (`2` → `Two`).

### Additive: thread-safety and unit tests (#57, #58)

Nothing to change. `util/thread_safety.hpp` (in `sdk/core/include/util/`) is a
pure-preprocessor header — its macros are no-ops under GCC and don't affect
codegen. `testing/unit_test.hpp` is a header-only helper behind
`STM32_USE_TESTING` (INTERFACE target `stm32_testing`); opt in only if you want
on-device unit tests. See the `f4/unit-test-demo` template.

## New in v0.1.10

v0.1.10 completes the concurrency layer. It is **additive** — no edits are
required to upgrade, and every existing template is unchanged apart from the new
button-event demo (historical).

New surface, all opt-in:

1. **EXTI driver** (`STM32_USE_DRIVERS`): `import driver.exti; import
   driver.stm32f4.exti;`. Configure a line with `exti({.line, .port, .trigger,
   .priority})`, bind a callback with `ExtiLine::bind<&T::method>(cfg, obj)`, and
   forward the vector: `extern "C" void EXTI0_IRQHandler() { obj.irqHandler(); }`.
   For lines 5–9 / 10–15 (shared vectors) call `irqHandler()` on each line
   object. If the callback uses `postFromISR`, the ISR priority must be
   numerically ≥ `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` (5 on F4).
2. **`system::Timer`** (`STM32_USE_SYSTEM` + FreeRTOS): `import system.timer;`.
   `Timer::bind<&T::method>(exec, obj)`, then `start(ms)` / `startPeriodic(ms)` /
   `stop()`.
3. **Ring channels**: `system::Channel` now takes an optional third template
   argument `RingDepth` (default `1`). Existing `Channel<Event, MaxSubs>` code is
   unchanged; use `Channel<Event, MaxSubs, N>` when you must not coalesce events.
4. **Component-owned tasks**: `rtos::Task` is now default-constructible with an
   idempotent `create(...)`. Move task creation from `main` into a component's
   `onStart()` if you want the component to own its worker.

No existing symbol changed signature in a breaking way; the `Channel` and
`rtos::Task` additions are backward compatible. See
[System](modules/system.md#concurrency-layer-additions-v0110) and
[Drivers](modules/drivers.md#exti--driverstm32f4exti-v0110).

## New in v0.1.9

v0.1.9 adds the optional concurrency layer to `sdk/system/` — `WorkQueue`,
`SingleThreadExecutor`, and a type-safe signal bus. It is **additive**: nothing
in your existing project breaks, and no edits are required to upgrade. Every
in-tree template is byte-for-byte unchanged; the new signal-bus demo was the
worked example at that release.

If you want to adopt it in your own project (requires `STM32_USE_SYSTEM` +
FreeRTOS):

1. `import system.work_queue;` for the RTOS-free queue, and/or
   `import system.executor; import system.signal_bus;` for the FreeRTOS layers.
   No CMake change beyond what `STM32_USE_SYSTEM` already gives you — the
   executor and signal bus are compiled automatically when FreeRTOS is on.
2. Give each component that defers work an intrusive `system::WorkItem` member
   (`WorkItem::bind<&T::method>(*this)`) and post it to a shared
   `system::SingleThreadExecutor`.
3. Decouple components with `system::Channel<Event, MaxSubs>`: publishers call
   `publish`, subscribers call `subscribe<&T::handler>(*this)` (typically in
   `onBind()`). See [System](modules/system.md#concurrency-layer-v019).

Nothing here changes the v0.1.8 component API — the concurrency layer sits
beside it. If you do not import the new modules, your build is unaffected.

## New in v0.1.8

v0.1.8 adds the optional `sdk/system/` component framework. It is **additive**:
nothing in your existing project breaks, and no edits are required to upgrade.
Every in-tree template except the IMU/flash/OLED demo is byte-for-byte unchanged.

If you want to adopt the framework in your own project:

1. Enable it in `CMakeLists.txt`: `set(STM32_USE_SYSTEM ON ...)` (requires
   `STM32_USE_DRIVERS`), and add `stm32_system` to `target_link_libraries`.
2. `import system.component;` / `import system.bootstrap;`.
3. Model `system::Component` — inherit `system::ComponentBase` and implement
   `onRegister/onInit/onBind/onStart`; end with
   `static_assert(system::Component<Foo>)`.
4. Assemble the graph in a composition-root `struct` and drive it with
   `system::bootstrap(...)`. See [System](modules/system.md).

The IMU/flash/OLED demo was rewritten on the framework. If you had
copied the old free-tasks-plus-globals version of that demo, it still compiles
against the SDK — you are not forced onto components. The new version is the
reference for how the pieces fit together.

## Upgrading to v0.1.7

### Driver and sensor interfaces are now C++20 concepts

The virtual base classes `IGpioPin`, `II2c`, `ISpi`, `IUart`, `IFlash`
(drivers) and `IImu`, `IDisplay`, `IExternalFlash` (sensors) are now **C++20
concepts**, not classes. Drivers and sensors no longer inherit from them; bus
calls inside sensors are direct (no vtable).

If your project only uses the concrete types (the common case — every in-tree
template did), the only edits you may need are the `W25q32Spec` constant rename
and any `sensor::Xxx*` raw-pointer casts below.

- **You took an interface by reference** (`II2c&`, `ISpi&`, `IGpioPin&`, a
  sensor interface, …). A concept is not a type, so `driver::II2c& bus` no
  longer compiles. Take the concrete type, or make the function/class a
  constrained template:

  ```cpp
  // before
  void useBus(driver::II2c &bus);
  // after — constrained template parameter (the style the SDK uses)
  template <driver::II2c I2cDriver>
  void useBus(I2cDriver &bus);
  ```

- **Sensors are now class templates on their bus type.** Construction is
  unchanged thanks to CTAD: `sensor::Mpu6050 g{i2c, {...}}` still works and
  deduces `Mpu6050<I2c>`. But you can no longer name the bare type — e.g.
  `sensor::Mpu6050 *` is ill-formed. Use `decltype(&g)`:

  ```cpp
  // before
  auto *mpu = static_cast<sensor::Mpu6050 *>(ctx);
  // after
  auto *mpu = static_cast<decltype(&g_mpu)>(ctx);
  ```

- **`W25q32` device constants moved to `sensor::W25q32Spec`.** Since `W25q32`
  is now a template, `sensor::W25q32::SECTOR_SIZE` would need template
  arguments. The constants live in the non-template `sensor::W25q32Spec`:

  ```cpp
  // before
  sensor::W25q32::JEDEC_W25Q32JV
  // after
  sensor::W25q32Spec::JEDEC_W25Q32JV       // also CAPACITY, SECTOR_SIZE, PAGE_SIZE
  ```

- **`NullGpioPin` is now a plain `struct`** (no longer derives a virtual base).
  Usage is unchanged.

### Every value-returning driver/sensor method is now `[[nodiscard]]`

Previously only the `Status` return type carried `[[nodiscard]]`. Now the
methods themselves are marked, including the ones that return a count or a
geometry value (`Uart::write`/`read` → `size_t`, `Flash::sectorSize`/
`sectorCount`, `Display::width`/`height`, `IExternalFlash::capacity`/
`jedecId`, …). Under `-Werror` an ignored result is a build error. The common
case is a fire-and-forget UART write — discard it explicitly:

```cpp
// before
g_uart2.write({data, len});
// after
(void) g_uart2.write({data, len});
```

### `driver::Status` is now `[[nodiscard]]`

`Status` (and the new `Result<T>`) carry the `[[nodiscard]]` attribute. Under
the SDK's mandatory `-Werror`, any call site that **ignored** a `Status`
return now fails to compile. This can surface in downstream code that called
`write` / `read` / `eraseSector` / `init` and dropped the result.

Fix each site one of two ways:

```cpp
// 1. Handle the error (preferred):
if (g_flash.eraseSector(0) != driver::Status::Ok) {
  // log / retry / halt
}

// 2. Explicitly discard, when the failure is genuinely irrelevant
//    (e.g. dropping a byte in a full ISR ring buffer):
(void) _rxBuf.push(byte);
```

`Result<T>`, `DRV_TRY`, and `DRV_TRY_ASSIGN` are new additive APIs — they do
not break existing code. See
[drivers](modules/drivers.md#error-handling-drivertypes-v015).

## Upgrading from v0.1.2

### `GpioConfig` is now an aggregate, validation through `gpio({...})`

The positional `consteval GpioConfig(...)` constructor was removed in favor of
a plain aggregate + a free `consteval gpio()` validator. The new form is
required at every call site.

**Before (v0.1.2):**

```cpp
GpioPin led{
    *GPIOD,
    GpioConfig{
        12,
        PinMode::Output,
        PullMode::None,
        OutputSpeed::Low,
        OutputType::PushPull
    }
};
```

**After (latest):**

```cpp
GpioPin led{
    *GPIOD,
    gpio(
        {.pin = 12,
         .mode = PinMode::Output,
         .pull = PullMode::None,
         .speed = OutputSpeed::Low,
         .type = OutputType::PushPull}
    )
};
```

Trailing comma after the last designated initializer keeps clang-format from
collapsing the config back into a single line.

### GPIO is per-pin

The interface was redesigned from per-port (`IGpio`) to per-pin (`IGpioPin`).
Each `GpioPin` instance owns one configured pin; what used to be port-wide
methods now lives on individual pins.

**Before:**

```cpp
Gpio g_porta{*GPIOA};
g_porta.write(5, true);
```

**After:**

```cpp
GpioPin g_pa5{*GPIOA, gpio({.pin = 5, .mode = PinMode::Output, ...})};
g_pa5.write(true);
```

### `Uart<>` gained a third template parameter (backward compatible)

`Uart<RxBufSize, TxBufSize, Mode>` where `Mode` defaults to
`UartMode::Interrupt`. Existing code that wrote `Uart<256, 256>` continues to
work unchanged. DMA TX is opt-in:

```cpp
Uart<512, 256, UartMode::Dma> g_uart2{...};
```

## New modules available

After upgrading, the following modules are importable without further
configuration changes:

- `driver.stm32f4.dma` — `DmaStream` RAII wrapper + `dmaMap` table.
- `sensor.display` — `IDisplay` interface.
- `sensor.ssd1306` — SSD1306 OLED driver.
- `sensor.external_flash` — `IExternalFlash` interface.
- `sensor.w25q32` — W25Q32 SPI flash driver.

## clang-format changes

As of v0.1.12 the style is Google with these deviations:

- `IndentWidth` / `TabWidth`: 2, `ColumnLimit`: 80, `AccessModifierOffset`: -2
- `BinPackArguments: false`, `BinPackParameters: false`
- `AllowAllArgumentsOnNextLine: false`, `AllowAllParametersOfDeclarationOnNextLine: false`
- `AlignAfterOpenBracket: BlockIndent`
- `Cpp11BracedListStyle: true` (braced-init lists format as `{nullptr}`)

Vendor CMSIS / newlib sources are excluded via `.clang-format-ignore`
(clang-format 18+). If you run `clang-format -i` after upgrading, expect noisy
diffs on call sites that pass aggregate configs. Use trailing commas after the
last designated initializer to preserve multi-line formatting deterministically.

## I2C behaviour

If you read multi-byte buffers from I2C at 400 kHz, the read path is now
spec-compliant per RM0090 §27.3.3. Previously the driver could read garbage in
the last 1-2 bytes of `read()` / `readReg()` at high clock rates; sensors that
read short bursts (e.g. MPU6050's 14-byte block) were the most affected. No
source change required, the fix is transparent.

`I2c::probe()` now races `ADDR` against `AF` for fast NACK detection. Bus scans
that previously took ~58 s now complete in ~200 ms.

## Future-proofing your project

- Keep `[sdk] version` pinned to a tag in `main`/`master`; use `develop` only
  on dedicated experimentation branches.
- Build CI for your project against multiple SDK tags simultaneously if you
  rely on the SDK heavily.
- Subscribe to the GitHub Releases page to catch new tags as they come.
