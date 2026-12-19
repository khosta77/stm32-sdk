"""Local HIL runner: profile validation, firmware selection, fixture and board runs."""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Protocol

import rtt
import swd

if sys.version_info >= (3, 11):
    import tomllib
else:
    import tomli as tomllib

EXIT_PASS = 0
EXIT_FAIL = 1
EXIT_TIMEOUT = 2
EXIT_INFRA = 3


class FirmwareError(ValueError):
    """Firmware selection or identity validation failed."""


@dataclass(frozen=True)
class Profile:
    """Parsed HIL rig profile."""

    name: str
    board: str
    target: str
    probe: str
    probe_serial: str
    test_timeout_s: int
    uarts: dict[str, dict[str, Any]]
    interface_cfg: str = "interface/stlink.cfg"
    target_cfg: str = "target/stm32f4x.cfg"
    transport: str = "hla_swd"
    swd_speed_khz: int = 2000
    flash_timeout_s: int = 30
    rtt_capture_s: int = 10
    rtt_address: int = 0x20000000
    rtt_size: int = 0x20000
    rtt_channel: int = 0
    openocd_executable: str = "openocd"
    required_checks: tuple[str, ...] = ()
    uart_test_mode: str = "loopback"
    uart_test_role: str = "loopback"


@dataclass(frozen=True)
class Firmware:
    """Selected firmware image with its SHA-256 and identity."""

    elf: Path
    sha256: str
    build_id: str | None
    chip: str | None
    board: str | None


class CaptureAdapter(Protocol):
    """Adapter interface implemented by OpenOcdAdapter and test doubles."""

    def run_session(
        self,
        serial: str,
        firmware: Path,
        capture_seconds: float,
        cancel: Any = None,
    ) -> Any: ...


def load_profile(path: Path) -> Profile:
    """Load and validate a HIL profile TOML."""
    data = tomllib.loads(path.read_text())
    profile = data.get("profile", {})
    for key in ("name", "board", "target", "probe", "probe_serial"):
        if not isinstance(profile.get(key), str) or not profile[key]:
            raise ValueError(f"{path}: missing profile.{key}")
    timeouts = data.get("timeouts", {})
    test_timeout = timeouts.get("test_s", 60)
    if not isinstance(test_timeout, int) or test_timeout <= 0:
        raise ValueError(f"{path}: timeouts.test_s must be a positive integer")
    flash_timeout = timeouts.get("flash_s", 30)
    rtt_capture = timeouts.get("rtt_capture_s", 10)
    for key, value in (("flash_s", flash_timeout), ("rtt_capture_s", rtt_capture)):
        if not isinstance(value, int) or value <= 0:
            raise ValueError(f"{path}: timeouts.{key} must be a positive integer")
    probe = profile["probe"]
    target = profile["target"]
    interface_cfg = profile.get("interface_cfg")
    if not isinstance(interface_cfg, str) or not interface_cfg:
        if probe == "stlink":
            interface_cfg = "interface/stlink.cfg"
        else:
            raise ValueError(f"{path}: missing profile.interface_cfg")
    target_cfg = profile.get("target_cfg")
    if not isinstance(target_cfg, str) or not target_cfg:
        if target.startswith("STM32F4"):
            target_cfg = "target/stm32f4x.cfg"
        elif target.startswith("STM32G0"):
            target_cfg = "target/stm32g0x.cfg"
        else:
            raise ValueError(f"{path}: missing profile.target_cfg")
    transport = profile.get("transport", "hla_swd")
    if not isinstance(transport, str) or not transport:
        raise ValueError(f"{path}: profile.transport must be a string")
    speed = profile.get("swd_speed_khz", 2000)
    if not isinstance(speed, int) or speed <= 0:
        raise ValueError(f"{path}: profile.swd_speed_khz must be a positive integer")
    rtt_address = profile.get("rtt_address", 0x20000000)
    rtt_size = profile.get("rtt_size", 0x20000)
    rtt_channel = profile.get("rtt_channel", 0)
    if not isinstance(rtt_address, int) or rtt_address <= 0:
        raise ValueError(f"{path}: profile.rtt_address must be a positive integer")
    if not isinstance(rtt_size, int) or rtt_size <= 0:
        raise ValueError(f"{path}: profile.rtt_size must be a positive integer")
    if not isinstance(rtt_channel, int) or rtt_channel < 0:
        raise ValueError(f"{path}: profile.rtt_channel must be a non-negative integer")
    openocd_executable = profile.get("openocd", "openocd")
    if not isinstance(openocd_executable, str) or not openocd_executable:
        raise ValueError(f"{path}: profile.openocd must be a string")
    uarts_value = data.get("uarts", {})
    if not isinstance(uarts_value, dict):
        raise ValueError(f"{path}: [uarts] must be a table")
    uart_test = data.get("uart_test")
    if not isinstance(uart_test, dict):
        raise ValueError(f"{path}: missing [uart_test] UART test configuration")
    uart_mode = uart_test.get("mode")
    uart_role = uart_test.get("role")
    if uart_mode not in ("loopback", "host-echo"):
        raise ValueError(f"{path}: uart_test.mode must be 'loopback' or 'host-echo'")
    if not isinstance(uart_role, str) or not uart_role:
        raise ValueError(f"{path}: uart_test.role must be a non-empty string")
    if uart_role not in uarts_value or not isinstance(uarts_value[uart_role], dict):
        raise ValueError(
            f"{path}: uart_test role '{uart_role}' is not configured under [uarts]"
        )
    uart_cfg = uarts_value[uart_role]
    device = uart_cfg.get("device")
    baud = uart_cfg.get("baud")
    if not isinstance(device, str) or not device:
        raise ValueError(f"{path}: uarts.{uart_role}.device must be a non-empty string")
    if not isinstance(baud, int) or baud <= 0:
        raise ValueError(f"{path}: uarts.{uart_role}.baud must be a positive integer")
    checks_table = data.get("checks", {})
    if not isinstance(checks_table, dict):
        raise ValueError(f"{path}: [checks] must be a table")
    required_checks_value = checks_table.get("required", [])
    if not isinstance(required_checks_value, list) or not all(
        isinstance(item, str) and item for item in required_checks_value
    ):
        raise ValueError(f"{path}: checks.required must be a list of non-empty strings")
    return Profile(
        name=profile["name"],
        board=profile["board"],
        target=target,
        probe=probe,
        probe_serial=profile["probe_serial"],
        test_timeout_s=test_timeout,
        uarts=dict(data.get("uarts", {})),
        interface_cfg=interface_cfg,
        target_cfg=target_cfg,
        transport=transport,
        swd_speed_khz=speed,
        flash_timeout_s=flash_timeout,
        rtt_capture_s=rtt_capture,
        rtt_address=rtt_address,
        rtt_size=rtt_size,
        rtt_channel=rtt_channel,
        openocd_executable=openocd_executable,
        required_checks=tuple(required_checks_value),
        uart_test_mode=uart_mode,
        uart_test_role=uart_role,
    )


def sha256_file(path: Path) -> str:
    """Return the hex SHA-256 of a file."""
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def select_firmware(
    profile: Profile,
    *,
    elf: Path | None = None,
    manifest_path: Path | None = None,
) -> Firmware:
    """Resolve a firmware image and check it against the profile target."""
    manifest: dict[str, Any] = {}
    if manifest_path is not None:
        if not manifest_path.is_file():
            raise FirmwareError(f"manifest not found: {manifest_path}")
        manifest = json.loads(manifest_path.read_text())
        if manifest.get("kind") != "firmware":
            raise FirmwareError("manifest is not a hardware firmware artifact")
        artifacts = manifest.get("artifacts", {})
        elf_info = artifacts.get("elf")
        if not isinstance(elf_info, dict) or not isinstance(elf_info.get("path"), str):
            raise FirmwareError("manifest has no ELF artifact")
        elf = manifest_path.parent / elf_info["path"]
        expected_sha = elf_info.get("sha256")
        if isinstance(expected_sha, str) and sha256_file(elf) != expected_sha:
            raise FirmwareError(f"firmware checksum mismatch: {elf}")
    if elf is None or not elf.is_file():
        raise FirmwareError(f"firmware ELF not found: {elf}")
    board = manifest.get("board")
    chip = manifest.get("chip")
    if chip is not None and chip != profile.target:
        raise FirmwareError(
            f"manifest chip {chip} does not match profile target {profile.target}"
        )
    if board is not None and board != profile.board:
        raise FirmwareError(
            f"manifest board {board} does not match profile board {profile.board}"
        )
    build_id = manifest.get("hil_build_id")
    if build_id is not None:
        if not isinstance(build_id, str) or not build_id:
            raise FirmwareError("manifest hil_build_id must be a non-empty string")
        if build_id.encode() not in elf.read_bytes():
            raise FirmwareError(
                f"manifest build ID '{build_id}' is not embedded in firmware ELF"
            )
    return Firmware(
        elf=elf,
        sha256=sha256_file(elf),
        build_id=build_id if isinstance(build_id, str) else None,
        chip=chip if isinstance(chip, str) else None,
        board=board if isinstance(board, str) else None,
    )


def _write_infra_result(artifacts: Path, reason: str, openocd_log: str = "") -> None:
    artifacts.mkdir(parents=True, exist_ok=True)
    (artifacts / "openocd.log").write_text(openocd_log)
    result = rtt.RunResult(status="infra_error", reason=reason, build_id=None, test_id=None)
    result.errors.append(reason)
    rtt.write_reports(result, artifacts, b"")


def _exit_code(status: str) -> int:
    if status == "pass":
        return EXIT_PASS
    if status == "fail":
        return EXIT_FAIL
    if status == "timeout":
        return EXIT_TIMEOUT
    return EXIT_INFRA


def evaluate_and_publish(
    *,
    raw: bytes,
    artifacts: Path,
    firmware: Firmware,
    profile: Profile,
    expected_build: str | None,
    expected_test: str | None,
    timed_out: bool = False,
    flash_log: str = "",
    openocd_log: str = "",
) -> int:
    """Run the shared evaluation/report pipeline for one capture."""
    artifacts.mkdir(parents=True, exist_ok=True)
    (artifacts / "flash.log").write_text(flash_log)
    (artifacts / "openocd.log").write_text(openocd_log)
    text = raw.decode("utf-8", errors="replace")
    result = rtt.evaluate_text(
        text,
        expected_build=expected_build or firmware.build_id,
        expected_test=expected_test,
        required_checks=profile.required_checks,
        timed_out=timed_out,
    )
    rtt.write_reports(result, artifacts, raw)
    summary = {
        "profile": profile.name,
        "target": profile.target,
        "firmware": str(firmware.elf),
        "firmware_sha256": firmware.sha256,
        "status": result.status,
    }
    (artifacts / "run.json").write_text(json.dumps(summary, indent=2) + "\n")
    return _exit_code(result.status)


def run_fixture(
    profile: Profile,
    firmware: Firmware,
    fixture: Path,
    artifacts: Path,
    *,
    expected_build: str | None,
    expected_test: str | None,
) -> int:
    """Offline run over a recorded RTT log (no board or USB access)."""
    raw = fixture.read_bytes()
    return evaluate_and_publish(
        raw=raw,
        artifacts=artifacts,
        firmware=firmware,
        profile=profile,
        expected_build=expected_build,
        expected_test=expected_test,
        flash_log=f"fixture run: {fixture}\n",
    )


def run_physical(
    profile: Profile,
    firmware: Firmware,
    artifacts: Path,
    adapter: CaptureAdapter,
    *,
    expected_build: str | None,
    expected_test: str | None,
    cancel: Any = None,
) -> int:
    """Run against the physical rig; adapter failures are infra errors."""
    try:
        session = adapter.run_session(
            profile.probe_serial, firmware.elf, float(profile.test_timeout_s), cancel
        )
    except swd.CaptureTimeout as exc:
        return evaluate_and_publish(
            raw=exc.data,
            artifacts=artifacts,
            firmware=firmware,
            profile=profile,
            expected_build=expected_build,
            expected_test=expected_test,
            timed_out=True,
            flash_log="RTT capture timed out\n",
            openocd_log=exc.log,
        )
    except swd.AdapterError as exc:
        _write_infra_result(artifacts, f"{type(exc).__name__}: {exc}", getattr(exc, "log", ""))
        return EXIT_INFRA
    raw = bytes(getattr(session, "rtt", b""))
    flash_log = str(getattr(session, "flash_log", ""))
    openocd_log = str(getattr(session, "openocd_log", ""))
    if not raw.strip():
        _write_infra_result(artifacts, "empty RTT capture", openocd_log)
        return EXIT_INFRA
    return evaluate_and_publish(
        raw=raw,
        artifacts=artifacts,
        firmware=firmware,
        profile=profile,
        expected_build=expected_build,
        expected_test=expected_test,
        timed_out=True,
        flash_log=flash_log,
        openocd_log=openocd_log,
    )


def main(argv: list[str] | None = None) -> int:
    """CLI entry point for local and CI HIL runs."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", type=Path, required=True)
    parser.add_argument("--firmware", type=Path)
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--fixture", type=Path, help="Recorded RTT log (no board)")
    parser.add_argument("--artifacts", type=Path, required=True)
    parser.add_argument("--build-id")
    parser.add_argument("--test-id")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)
    try:
        profile = load_profile(args.profile)
        firmware = select_firmware(profile, elf=args.firmware, manifest_path=args.manifest)
    except (ValueError, OSError, json.JSONDecodeError) as exc:
        print(f"hil runner: {exc}", file=sys.stderr)
        _write_infra_result(args.artifacts, str(exc))
        return EXIT_INFRA
    if args.fixture is not None:
        return run_fixture(
            profile,
            firmware,
            args.fixture,
            args.artifacts,
            expected_build=args.build_id,
            expected_test=args.test_id,
        )
    if args.dry_run:
        print(
            json.dumps(
                {
                    "dry_run": True,
                    "profile": profile.name,
                    "target": profile.target,
                    "firmware_sha256": firmware.sha256,
                    "artifacts": str(args.artifacts),
                },
                indent=2,
            )
        )
        return EXIT_PASS
    expected_build = args.build_id or firmware.build_id
    if not expected_build:
        message = "missing expected build ID for physical firmware run"
        print(f"hil runner: {message}", file=sys.stderr)
        _write_infra_result(args.artifacts, message)
        return EXIT_INFRA
    if expected_build.encode() not in firmware.elf.read_bytes():
        message = f"build ID '{expected_build}' is not embedded in firmware ELF"
        print(f"hil runner: {message}", file=sys.stderr)
        _write_infra_result(args.artifacts, message)
        return EXIT_INFRA
    adapter = swd.OpenOcdAdapter(
        executable=profile.openocd_executable,
        interface_cfg=profile.interface_cfg,
        target_cfg=profile.target_cfg,
        transport=profile.transport,
        speed_khz=profile.swd_speed_khz,
        rtt_address=profile.rtt_address,
        rtt_size=profile.rtt_size,
        rtt_channel=profile.rtt_channel,
        flash_timeout_s=float(profile.flash_timeout_s),
    )
    return run_physical(
        profile,
        firmware,
        args.artifacts,
        adapter,
        expected_build=args.build_id,
        expected_test=args.test_id,
    )


if __name__ == "__main__":
    raise SystemExit(main())
