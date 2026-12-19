# Project, group and app manifest format (v1)

This specification fixes the first version of the project model. It is the
contract shared by CMake, `stmtool` and future board/emulator catalogs.

## Levels

| Level | Responsibility |
| --- | --- |
| SDK | CMSIS device, chip/family index, drivers and the board catalog. |
| Group | Explicit list of projects and shared product libraries under `src/managers/`, `src/sensors/`, `src/algorithms/`. |
| Project | One board and one chip. Owns `app/<name>/`, `board/`, optional `qemu/` and `boot/`, and common project sources. |
| App | Entry point, own sources, dependencies, feature configuration and optional hardware overlay. |
| Artifact | Build result plus a manifest identifying project, app, board, SDK revision and load addresses. |

Names of projects and apps are chosen by the user; no prefix is required.

## Directory layout

Standalone project:

```text
my-project/
  stmproject.toml
  .config                  # legacy single-app configuration (optional)
  app/
    app/                   # default app
    factory/               # optional second app
  board/
  qemu/                    # optional
  boot/                    # optional, one bootloader per project
  src/                     # optional common sources
```

Group:

```text
printer/
  stmgroup.toml
  src/
    projects/
      controller/
        stmproject.toml
        app/{app,factory}/
        board/
      display/
        stmproject.toml
        app/{app,factory}/
        board/
    managers/
    sensors/
    algorithms/
```

## `stmgroup.toml`

```toml
[group]
name = "printer"
default_project = "controller"
projects = ["controller", "display"]

[sdk]
version = "develop"
```

- `projects` is the explicit, ordered list of project directory names under
  `src/projects/`. Directory names are arbitrary strings matching the project
  `name` field; the entry is the directory name.
- `default_project` is optional and only used to resolve an omitted
  `--project` when the group has a single project or an explicit default.
  When omitted and several projects exist, selection without `--project` is an
  error.
- `[sdk].version` applies to projects that do not declare their own.
- `[shared]` is optional; shared components are discovered from the fixed
  directories `src/managers/`, `src/sensors/`, `src/algorithms/` and are
  enabled only when an app declares a dependency on them.

## `stmproject.toml` (project v1)

Used both for standalone projects and for projects inside a group
(`src/projects/<dir>/stmproject.toml`).

```toml
[project]
name = "controller"
board = "stm32g0-dev-board"
default_app = "app"
apps = ["app", "factory"]

[target]
chip = "STM32G0B1CCT6"

[sdk]
version = "develop"

[flash]
tool = "stlink"

[qemu]
model = "netduinoplus2"

[boot]
enabled = false
```

Fields:

- `[project].name` — identifier; defaults to the containing directory name.
- `[project].board` — board profile id from the SDK board catalog.
- `[project].apps` — explicit list of app directories under `app/`. If omitted,
  every immediate subdirectory of `app/` containing `app.toml` or `main.cpp` is
  an app, in sorted order. An app directory name is arbitrary.
- `[project].default_app` — app used by a bare `stmtool build`. Required only
  when more than one app exists and no app is passed explicitly; with exactly
  one app it is implied. An unknown default app or a missing default with
  several apps is an error.
- `[target].chip` — single chip for the project. The legacy standalone form
  `[target] chip = "..."` remains valid.
- `[target].board` — accepted as an alias for `[project].board` for legacy
  single-target manifests; declaring different boards in both places is an
  error.
- `[sdk].version` — SDK ref (`develop` or release tag) resolved and pinned for
  the build (see `CFG-04`).
- `[flash].tool` — `stlink` by default.
- `[qemu].model` — optional default QEMU profile; the full profile lives under
  `qemu/<model>.toml`.
- `[boot].enabled` — optional; when true the single `boot/` directory belongs
  to the project and is shared by all its apps.

Unknown top-level keys or conflicting declarations (`project.board` vs
`target.board`, duplicate app names, unknown app names) are rejected before a
build starts.

## App manifest `app/<name>/app.toml` (optional)

```toml
[app]
name = "factory"
description = "Factory diagnostics"

[app.depends]
algorithms = ["gcode"]

[app.config]
base = "config/base.config"
fragment = "config/factory.config"
```

- `[app].name` defaults to the directory name and must match it when present.
- `[app.depends]` explicitly enables shared components from the group:
  `managers`, `sensors`, `algorithms` lists name modules relative to the
  group's fixed directories. A missing module or a duplicate name is an error.
- `[app.config].base` and `.fragment` are paths relative to the app directory.
  `base` may be omitted; the project `.config` is used instead.

## Configuration priority

For one `(project, app)` pair the effective `.config` is produced in this
order (later wins):

1. Kconfig defaults from the SDK tree (including the generated chip fragment).
2. Project-level `.config` (or app `[app.config].base` when present).
3. App overlay `[app.config].fragment` / `app/<name>/config.fragment`.
4. Explicit `--config <path>` passed on the command line.

`stmtool config` edits the saved configuration of the selected app
(`app/<name>/.config`); a legacy project with a single app keeps using the
root `.config`. Resolved values and their source files are reported by
`stmtool config show` / `stmtool build --verbose`.

## Shared components

A group provides shared libraries in `src/managers/`, `src/sensors/` and
`src/algorithms/`. Each module is a directory with sources and is compiled into
the consuming app's target only when the app lists it under `[app.depends]`.
There is no implicit include of every module. Shared modules may import SDK
modules, but the SDK never depends on group modules.

## Compatibility mode

A project without `[project].apps` and with a root `.config` uses the legacy
single-target path unchanged:

- `stmtool build` with no app builds the single legacy target into `out/`.
- `stmtool flash` keeps the `out/*.bin` behavior when no artifact manifest is
  present.
- Existing `stmproject.toml` files from templates remain valid.

## Outputs

- Hardware firmware: `out/<app>/firmware/` in a standalone project,
  `out/<project>/<app>/firmware/` in a group.
- QEMU: `out/<app>/qemu/<model>/` or
  `out/<project>/<app>/qemu/<model>/`, coexisting with firmware outputs.
- Bootloader: `out/boot/` or `out/<project>/boot/`, shared by all apps.
- Each successful firmware set contains `firmware.elf`, `firmware.bin`,
  `firmware.map` and `manifest.json`. Failed builds publish nothing.

## Ambiguous selection error

Selecting an app without `--app` in a project that declares two apps and no
`default_app` fails before Docker or CMake start:

```text
error: project 'controller' provides several apps: app, factory
select one with --app <name> or set [project].default_app in stmproject.toml
```

The same applies to `--project` in a multi-project group without
`default_project`.
