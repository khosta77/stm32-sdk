"""SWD flash + RTT capture adapter (OpenOCD primary, mockable in tests)."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import tempfile
import threading
import time
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path
from typing import Any

PRIMARY_ADAPTER = "openocd"
PINNED_ADAPTER_NOTE = "OpenOCD >= 0.12 with its RTT helper"


class AdapterError(RuntimeError):
    """Base class for adapter/infrastructure errors."""


class ProbeNotFound(AdapterError):
    """No probe with the requested serial is attached."""


class ProbeBusy(AdapterError):
    """The probe is already locked by another run."""


class FlashFailed(AdapterError):
    """At least one flash/verify step failed."""


class CaptureError(AdapterError):
    """RTT capture failed before producing data."""


class CaptureTimeout(CaptureError):
    """RTT capture hit its time budget."""

    def __init__(self, data: bytes) -> None:
        super().__init__("RTT capture timed out")
        self.data = data


class CaptureCancelled(CaptureError):
    """RTT capture was cancelled."""


@dataclass(frozen=True)
class Probe:
    """One attached SWD probe."""

    serial: str
    transport: str = "swd"


@dataclass(frozen=True)
class SessionResult:
    """Artifacts of one flash + capture session."""

    flash_log: str
    rtt: bytes


def parse_probe_list(output: str) -> list[Probe]:
    """Parse serials out of ``openocd -c 'adapter list'`` output."""
    probes: list[Probe] = []
    for line in output.splitlines():
        match = re.search(r"serial\s*[:=]?\s*([0-9A-Za-z_-]+)", line, re.IGNORECASE)
        if match:
            probes.append(Probe(serial=match.group(1)))
        elif line.strip().startswith("adapter") and "serial" in line.lower():
            parts = line.replace(",", " ").split()
            for token in reversed(parts):
                if re.fullmatch(r"[0-9A-Za-z_-]{4,}", token):
                    probes.append(Probe(serial=token))
                    break
    return probes


class OpenOcdAdapter:
    """Primary adapter: select probe by serial, flash/verify, capture RTT."""

    def __init__(
        self,
        *,
        executable: str = "openocd",
        target_cfg: str = "target/stm32f4x.cfg",
        lock_dir: Path | None = None,
        runner: Callable[..., Any] | None = None,
        popen: Callable[..., Any] | None = None,
    ) -> None:
        self.executable = executable
        self.target_cfg = target_cfg
        self.lock_dir = lock_dir or Path(tempfile.gettempdir()) / "stmtool-hil-locks"
        self.runner = runner or subprocess.run
        self.popen = popen or subprocess.Popen

    def version(self) -> str:
        """Return the adapter version line (empty on failure)."""
        try:
            result = self.runner(
                [self.executable, "--version"], capture_output=True, text=True, check=False
            )
        except FileNotFoundError as exc:
            raise AdapterError("openocd not found") from exc
        text = (result.stdout or result.stderr or "").strip()
        return text.splitlines()[0] if text else ""

    def list_probes(self) -> list[Probe]:
        """List attached probes via the configured OpenOCD executable."""
        try:
            result = self.runner(
                [self.executable, "-c", "adapter list", "-c", "exit"],
                capture_output=True,
                text=True,
                check=False,
            )
        except FileNotFoundError as exc:
            raise AdapterError("openocd not found") from exc
        if result.returncode != 0:
            raise AdapterError((result.stderr or "").strip() or "adapter list failed")
        return parse_probe_list(result.stdout or "")

    def select_probe(self, serial: str) -> Probe:
        """Return the probe matching ``serial`` or raise ``ProbeNotFound``."""
        for probe in self.list_probes():
            if probe.serial == serial:
                return probe
        raise ProbeNotFound(f"probe with serial '{serial}' not found")

    def _lock_path(self, serial: str) -> Path:
        return self.lock_dir / f"{serial}.lock"

    def _acquire(self, serial: str) -> Path:
        self.lock_dir.mkdir(parents=True, exist_ok=True)
        lock = self._lock_path(serial)
        try:
            os.mkdir(lock)
        except FileExistsError as exc:
            raise ProbeBusy(f"probe '{serial}' is busy") from exc
        return lock

    @staticmethod
    def _release(lock: Path) -> None:
        shutil.rmtree(lock, ignore_errors=True)

    def flash(self, serial: str, firmware: Path) -> str:
        """Program and verify ``firmware`` through the selected probe."""
        if not firmware.is_file():
            raise FlashFailed(f"firmware not found: {firmware}")
        cmd = [
            self.executable,
            "-f",
            self.target_cfg,
            "-c",
            f"adapter serial {serial}",
            "-c",
            f"program {firmware} verify reset exit",
        ]
        try:
            result = self.runner(cmd, capture_output=True, text=True, check=False)
        except FileNotFoundError as exc:
            raise AdapterError("openocd not found") from exc
        log = (result.stdout or "") + (result.stderr or "")
        if result.returncode != 0:
            raise FlashFailed(log.strip() or f"openocd exited with {result.returncode}")
        return log

    def capture_rtt(
        self,
        serial: str,
        seconds: float,
        cancel: threading.Event | None = None,
        poll: float = 0.02,
    ) -> bytes:
        """Capture raw RTT bytes for at most ``seconds`` with guaranteed cleanup."""
        cmd = [
            self.executable,
            "-f",
            self.target_cfg,
            "-c",
            f"adapter serial {serial}",
            "-c",
            "init",
            "-c",
            "rtt server start 9090 0",
        ]
        try:
            proc = self.popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        except FileNotFoundError as exc:
            raise AdapterError("openocd not found") from exc
        data = b""
        deadline = time.monotonic() + seconds
        try:
            while time.monotonic() < deadline:
                if cancel is not None and cancel.is_set():
                    raise CaptureCancelled("RTT capture cancelled")
                if proc.poll() is not None:
                    if proc.returncode != 0:
                        err = proc.stderr.read() if proc.stderr else b""
                        raise CaptureError(err.decode(errors="replace") or "capture process died")
                    break
                chunk = proc.stdout.read(64) if proc.stdout else b""
                if chunk:
                    data += chunk
                else:
                    time.sleep(poll)
            else:
                raise CaptureTimeout(data)
            return data
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()

    def run_session(
        self,
        serial: str,
        firmware: Path,
        capture_seconds: float,
        cancel: threading.Event | None = None,
    ) -> SessionResult:
        """Lock probe, select it, flash, capture RTT and always unlock."""
        lock = self._acquire(serial)
        try:
            self.select_probe(serial)
            flash_log = self.flash(serial, firmware)
            raw = self.capture_rtt(serial, capture_seconds, cancel)
            return SessionResult(flash_log=flash_log, rtt=raw)
        finally:
            self._release(lock)
