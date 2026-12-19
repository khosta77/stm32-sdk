"""Offline UART transport tests for both HIL rig profiles."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

import runner
import uart_transport

HERE = Path(__file__).resolve().parent


class UartTransportTests(unittest.TestCase):
    def setUp(self) -> None:
        self.profiles = [
            runner.load_profile(HERE / "profiles" / "f4-discovery.toml"),
            runner.load_profile(HERE / "profiles" / "g0-board.toml"),
        ]

    def test_profiles_require_configured_uart_and_mode(self) -> None:
        f4, g0 = self.profiles
        self.assertEqual(f4.uart_test_mode, "loopback")
        self.assertEqual(f4.uart_test_role, "loopback")
        self.assertEqual(g0.uart_test_mode, "host-echo")
        self.assertEqual(g0.uart_test_role, "console")
        self.assertEqual(g0.uarts["console"]["device"], "/dev/cu.usbserial-A50285BI")
        self.assertEqual(g0.uarts["console"]["fixture"], "FT232RL J301")

    def test_both_profiles_accept_correct_frame(self) -> None:
        frame = bytes(range(0x31, 0x41))
        for profile in self.profiles:
            with self.subTest(profile=profile.name):
                transport = uart_transport.transport_for_profile(profile)
                self.assertEqual(transport.mode, profile.uart_test_mode)
                result = uart_transport.check_frame(transport, frame)
                self.assertEqual(result.check_id, "uart-echo")
                self.assertEqual(result.status, "PASS")
                if profile.uart_test_mode == "host-echo":
                    self.assertEqual(transport.device, "/dev/cu.usbserial-A50285BI")
                    self.assertEqual(transport.role, "console")

    def test_both_profiles_reject_corrupted_frame(self) -> None:
        frame = bytes(range(0x31, 0x41))
        bad = frame[:-1] + bytes([frame[-1] ^ 0xFF])
        for profile in self.profiles:
            with self.subTest(profile=profile.name):
                transport = uart_transport.transport_for_profile(profile)
                transport._responses = [bad]
                result = uart_transport.check_frame(transport, frame)
                self.assertEqual(result.outcome, "mismatch")
                self.assertEqual(result.check_id, "uart-mismatch")
                self.assertEqual(result.status, "FAIL")

    def test_both_profiles_report_missing_response(self) -> None:
        frame = b"frame-without-reply"
        for profile in self.profiles:
            with self.subTest(profile=profile.name):
                transport = uart_transport.transport_for_profile(profile)
                transport._responses = [b""]
                result = uart_transport.check_frame(transport, frame)
                self.assertEqual(result.outcome, "timeout")
                self.assertEqual(result.check_id, "uart-timeout")
                self.assertEqual(result.status, "FAIL")

    def test_profile_without_required_uart_roles_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            src = (HERE / "profiles" / "g0-board.toml").read_text()
            broken = Path(tmp) / "broken.toml"
            broken.write_text(src.split("[uarts.console]")[0] + "[uart_test]")
            with self.assertRaises(ValueError):
                runner.load_profile(broken)


if __name__ == "__main__":
    unittest.main()
