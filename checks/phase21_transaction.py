"""Fail-closed receipt and transaction primitives for Phase 21.

The module owns receipt decisions, the exclusive attempt lease, replacement,
and verified recovery. Host-specific process/window observations are injected
through ``boundaries`` so the retained controls can exercise this same code
with synthetic files and task-owned child processes.
"""

from __future__ import annotations

import hashlib
import ctypes
import errno
import json
import os
import re
import stat
import sys
import tempfile
import time
import uuid
from pathlib import Path
from typing import Any, Mapping


AREAS = ("cpu-bus", "interrupts-dma", "ppu", "apu", "sram", "controller")
DISPOSITIONS = {"supported", "not-needed", "unsupported", "unknown", "blocked", "not-assessed"}
SIGNALS = (
    "callback_readiness",
    "guest_progress",
    "title_progress",
    "input",
    "guest_response",
    "video",
    "visible_screen",
    "audio_samples",
    "audible_output",
)
CHILD_OBSERVATION_SECONDS = 30.0
SIGNAL_VALUES = {"observed", "not-observed", "not-established", "not-applicable"}
STATUSES = {"eligible", "refused", "unknown", "blocked", "invalid", "recovered", "rollback-blocked"}
REASONS = {
    "none",
    "admission-refused",
    "admission-unknown",
    "admission-blocked",
    "analysis-blocked",
    "unsupported-feature",
    "unknown-demand",
    "scene-receipt-invalid",
    "scene-evidence-stale",
    "runtime.profile-unsupported",
    "runtime.root-invalid",
    "runtime.concurrent-or-locked",
    "runtime.attempt-consumed",
    "runtime.route-unverified",
    "runtime.inventory-unavailable",
    "runtime.identity-changed",
    "runtime.candidate-invalid",
    "runtime.install-failed",
    "runtime.spawn-failed",
    "runtime.child-identity-changed",
    "runtime.observation-failed",
    "runtime.timeout",
    "runtime.deadline",
    "runtime.cancelled",
    "runtime.rollback-failed",
    "runtime.lease-lost",
}

_ADMISSION_REFUSALS = {
    "snes.size-too-small",
    "snes.size-over-cap",
    "snes.copier-prefix",
    "snes.size-not-power-of-two",
    "snes.header-truncated",
    "snes.header-ambiguous",
    "snes.mapping-unsupported",
    "snes.header-missing",
    "snes.cartridge-unsupported",
    "snes.sram-unsupported",
    "snes.sram-type-mismatch",
    "snes.region-ambiguous",
    "snes.region-not-ntsc",
    "snes.reset-vector-invalid",
    "snes.checksum-invalid",
    "snes.declared-size-invalid",
    "snes.declared-size-mismatch",
    "phase20.battery-route-required",
    "phase21.battery-route-required",
}
_ADMISSION_OUTCOMES = {
    "admitted": "admitted",
    "refused": "refused",
    "unknown": "unknown",
    "blocked": "blocked",
}
_REASON_OUTCOME = {reason: "refused" for reason in _ADMISSION_REFUSALS}
_REASON_OUTCOME.update(
    {
        "phase20.image-unresolved": "unknown",
        "phase20.snapshot-failed": "blocked",
        "phase20.probe-failed": "blocked",
        "phase20.no-advance-unverified": "blocked",
    }
)
_PLACEHOLDERS = {
    "",
    "none",
    "n/a",
    "na",
    "unknown",
    "unsupported",
    "blocked",
    "not assessed",
    "not-assessed",
    "unavailable",
    "tbd",
    "todo",
    "placeholder",
}
_HEX = re.compile(r"^[0-9a-f]{64}$")
_ID = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,95}$")
_IMAGE_LOCATOR = re.compile(r"^image@([0-9A-Fa-f]+)(?:-([0-9A-Fa-f]+))?$")
_MODEL_LOCATOR = re.compile(r"^model@([A-Za-z0-9_./-]+):([1-9][0-9]*)(?:-([1-9][0-9]*))?$")
_CONTROL = re.compile(r"[\x00-\x1f\x7f]")
_MAX_RECEIPT_BYTES = 256 * 1024
_MAX_EVIDENCE = 64
_MAX_FINDING = 1000


class _InvalidReceipt(Exception):
    pass


class _StaleEvidence(Exception):
    pass


class _TransactionFailure(Exception):
    def __init__(
        self,
        reason: str,
        *,
        installed: bool = False,
        child: Any = None,
        signal_attempted: bool = False,
    ) -> None:
        super().__init__(reason)
        self.reason = reason
        self.installed = installed
        self.child = child
        self.signal_attempted = signal_attempted


def _resolve_trusted_path(path: str | Path) -> Path:
    """Resolve a transaction path or convert path-loop errors to fixed refusal."""
    try:
        return Path(path).resolve(strict=True)
    except (OSError, RuntimeError, ValueError) as exc:
        raise _TransactionFailure("runtime.identity-changed") from exc


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _read_bounded(path: Path, limit: int = _MAX_RECEIPT_BYTES) -> bytes:
    try:
        info = path.lstat()
        if not stat.S_ISREG(info.st_mode) or stat.S_ISLNK(info.st_mode) or info.st_size > limit:
            raise _InvalidReceipt
        with path.open("rb") as stream:
            data = stream.read(limit + 1)
        if len(data) > limit:
            raise _InvalidReceipt
        return data
    except (OSError, ValueError) as exc:
        raise _InvalidReceipt from exc


def _decode_utf8(path: Path, limit: int = _MAX_RECEIPT_BYTES) -> str:
    try:
        value = _read_bounded(path, limit).decode("utf-8", errors="strict")
    except (UnicodeDecodeError, _InvalidReceipt) as exc:
        raise _InvalidReceipt from exc
    if value.startswith("\ufeff") or "\x00" in value:
        raise _InvalidReceipt
    return value


def _json_no_duplicates(text: str) -> Any:
    def pairs(items: list[tuple[str, Any]]) -> dict[str, Any]:
        result: dict[str, Any] = {}
        for key, value in items:
            if key in result:
                raise _InvalidReceipt
            result[key] = value
        return result

    try:
        return json.loads(text, object_pairs_hook=pairs)
    except (json.JSONDecodeError, TypeError, RecursionError) as exc:
        raise _InvalidReceipt from exc


def _clean_text(value: Any, *, limit: int = _MAX_FINDING) -> str:
    if not isinstance(value, str) or len(value) > limit or _CONTROL.search(value):
        raise _InvalidReceipt
    if value != value.strip():
        raise _InvalidReceipt
    return value


def _finding(value: Any) -> str:
    text = _clean_text(value)
    if text.casefold() in _PLACEHOLDERS or not re.search(r"[A-Za-z0-9]", text):
        raise _InvalidReceipt
    return text


def _parse_tsv(path: Path, expected_columns: int | None) -> list[list[str]]:
    text = _decode_utf8(path)
    if not text.endswith("\n"):
        raise _InvalidReceipt
    rows: list[list[str]] = []
    for line in text[:-1].split("\n"):
        if not line:
            raise _InvalidReceipt
        fields = line.split("\t")
        if (expected_columns is not None and len(fields) != expected_columns) or any(
            _CONTROL.search(field) for field in fields
        ):
            raise _InvalidReceipt
        rows.append(fields)
    return rows


def _parse_admission(path: Path) -> dict[str, str]:
    rows = _parse_tsv(path, 2)
    allowed = {
        "decision",
        "reason",
        "profile",
        "sram-bytes",
        "bus-records",
        "dma-bytes",
        "input-size",
        "input-sha256",
    }
    values: dict[str, str] = {}
    decision_index = -1
    for index, (key, value) in enumerate(rows):
        if key not in allowed or key in values or not value or len(value) > 160:
            raise _InvalidReceipt
        values[key] = value
        if key == "decision":
            decision_index = index
    if decision_index != len(rows) - 1 or values.get("decision") not in _ADMISSION_OUTCOMES:
        raise _InvalidReceipt
    identity_keys = {"input-size", "input-sha256"}
    if set(values).intersection(identity_keys):
        if set(values).intersection(identity_keys) != identity_keys:
            raise _InvalidReceipt
        if not re.fullmatch(r"(?:0|[1-9][0-9]*)", values["input-size"]) or not _HEX.fullmatch(
            values["input-sha256"]
        ):
            raise _InvalidReceipt
    return values


def _parse_manifest(path: Path, identities: Mapping[str, Any]) -> dict[str, dict[str, Any]]:
    text = _decode_utf8(path)
    root = _json_no_duplicates(text)
    if not isinstance(root, dict) or set(root) != {
        "image_revision",
        "image_identity",
        "model_revision",
        "evidence",
    }:
        raise _InvalidReceipt
    if (
        root["image_revision"] != identities.get("image_revision")
        or root["image_identity"] != identities.get("image_identity")
        or root["model_revision"] != identities.get("model_revision")
    ):
        raise _StaleEvidence
    if not isinstance(root["evidence"], list) or len(root["evidence"]) > _MAX_EVIDENCE:
        raise _InvalidReceipt
    result: dict[str, dict[str, Any]] = {}
    expected_sources = identities.get("source_identities")
    if not isinstance(expected_sources, Mapping):
        expected_sources = {}
    for entry in root["evidence"]:
        if not isinstance(entry, dict):
            raise _InvalidReceipt
        keys = {
            "id",
            "area",
            "role",
            "revision",
            "source_kind",
            "locator",
            "start",
            "end",
            "source_identity",
            "finding",
        }
        if "source_path" in entry:
            keys.add("source_path")
        if set(entry) != keys:
            raise _InvalidReceipt
        evidence_id = _clean_text(entry["id"], limit=96)
        area = _clean_text(entry["area"], limit=32)
        role = _clean_text(entry["role"], limit=16)
        revision = _clean_text(entry["revision"], limit=128)
        source_kind = _clean_text(entry["source_kind"], limit=24)
        locator = _clean_text(entry["locator"], limit=240)
        source_identity = _clean_text(entry["source_identity"], limit=64)
        finding = _finding(entry["finding"])
        if not _ID.fullmatch(evidence_id) or evidence_id in result or area not in AREAS:
            raise _InvalidReceipt
        if role not in {"demand", "model", "absence"} or len(finding) > _MAX_FINDING:
            raise _InvalidReceipt
        start, end = entry["start"], entry["end"]
        if type(start) is not int or type(end) is not int or start < 1 or end < start:
            raise _InvalidReceipt
        if role == "demand":
            match = _IMAGE_LOCATOR.fullmatch(locator)
            if source_kind != "image" or revision != identities.get("image_revision"):
                raise _StaleEvidence
            if source_identity != identities.get("image_identity"):
                raise _StaleEvidence
            if match is None:
                raise _InvalidReceipt
            located_start = int(match.group(1), 16)
            located_end = int(match.group(2), 16) if match.group(2) else located_start
            image_size = identities.get("image_size")
            if type(image_size) is not int or located_start != start or located_end != end or end >= image_size:
                raise _InvalidReceipt
        else:
            match = _MODEL_LOCATOR.fullmatch(locator)
            if source_kind != "repository" or revision != identities.get("model_revision"):
                raise _StaleEvidence
            if match is None or int(match.group(2)) != start or int(match.group(3) or match.group(2)) != end:
                raise _InvalidReceipt
            if end > 1_000_000:
                raise _InvalidReceipt
            if not _HEX.fullmatch(source_identity):
                raise _InvalidReceipt
            if expected_sources.get(evidence_id) != source_identity:
                raise _StaleEvidence
            source_path = entry.get("source_path")
            if source_path is not None:
                source = Path(_clean_text(source_path, limit=2048))
                try:
                    resolved_source = source.resolve(strict=True)
                    resolved_parent = path.parent.resolve()
                except (OSError, RuntimeError, ValueError) as exc:
                    raise _InvalidReceipt from exc
                if not source.is_absolute() or not resolved_source.is_relative_to(resolved_parent):
                    raise _InvalidReceipt
                try:
                    info = source.lstat()
                    if not stat.S_ISREG(info.st_mode) or stat.S_ISLNK(info.st_mode):
                        raise _InvalidReceipt
                    actual = _digest(source.read_bytes())
                except OSError as exc:
                    raise _StaleEvidence from exc
                if actual != source_identity:
                    raise _StaleEvidence
        result[evidence_id] = dict(entry)
    return result


def _parse_ref(value: str, evidence: Mapping[str, Mapping[str, Any]]) -> tuple[str, str]:
    if value.count(" | ") != 1:
        raise _InvalidReceipt
    reference, finding = value.split(" | ", 1)
    reference = _clean_text(reference, limit=96)
    finding = _finding(finding)
    if not _ID.fullmatch(reference) or reference not in evidence:
        raise _InvalidReceipt
    if evidence[reference].get("finding") != finding:
        raise _InvalidReceipt
    return reference, finding


def _scene_result(
    rows: list[list[str]],
    admission: Mapping[str, str],
    evidence: Mapping[str, Mapping[str, Any]],
    identities: Mapping[str, Any],
) -> dict[str, Any]:
    dispositions: dict[str, str] = {}
    final: dict[str, str] = {}
    used_evidence: set[str] = set()
    meta_started = False
    decision_seen = False
    for fields in rows:
        if fields[0] in {"decision", "reason"}:
            meta_started = True
            key, value = fields
            if key in final or (key == "decision" and decision_seen):
                raise _InvalidReceipt
            if key == "decision":
                decision_seen = True
                if len(fields) != 2 or value not in {"eligible", "refused", "unknown", "blocked"}:
                    raise _InvalidReceipt
            final[key] = value
            continue
        if meta_started:
            raise _InvalidReceipt
        if len(fields) != 4:
            raise _InvalidReceipt
        area, disposition, first, second = fields
        if area not in AREAS or area in dispositions or disposition not in DISPOSITIONS:
            raise _InvalidReceipt
        dispositions[area] = disposition
        if disposition in {"supported", "not-needed"}:
            first_id, _ = _parse_ref(first, evidence)
            second_id, _ = _parse_ref(second, evidence)
            used_evidence.update((first_id, second_id))
            demand = evidence[first_id]
            support = evidence[second_id]
            if demand.get("area") != area or demand.get("role") != "demand":
                raise _InvalidReceipt
            expected_role = "model" if disposition == "supported" else "absence"
            if support.get("area") != area or support.get("role") != expected_role:
                raise _InvalidReceipt
        elif first or second:
            raise _InvalidReceipt
    if (
        set(dispositions) != set(AREAS)
        or "decision" not in final
        or rows[-1][0] != "decision"
        or used_evidence != set(evidence)
    ):
        raise _InvalidReceipt

    admission_decision = admission["decision"]
    if admission_decision == "admitted":
        if "reason" in admission:
            raise _InvalidReceipt
        if "input-size" in admission and (
            type(identities.get("image_size")) is not int
            or int(admission["input-size"]) != identities.get("image_size")
            or admission["input-sha256"] != identities.get("image_identity")
        ):
            raise _StaleEvidence
        if (
            admission.get("profile") != identities.get("profile")
            or admission.get("sram-bytes") not in {"2048", "4096", "8192", "16384", "32768"}
            or admission.get("bus-records") != "0"
            or admission.get("dma-bytes") != "0"
        ):
            raise _InvalidReceipt
        if any(value == "not-assessed" for value in dispositions.values()):
            raise _InvalidReceipt
        if any(value == "blocked" for value in dispositions.values()):
            expected_decision, expected_reason = "blocked", "analysis-blocked"
        elif any(value == "unsupported" for value in dispositions.values()):
            expected_decision, expected_reason = "refused", "unsupported-feature"
        elif any(value == "unknown" for value in dispositions.values()):
            expected_decision, expected_reason = "unknown", "unknown-demand"
        elif all(value in {"supported", "not-needed"} for value in dispositions.values()):
            expected_decision, expected_reason = "eligible", "none"
        else:
            raise _InvalidReceipt
    else:
        refusal = admission.get("reason", "")
        if (
            _REASON_OUTCOME.get(refusal) != admission_decision
            or set(admission).intersection(
                {"profile", "sram-bytes", "bus-records", "dma-bytes", "input-size", "input-sha256"}
            )
            or any(value != "not-assessed" for value in dispositions.values())
        ):
            raise _InvalidReceipt
        expected_decision = admission_decision
        expected_reason = f"admission-{admission_decision}"
        if evidence:
            # Refusal receipts cannot smuggle unrelated evidence into the gate.
            raise _InvalidReceipt
    if final.get("decision") != expected_decision:
        raise _InvalidReceipt
    if expected_reason == "none":
        if "reason" in final:
            raise _InvalidReceipt
    elif final.get("reason") != expected_reason:
        raise _InvalidReceipt
    return {
        "decision": expected_decision,
        "reason": expected_reason,
        "exit_code": 0 if expected_decision == "eligible" else 1,
        "areas": {area: dispositions[area] for area in AREAS},
    }


def evaluate_receipts(root: str | Path, identities: Mapping[str, Any]) -> dict[str, Any]:
    """Validate bounded admission, scene, and per-area evidence receipts.

    This is a pure decision over the copied receipts and the request-bound
    identities. It never executes, disassembles or replays the owner image: the
    only image read is the bounded header/validator admission probe that
    produced ``admission.tsv``.
    """
    base = Path(root)
    try:
        if not isinstance(identities, Mapping):
            raise _InvalidReceipt
        admission = _parse_admission(base / "admission.tsv")
        evidence_path = base / "evidence.json"
        evidence = _parse_manifest(evidence_path, identities) if evidence_path.exists() else {}
        scene = _parse_tsv(base / "scene.tsv", None)
        # Metadata rows contain two fields; the parser preserves their exact shape.
        normalized: list[list[str]] = []
        for fields in scene:
            if fields[0] in {"decision", "reason"}:
                if any(fields[2:]):
                    raise _InvalidReceipt
                normalized.append(fields[:2])
            else:
                normalized.append(fields)
        return _scene_result(normalized, admission, evidence, identities)
    except _StaleEvidence:
        return {"decision": "invalid", "reason": "scene-evidence-stale", "exit_code": 2, "areas": {}}
    except (_InvalidReceipt, OSError, KeyError, TypeError, ValueError):
        return {"decision": "invalid", "reason": "scene-receipt-invalid", "exit_code": 2, "areas": {}}


def validate_owner_route(
    inventory: Mapping[str, Any], expected: Mapping[str, Any], *, task_absent: bool = True
) -> dict[str, Any]:
    """Validate the existing owner process and window without requiring a task child."""
    if not isinstance(inventory, Mapping) or inventory.get("complete") is not True:
        return {"eligible": False, "reason": "runtime.inventory-unavailable"}
    if set(inventory) != {"complete", "processes", "windows"}:
        return {"eligible": False, "reason": "runtime.route-unverified"}
    base_expected = {"task_executable", "task_config", "owner_pid", "owner_start", "owner_config", "owner_window"}
    if not isinstance(expected, Mapping) or set(expected) not in (base_expected, base_expected | {"owner_cdhash"}):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    owner_cdhash = expected.get("owner_cdhash")
    if owner_cdhash is not None and (not isinstance(owner_cdhash, str) or re.fullmatch(r"[0-9a-f]{40}", owner_cdhash) is None):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    processes, windows = inventory.get("processes"), inventory.get("windows")
    if not isinstance(processes, list) or not isinstance(windows, list):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    owner_pid = expected.get("owner_pid")
    if type(owner_pid) is not int or owner_pid <= 0:
        return {"eligible": False, "reason": "runtime.route-unverified"}
    for name in ("task_executable", "task_config", "owner_start", "owner_config", "owner_window"):
        if not isinstance(expected.get(name), str) or not expected[name] or _CONTROL.search(expected[name]):
            return {"eligible": False, "reason": "runtime.route-unverified"}
    if expected["task_config"] == expected["owner_config"]:
        return {"eligible": False, "reason": "runtime.route-unverified"}
    if any(not isinstance(row, Mapping) for row in processes + windows):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    if any(
        set(row) not in (
            {"pid", "start", "executable", "parent_pid", "config"},
            {"pid", "start", "executable", "parent_pid", "config", "cdhash"},
        )
        or type(row.get("pid")) is not int
        or row.get("pid") <= 0
        or type(row.get("parent_pid")) is not int
        or row.get("parent_pid") <= 0
        or any(not isinstance(row.get(key), str) or not row.get(key) or _CONTROL.search(row[key]) for key in ("start", "executable", "config"))
        or "cdhash" in row and (not isinstance(row.get("cdhash"), str) or re.fullmatch(r"[0-9a-f]{40}", row["cdhash"]) is None)
        for row in processes
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    if any(
        set(row) != {"id", "pid"}
        or not isinstance(row.get("id"), str)
        or not row.get("id")
        or _CONTROL.search(row["id"])
        or type(row.get("pid")) is not int
        or row.get("pid") <= 0
        for row in windows
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    pids = [row["pid"] for row in processes]
    window_ids = [row["id"] for row in windows]
    if len(pids) != len(set(pids)) or len(window_ids) != len(set(window_ids)):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    owner = [row for row in processes if row["pid"] == owner_pid]
    owner_windows = [row for row in windows if row["id"] == expected["owner_window"]]
    if (
        len(owner) != 1
        or owner[0]["start"] != expected["owner_start"]
        or owner[0]["executable"] != expected["task_executable"]
        or owner[0]["config"] != expected["owner_config"]
        or owner_cdhash is not None and owner[0].get("cdhash") != owner_cdhash
        or len(owner_windows) != 1
        or owner_windows[0]["pid"] != owner_pid
        or task_absent and any(row["config"] == expected["task_config"] for row in processes)
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    return {"eligible": True, "reason": "none"}


def validate_route(inventory: Mapping[str, Any], expected: Mapping[str, Any]) -> dict[str, Any]:
    """Prove the spawned task process, task window, and owner window are distinct."""
    if not isinstance(inventory, Mapping) or inventory.get("complete") is not True:
        return {"eligible": False, "reason": "runtime.inventory-unavailable"}
    if set(inventory) != {"complete", "processes", "windows"}:
        return {"eligible": False, "reason": "runtime.route-unverified"}
    if not isinstance(expected, Mapping) or not isinstance(inventory.get("processes"), list) or not isinstance(
        inventory.get("windows"), list
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    required = {
        "task_pid",
        "task_start",
        "task_executable",
        "task_parent_pid",
        "task_config",
        "task_window",
        "owner_pid",
        "owner_start",
        "owner_config",
        "owner_window",
    }
    if set(expected) != required:
        return {"eligible": False, "reason": "runtime.route-unverified"}
    task_pid, owner_pid = expected["task_pid"], expected["owner_pid"]
    if (
        type(task_pid) is not int
        or type(owner_pid) is not int
        or task_pid <= 0
        or owner_pid <= 0
        or task_pid == owner_pid
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    for name in ("task_start", "task_executable", "task_config", "task_window", "owner_start", "owner_config", "owner_window"):
        if not isinstance(expected[name], str) or not expected[name] or _CONTROL.search(expected[name]):
            return {"eligible": False, "reason": "runtime.route-unverified"}
    if type(expected["task_parent_pid"]) is not int or expected["task_parent_pid"] <= 0:
        return {"eligible": False, "reason": "runtime.route-unverified"}
    processes = inventory["processes"]
    windows = inventory["windows"]
    if any(not isinstance(row, Mapping) for row in processes + windows):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    if any(
        set(row) not in (
            {"pid", "start", "executable", "parent_pid", "config"},
            {"pid", "start", "executable", "parent_pid", "config", "cdhash"},
        )
        or type(row.get("pid")) is not int
        or row.get("pid") <= 0
        or type(row.get("parent_pid")) is not int
        or row.get("parent_pid") <= 0
        or any(not isinstance(row.get(key), str) or not row.get(key) or _CONTROL.search(row[key]) for key in ("start", "executable", "config"))
        or "cdhash" in row and (not isinstance(row.get("cdhash"), str) or re.fullmatch(r"[0-9a-f]{40}", row["cdhash"]) is None)
        for row in processes
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    if any(
        set(row) != {"id", "pid"}
        or not isinstance(row.get("id"), str)
        or not row.get("id")
        or _CONTROL.search(row["id"])
        or type(row.get("pid")) is not int
        or row.get("pid") <= 0
        for row in windows
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    pids = [row["pid"] for row in processes]
    window_ids = [row["id"] for row in windows]
    if len(pids) != len(set(pids)) or len(window_ids) != len(set(window_ids)):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    task_rows = [row for row in processes if row.get("pid") == task_pid]
    owner_rows = [row for row in processes if row.get("pid") == owner_pid]
    if len(task_rows) != 1 or len(owner_rows) != 1:
        return {"eligible": False, "reason": "runtime.route-unverified"}
    task = task_rows[0]
    owner = owner_rows[0]
    task_ok = (
        task.get("start") == expected["task_start"]
        and task.get("executable") == expected["task_executable"]
        and task.get("parent_pid") == expected["task_parent_pid"]
        and task.get("config") == expected["task_config"]
    )
    owner_ok = owner.get("start") == expected["owner_start"] and owner.get("config") == expected["owner_config"]
    task_windows = [row for row in windows if row.get("id") == expected["task_window"]]
    owner_windows = [row for row in windows if row.get("id") == expected["owner_window"]]
    if (
        not task_ok
        or not owner_ok
        or expected["task_config"] == expected["owner_config"]
        or expected["task_window"] == expected["owner_window"]
        or len(task_windows) != 1
        or len(owner_windows) != 1
        or task_windows[0].get("pid") != task_pid
        or owner_windows[0].get("pid") != owner_pid
    ):
        return {"eligible": False, "reason": "runtime.route-unverified"}
    return {"eligible": True, "reason": "none"}


def _file_identity(
    path_value: Any,
    expected: Mapping[str, Any] | None = None,
    *,
    directory_fd: int | None = None,
) -> tuple[Path, bytes, dict[str, Any]]:
    if not isinstance(path_value, (str, Path)):
        raise _TransactionFailure("runtime.identity-changed")
    path = Path(path_value)
    try:
        if directory_fd is None:
            info = path.lstat()
            if not stat.S_ISREG(info.st_mode) or stat.S_ISLNK(info.st_mode):
                raise _TransactionFailure("runtime.identity-changed")
            data = path.read_bytes()
        else:
            if path.name in {"", ".", ".."}:
                raise _TransactionFailure("runtime.identity-changed")
            info = os.stat(path.name, dir_fd=directory_fd, follow_symlinks=False)
            if not stat.S_ISREG(info.st_mode):
                raise _TransactionFailure("runtime.identity-changed")
            file_fd = os.open(
                path.name,
                os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_CLOEXEC", 0),
                dir_fd=directory_fd,
            )
            try:
                before = os.fstat(file_fd)
                if (before.st_dev, before.st_ino) != (info.st_dev, info.st_ino):
                    raise _TransactionFailure("runtime.identity-changed")
                chunks: list[bytes] = []
                while True:
                    block = os.read(file_fd, 1024 * 1024)
                    if not block:
                        break
                    chunks.append(block)
                data = b"".join(chunks)
                after = os.fstat(file_fd)
                if (
                    (after.st_dev, after.st_ino) != (before.st_dev, before.st_ino)
                    or after.st_size != before.st_size
                    or after.st_mtime_ns != before.st_mtime_ns
                    or after.st_ctime_ns != before.st_ctime_ns
                    or len(data) != after.st_size
                ):
                    raise _TransactionFailure("runtime.identity-changed")
                info = after
            finally:
                os.close(file_fd)
    except OSError as exc:
        raise _TransactionFailure("runtime.identity-changed") from exc
    actual = {"size": len(data), "sha256": _digest(data)}
    if expected is not None and (not isinstance(expected, Mapping) or dict(expected) != actual):
        raise _TransactionFailure("runtime.identity-changed")
    return path, data, {
        **actual,
        "mode": stat.S_IMODE(info.st_mode),
        "uid": info.st_uid,
        "gid": info.st_gid,
        "dev": info.st_dev,
        "ino": info.st_ino,
        "nlink": info.st_nlink,
        "atime_ns": info.st_atime_ns,
        "mtime_ns": info.st_mtime_ns,
    }


def _native_directory_acl_present(directory_fd: int) -> bool:
    """Return ACL presence through the platform ACL interface for this pinned directory."""
    if sys.platform == "darwin":
        try:
            library = ctypes.CDLL("/usr/lib/libSystem.B.dylib", use_errno=True)
            acl_get_fd = library.acl_get_fd_np
            acl_get_fd.argtypes = (ctypes.c_int, ctypes.c_uint32)
            acl_get_fd.restype = ctypes.c_void_p
            acl_free = library.acl_free
            acl_free.argtypes = (ctypes.c_void_p,)
            acl_free.restype = ctypes.c_int
            ctypes.set_errno(0)
            acl = acl_get_fd(directory_fd, 0x00000100)  # ACL_TYPE_EXTENDED
            error_number = ctypes.get_errno()
            if acl:
                try:
                    if acl_free(acl) != 0:
                        raise OSError(ctypes.get_errno() or errno.EIO, "could not release ACL handle")
                finally:
                    acl = None
                return True
            if error_number == errno.ENOENT and stat.S_ISDIR(os.fstat(directory_fd).st_mode):
                # On macOS, a valid open descriptor returning ENOENT from the
                # extended-ACL getter means the object has no extended ACL.
                return False
            raise OSError(error_number or errno.EIO, "could not read directory ACL")
        except (AttributeError, OSError, TypeError, ValueError) as exc:
            raise OSError(errno.EIO, "could not read directory ACL") from exc
    if sys.platform.startswith("linux"):
        # Linux exposes POSIX ACL state as system xattrs. Presence is enough to
        # refuse under the same conservative policy used for macOS ACL entries.
        names = os.listxattr(directory_fd)
        return any(name in {"system.posix_acl_access", "system.posix_acl_default"} for name in names)
    raise OSError(errno.ENOTSUP, "directory ACL inspection is unavailable")


def _directory_acl_fingerprint(directory_fd: int) -> str:
    """Fingerprint the only accepted ACL state: no extended ACL entries."""
    try:
        present = _native_directory_acl_present(directory_fd)
    except OSError as exc:
        raise _TransactionFailure("runtime.identity-changed") from exc
    if type(present) is not bool or present:
        raise _TransactionFailure("runtime.identity-changed")
    return hashlib.sha256(b"phase21-no-extended-acl-v1").hexdigest()


def trusted_directory_identity(
    path_value: Any, *, allow_sticky_shared: bool = False
) -> dict[str, Any]:
    """Return a no-symlink, non-group/world-writable identity for a trusted directory chain.

    The trust boundary is root and the current UID. Advisory transaction leases
    coordinate cooperating invocations only; they do not defend against root or
    another process running as the trusted current UID.
    """
    if not isinstance(path_value, (str, Path)):
        raise _TransactionFailure("runtime.identity-changed")
    path = Path(path_value)
    try:
        resolved = _resolve_trusted_path(path)
        if not path.is_absolute() or str(path) != str(resolved):
            raise _TransactionFailure("runtime.identity-changed")
        components: list[dict[str, Any]] = []
        flags = (
            os.O_RDONLY
            | getattr(os, "O_DIRECTORY", 0)
            | getattr(os, "O_NOFOLLOW", 0)
            | getattr(os, "O_CLOEXEC", 0)
        )
        directory_fd = os.open("/", flags)
        current = Path("/")
        try:
            for index, part in enumerate(path.parts):
                if index:
                    next_fd = os.open(part, flags, dir_fd=directory_fd)
                    os.close(directory_fd)
                    directory_fd = next_fd
                    current = current / part
                info = os.fstat(directory_fd)
                path_info = current.lstat()
                shared_sticky_temp = (
                    allow_sticky_shared
                    and info.st_uid == 0
                    and bool(stat.S_IMODE(info.st_mode) & stat.S_ISVTX)
                )
                if (
                    not stat.S_ISDIR(info.st_mode)
                    or not stat.S_ISDIR(path_info.st_mode)
                    or stat.S_ISLNK(path_info.st_mode)
                    or (info.st_dev, info.st_ino) != (path_info.st_dev, path_info.st_ino)
                    or info.st_uid not in {0, os.getuid()}
                    or (stat.S_IMODE(info.st_mode) & 0o022 and not shared_sticky_temp)
                ):
                    raise _TransactionFailure("runtime.identity-changed")
                components.append(
                    {
                        "path": str(current),
                        "dev": info.st_dev,
                        "ino": info.st_ino,
                        "uid": info.st_uid,
                        "gid": info.st_gid,
                        "mode": stat.S_IMODE(info.st_mode),
                        "acl_sha256": _directory_acl_fingerprint(directory_fd),
                    }
                )
            if _resolve_trusted_path(path) != path:
                raise _TransactionFailure("runtime.identity-changed")
        finally:
            os.close(directory_fd)
        return {"path": str(path), "components": components}
    except (OSError, RuntimeError, ValueError) as exc:
        raise _TransactionFailure("runtime.identity-changed") from exc


def _open_trusted_directory(
    path_value: Any, expected: Any, *, allow_sticky_shared: bool = False
) -> int:
    """Open and pin the exact approved directory after comparing its full chain."""
    current_identity = trusted_directory_identity(path_value, allow_sticky_shared=allow_sticky_shared)
    if not isinstance(expected, Mapping) or dict(expected) != current_identity:
        raise _TransactionFailure("runtime.identity-changed")
    components = current_identity["components"]
    flags = os.O_RDONLY | getattr(os, "O_DIRECTORY", 0) | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_CLOEXEC", 0)
    fd = -1
    try:
        fd = os.open("/", flags)
        root_info = os.fstat(fd)
        if (root_info.st_dev, root_info.st_ino) != (components[0]["dev"], components[0]["ino"]):
            raise _TransactionFailure("runtime.identity-changed")
        for component in components[1:]:
            next_fd = os.open(Path(component["path"]).name, flags, dir_fd=fd)
            os.close(fd)
            fd = next_fd
            info = os.fstat(fd)
            acl_sha256 = _directory_acl_fingerprint(fd)
            if (
                (info.st_dev, info.st_ino, info.st_uid, info.st_gid, stat.S_IMODE(info.st_mode))
                != (component["dev"], component["ino"], component["uid"], component["gid"], component["mode"])
                or acl_sha256 != component["acl_sha256"]
                or (
                    stat.S_IMODE(info.st_mode) & 0o022
                    and not (
                        allow_sticky_shared
                        and info.st_uid == 0
                        and bool(stat.S_IMODE(info.st_mode) & stat.S_ISVTX)
                    )
                )
            ):
                raise _TransactionFailure("runtime.identity-changed")
        if trusted_directory_identity(path_value, allow_sticky_shared=allow_sticky_shared) != current_identity:
            raise _TransactionFailure("runtime.identity-changed")
        return fd
    except BaseException:
        if fd >= 0:
            os.close(fd)
        raise


def _check_pinned_directory(
    path_value: Any,
    expected: Mapping[str, Any],
    directory_fd: int,
    *,
    allow_sticky_shared: bool = False,
) -> None:
    """Recheck path-chain ownership and pinned inode before each transaction edge."""
    current = trusted_directory_identity(path_value, allow_sticky_shared=allow_sticky_shared)
    try:
        info = os.fstat(directory_fd)
        acl_sha256 = _directory_acl_fingerprint(directory_fd)
    except OSError as exc:
        raise _TransactionFailure("runtime.identity-changed") from exc
    if (
        current != dict(expected)
        or not current["components"]
        or (info.st_dev, info.st_ino, info.st_uid, info.st_gid, stat.S_IMODE(info.st_mode))
        != tuple(current["components"][-1][key] for key in ("dev", "ino", "uid", "gid", "mode"))
        or acl_sha256 != current["components"][-1]["acl_sha256"]
    ):
        raise _TransactionFailure("runtime.identity-changed")


def _open_private_directory(path_value: Any) -> tuple[dict[str, Any], int]:
    """Pin a private-scratch directory chain, permitting only root-owned sticky temp ancestors."""
    identity = trusted_directory_identity(path_value, allow_sticky_shared=True)
    return identity, _open_trusted_directory(path_value, identity, allow_sticky_shared=True)


def _check_private_directory(
    path_value: Any, expected: Mapping[str, Any], directory_fd: int
) -> None:
    """Recheck a pinned private-scratch chain and its ACL state."""
    _check_pinned_directory(
        path_value, expected, directory_fd, allow_sticky_shared=True
    )


def _create_stage_file(directory_fd: int, prefix: str) -> tuple[int, str]:
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_CLOEXEC", 0)
    for _attempt in range(32):
        name = prefix + uuid.uuid4().hex
        try:
            return os.open(name, flags, 0o600, dir_fd=directory_fd), name
        except FileExistsError:
            continue
    raise _TransactionFailure("runtime.install-failed")


def _entry_exists(directory_fd: int, name: str) -> bool:
    try:
        os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
        return True
    except FileNotFoundError:
        return False


def _unlink_entry(directory_fd: int, name: str) -> None:
    try:
        os.unlink(name, dir_fd=directory_fd)
    except FileNotFoundError:
        pass


def _replace_in_pinned_directory(
    stage_name: str,
    destination_name: str,
    directory_fd: int,
    stage_path: Path,
    destination_path: Path,
    operation: Any,
) -> None:
    if operation is os.replace:
        os.replace(stage_name, destination_name, src_dir_fd=directory_fd, dst_dir_fd=directory_fd)
    elif callable(operation):
        # Test hooks stay injectable, while live operation uses descriptor-relative rename.
        operation(str(stage_path), str(destination_path))
    else:
        raise _TransactionFailure("runtime.install-failed")


def _root_is_safe(root: Path, marker: str) -> bool:
    try:
        info = root.lstat()
        resolved = _resolve_trusted_path(root)
        temp_root = _resolve_trusted_path(tempfile.gettempdir())
        directory_identity = trusted_directory_identity(resolved, allow_sticky_shared=True)
        if (
            not stat.S_ISDIR(info.st_mode)
            or stat.S_ISLNK(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) != 0o700
            or resolved == temp_root
            or not resolved.is_relative_to(temp_root)
            or directory_identity["path"] != str(resolved)
        ):
            return False
        marker_path = root / "phase21-owner"
        marker_info = marker_path.lstat()
        if (
            not stat.S_ISREG(marker_info.st_mode)
            or stat.S_ISLNK(marker_info.st_mode)
            or marker_info.st_uid != os.getuid()
            or stat.S_IMODE(marker_info.st_mode) != 0o600
        ):
            return False
        marker_text = marker_path.read_text(encoding="utf-8", errors="strict")
        return marker_text == marker + "\n"
    except (OSError, RuntimeError, UnicodeError, ValueError, _TransactionFailure):
        return False


def _write_exclusive(path: Path, data: bytes, mode: int = 0o600) -> None:
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, mode)
    try:
        with os.fdopen(fd, "wb", closefd=False) as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
    finally:
        os.close(fd)


def _atomic_json(path: Path, value: Mapping[str, Any]) -> None:
    payload = (json.dumps(value, sort_keys=True, separators=(",", ":")) + "\n").encode("utf-8")
    temp = path.with_name(path.name + ".tmp-" + uuid.uuid4().hex)
    _write_exclusive(temp, payload)
    os.replace(temp, path)
    directory_fd = os.open(path.parent, os.O_RDONLY)
    try:
        os.fsync(directory_fd)
    finally:
        os.close(directory_fd)


def _release_lease(lease: Path, owner: str) -> bool:
    try:
        lease_info = lease.lstat()
        marker = lease / "owner"
        info = marker.lstat()
        if (
            not stat.S_ISDIR(lease_info.st_mode)
            or stat.S_ISLNK(lease_info.st_mode)
            or lease_info.st_uid != os.getuid()
            or stat.S_IMODE(lease_info.st_mode) != 0o700
            or not stat.S_ISREG(info.st_mode)
            or stat.S_ISLNK(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) != 0o600
            or marker.read_text(encoding="ascii") != owner + "\n"
        ):
            return False
        marker.unlink()
        lease.rmdir()
        return True
    except (KeyboardInterrupt, OSError, UnicodeError):
        return False


def _record(
    status: str,
    reason: str,
    *,
    install_calls: int = 0,
    spawn_calls: int = 0,
    shutdown_calls: int = 0,
    restore_calls: int = 0,
    rollback_verified: bool = False,
    signals: Mapping[str, str] | None = None,
) -> dict[str, Any]:
    default_signals = {key: "not-observed" for key in SIGNALS}
    if signals is not None:
        default_signals.update(signals)
    return {
        "status": status,
        "reason": reason,
        "install_calls": install_calls,
        "spawn_calls": spawn_calls,
        "shutdown_calls": shutdown_calls,
        "restore_calls": restore_calls,
        "rollback_verified": rollback_verified,
        "signals": default_signals,
    }


def validate_record(record: Mapping[str, Any]) -> bool:
    """Validate a fixed-schema result containing only allowlisted facts."""
    keys = {
        "status",
        "reason",
        "install_calls",
        "spawn_calls",
        "shutdown_calls",
        "restore_calls",
        "rollback_verified",
        "signals",
    }
    if not isinstance(record, Mapping) or set(record) != keys:
        return False
    if record.get("status") not in STATUSES or record.get("reason") not in REASONS:
        return False
    for key in ("install_calls", "spawn_calls", "shutdown_calls", "restore_calls"):
        if type(record.get(key)) is not int or record[key] < 0 or record[key] > 2:
            return False
    if type(record.get("rollback_verified")) is not bool:
        return False
    signals = record.get("signals")
    if not isinstance(signals, Mapping) or set(signals) != set(SIGNALS):
        return False
    if any(value not in SIGNAL_VALUES for value in signals.values()):
        return False
    status = record["status"]
    if status == "eligible":
        return (
            record["reason"] == "none"
            and record["install_calls"] == 1
            and record["spawn_calls"] == 1
            and record["shutdown_calls"] == 1
            and record["restore_calls"] == 0
            and not record["rollback_verified"]
            and signals["video"] == "observed"
            and signals["guest_progress"] == "observed"
            and signals["visible_screen"] == "observed"
        )
    if status in {"invalid", "refused", "unknown", "blocked"}:
        effects_clear = (
            record["install_calls"] == 0
            and record["spawn_calls"] == 0
            and record["shutdown_calls"] == 0
            and record["restore_calls"] == 0
            and not record["rollback_verified"]
        )
        if not effects_clear:
            return False
        if status == "refused":
            return record["reason"] in {"unsupported-feature", "admission-refused"}
        if status == "unknown":
            return record["reason"] in {"unknown-demand", "admission-unknown"}
        if status == "invalid":
            return record["reason"] in {
                "scene-receipt-invalid",
                "scene-evidence-stale",
                "runtime.root-invalid",
                "runtime.identity-changed",
                "runtime.candidate-invalid",
            }
        return record["reason"] in {
            "admission-blocked",
            "analysis-blocked",
            "runtime.concurrent-or-locked",
            "runtime.attempt-consumed",
            "runtime.route-unverified",
            "runtime.inventory-unavailable",
            "runtime.timeout",
            "runtime.cancelled",
            "runtime.install-failed",
            "runtime.spawn-failed",
            "runtime.observation-failed",
            "runtime.child-identity-changed",
            "runtime.identity-changed",
            "runtime.lease-lost",
        }
    if status == "recovered":
        return (
            record["reason"] in {
                "scene-receipt-invalid",
                "scene-evidence-stale",
                "runtime.install-failed",
                "runtime.spawn-failed",
                "runtime.child-identity-changed",
                "runtime.observation-failed",
                "runtime.timeout",
                "runtime.deadline",
                "runtime.cancelled",
                "runtime.identity-changed",
                "runtime.lease-lost",
                "runtime.route-unverified",
                "runtime.attempt-consumed",
            }
            and
            record["install_calls"] == 1
            and record["restore_calls"] == 1
            and record["rollback_verified"]
            and record["spawn_calls"] <= 1
            and record["shutdown_calls"] <= record["spawn_calls"]
        )
    return (
        record["status"] == "rollback-blocked"
        and record["reason"] == "runtime.rollback-failed"
        and record["install_calls"] in {0, 1}
        and record["restore_calls"] in {0, 1}
        and not record["rollback_verified"]
    )


_OBSERVATION_REASONS = REASONS | {
    "runtime.app-startup-failed",
    "runtime.inspection-failed",
    "runtime.ambiguous-attribution",
    "runtime.deadline",
    "runtime.evidence-changed",
    "runtime.observation-missing",
    "runtime.escalation-denied",
    "runtime.rollback-incomplete",
    "runtime.image-unresolved",
    "runtime.request-missing",
} | set(_ADMISSION_REFUSALS) | set(_REASON_OUTCOME)
_OBSERVATION_STATUSES = STATUSES
_CONTROL_KEYS = {"transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"}
_CONTROL_STATUSES = {"passed", "failed", "not-run"}
_OBSERVATION_GATE_STATUSES = {
    "admitted", "refused", "unknown", "blocked", "invalid", "not-assessed", "eligible"
}
_OBSERVATION_SCHEMA_V1 = "phase21-owner-observation-v1"
_OBSERVATION_SCHEMA_V2 = "phase25-owner-observation-v2"
_PERCEPTUAL_SCREEN_KINDS = {
    "game-authored",
    "blank",
    "backdrop",
    "not-established",
    "unknown",
}
_OBSERVATION_KEYS = {
    "schema",
    "stage",
    "status",
    "decision_reason",
    "attempt_state",
    "attempt_count",
    "controls",
    "timings_ms",
    "admission",
    "scene",
    "areas",
    "effects",
    "rollback_verified",
    "cleanup",
    "signals",
}
_OBSERVATION_KEYS_V2 = _OBSERVATION_KEYS | {"perceptual"}


def _validate_observation_body(
    record: Mapping[str, Any],
    *,
    keys: set[str],
    allow_consumed_no_effect: bool,
) -> bool:
    """Validate the shared allowlisted observation body for one schema version."""
    if not isinstance(record, Mapping) or set(record) != keys:
        return False
    if (
        record.get("stage") not in {"assess", "run"}
        or record.get("status") not in _OBSERVATION_STATUSES
        or record.get("decision_reason") not in _OBSERVATION_REASONS
        or record.get("attempt_state") not in {"not-started", "started", "consumed"}
        or type(record.get("attempt_count")) is not int
        or record["attempt_count"] not in {0, 1}
        or type(record.get("rollback_verified")) is not bool
    ):
        return False
    controls = record.get("controls")
    if not isinstance(controls, Mapping) or set(controls) != _CONTROL_KEYS or any(
        status not in _CONTROL_STATUSES for status in controls.values()
    ):
        return False
    timings = record.get("timings_ms")
    if not isinstance(timings, Mapping) or set(timings) != _CONTROL_KEYS or any(
        type(duration) is not int or duration < 0 or duration > 600_000 for duration in timings.values()
    ):
        return False
    admission, scene = record.get("admission"), record.get("scene")
    gate_keys = {"status", "reason"}
    if any(
        not isinstance(gate, Mapping)
        or set(gate) != gate_keys
        or gate.get("status") not in _OBSERVATION_GATE_STATUSES
        or gate.get("reason") not in _OBSERVATION_REASONS
        for gate in (admission, scene)
    ):
        return False
    areas = record.get("areas")
    if not isinstance(areas, Mapping) or set(areas) != set(AREAS) or any(
        disposition not in DISPOSITIONS for disposition in areas.values()
    ):
        return False
    effects = record.get("effects")
    effect_keys = {"install", "launch", "shutdown", "restore"}
    if not isinstance(effects, Mapping) or set(effects) != effect_keys or any(
        type(count) is not int or count < 0 or count > 1 for count in effects.values()
    ):
        return False
    cleanup = record.get("cleanup")
    cleanup_keys = {"scratch_removed", "staging_removed", "child_reaped"}
    if not isinstance(cleanup, Mapping) or set(cleanup) != cleanup_keys or any(
        type(value) is not bool for value in cleanup.values()
    ):
        return False
    signals = record.get("signals")
    if not isinstance(signals, Mapping) or set(signals) != set(SIGNALS) or any(
        value not in SIGNAL_VALUES for value in signals.values()
    ):
        return False

    status = record["status"]
    attempt_state = record["attempt_state"]
    attempt_count = record["attempt_count"]
    installs, launches, shutdowns, restores = (effects[key] for key in ("install", "launch", "shutdown", "restore"))
    positives = all(areas[area] in {"supported", "not-needed"} for area in AREAS)
    all_unobserved = all(value == "not-observed" for value in signals.values())

    # Keep the public status, both gate summaries, and the six area rows as
    # one coherent decision.  Individually well-typed fields are insufficient:
    # otherwise callers could publish an `unknown` result while claiming an
    # eligible scene and six supported areas.
    not_assessed_areas = all(value == "not-assessed" for value in areas.values())
    admission_status, admission_reason = admission["status"], admission["reason"]
    scene_status, scene_reason = scene["status"], scene["reason"]
    if admission_status == "not-assessed":
        if (
            scene_status != "not-assessed"
            or scene_reason != admission_reason
            or not not_assessed_areas
            or admission_reason != record["decision_reason"]
                and not (record["status"] == "rollback-blocked" and record["decision_reason"] == "runtime.rollback-incomplete")
        ):
            return False
    elif admission_status in {"refused", "unknown", "blocked"}:
        if (
            _REASON_OUTCOME.get(admission_reason) != admission_status
            or scene_status != admission_status
            or scene_reason != f"admission-{admission_status}"
            or record["status"] != admission_status
            or record["decision_reason"] != scene_reason
            or not not_assessed_areas
        ):
            return False
    elif admission_status == "admitted":
        if admission_reason != "none":
            return False
        if scene_status == "eligible":
            if scene_reason != "none" or not positives:
                return False
            if record["status"] not in {"eligible", "blocked", "recovered", "rollback-blocked"}:
                return False
            if record["status"] == "eligible":
                if record["decision_reason"] != "none":
                    return False
            elif not record["decision_reason"].startswith("runtime."):
                return False
        elif scene_status in {"refused", "unknown", "blocked"}:
            expected_reason = {
                "refused": "unsupported-feature",
                "unknown": "unknown-demand",
                "blocked": "analysis-blocked",
            }[scene_status]
            expected_status = "blocked" if any(value == "blocked" for value in areas.values()) else (
                "refused" if any(value == "unsupported" for value in areas.values()) else "unknown"
            )
            if scene_reason != expected_reason or scene_status != expected_status:
                return False
            if record["status"] != scene_status or record["decision_reason"] != scene_reason:
                return False
        elif scene_status == "invalid":
            if (
                scene_reason not in {"scene-receipt-invalid", "scene-evidence-stale"}
                or record["status"] != "invalid"
                or record["decision_reason"] != scene_reason
                or not not_assessed_areas
            ):
                return False
        else:
            return False
    else:
        return False

    if record["status"] in {"eligible", "recovered"} and any(value != "passed" for value in controls.values()):
        return False

    if record["stage"] == "assess":
        if attempt_state != "not-started" or attempt_count != 0 or any(effects.values()):
            return False
        if record["rollback_verified"] or not all_unobserved:
            return False
        if status == "eligible":
            return (
                admission_status == "admitted"
                and scene_status == "eligible"
                and positives
                and record["decision_reason"] == "none"
            )
        return status in {"refused", "unknown", "blocked", "invalid", "rollback-blocked"}

    if status == "eligible":
        return (
            attempt_state == "consumed"
            and attempt_count == 1
            and admission_status == "admitted"
            and scene_status == "eligible"
            and positives
            and record["decision_reason"] == "none"
            and (installs, launches, shutdowns, restores) == (1, 1, 1, 0)
            and not record["rollback_verified"]
            and signals["visible_screen"] == "observed"
            and signals["video"] == "observed"
            and signals["guest_progress"] == "observed"
            and all(value is True for value in cleanup.values())
        )
    if status in {"refused", "unknown", "blocked", "invalid"}:
        no_effects = (installs, launches, shutdowns, restores) == (0, 0, 0, 0)
        if allow_consumed_no_effect and record["decision_reason"] == "runtime.attempt-consumed":
            # A consumed attempt refused before any effect is representable, and
            # cannot be retried: exactly one attempt and zero effects.
            return (
                attempt_state == "consumed"
                and attempt_count == 1
                and no_effects
                and not record["rollback_verified"]
                and all_unobserved
                and all(value is True for value in cleanup.values())
            )
        return (
            attempt_state == "not-started"
            and attempt_count == 0
            and no_effects
            and not record["rollback_verified"]
            and all_unobserved
            and all(value is True for value in cleanup.values())
        )
    if status == "recovered":
        return (
            (attempt_state == "consumed" if attempt_count == 1 else attempt_state == "not-started")
            and installs == 1
            and restores == 1
            and attempt_count in {0, 1}
            and launches <= 1
            and shutdowns <= launches
            and record["rollback_verified"]
            and all(value is True for value in cleanup.values())
        )
    return (
        status == "rollback-blocked"
        and record["decision_reason"] in {"runtime.rollback-failed", "runtime.rollback-incomplete"}
        and attempt_state in {"started", "consumed", "not-started"}
        and installs in {0, 1}
        and restores in {0, 1}
        and not record["rollback_verified"]
    )


def validate_observation_record_v1(record: Mapping[str, Any]) -> bool:
    """Retained read-only validator for the archived Phase 21 v1 record."""
    return (
        isinstance(record, Mapping)
        and record.get("schema") == _OBSERVATION_SCHEMA_V1
        and _validate_observation_body(
            record, keys=_OBSERVATION_KEYS, allow_consumed_no_effect=False
        )
    )


def validate_observation_record_v2(record: Mapping[str, Any]) -> bool:
    """Validate the Phase 25 v2 record: v1 body plus the perceptual allowlist."""
    if not (
        isinstance(record, Mapping)
        and record.get("schema") == _OBSERVATION_SCHEMA_V2
        and _validate_observation_body(
            record, keys=_OBSERVATION_KEYS_V2, allow_consumed_no_effect=True
        )
    ):
        return False
    perceptual = record.get("perceptual")
    if not isinstance(perceptual, Mapping) or set(perceptual) != {
        "owner_confirmed",
        "screen_kind",
    }:
        return False
    if type(perceptual.get("owner_confirmed")) is not bool:
        return False
    screen_kind = perceptual.get("screen_kind")
    if screen_kind not in _PERCEPTUAL_SCREEN_KINDS:
        return False
    visible_screen = record["signals"]["visible_screen"]
    if perceptual["owner_confirmed"] and (
        visible_screen != "observed" or screen_kind != "game-authored"
    ):
        return False
    if screen_kind == "game-authored" and visible_screen != "observed":
        return False
    # The success gate cannot accept a blank, backdrop, not-established or
    # unknown frame as a visible first screen: only game-authored may observe it.
    if screen_kind != "game-authored" and visible_screen == "observed":
        return False
    if record["status"] in {"blocked", "refused", "unknown", "invalid"} and (
        perceptual["owner_confirmed"] is not False or screen_kind != "not-established"
    ):
        return False
    # A run-stage success requires the owner-confirmed, game-authored frame; a
    # visible screen without that confirmation cannot be an eligible record.
    if record["stage"] == "run" and record["status"] == "eligible" and (
        perceptual["owner_confirmed"] is not True or screen_kind != "game-authored"
    ):
        return False
    return True


def validate_observation_record(record: Mapping[str, Any]) -> bool:
    """Dispatch to the validator named by the record's own schema version."""
    if not isinstance(record, Mapping):
        return False
    schema = record.get("schema")
    if schema == _OBSERVATION_SCHEMA_V1:
        return validate_observation_record_v1(record)
    if schema == _OBSERVATION_SCHEMA_V2:
        return validate_observation_record_v2(record)
    return False


def _receipt_status(result: Mapping[str, Any]) -> dict[str, Any]:
    decision = result.get("decision")
    if decision == "refused":
        status = "refused"
    elif decision == "unknown":
        status = "unknown"
    elif decision == "blocked":
        status = "blocked"
    else:
        status = "invalid"
    return _record(status, str(result.get("reason", "scene-receipt-invalid")))


def _validate_root_and_inputs(
    root: Path,
    inputs: Mapping[str, Any],
    *,
    destination_parent_fd: int | None = None,
) -> dict[str, Any]:
    identities = inputs.get("identities")
    if not isinstance(identities, Mapping) or not _root_is_safe(root, str(identities.get("checkout_marker", ""))):
        raise _TransactionFailure("runtime.root-invalid")
    destination_value = inputs.get("destination")
    expected_parent = inputs.get("destination_parent_identity")
    try:
        destination_path = Path(destination_value)
        if not destination_path.is_absolute() or destination_path.name in {"", ".", ".."}:
            raise _TransactionFailure("runtime.identity-changed")
        parent_identity = trusted_directory_identity(destination_path.parent)
        if not isinstance(expected_parent, Mapping) or dict(expected_parent) != parent_identity:
            raise _TransactionFailure("runtime.identity-changed")
        if destination_parent_fd is not None:
            _check_pinned_directory(destination_path.parent, expected_parent, destination_parent_fd)
    except (OSError, TypeError, ValueError) as exc:
        raise _TransactionFailure("runtime.identity-changed") from exc
    paths: dict[str, tuple[Path, bytes, dict[str, Any]]] = {}
    for name in ("candidate", "destination", "image_snapshot", "task_config", "executable"):
        expected = inputs.get(name + "_identity")
        paths[name] = _file_identity(
            inputs.get(name),
            expected if name != "destination" else None,
            directory_fd=destination_parent_fd if name == "destination" else None,
        )
    destination = paths["destination"][0]
    candidate = paths["candidate"][0]
    if candidate == destination or not _resolve_trusted_path(candidate).is_relative_to(_resolve_trusted_path(root)):
        raise _TransactionFailure("runtime.candidate-invalid")
    if not _resolve_trusted_path(paths["image_snapshot"][0]).is_relative_to(_resolve_trusted_path(root)):
        raise _TransactionFailure("runtime.identity-changed")
    if not _resolve_trusted_path(paths["task_config"][0]).is_relative_to(_resolve_trusted_path(root)):
        raise _TransactionFailure("runtime.identity-changed")
    executable = paths["executable"][0]
    executable_resolved = _resolve_trusted_path(executable)
    if (
        not executable.is_absolute()
        or str(executable) != str(executable_resolved)
        or not (paths["executable"][2]["mode"] & 0o111)
    ):
        raise _TransactionFailure("runtime.identity-changed")
    expected_dest = inputs.get("destination_identity")
    if paths["destination"][2]["uid"] != os.getuid():
        raise _TransactionFailure("runtime.identity-changed")
    if paths["destination"][2]["nlink"] != 1:
        raise _TransactionFailure("runtime.identity-changed")
    if not isinstance(expected_dest, Mapping) or dict(expected_dest) != {
        "size": paths["destination"][2]["size"],
        "sha256": paths["destination"][2]["sha256"],
    }:
        raise _TransactionFailure("runtime.identity-changed")
    expected_route = inputs.get("route_expected")
    if not isinstance(expected_route, Mapping):
        raise _TransactionFailure("runtime.route-unverified")
    try:
        raw_route_config = expected_route.get("task_config", "")
        raw_route_executable = expected_route.get("task_executable", "")
        route_config = _resolve_trusted_path(raw_route_config)
        route_executable = _resolve_trusted_path(raw_route_executable)
    except (OSError, RuntimeError, ValueError, _TransactionFailure):
        raise _TransactionFailure("runtime.identity-changed")
    if (
        str(raw_route_config) != str(route_config)
        or str(raw_route_executable) != str(route_executable)
        or route_config != _resolve_trusted_path(paths["task_config"][0])
        or route_executable != executable_resolved
    ):
        raise _TransactionFailure("runtime.identity-changed")
    return paths


def _owner_process_absent(inventory: Mapping[str, Any], expected: Mapping[str, Any]) -> bool:
    """True only when the inventory is well-formed and the owner pid is gone."""
    if not isinstance(inventory, Mapping) or not isinstance(expected, Mapping):
        return False
    processes = inventory.get("processes")
    owner_pid = expected.get("owner_pid")
    if not isinstance(processes, list) or type(owner_pid) is not int or owner_pid <= 0:
        return False
    return not any(
        isinstance(row, Mapping) and row.get("pid") == owner_pid for row in processes
    )


def _guard(
    root: Path,
    inputs: Mapping[str, Any],
    boundaries: Mapping[str, Any],
    initial_destination: Mapping[str, Any],
    destination_parent_fd: int,
    *,
    attempt_started: bool = False,
) -> dict[str, Any]:
    if not _root_is_safe(root, str(inputs.get("identities", {}).get("checkout_marker", ""))):
        raise _TransactionFailure("runtime.root-invalid")
    owner_config_fields = (
        "owner_config_path",
        "owner_config_identity",
        "owner_core_directory",
    )
    owner_config_values = [inputs.get(key) for key in owner_config_fields]
    if any(value is not None for value in owner_config_values):
        config_path, config_identity, core_directory = owner_config_values
        config_guard = boundaries.get("owner_config_guard")
        if (
            not isinstance(config_path, str)
            or not Path(config_path).is_absolute()
            or not isinstance(config_identity, Mapping)
            or config_identity.get("path") != config_path
            or not isinstance(core_directory, str)
            or not Path(core_directory).is_absolute()
            or not callable(config_guard)
        ):
            raise _TransactionFailure("runtime.identity-changed")
        try:
            config_unchanged = config_guard(config_path, config_identity, core_directory) is True
        except Exception:
            config_unchanged = False
        if not config_unchanged:
            raise _TransactionFailure("runtime.identity-changed")
    receipt = evaluate_receipts(root, inputs["identities"])
    if receipt.get("decision") != "eligible":
        raise _TransactionFailure(str(receipt.get("reason", "scene-receipt-invalid")))
    inventory_source = boundaries.get("inventory")
    if not callable(inventory_source):
        raise _TransactionFailure("runtime.inventory-unavailable")
    try:
        inventory = inventory_source()
    except Exception as exc:  # injected host boundary failures are refusals
        raise _TransactionFailure("runtime.inventory-unavailable") from exc
    route = validate_owner_route(inventory, inputs["route_expected"])
    if not route["eligible"]:
        # An owner that disappears after the attempt started consumes the
        # attempt instead of surfacing a generic route failure.  It is never
        # retried, and the rollback path still restores the exact backup.
        if (
            attempt_started
            and route.get("reason") == "runtime.route-unverified"
            and _owner_process_absent(inventory, inputs.get("route_expected"))
        ):
            raise _TransactionFailure("runtime.attempt-consumed")
        raise _TransactionFailure(route["reason"])
    for name in ("candidate", "image_snapshot", "task_config", "executable"):
        _file_identity(inputs[name], inputs[name + "_identity"])
    destination_path = Path(inputs["destination"])
    _check_pinned_directory(
        destination_path.parent, inputs["destination_parent_identity"], destination_parent_fd
    )
    _, _, dest_identity = _file_identity(destination_path, directory_fd=destination_parent_fd)
    identity_fields = ("size", "sha256") + tuple(
        key for key in ("mode", "uid", "gid", "mtime_ns", "dev", "ino") if key in initial_destination
    )
    if any(dest_identity.get(key) != initial_destination.get(key) for key in identity_fields):
        raise _TransactionFailure("runtime.identity-changed")
    return receipt


def _preserve_backup(root: Path, destination: Path, original: bytes, metadata: Mapping[str, Any]) -> tuple[Path, Path]:
    backup = root / ".phase21-original-backup"
    journal = root / ".phase21-journal.json"
    _write_exclusive(backup, original)
    if backup.read_bytes() != original or _digest(backup.read_bytes()) != metadata["sha256"]:
        raise _TransactionFailure("runtime.rollback-failed")
    _atomic_json(
        journal,
        {
            "version": 1,
            "destination": str(destination),
            "backup": backup.name,
            "size": metadata["size"],
            "sha256": metadata["sha256"],
            "mode": metadata["mode"],
            "uid": metadata["uid"],
            "gid": metadata["gid"],
            "atime_ns": metadata["atime_ns"],
            "mtime_ns": metadata["mtime_ns"],
        },
    )
    return backup, journal


def _valid_recovery_journal(
    entry: Any, backup: Path, destination: Path | None = None
) -> bool:
    """Validate untrusted recovery metadata before passing values to OS calls."""
    expected_keys = {
        "version",
        "destination",
        "backup",
        "size",
        "sha256",
        "mode",
        "uid",
        "gid",
        "atime_ns",
        "mtime_ns",
    }
    if type(entry) is not dict or set(entry) not in (expected_keys, expected_keys | {"terminal"}):
        return False
    uid_max = (1 << (ctypes.sizeof(ctypes.c_uint32) * 8)) - 2
    gid_max = uid_max
    signed_ns_min = -(1 << (ctypes.sizeof(ctypes.c_int64) * 8 - 1))
    signed_ns_max = (1 << (ctypes.sizeof(ctypes.c_int64) * 8 - 1)) - 1
    signed_file_size_max = signed_ns_max
    if (
        type(entry["version"]) is not int
        or entry["version"] != 1
        or type(entry["destination"]) is not str
        or destination is not None and entry["destination"] != str(destination)
        or type(entry["backup"]) is not str
        or entry["backup"] != backup.name
        or type(entry["sha256"]) is not str
        or re.fullmatch(r"[0-9a-f]{64}", entry["sha256"]) is None
        or type(entry["size"]) is not int
        or not 0 <= entry["size"] <= signed_file_size_max
        or type(entry["uid"]) is not int
        or not 0 <= entry["uid"] <= uid_max
        or type(entry["gid"]) is not int
        or not 0 <= entry["gid"] <= gid_max
        or type(entry["mode"]) is not int
        or not 0 <= entry["mode"] <= 0o7777
        or type(entry["atime_ns"]) is not int
        or not signed_ns_min <= entry["atime_ns"] <= signed_ns_max
        or type(entry["mtime_ns"]) is not int
        or not signed_ns_min <= entry["mtime_ns"] <= signed_ns_max
    ):
        return False
    if "terminal" in entry and entry["terminal"] is not None and not _valid_terminal_identity(entry["terminal"]):
        return False
    return True


def _valid_terminal_identity(value: Any) -> bool:
    """Validate the durable identity that authorizes finishing journal cleanup."""
    keys = {"state", "size", "sha256", "uid", "gid", "mode", "mtime_ns", "dev", "ino"}
    uid_max = (1 << (ctypes.sizeof(ctypes.c_uint32) * 8)) - 2
    signed_ns_min = -(1 << (ctypes.sizeof(ctypes.c_int64) * 8 - 1))
    signed_ns_max = (1 << (ctypes.sizeof(ctypes.c_int64) * 8 - 1)) - 1
    if type(value) is not dict or set(value) != keys:
        return False
    return (
        type(value["state"]) is str
        and value["state"] in {"restored-original", "installed-candidate"}
        and type(value["size"]) is int
        and 0 <= value["size"] <= signed_ns_max
        and type(value["sha256"]) is str
        and re.fullmatch(r"[0-9a-f]{64}", value["sha256"]) is not None
        and type(value["uid"]) is int
        and 0 <= value["uid"] <= uid_max
        and type(value["gid"]) is int
        and 0 <= value["gid"] <= uid_max
        and type(value["mode"]) is int
        and 0 <= value["mode"] <= 0o7777
        and type(value["mtime_ns"]) is int
        and signed_ns_min <= value["mtime_ns"] <= signed_ns_max
        and type(value["dev"]) is int
        and 0 <= value["dev"] <= signed_ns_max
        and type(value["ino"]) is int
        and 0 <= value["ino"] <= signed_ns_max
    )


def _terminal_identity(
    state: str,
    destination: Path,
    destination_parent_fd: int,
) -> dict[str, Any]:
    if state not in {"restored-original", "installed-candidate"}:
        raise _TransactionFailure("runtime.rollback-failed")
    _path, _data, actual = _file_identity(destination, directory_fd=destination_parent_fd)
    terminal = {
        "state": state,
        "size": actual["size"],
        "sha256": actual["sha256"],
        "uid": actual["uid"],
        "gid": actual["gid"],
        "mode": actual["mode"],
        "mtime_ns": actual["mtime_ns"],
        "dev": actual["dev"],
        "ino": actual["ino"],
    }
    if not _valid_terminal_identity(terminal):
        raise _TransactionFailure("runtime.rollback-failed")
    return terminal


def _terminal_matches_destination(
    terminal: Any,
    destination: Path,
    destination_parent_fd: int,
) -> bool:
    if not _valid_terminal_identity(terminal):
        return False
    try:
        actual = _terminal_identity(str(terminal["state"]), destination, destination_parent_fd)
    except (OSError, OverflowError, TypeError, ValueError, _TransactionFailure):
        return False
    return actual == terminal


def _restore_backup(
    backup: Path,
    journal: Path,
    destination: Path,
    boundaries: Mapping[str, Any],
    *,
    destination_parent_fd: int | None = None,
    expected_parent_identity: Mapping[str, Any] | None = None,
) -> bool:
    own_parent_fd = destination_parent_fd is None
    stage_fd = -1
    stage_name = ""
    try:
        if destination_parent_fd is None:
            identity = trusted_directory_identity(destination.parent)
            destination_parent_fd = _open_trusted_directory(destination.parent, identity)
            expected_parent_identity = identity
        if expected_parent_identity is None:
            return False
        _check_pinned_directory(destination.parent, expected_parent_identity, destination_parent_fd)
        entry = _json_no_duplicates(_decode_utf8(journal))
        if not _valid_recovery_journal(entry, backup, destination):
            return False
        backup_info = backup.lstat()
        if not stat.S_ISREG(backup_info.st_mode) or stat.S_ISLNK(backup_info.st_mode):
            return False
        data = backup.read_bytes()
        if len(data) != entry["size"] or _digest(data) != entry["sha256"]:
            return False
        stage_fd, stage_name = _create_stage_file(destination_parent_fd, ".phase21-restore-")
        stage = destination.parent / stage_name
        try:
            with os.fdopen(stage_fd, "wb", closefd=False) as stream:
                stream.write(data)
                stream.flush()
                os.fsync(stream.fileno())
            # Ownership is applied to the private stage before replacement. If
            # the saved group cannot be restored, leave the destination intact.
            os.fchown(stage_fd, entry["uid"], entry["gid"])
            os.fchmod(stage_fd, entry["mode"])
            stage_info = os.fstat(stage_fd)
            if (
                not stat.S_ISREG(stage_info.st_mode)
                or stage_info.st_uid != entry["uid"]
                or stage_info.st_gid != entry["gid"]
                or stat.S_IMODE(stage_info.st_mode) != entry["mode"]
            ):
                return False
            restore = boundaries.get("restore", os.replace)
            _check_pinned_directory(destination.parent, expected_parent_identity, destination_parent_fd)
            _replace_in_pinned_directory(
                stage_name, destination.name, destination_parent_fd, stage, destination, restore
            )
            _check_pinned_directory(destination.parent, expected_parent_identity, destination_parent_fd)
        finally:
            if stage_fd >= 0:
                closing_fd = stage_fd
                stage_fd = -1
                os.close(closing_fd)
            _unlink_entry(destination_parent_fd, stage_name)
        _restored_path, restored_data, restored_info = _file_identity(
            destination, directory_fd=destination_parent_fd
        )
        if (
            restored_info["uid"] != entry["uid"]
            or restored_info["gid"] != entry["gid"]
            or restored_info["mode"] != entry["mode"]
            or len(restored_data) != entry["size"]
            or _digest(restored_data) != entry["sha256"]
        ):
            return False
        os.utime(destination.name, ns=(entry["atime_ns"], entry["mtime_ns"]), dir_fd=destination_parent_fd, follow_symlinks=False)
        restored_fd = os.open(
            destination.name,
            os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_CLOEXEC", 0),
            dir_fd=destination_parent_fd,
        )
        try:
            os.fsync(restored_fd)
        finally:
            os.close(restored_fd)
        os.fsync(destination_parent_fd)
        _check_pinned_directory(destination.parent, expected_parent_identity, destination_parent_fd)
        info = os.stat(destination.name, dir_fd=destination_parent_fd, follow_symlinks=False)
        return (
            stat.S_ISREG(info.st_mode)
            and info.st_uid == entry["uid"]
            and info.st_gid == entry["gid"]
            and stat.S_IMODE(info.st_mode) == entry["mode"]
            and info.st_atime_ns == entry["atime_ns"]
            and info.st_mtime_ns == entry["mtime_ns"]
            and info.st_size == entry["size"]
            and len(restored_data) == entry["size"]
            and _digest(restored_data) == entry["sha256"]
        )
    except (KeyboardInterrupt, OSError, OverflowError, KeyError, TypeError, ValueError, _InvalidReceipt, _TransactionFailure):
        return False
    finally:
        if stage_fd >= 0:
            closing_fd = stage_fd
            stage_fd = -1
            os.close(closing_fd)
        if own_parent_fd and destination_parent_fd is not None:
            os.close(destination_parent_fd)


def _cleanup_journal(
    backup: Path,
    journal: Path,
    destination: Path,
    *,
    terminal_state: str | None,
    destination_parent_fd: int | None = None,
    expected_parent_identity: Mapping[str, Any] | None = None,
    expected_destination: Mapping[str, Any] | None = None,
    boundary: Any = None,
) -> bool:
    """Durably mark a verified destination before restartable recovery deletion."""
    own_destination_fd = destination_parent_fd is None
    transaction_directory_fd = -1
    try:
        if backup.parent != journal.parent or destination.name in {"", ".", ".."}:
            return False
        if destination_parent_fd is None:
            expected_parent_identity = trusted_directory_identity(destination.parent)
            destination_parent_fd = _open_trusted_directory(destination.parent, expected_parent_identity)
        if expected_parent_identity is None:
            return False
        _check_pinned_directory(destination.parent, expected_parent_identity, destination_parent_fd)
        transaction_directory_fd = os.open(
            journal.parent,
            os.O_RDONLY | getattr(os, "O_DIRECTORY", 0) | getattr(os, "O_NOFOLLOW", 0),
        )
        transaction_dir = os.fstat(transaction_directory_fd)
        if (
            not stat.S_ISDIR(transaction_dir.st_mode)
            or transaction_dir.st_uid != os.getuid()
            or stat.S_IMODE(transaction_dir.st_mode) & 0o077
        ):
            return False

        journal_fd = os.open(
            journal.name,
            os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_CLOEXEC", 0),
            dir_fd=transaction_directory_fd,
        )
        try:
            journal_info = os.fstat(journal_fd)
            if (
                not stat.S_ISREG(journal_info.st_mode)
                or journal_info.st_uid != os.getuid()
                or stat.S_IMODE(journal_info.st_mode) & 0o077
                or journal_info.st_size > _MAX_RECEIPT_BYTES
            ):
                return False
            journal_bytes = bytearray()
            while len(journal_bytes) <= _MAX_RECEIPT_BYTES:
                block = os.read(journal_fd, min(65536, _MAX_RECEIPT_BYTES + 1 - len(journal_bytes)))
                if not block:
                    break
                journal_bytes.extend(block)
            if len(journal_bytes) > _MAX_RECEIPT_BYTES:
                return False
            entry = _json_no_duplicates(bytes(journal_bytes).decode("utf-8", errors="strict"))
        finally:
            os.close(journal_fd)

        if not _valid_recovery_journal(entry, backup, destination):
            return False
        prior_terminal = entry.get("terminal")
        if prior_terminal is not None and not _terminal_matches_destination(
            prior_terminal, destination, destination_parent_fd
        ):
            return False
        try:
            backup_info = os.stat(
                backup.name, dir_fd=transaction_directory_fd, follow_symlinks=False
            )
        except FileNotFoundError:
            backup_info = None
        if backup_info is not None:
            if (
                not stat.S_ISREG(backup_info.st_mode)
                or backup_info.st_uid != os.getuid()
                or stat.S_IMODE(backup_info.st_mode) & 0o077
            ):
                return False
            _backup_path, backup_data, _backup_identity = _file_identity(
                backup, directory_fd=transaction_directory_fd
            )
            if len(backup_data) != entry["size"] or _digest(backup_data) != entry["sha256"]:
                return False
        if terminal_state is not None:
            if prior_terminal is not None and prior_terminal["state"] != terminal_state:
                return False
            if prior_terminal is None:
                if backup_info is None:
                    return False
                terminal = _terminal_identity(terminal_state, destination, destination_parent_fd)
                if expected_destination is not None and any(
                    terminal.get(key) != expected_destination.get(key) for key in ("size", "sha256")
                ):
                    return False
                if terminal_state == "restored-original" and any(
                    terminal.get(key) != entry.get(key)
                    for key in ("size", "sha256", "uid", "gid", "mode", "mtime_ns")
                ):
                    return False
                entry = dict(entry)
                entry["terminal"] = terminal
                _atomic_json(journal, entry)
                if callable(boundary):
                    boundary("after-terminal-persist")
                prior_terminal = terminal
        if not _valid_terminal_identity(prior_terminal):
            return False
        if terminal_state is not None and prior_terminal["state"] != terminal_state:
            return False
        if expected_destination is not None and any(
            prior_terminal.get(key) != expected_destination.get(key) for key in ("size", "sha256")
        ):
            return False
        if prior_terminal["state"] == "restored-original" and any(
            prior_terminal.get(key) != entry.get(key)
            for key in ("size", "sha256", "uid", "gid", "mode", "mtime_ns")
        ):
            return False
        _check_pinned_directory(destination.parent, expected_parent_identity, destination_parent_fd)
        if not _terminal_matches_destination(prior_terminal, destination, destination_parent_fd):
            return False

        if backup_info is not None:
            os.unlink(backup.name, dir_fd=transaction_directory_fd)
            if callable(boundary):
                boundary("after-backup-unlink")
            os.fsync(transaction_directory_fd)
            if callable(boundary):
                boundary("after-backup-fsync")
        try:
            os.unlink(journal.name, dir_fd=transaction_directory_fd)
        except FileNotFoundError:
            pass
        if callable(boundary):
            boundary("after-journal-unlink")
        os.fsync(transaction_directory_fd)
        if callable(boundary):
            boundary("after-journal-fsync")
        return True
    except (KeyboardInterrupt, OSError, OverflowError, TypeError, ValueError, UnicodeError, _InvalidReceipt, _TransactionFailure):
        return False
    except Exception:
        return False
    finally:
        if transaction_directory_fd >= 0:
            os.close(transaction_directory_fd)
        if own_destination_fd and destination_parent_fd is not None:
            os.close(destination_parent_fd)


def _child_has_exited(child: Any, boundaries: Mapping[str, Any]) -> bool:
    reaped = boundaries.get("child_reaped")
    if not callable(reaped):
        return False
    try:
        return reaped(child) is True
    except (Exception, KeyboardInterrupt):
        return False


def _shutdown_and_reap(child: Any, boundaries: Mapping[str, Any]) -> tuple[bool, int]:
    """Stop only an attributable child and require the boundary to confirm it exited."""
    if _child_has_exited(child, boundaries):
        return True, 0
    child_check = boundaries.get("child_identity")
    shutdown = boundaries.get("shutdown")
    if not callable(child_check) or not callable(shutdown):
        return False, 0
    try:
        if not child_check(child):
            return False, 0
    except (Exception, KeyboardInterrupt):
        return False, 0
    try:
        shutdown_result = shutdown(child)
    except (Exception, KeyboardInterrupt):
        return False, 1
    if shutdown_result is not True:
        return False, 1
    return _child_has_exited(child, boundaries), 1


def run_transaction(
    root: str | Path,
    inputs: Mapping[str, Any],
    boundaries: Mapping[str, Any],
) -> dict[str, Any]:
    """Run one guarded replacement and observation with exact fake/live recovery."""
    task_root = Path(root)
    if not isinstance(inputs, Mapping) or not isinstance(boundaries, Mapping):
        return _record("invalid", "runtime.root-invalid")
    identities = inputs.get("identities")
    if not isinstance(identities, Mapping) or not _root_is_safe(task_root, str(identities.get("checkout_marker", ""))):
        return _record("invalid", "runtime.root-invalid")

    lease = task_root / ".phase21-lease"
    owner = uuid.uuid4().hex
    lease_barrier = boundaries.get("lease_barrier")
    if callable(lease_barrier):
        try:
            lease_barrier()
        except KeyboardInterrupt:
            return _record("blocked", "runtime.cancelled")
        except Exception:
            return _record("blocked", "runtime.concurrent-or-locked")
    try:
        lease.mkdir(mode=0o700)
    except KeyboardInterrupt:
        return _record("blocked", "runtime.cancelled")
    except FileExistsError:
        return _record("blocked", "runtime.concurrent-or-locked")
    except OSError:
        return _record("blocked", "runtime.root-invalid")
    try:
        _write_exclusive(lease / "owner", (owner + "\n").encode("ascii"))
    except KeyboardInterrupt:
        _release_lease(lease, owner)
        return _record("blocked", "runtime.cancelled")
    except OSError:
        _release_lease(lease, owner)
        return _record("blocked", "runtime.concurrent-or-locked")

    lease_released = False

    def release_owned_lease() -> bool:
        nonlocal lease_released
        if _release_lease(lease, owner):
            lease_released = True
            return True
        return False

    install_calls = spawn_calls = shutdown_calls = restore_calls = 0
    child: Any = None
    backup: Path | None = None
    journal: Path | None = None
    installed = False
    destination_parent_fd = -1
    attempt = task_root / ".phase21-attempt.json"
    deadline_at: float | None = None
    clock = boundaries.get("monotonic", time.monotonic)

    def ensure_child_deadline() -> None:
        if deadline_at is None:
            return
        try:
            remaining = deadline_at - clock()
        except Exception as exc:
            raise _TransactionFailure("runtime.deadline", installed=True, child=child) from exc
        if remaining <= 0:
            raise _TransactionFailure("runtime.deadline", installed=True, child=child)

    def cleanup_journal(
        terminal_state: str | None = None,
        expected_destination: Mapping[str, Any] | None = None,
    ) -> bool:
        if backup is None or journal is None:
            return False
        return _cleanup_journal(
            backup,
            journal,
            Path(inputs.get("destination", "")),
            terminal_state=terminal_state,
            destination_parent_fd=destination_parent_fd if destination_parent_fd >= 0 else None,
            expected_parent_identity=inputs.get("destination_parent_identity"),
            expected_destination=expected_destination,
            boundary=boundaries.get("cleanup_boundary"),
        )

    def invoke_child_boundary(name: str, callback: Any) -> Any:
        ensure_child_deadline()
        deadline_callback = boundaries.get(name + "_deadline")
        try:
            if callable(deadline_callback):
                result = deadline_callback(child, deadline_at)
            else:
                result = callback(child)
        except _TransactionFailure:
            raise
        except Exception:
            ensure_child_deadline()
            raise
        ensure_child_deadline()
        return result

    try:
        destination_path = Path(inputs.get("destination", ""))
        destination_parent_fd = _open_trusted_directory(
            destination_path.parent, inputs.get("destination_parent_identity")
        )
        # Recover an interrupted install before refusing a repeated attempt.
        journal_path = task_root / ".phase21-journal.json"
        backup_path = task_root / ".phase21-original-backup"
        journal_present = journal_path.exists() or journal_path.is_symlink()
        backup_present = backup_path.exists() or backup_path.is_symlink()
        if journal_present or backup_present:
            if not journal_present:
                return _record("rollback-blocked", "runtime.rollback-failed")
            journal = journal_path
            backup = backup_path
            try:
                journal_value = _json_no_duplicates(_decode_utf8(journal_path))
                if not _valid_recovery_journal(journal_value, backup_path, destination_path):
                    return _record("rollback-blocked", "runtime.rollback-failed")
                prior_destination = Path(journal_value["destination"])
                requested_destination = Path(inputs.get("destination", ""))
                requested_resolved = _resolve_trusted_path(requested_destination)
                prior_resolved = _resolve_trusted_path(prior_destination)
                _check_pinned_directory(
                    requested_destination.parent,
                    inputs["destination_parent_identity"],
                    destination_parent_fd,
                )
                prior_info = os.stat(
                    prior_destination.name,
                    dir_fd=destination_parent_fd,
                    follow_symlinks=False,
                )
            except (KeyError, TypeError, ValueError, OverflowError, OSError, RuntimeError, _InvalidReceipt, _TransactionFailure):
                return _record("rollback-blocked", "runtime.rollback-failed")
            if (
                not requested_destination.is_absolute()
                or requested_resolved != prior_resolved
                or not stat.S_ISREG(prior_info.st_mode)
                or stat.S_ISLNK(prior_info.st_mode)
                or prior_info.st_uid != os.getuid()
            ):
                return _record("rollback-blocked", "runtime.rollback-failed")
            completed_attempt = None
            attempt_present = attempt.exists() or attempt.is_symlink()
            if attempt_present:
                try:
                    attempt_bytes = _read_bounded(attempt, 4096)
                    if attempt_bytes != b"started\n":
                        completed_attempt = _json_no_duplicates(attempt_bytes.decode("utf-8", errors="strict"))
                except (OSError, UnicodeError, _InvalidReceipt):
                    return _record("rollback-blocked", "runtime.rollback-failed")
            if completed_attempt is not None and (
                type(completed_attempt) is not dict
                or set(completed_attempt) not in (
                    {"state", "version", "installed_size", "installed_sha256"},
                    {"state", "version"},
                )
            ):
                return _record("rollback-blocked", "runtime.rollback-failed")
            terminal = journal_value.get("terminal")
            terminal_cleanup_finished = False
            if terminal is not None:
                if not _terminal_matches_destination(terminal, prior_destination, destination_parent_fd):
                    return _record("rollback-blocked", "runtime.rollback-failed")
                if terminal["state"] == "installed-candidate":
                    if (
                        not isinstance(completed_attempt, dict)
                        or completed_attempt.get("state") != "completed"
                        or type(completed_attempt.get("version")) is not int
                        or completed_attempt["version"] != 1
                        or type(completed_attempt.get("installed_size")) is not int
                        or completed_attempt["installed_size"] != terminal["size"]
                        or completed_attempt.get("installed_sha256") != terminal["sha256"]
                    ):
                        return _record("rollback-blocked", "runtime.rollback-failed")
                    expected_terminal = {
                        "size": completed_attempt["installed_size"],
                        "sha256": completed_attempt["installed_sha256"],
                    }
                    if not cleanup_journal(expected_destination=expected_terminal):
                        return _record("rollback-blocked", "runtime.rollback-failed")
                    return _record("blocked", "runtime.attempt-consumed")
                if isinstance(completed_attempt, dict) and completed_attempt.get("state") == "completed":
                    return _record("rollback-blocked", "runtime.rollback-failed")
                if attempt_present:
                    try:
                        _atomic_json(attempt, {"state": "consumed", "version": 1})
                    except (KeyboardInterrupt, OSError):
                        return _record("rollback-blocked", "runtime.rollback-failed")
                if not cleanup_journal():
                    return _record("rollback-blocked", "runtime.rollback-failed")
                if attempt_present:
                    return _record("blocked", "runtime.attempt-consumed")
                terminal_cleanup_finished = True
            elif not backup_present:
                return _record("rollback-blocked", "runtime.rollback-failed")
            if not terminal_cleanup_finished and isinstance(completed_attempt, dict) and completed_attempt.get("state") == "completed":
                if (
                    set(completed_attempt) != {"state", "version", "installed_size", "installed_sha256"}
                    or type(completed_attempt.get("version")) is not int
                    or completed_attempt["version"] != 1
                    or type(completed_attempt.get("installed_size")) is not int
                ):
                    return _record("rollback-blocked", "runtime.rollback-failed")
                try:
                    _path, installed_data, _installed_identity = _file_identity(
                        prior_destination, directory_fd=destination_parent_fd
                    )
                except (OSError, _TransactionFailure):
                    return _record("rollback-blocked", "runtime.rollback-failed")
                if (
                    completed_attempt["installed_size"] != len(installed_data)
                    or completed_attempt.get("installed_sha256") != _digest(installed_data)
                ):
                    return _record("rollback-blocked", "runtime.rollback-failed")
                if not cleanup_journal(
                    "installed-candidate",
                    {"size": completed_attempt["installed_size"], "sha256": completed_attempt["installed_sha256"]},
                ):
                    return _record("rollback-blocked", "runtime.rollback-failed")
                return _record("blocked", "runtime.attempt-consumed")
            if not terminal_cleanup_finished and not _restore_backup(
                backup_path,
                journal_path,
                prior_destination,
                boundaries,
                destination_parent_fd=destination_parent_fd,
                expected_parent_identity=inputs["destination_parent_identity"],
            ):
                return _record("rollback-blocked", "runtime.rollback-failed")
            if not terminal_cleanup_finished:
                try:
                    _atomic_json(attempt, {"state": "consumed", "version": 1})
                except (KeyboardInterrupt, OSError):
                    return _record("rollback-blocked", "runtime.rollback-failed")
                if not cleanup_journal("restored-original"):
                    return _record("rollback-blocked", "runtime.rollback-failed")
        if attempt.exists() or attempt.is_symlink():
            return _record("blocked", "runtime.attempt-consumed")

        try:
            paths = _validate_root_and_inputs(
                task_root, inputs, destination_parent_fd=destination_parent_fd
            )
        except _TransactionFailure as failure:
            return _record("invalid", failure.reason)
        receipt = evaluate_receipts(task_root, identities)
        if receipt.get("decision") != "eligible":
            return _receipt_status(receipt)
        initial_destination = paths["destination"][2]
        _guard(task_root, inputs, boundaries, initial_destination, destination_parent_fd)
        candidate_data = paths["candidate"][1]
        destination = paths["destination"][0]
        original_data = paths["destination"][1]
        backup, journal = _preserve_backup(task_root, destination, original_data, initial_destination)
        after_backup = boundaries.get("after_backup")
        if callable(after_backup):
            try:
                after_backup()
            except TimeoutError as exc:
                raise _TransactionFailure("runtime.timeout") from exc
            except InterruptedError as exc:
                raise _TransactionFailure("runtime.cancelled") from exc
            except Exception as exc:
                raise _TransactionFailure("runtime.install-failed") from exc
        _check_pinned_directory(
            destination.parent, inputs["destination_parent_identity"], destination_parent_fd
        )
        stage_fd, stage_name = _create_stage_file(destination_parent_fd, ".phase21-stage-")
        stage = destination.parent / stage_name
        try:
            with os.fdopen(stage_fd, "wb", closefd=False) as stream:
                stream.write(candidate_data)
                stream.flush()
                os.fsync(stream.fileno())
            # Probe that the exact destination ownership can be preserved before
            # installing the candidate; do not rely on the parent's inherited GID.
            try:
                os.fchown(stage_fd, initial_destination["uid"], initial_destination["gid"])
            except OSError as exc:
                raise _TransactionFailure("runtime.install-failed") from exc
            os.fchmod(stage_fd, initial_destination["mode"])
            stage_info = os.fstat(stage_fd)
            if (
                not stat.S_ISREG(stage_info.st_mode)
                or stage_info.st_uid != initial_destination["uid"]
                or stage_info.st_gid != initial_destination["gid"]
                or stat.S_IMODE(stage_info.st_mode) != initial_destination["mode"]
            ):
                raise _TransactionFailure("runtime.install-failed")
            if not _release_lease_check(lease, owner):
                raise _TransactionFailure("runtime.lease-lost")
            before_install = boundaries.get("before_install")
            if callable(before_install):
                try:
                    before_install()
                except TimeoutError as exc:
                    raise _TransactionFailure("runtime.timeout") from exc
                except InterruptedError as exc:
                    raise _TransactionFailure("runtime.cancelled") from exc
                except Exception as exc:
                    raise _TransactionFailure("runtime.install-failed") from exc
            _guard(task_root, inputs, boundaries, initial_destination, destination_parent_fd)
            if not _release_lease_check(lease, owner):
                raise _TransactionFailure("runtime.lease-lost")
            installer = boundaries.get("replace", os.replace)
            install_calls += 1
            installed = True
            try:
                _check_pinned_directory(
                    destination.parent, inputs["destination_parent_identity"], destination_parent_fd
                )
                _replace_in_pinned_directory(
                    stage_name,
                    destination.name,
                    destination_parent_fd,
                    stage,
                    destination,
                    installer,
                )
            except TimeoutError as exc:
                raise _TransactionFailure("runtime.timeout", installed=True) from exc
            except InterruptedError as exc:
                raise _TransactionFailure("runtime.cancelled", installed=True) from exc
            except Exception as exc:
                raise _TransactionFailure("runtime.install-failed", installed=True) from exc
            installed_info = os.stat(
                destination.name,
                dir_fd=destination_parent_fd,
                follow_symlinks=False,
            )
            _installed_path, installed_data, _installed_identity = _file_identity(
                destination, directory_fd=destination_parent_fd
            )
            if (
                _entry_exists(destination_parent_fd, stage_name)
                or installed_data != candidate_data
                or not stat.S_ISREG(installed_info.st_mode)
                or stat.S_ISLNK(installed_info.st_mode)
                or installed_info.st_uid != initial_destination["uid"]
                or installed_info.st_gid != initial_destination["gid"]
                or stat.S_IMODE(installed_info.st_mode) != initial_destination["mode"]
            ):
                raise _TransactionFailure("runtime.install-failed", installed=True)
            os.fsync(destination_parent_fd)
            _check_pinned_directory(
                destination.parent, inputs["destination_parent_identity"], destination_parent_fd
            )
            after_install = boundaries.get("after_install")
            if callable(after_install):
                try:
                    after_install()
                except TimeoutError as exc:
                    raise _TransactionFailure("runtime.timeout", installed=True) from exc
                except InterruptedError as exc:
                    raise _TransactionFailure("runtime.cancelled", installed=True) from exc
                except Exception as exc:
                    raise _TransactionFailure("runtime.install-failed", installed=True) from exc
        except BaseException:
            _unlink_entry(destination_parent_fd, stage_name)
            raise
        finally:
            os.close(stage_fd)
        if not _release_lease_check(lease, owner):
            raise _TransactionFailure("runtime.lease-lost", installed=True)
        _guard(
            task_root,
            inputs,
            boundaries,
            {"size": len(candidate_data), "sha256": _digest(candidate_data)},
            destination_parent_fd,
            attempt_started=True,
        )
        if not _release_lease_check(lease, owner):
            raise _TransactionFailure("runtime.lease-lost", installed=True)
        # The started marker is durable before any child can be spawned.
        _write_exclusive(attempt, b"started\n")
        if not _release_lease_check(lease, owner):
            raise _TransactionFailure("runtime.lease-lost", installed=True)
        before_spawn = boundaries.get("before_spawn")
        if callable(before_spawn):
            try:
                before_spawn()
            except TimeoutError as exc:
                raise _TransactionFailure("runtime.timeout", installed=True) from exc
            except InterruptedError as exc:
                raise _TransactionFailure("runtime.cancelled", installed=True) from exc
            except Exception as exc:
                raise _TransactionFailure("runtime.install-failed", installed=True) from exc
        _guard(
            task_root,
            inputs,
            boundaries,
            {"size": len(candidate_data), "sha256": _digest(candidate_data)},
            destination_parent_fd,
            attempt_started=True,
        )
        if not _release_lease_check(lease, owner):
            raise _TransactionFailure("runtime.lease-lost", installed=True)
        _check_pinned_directory(
            destination.parent, inputs["destination_parent_identity"], destination_parent_fd
        )
        starter = boundaries.get("spawn_registered") or boundaries.get("spawn")
        if not callable(starter):
            raise _TransactionFailure("runtime.spawn-failed", installed=True)
        if not _release_lease_check(lease, owner):
            raise _TransactionFailure("runtime.lease-lost", installed=True)
        try:
            spawn_started_at = clock()
        except Exception as exc:
            raise _TransactionFailure("runtime.deadline", installed=True) from exc
        def register_spawned_child(spawned_child: Any) -> None:
            nonlocal child
            if child is not None and child is not spawned_child:
                raise _TransactionFailure("runtime.spawn-failed", installed=True, child=child)
            child = spawned_child

        try:
            if callable(boundaries.get("spawn_registered")):
                returned_child = starter(register_spawned_child)
                if child is None:
                    child = returned_child
                elif returned_child is not None and returned_child is not child:
                    raise _TransactionFailure("runtime.spawn-failed", installed=True, child=child)
            else:
                child = starter()
        except Exception as exc:
            if child is None:
                child = getattr(exc, "phase21_spawned_child", None)
            if isinstance(exc, _TransactionFailure):
                raise
            raise _TransactionFailure("runtime.spawn-failed", installed=True, child=child) from exc
        finally:
            spawn_calls += 1
        deadline_at = spawn_started_at + CHILD_OBSERVATION_SECONDS
        ensure_child_deadline()
        try:
            _check_pinned_directory(
                destination.parent, inputs["destination_parent_identity"], destination_parent_fd
            )
            ensure_child_deadline()
        except _TransactionFailure as exc:
            if exc.reason == "runtime.deadline":
                raise
            raise _TransactionFailure("runtime.identity-changed", installed=True, child=child) from exc
        child_check = boundaries.get("child_identity_deadline") or boundaries.get("child_identity")
        if not callable(child_check) or invoke_child_boundary("child_identity", child_check) is not True:
            raise _TransactionFailure("runtime.child-identity-changed", installed=True, child=child)
        task_route = boundaries.get("task_route_deadline") or boundaries.get("task_route")
        if not callable(task_route):
            raise _TransactionFailure("runtime.route-unverified", installed=True, child=child)
        try:
            route_verified = invoke_child_boundary("task_route", task_route) is True
        except _TransactionFailure:
            raise
        except Exception:
            route_verified = False
        if not route_verified:
            raise _TransactionFailure("runtime.route-unverified", installed=True, child=child)
        installed_module = boundaries.get("installed_module_deadline") or boundaries.get("installed_module")
        try:
            module_verified = callable(installed_module) and invoke_child_boundary("installed_module", installed_module) is True
        except _TransactionFailure:
            raise
        except Exception:
            module_verified = False
        if not module_verified:
            raise _TransactionFailure("runtime.identity-changed", installed=True, child=child)
        observer = boundaries.get("observe_deadline") or boundaries.get("observe")
        if not callable(observer):
            raise _TransactionFailure("runtime.observation-failed", installed=True, child=child)
        try:
            observed = invoke_child_boundary("observe", observer)
        except _TransactionFailure:
            raise
        except TimeoutError as exc:
            raise _TransactionFailure("runtime.timeout", installed=True, child=child) from exc
        except InterruptedError as exc:
            raise _TransactionFailure("runtime.cancelled", installed=True, child=child) from exc
        except Exception as exc:
            raise _TransactionFailure("runtime.observation-failed", installed=True, child=child) from exc
        if not isinstance(observed, Mapping) or set(observed) != set(SIGNALS):
            raise _TransactionFailure("runtime.observation-failed", installed=True, child=child)
        if any(value not in SIGNAL_VALUES for value in observed.values()):
            raise _TransactionFailure("runtime.observation-failed", installed=True, child=child)
        if observed["visible_screen"] != "observed":
            raise _TransactionFailure("runtime.deadline", installed=True, child=child)
        if observed["video"] != "observed" or observed["guest_progress"] != "observed":
            # A visible screen alone is not success: the machine must have made
            # progress and emitted a real-mode positive-byte video frame.
            raise _TransactionFailure("runtime.observation-failed", installed=True, child=child)
        if invoke_child_boundary("child_identity", child_check) is not True:
            raise _TransactionFailure("runtime.child-identity-changed", installed=True, child=child)
        try:
            module_verified = callable(installed_module) and invoke_child_boundary("installed_module", installed_module) is True
        except _TransactionFailure:
            raise
        except Exception:
            module_verified = False
        if not module_verified:
            raise _TransactionFailure("runtime.identity-changed", installed=True, child=child)
        shutdown = boundaries.get("shutdown")
        if not callable(shutdown):
            raise _TransactionFailure("runtime.child-identity-changed", installed=True, child=child)
        shutdown_calls += 1
        try:
            shutdown_result = shutdown(child)
        except Exception as exc:
            raise _TransactionFailure(
                "runtime.observation-failed", installed=True, child=child, signal_attempted=True
            ) from exc
        if shutdown_result is not True:
            raise _TransactionFailure(
                "runtime.observation-failed", installed=True, child=child, signal_attempted=True
            )
        if not _child_has_exited(child, boundaries):
            raise _TransactionFailure(
                "runtime.observation-failed", installed=True, child=child, signal_attempted=True
            )
        ensure_child_deadline()
        _guard(
            task_root,
            inputs,
            boundaries,
            {"size": len(candidate_data), "sha256": _digest(candidate_data)},
            destination_parent_fd,
            attempt_started=True,
        )
        before_lease_release = boundaries.get("before_lease_release")
        if callable(before_lease_release):
            try:
                before_lease_release()
            except Exception as exc:
                raise _TransactionFailure("runtime.lease-lost", installed=True, child=child) from exc
        _atomic_json(
            attempt,
            {
                "state": "completed",
                "version": 1,
                "installed_size": len(candidate_data),
                "installed_sha256": _digest(candidate_data),
            },
        )
        if not release_owned_lease():
            return _record(
                "rollback-blocked",
                "runtime.rollback-failed",
                install_calls=install_calls,
                spawn_calls=spawn_calls,
                shutdown_calls=shutdown_calls,
            )
        if not cleanup_journal(
            "installed-candidate", {"size": len(candidate_data), "sha256": _digest(candidate_data)}
        ):
            return _record(
                "rollback-blocked",
                "runtime.rollback-failed",
                install_calls=install_calls,
                spawn_calls=spawn_calls,
                shutdown_calls=shutdown_calls,
            )
        result = _record(
            "eligible",
            "none",
            install_calls=install_calls,
            spawn_calls=spawn_calls,
            shutdown_calls=shutdown_calls,
            signals=observed,
        )
        return result if validate_record(result) else _record("blocked", "runtime.observation-failed")
    except (_TransactionFailure, KeyboardInterrupt) as caught:
        if child is None:
            child = getattr(caught, "phase21_spawned_child", None)
        failure = (
            _TransactionFailure("runtime.cancelled", installed=installed, child=child)
            if isinstance(caught, KeyboardInterrupt)
            else caught
        )
        reason = failure.reason if failure.reason in REASONS else "runtime.observation-failed"
        child_cleanup_ok = True
        if failure.child is not None:
            if failure.signal_attempted:
                child_cleanup_ok = _child_has_exited(failure.child, boundaries)
            else:
                child_cleanup_ok, cleanup_shutdown_calls = _shutdown_and_reap(failure.child, boundaries)
                shutdown_calls += cleanup_shutdown_calls
        if not child_cleanup_ok:
            return _record(
                "rollback-blocked",
                "runtime.rollback-failed",
                install_calls=install_calls,
                spawn_calls=spawn_calls,
                shutdown_calls=shutdown_calls,
                restore_calls=restore_calls,
            )
        if failure.reason == "runtime.lease-lost" and not _release_lease_check(lease, owner):
            return _record(
                "rollback-blocked",
                "runtime.rollback-failed",
                install_calls=install_calls,
                spawn_calls=spawn_calls,
                shutdown_calls=shutdown_calls,
            )
        if installed and backup is not None and journal is not None:
            restore_calls += 1
            if _restore_backup(
                backup,
                journal,
                Path(inputs["destination"]),
                boundaries,
                destination_parent_fd=destination_parent_fd,
                expected_parent_identity=inputs["destination_parent_identity"],
            ):
                try:
                    if attempt.exists():
                        _atomic_json(attempt, {"state": "consumed", "version": 1})
                    else:
                        _atomic_json(attempt, {"state": "consumed", "version": 1})
                except (OSError, KeyboardInterrupt):
                    return _record(
                        "rollback-blocked",
                        "runtime.rollback-failed",
                        install_calls=install_calls,
                        spawn_calls=spawn_calls,
                        shutdown_calls=shutdown_calls,
                        restore_calls=restore_calls,
                    )
                if not release_owned_lease():
                    return _record(
                        "rollback-blocked",
                        "runtime.rollback-failed",
                        install_calls=install_calls,
                        spawn_calls=spawn_calls,
                        shutdown_calls=shutdown_calls,
                        restore_calls=restore_calls,
                    )
                if not cleanup_journal("restored-original"):
                    return _record(
                        "rollback-blocked",
                        "runtime.rollback-failed",
                        install_calls=install_calls,
                        spawn_calls=spawn_calls,
                        shutdown_calls=shutdown_calls,
                        restore_calls=restore_calls,
                    )
                result = _record(
                    "recovered",
                    reason,
                    install_calls=install_calls,
                    spawn_calls=spawn_calls,
                    shutdown_calls=shutdown_calls,
                    restore_calls=restore_calls,
                    rollback_verified=True,
                )
            else:
                result = _record(
                    "rollback-blocked",
                    "runtime.rollback-failed",
                    install_calls=install_calls,
                    spawn_calls=spawn_calls,
                    shutdown_calls=shutdown_calls,
                    restore_calls=restore_calls,
                )
            return result
        if not installed and backup is not None and journal is not None:
            try:
                current = Path(inputs["destination"])
                _check_pinned_directory(
                    current.parent, inputs["destination_parent_identity"], destination_parent_fd
                )
                _current_path, current_bytes, current_info = _file_identity(
                    current, directory_fd=destination_parent_fd
                )
                original = backup.read_bytes()
                journal_value = _json_no_duplicates(_decode_utf8(journal))
                if not _valid_recovery_journal(journal_value, backup, current):
                    raise _TransactionFailure("runtime.rollback-failed")
                original_unchanged = (
                    current_info["uid"] == journal_value["uid"]
                    and current_info["gid"] == journal_value["gid"]
                    and current_info["mode"] == journal_value["mode"]
                    and current_info["mtime_ns"] == journal_value["mtime_ns"]
                    and len(current_bytes) == journal_value["size"]
                    and _digest(current_bytes) == journal_value["sha256"]
                    and current_bytes == original
                )
            except (KeyboardInterrupt, OSError, OverflowError, KeyError, TypeError, ValueError, _InvalidReceipt, _TransactionFailure):
                original_unchanged = False
            if original_unchanged:
                if not cleanup_journal("restored-original"):
                    return _record(
                        "rollback-blocked",
                        "runtime.rollback-failed",
                        install_calls=install_calls,
                        spawn_calls=spawn_calls,
                    )
            else:
                return _record(
                    "rollback-blocked",
                    "runtime.rollback-failed",
                    install_calls=install_calls,
                    spawn_calls=spawn_calls,
                )
        return _record("blocked", reason, install_calls=install_calls, spawn_calls=spawn_calls)
    except (OSError, OverflowError, RuntimeError, ValueError, TypeError, KeyError) as failure:
        reason = "runtime.install-failed" if not installed else "runtime.rollback-failed"
        child_cleanup_ok = True
        if child is not None:
            child_cleanup_ok, cleanup_shutdown_calls = _shutdown_and_reap(child, boundaries)
            shutdown_calls += cleanup_shutdown_calls
        if not child_cleanup_ok:
            return _record(
                "rollback-blocked",
                "runtime.rollback-failed",
                install_calls=install_calls,
                spawn_calls=spawn_calls,
                shutdown_calls=shutdown_calls,
                restore_calls=restore_calls,
            )
        if installed and backup is not None and journal is not None:
            restore_calls += 1
            restored = _restore_backup(
                backup,
                journal,
                Path(inputs["destination"]),
                boundaries,
                destination_parent_fd=destination_parent_fd,
                expected_parent_identity=inputs["destination_parent_identity"],
            )
            if restored:
                try:
                    if attempt.exists():
                        _atomic_json(attempt, {"state": "consumed", "version": 1})
                    else:
                        _atomic_json(attempt, {"state": "consumed", "version": 1})
                except (OSError, KeyboardInterrupt):
                    return _record(
                        "rollback-blocked",
                        "runtime.rollback-failed",
                        install_calls=install_calls,
                        spawn_calls=spawn_calls,
                        shutdown_calls=shutdown_calls,
                        restore_calls=restore_calls,
                    )
                if not release_owned_lease():
                    return _record(
                        "rollback-blocked",
                        "runtime.rollback-failed",
                        install_calls=install_calls,
                        spawn_calls=spawn_calls,
                        shutdown_calls=shutdown_calls,
                        restore_calls=restore_calls,
                    )
                if not cleanup_journal("restored-original"):
                    return _record(
                        "rollback-blocked",
                        "runtime.rollback-failed",
                        install_calls=install_calls,
                        spawn_calls=spawn_calls,
                        shutdown_calls=shutdown_calls,
                        restore_calls=restore_calls,
                    )
                return _record(
                    "recovered",
                    reason,
                    install_calls=install_calls,
                    spawn_calls=spawn_calls,
                    shutdown_calls=shutdown_calls,
                    restore_calls=restore_calls,
                    rollback_verified=True,
                )
        return _record("rollback-blocked" if installed else "blocked", reason, install_calls=install_calls, spawn_calls=spawn_calls, restore_calls=restore_calls)
    finally:
        if destination_parent_fd >= 0:
            os.close(destination_parent_fd)
        if not lease_released:
            _release_lease(lease, owner)


def _release_lease_check(lease: Path, owner: str) -> bool:
    try:
        info = lease.lstat()
        marker = lease / "owner"
        marker_info = marker.lstat()
        return (
            stat.S_ISDIR(info.st_mode)
            and not stat.S_ISLNK(info.st_mode)
            and info.st_uid == os.getuid()
            and stat.S_IMODE(info.st_mode) == 0o700
            and stat.S_ISREG(marker_info.st_mode)
            and not stat.S_ISLNK(marker_info.st_mode)
            and marker.read_text(encoding="ascii") == owner + "\n"
        )
    except (KeyboardInterrupt, OSError, UnicodeError):
        return False
