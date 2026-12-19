"""SWD flash + RTT capture adapter (OpenOCD primary, mockable in tests)."""

from __future__ import annotations

import os
import re
import shutil
import socket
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

_NO_PROBE_MARKERS = (
    "no device matches the serial string",
    "no device found",
    "open failed",
    "unable to find a matching",
    "no matching device",
    "could not find",
)
_TCL_SAFE_RE = re.compile(r"^[0-9A-Za-z_./:+-]+$")
_SERIAL_RE = re.compile(r"^[0-9A-Za-z_.:-]+$")
_TRANSPORT_RE = re.compile(r"^[A-Za-z0-9_]+$")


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

    def __init__(self, message: str, log: str = "") -> None:
        super().__init__(message)
        self.log = log


class CaptureTimeout(CaptureError):
    """RTT capture hit its time budget."""

    def __init__(self, data: bytes, log: str = "") -> None:
        super().__init__("RTT capture timed out", log)
        self.data = data


class CaptureCancelled(CaptureError):
    """RTT capture was cancelled."""

    def __init__(self, message: str = "RTT capture was cancelled", log: str = "") -> None:
        super().__init__(message, log)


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
    openocd_log: str = ""


def _tcl_word(value: str) -> str:
    if value and _TCL_SAFE_RE.fullmatch(value):
        return value
    escaped = (
        value.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("$", "\\$")
        .replace("[", "\\[")
        .replace("]", "\\]")
    )
    return f'"{escaped}"'


def _free_tcp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def _is_no_probe_log(log: str) -> bool:
    lowered = log.lower()
    return any(marker in lowered for marker in _NO_PROBE_MARKERS)


class OpenOcdAdapter:
    """Primary adapter: select probe by serial, flash/verify, capture RTT."""

    def __init__(
        self,
        *,
        executable: str = "openocd",
        interface_cfg: str = "interface/stlink.cfg",
        target_cfg: str = "target/stm32f4x.cfg",
        transport: str = "hla_swd",
        speed_khz: int = 2000,
        rtt_address: int = 0x20000000,
        rtt_size: int = 0x20000,
        rtt_id: str = "SEGGER RTT",
        rtt_channel: int = 0,
        rtt_port: int = 0,
        connect_timeout_s: float = 5.0,
        flash_timeout_s: float = 30.0,
        lock_dir: Path | None = None,
        runner: Callable[..., Any] | None = None,
        popen: Callable[..., Any] | None = None,
    ) -> None:
        if not _TRANSPORT_RE.fullmatch(transport):
            raise AdapterError(f"invalid OpenOCD transport: {transport!r}")
        if speed_khz <= 0:
            raise AdapterError("adapter speed must be positive")
        if rtt_size <= 0 or rtt_channel < 0 or rtt_port < 0:
            raise AdapterError("invalid RTT parameters")
        self.executable = executable
        self.interface_cfg = interface_cfg
        self.target_cfg = target_cfg
        self.transport = transport
        self.speed_khz = speed_khz
        self.rtt_address = rtt_address
        self.rtt_size = rtt_size
        self.rtt_id = rtt_id
        self.rtt_channel = rtt_channel
        self.rtt_port = rtt_port
        self.connect_timeout_s = connect_timeout_s
        self.flash_timeout_s = flash_timeout_s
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

    def _base_command(self, serial: str) -> list[str]:
        if not _SERIAL_RE.fullmatch(serial):
            raise ProbeNotFound(f"invalid probe serial: {serial!r}")
        return [
            self.executable,
            "-f",
            self.interface_cfg,
            "-c",
            f"transport select {self.transport}",
            "-c",
            f"adapter serial {_tcl_word(serial)}",
            "-f",
            self.target_cfg,
            "-c",
            f"adapter speed {self.speed_khz}",
        ]

    def _flash_command(self, serial: str, firmware: Path) -> list[str]:
        cmd = self._base_command(serial)
        cmd.extend(["-c", f"program {_tcl_word(str(firmware))} verify reset exit"])
        return cmd

    def _capture_command(self, serial: str, port: int) -> list[str]:
        cmd = self._base_command(serial)
        address = f"0x{self.rtt_address:08x}"
        cmd.extend(
            [
                "-c",
                "init",
                "-c",
                'if {[[target current] curstate] eq "halted"} { resume }',
                "-c",
                f"rtt setup {address} {self.rtt_size} {_tcl_word(self.rtt_id)}",
                "-c",
                "rtt start",
                "-c",
                f"rtt server start {port} {self.rtt_channel}",
            ]
        )
        return cmd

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
        cmd = self._flash_command(serial, firmware)
        try:
            result = self.runner(
                cmd,
                capture_output=True,
                text=True,
                check=False,
                timeout=self.flash_timeout_s,
            )
        except FileNotFoundError as exc:
            raise AdapterError("openocd not found") from exc
        except subprocess.TimeoutExpired as exc:
            raise FlashFailed("openocd flash timed out") from exc
        log = (result.stdout or "") + (result.stderr or "")
        if result.returncode != 0:
            if _is_no_probe_log(log):
                raise ProbeNotFound(log.strip() or f"probe '{serial}' not found")
            if "verify" in log.lower():
                raise FlashFailed(f"verify failed: {log.strip()}")
            raise FlashFailed(log.strip() or f"openocd exited with {result.returncode}")
        return log

    @staticmethod
    def _drain_pipe(stream: Any, chunks: list[bytes]) -> None:
        try:
            while True:
                chunk = stream.read(4096)
                if not chunk:
                    break
                if isinstance(chunk, str):
                    chunk = chunk.encode()
                chunks.append(chunk)
        except (OSError, ValueError):
            pass

    @staticmethod
    def _log_text(chunks_out: list[bytes], chunks_err: list[bytes]) -> str:
        return (b"".join(chunks_out) + b"".join(chunks_err)).decode("utf-8", errors="replace")

    @staticmethod
    def _stop_process(proc: Any, threads: list[threading.Thread]) -> None:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        else:
            try:
                proc.wait(timeout=0.5)
            except (subprocess.TimeoutExpired, OSError):
                pass
        for thread in threads:
            thread.join(timeout=1)
        for stream in (getattr(proc, "stdout", None), getattr(proc, "stderr", None)):
            if stream is not None:
                try:
                    stream.close()
                except (OSError, ValueError):
                    pass

    def _capture(
        self,
        serial: str,
        seconds: float,
        cancel: threading.Event | None,
        poll: float,
    ) -> tuple[bytes, str]:
        port = self.rtt_port or _free_tcp_port()
        cmd = self._capture_command(serial, port)
        try:
            proc = self.popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        except FileNotFoundError as exc:
            raise AdapterError("openocd not found") from exc
        out_chunks: list[bytes] = []
        err_chunks: list[bytes] = []
        threads: list[threading.Thread] = []
        for stream, chunks in ((proc.stdout, out_chunks), (proc.stderr, err_chunks)):
            if stream is not None:
                thread = threading.Thread(
                    target=self._drain_pipe, args=(stream, chunks), daemon=True
                )
                thread.start()
                threads.append(thread)

        sock: socket.socket | None = None
        data = bytearray()
        started = time.monotonic()
        deadline = started + max(0.0, seconds)
        connect_deadline = min(deadline, started + max(0.0, self.connect_timeout_s))
        completed = False
        try:
            connected = False
            while time.monotonic() < connect_deadline:
                if cancel is not None and cancel.is_set():
                    raise CaptureCancelled(log=self._log_text(out_chunks, err_chunks))
                code = proc.poll()
                if code is not None:
                    log = self._log_text(out_chunks, err_chunks)
                    if _is_no_probe_log(log):
                        raise ProbeNotFound(log.strip() or f"probe '{serial}' not found")
                    raise CaptureError(
                        f"OpenOCD exited with code {code} before RTT TCP connect",
                        log=log,
                    )
                remaining = max(0.0, connect_deadline - time.monotonic())
                try:
                    sock = socket.create_connection(
                        ("127.0.0.1", port), timeout=min(0.2, max(0.01, remaining))
                    )
                    connected = True
                    break
                except OSError:
                    time.sleep(min(poll, max(0.005, remaining)))
            if not connected:
                raise CaptureTimeout(
                    bytes(data), log=self._log_text(out_chunks, err_chunks)
                )
            sock.settimeout(poll)
            while True:
                if cancel is not None and cancel.is_set():
                    raise CaptureCancelled(log=self._log_text(out_chunks, err_chunks))
                code = proc.poll()
                if code is not None:
                    raise CaptureError(
                        f"OpenOCD exited with code {code} during RTT capture",
                        log=self._log_text(out_chunks, err_chunks),
                    )
                if time.monotonic() >= deadline:
                    completed = True
                    break
                try:
                    chunk = sock.recv(4096)
                except socket.timeout:
                    continue
                except OSError as exc:
                    raise CaptureError(
                        f"RTT TCP read failed: {exc}",
                        log=self._log_text(out_chunks, err_chunks),
                    ) from exc
                if not chunk:
                    raise CaptureError(
                        "RTT TCP connection closed before capture deadline",
                        log=self._log_text(out_chunks, err_chunks),
                    )
                data.extend(chunk)
        finally:
            if sock is not None:
                sock.close()
            self._stop_process(proc, threads)
        if not completed:
            raise CaptureError("RTT capture did not complete")
        return bytes(data), self._log_text(out_chunks, err_chunks)

    def capture_rtt(
        self,
        serial: str,
        seconds: float,
        cancel: threading.Event | None = None,
        poll: float = 0.02,
    ) -> bytes:
        """Capture raw RTT bytes over TCP for at most ``seconds`` with cleanup."""
        data, _log = self._capture(serial, seconds, cancel, poll)
        return data

    def run_session(
        self,
        serial: str,
        firmware: Path,
        capture_seconds: float,
        cancel: threading.Event | None = None,
    ) -> SessionResult:
        """Lock probe, flash, capture RTT over TCP and always unlock."""
        lock = self._acquire(serial)
        try:
            flash_log = self.flash(serial, firmware)
            raw, capture_log = self._capture(serial, capture_seconds, cancel, 0.02)
            return SessionResult(
                flash_log=flash_log,
                rtt=raw,
                openocd_log=capture_log,
            )
        finally:
            self._release(lock)
