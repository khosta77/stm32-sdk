"""Host tests for the RTT parser and report generation."""

from __future__ import annotations

import json
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

import rtt


class RttParserTests(unittest.TestCase):
    def test_partial_line_is_buffered(self) -> None:
        parser = rtt.RttStreamParser()
        self.assertEqual(parser.feed(b"RTT/1 BUILD a1 TEST t1 SEQ 1 STA"), [])
        events = parser.feed(b"RT\n")
        self.assertEqual(len(events), 1)
        self.assertEqual(events[0].kind, "START")
        self.assertTrue(all(parser.events))

    def test_fixture_success(self) -> None:
        fixtures = Path(__file__).parent / "fixtures" / "rtt"
        result = rtt.evaluate_text(
            (fixtures / "success.log").read_text(), expected_build="a1b2c3d4"
        )
        self.assertEqual(result.status, "pass")
        checks = {check.check_id for check in result.checks}
        self.assertTrue(
            {
                "crc-check-value",
                "crc-software-match",
                "crc-stream-chunks",
            }.issubset(checks)
        )
        self.assertIn("boot: hil firmware starting", result.firmware_log)

    def test_f4_fixture_requires_crc_checks(self) -> None:
        fixtures = Path(__file__).parent / "fixtures" / "rtt"
        required = (
            "crc-check-value",
            "crc-software-match",
            "crc-stream-chunks",
        )
        text = (fixtures / "success.log").read_text()
        ok = rtt.evaluate_text(
            text, expected_build="a1b2c3d4", required_checks=required
        )
        self.assertEqual(ok.status, "pass")
        missing_text = "\n".join(
            line for line in text.splitlines() if "crc-software-match" not in line
        ) + "\n"
        missing = rtt.evaluate_text(
            missing_text, expected_build="a1b2c3d4", required_checks=required
        )
        self.assertEqual(missing.status, "error")
        self.assertIn(
            "missing required check: crc-software-match", missing.errors
        )

    def test_fixture_error_and_timeout(self) -> None:
        fixtures = Path(__file__).parent / "fixtures" / "rtt"
        error = rtt.evaluate_text(
            (fixtures / "error.log").read_text(), expected_build="a1b2c3d4"
        )
        self.assertEqual(error.status, "fail")
        timeout = rtt.evaluate_text(
            (fixtures / "timeout.log").read_text(),
            expected_build="a1b2c3d4",
            timed_out=True,
        )
        self.assertEqual(timeout.status, "timeout")
        incomplete = rtt.evaluate_text(
            (fixtures / "timeout.log").read_text(), expected_build="a1b2c3d4"
        )
        self.assertEqual(incomplete.status, "error")

    def test_empty_log_is_not_success(self) -> None:
        result = rtt.evaluate_text("   \n")
        self.assertEqual(result.status, "error")

    def test_foreign_build_id_and_test_conflict(self) -> None:
        log = (
            "RTT/1 BUILD old123 TEST t1 SEQ 1 START\n"
            "RTT/1 BUILD old123 TEST t1 SEQ 2 RESULT PASS c1\n"
            "RTT/1 BUILD old123 TEST t1 SEQ 3 END PASS\n"
        )
        stale = rtt.evaluate_text(log, expected_build="new456")
        self.assertEqual(stale.status, "error")
        self.assertIn("stale/foreign", stale.reason)
        conflict = rtt.evaluate_text(
            "RTT/1 BUILD b1 TEST t1 SEQ 1 START\n"
            "RTT/1 BUILD b1 TEST t2 SEQ 2 RESULT PASS c1\n"
            "RTT/1 BUILD b1 TEST t2 SEQ 3 END PASS\n",
            expected_build="b1",
        )
        self.assertEqual(conflict.status, "error")
        self.assertIn("conflicting test IDs", conflict.reason)

    def test_abrupt_truncation_and_malformed_line(self) -> None:
        truncated = rtt.evaluate_text(
            "RTT/1 BUILD b1 TEST t1 SEQ 1 START\nRTT/1 BUILD b1 TEST t1 SEQ 2 RESU",
            expected_build="b1",
        )
        self.assertEqual(truncated.status, "error")
        malformed = rtt.evaluate_text(
            "RTT/1 BUILD b1 TEST t1 SEQ 1 START\nRTT/1 GARBAGE\n"
            "RTT/1 BUILD b1 TEST t1 SEQ 2 RESULT PASS c1\n"
            "RTT/1 BUILD b1 TEST t1 SEQ 3 END PASS\n",
            expected_build="b1",
        )
        self.assertEqual(malformed.status, "error")

    def test_missing_build_required_check_and_truncated_end_fail(self) -> None:
        log = (
            "RTT/1 BUILD b1 TEST t1 SEQ 1 START\n"
            "RTT/1 BUILD b1 TEST t1 SEQ 2 RESULT PASS c1\n"
            "RTT/1 BUILD b1 TEST t1 SEQ 3 END PASS\n"
        )
        missing_build = rtt.evaluate_text(log)
        self.assertEqual(missing_build.status, "error")
        self.assertIn("missing expected build ID", missing_build.errors)
        missing_check = rtt.evaluate_text(
            log, expected_build="b1", required_checks=("c1", "uart-echo")
        )
        self.assertEqual(missing_check.status, "error")
        self.assertIn("missing required check: uart-echo", missing_check.errors)
        truncated_end = rtt.evaluate_text(
            "RTT/1 BUILD b1 TEST t1 SEQ 1 START\n"
            "RTT/1 BUILD b1 TEST t1 SEQ 2 END PASS",
            expected_build="b1",
        )
        self.assertEqual(truncated_end.status, "error")

    def test_button_event_fixture_format(self) -> None:
        fixtures = Path(__file__).parent / "fixtures" / "rtt"
        text = (fixtures / "button-events.log").read_text()
        parser = rtt.RttStreamParser()
        parser.feed(text.encode("utf-8"))
        parser.finish()
        self.assertEqual(parser.state.malformed, [])
        events = parser.events
        self.assertEqual(events[0].kind, "START")
        self.assertEqual(events[0].test, "hil-button")
        self.assertTrue(all(e.kind == "INFO" for e in events[1:]))
        messages = [e.message for e in events[1:]]
        self.assertIn("EVENT HEARTBEAT count=0", messages)
        self.assertEqual(
            [m for m in messages if m and m.startswith("EVENT BUTTON_PRESS")],
            [
                "EVENT BUTTON_PRESS count=1",
                "EVENT BUTTON_PRESS count=2",
                "EVENT BUTTON_PRESS count=3",
            ],
        )
        seqs = [e.seq for e in events]
        self.assertEqual(seqs, sorted(seqs))
        self.assertEqual(len(seqs), len(set(seqs)))

    def test_reports_json_and_junit_match(self) -> None:
        log = "RTT/1 BUILD b1 TEST t1 SEQ 1 START\nRTT/1 BUILD b1 TEST t1 SEQ 2 RESULT FAIL c1\nRTT/1 BUILD b1 TEST t1 SEQ 3 END FAIL\n"
        result = rtt.evaluate_text(log, expected_build="b1")
        with tempfile.TemporaryDirectory() as tmp:
            art = Path(tmp)
            result_path, junit_path = rtt.write_reports(result, art, log.encode())
            payload = json.loads(result_path.read_text())
            self.assertEqual(payload["status"], "fail")
            tree = ET.parse(junit_path)
            suite = tree.getroot()
            self.assertEqual(suite.attrib["failures"], "1")
            self.assertTrue((art / "rtt.log").is_file())
            self.assertTrue((art / "firmware.log").is_file())


if __name__ == "__main__":
    unittest.main()
