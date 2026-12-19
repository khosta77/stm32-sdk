# MCUboot embedding assessment

Status: pinned upstream inspected (`v2.5.0`, commit
`725d63c9d5bc1bb572d802e7a768daf504186daf`); full STM32G0 port remains
blocked on an absent CMSIS-only port and hardware validation.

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

Pinned upstream `mcu-tools/mcuboot` `v2.5.0`
(`725d63c9d5bc1bb572d802e7a768daf504186daf`) was inspected: `boot/` ships
`bootutil` plus Zephyr, Mynewt, Mbed, Cypress, Espressif and NuttX ports; there
is no bare-metal CMSIS/STM32G0 port or ready `flash_area`/crypto adapter for
this SDK. The executable bootloader and signed in-firmware UART update
(BOOT-03/BOOT-05) therefore remain blocked; stmtool's shared boot artifact and
slot/map contract (BOOT-04) are implemented and verified with a real minimal
boot/app/factory Docker build (boot at `0x08000000`, app/factory at
`0x08008000`, same boot SHA). The following steps are required before calling
the MCUboot/update path proven:

1. Pin a CMSIS-only STM32G0 port commit (or vendor upstream `bootutil` plus a
   reviewed `flash_area` and crypto backend) under `third_party/mcuboot/` with
   license and record hash in this document.
2. Add `boot/CMakeLists.txt` in a project with `[boot] enabled = true`, using
   the `app-a`/`app-b`/`storage` map and `flash_area` adapter over
   `InternalFlash`.
3. Sign test images with a generated test key (never committed); production
   keys stay outside the repository, and add an executable firmware updater
   using the verified bootloader image-verification primitives (the Python
   `tests/hil/boot_update.py` state machine remains one host test).
4. Run the executable updater's host/offline tests plus hardware accept/revert
   and interrupted-write tests in `HIL-BOOT`.

## Decision and rollback

Use MCUboot in single-bootloader mode only after the port above; until then
projects build in direct-flash mode and the two-slot map is reserved. Rollback
condition: if the bootloader cannot fit in 32 KiB with the CMSIS adapter or
hardware validation fails, return to direct flash (`g0b1ccDirectLayout`) and
keep the UART update transport separate.
