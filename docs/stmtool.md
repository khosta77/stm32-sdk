# `stmtool` reference

`stmtool` is the Python CLI that scaffolds projects, builds firmware, and
manages the SDK cache. Since v0.2.1 it is a standalone project in its own
repository, [`khosta77/stmtool`](https://github.com/khosta77/stmtool), installed
via `pipx install git+https://github.com/khosta77/stmtool.git` (or `./install.sh`,
which pins to the latest released tag).

## Global options

| Variable | Description |
|----------|-------------|
| `STMSDK_PATH` | Explicit SDK root. Overrides cache lookup. |
| `STMTOOL_LANG` | UI language: `en` (default), `ru`. |

## Commands

### `stmtool project create`

```bash
stmtool project create <name> --chip <chip> [--template <tpl>] [--with-claude]
```

Create a new project directory from a template.

| Flag | Default | Description |
|------|---------|-------------|
| `--chip` | required | STM32 chip in the form `STM32F4xxYZ` (e.g. `STM32F407VG`) |
| `--template` | `blink` | Template name, resolved within the family of `--chip`. See `stmtool project templates`. |
| `--with-claude` | off | Compatibility flag; `AGENTS.md` and the `CLAUDE.md` import are always generated |

Generated layout (depends on template):

```
<name>/
  src/main.cpp
  CMakeLists.txt
  stmproject.toml
  .config            # copied from the template's defconfig
  AGENTS.md          # from AGENTS.md.template (legacy CLAUDE.md.template is also read)
  CLAUDE.md          # exactly "@AGENTS.md" + newline
  .gitignore
```

Template lookup is family-aware: `--template blink` selects `templates/f4/blink`
for STM32F4 chips and `templates/g0/blink` for STM32G0. Template IDs are
unique inside a family; a name that exists only for another family produces an
error listing the templates available for the requested family. FreeRTOS
samples use the `<name>-rtos` suffix (`blink-rtos`). SDKs that still use the
old `templates/bare-metal` and `templates/freertos` layout keep working with
their original template names.

`AGENTS.md` is rendered with `@PROJECT_NAME@`, `@STM32_CHIP@` and
`@SDK_VERSION@` substitutions from `AGENTS.md.template` when present, otherwise
from a legacy `CLAUDE.md.template`. If a template ships neither file, a short
`AGENTS.md` with the actual build and test commands is written. `CLAUDE.md`
always contains only the single line `@AGENTS.md`, which imports the file
relatively in Claude Code. Existing projects are not updated automatically.

The `[sdk] version` field in `stmproject.toml` defaults to `develop`. Edit it
to pin a specific tag.

### `stmtool project templates`

```bash
stmtool project templates
```

List all available templates with their family, category and description.
With the current SDK the catalog is `f4/blink`, `f4/blink-rtos`,
`f4/unit-test-demo` and `g0/blink`; compatibility with the old
`bare-metal/` and `freertos/` catalog is retained by the resolver and
autocomplete.

### `stmtool build`

```bash
stmtool build [--release] [--clean] [--chip <chip>] [--verbose]
```

Build the project in the current directory. Every build runs inside the SDK
Docker image — there is no host-toolchain path. Artifacts are written to `out/`.

| Flag | Default | Description |
|------|---------|-------------|
| `--release` | off | Build with `-O2 -DNDEBUG` |
| `--clean` | off | Wipe the `out/` directory first |
| `--chip` | from `stmproject.toml` | Override target chip |
| `--verbose` / `-v` | off | Show full CMake/Ninja output |

The Docker image is `ghcr.io/khosta77/stm32-sdk-build:latest`, overridable via
the `STMTOOL_DOCKER_IMAGE` environment variable (CI points it at a locally built
image). The image bundles the pinned ARM toolchain and a pre-provisioned
FreeRTOS-Kernel, so builds need no network.

### `stmtool config`

```bash
stmtool config [--chip <chip>]
```

Open the interactive Kconfig **menuconfig** TUI (curses) for the project in
the current directory and write the result to `.config` — the single source
of truth for firmware content since SDK v0.2.2 (see
[Configuration](configuration.md)). Dependencies between options are enforced
in the UI; a project without `.config` starts from the tree defaults, which
makes this command the migration path for older projects. The chip is taken
from `stmproject.toml` unless overridden with `--chip`.

### `stmtool test`

```bash
stmtool test [--verbose]
```

Build and run the SDK host unit tests (`tests/host`) inside the Docker image,
using its host `g++`. These exercise the portable layer — `driver::Result<T>`,
`DRV_TRY`, and driver/sensor logic driven by the reusable mock buses — without
hardware. Exit code is non-zero if any test fails.

### `stmtool flash`

```bash
stmtool flash [--tool <tool>] [--probe <serial>] [--verify] [--erase] [--project P] [--app A]
```

Flash the firmware binary onto the connected board.

| Flag | Default | Description |
|------|---------|-------------|
| `--tool` | `stlink` | Programmer (`stlink` is the supported backend) |
| `--probe` | required | Explicit physical ST-Link probe serial (also passed to `st-flash --serial`) |
| `--verify` | off | Read back and verify after writing. `st-flash` (the `stlink` backend) always verifies every write, so this is implicit there. |
| `--erase` | off | Mass-erase before writing |

### `stmtool sdk update`

```bash
stmtool sdk update [--version <tag>]
```

Update the cached SDK at `~/.stmtool/stm32-sdk/`.

- Without `--version`, uses `[sdk] version` from `stmproject.toml` in the
  current directory if present, otherwise `develop`.
- With `--version 0.1.2`, fetches the `v0.1.2` tag.
- With `--version develop`, pulls the latest from `origin/develop`.

### `stmtool sdk list-versions`

```bash
stmtool sdk list-versions
```

Print all available SDK tags (sorted, newest first). The currently checked-out
version is marked with a trailing `*`.

### `stmtool sdk path`

```bash
stmtool sdk path
```

Print the resolved SDK root path — useful for debugging or scripting.

### `stmtool doctor`

```bash
stmtool doctor
```

Check that all required tools are installed and on `PATH`: Docker,
`arm-none-eabi-gcc`, `cmake`, `st-flash`, plus whether the SDK image is present
locally. A local `arm-none-eabi-gcc` below GCC 14 is flagged as an error (C++20
module scanning needs GCC >= 14).

### `stmtool completion`

```bash
stmtool completion <shell>
```

Print a shell-completion script for `bash`, `zsh`, or `fish`. The `install.sh`
script installs this automatically.

### `stmtool show-version`

```bash
stmtool show-version
```

Print the `stmtool` version. The version is `0.N` — the minor is auto-bumped by
CI on every merge to `master` in the `stmtool` repo (`poetry-dynamic-versioning`
reads the `v0.N` tag). It is independent of the SDK release tag.

## SDK resolution order

When any command needs the SDK root, `stmtool` looks in this order:

1. `STMSDK_PATH` environment variable.
2. A parent directory of the running `stmtool` executable that contains
   `sdk/` and `templates/` (in-source checkouts).
3. `~/.stmtool/stm32-sdk/` cache — created on first use by `git clone` of
   the repository.

If the cache exists, `stmtool` calls `_checkout_version()` for whichever
version is requested.

## Build, app selection, QEMU and MCP (new)

- `stmtool build [--project P] [--app A] [--config FILE] [--clean]` builds one
  project/app in an isolated tree and publishes `out/.../firmware/` with
  `manifest.json`. Ambiguous app selection fails before Docker starts.
- `stmtool config [--project P] [--app A] [--config FILE] [--show]` edits the
  selected app's saved `.config` or prints the merged layers and their sources.
- `stmtool qemu [--project P] [--app A] [--model M] [--no-build]` builds the
  QEMU ELF, publishes `out/.../qemu/<model>/` and runs the project profile
  (`qemu/<model>.toml`). Exit codes: 0 pass, 1 test failure, 2 timeout,
  3 infrastructure/profile error.
- `stmtool flash [--project P] [--app A] --probe <serial>` uses the firmware
  manifest (BIN, address, board/chip, SHA-256 check) and rejects tampered BIN,
  wrong memory-map address, QEMU artifacts and ambiguous hardware sets; legacy
  `out/*.bin` is still supported. `--probe` is required and passed as
  `st-flash --serial <serial>`.
- `stmtool mcp serve [--root DIR] [--allow-write]` speaks line-delimited
  JSON-RPC on stdout only: build/boot/QEMU/programmer output goes to stderr.
  `stmtool_build` supports a real `timeout_s` that terminates the child process
  without publishing a new artifact and releases boot/lock files;
  `stmtool_validate` checks manifests, Kconfig compatibility, chip/board catalog
  and the actually resolved `[sdk].version` revision; flash requires explicit
  `probe` and strict boolean `confirm=true`.
- `stmtool mcp serve [--root PATH] [--allow-write]` exposes list/describe/
  validate/doctor/build/flash-plan/flash over JSON-RPC stdio; read-only by
  default, flash requires `--allow-write` and `confirm=true`.
- SDK refs are pinned to a commit and a per-SHA snapshot; `STMSDK_PATH` takes
  priority and never modifies the local checkout.
