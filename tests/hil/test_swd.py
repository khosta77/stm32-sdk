"""Host tests for the SWD adapter using fake processes."""

from __future__ import annotations

import subprocess
import tempfile
import threading
import unittest
from pathlib import Path
from typing import Any

import swd


class _Completed:
    def __init__(self, returncode: int = 0, stdout: str = "", stderr: str = "") -> None:
        self.returncode = returncode
        self.stdout = stdout
        self.stderr = stderr


def _serial_runner(found: bool) -> Any:
    def runner(cmd: list[str], **_kwargs: Any) -> _Completed:
        joined = " ".join(cmd)
        if "--version" in cmd:
            return _Completed(0, "Open On-Chip Debugger 0.12.0\n")
        if "adapter list" in joined:
            out = "1: stlink serial: ABC123\n" if found else "no adapters\n"
            return _Completed(0, out)
        return _Completed(0, "flash ok\n")

    return runner


class _FakeProc:
    def __init__(self, output: bytes = b"", returncode: int | None = None) -> None:
        self.stdout = _Pipe(output)
        self.stderr = _Pipe(b"")
        self.returncode = returncode
        self.terminated = False
        self.killed = False
        self._polls = 0
        self.exit_when_drained = False

    def poll(self) -> int | None:
        self._polls += 1
        if self.exit_when_drained and self.stdout.pos >= len(self.stdout.data):
            self.returncode = 0
        return self.returncode

    def terminate(self) -> None:
        self.terminated = True
        self.returncode = -15

    def kill(self) -> None:
        self.killed = True
        self.returncode = -9

    def wait(self, timeout: float | None = None) -> int:
        if self.returncode is None:
            raise subprocess.TimeoutExpired("openocd", timeout or 0)
        return self.returncode


class _Pipe:
    def __init__(self, data: bytes) -> None:
        self.data = data
        self.pos = 0

    def read(self, _n: int = -1) -> bytes:
        if self.pos >= len(self.data):
            return b""
        chunk = self.data[self.pos : self.pos + 64]
        self.pos += len(chunk)
        return chunk


class SwdAdapterTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.lock_dir = Path(self.tmp.name) / "locks"
        self.fw = Path(self.tmp.name) / "firmware.elf"
        self.fw.write_bytes(b"elf")

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_missing_probe(self) -> None:
        adapter = swd.OpenOcdAdapter(
            lock_dir=self.lock_dir, runner=_serial_runner(found=False)
        )
        with self.assertRaises(swd.ProbeNotFound):
            adapter.run_session("ABC123", self.fw, 0.1)
        self.assertFalse(any(self.lock_dir.glob("*.lock")))

    def test_session_success_and_unlock(self) -> None:
        proc = _FakeProc(b"RTT line\n")

        def fake_popen(*_args: Any, **_kwargs: Any) -> _FakeProc:
            proc.returncode = None
            proc.exit_when_drained = True
            return proc

        adapter = swd.OpenOcdAdapter(
            lock_dir=self.lock_dir, runner=_serial_runner(True), popen=fake_popen
        )
        result = adapter.run_session("ABC123", self.fw, 1.0)
        self.assertIn(b"RTT line", result.rtt)
        self.assertIn("flash ok", result.flash_log)
        self.assertFalse(any(self.lock_dir.glob("*.lock")))

    def test_busy_probe_conflict(self) -> None:
        adapter = swd.OpenOcdAdapter(
            lock_dir=self.lock_dir, runner=_serial_runner(True)
        )
        lock = adapter._acquire("ABC123")
        try:
            with self.assertRaises(swd.ProbeBusy):
                adapter.run_session("ABC123", self.fw, 0.1)
        finally:
            adapter._release(lock)

    def test_flash_failure_unlocks(self) -> None:
        def failing_flash(cmd: list[str], **_kwargs: Any) -> _Completed:
            if "adapter list" in " ".join(cmd):
                return _Completed(0, "1: stlink serial: ABC123\n")
            return _Completed(1, "", "verify failed")

        adapter = swd.OpenOcdAdapter(lock_dir=self.lock_dir, runner=failing_flash)
        with self.assertRaises(swd.FlashFailed):
            adapter.run_session("ABC123", self.fw, 0.1)
        self.assertFalse(any(self.lock_dir.glob("*.lock")))

    def test_capture_timeout_cleans_process(self) -> None:
        proc = _FakeProc(b"")

        def fake_popen(*_args: Any, **_kwargs: Any) -> _FakeProc:
            proc.returncode = None
            return proc

        adapter = swd.OpenOcdAdapter(
            lock_dir=self.lock_dir, runner=_serial_runner(True), popen=fake_popen
        )
        with self.assertRaises(swd.CaptureTimeout):
            adapter.capture_rtt("ABC123", 0.05, poll=0.01)
        self.assertTrue(proc.terminated or proc.killed)

    def test_capture_cancel_cleans_process(self) -> None:
        proc = _FakeProc(b"")
        cancel = threading.Event()
        cancel.set()

        def fake_popen(*_args: Any, **_kwargs: Any) -> _FakeProc:
            proc.returncode = None
            return proc

        adapter = swd.OpenOcdAdapter(
            lock_dir=self.lock_dir, runner=_serial_runner(True), popen=fake_popen
        )
        with self.assertRaises(swd.CaptureCancelled):
            adapter.capture_rtt("ABC123", 1.0, cancel=cancel)
        self.assertTrue(proc.terminated or proc.killed)

    def test_probe_list_parser_and_version(self) -> None:
        self.assertEqual(
            swd.parse_probe_list("1: stlink serial: ABC123\n"),
            [swd.Probe(serial="ABC123")],
        )
        adapter = swd.OpenOcdAdapter(runner=_serial_runner(True))
        self.assertIn("Open On-Chip Debugger", adapter.version())


if __name__ == "__main__":
    unittest.main()
