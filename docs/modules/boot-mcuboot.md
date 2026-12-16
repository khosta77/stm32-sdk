# MCUboot embedding assessment

Status: design decision recorded, full port blocked on an external MCUboot
checkout and hardware validation.

## Findings

- The project map reserves 32 KiB for the bootloader and 96 KiB per slot
  (`g0b1ccTwoSlotLayout`), which matches MCUboot's single-bootlayout
  requirement for two equal internal slots after boot + metadata.
- The SDK already exposes the two primitives MCUboot needs: a CMSIS-only G0
  flash driver (`driver::stm32g0::InternalFlash`, 2 KiB erase pages, 8-byte
  write granularity with bounds/alignment validation in
  `driver::flash_ops`) and vector-table relocation support for Cortex-M0+
  (`SCB->VTOR` when `__VTOR_PRESENT`).
- Measured SDK images for the G0 example apps: `g0 app` and `g0 factory` ELF
  flash usage is ~6–7 KiB each (from the Docker/CMake memory usage report), far
  below the 96 KiB slot; RAM ~1–2 KiB, far below 144 KiB. These are SDK
  measurements, not MCUboot bootloader measurements.

## Concrete blocker

MCUboot is not vendored in the SDK and the offline slice has no pinned
MCUboot/MCUboot-STM32 port checkout; building a CMSIS-only adapter against an
unpinned upstream would not be reproducible. The following steps are required
before calling the port proven:

1. Pin MCUboot release and STM32G0 port commit, vendor under
   `third_party/mcuboot/` with license and record hash in this document.
2. Add `boot/CMakeLists.txt` in a project with `[boot] enabled = true`, using
   the `app-a`/`app-b`/`storage` map and `flash_area` adapter over
   `InternalFlash`.
3. Sign test images with a generated test key (never committed); production
   keys stay outside the repository.
4. Run `tests/hil/boot_update.py` state-machine host tests plus hardware
   accept/revert and interrupted-write tests in `HIL-BOOT`.

## Decision and rollback

Use MCUboot in single-bootloader mode only after the port above; until then
projects build in direct-flash mode and the two-slot map is reserved. Rollback
condition: if the bootloader cannot fit in 32 KiB with the CMSIS adapter or
hardware validation fails, return to direct flash (`g0b1ccDirectLayout`) and
keep the UART update transport separate.
