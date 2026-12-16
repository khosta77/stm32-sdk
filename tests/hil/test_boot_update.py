"""Host tests for the signed update state machine and test-key bundles."""

from __future__ import annotations

import secrets
import tempfile
import unittest
from pathlib import Path

import boot_update as bu


class BootUpdateTests(unittest.TestCase):
    def setUp(self) -> None:
        self.key = secrets.token_bytes(32)
        self.payload = b"G0-firmware-image-bytes"
        self.bundle = bu.build_signed_image(self.payload, "STM32G0B1CC", "1.2.0", self.key)
        self.machine = bu.UpdateMachine(
            target="STM32G0B1CC", key=self.key, settings={"baud": "115200"}
        )
        self.machine.active_payload = b"old-good"
        self.machine.active_version = "1.1.0"

    def _feed(self, data: bytes, chunk: int = 7) -> None:
        self.machine.start_offer(len(data))
        for i in range(0, len(data), chunk):
            self.machine.feed(data[i : i + chunk])

    def test_accept_flow_preserves_settings(self) -> None:
        self._feed(self.bundle)
        self.assertTrue(self.machine.finish())
        self.assertEqual(self.machine.status, bu.UpdateStatus.CANDIDATE)
        self.assertTrue(self.machine.request_trial())
        self.assertEqual(self.machine.status, bu.UpdateStatus.TRIAL)
        self.assertTrue(self.machine.confirm())
        self.assertEqual(self.machine.status, bu.UpdateStatus.CONFIRMED)
        self.assertEqual(self.machine.active_payload, self.payload)
        self.assertEqual(self.machine.settings, {"baud": "115200"})

    def test_revert_flow_keeps_settings_and_old_image(self) -> None:
        self._feed(self.bundle)
        self.assertTrue(self.machine.finish())
        self.assertTrue(self.machine.request_trial())
        self.assertTrue(self.machine.revert())
        self.assertEqual(self.machine.status, bu.UpdateStatus.REVERTED)
        self.assertEqual(self.machine.active_payload, b"old-good")
        self.assertEqual(self.machine.settings, {"baud": "115200"})

    def test_invalid_signature_and_tampered_payload(self) -> None:
        tampered = bytearray(self.bundle)
        tampered[-1] ^= 0xFF
        self._feed(bytes(tampered))
        self.assertFalse(self.machine.finish())
        self.assertEqual(self.machine.status, bu.UpdateStatus.FAILED)
        self.assertIn("digest", self.machine.error)
        wrong_key = bu.build_signed_image(self.payload, "STM32G0B1CC", "1.2.0", self.key)
        machine = bu.UpdateMachine(target="STM32G0B1CC", key=secrets.token_bytes(32))
        machine.start_offer(len(wrong_key))
        machine.feed(wrong_key)
        self.assertFalse(machine.finish())
        self.assertIn("signature", machine.error)

    def test_wrong_target_and_bad_magic_rejected(self) -> None:
        other = bu.build_signed_image(self.payload, "STM32F407VG", "1.0.0", self.key)
        machine = bu.UpdateMachine(target="STM32G0B1CC", key=self.key)
        machine.start_offer(len(other))
        machine.feed(other)
        self.assertFalse(machine.finish())
        self.assertIn("wrong target", machine.error)
        bad = b"XXXX" + other[8:]
        machine.start_offer(len(bad))
        machine.feed(bad)
        self.assertFalse(machine.finish())
        self.assertEqual(machine.status, bu.UpdateStatus.FAILED)

    def test_interrupted_transfer_keeps_settings(self) -> None:
        self.machine.start_offer(len(self.bundle))
        self.machine.feed(self.bundle[:10])
        self.machine.abort()
        self.assertEqual(self.machine.status, bu.UpdateStatus.IDLE)
        self.assertEqual(self.machine.settings, {"baud": "115200"})
        self.assertEqual(self.machine.active_payload, b"old-good")
        self.assertFalse(self.machine.finish())

    def test_signed_test_key_bundle_written(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "signed.bin"
            path.write_bytes(self.bundle)
            header, payload = bu.parse_image(path.read_bytes())
            self.assertEqual(header.target, "STM32G0B1CC")
            self.assertEqual(payload, self.payload)
            self.assertTrue(bu.verify_image(header, payload, self.key))


if __name__ == "__main__":
    unittest.main()
