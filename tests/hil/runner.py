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
    return Profile(
        name=profile["name"],
        board=profile["board"],
        target=profile["target"],
        probe=profile["probe"],
        probe_serial=profile["probe_serial"],
        test_timeout_s=test_timeout,
        uarts=dict(data.get("uarts", {})),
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
    return Firmware(
        elf=elf,
        sha256=sha256_file(elf),
        build_id=build_id if isinstance(build_id, str) else None,
        chip=chip if isinstance(chip, str) else None,
        board=board if isinstance(board, str) else None,
    )


def _write_infra_result(artifacts: Path, reason: str) -> None:
    artifacts.mkdir(parents=True, exist_ok=True)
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
) -> int:
    """Run the shared evaluation/report pipeline for one capture."""
    artifacts.mkdir(parents=True, exist_ok=True)
    (artifacts / "flash.log").write_text(flash_log)
    text = raw.decode("utf-8", errors="replace")
    result = rtt.evaluate_text(
        text,
        expected_build=expected_build or firmware.build_id,
        expected_test=expected_test,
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
        )
    except swd.AdapterError as exc:
        _write_infra_result(artifacts, f"{type(exc).__name__}: {exc}")
        return EXIT_INFRA
    raw = bytes(getattr(session, "rtt", b""))
    flash_log = str(getattr(session, "flash_log", ""))
    if not raw.strip():
        _write_infra_result(artifacts, "empty RTT capture")
        return EXIT_INFRA
    return evaluate_and_publish(
        raw=raw,
        artifacts=artifacts,
        firmware=firmware,
        profile=profile,
        expected_build=expected_build,
        expected_test=expected_test,
        flash_log=flash_log,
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
    adapter = swd.OpenOcdAdapter(executable=profile.probe, target_cfg="target/stm32f4x.cfg")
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
