"""Offline UART frame checks for loopback and host-echo HIL rig profiles."""

from __future__ import annotations

from collections.abc import Iterable
from dataclasses import dataclass
from typing import Any


@dataclass(frozen=True)
class FrameResult:
    """Outcome of one UART frame exchange."""

    outcome: str
    check_id: str
    status: str


def evaluate_frame(sent: bytes, received: bytes, timed_out: bool = False) -> str:
    """Return ``pass``, ``mismatch`` or ``timeout`` for one frame."""
    if timed_out or not received:
        return "timeout"
    if sent != received:
        return "mismatch"
    return "pass"


def frame_result(outcome: str) -> FrameResult:
    """Map an outcome to its RTT check id and status."""
    if outcome == "pass":
        return FrameResult("pass", "uart-echo", "PASS")
    if outcome == "mismatch":
        return FrameResult("mismatch", "uart-mismatch", "FAIL")
    return FrameResult("timeout", "uart-timeout", "FAIL")


class LoopbackTransport:
    """Dedicated loopback transport (F407 PA2-PA3 jumper)."""

    mode = "loopback"

    def __init__(self, responses: Iterable[bytes] | None = None) -> None:
        self._responses = list(responses or [])
        self.sent: list[bytes] = []

    def exchange(self, frame: bytes) -> bytes:
        """Send a frame and return looped-back bytes."""
        self.sent.append(frame)
        if self._responses:
            return self._responses.pop(0)
        return frame


class HostEchoTransport(LoopbackTransport):
    """Host-echo transport (G0 USART1 via FT232RL J301)."""

    mode = "host-echo"

    def __init__(
        self,
        responses: Iterable[bytes] | None = None,
        *,
        role: str = "console",
        device: str | None = None,
    ) -> None:
        super().__init__(responses)
        self.role = role
        self.device = device


def transport_for_profile(profile: Any) -> LoopbackTransport:
    """Create the offline test transport matching a rig profile."""
    if profile.uart_test_mode == "host-echo":
        device = profile.uarts.get(profile.uart_test_role, {}).get("device")
        return HostEchoTransport(role=profile.uart_test_role, device=device)
    if profile.uart_test_mode == "loopback":
        return LoopbackTransport()
    raise ValueError(f"unsupported uart_test.mode: {profile.uart_test_mode}")


def check_frame(transport: LoopbackTransport, frame: bytes) -> FrameResult:
    """Exchange one frame over ``transport`` and evaluate the reply."""
    reply = transport.exchange(frame)
    return frame_result(evaluate_frame(frame, reply, timed_out=not reply))
