"""Offline integration tests for OpenOCD command construction, TCP and cleanup."""

from __future__ import annotations

import os
import socket
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

import runner
import swd

HERE = Path(__file__).resolve().parent


def _free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def _fake_openocd(directory: Path, mode: str, delay: float = 0.0) -> Path:
    log_path = directory / "argv.log"
    pid_path = directory / "capture.pid"
    payload = "RTT/1 BUILD b1 TEST t1 SEQ 1 RESULT PASS c1\n"
    script = f"""#!{sys.executable}
import os
import socket
import sys
import time

MODE = {mode!r}
LOG_PATH = {str(log_path)!r}
PID_PATH = {str(pid_path)!r}
PAYLOAD = {payload!r}
ARGS = sys.argv[1:]
with open(LOG_PATH, "a", encoding="utf-8") as handle:
    handle.write("ARGV " + " ".join(ARGS) + "\\n")

if "--version" in ARGS:
    print("Open On-Chip Debugger 0.12.0")
    sys.exit(0)

if any("program " in arg for arg in ARGS):
    if MODE == "no_probe":
        sys.stderr.write("Error: No device matches the serial string\\n")
        sys.exit(255)
    if MODE == "verify_error":
        sys.stderr.write("Error: VERIFY FAILED\\n")
        sys.exit(1)
    sys.stdout.write("flash ok\\n")
    sys.exit(0)

with open(PID_PATH, "w", encoding="utf-8") as handle:
    handle.write(str(os.getpid()))

if MODE == "hung":
    time.sleep(60)
    sys.exit(0)
if MODE == "no_probe_capture":
    sys.stderr.write("Error: no device found\\n")
    sys.exit(255)

start = next(arg for arg in ARGS if arg.startswith("rtt server start "))
port = int(start.split()[3])
time.sleep({delay!r})
server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
server.bind(("127.0.0.1", port))
server.listen(1)
print("Info : Listening on port %d for rtt connections" % port, flush=True)
connection, _address = server.accept()
if MODE == "disconnect":
    connection.sendall(PAYLOAD[:10].encode())
    connection.close()
    server.close()
    time.sleep(1)
    sys.exit(0)
connection.sendall(PAYLOAD.encode())
try:
    while True:
        time.sleep(0.1)
except KeyboardInterrupt:
    connection.close()
    server.close()
"""
    path = directory / f"fake-openocd-{mode}-{int(delay * 1000)}.py"
    path.write_text(script)
    path.chmod(0o755)
    return path


class SwdIntegrationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.lock_dir = self.root / "locks"
        self.fw = self.root / "firmware.elf"
        self.fw.write_bytes(b"elf")
        self.profiles = [
            runner.load_profile(HERE / "profiles" / "f4-discovery.toml"),
            runner.load_profile(HERE / "profiles" / "g0-board.toml"),
        ]

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def _adapter(
        self,
        profile: runner.Profile,
        executable: Path,
        port: int,
        connect_timeout_s: float = 2.0,
    ) -> swd.OpenOcdAdapter:
        return swd.OpenOcdAdapter(
            executable=str(executable),
            interface_cfg=profile.interface_cfg,
            target_cfg=profile.target_cfg,
            transport=profile.transport,
            speed_khz=profile.swd_speed_khz,
            rtt_address=profile.rtt_address,
            rtt_size=profile.rtt_size,
            rtt_channel=profile.rtt_channel,
            rtt_port=port,
            connect_timeout_s=connect_timeout_s,
            lock_dir=self.lock_dir,
        )

    def _assert_process_dead(self, directory: Path) -> None:
        pid = int((directory / "capture.pid").read_text())
        with self.assertRaises(ProcessLookupError):
            os.kill(pid, 0)

    def _assert_port_released(self, port: int) -> None:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            sock.bind(("127.0.0.1", port))

    def test_profiles_select_backend_target_transport_and_serial(self) -> None:
        for profile, expected_target in (
            (self.profiles[0], "target/stm32f4x.cfg"),
            (self.profiles[1], "target/stm32g0x.cfg"),
        ):
            with self.subTest(profile=profile.name):
                work = self.root / profile.name
                work.mkdir()
                exe = _fake_openocd(work, "capture", delay=0.1)
                port = _free_port()
                adapter = self._adapter(profile, exe, port)
                self.assertEqual(profile.interface_cfg, "interface/stlink.cfg")
                self.assertEqual(profile.transport, "hla_swd")
                self.assertEqual(profile.target_cfg, expected_target)
                session = adapter.run_session(profile.probe_serial, self.fw, 0.3)
                self.assertIn(b"RTT/1 BUILD b1", session.rtt)
                self.assertIn("Listening on port", session.openocd_log)
                log_text = (work / "argv.log").read_text()
                flash_line = next(line for line in log_text.splitlines() if "program " in line)
                capture_line = next(line for line in log_text.splitlines() if "rtt server" in line)
                for expected in (
                    "-f interface/stlink.cfg",
                    "transport select hla_swd",
                    f"adapter serial {profile.probe_serial}",
                    f"-f {expected_target}",
                    f"adapter speed {profile.swd_speed_khz}",
                    "verify reset exit",
                ):
                    self.assertIn(expected, flash_line)
                for expected in (
                    "-f interface/stlink.cfg",
                    "transport select hla_swd",
                    f"adapter serial {profile.probe_serial}",
                    f"-f {expected_target}",
                    f"adapter speed {profile.swd_speed_khz}",
                    'if {[[target current] curstate] eq "halted"} { resume }',
                    f"rtt setup 0x{profile.rtt_address:08x} {profile.rtt_size} \"SEGGER RTT\"",
                    "rtt start",
                    f"rtt server start {port} {profile.rtt_channel}",
                ):
                    self.assertIn(expected, capture_line)
                self.assertFalse(any(self.lock_dir.glob("*.lock")))
                self._assert_process_dead(work)
                self._assert_port_released(port)

    def test_flash_missing_probe_and_verify_error_unlock(self) -> None:
        profile = self.profiles[0]
        for mode, error_type in (
            ("no_probe", swd.ProbeNotFound),
            ("verify_error", swd.FlashFailed),
        ):
            with self.subTest(mode=mode):
                work = self.root / f"{mode}-{profile.name}"
                work.mkdir()
                exe = _fake_openocd(work, mode)
                adapter = self._adapter(profile, exe, _free_port())
                with self.assertRaises(error_type):
                    adapter.run_session(profile.probe_serial, self.fw, 0.2)
                self.assertFalse(any(self.lock_dir.glob("*.lock")))

    def test_capture_no_probe_exits_without_server(self) -> None:
        profile = self.profiles[1]
        work = self.root / "no-probe-capture"
        work.mkdir()
        exe = _fake_openocd(work, "no_probe_capture")
        adapter = self._adapter(profile, exe, _free_port())
        with self.assertRaises(swd.ProbeNotFound):
            adapter.run_session(profile.probe_serial, self.fw, 0.3)
        self.assertFalse(any(self.lock_dir.glob("*.lock")))
        self._assert_process_dead(work)

    def test_hung_process_is_bounded_and_cleaned(self) -> None:
        profile = self.profiles[0]
        work = self.root / "hung"
        work.mkdir()
        exe = _fake_openocd(work, "hung")
        port = _free_port()
        adapter = self._adapter(profile, exe, port, connect_timeout_s=0.15)
        started = time.monotonic()
        with self.assertRaises(swd.CaptureTimeout) as caught:
            adapter.run_session(profile.probe_serial, self.fw, 0.15)
        self.assertLess(time.monotonic() - started, 3.0)
        self.assertEqual(caught.exception.data, b"")
        self.assertFalse(any(self.lock_dir.glob("*.lock")))
        self._assert_process_dead(work)

    def test_tcp_disconnect_is_error_and_unlocks(self) -> None:
        profile = self.profiles[1]
        work = self.root / "disconnect"
        work.mkdir()
        exe = _fake_openocd(work, "disconnect")
        port = _free_port()
        adapter = self._adapter(profile, exe, port)
        with self.assertRaises(swd.CaptureError) as caught:
            adapter.run_session(profile.probe_serial, self.fw, 1.0)
        self.assertIn("closed before capture deadline", str(caught.exception))
        self.assertFalse(any(self.lock_dir.glob("*.lock")))
        self._assert_process_dead(work)
        self._assert_port_released(port)

    def test_capture_cancel_cleans_process_and_port(self) -> None:
        profile = self.profiles[0]
        work = self.root / "cancel"
        work.mkdir()
        exe = _fake_openocd(work, "capture")
        port = _free_port()
        adapter = self._adapter(profile, exe, port)
        cancel = threading.Event()

        def trigger() -> None:
            deadline = time.monotonic() + 2.0
            while not (work / "capture.pid").exists() and time.monotonic() < deadline:
                time.sleep(0.01)
            time.sleep(0.05)
            cancel.set()

        threading.Thread(target=trigger, daemon=True).start()
        with self.assertRaises(swd.CaptureCancelled):
            adapter.run_session(profile.probe_serial, self.fw, 2.0, cancel=cancel)
        self.assertFalse(any(self.lock_dir.glob("*.lock")))
        self._assert_process_dead(work)
        self._assert_port_released(port)

    def test_busy_probe_conflict(self) -> None:
        profile = self.profiles[0]
        work = self.root / "busy"
        work.mkdir()
        exe = _fake_openocd(work, "capture")
        adapter = self._adapter(profile, exe, _free_port())
        lock = adapter._acquire(profile.probe_serial)
        try:
            with self.assertRaises(swd.ProbeBusy):
                adapter.run_session(profile.probe_serial, self.fw, 0.1)
        finally:
            adapter._release(lock)

    def test_version_and_invalid_serial(self) -> None:
        work = self.root / "version"
        work.mkdir()
        exe = _fake_openocd(work, "capture")
        adapter = self._adapter(self.profiles[0], exe, _free_port())
        self.assertIn("Open On-Chip Debugger", adapter.version())
        with self.assertRaises(swd.ProbeNotFound):
            adapter.flash("bad serial;", self.fw)


if __name__ == "__main__":
    unittest.main()
