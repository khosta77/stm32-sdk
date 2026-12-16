"""UART firmware update state machine and test-key image signing."""

from __future__ import annotations

import hashlib
import hmac
import json
from dataclasses import dataclass, field
from enum import Enum

MAGIC = b"STMOTA01"


class UpdateStatus(str, Enum):
    """Observable states of the update state machine."""

    IDLE = "idle"
    RECEIVING = "receiving"
    CANDIDATE = "candidate"
    TRIAL = "trial"
    CONFIRMED = "confirmed"
    REVERTED = "reverted"
    FAILED = "failed"


@dataclass(frozen=True)
class ImageHeader:
    """Metadata stored next to a signed image."""

    target: str
    version: str
    payload_size: int
    payload_sha256: str
    signature: str


@dataclass
class UpdateMachine:
    """Accessible guest-side updater with trial/confirm/revert transitions."""

    target: str
    key: bytes
    status: UpdateStatus = UpdateStatus.IDLE
    settings: dict[str, str] = field(default_factory=dict)
    candidate_payload: bytes = b""
    candidate_version: str = ""
    active_payload: bytes = b""
    active_version: str = ""
    error: str = ""
    _buffer: bytearray = field(default_factory=bytearray)
    _expected_size: int = 0

    def start_offer(self, total_size: int) -> None:
        """Begin receiving a signed bundle of ``total_size`` bytes."""
        if total_size <= 0:
            self.status = UpdateStatus.FAILED
            self.error = "empty image"
            return
        self._buffer = bytearray()
        self._expected_size = total_size
        self.error = ""
        self.status = UpdateStatus.RECEIVING

    def feed(self, chunk: bytes) -> bool:
        """Append a transport chunk; returns false after overflow/abort."""
        if self.status != UpdateStatus.RECEIVING:
            return False
        if len(self._buffer) + len(chunk) > self._expected_size:
            self.status = UpdateStatus.FAILED
            self.error = "image larger than announced"
            return False
        self._buffer.extend(chunk)
        return True

    def abort(self) -> None:
        """Interrupt reception; settings and the previous image stay intact."""
        if self.status == UpdateStatus.RECEIVING:
            self._buffer = bytearray()
            self.status = UpdateStatus.IDLE
            self.error = "transfer interrupted"

    def finish(self) -> bool:
        """Verify the received bundle and move it to the candidate slot."""
        if self.status != UpdateStatus.RECEIVING:
            return False
        if len(self._buffer) != self._expected_size:
            self.abort()
            return False
        data = bytes(self._buffer)
        self._buffer = bytearray()
        try:
            header, payload = parse_image(data)
        except ValueError as exc:
            self.status = UpdateStatus.FAILED
            self.error = str(exc)
            return False
        if not verify_image(header, payload, self.key):
            self.status = UpdateStatus.FAILED
            self.error = "bad signature"
            return False
        if header.target != self.target:
            self.status = UpdateStatus.FAILED
            self.error = f"wrong target {header.target}"
            return False
        self.candidate_payload = payload
        self.candidate_version = header.version
        self.status = UpdateStatus.CANDIDATE
        self.error = ""
        return True

    def request_trial(self) -> bool:
        """Mark the candidate as trial-bootable."""
        if self.status != UpdateStatus.CANDIDATE:
            return False
        self.status = UpdateStatus.TRIAL
        return True

    def confirm(self) -> bool:
        """Promote a healthy trial image to the confirmed active image."""
        if self.status != UpdateStatus.TRIAL:
            return False
        self.active_payload = self.candidate_payload
        self.active_version = self.candidate_version
        self.status = UpdateStatus.CONFIRMED
        return True

    def revert(self) -> bool:
        """Roll back a failed trial while keeping settings intact."""
        if self.status != UpdateStatus.TRIAL:
            return False
        self.candidate_payload = b""
        self.candidate_version = ""
        self.status = UpdateStatus.REVERTED
        return True


def build_signed_image(payload: bytes, target: str, version: str, key: bytes) -> bytes:
    """Build a signed test bundle from firmware bytes and a test key."""
    digest = hashlib.sha256(payload).hexdigest()
    header = {
        "target": target,
        "version": version,
        "payload_size": len(payload),
        "payload_sha256": digest,
    }
    header_bytes = json.dumps(header, sort_keys=True, separators=(",", ":")).encode()
    signed_part = MAGIC + len(header_bytes).to_bytes(4, "big") + header_bytes + payload
    signature = hmac.new(key, signed_part, hashlib.sha256).hexdigest()
    header["signature"] = signature
    signed_header = json.dumps(header, sort_keys=True, separators=(",", ":")).encode()
    return MAGIC + len(signed_header).to_bytes(4, "big") + signed_header + payload


def parse_image(data: bytes) -> tuple[ImageHeader, bytes]:
    """Parse a signed bundle and return its header and payload."""
    if len(data) < len(MAGIC) + 4 or not data.startswith(MAGIC):
        raise ValueError("bad image magic")
    header_len = int.from_bytes(data[len(MAGIC) : len(MAGIC) + 4], "big")
    start = len(MAGIC) + 4
    end = start + header_len
    if end > len(data):
        raise ValueError("truncated header")
    try:
        raw = json.loads(data[start:end].decode())
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ValueError("invalid header") from exc
    payload = data[end:]
    if not isinstance(raw, dict) or not all(
        isinstance(raw.get(k), str) for k in ("target", "version", "payload_sha256", "signature")
    ):
        raise ValueError("incomplete header")
    if raw.get("payload_size") != len(payload):
        raise ValueError("payload size mismatch")
    if hashlib.sha256(payload).hexdigest() != raw["payload_sha256"]:
        raise ValueError("payload digest mismatch")
    header = ImageHeader(
        target=raw["target"],
        version=raw["version"],
        payload_size=len(payload),
        payload_sha256=raw["payload_sha256"],
        signature=raw["signature"],
    )
    return header, payload


def verify_image(header: ImageHeader, payload: bytes, key: bytes) -> bool:
    """Verify the HMAC signature over the canonical header and payload."""
    base = {
        "target": header.target,
        "version": header.version,
        "payload_size": header.payload_size,
        "payload_sha256": header.payload_sha256,
    }
    header_bytes = json.dumps(base, sort_keys=True, separators=(",", ":")).encode()
    signed_part = MAGIC + len(header_bytes).to_bytes(4, "big") + header_bytes + payload
    expected = hmac.new(key, signed_part, hashlib.sha256).hexdigest()
    return hmac.compare_digest(expected, header.signature)
