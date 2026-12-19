"""Structured RTT event parsing and HIL run reports."""

from __future__ import annotations

import json
import xml.etree.ElementTree as ET
from collections.abc import Iterable
from dataclasses import dataclass, field
from pathlib import Path

PREFIX = "RTT/1 "
TERMINAL_STATUSES = {"PASS", "FAIL", "ERROR"}
RESULT_STATUSES = {"PASS", "FAIL", "ERROR", "SKIP"}


@dataclass(frozen=True)
class Event:
    """One parsed RTT/1 event line."""

    kind: str
    build: str
    test: str
    seq: int
    status: str | None = None
    check_id: str | None = None
    message: str | None = None


@dataclass
class ParseState:
    """Incremental parser state for partial lines and firmware output."""

    buffer: str = ""
    firmware_log: list[str] = field(default_factory=list)
    malformed: list[str] = field(default_factory=list)


def parse_line(line: str, state: ParseState) -> Event | None:
    """Parse one complete line; non-event lines go to the firmware log."""
    text = line.rstrip("\r")
    if not text.startswith(PREFIX):
        state.firmware_log.append(text)
        return None
    parts = text[len(PREFIX) :].split(" ", 6)
    if len(parts) < 7 or parts[0] != "BUILD" or parts[2] != "TEST" or parts[4] != "SEQ":
        state.malformed.append(text)
        return None
    try:
        seq = int(parts[5])
    except ValueError:
        state.malformed.append(text)
        return None
    build, test = parts[1], parts[3]
    kind, _, payload = parts[6].partition(" ")
    if kind == "START":
        return Event(kind=kind, build=build, test=test, seq=seq)
    if kind == "END":
        if payload in TERMINAL_STATUSES:
            return Event(kind=kind, build=build, test=test, seq=seq, status=payload)
        state.malformed.append(text)
        return None
    if kind == "INFO":
        return Event(kind=kind, build=build, test=test, seq=seq, message=payload)
    if kind == "RESULT":
        tail = payload.split(" ", 2)
        if len(tail) < 2 or tail[0] not in RESULT_STATUSES:
            state.malformed.append(text)
            return None
        check_id = tail[1] if len(tail) > 1 else ""
        return Event(kind=kind, build=build, test=test, seq=seq, status=tail[0], check_id=check_id)
    state.malformed.append(text)
    return None


class RttStreamParser:
    """Feed arbitrary byte chunks; complete events are returned in order."""

    def __init__(self) -> None:
        self.state = ParseState()
        self.events: list[Event] = []

    def feed(self, data: bytes) -> list[Event]:
        """Consume bytes, buffering a trailing partial line."""
        text = self.state.buffer + data.decode("utf-8", errors="replace")
        lines = text.split("\n")
        self.state.buffer = lines.pop()
        produced: list[Event] = []
        for line in lines:
            event = parse_line(line, self.state)
            if event is not None:
                produced.append(event)
        self.events.extend(produced)
        return produced

    def finish(self) -> list[Event]:
        """Record a trailing partial line; truncated event lines are errors."""
        if not self.state.buffer:
            return []
        fragment = self.state.buffer
        self.state.buffer = ""
        if fragment.startswith(PREFIX):
            self.state.malformed.append(f"truncated event: {fragment}")
            return []
        self.state.firmware_log.append(fragment)
        return []


@dataclass(frozen=True)
class CheckResult:
    """Result of one check inside a test."""

    test: str
    check_id: str
    status: str


@dataclass
class RunResult:
    """Outcome of one HIL run evaluation."""

    status: str
    reason: str
    build_id: str | None
    test_id: str | None
    checks: list[CheckResult] = field(default_factory=list)
    events: list[Event] = field(default_factory=list)
    firmware_log: list[str] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)


def evaluate_text(
    text: str,
    *,
    expected_build: str | None = None,
    expected_test: str | None = None,
    required_checks: Iterable[str] = (),
    timed_out: bool = False,
) -> RunResult:
    """Evaluate a captured RTT stream against build identity and required checks."""
    parser = RttStreamParser()
    parser.feed(text.encode("utf-8"))
    parser.finish()
    state = parser.state
    errors: list[str] = []
    if state.malformed:
        errors.extend(f"malformed event: {line}" for line in state.malformed)
    if not text.strip():
        return RunResult(
            status="timeout" if timed_out else "error",
            reason="empty RTT log before timeout" if timed_out else "empty RTT log",
            build_id=None,
            test_id=None,
            events=parser.events,
            firmware_log=state.firmware_log,
            errors=["empty log"],
        )
    if not parser.events:
        return RunResult(
            status="error",
            reason="no RTT events",
            build_id=None,
            test_id=None,
            firmware_log=state.firmware_log,
            errors=errors or ["no RTT/1 event lines"],
        )
    builds = {event.build for event in parser.events}
    tests = {event.test for event in parser.events}
    if len(builds) != 1:
        errors.append(f"conflicting build IDs: {', '.join(sorted(builds))}")
    build = next(iter(builds)) if len(builds) == 1 else None
    if len(tests) != 1:
        errors.append(f"conflicting test IDs: {', '.join(sorted(tests))}")
    test = next(iter(tests)) if len(tests) == 1 else None
    if not expected_build:
        errors.append("missing expected build ID")
    elif build is not None and build != expected_build:
        errors.append(f"stale/foreign build ID {build}, expected {expected_build}")
    if expected_test is not None and test is not None and test != expected_test:
        errors.append(f"unexpected test ID {test}, expected {expected_test}")

    checks = [
        CheckResult(test=e.test, check_id=e.check_id or "", status=e.status or "ERROR")
        for e in parser.events
        if e.kind == "RESULT"
    ]
    starts = [e for e in parser.events if e.kind == "START"]
    if not starts:
        errors.append("missing START event")
    seqs = [e.seq for e in parser.events]
    if seqs != sorted(seqs) or len(set(seqs)) != len(seqs):
        errors.append("non-monotonic or duplicate sequence numbers")
    required = tuple(dict.fromkeys(required_checks))
    present_checks = {check.check_id for check in checks}
    for check_id in required:
        if check_id not in present_checks:
            errors.append(f"missing required check: {check_id}")
    ends = [e for e in parser.events if e.kind == "END"]
    if len(ends) > 1:
        errors.append("multiple END events")
    base = RunResult(
        status="error",
        reason="",
        build_id=build,
        test_id=test,
        checks=checks,
        events=parser.events,
        firmware_log=state.firmware_log,
        errors=errors,
    )
    if errors:
        base.reason = errors[0]
        return base
    if not ends:
        if timed_out:
            base.status = "timeout"
            base.reason = "no terminal END event before timeout"
        else:
            base.status = "error"
            base.reason = "stream ended without terminal END event"
        return base
    terminal = ends[-1]
    if terminal.status == "FAIL":
        base.status = "fail"
        base.reason = "test reported FAIL"
        return base
    if terminal.status == "ERROR":
        base.status = "error"
        base.reason = "test reported ERROR"
        return base
    if not checks or not any(c.status == "PASS" for c in checks):
        base.status = "fail"
        base.reason = "END PASS without any RESULT PASS"
        return base
    if any(c.status in ("FAIL", "ERROR") for c in checks):
        base.status = "fail"
        base.reason = "failing check present"
        return base
    base.status = "pass"
    base.reason = "all checks passed"
    return base


def write_reports(
    result: RunResult,
    artifacts: Path,
    raw_rtt: bytes,
    *,
    junit_name: str = "junit.xml",
) -> tuple[Path, Path]:
    """Write result.json and JUnit XML, plus raw RTT and firmware logs."""
    artifacts.mkdir(parents=True, exist_ok=True)
    (artifacts / "rtt.log").write_bytes(raw_rtt)
    (artifacts / "firmware.log").write_text("\n".join(result.firmware_log) + "\n")
    payload = {
        "status": result.status,
        "reason": result.reason,
        "build_id": result.build_id,
        "test_id": result.test_id,
        "checks": [
            {"test": c.test, "check_id": c.check_id, "status": c.status}
            for c in result.checks
        ],
        "errors": result.errors,
    }
    result_path = artifacts / "result.json"
    result_path.write_text(json.dumps(payload, indent=2, sort_keys=True) + "\n")

    suite = ET.Element("testsuite", name="hil", tests="1")
    passed = result.status == "pass"
    case = ET.SubElement(
        suite,
        "testcase",
        classname="hil",
        name=result.test_id or "hil-run",
    )
    if passed:
        suite.set("failures", "0")
        suite.set("errors", "0")
    elif result.status in ("fail", "timeout"):
        suite.set("failures", "1")
        suite.set("errors", "0")
        failure = ET.SubElement(case, "failure", message=result.reason)
        failure.text = "; ".join(result.errors) or result.reason
    else:
        suite.set("failures", "0")
        suite.set("errors", "1")
        error = ET.SubElement(case, "error", message=result.reason)
        error.text = "; ".join(result.errors) or result.reason
    junit_path = artifacts / junit_name
    ET.ElementTree(suite).write(junit_path, encoding="utf-8", xml_declaration=True)
    return result_path, junit_path
