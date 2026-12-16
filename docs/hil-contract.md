# HIL rig and RTT event contract (v1)

The HIL rig executes firmware test images on real boards. Everything that can
be checked without a board — profile validation, RTT parsing and report
generation — runs in host tests.

## Rig profile

Profiles live in `tests/hil/profiles/<name>.toml`. A profile fixes the exact
MCU, SWD probe serial, UART wiring, fixture requirements and timeouts. G0 and
F407 profiles are independent; a failure in one never blocks the other.

```toml
[profile]
name = "f4-discovery"
board = "f4-discovery"
revision = "rev-C"
target = "STM32F407VG"
probe = "stlink"
probe_serial = "066EFF495750724967204239"
swd_speed_khz = 4000

[uarts.console]
device = "/dev/cu.usbmodemF4"
baud = 115200
role = "console"

[uarts.loopback]
device = "/loopback/USART2"
baud = 115200
role = "loopback"
fixture = "PA2-PA3 jumper"

[timeouts]
flash_s = 30
rtt_capture_s = 10
test_s = 60

[fixture]
required = ["SWD", "USART2 loopback jumper"]
notes = "PA2 TX wired to PA3 RX"
```

Fields:

- `profile.target` is the exact MCU; `board` and `revision` identify the
  physical board. `probe_serial` selects one probe when several are attached.
- `uarts.<role>` fixes device, baud rate and fixture; roles are `console`
  (USART1 on G0 through FT232RL) and `loopback`. A profile missing the role
  required by a test is an infrastructure error, not a test failure.
- `timeouts` are seconds: flashing, RTT capture and overall test timeout.
- `fixture.required` lists physical requirements checked by the operator.

## Firmware selection

The runner selects an explicit `--firmware <elf>` plus its recorded SHA-256,
or a firmware set through the hardware artifact manifest
(`out/<project>/<app>/firmware/manifest.json`, see `BLD-01`). The manifest
identifies the target chip and board; a mismatch with the profile target is
rejected before flashing. A QEMU ELF is never accepted. Artifacts produced by
a run are written outside the firmware directory:

```text
hil-artifacts/<run-id>/
  flash.log        # adapter stdout/stderr
  rtt.log          # raw RTT bytes as captured
  firmware.log     # decoded firmware lines
  result.json      # structured summary
  junit.xml        # CI report
```

## RTT event protocol

Each event is one ASCII line terminated by `\n` (a trailing `\r` is ignored).
Fields are separated by single spaces; the message field may contain any
printable characters except newline.

```text
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> START
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> INFO <message>
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> RESULT <PASS|FAIL|ERROR|SKIP> <check-id>
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> END <PASS|FAIL|ERROR>
```

Rules:

- `BUILD` identifies the firmware build (manifest SHA-256 prefix or full SHA).
  The runner expects one build ID for the run; a different or stale build ID
  invalidates the run as an infrastructure error.
- `TEST` identifies the test; it must be stable within a run. A change of test
  ID inside one stream is an ID conflict error.
- `SEQ` is monotonically increasing per build/test; duplicate or out-of-order
  sequence numbers are reported.
- `START` opens the test, `RESULT` records a check, `END` is the mandatory
  terminal event. `PASS` requires at least one `RESULT PASS` and no failing
  result; an empty log or a stream without `END` is never a success.
- Partial lines are buffered until `\n`; bytes that do not start with `RTT/1 `
  are copied verbatim to `firmware.log`.

### Examples

Success:

```text
RTT/1 BUILD a1b2c3d4 TEST clock-hsi SEQ 1 START
RTT/1 BUILD a1b2c3d4 TEST clock-hsi SEQ 2 RESULT PASS clock-hsi-16mhz
RTT/1 BUILD a1b2c3d4 TEST clock-hsi SEQ 3 END PASS
```

Test failure (`END FAIL`):

```text
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 1 START
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 2 RESULT FAIL uart-mismatch
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 3 END FAIL
```

Timeout / missing terminal event:

```text
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 1 START
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 2 INFO waiting for loopback
```

No `END` line before `test_s` = timeout. An adapter/probe failure before any
test event is an infrastructure error (`status: "infra_error"`), distinct from
`status: "fail"` and `status: "timeout"`.
