"""Host tests for the local HIL runner and fixture pipeline."""

from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

import runner
import swd

HERE = Path(__file__).resolve().parent


class RunnerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.profile = runner.load_profile(HERE / "profiles" / "f4-discovery.toml")
        self.firmware = self.root / "firmware.elf"
        self.firmware.write_bytes(b"hil-elf")
        self.fw = runner.select_firmware(self.profile, elf=self.firmware)
        self.artifacts = self.root / "artifacts"

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_profiles_validate(self) -> None:
        for name in ("f4-discovery.toml", "g0-board.toml"):
            profile = runner.load_profile(HERE / "profiles" / name)
            self.assertTrue(profile.target.startswith("STM32"))

    def test_f407_profile_requires_crc_checks(self) -> None:
        try:
            import tomllib
        except ModuleNotFoundError:  # pragma: no cover - Python < 3.11
            import tomli as tomllib

        profile = tomllib.loads(
            (HERE / "profiles" / "f4-discovery.toml").read_text()
        )
        required = profile["checks"]["required"]
        for check in (
            "crc-check-value",
            "crc-software-match",
            "crc-stream-chunks",
        ):
            self.assertIn(check, required)
        g0 = tomllib.loads((HERE / "profiles" / "g0-board.toml").read_text())
        self.assertNotIn("crc-check-value", g0["checks"]["required"])

    def test_fixture_success_and_error_pipeline(self) -> None:
        fixtures = HERE / "fixtures" / "rtt"
        ok = runner.run_fixture(
            self.profile,
            self.fw,
            fixtures / "success.log",
            self.artifacts,
            expected_build="a1b2c3d4",
            expected_test="hil-suite",
        )
        self.assertEqual(ok, runner.EXIT_PASS)
        result = json.loads((self.artifacts / "result.json").read_text())
        self.assertEqual(result["status"], "pass")
        self.assertTrue((self.artifacts / "rtt.log").is_file())
        self.assertTrue((self.artifacts / "firmware.log").is_file())
        self.assertTrue((self.artifacts / "flash.log").is_file())
        self.assertTrue((self.artifacts / "junit.xml").is_file())
        fail = runner.run_fixture(
            self.profile,
            self.fw,
            fixtures / "error.log",
            self.root / "artifacts-fail",
            expected_build="a1b2c3d4",
            expected_test=None,
        )
        self.assertEqual(fail, runner.EXIT_FAIL)

    def test_fixture_foreign_build_is_infra_error(self) -> None:
        code = runner.run_fixture(
            self.profile,
            self.fw,
            HERE / "fixtures" / "rtt" / "success.log",
            self.artifacts,
            expected_build="deadbeef",
            expected_test=None,
        )
        self.assertEqual(code, runner.EXIT_INFRA)

    def test_dry_run_and_manifest_validation(self) -> None:
        manifest = self.root / "manifest.json"
        manifest.write_text(
            json.dumps(
                {
                    "format": "stmtool-artifact-v1",
                    "kind": "firmware",
                    "project": "f407-hil",
                    "app": "app",
                    "board": "f4-discovery",
                    "chip": "STM32F407VG",
                    "load_address": "0x08000000",
                    "artifacts": {
                        "elf": {
                            "path": "firmware.elf",
                            "sha256": runner.sha256_file(self.firmware),
                        }
                    },
                }
            )
        )
        fw = runner.select_firmware(self.profile, manifest_path=manifest)
        self.assertEqual(fw.chip, "STM32F407VG")
        qemu = json.loads(manifest.read_text())
        qemu["kind"] = "qemu"
        manifest.write_text(json.dumps(qemu))
        with self.assertRaises(runner.FirmwareError):
            runner.select_firmware(self.profile, manifest_path=manifest)

    def test_physical_missing_probe_is_infra_not_pass(self) -> None:
        class MissingProbe:
            def run_session(self, *_args: object, **_kwargs: object) -> object:
                raise swd.ProbeNotFound("probe missing")

        code = runner.run_physical(
            self.profile,
            self.fw,
            self.artifacts,
            MissingProbe(),
            expected_build=None,
            expected_test=None,
        )
        self.assertEqual(code, runner.EXIT_INFRA)
        result = json.loads((self.artifacts / "result.json").read_text())
        self.assertEqual(result["status"], "infra_error")

    def test_physical_capture_timeout_and_empty(self) -> None:
        class TimeoutAdapter:
            def run_session(self, *_args: object, **_kwargs: object) -> object:
                raise swd.CaptureTimeout(b"")

        code = runner.run_physical(
            self.profile,
            self.fw,
            self.root / "timeout-artifacts",
            TimeoutAdapter(),
            expected_build=None,
            expected_test=None,
        )
        self.assertEqual(code, runner.EXIT_TIMEOUT)

        class EmptyAdapter:
            def run_session(self, *_args: object, **_kwargs: object) -> object:
                return swd.SessionResult(flash_log="", rtt=b"")

        code = runner.run_physical(
            self.profile,
            self.fw,
            self.root / "empty-artifacts",
            EmptyAdapter(),
            expected_build=None,
            expected_test=None,
        )
        self.assertEqual(code, runner.EXIT_INFRA)

    def test_manifest_build_id_must_be_embedded_in_elf(self) -> None:
        manifest = self.root / "manifest.json"
        base = {
            "format": "stmtool-artifact-v1",
            "kind": "firmware",
            "project": "f407-hil",
            "app": "app",
            "board": "f4-discovery",
            "chip": "STM32F407VG",
            "load_address": "0x08000000",
            "artifacts": {
                "elf": {
                    "path": "firmware.elf",
                    "sha256": runner.sha256_file(self.firmware),
                }
            },
        }
        base["hil_build_id"] = "deadbeef"
        manifest.write_text(json.dumps(base))
        with self.assertRaises(runner.FirmwareError):
            runner.select_firmware(self.profile, manifest_path=manifest)
        self.firmware.write_bytes(b"hil-elf-deadbeef")
        base["artifacts"]["elf"]["sha256"] = runner.sha256_file(self.firmware)
        manifest.write_text(json.dumps(base))
        fw = runner.select_firmware(self.profile, manifest_path=manifest)
        self.assertEqual(fw.build_id, "deadbeef")

    def test_missing_required_check_is_error_not_pass(self) -> None:
        missing = self.root / "missing-check.log"
        missing.write_text(
            "RTT/1 BUILD a1b2c3d4 TEST hil-suite SEQ 1 START\n"
            "RTT/1 BUILD a1b2c3d4 TEST hil-suite SEQ 2 RESULT PASS hsi16\n"
            "RTT/1 BUILD a1b2c3d4 TEST hil-suite SEQ 3 RESULT PASS hse-pll168\n"
            "RTT/1 BUILD a1b2c3d4 TEST hil-suite SEQ 4 END PASS\n"
        )
        code = runner.run_fixture(
            self.profile,
            self.fw,
            missing,
            self.artifacts,
            expected_build="a1b2c3d4",
            expected_test="hil-suite",
        )
        self.assertEqual(code, runner.EXIT_INFRA)
        payload = json.loads((self.artifacts / "result.json").read_text())
        self.assertEqual(payload["status"], "error")
        self.assertTrue((self.artifacts / "openocd.log").is_file())

    def test_fixture_without_uart_profile_config_is_rejected(self) -> None:
        broken = self.root / "broken.toml"
        src = (HERE / "profiles" / "f4-discovery.toml").read_text()
        broken.write_text(
            src.replace('[uart_test]\nmode = "loopback"\nrole = "loopback"\n', "")
        )
        code = runner.main(
            [
                "--profile",
                str(broken),
                "--firmware",
                str(self.firmware),
                "--fixture",
                str(HERE / "fixtures" / "rtt" / "success.log"),
                "--artifacts",
                str(self.root / "broken-artifacts"),
            ]
        )
        self.assertEqual(code, runner.EXIT_INFRA)

    def test_cli_dry_run(self) -> None:
        code = runner.main(
            [
                "--profile",
                str(HERE / "profiles" / "g0-board.toml"),
                "--firmware",
                str(self.firmware),
                "--artifacts",
                str(self.root / "dry"),
                "--dry-run",
            ]
        )
        self.assertEqual(code, runner.EXIT_PASS)


if __name__ == "__main__":
    unittest.main()
