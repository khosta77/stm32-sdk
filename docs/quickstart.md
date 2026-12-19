# Quick start

## Prerequisites

| Tool | Minimum version | Purpose |
|------|-----------------|---------|
| `docker` | any recent | Runs every build; ships the pinned toolchain + FreeRTOS |
| `python` | 3.10 | Runs `stmtool` |
| `pipx` | any | Isolated install of `stmtool` (recommended) |
| `st-flash` | any | Optional, for flashing via ST-Link |

Builds happen inside the SDK Docker image, so a host `arm-none-eabi-gcc` is not
required. The image pins `arm-none-eabi-gcc` 15.2 (GCC >= 14 is mandatory for
C++20 module scanning). If you do keep a local toolchain, `stmtool doctor` warns
when it is older than GCC 14.

Verify your toolchain after installing:

```bash
stmtool doctor
```

## Install `stmtool`

The preferred way uses the bundled `install.sh` script. It removes any previous
installation, clears the SDK cache, fetches the latest released tag, and sets up
shell completion:

```bash
./install.sh
```

Alternatively, install `stmtool` directly from its repository:

```bash
pipx install git+https://github.com/khosta77/stmtool.git
```

## Create your first project

```bash
stmtool project create my-blink --chip STM32F407VG
cd my-blink
```

The generated layout:

```
my-blink/
  src/main.cpp        # Application entry
  CMakeLists.txt      # CMake configuration (sources + libraries only)
  stmproject.toml     # Chip and SDK version pin
  .config             # Firmware configuration (Kconfig), from the template's defconfig
  AGENTS.md           # Instructions for coding agents, from AGENTS.md.template
  CLAUDE.md           # Contains the single line @AGENTS.md
  .gitignore
```

By default `--template blink` is used: it resolves to `f4/blink` for STM32F4
chips and `g0/blink` for STM32G0. The catalog contains `f4/blink`,
`f4/blink-rtos`, `f4/unit-test-demo` and `g0/blink`; FreeRTOS examples use
the `<name>-rtos` suffix. To list all templates with their families:

```bash
stmtool project templates
```

To start from a FreeRTOS sample with two tasks controlling the Discovery
LEDs:

```bash
stmtool project create rtos-demo --chip STM32F407VG --template blink-rtos
```

Template instructions are always generated: `AGENTS.md` holds the content
(from `AGENTS.md.template`, or from a legacy `CLAUDE.md.template` on older
SDKs; if neither exists a short instruction file with build/test commands is
written) and `CLAUDE.md` imports it with `@AGENTS.md`. The old
`--with-claude` flag is accepted for compatibility and produces the same
result as the default call. Existing projects are not rewritten — update them
manually if you want the same layout.

## Configure (optional)

Firmware content — subsystem gates, logging, FreeRTOS tunables — lives in the
project `.config` file (Kconfig). The template's `defconfig` already gives a
working `.config`, so this step is optional. To change anything, open the
menuconfig TUI:

```bash
stmtool config
```

Commit `.config` to git — it is part of the project. See
[Configuration](configuration.md) for the full option list.

## Build

Builds run inside the SDK Docker image; artifacts land in `out/`:

```bash
stmtool build
```

## Test

Run the SDK host unit tests (portable logic on the mock buses, no hardware):

```bash
stmtool test
```

## Flash

```bash
stmtool flash --probe <stlink-serial>
```

The default is `st-flash`; `--probe` is the explicit ST-Link serial. Override
with `--tool` if you use a different programmer.

## Update the SDK later

Each project pins its SDK version in `stmproject.toml`:

```toml
[sdk]
version = "develop"   # or a tag like "0.1.2"
```

To refresh the SDK cache:

```bash
stmtool sdk update                       # use [sdk] version
stmtool sdk update --version 0.1.2       # explicit tag
stmtool sdk list-versions                # see what's available
```

## Next steps

- Read the [stmtool reference](stmtool.md) for every command.
- Browse [drivers](modules/drivers.md) and [sensors](modules/sensors.md) APIs.
- Check [upgrade notes](migration.md) before bumping the SDK version.

## Project groups, apps and QEMU (v0.3 model)

The first-version manifest format is specified in [project-model.md](project-model.md).
A standalone project has `stmproject.toml`, `app/<name>/`, `board/` and
optional `qemu/`/`boot/`. A group adds `stmgroup.toml` and projects under
`src/projects/<name>/`, with shared `src/managers/`, `src/sensors/`,
`src/algorithms/`.

```bash
# standalone project (legacy single-target path still works)
stmtool project create demo --chip STM32F407VG --template blink
cd demo && stmtool build

# group example: two G0 apps and an F4 app with one shared UART protocol
cd examples/printer/src/projects/controller
STMSDK_PATH=/path/to/stm32-sdk stmtool build --app app
STMSDK_PATH=/path/to/stm32-sdk stmtool build --app factory
stmtool config --app factory --show

cd ../display
STMSDK_PATH=/path/to/stm32-sdk stmtool qemu            # QEMU G-code over UART
STMSDK_PATH=/path/to/stm32-sdk stmtool build --app app  # coexistence with out/.../firmware
```

Outputs: hardware in `out/<app>/firmware/` (or
`out/<project>/<app>/firmware/` in a group), QEMU in
`out/<app>/qemu/<model>/` (or `out/<project>/<app>/qemu/<model>/`), shared
boot in `out/boot/` or `out/<project>/boot/`. Each successful set has a
`manifest.json`; `stmtool flash --app <name>` resolves BIN and address from
it and rejects QEMU artifacts.

Offline HIL checks: `python3 -m unittest discover -s tests/hil`; fixture run
through `tests/hil/runner.py` (see `tests/hil/README.md`). Local MCP:
`stmtool mcp serve --root .` (read-only by default, `--allow-write` for
build/flash; stdout is protocol-only).
