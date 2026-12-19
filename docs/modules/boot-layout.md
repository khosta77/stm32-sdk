# Project boot and flash layout

A project has one optional bootloader shared by all of its apps. The single
source of truth for addresses is `sdk/storage/include/storage/project_layout.hpp`
(host-tested in `tests/host/test_boot_layout.cpp`); the linker, storage layer
and artifact manifest consume the same map.

## G0B1CC (256 KiB internal flash, 2 KiB pages)

| Region | Offset | Size | Alignment | Purpose |
| --- | --- | --- | --- | --- |
| `boot` | `0x00000` (absolute `0x08000000`) | 32 KiB | 2 KiB | Shared bootloader. |
| `app-a` | `0x08000` | 96 KiB | 2 KiB | Primary app slot. |
| `app-b` | `0x20000` | 96 KiB | 2 KiB | Candidate/update slot. |
| `storage` | `0x38000` | 32 KiB | 2 KiB | Settings and update state, untouched by image writes. |

Total 256 KiB. Every app of the project links to the same `app-a` base, and
all apps use the same bootloader artifact. Validation rejects overlap,
out-of-capacity ranges and misaligned offsets (`LayoutError`), tested in
`test_boot_layout.cpp`.

Legacy direct-flash profile: one `firmware` region at `0x08000000` length
256 KiB — existing projects keep building and flashing without a bootloader.

## Inputs

- Linker: SDK CMake accepts `STM32_APP_OFFSET` (default 0) and
  `STM32_APP_SIZE` (default remaining flash), validates the range against the
  chip flash size, and emits `FLASH ORIGIN`/`LENGTH` into `mem.ld`;
  `SCB->VTOR` is initialized from the linker's `__vectors_start` (works on
  Cortex-M0+ with `__VTOR_PRESENT`). For a G0B1CC project with `[boot]
  enabled = true` stmtool passes `APP_OFFSET=0`, `APP_SIZE=32768` to the boot
  build and `APP_OFFSET=32768`, `APP_SIZE=98304` to app/factory builds.
- Storage/boot: `driver::stm32g0::InternalFlash` (2 KiB pages) and
  `dataset`/settings partition inside the `storage` region.
- Manifest: `out/<project>/<app>/firmware/manifest.json` carries
  `load_address` (`0x08008000` for the G0 app-a slot) and `boot_sha256` so the
  installer verifies app/boot compatibility; `out/<project>/boot/manifest.json`
  records the `layout` map and its cache key includes the project-level
  `.config` (not app fragments), so app and factory share one boot SHA.

## Caveats and measurements to collect on hardware

- The first production board has no measured bootloader size yet; 32 KiB is
  reserved by the map. MCUboot porting assessment is in `boot-mcuboot.md`.
- Bootloader writes are restricted to the `storage` page range; verify
  option bytes and dual-bank/BSY flags on the prototype.
