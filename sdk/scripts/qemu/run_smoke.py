#!/usr/bin/env python3
"""Run a firmware image under QEMU against a profile and assert serial output.

Profile format (``qemu/<model>.toml``)::

    [qemu]
    model = "netduinoplus2"
    machine = "netduinoplus2"
    serial_index = 1
    timeout_s = 20
    expect = ["rtos-smoke bootstrap", "RTOS_TASK_RUNNING smoke"]
    reject = ["CRITICAL"]
    input = [{ delay_ms = 1000, text = "G90\n" }]

Exit codes: 0 pass, 1 expectation failure, 2 profile/infrastructure error,
3 timeout with no output. ``--result-json`` writes a structured result.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Any

try:
    import tomllib
except ModuleNotFoundError:  # pragma: no cover - Python < 3.11
    import tomli as tomllib  # type: ignore[no-redef]

DEFAULT_MACHINE = "netduinoplus2"
DEFAULT_SERIAL_INDEX = 1


def load_profile(path: Path) -> dict[str, Any]:
    data = tomllib.loads(path.read_text())
    qemu = data.get("qemu")
    if not isinstance(qemu, dict):
        raise ValueError(f"{path}: missing [qemu] table")
    return qemu


def build_command(
    elf: Path,
    machine: str,
    serial_index: int,
    trace_log: Path | None,
) -> list[str]:
    cmd = ["qemu-system-arm", "-M", machine, "-display", "none", "-monitor", "none"]
    for _ in range(serial_index):
        cmd += ["-serial", "null"]
    cmd += ["-serial", "stdio"]
    if trace_log is not None:
        cmd += ["-d", "guest_errors,unimp", "-D", str(trace_log)]
    cmd += ["-kernel", str(elf)]
    return cmd


def _feed_inputs(stream: Any, inputs: list[dict[str, Any]]) -> None:
    start = time.monotonic()
    for item in inputs:
        delay = float(item.get("delay_ms", 0)) / 1000.0
        remaining = delay - (time.monotonic() - start)
        if remaining > 0:
            time.sleep(remaining)
        text = str(item.get("text", ""))
        try:
            stream.write(text)
            stream.flush()
        except (BrokenPipeError, OSError):
            break
    try:
        stream.close()
    except OSError:
        pass


def run(cmd: list[str], timeout: int, inputs: list[dict[str, Any]] | None = None) -> str:
    """Run QEMU with optional timed UART input and return serial output."""
    proc = subprocess.Popen(
        cmd,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    chunks: list[str] = []

    def reader() -> None:
        assert proc.stdout is not None
        while True:
            chunk = proc.stdout.read(256)
            if not chunk:
                break
            chunks.append(chunk)

    read_thread = threading.Thread(target=reader, daemon=True)
    read_thread.start()
    if inputs and proc.stdin is not None:
        _feed_inputs(proc.stdin, inputs)
    try:
        proc.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
    read_thread.join(timeout=2)
    return "".join(chunks)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", type=Path, required=True)
    parser.add_argument("--profile", type=Path, default=None)
    parser.add_argument("--machine", default=None)
    parser.add_argument("--serial-index", type=int, default=None)
    parser.add_argument("--timeout", type=int, default=None)
    parser.add_argument("--expect", action="append", default=None)
    parser.add_argument("--reject", action="append", default=None)
    parser.add_argument("--trace-log", type=Path, default=None)
    parser.add_argument("--result-json", type=Path, default=None)
    args = parser.parse_args()

    profile: dict[str, Any] = {}
    try:
        if args.profile is not None:
            profile = load_profile(args.profile)
    except (OSError, ValueError, tomllib.TOMLDecodeError) as exc:
        print(f"qemu profile error: {exc}", file=sys.stderr)
        return 2

    model = str(profile.get("model", profile.get("name", DEFAULT_MACHINE)))
    machine = args.machine or str(profile.get("machine", model))
    serial_index = (
        args.serial_index
        if args.serial_index is not None
        else int(profile.get("serial_index", DEFAULT_SERIAL_INDEX))
    )
    timeout = (
        args.timeout
        if args.timeout is not None
        else int(profile.get("timeout_s", 20))
    )
    expect = args.expect if args.expect is not None else list(profile.get("expect", []))
    reject = args.reject if args.reject is not None else list(profile.get("reject", []))
    inputs = list(profile.get("input", []))

    def finish(status: str, code: int, failures: list[str], output: str) -> int:
        elf_sha256 = (
            hashlib.sha256(args.elf.read_bytes()).hexdigest() if args.elf.is_file() else None
        )
        payload = {
            "status": status,
            "model": model,
            "machine": machine,
            "serial_index": serial_index,
            "timeout_s": timeout,
            "elf": str(args.elf),
            "elf_sha256": elf_sha256,
            "platform": "qemu",
            "failures": failures,
        }
        if args.result_json is not None:
            args.result_json.parent.mkdir(parents=True, exist_ok=True)
            args.result_json.write_text(json.dumps(payload, indent=2) + "\n")
        if status != "pass":
            print(f"\nSMOKE {status.upper()}:", file=sys.stderr)
            for line in failures:
                print(f"  {line}", file=sys.stderr)
        else:
            print("\nSMOKE OK")
        return code

    if shutil.which("qemu-system-arm") is None:
        return finish("infra_error", 2, ["qemu-system-arm not found in PATH"], "")
    if not args.elf.is_file():
        return finish("infra_error", 2, [f"no such image: {args.elf}"], "")

    cmd = build_command(args.elf, machine, serial_index, args.trace_log)
    print(f"# profile: {model} machine: {machine}", flush=True)
    print("$ " + " ".join(cmd), flush=True)
    output = run(cmd, timeout, inputs)

    print("--- serial output ---")
    print(output, end="" if output.endswith("\n") else "\n")
    print("--- end of serial output ---")

    failures: list[str] = []
    for needle in expect:
        if needle not in output:
            failures.append(f"expected but missing: {needle!r}")
    for needle in reject:
        if needle in output:
            failures.append(f"present but forbidden: {needle!r}")

    if not output.strip():
        failures.append(
            "the image produced no serial output at all "
            f"(wrong --serial-index for this machine? currently {serial_index})"
        )
        return finish("timeout", 3, failures, output)
    if failures:
        return finish("fail", 1, failures, output)
    return finish("pass", 0, failures, output)


if __name__ == "__main__":
    sys.exit(main())
