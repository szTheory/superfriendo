#!/usr/bin/env python3
"""Guarded owner-local Phase 21 assessment and host-boundary helpers.

Only ``--run`` can reach the shared transaction. ``--assess`` is a read-only
content admission path; ``--verify-record`` reads the fixed tracked observation
and never starts an app, inventories the host, or touches an installed core.
Private request bytes and process/window details stay in task-owned scratch.
"""

from __future__ import annotations

import argparse
from contextlib import contextmanager
import ctypes
import fcntl
import hashlib
import json
import os
import plistlib
import pwd
import re
import selectors
import select
import shlex
import shutil
import signal
import stat
import struct
import subprocess
import sys
import tempfile
import time
import uuid
from pathlib import Path
from typing import Any, Callable, Mapping, Sequence

from phase21_transaction import (
    AREAS,
    SIGNALS,
    evaluate_receipts,
    run_transaction,
    validate_owner_route,
    validate_observation_record,
    validate_observation_record_v1,
    validate_observation_record_v2,
    validate_record,
    validate_route,
    _check_private_directory,
    _directory_acl_fingerprint,
    _open_private_directory,
    trusted_directory_identity,
)


REPO_ROOT = Path(__file__).resolve().parent.parent
OBSERVATION_PATH = REPO_ROOT / ".planning/phases/26-assessment-and-conditional-attempt/26-OBSERVATION.md"
# The v1.5 milestone archive moved the tracked Phase 26 observation record; the read-only regression
# test resolves this archived path when the unarchived write default is absent (mirrors ARCHIVED_OBSERVATION_PATH).
ARCHIVED_PHASE26_OBSERVATION_PATH = REPO_ROOT / ".planning/milestones/v1.5-phases/26-assessment-and-conditional-attempt/26-OBSERVATION.md"
ARCHIVED_OBSERVATION_PATH = REPO_ROOT / ".planning/milestones/v1.3-phases/21-close-owner-local-first-screen-evidence-debt/21-OBSERVATION.md"
OWNER_MARKER = "phase21-owner-smoke-v1"
MAX_REQUEST_BYTES = 64 * 1024
MAX_EVIDENCE_BYTES = 256 * 1024
CONFIRMATION_DEADLINE_SECONDS = 30.0
CONFIRMATION_PHRASE_TEMPLATE = "CONFIRM phase25-owner-trial {nonce}"
# Match phase21-admission.sh's private snapshot validator.  The extra byte is
# admitted to the probe only so the SNES parser can emit its typed over-cap
# refusal for the first byte beyond the 4 MiB profile limit.
MAX_IMAGE_BYTES = 4 * 1024 * 1024 + 1
MAX_PROCESS_BYTES = 8 * 1024 * 1024
MAX_PROCESS_ROWS = 100_000
MAX_WINDOW_BYTES = 2 * 1024 * 1024
MAX_LOG_BYTES = 16 * 1024 * 1024
HANDOFF_TTL_NS = 5 * 60 * 1_000_000_000
MAX_HANDOFF_BYTES = 16 * 1024
CONTENT_DEADLINE_SECONDS = 30.0
LOG_DRAIN_CONFIRMATION_RESERVE_SECONDS = 15.0
CHILD_STOP_SECONDS = 3.0
RETROARCH_BUNDLE_IDENTIFIERS = {"com.libretro.RetroArch", "com.libretro.dist.RetroArch"}
RETROARCH_TEAM_IDENTIFIERS = {"UK699V5ZS8"}
# The exact module identity recorded by the Phase 81 re-pin on the final v1.18
# tree. Provenance (source commit, build command, module and fixture hashes) is in
# docs/evidence/v1.18-module-repin.md. The pinned tree folds in the Phase 80
# fixes to the machine and the Phase 81 refusal of coprocessor cartridge headers;
# snapshot version 2 refuses save states from earlier builds. A candidate that
# does not carry this hash refuses with runtime.candidate-invalid before install,
# spawn or any owner effect. The superseded Phase 72
# (9e3d3f4129fa3fa0a8c085d84dc064de927bf10c504f33a9057c6263c238a065) pin, the
# Phase 65 (f50e3e6705527de84586ab29d54933923e4fb8365ba0be4ef0cb2b62d8e84bed)
# pin, the Phase 62
# (c434f9faf8a5279b46214224a0f75641689aeee1f5dffd3785857917184ae9e7) pin and the
# prior Phase 57 (7a35b390...), Phase 52 (ff7a7494...), Phase 48 (17ade559...),
# Phase 38 (3ab718b8...), Phase 33 (5f4db6c1...), Phase 29 (4ad83cf6...),
# Phase 25 (168e189c...) and Phase 19 (ee49f723...) pins are stale-hash refusal
# controls in checks/phase21_transaction_test.py.
TESTED_MODULE_SHA256 = "ce72b38b9e21a2a7e424f5e34e26c26010e4ee42650620144343ae15421ed95d"
TESTED_MODULE_NAME = "superfriendo_libretro.dylib"
# First-screen predicate. The model renders raw little-endian RGB565 (2 bytes
# per pixel, 256x224, stride width*2). The backdrop is the guest WRAM shadow
# $7E:1F4A that the Phase 29 producer reads through superfriendo_read_wram and carries in
# the export header; the classifier only compares against that supplied value.
# A frame is non-vacuous when it carries at least FIRST_SCREEN_MIN_DISTINCT_PIXELS
# distinct non-backdrop pixel values. A supplied forced-blank control that the
# frame matches also fails, but the production export path passes
# forced_blank=None, so that comparison does not run there. An all-backdrop
# frame, an empty or short frame and a flat fill all fail. A missing $7E:1F4A
# shadow surfaces as not-established because the producer refuses the export and
# the reader finds no valid file, not because the classifier detects it. The
# predicate proves the frame is non-vacuous relative to the supplied backdrop,
# not that an owner image authored it: a generic image that does not author
# $7E:1F4A can still classify game-authored when it carries enough distinct
# values (the 29-01 plan's OBS-04 limitation).
FIRST_SCREEN_PIXEL_FORMATS = {"rgb565": 2}
FIRST_SCREEN_MIN_DISTINCT_PIXELS = 8
FIRST_SCREEN_SCREEN_KINDS = frozenset({"game-authored", "blank", "backdrop", "not-established"})
# Task-owned frame export produced by the exact module (Phase 29). The file is a
# 32-byte header (8-byte magic plus six little-endian uint32 fields: version,
# width, height, stride, format, backdrop) followed by 256x224 little-endian
# RGB565 bytes, 512-byte stride. The total is 32 + 114688 = 114720 bytes. The
# harness creates the path under its private root, passes it to the child through
# an explicit environment copy, and reads it back through a strict custody reader.
SCREEN_FRAME_EXPORT_ENV = "SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565"
SCREEN_FRAME_EXPORT_HEADER_BYTES = 32
SCREEN_FRAME_EXPORT_WIDTH = 256
SCREEN_FRAME_EXPORT_HEIGHT = 224
SCREEN_FRAME_EXPORT_STRIDE = 512
SCREEN_FRAME_EXPORT_FORMAT = 1
SCREEN_FRAME_EXPORT_MAGIC = b"XKQFRM1\x00"
SCREEN_FRAME_EXPORT_VERSION = 1
SCREEN_FRAME_EXPORT_PAYLOAD_BYTES = SCREEN_FRAME_EXPORT_WIDTH * SCREEN_FRAME_EXPORT_HEIGHT * 2
SCREEN_FRAME_EXPORT_TOTAL_BYTES = SCREEN_FRAME_EXPORT_HEADER_BYTES + SCREEN_FRAME_EXPORT_PAYLOAD_BYTES
_JSON_PREFIX = "# Phase 21 owner-local first-screen observation\n\nSanitized, allowlist-only machine record. Private image, source, module, process, window, and log identities are excluded.\n\n```json\n"
_JSON_SUFFIX = "```\n"
_READINESS = re.compile(
    r"^superfriendo:readiness first-run video=([01]) input-poll=([01]) input-state=([01]) audio-batch=([01])$"
)
_PROGRESS = re.compile(
    r"^superfriendo:progress run=(\d+) ticks=(\d+) delta=(\d+) reported=(\d+) frames=(\d+) frame-delta=(\d+) requested=(\d+) events=(\d+)$"
)
_INPUT = re.compile(r"^superfriendo:input at=(\d+) mask=0x([0-9a-fA-F]{4,8})$")
_VIDEO = re.compile(r"^superfriendo:video run=(\d+) mode=real width=(\d+) height=(\d+)\b")
_VIDEO_BYTES = re.compile(r"\bbytes=(\d+)\b")
_AUDIO = re.compile(
    r"^superfriendo:audio run=(\d+) format=(\d+) channels=(\d+) rate=(\d+) samples=(\d+) bytes=(\d+) offered=(\d+) accepted=(\d+)\b"
)
_TITLE_PROGRESS = re.compile(r"^superfriendo:title-progress (?:id|state)=[A-Za-z0-9._-]+$")


class PrivateInputError(Exception):
    """A fixed-reason refusal for an unsafe or unresolved private request."""

    def __init__(self, reason: str) -> None:
        super().__init__(reason)
        self.reason = reason


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _safe_regular_file(path: Path, *, owner_only: bool = False) -> os.stat_result:
    try:
        info = path.lstat()
    except OSError as exc:
        raise PrivateInputError("runtime.image-unresolved") from exc
    if not stat.S_ISREG(info.st_mode) or stat.S_ISLNK(info.st_mode) or info.st_uid != os.getuid():
        raise PrivateInputError("runtime.image-unresolved")
    if owner_only and stat.S_IMODE(info.st_mode) & 0o077:
        raise PrivateInputError("runtime.root-invalid")
    return info


def _read_bounded_json_fd(fd: int, limit: int, reason: str) -> Any:
    """Read one bounded JSON value from an already-open descriptor, never a path argument."""
    chunks: list[bytes] = []
    total = 0
    try:
        while total <= limit:
            piece = os.read(fd, min(8192, limit + 1 - total))
            if not piece:
                break
            chunks.append(piece)
            total += len(piece)
    except OSError as exc:
        raise PrivateInputError(reason) from exc
    if total == 0 or total > limit:
        raise PrivateInputError(reason)

    def no_duplicates(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
        value: dict[str, Any] = {}
        for key, item in pairs:
            if key in value:
                raise ValueError("duplicate key")
            value[key] = item
        return value

    try:
        return json.loads(
            b"".join(chunks).decode("utf-8", errors="strict"),
            object_pairs_hook=no_duplicates,
        )
    except (UnicodeDecodeError, json.JSONDecodeError, ValueError, RecursionError) as exc:
        raise PrivateInputError(reason) from exc


def read_request_fd(fd: int, limit: int = MAX_REQUEST_BYTES) -> dict[str, Any]:
    """Read the bounded owner request: version 2, locator, image_revision, profile and optional runtime.

    The profile is an owner-supplied input, never inferred. Only the battery
    profile ``s0-ntsc-lorom-sram`` is accepted; any other value, a wrong-typed
    value or a missing profile refuses with ``runtime.profile-unsupported``
    before admission so it is never coerced into the battery profile.
    """
    value = _read_bounded_json_fd(fd, limit, "runtime.request-missing")
    required = {"version", "locator", "image_revision"}
    optional = {"runtime", "profile"}
    if not isinstance(value, dict) or not required.issubset(value) or not set(value).issubset(required | optional):
        raise PrivateInputError("runtime.request-missing")
    if type(value.get("version")) is not int or value["version"] != 2 or not isinstance(value.get("locator"), str) or not isinstance(
        value.get("image_revision"), str
    ):
        raise PrivateInputError("runtime.request-missing")
    if value.get("profile") != "s0-ntsc-lorom-sram":
        raise PrivateInputError("runtime.profile-unsupported")
    if (
        not value["locator"]
        or not Path(value["locator"]).is_absolute()
        or not value["image_revision"]
        or len(value["image_revision"]) > 160
        or any(ord(char) < 0x20 or ord(char) == 0x7f for char in value["image_revision"])
    ):
        raise PrivateInputError("runtime.image-unresolved")
    if "runtime" in value:
        runtime = value["runtime"]
        if not isinstance(runtime, dict) or set(runtime) != {"route_expected"}:
            raise PrivateInputError("runtime.route-unverified")
        route = runtime["route_expected"]
        route_keys = {"owner_pid", "owner_start", "owner_config", "owner_window"}
        if (
            not isinstance(route, dict)
            or set(route) != route_keys
            or type(route.get("owner_pid")) is not int
            or route["owner_pid"] <= 0
            or any(
                not isinstance(route.get(key), str)
                or not route[key]
                or len(route[key]) > 2048
                or any(ord(char) < 0x20 or ord(char) == 0x7f for char in route[key])
                for key in ("owner_start", "owner_config", "owner_window")
            )
            or not Path(route["owner_config"]).is_absolute()
        ):
            raise PrivateInputError("runtime.route-unverified")
    return value


def read_evidence_fd(fd: int, limit: int = MAX_EVIDENCE_BYTES) -> dict[str, Any]:
    """Read the separate owner-supplied evidence manifest from an already-open descriptor."""
    value = _read_bounded_json_fd(fd, limit, "scene-receipt-invalid")
    if not isinstance(value, dict) or set(value) != {"evidence", "scene"}:
        raise PrivateInputError("scene-receipt-invalid")
    if not isinstance(value["evidence"], list) or len(value["evidence"]) > 64:
        raise PrivateInputError("scene-receipt-invalid")
    if not isinstance(value["scene"], list) or len(value["scene"]) != len(AREAS):
        raise PrivateInputError("scene-receipt-invalid")
    return value


def _open_controlling_terminal() -> int:
    """Open the controlling terminal; a missing terminal is a fixed request refusal."""
    try:
        return os.open("/dev/tty", os.O_RDWR | getattr(os, "O_NOCTTY", 0))
    except OSError as exc:
        raise PrivateInputError("runtime.request-missing") from exc


def read_owner_confirmation(
    *,
    deadline_seconds: float = CONFIRMATION_DEADLINE_SECONDS,
    confirmation_source: Callable[[str], str | None] | None = None,
    clock: Callable[[], float] = time.monotonic,
) -> bool:
    """Require a fresh owner-originated challenge-response on the controlling terminal.

    ``confirmation_source`` is a test-only keyword-only seam. The production
    ``_main`` path never supplies it, and no CLI flag, environment variable or
    request key can reach it.
    """
    if deadline_seconds <= 0 or deadline_seconds > CONFIRMATION_DEADLINE_SECONDS:
        raise PrivateInputError("runtime.request-missing")
    nonce = uuid.uuid4().hex
    phrase = CONFIRMATION_PHRASE_TEMPLATE.format(nonce=nonce)
    if confirmation_source is not None:
        line = confirmation_source(phrase)
        if not isinstance(line, str) or line.strip() != phrase:
            raise PrivateInputError("runtime.request-missing")
        return True
    terminal_fd = _open_controlling_terminal()
    deadline_at = clock() + deadline_seconds
    try:
        os.write(terminal_fd, (phrase + "\n> ").encode("ascii"))
        remaining = deadline_at - clock()
        if remaining <= 0:
            raise PrivateInputError("runtime.request-missing")
        ready, _, _ = select.select([terminal_fd], [], [], remaining)
        if not ready or deadline_at - clock() <= 0:
            raise PrivateInputError("runtime.request-missing")
        data = os.read(terminal_fd, 256)
        if not data:
            raise PrivateInputError("runtime.request-missing")
        line = data.decode("ascii", errors="strict").split("\n", 1)[0].strip()
        if line != phrase:
            raise PrivateInputError("runtime.request-missing")
        return True
    except (OSError, UnicodeError) as exc:
        raise PrivateInputError("runtime.request-missing") from exc
    finally:
        try:
            os.close(terminal_fd)
        except OSError:
            pass


def create_private_root(
    temp_parent: str | Path | None = None,
    *,
    on_register: Callable[[Path], None] | None = None,
    boundary: Callable[[str], None] | None = None,
    root_binding: dict[str, Any] | None = None,
) -> Path:
    """Create one private scratch root after registering its unique intended path."""
    if root_binding is None:
        raise PrivateInputError("runtime.root-invalid")
    if root_binding is not None:
        root_binding["pending_cleanup_result"] = "not-checked"
    if not getattr(os, "O_NOFOLLOW", 0) or not getattr(os, "O_DIRECTORY", 0):
        raise PrivateInputError("runtime.root-invalid")
    parent_fd = root_fd = marker_fd = cleanup_binding_fd = -1
    created = successful = marker_created = parent_locked = False
    deferred_interrupt = False
    marker_identity: tuple[int, int] | None = None
    cleanup_binding_identity: list[tuple[int, int] | None] = [None]
    cleanup_binding_name: str | None = None
    cleanup_record: dict[str, Any] | None = None
    root: Path | None = None
    try:
        parent = Path(temp_parent or tempfile.gettempdir()).resolve(strict=True)
        parent_identity, parent_fd = _open_private_directory(parent)
        if root_binding is not None:
            root_binding["pending_cleanup_result"] = "unresolved"
        fcntl.flock(parent_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        parent_locked = True
        if not _recover_pending_root_cleanups(
            parent,
            parent_identity,
            parent_fd,
            parent_lock_held=True,
            root_binding=root_binding,
            boundary=boundary,
        ):
            raise PrivateInputError("runtime.root-invalid")
        name = f"superfriendo-phase21-owner-{os.getpid()}-{uuid.uuid4().hex}"
        root = parent / name
        _check_private_directory(parent, parent_identity, parent_fd)
        try:
            os.stat(name, dir_fd=parent_fd, follow_symlinks=False)
        except FileNotFoundError:
            pass
        else:
            raise PrivateInputError("runtime.root-invalid")
        if callable(on_register):
            on_register(root)
        if callable(boundary):
            boundary("before-root-mkdir")
        os.mkdir(name, mode=0o700, dir_fd=parent_fd)
        created = True
        root_identity, root_fd = _open_private_directory(root)
        entry_info = os.stat(name, dir_fd=parent_fd, follow_symlinks=False)
        root_info = os.fstat(root_fd)
        if (
            stat.S_ISLNK(entry_info.st_mode)
            or not stat.S_ISDIR(entry_info.st_mode)
            or (entry_info.st_dev, entry_info.st_ino) != (root_info.st_dev, root_info.st_ino)
            or root_info.st_uid != os.getuid()
            or stat.S_IMODE(root_info.st_mode) != 0o700
        ):
            raise PrivateInputError("runtime.root-invalid")
        _check_private_directory(root, root_identity, root_fd)
        _check_private_directory(parent, parent_identity, parent_fd)
        if callable(boundary):
            boundary("after-root-mkdir")
        if root_binding is not None:
            root_binding["pending_cleanup_result"] = "unresolved"
        marker_fd = os.open(
            "phase21-owner",
            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            0o600,
            dir_fd=root_fd,
        )
        marker_created = True
        os.fchmod(marker_fd, 0o600)
        marker_info = os.fstat(marker_fd)
        marker_identity = (marker_info.st_dev, marker_info.st_ino)
        marker_bytes = (OWNER_MARKER + "\n").encode("utf-8")
        offset = 0
        while offset < len(marker_bytes):
            offset += os.write(marker_fd, marker_bytes[offset:])
        os.fsync(marker_fd)
        os.close(marker_fd)
        marker_fd = -1
        _check_private_directory(root, root_identity, root_fd)
        _check_private_directory(parent, parent_identity, parent_fd)
        os.fsync(root_fd)
        os.fsync(parent_fd)
        cleanup_binding_name = f".{name}.phase21-cleanup.json"
        component = root_identity["components"][-1]
        cleanup_record = {
            "schema": _ROOT_CLEANUP_SCHEMA,
            "root_name": name,
            "quarantine_name": f".{name}.cleanup-{uuid.uuid4().hex}",
            "phase": "active",
            "dev": component["dev"],
            "ino": component["ino"],
            "uid": component["uid"],
            "gid": component["gid"],
            "mode": component["mode"],
            "acl_sha256": component["acl_sha256"],
            "marker_dev": marker_identity[0],
            "marker_ino": marker_identity[1],
        }
        _write_cleanup_binding(
            parent_fd,
            cleanup_binding_name,
            cleanup_binding_identity,
            cleanup_record,
            boundary=boundary,
        )
        if callable(boundary):
            boundary("after-cleanup-sidecar-initial-write")
        cleanup_binding_fd = os.open(
            cleanup_binding_name,
            os.O_RDWR | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=parent_fd,
        )
        if callable(boundary):
            boundary("after-cleanup-sidecar-open")
        cleanup_info = os.fstat(cleanup_binding_fd)
        if (
            not stat.S_ISREG(cleanup_info.st_mode)
            or cleanup_info.st_uid != os.getuid()
            or stat.S_IMODE(cleanup_info.st_mode) != 0o600
            or cleanup_info.st_nlink != 1
            or (cleanup_info.st_dev, cleanup_info.st_ino) != cleanup_binding_identity[0]
        ):
            raise OSError("initial cleanup binding identity changed")
        fcntl.flock(cleanup_binding_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if callable(boundary):
            boundary("after-cleanup-sidecar-lock")
        cleanup_info = os.fstat(cleanup_binding_fd)
        if (cleanup_info.st_dev, cleanup_info.st_ino) != cleanup_binding_identity[0]:
            raise OSError("initial cleanup binding changed while locking")
        if callable(boundary):
            boundary("after-cleanup-sidecar-fstat")
        if root_binding is not None:
            pinned_parent_fd = os.dup(parent_fd)
            try:
                pinned_root_fd = os.dup(root_fd)
            except BaseException:
                os.close(pinned_parent_fd)
                raise
            root_binding.update(
                {
                    "root": root,
                    "name": name,
                    "parent": parent,
                    "parent_fd": pinned_parent_fd,
                    "root_fd": pinned_root_fd,
                    "parent_identity": parent_identity,
                    "root_identity": root_identity,
                    "marker_identity": marker_identity,
                    "cleanup_binding_name": cleanup_binding_name,
                    "cleanup_binding_fd": cleanup_binding_fd,
                    "cleanup_binding_identity": cleanup_binding_identity[0],
                    "cleanup_binding_identity_state": cleanup_binding_identity,
                    "cleanup_record": cleanup_record,
                }
            )
            root_binding["pending_cleanup_result"] = "resolved"
        successful = True
        return root
    except PrivateInputError:
        raise
    except Exception as exc:
        raise PrivateInputError("runtime.root-invalid") from exc
    finally:
        if created and not successful and root is not None and parent_fd >= 0 and not marker_created:
            cleanup_fd = -1
            try:
                _check_private_directory(parent, parent_identity, parent_fd)
                if root_fd < 0:
                    cleanup_fd = os.open(
                        name,
                        os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                        dir_fd=parent_fd,
                    )
                    cleanup_identity = trusted_directory_identity(
                        root, allow_sticky_shared=True
                    )
                    cleanup_fd_identity = cleanup_fd
                else:
                    cleanup_identity, cleanup_fd_identity = root_identity, root_fd
                entry_info = os.stat(name, dir_fd=parent_fd, follow_symlinks=False)
                root_info = os.fstat(cleanup_fd_identity)
                if (
                    stat.S_ISLNK(entry_info.st_mode)
                    or not stat.S_ISDIR(entry_info.st_mode)
                    or (entry_info.st_dev, entry_info.st_ino) != (root_info.st_dev, root_info.st_ino)
                    or root_info.st_uid != os.getuid()
                    or stat.S_IMODE(root_info.st_mode) != 0o700
                ):
                    raise OSError("ambiguous private-root ownership")
                _check_private_directory(root, cleanup_identity, cleanup_fd_identity)
                names = set(os.listdir(cleanup_fd_identity))
                if marker_created and marker_identity is not None and names == {"phase21-owner"}:
                    marker_check_fd = os.open(
                        "phase21-owner",
                        os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                        dir_fd=cleanup_fd_identity,
                    )
                    try:
                        marker_info = os.fstat(marker_check_fd)
                        marker_text = os.read(marker_check_fd, 256).decode("utf-8", errors="strict")
                    finally:
                        os.close(marker_check_fd)
                    if (
                        (marker_info.st_dev, marker_info.st_ino) != marker_identity
                        or not stat.S_ISREG(marker_info.st_mode)
                        or marker_info.st_uid != os.getuid()
                        or stat.S_IMODE(marker_info.st_mode) != 0o600
                        or marker_info.st_nlink != 1
                        or marker_text != OWNER_MARKER + "\n"
                    ):
                        raise OSError("ambiguous private-root marker")
                    os.unlink("phase21-owner", dir_fd=cleanup_fd_identity)
                elif names:
                    raise OSError("unexpected private-root contents")
                _check_private_directory(root, cleanup_identity, cleanup_fd_identity)
                entry_info = os.stat(name, dir_fd=parent_fd, follow_symlinks=False)
                root_info = os.fstat(cleanup_fd_identity)
                if (
                    stat.S_ISLNK(entry_info.st_mode)
                    or not stat.S_ISDIR(entry_info.st_mode)
                    or (entry_info.st_dev, entry_info.st_ino) != (root_info.st_dev, root_info.st_ino)
                ):
                    raise OSError("private-root entry changed before cleanup")
                _check_private_directory(parent, parent_identity, parent_fd)
                with _blocked_sigint():
                    if callable(boundary):
                        boundary("before-pre-marker-root-removal")
                    os.rmdir(name, dir_fd=parent_fd)
                    if callable(boundary):
                        boundary("after-pre-marker-root-removal")
                    os.fsync(parent_fd)
                    if callable(boundary):
                        boundary("after-pre-marker-parent-fsync")
                    _check_private_directory(parent, parent_identity, parent_fd)
                    try:
                        os.stat(name, dir_fd=parent_fd, follow_symlinks=False)
                        raise OSError("pre-marker root remained after removal")
                    except FileNotFoundError:
                        root_binding["pending_cleanup_result"] = "resolved"
                    if callable(boundary):
                        boundary("after-pre-marker-cleanup-resolved")
            except KeyboardInterrupt:
                # Do not lose descriptor cleanup or the pinned parent lock if a
                # deferred or injected interrupt arrives at this boundary.
                # The pending result remains unresolved unless every durability
                # check above completed and published the resolved state.
                deferred_interrupt = True
            except Exception:
                # The caller's final no-follow cleanup guard reports and
                # preserves an ambiguous directory instead of claiming success.
                pass
            finally:
                if cleanup_fd >= 0:
                    try:
                        os.close(cleanup_fd)
                    except OSError:
                        pass
        if marker_fd >= 0:
            os.close(marker_fd)
        if cleanup_binding_fd >= 0 and not successful:
            try:
                os.close(cleanup_binding_fd)
            except OSError:
                pass
        if root_fd >= 0:
            os.close(root_fd)
        if parent_locked and parent_fd >= 0:
            try:
                fcntl.flock(parent_fd, fcntl.LOCK_UN)
            except OSError:
                pass
        if parent_fd >= 0:
            os.close(parent_fd)
        if deferred_interrupt:
            raise KeyboardInterrupt


class _LeaseAcquisitionInterrupted(KeyboardInterrupt):
    def __init__(self, *, cleanup_complete: bool) -> None:
        super().__init__()
        self.cleanup_complete = cleanup_complete


def create_screen_export(root: str | Path) -> Path:
    """Return the task-owned export path and ensure its parent exists at 0700.

    The file itself must not exist before the child writes it: the module's
    ``O_EXCL`` create depends on that. ``root`` is the private task root, so the
    export stays inside task-owned scratch.
    """
    output = Path(root) / "output"
    output.mkdir(mode=0o700, parents=True, exist_ok=True)
    os.chmod(output, 0o700)
    return output / "screen-frame.rgb565"



def acquire_task_lease(
    root: Path,
    *,
    boundary: Callable[[str], None] | None = None,
) -> str:
    """Acquire a pinned lease and remove only this call's partial entries on failure."""
    lease_name = ".phase21-lease"
    owner = uuid.uuid4().hex
    root_fd = lease_fd = marker_fd = -1
    root_identity: tuple[int, int] | None = None
    lease_identity: tuple[int, int] | None = None
    marker_identity: tuple[int, int] | None = None
    lease_created = marker_created = successful = interrupted = False
    cleanup_complete = True

    def cleanup_partial_lease() -> bool:
        if not lease_created or root_fd < 0 or root_identity is None or lease_identity is None or lease_fd < 0:
            return not lease_created
        try:
            current_root = os.fstat(root_fd)
            current_lease = os.stat(lease_name, dir_fd=root_fd, follow_symlinks=False)
            pinned_lease = os.fstat(lease_fd)
            if (
                (current_root.st_dev, current_root.st_ino) != root_identity
                or not stat.S_ISDIR(current_lease.st_mode)
                or stat.S_ISLNK(current_lease.st_mode)
                or (current_lease.st_dev, current_lease.st_ino) != lease_identity
                or (pinned_lease.st_dev, pinned_lease.st_ino) != lease_identity
                or current_lease.st_uid != os.getuid()
                or stat.S_IMODE(current_lease.st_mode) != 0o700
            ):
                return False
            if marker_created:
                if marker_fd < 0 or marker_identity is None:
                    return False
                marker_info = os.stat("owner", dir_fd=lease_fd, follow_symlinks=False)
                pinned_marker = os.fstat(marker_fd)
                if (
                    not stat.S_ISREG(marker_info.st_mode)
                    or stat.S_ISLNK(marker_info.st_mode)
                    or marker_info.st_uid != os.getuid()
                    or (marker_info.st_dev, marker_info.st_ino) != marker_identity
                    or (pinned_marker.st_dev, pinned_marker.st_ino) != marker_identity
                ):
                    return False
                os.unlink("owner", dir_fd=lease_fd)
            if os.listdir(lease_fd):
                return False
            os.rmdir(lease_name, dir_fd=root_fd)
            os.fsync(root_fd)
            return True
        except OSError:
            return False

    try:
        root_fd = os.open(
            root,
            os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
        )
        root_info = os.fstat(root_fd)
        if not stat.S_ISDIR(root_info.st_mode) or root_info.st_uid != os.getuid() or stat.S_IMODE(root_info.st_mode) != 0o700:
            raise PrivateInputError("runtime.root-invalid")
        root_identity = (root_info.st_dev, root_info.st_ino)
        os.mkdir(lease_name, mode=0o700, dir_fd=root_fd)
        lease_created = True
        lease_fd = os.open(
            lease_name,
            os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=root_fd,
        )
        os.fchmod(lease_fd, 0o700)
        lease_info = os.fstat(lease_fd)
        if not stat.S_ISDIR(lease_info.st_mode) or lease_info.st_uid != os.getuid() or stat.S_IMODE(lease_info.st_mode) != 0o700:
            raise PrivateInputError("runtime.root-invalid")
        lease_identity = (lease_info.st_dev, lease_info.st_ino)
        if callable(boundary):
            boundary("after-lease-directory")
        marker_fd = os.open(
            "owner",
            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            0o600,
            dir_fd=lease_fd,
        )
        marker_created = True
        os.fchmod(marker_fd, 0o600)
        marker_info = os.fstat(marker_fd)
        if not stat.S_ISREG(marker_info.st_mode) or marker_info.st_uid != os.getuid() or stat.S_IMODE(marker_info.st_mode) != 0o600:
            raise PrivateInputError("runtime.root-invalid")
        marker_identity = (marker_info.st_dev, marker_info.st_ino)
        if callable(boundary):
            boundary("after-lease-marker-created")
        marker_bytes = (owner + "\n").encode("ascii")
        offset = 0
        while offset < len(marker_bytes):
            offset += os.write(marker_fd, marker_bytes[offset:])
        os.fsync(marker_fd)
        os.fsync(lease_fd)
        if callable(boundary):
            boundary("after-lease-marker-durable")
        successful = True
        return owner
    except KeyboardInterrupt as exc:
        interrupted = True
        raise
    except FileExistsError as exc:
        raise PrivateInputError("runtime.concurrent-or-locked") from exc
    except OSError as exc:
        raise PrivateInputError("runtime.root-invalid") from exc
    finally:
        if lease_created and not successful:
            cleanup_complete = cleanup_partial_lease()
        for descriptor in (marker_fd, lease_fd, root_fd):
            if descriptor >= 0:
                try:
                    os.close(descriptor)
                except OSError:
                    pass
        if interrupted and not cleanup_complete:
            raise _LeaseAcquisitionInterrupted(cleanup_complete=False) from None


def release_task_lease(root: Path, owner: str) -> bool:
    root_fd = lease_fd = marker_fd = restore_fd = -1
    marker_unlinked = False
    lease_name = ".phase21-lease"

    def entry_exists(directory_fd: int, name: str) -> bool:
        try:
            os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
            return True
        except FileNotFoundError:
            return False

    def restore_marker() -> None:
        nonlocal restore_fd
        restore_fd = os.open(
            "owner",
            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            0o600,
            dir_fd=lease_fd,
        )
        os.fchmod(restore_fd, 0o600)
        payload = (owner + "\n").encode("ascii")
        offset = 0
        while offset < len(payload):
            offset += os.write(restore_fd, payload[offset:])
        os.fsync(restore_fd)
        os.fsync(lease_fd)

    try:
        root_fd = os.open(
            root,
            os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
        )
        root_info = os.fstat(root_fd)
        lease_info = os.stat(lease_name, dir_fd=root_fd, follow_symlinks=False)
        lease_fd = os.open(
            lease_name,
            os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=root_fd,
        )
        pinned_lease = os.fstat(lease_fd)
        if (lease_info.st_dev, lease_info.st_ino) != (pinned_lease.st_dev, pinned_lease.st_ino):
            return False
        if set(os.listdir(lease_fd)) != {"owner"}:
            return False
        marker_fd = os.open(
            "owner",
            os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=lease_fd,
        )
        marker_info = os.fstat(marker_fd)
        marker_text = os.read(marker_fd, 256).decode("ascii", errors="strict")
        if (
            not stat.S_ISDIR(root_info.st_mode)
            or root_info.st_uid != os.getuid()
            or stat.S_IMODE(root_info.st_mode) != 0o700
            or not stat.S_ISDIR(lease_info.st_mode)
            or stat.S_ISLNK(lease_info.st_mode)
            or stat.S_IMODE(lease_info.st_mode) != 0o700
            or lease_info.st_uid != os.getuid()
            or not stat.S_ISREG(marker_info.st_mode)
            or marker_info.st_uid != os.getuid()
            or stat.S_IMODE(marker_info.st_mode) != 0o600
            or marker_info.st_nlink != 1
            or marker_text != owner + "\n"
        ):
            return False
        if set(os.listdir(lease_fd)) != {"owner"}:
            return False
        current_marker = os.stat("owner", dir_fd=lease_fd, follow_symlinks=False)
        if (current_marker.st_dev, current_marker.st_ino) != (marker_info.st_dev, marker_info.st_ino):
            return False
        os.unlink("owner", dir_fd=lease_fd)
        marker_unlinked = True
        os.fsync(lease_fd)
        os.rmdir(lease_name, dir_fd=root_fd)
        os.fsync(root_fd)
        return True
    except BaseException as exc:
        if marker_unlinked and lease_fd >= 0 and root_fd >= 0 and entry_exists(root_fd, lease_name):
            try:
                if not entry_exists(lease_fd, "owner"):
                    restore_marker()
            except (OSError, UnicodeError):
                pass
        if isinstance(exc, KeyboardInterrupt):
            raise
        if isinstance(exc, (OSError, UnicodeError)):
            return False
        raise
    finally:
        for descriptor in (restore_fd, marker_fd, lease_fd, root_fd):
            if descriptor >= 0:
                try:
                    os.close(descriptor)
                except OSError:
                    pass


def write_snapshot(request: Mapping[str, Any], root: Path) -> dict[str, Any]:
    """Copy only bounded bytes for identity and no-advance admission; never parse or execute them."""
    locator = Path(str(request.get("locator", "")))
    info = _safe_regular_file(locator)
    if info.st_size > MAX_IMAGE_BYTES:
        raise PrivateInputError("snes.size-over-cap")
    if info.st_size <= 0:
        raise PrivateInputError("runtime.image-unresolved")
    screened = root / "screened"
    screened.mkdir(mode=0o700)
    destination = screened / "content.sfc"
    digest = hashlib.sha256()
    size = 0
    fd = os.open(destination, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with locator.open("rb") as source, os.fdopen(fd, "wb") as output:
            while True:
                block = source.read(1024 * 1024)
                if not block:
                    break
                size += len(block)
                if size > MAX_IMAGE_BYTES:
                    raise PrivateInputError("runtime.evidence-changed")
                digest.update(block)
                output.write(block)
            output.flush()
            os.fsync(output.fileno())
    except BaseException:
        try:
            destination.unlink()
        except OSError:
            pass
        raise
    after = _safe_regular_file(locator)
    if (
        size != info.st_size
        or (after.st_dev, after.st_ino, after.st_size, after.st_mtime_ns, after.st_ctime_ns)
        != (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)
    ):
        destination.unlink(missing_ok=True)
        raise PrivateInputError("runtime.evidence-changed")
    identity = digest.hexdigest()
    sidecar = screened / "content.identity.tsv"
    sidecar.write_text(
        "superfriendo-admission-image-v1\nsize\t" + str(size) + "\nsha256\t" + identity + "\n",
        encoding="ascii",
    )
    os.chmod(sidecar, 0o600)
    return {"path": destination, "size": size, "sha256": identity}


def _parse_config_arg(argv: list[str]) -> str | None:
    found: list[str] = []
    for index, arg in enumerate(argv):
        if arg == "--config":
            if index + 1 >= len(argv):
                return None
            found.append(argv[index + 1])
        elif arg.startswith("--config="):
            found.append(arg.partition("=")[2])
    if (
        len(found) != 1
        or not found[0]
        or not Path(found[0]).is_absolute()
        or any(ord(char) < 0x20 or ord(char) == 0x7f for char in found[0])
    ):
        return None
    return found[0]


def parse_process_snapshot(records: Any, expected_executable: str | None) -> dict[str, Any]:
    """Validate structured process facts with executable and argv sourced independently."""
    if not isinstance(records, (list, tuple)) or not records or len(records) > 8:
        return {"complete": False, "processes": [], "windows": []}
    wanted = os.path.realpath(expected_executable) if expected_executable is not None else None
    processes: list[dict[str, Any]] = []
    seen: set[int] = set()
    try:
        for row in records:
            if not isinstance(row, Mapping) or set(row) != {
                "pid", "parent_pid", "start", "executable", "argv", "cdhash"
            }:
                return {"complete": False, "processes": [], "windows": []}
            pid, parent, start, executable, argv, cdhash = (
                row["pid"], row["parent_pid"], row["start"], row["executable"], row["argv"], row["cdhash"]
            )
            if (
                type(pid) is not int
                or pid <= 0
                or type(parent) is not int
                or parent <= 0
                or not isinstance(start, str)
                or not start
                or len(start) > 128
                or any(ord(char) < 0x20 or ord(char) == 0x7f for char in start)
                or not isinstance(executable, str)
                or not Path(executable).is_absolute()
                or os.path.realpath(executable) != executable
                or any(ord(char) < 0x20 or ord(char) == 0x7f for char in executable)
                or not isinstance(argv, (list, tuple))
                or not argv
                or len(argv) > 4096
                or any(not isinstance(arg, str) for arg in argv)
                or sum(len(arg.encode("utf-8", errors="surrogateescape")) for arg in argv) > MAX_PROCESS_BYTES
                or not isinstance(cdhash, str)
                or re.fullmatch(r"[0-9a-f]{40}", cdhash) is None
            ):
                return {"complete": False, "processes": [], "windows": []}
            if wanted is not None and executable != wanted:
                return {"complete": False, "processes": [], "windows": []}
            if pid in seen:
                return {"complete": False, "processes": [], "windows": []}
            seen.add(pid)
            config_arg = _parse_config_arg(list(argv))
            if config_arg is None:
                return {"complete": False, "processes": [], "windows": []}
            canonical_config = os.path.realpath(config_arg)
            if not Path(canonical_config).is_absolute():
                return {"complete": False, "processes": [], "windows": []}
            processes.append(
                {
                    "pid": pid,
                    "start": start,
                    "executable": executable,
                    "parent_pid": parent,
                    "config": canonical_config,
                    "cdhash": cdhash,
                }
            )
    except (ValueError, IndexError, UnicodeError):
        return {"complete": False, "processes": [], "windows": []}
    return {"complete": True, "processes": processes, "windows": []}


def _parse_procargs2(data: bytes) -> tuple[str, list[str]] | None:
    """Decode kern.procargs2's argc, executable path, and NUL-delimited argv."""
    if not isinstance(data, bytes) or len(data) < 8 or len(data) > MAX_PROCESS_BYTES:
        return None
    try:
        argc = struct.unpack_from("=i", data, 0)[0]
    except struct.error:
        return None
    if argc <= 0 or argc > 4096:
        return None
    cursor = 4
    executable_end = data.find(b"\0", cursor)
    if executable_end <= cursor:
        return None
    executable = os.fsdecode(data[cursor:executable_end])
    if not Path(executable).is_absolute():
        return None
    cursor = executable_end + 1
    # kern.procargs2 may align argv after the executable path with extra NULs.
    while cursor < len(data) and data[cursor] == 0:
        cursor += 1
    argv: list[str] = []
    for _index in range(argc):
        end = data.find(b"\0", cursor)
        if end < 0:
            return None
        argv.append(os.fsdecode(data[cursor:end]))
        cursor = end + 1
    if not argv or any(len(arg) > MAX_PROCESS_BYTES for arg in argv):
        return None
    return executable, argv


def _darwin_proc_pidpath(pid: int) -> str | None:
    if sys.platform != "darwin" or type(pid) is not int or pid <= 0:
        return None
    try:
        libproc = ctypes.CDLL("/usr/lib/libproc.dylib", use_errno=True)
        proc_pidpath = libproc.proc_pidpath
        proc_pidpath.argtypes = (ctypes.c_int, ctypes.c_void_p, ctypes.c_uint32)
        proc_pidpath.restype = ctypes.c_int
        buffer = ctypes.create_string_buffer(4096)
        length = proc_pidpath(pid, buffer, ctypes.sizeof(buffer))
        if length <= 0 or length >= ctypes.sizeof(buffer):
            return None
        raw = buffer.raw[:length].split(b"\0", 1)[0]
        path = os.fsdecode(raw)
        if not Path(path).is_absolute():
            return None
        return os.path.realpath(path)
    except (AttributeError, OSError, TypeError, ValueError):
        return None


def _darwin_proc_pidargv(pid: int) -> tuple[str, list[str]] | None:
    if sys.platform != "darwin" or type(pid) is not int or pid <= 0:
        return None
    try:
        libc = ctypes.CDLL(None, use_errno=True)
        sysctl = libc.sysctl
        sysctl.argtypes = (
            ctypes.POINTER(ctypes.c_int),
            ctypes.c_uint,
            ctypes.c_void_p,
            ctypes.POINTER(ctypes.c_size_t),
            ctypes.c_void_p,
            ctypes.c_size_t,
        )
        sysctl.restype = ctypes.c_int
        mib = (ctypes.c_int * 3)(1, 49, pid)  # CTL_KERN, KERN_PROCARGS2, pid
        length = ctypes.c_size_t(0)
        if sysctl(mib, 3, None, ctypes.byref(length), None, 0) != 0:
            return None
        if length.value < 8 or length.value > MAX_PROCESS_BYTES:
            return None
        buffer = ctypes.create_string_buffer(length.value)
        actual_length = ctypes.c_size_t(length.value)
        if sysctl(mib, 3, buffer, ctypes.byref(actual_length), None, 0) != 0:
            return None
        if actual_length.value > length.value:
            return None
        return _parse_procargs2(buffer.raw[:actual_length.value])
    except (AttributeError, OSError, TypeError, ValueError, struct.error):
        return None


def _darwin_proc_cdhash(pid: int) -> str | None:
    """Read the running PID's CodeDirectory hash through the PID-bound csops API."""
    if sys.platform != "darwin" or type(pid) is not int or pid <= 0:
        return None
    try:
        libsystem = ctypes.CDLL("/usr/lib/libSystem.B.dylib", use_errno=True)
        csops = libsystem.csops
        csops.argtypes = (ctypes.c_int, ctypes.c_uint, ctypes.c_void_p, ctypes.c_size_t)
        csops.restype = ctypes.c_int
        digest = ctypes.create_string_buffer(20)
        # CS_OPS_CDHASH returns the running process's 20-byte CodeDirectory hash.
        if csops(pid, 5, digest, ctypes.sizeof(digest)) != 0:
            return None
        value = bytes(digest.raw)
        if len(value) != 20 or not any(value):
            return None
        return value.hex()
    except (AttributeError, OSError, TypeError, ValueError):
        return None


def _darwin_process_identity(pid: int) -> dict[str, Any] | None:
    """Read PID, parent and kernel start timestamp together through libproc."""
    if sys.platform != "darwin" or type(pid) is not int or pid <= 0:
        return None

    class ProcBsdInfo(ctypes.Structure):
        _fields_ = [
            ("pbi_flags", ctypes.c_uint32), ("pbi_status", ctypes.c_uint32),
            ("pbi_xstatus", ctypes.c_uint32), ("pbi_pid", ctypes.c_uint32),
            ("pbi_ppid", ctypes.c_uint32), ("pbi_uid", ctypes.c_uint32),
            ("pbi_gid", ctypes.c_uint32), ("pbi_ruid", ctypes.c_uint32),
            ("pbi_rgid", ctypes.c_uint32), ("pbi_svuid", ctypes.c_uint32),
            ("pbi_svgid", ctypes.c_uint32), ("rfu_1", ctypes.c_uint32),
            ("pbi_comm", ctypes.c_char * 16), ("pbi_name", ctypes.c_char * 32),
            ("pbi_nfiles", ctypes.c_uint32), ("pbi_pgid", ctypes.c_uint32),
            ("pbi_pjobc", ctypes.c_uint32), ("e_tdev", ctypes.c_uint32),
            ("e_tpgid", ctypes.c_uint32), ("pbi_nice", ctypes.c_int32),
            ("pbi_start_tvsec", ctypes.c_uint64), ("pbi_start_tvusec", ctypes.c_uint64),
        ]

    try:
        libproc = ctypes.CDLL("/usr/lib/libproc.dylib", use_errno=True)
        proc_pidinfo = libproc.proc_pidinfo
        proc_pidinfo.argtypes = (ctypes.c_int, ctypes.c_int, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_int)
        proc_pidinfo.restype = ctypes.c_int
        info = ProcBsdInfo()
        size = ctypes.sizeof(info)
        received = proc_pidinfo(pid, 3, 0, ctypes.byref(info), size)  # PROC_PIDTBSDINFO
        if received != size or info.pbi_pid != pid or not info.pbi_start_tvsec:
            return None
        return {
            "pid": int(info.pbi_pid),
            "parent_pid": int(info.pbi_ppid),
            "start": f"{int(info.pbi_start_tvsec)}.{int(info.pbi_start_tvusec):06d}",
        }
    except (AttributeError, OSError, TypeError, ValueError):
        return None


def _darwin_process_source(
    process_ids: Sequence[int],
    expected_executable: str | None,
    *,
    process_signer: Callable[[int], str | None] | None = None,
    process_identity: Callable[[int], Mapping[str, Any] | None] | None = None,
    deadline_at: float | None = None,
    clock: Callable[[], float] = time.monotonic,
) -> list[dict[str, Any]] | None:
    """Read requested PIDs and reject facts collected across a PID-reuse boundary."""
    if sys.platform != "darwin" or not isinstance(process_ids, (list, tuple)) or not process_ids or len(process_ids) > 8:
        return None
    if any(type(pid) is not int or pid <= 0 for pid in process_ids) or len(set(process_ids)) != len(process_ids):
        return None
    wanted = os.path.realpath(expected_executable) if expected_executable is not None else None
    signer = process_signer or _darwin_proc_cdhash
    identity_source = process_identity or _darwin_process_identity
    records: list[dict[str, Any]] = []
    for pid in process_ids:
        if deadline_at is not None and deadline_at - clock() <= 0:
            return None
        before = identity_source(pid)
        if (
            not isinstance(before, Mapping)
            or set(before) != {"pid", "parent_pid", "start"}
            or type(before.get("pid")) is not int
            or before["pid"] != pid
            or type(before.get("parent_pid")) is not int
            or before["parent_pid"] < 0
            or not isinstance(before.get("start"), str)
            or not before["start"]
        ):
            return None
        if deadline_at is not None and deadline_at - clock() <= 0:
            return None
        executable = _darwin_proc_pidpath(pid)
        if executable is None:
            return None
        if deadline_at is not None and deadline_at - clock() <= 0:
            return None
        cdhash = signer(pid)
        if not isinstance(cdhash, str) or re.fullmatch(r"[0-9a-fA-F]{40}", cdhash) is None:
            return None
        if deadline_at is not None and deadline_at - clock() <= 0:
            return None
        argv: list[str] | None = None
        if wanted is None or executable == wanted:
            procargs = _darwin_proc_pidargv(pid)
            if procargs is None:
                return None
            procargs_executable, argv = procargs
            if os.path.realpath(procargs_executable) != executable:
                return None
            if deadline_at is not None and deadline_at - clock() <= 0:
                return None
        after = identity_source(pid)
        if (
            not isinstance(after, Mapping)
            or set(after) != {"pid", "parent_pid", "start"}
            or type(after.get("pid")) is not int
            or after["pid"] != pid
            or type(after.get("parent_pid")) is not int
            or after["parent_pid"] < 0
            or not isinstance(after.get("start"), str)
            or not after["start"]
            or (after.get("pid"), after.get("parent_pid"), after.get("start"))
            != (before["pid"], before["parent_pid"], before["start"])
        ):
            return None
        if deadline_at is not None and deadline_at - clock() <= 0:
            return None
        records.append(
            {
                "pid": pid,
                "parent_pid": before["parent_pid"],
                "start": before["start"],
                "executable": executable,
                "argv": argv,
                "cdhash": cdhash.lower(),
            }
        )
    return records


def _process_cdhash_matches(process: Mapping[str, Any], expected_cdhash: Any) -> bool:
    return (
        isinstance(process, Mapping)
        and isinstance(expected_cdhash, str)
        and re.fullmatch(r"[0-9a-f]{40}", expected_cdhash) is not None
        and process.get("cdhash") == expected_cdhash
    )


def parse_window_snapshot(text: str) -> list[dict[str, Any]] | None:
    """Parse a private CoreGraphics helper result without retaining window names or titles."""
    if not isinstance(text, str) or len(text.encode("utf-8", errors="ignore")) > MAX_WINDOW_BYTES:
        return None
    try:
        values = json.loads(text)
    except json.JSONDecodeError:
        return None
    if not isinstance(values, list) or len(values) > 100_000:
        return None
    windows: list[dict[str, Any]] = []
    seen: set[str] = set()
    for value in values:
        if not isinstance(value, dict) or set(value) != {"id", "pid"}:
            return None
        window_id, pid = value["id"], value["pid"]
        if not isinstance(window_id, str) or not window_id or type(pid) is not int or pid <= 0 or window_id in seen:
            return None
        seen.add(window_id)
        windows.append({"id": window_id, "pid": pid})
    return windows


def validate_host_route(inventory: Mapping[str, Any], expected: Mapping[str, Any]) -> dict[str, Any]:
    """Use the shared process/window/config attribution predicate for host receipts."""
    return validate_route(inventory, expected)


def run_shared_transaction(root: str | Path, inputs: Mapping[str, Any], boundaries: Mapping[str, Any]) -> dict[str, Any]:
    """Route the real entry point through the same custody and recovery state machine as controls."""
    result = run_transaction(root, inputs, boundaries)
    if not validate_record(result):
        return {
            "status": "blocked",
            "reason": "runtime.observation-failed",
            "install_calls": 0,
            "spawn_calls": 0,
            "shutdown_calls": 0,
            "restore_calls": 0,
            "rollback_verified": False,
            "signals": {signal_name: "not-observed" for signal_name in SIGNALS},
        }
    return result


def _run_bounded(
    argv: list[str],
    *,
    timeout: float | None = None,
    deadline_at: float | None = None,
    clock: Callable[[], float] = time.monotonic,
    limit: int = MAX_PROCESS_BYTES,
) -> tuple[int, bytes, bytes]:
    """Run a fixed argv with no shell, bound elapsed time and captured output."""
    process: subprocess.Popen[bytes] | None = None
    selector = selectors.DefaultSelector()
    captured: dict[int, bytearray] = {1: bytearray(), 2: bytearray()}
    try:
        until = deadline_at if deadline_at is not None else clock() + (timeout or 0.0)
        if until - clock() <= 0:
            raise TimeoutError
        process = subprocess.Popen(
            argv,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            close_fds=True,
        )
        assert process.stdout is not None and process.stderr is not None
        selector.register(process.stdout, selectors.EVENT_READ, 1)
        selector.register(process.stderr, selectors.EVENT_READ, 2)
        while selector.get_map():
            remaining = until - clock()
            if remaining <= 0:
                raise TimeoutError
            for key, _ in selector.select(min(remaining, 0.1)):
                stream_id = key.data
                remaining_bytes = limit + 1 - len(captured[stream_id])
                if remaining_bytes <= 0:
                    raise OverflowError
                piece = os.read(key.fd, min(64 * 1024, remaining_bytes))
                if piece:
                    captured[stream_id].extend(piece)
                    if len(captured[stream_id]) > limit:
                        raise OverflowError
                else:
                    selector.unregister(key.fileobj)
        remaining = until - clock()
        if remaining <= 0:
            raise TimeoutError
        return_code = process.wait(timeout=remaining)
    except (OSError, TimeoutError, OverflowError, subprocess.TimeoutExpired):
        if process is not None and process.poll() is None:
            process.kill()
            try:
                process.wait(timeout=1)
            except subprocess.TimeoutExpired:
                pass
        return 127, b"", b""
    finally:
        selector.close()
        if process is not None:
            for stream in (process.stdout, process.stderr):
                if stream is not None:
                    stream.close()
    return return_code, bytes(captured[1]), bytes(captured[2])


def _window_helper_source() -> str:
    return r'''#include <ApplicationServices/ApplicationServices.h>
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>

int main(void) {
  CFArrayRef rows = CGWindowListCopyWindowInfo(
      kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements,
      kCGNullWindowID);
  if (rows == NULL) return 2;
  printf("[");
  CFIndex count = CFArrayGetCount(rows);
  for (CFIndex i = 0; i < count; ++i) {
    CFDictionaryRef row = (CFDictionaryRef)CFArrayGetValueAtIndex(rows, i);
    CFNumberRef number = (CFNumberRef)CFDictionaryGetValue(row, kCGWindowNumber);
    CFNumberRef owner = (CFNumberRef)CFDictionaryGetValue(row, kCGWindowOwnerPID);
    int window_id = 0;
    int pid = 0;
    if (number == NULL || owner == NULL ||
        !CFNumberGetValue(number, kCFNumberIntType, &window_id) ||
        !CFNumberGetValue(owner, kCFNumberIntType, &pid) || window_id <= 0 || pid <= 0) {
      CFRelease(rows);
      return 3;
    }
    if (i != 0) printf(",");
    printf("{\"id\":\"%d\",\"pid\":%d}", window_id, pid);
  }
  printf("]\n");
  CFRelease(rows);
  return 0;
}
'''


def compile_window_helper(root: Path) -> Path | None:
    """Build the task-private PID/window inventory helper using the macOS SDK."""
    if sys.platform != "darwin":
        return None
    source = root / "window-inventory.c"
    binary = root / "window-inventory"
    source.write_text(_window_helper_source(), encoding="utf-8")
    os.chmod(source, 0o600)
    result = subprocess.run(
        ["/usr/bin/clang", str(source), "-framework", "CoreGraphics", "-framework", "ApplicationServices", "-o", str(binary)],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        close_fds=True,
        timeout=15,
        check=False,
    )
    if result.returncode != 0 or not binary.is_file():
        return None
    os.chmod(binary, 0o700)
    return binary


def inventory_host(
    expected_executable: str | None,
    helper: str | Path,
    *,
    process_ids: Sequence[int] | None = None,
    process_source: Callable[[Sequence[int], str | None], Any] | None = None,
    process_signer: Callable[[int], str | None] | None = None,
    timeout: float = 3.0,
    deadline_at: float | None = None,
    clock: Callable[[], float] = time.monotonic,
) -> dict[str, Any]:
    """Read only named process IDs through an injectable, structured process source."""
    if (
        not isinstance(process_ids, (list, tuple))
        or not process_ids
        or len(process_ids) > 8
        or any(type(pid) is not int or pid <= 0 for pid in process_ids)
        or len(set(process_ids)) != len(process_ids)
    ):
        return {"complete": False, "processes": [], "windows": []}
    if deadline_at is not None and deadline_at - clock() <= 0:
        return {"complete": False, "processes": [], "windows": []}
    try:
        if process_source is None:
            records = _darwin_process_source(
                tuple(process_ids),
                expected_executable,
                process_signer=process_signer,
                deadline_at=deadline_at,
                clock=clock,
            )
        else:
            records = process_source(tuple(process_ids), expected_executable)
    except Exception:
        return {"complete": False, "processes": [], "windows": []}
    if deadline_at is not None and deadline_at - clock() <= 0:
        return {"complete": False, "processes": [], "windows": []}
    inventory = parse_process_snapshot(records, expected_executable)
    if not inventory["complete"] or {row["pid"] for row in inventory["processes"]} != set(process_ids):
        return {"complete": False, "processes": [], "windows": []}
    window_code, window_out, _ = _run_bounded(
        [str(helper)], timeout=timeout, deadline_at=deadline_at, clock=clock, limit=MAX_WINDOW_BYTES
    )
    if window_code != 0:
        return {"complete": False, "processes": [], "windows": []}
    try:
        windows = parse_window_snapshot(window_out.decode("utf-8", errors="strict"))
    except UnicodeDecodeError:
        windows = None
    if windows is None:
        return {"complete": False, "processes": [], "windows": []}
    inventory["windows"] = windows
    return inventory


def build_task_config(root: str | Path) -> Path:
    """Write a fresh windowed config routing all mutable paths under the private root."""
    base = Path(root).resolve(strict=True)
    dirs = {
        name: base / "output" / name
        for name in ("save", "state", "system", "replay", "log", "capture", "recording", "history", "playlist")
    }
    for directory in dirs.values():
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        os.chmod(directory, 0o700)
    # ``parents=True`` creates the ``output`` parent at the ambient umask; pin it
    # to 0700 so the private-tree cleanup invariant never depends on umask.
    os.chmod(base / "output", 0o700)
    values = {
        "config_save_on_exit": "false",
        "video_fullscreen": "false",
        "video_windowed_fullscreen": "false",
        "input_driver": "null",
        "input_autodetect_enable": "false",
        "auto_save_state": "false",
        "auto_load_state": "false",
        "replay_auto_index": "false",
        "savefile_directory": str(dirs["save"]),
        "savestate_directory": str(dirs["state"]),
        "system_directory": str(dirs["system"]),
        "replay_cache_directory": str(dirs["replay"]),
        "recording_output_directory": str(dirs["recording"]),
        "screenshot_directory": str(dirs["capture"]),
        "content_history_dir": str(dirs["history"]),
        "playlist_directory": str(dirs["playlist"]),
    }
    content = "".join(f"{key} = {json.dumps(value)}\n" for key, value in values.items())
    config = base / "retroarch-task.cfg"
    fd = os.open(config, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as stream:
        stream.write(content)
        stream.flush()
        os.fsync(stream.fileno())
    return config


def build_child_argv(executable: str | Path, config: str | Path, module: str | Path, content: str | Path, root: str | Path) -> list[str]:
    """Construct direct argv with no shell, activation, replay, or fullscreen option."""
    Path(root).resolve(strict=True)
    return [
        str(Path(executable).resolve(strict=True)),
        "--config",
        str(Path(config).resolve(strict=True)),
        "--verbose",
        "-L",
        str(Path(module).resolve(strict=True)),
        str(Path(content).resolve(strict=True)),
    ]


def child_loaded_installed_module(
    child: Any,
    *,
    executable: str | Path,
    destination: str | Path,
    candidate_identity: Mapping[str, Any],
) -> bool:
    """Require the direct child argv and current installed bytes to match the transaction."""
    if not isinstance(child, subprocess.Popen) or not isinstance(child.args, (list, tuple)):
        return False
    argv = list(child.args)
    # No gameplay input may reach the task child: a replay, input, record or
    # appendconfig option injected into the argv is refused outright.
    forbidden_options = ("--replay", "--play-replay", "--appendconfig", "--input", "--bsv", "--record")
    if any(arg.startswith(prefix) for arg in argv for prefix in forbidden_options):
        return False
    module_args = [index for index, arg in enumerate(argv[:-1]) if arg == "-L"]
    try:
        expected_executable = str(Path(executable).resolve(strict=True))
        expected_destination = str(Path(destination).resolve(strict=True))
        if argv[0] != expected_executable or len(module_args) != 1:
            return False
        if argv[module_args[0] + 1] != expected_destination:
            return False
        installed = _handoff_target_identity(expected_destination, executable=False)
    except (OSError, PrivateInputError, ValueError):
        return False
    return installed.get("size") == candidate_identity.get("size") and installed.get("sha256") == candidate_identity.get("sha256")


def _stop_new_child(child: subprocess.Popen[bytes]) -> bool:
    """Stop and reap the exact Popen returned by this starter before rollback."""
    try:
        if child.poll() is None:
            child.terminate()
            try:
                child.wait(timeout=CHILD_STOP_SECONDS)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(timeout=CHILD_STOP_SECONDS)
        return child.poll() is not None
    except BaseException:
        return child.poll() is not None


def spawn_direct_child(
    argv: list[str],
    root: str | Path,
    *,
    on_spawned: Callable[[subprocess.Popen[bytes]], None] | None = None,
    boundary: Callable[[str], None] | None = None,
    extra_env: Mapping[str, str] | None = None,
) -> subprocess.Popen[bytes]:
    """Start the specified direct child and register it before interruptible setup.

    ``extra_env`` crosses into the child only through an explicit copy of the
    current environment; the process-wide ``os.environ`` is never mutated. When
    it is absent the ``Popen`` call shape is unchanged.
    """
    base = Path(root).resolve(strict=True)
    logs = base / "output/log"
    logs.mkdir(mode=0o700, parents=True, exist_ok=True)
    paths = (logs / "stdout.log", logs / "stderr.log")
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_NOFOLLOW", 0)
    if not getattr(os, "O_NOFOLLOW", 0):
        raise OSError("no-follow log creation is unavailable")
    log_fds: list[int] = []
    child: subprocess.Popen[bytes] | None = None
    prior_signal_mask: set[signal.Signals] | None = None
    signal_mask_active = False
    try:
        for path in paths:
            fd = os.open(path, flags, 0o600)
            log_fds.append(fd)
            info = os.fstat(fd)
            if (
                not stat.S_ISREG(info.st_mode)
                or info.st_uid != os.getuid()
                or stat.S_IMODE(info.st_mode) & 0o077
                or info.st_nlink != 1
            ):
                raise OSError("unsafe task log file")
        mask_signals = getattr(signal, "pthread_sigmask", None)
        if callable(mask_signals):
            prior_signal_mask = mask_signals(signal.SIG_BLOCK, {signal.SIGINT})
            if not isinstance(prior_signal_mask, set):
                raise OSError("could not confirm the prior SIGINT mask")
            signal_mask_active = True
        try:
            popen_kwargs: dict[str, Any] = {
                "stdin": subprocess.DEVNULL,
                "stdout": subprocess.PIPE,
                "stderr": subprocess.PIPE,
                "close_fds": True,
                "start_new_session": True,
            }
            if extra_env is not None:
                child_env = dict(os.environ)
                child_env.update(extra_env)
                popen_kwargs["env"] = child_env
            child = subprocess.Popen(argv, **popen_kwargs)
            # No callback or other setup occurs between Popen returning and
            # publishing the exact handle to the transaction.
            if callable(on_spawned):
                on_spawned(child)
        finally:
            if signal_mask_active and prior_signal_mask is not None:
                signal_mask_active = False
                mask_signals(signal.SIG_SETMASK, prior_signal_mask)
        if callable(boundary):
            boundary("after-spawn-registration")
        child._phase21_log_fds = tuple(log_fds)  # type: ignore[attr-defined]
        if callable(boundary):
            boundary("after-log-fd-registration")
        child._phase21_log_paths = paths  # type: ignore[attr-defined]
        if callable(boundary):
            boundary("after-log-path-registration")
        if callable(boundary):
            boundary("before-starter-return")
    except BaseException as caught:
        if signal_mask_active and prior_signal_mask is not None:
            signal_mask_active = False
            try:
                mask_signals(signal.SIG_SETMASK, prior_signal_mask)
            except BaseException:
                pass
        child_reaped = child is None or _stop_new_child(child)
        if child_reaped:
            if child is not None:
                _close_child_outputs(child)
            for fd, path in zip(log_fds, paths):
                try:
                    pinned = os.fstat(fd)
                    current = os.stat(path, follow_symlinks=False)
                    if (
                        stat.S_ISREG(current.st_mode)
                        and (current.st_dev, current.st_ino) == (pinned.st_dev, pinned.st_ino)
                        and current.st_uid == os.getuid()
                        and stat.S_IMODE(current.st_mode) & 0o077 == 0
                        and current.st_nlink == 1
                    ):
                        path.unlink()
                except OSError:
                    pass
            for fd in log_fds:
                try:
                    os.close(fd)
                except OSError:
                    pass
        else:
            # Keep descriptors and files as recovery evidence if this exact
            # child could not be confirmed stopped and reaped.
            if child is not None:
                child._phase21_log_fds = tuple(log_fds)  # type: ignore[attr-defined]
                child._phase21_log_paths = paths  # type: ignore[attr-defined]
        if child is not None:
            try:
                caught.phase21_spawned_child = child  # type: ignore[attr-defined]
            except Exception:
                pass
        raise
    return child


def parse_adapter_observations(text: str) -> dict[str, str]:
    """Extract only attributable adapter marker families into separate signals."""
    if not isinstance(text, str) or len(text.encode("utf-8", errors="ignore")) > MAX_LOG_BYTES:
        return {signal_name: "not-observed" for signal_name in SIGNALS}
    readiness: set[tuple[str, str, str, str]] = set()
    progress: list[tuple[int, int]] = []
    input_masks: list[int] = []
    video_real = False
    audio_accepted = 0
    title_progress = False
    for line in text.splitlines():
        match = _READINESS.fullmatch(line)
        if match:
            readiness.add(match.groups())
            continue
        match = _PROGRESS.fullmatch(line)
        if match:
            progress.append((int(match.group(2)), int(match.group(5))))
            continue
        match = _INPUT.fullmatch(line)
        if match:
            input_masks.append(int(match.group(2), 16))
            continue
        match = _VIDEO.match(line)
        if match:
            # Only a real-mode 256x224 frame with positive byte length counts as
            # video. A 512x448, short, non-real-mode, missing-`bytes` or
            # `bytes=0` line must not set the signal.
            bytes_match = _VIDEO_BYTES.search(line)
            if (
                int(match.group(2)) == 256
                and int(match.group(3)) == 224
                and bytes_match is not None
                and int(bytes_match.group(1)) > 0
            ):
                video_real = True
            continue
        match = _AUDIO.match(line)
        if match:
            offered, accepted = int(match.group(7)), int(match.group(8))
            if accepted <= offered:
                audio_accepted += accepted
            continue
        if _TITLE_PROGRESS.fullmatch(line):
            title_progress = True

    signals = {signal_name: "not-observed" for signal_name in SIGNALS}
    if len(readiness) == 1:
        values = next(iter(readiness))
        signals["callback_readiness"] = "observed" if all(value == "1" for value in values) else "not-established"
    elif readiness:
        signals["callback_readiness"] = "not-established"
    if any(ticks > 0 or frames > 0 for ticks, frames in progress):
        signals["guest_progress"] = "observed"
    signals["title_progress"] = "observed" if title_progress else "not-established"
    if len(input_masks) >= 2 and any(left != right for left, right in zip(input_masks, input_masks[1:])):
        signals["input"] = "observed"
    else:
        signals["input"] = "not-established"
    if readiness and all(row[0] == "1" for row in readiness) and video_real:
        signals["video"] = "observed"
    if readiness and all(row[3] == "1" for row in readiness) and audio_accepted > 0:
        signals["audio_samples"] = "observed"
    # Neither guest response nor a visible/audible result can be inferred from callback logs.
    signals["guest_response"] = "not-established"
    signals["visible_screen"] = "not-observed"
    signals["audible_output"] = "not-observed"
    return signals


def observe_child(
    child: subprocess.Popen[bytes],
    *,
    deadline: float | None = None,
    deadline_at: float | None = None,
    clock: Callable[[], float] = time.monotonic,
) -> dict[str, str]:
    """Drain both child pipes to a deadline, retaining at most the fixed log cap."""
    if deadline is not None and deadline_at is not None:
        raise ValueError("pass one absolute child deadline")
    now = clock()
    if deadline_at is None:
        duration = CONTENT_DEADLINE_SECONDS if deadline is None else deadline
        if duration <= 0 or duration > CONTENT_DEADLINE_SECONDS:
            raise ValueError("invalid fixed content deadline")
        end = now + duration
    else:
        end = deadline_at
        if end - now <= 0 or end - now > CONTENT_DEADLINE_SECONDS:
            raise ValueError("invalid absolute content deadline")
    if end - now <= 0:
        raise ValueError("invalid fixed content deadline")
    paths = getattr(child, "_phase21_log_paths", ())
    if len(paths) != 2:
        raise RuntimeError("child output custody is missing")
    log_fds = getattr(child, "_phase21_log_fds", ())
    streams = (getattr(child, "stdout", None), getattr(child, "stderr", None))
    captured = [bytearray(), bytearray()]
    overflowed = [False, False]
    if all(stream is not None for stream in streams) and len(log_fds) == 2:
        selector = selectors.DefaultSelector()
        try:
            for index, stream in enumerate(streams):
                fd = stream.fileno()
                os.set_blocking(fd, False)
                selector.register(fd, selectors.EVENT_READ, index)
            while clock() < end:
                if child.poll() is not None and not selector.get_map():
                    break
                timeout = min(0.1, max(0.0, end - clock()))
                ready = selector.select(timeout) if selector.get_map() else ()
                for key, _events in ready:
                    index = key.data
                    try:
                        chunk = os.read(key.fd, 64 * 1024)
                    except BlockingIOError:
                        continue
                    if not chunk:
                        selector.unregister(key.fd)
                        continue
                    remaining = max(0, MAX_LOG_BYTES - len(captured[index]))
                    if len(chunk) > remaining:
                        overflowed[index] = True
                    kept = chunk[:remaining]
                    if kept:
                        captured[index].extend(kept)
                        info = os.fstat(log_fds[index])
                        if (
                            not stat.S_ISREG(info.st_mode)
                            or info.st_uid != os.getuid()
                            or info.st_nlink != 1
                            or info.st_size + len(kept) > MAX_LOG_BYTES
                        ):
                            overflowed[index] = True
                        else:
                            view = memoryview(kept)
                            while view:
                                written = os.write(log_fds[index], view)
                                view = view[written:]
                if not selector.get_map() and child.poll() is None:
                    time.sleep(min(0.05, max(0.0, end - clock())))
        finally:
            selector.close()
    else:
        # Synthetic callers may supply pre-existing log paths rather than live
        # pipes. Keep that path bounded and reject symlinks for each stream.
        for index, path in enumerate(paths):
            data = _read_bounded_log(path, deadline_at=end, clock=clock)
            if data is not None:
                captured[index].extend(data)
            else:
                overflowed[index] = True
    text_streams = [
        captured[index].decode("utf-8", errors="replace")
        for index in range(2)
        if not overflowed[index]
    ]
    signals = parse_adapter_observations("\n".join(text_streams))
    return signals


def _read_bounded_log(
    path: str | Path,
    *,
    deadline_at: float | None = None,
    clock: Callable[[], float] = time.monotonic,
) -> bytes | None:
    """Read one synthetic/pre-existing log without following links or exceeding its cap."""
    target = Path(path)
    nofollow = getattr(os, "O_NOFOLLOW", 0)
    if not nofollow:
        return None
    fd = -1
    try:
        fd = os.open(target, os.O_RDONLY | nofollow)
        info = os.fstat(fd)
        named = target.lstat()
        if (
            not stat.S_ISREG(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) & 0o077
            or info.st_nlink != 1
            or (info.st_dev, info.st_ino) != (named.st_dev, named.st_ino)
        ):
            return None
        chunks: list[bytes] = []
        remaining = MAX_LOG_BYTES + 1
        while remaining:
            if deadline_at is not None and deadline_at - clock() <= 0:
                return None
            chunk = os.read(fd, min(64 * 1024, remaining))
            if not chunk:
                break
            chunks.append(chunk)
            remaining -= len(chunk)
        data = b"".join(chunks)
        after = target.lstat()
        if (
            len(data) > MAX_LOG_BYTES
            or (after.st_dev, after.st_ino) != (info.st_dev, info.st_ino)
        ):
            return None
        return data
    except OSError:
        return None
    finally:
        if fd >= 0:
            os.close(fd)


def classify_first_screen(
    *,
    width: int,
    height: int,
    pixel_format: str,
    frame: bytes,
    backdrop: int,
    forced_blank: bytes | None = None,
    minimum_distinct: int = FIRST_SCREEN_MIN_DISTINCT_PIXELS,
) -> str:
    """Classify one model-rendered frame as ``game-authored`` or vacuous.

    The documented format is ``rgb565``: little-endian 16-bit RGB565, 2 bytes
    per pixel, matching the model's 256x224 stride (width*2). ``backdrop`` is the
    guest WRAM shadow ``$7E:1F4A`` supplied by the producer's export header; the
    classifier only compares against it. The frame is non-vacuous when it carries
    at least ``minimum_distinct`` (default 8) distinct non-backdrop pixel values.
    When a ``forced_blank`` control is supplied, a frame byte-equal to it is also
    vacuous; the production export path passes ``forced_blank=None``. An
    all-backdrop frame returns ``backdrop``; a forced-blank, flat or
    under-threshold frame returns ``blank``; an empty, short or malformed frame
    returns ``not-established``. Only ``game-authored`` may support a visible
    first screen, and it proves the frame is non-vacuous relative to the supplied
    backdrop, not that an owner image authored it (a generic image that does not
    author ``$7E:1F4A`` can still qualify; the 29-01 OBS-04 limitation).
    """
    if (
        type(width) is not int
        or type(height) is not int
        or width <= 0
        or height <= 0
        or width > 4096
        or height > 4096
        or pixel_format not in FIRST_SCREEN_PIXEL_FORMATS
        or type(backdrop) is not int
        or not 0 <= backdrop <= 0xFFFF
        or type(minimum_distinct) is not int
        or minimum_distinct < 1
        or not isinstance(frame, bytes)
    ):
        return "not-established"
    expected = width * height * FIRST_SCREEN_PIXEL_FORMATS[pixel_format]
    if len(frame) < expected:
        return "not-established"
    pixels = frame[:expected]
    distinct = {value for (value,) in struct.iter_unpack("<H", pixels)}
    if distinct == {backdrop}:
        return "backdrop"
    if forced_blank is not None:
        if not isinstance(forced_blank, bytes) or len(forced_blank) < expected:
            return "not-established"
        if pixels == forced_blank[:expected]:
            return "blank"
    if len(distinct - {backdrop}) < minimum_distinct:
        return "blank"
    return "game-authored"


def _classify_screen_frame(source: Any) -> str | None:
    """Evaluate a task-supplied frame payload without letting a bad payload pass."""
    if source is None:
        return None
    try:
        payload = source() if callable(source) else source
        if not isinstance(payload, Mapping):
            return "not-established"
        return classify_first_screen(
            width=payload.get("width"),
            height=payload.get("height"),
            pixel_format=payload.get("pixel_format"),
            frame=payload.get("frame"),
            backdrop=payload.get("backdrop"),
            forced_blank=payload.get("forced_blank"),
        )
    except Exception:
        return "not-established"


def confirm_visible_screen(
    window_id: str,
    *,
    deadline_at: float,
    clock: Callable[[], float] = time.monotonic,
) -> bool:
    """Ask for a bounded human observation of the window already attributed to the task child."""
    remaining = deadline_at - clock()
    if remaining <= 0 or remaining > CONTENT_DEADLINE_SECONDS or not sys.stdin.isatty():
        return False
    print(
        f"Look at the attributable task window {window_id}. Is a first screen visibly rendered? [y/N] ",
        end="",
        flush=True,
    )
    try:
        input_fd = sys.stdin.fileno()
        ready, _, _ = select.select([input_fd], [], [], remaining)
        if not ready:
            return False
        if deadline_at - clock() <= 0:
            return False
        response = os.read(input_fd, 16).decode("ascii", errors="strict")
        return deadline_at - clock() > 0 and response.strip().lower() == "y"
    except (OSError, UnicodeError, ValueError):
        return False


def observe_attributed_child(
    child: subprocess.Popen[bytes],
    *,
    executable: str,
    helper: str | Path,
    route_expected: Mapping[str, Any],
    deadline_at: float,
    clock: Callable[[], float] = time.monotonic,
    screen_frame: Mapping[str, Any] | Callable[[], Mapping[str, Any] | None] | None = None,
) -> dict[str, str]:
    """Keep callback signals separate and ask only after matching the child's on-screen window.

    ``screen_frame`` is optional model-frame evidence. When supplied, the
    first-screen predicate must classify it ``game-authored`` before the
    confirmation prompt is reached; a blank or backdrop frame leaves
    ``visible_screen`` not-observed and never prompts.
    """
    started_at = clock()
    remaining = deadline_at - started_at
    if remaining <= 0:
        return parse_adapter_observations("")
    reserve = min(LOG_DRAIN_CONFIRMATION_RESERVE_SECONDS, remaining * 0.9)
    drain_budget = remaining - reserve
    drain_deadline = min(deadline_at, started_at + drain_budget)
    signals = (
        observe_child(child, deadline_at=drain_deadline, clock=clock)
        if drain_budget > 0
        else parse_adapter_observations("")
    )
    if deadline_at - clock() <= 0:
        return signals
    if screen_frame is None:
        # A visible window alone can never observe a first screen: without a
        # model-frame provider the requirement fails closed and we do not prompt.
        signals["visible_screen"] = "not-observed"
        return signals
    screen_classification = _classify_screen_frame(screen_frame)
    if screen_classification != "game-authored":
        # A blank, backdrop or malformed frame cannot support a visible screen.
        signals["visible_screen"] = "not-observed"
        return signals
    inventory = inventory_host(
        executable,
        helper,
        process_ids=(child.pid, route_expected["owner_pid"]),
        deadline_at=deadline_at,
        clock=clock,
    )
    if deadline_at - clock() <= 0:
        return signals
    attributed = _derive_spawned_route(child, executable, inventory, route_expected, deadline_at=deadline_at, clock=clock)
    if attributed is None:
        return signals
    _full_route, task_window = attributed
    if deadline_at - clock() <= 0:
        return signals
    if confirm_visible_screen(task_window, deadline_at=deadline_at, clock=clock):
        signals["visible_screen"] = "observed"
    return signals


def _derive_spawned_route(
    child: Any,
    executable: str,
    inventory: Mapping[str, Any],
    route_expected: Mapping[str, Any],
    *,
    deadline_at: float | None = None,
    clock: Callable[[], float] = time.monotonic,
) -> tuple[dict[str, Any], str] | None:
    """Build the task half of the route from the already spawned owned child."""
    if deadline_at is not None and deadline_at - clock() <= 0:
        return None
    if not child_identity(child, executable, expected_cdhash=route_expected.get("owner_cdhash")):
        return None
    if deadline_at is not None and deadline_at - clock() <= 0:
        return None
    owner_route = {
        key: route_expected.get(key)
        for key in (
            "task_executable", "task_config", "owner_pid", "owner_start", "owner_config", "owner_window", "owner_cdhash"
        )
        if key in route_expected or key != "owner_cdhash"
    }
    if validate_owner_route(inventory, owner_route, task_absent=False).get("eligible") is not True:
        return None
    if deadline_at is not None and deadline_at - clock() <= 0:
        return None
    processes = inventory.get("processes", [])
    windows = inventory.get("windows", [])
    task = [row for row in processes if row.get("pid") == child.pid]
    task_windows = [row for row in windows if row.get("pid") == child.pid]
    if (
        len(task) != 1
        or len(task_windows) != 1
        or task[0].get("parent_pid") != os.getpid()
        or task[0].get("executable") != os.path.realpath(executable)
        or task[0].get("config") != route_expected.get("task_config")
        or route_expected.get("owner_cdhash") is not None
        and task[0].get("cdhash") != route_expected.get("owner_cdhash")
    ):
        return None
    full_route = {
        "task_pid": child.pid,
        "task_start": task[0]["start"],
        "task_executable": os.path.realpath(executable),
        "task_parent_pid": os.getpid(),
        "task_config": route_expected["task_config"],
        "task_window": task_windows[0]["id"],
        "owner_pid": route_expected["owner_pid"],
        "owner_start": route_expected["owner_start"],
        "owner_config": route_expected["owner_config"],
        "owner_window": route_expected["owner_window"],
    }
    if validate_route(inventory, full_route).get("eligible") is not True:
        return None
    if deadline_at is not None and deadline_at - clock() <= 0:
        return None
    return full_route, task_windows[0]["id"]


def child_identity(
    child: Any,
    executable: str,
    parent_pid: int | None = None,
    *,
    process_source: Callable[[Sequence[int], str | None], Any] | None = None,
    expected_cdhash: str | None = None,
) -> bool:
    if not isinstance(child, subprocess.Popen) or child.pid <= 0 or child.poll() is not None:
        return False
    try:
        if sys.platform != "darwin" or not isinstance(child.args, (list, tuple)):
            return False
        expected_executable = os.path.realpath(executable)
        if not child.args or not isinstance(child.args[0], str) or os.path.realpath(child.args[0]) != expected_executable:
            return False
        expected_config = _parse_config_arg(list(child.args))
        if expected_config is None:
            return False
        source = process_source or _darwin_process_source
        records = source((child.pid,), expected_executable)
        parsed = parse_process_snapshot(records, expected_executable)
        return parsed["complete"] and any(
            row["pid"] == child.pid
            and row["parent_pid"] == (parent_pid or os.getpid())
            and row["executable"] == expected_executable
            and row["config"] == os.path.realpath(expected_config)
            and (expected_cdhash is None or _process_cdhash_matches(row, expected_cdhash))
            for row in parsed["processes"]
        )
    except (OSError, UnicodeError, TypeError, ValueError):
        return False


def stop_owned_child(
    child: Any,
    *,
    executable: str,
    parent_pid: int | None = None,
    expected_cdhash: str | None = None,
    timeout: float = CHILD_STOP_SECONDS,
) -> bool:
    """Stop and reap only the supplied task-owned direct child, never a PID by name."""
    if not isinstance(child, subprocess.Popen):
        return False
    if child.poll() is not None:
        _close_child_outputs(child)
        return True
    if timeout <= 0 or timeout > CHILD_STOP_SECONDS:
        return False
    if not child_identity(child, executable, parent_pid, expected_cdhash=expected_cdhash):
        return False
    try:
        child.send_signal(signal.SIGTERM)
        child.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        if not child_identity(child, executable, parent_pid, expected_cdhash=expected_cdhash):
            return False
        try:
            child.send_signal(signal.SIGKILL)
            child.wait(timeout=timeout)
        except (OSError, subprocess.TimeoutExpired):
            return False
    except OSError:
        return False
    _close_child_outputs(child)
    return child.poll() is not None


def _close_child_outputs(child: subprocess.Popen[bytes]) -> None:
    for handle in (getattr(child, "stdout", None), getattr(child, "stderr", None)):
        try:
            if handle is not None:
                handle.close()
        except (OSError, ValueError):
            pass
    for fd in getattr(child, "_phase21_log_fds", ()):
        try:
            os.close(fd)
        except OSError:
            pass
    child._phase21_log_fds = ()  # type: ignore[attr-defined]


def build_observation_record(
    *,
    stage: str,
    status: str,
    reason: str,
    controls: Mapping[str, str],
    timings_ms: Mapping[str, int] | None = None,
    admission_status: str,
    admission_reason: str,
    scene_status: str,
    scene_reason: str,
    areas: Mapping[str, str],
    effects: Mapping[str, int] | None = None,
    attempt_state: str = "not-started",
    attempt_count: int = 0,
    rollback_verified: bool = False,
    cleanup: Mapping[str, bool] | None = None,
    signals: Mapping[str, str] | None = None,
    perceptual: Mapping[str, Any] | None = None,
    screen_classification: str | None = None,
) -> dict[str, Any]:
    signal_values = dict(signals or {name: "not-observed" for name in SIGNALS})
    if perceptual is None:
        if screen_classification is not None:
            if screen_classification not in FIRST_SCREEN_SCREEN_KINDS:
                raise ValueError("unknown first-screen classification")
            screen_kind = screen_classification
        elif status == "eligible" and signal_values.get("visible_screen") == "observed":
            # The tightened observer observes a visible screen only after a
            # game-authored model frame and a positive owner confirmation, so a
            # validated eligible transaction result implies both.
            screen_kind = "game-authored"
        else:
            screen_kind = "not-established"
        if screen_kind != "game-authored":
            # Only a game-authored frame may support a visible first screen.
            signal_values["visible_screen"] = "not-observed"
        perceptual = {
            "owner_confirmed": status == "eligible" and screen_kind == "game-authored",
            "screen_kind": screen_kind,
        }
    record = {
        "schema": "phase25-owner-observation-v2",
        "stage": stage,
        "status": status,
        "decision_reason": reason,
        "attempt_state": attempt_state,
        "attempt_count": attempt_count,
        "controls": dict(controls),
        "timings_ms": dict(timings_ms or {key: 0 for key in controls}),
        "admission": {"status": admission_status, "reason": admission_reason},
        "scene": {"status": scene_status, "reason": scene_reason},
        "areas": dict(areas),
        "effects": dict(effects or {"install": 0, "launch": 0, "shutdown": 0, "restore": 0}),
        "rollback_verified": rollback_verified,
        "cleanup": dict(cleanup or {"scratch_removed": True, "staging_removed": True, "child_reaped": True}),
        "signals": signal_values,
        "perceptual": dict(perceptual),
    }
    return record


def _zero_effect_record(stage: str, reason: str) -> dict[str, Any]:
    """Build a valid zero-effect refusal record for a rejected intake input."""
    controls = {name: "not-run" for name in ("transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract")}
    return build_observation_record(
        stage=stage,
        status="blocked",
        reason=reason,
        controls=controls,
        admission_status="not-assessed",
        admission_reason=reason,
        scene_status="not-assessed",
        scene_reason=reason,
        areas={area: "not-assessed" for area in AREAS},
    )


def run_no_launch(stage: str, record_path: str | Path | None = None) -> dict[str, Any]:
    """Build, validate and write the zero-effect ``runtime.request-missing`` record.

    This is the expected Phase 26 outcome when no owner guarded request is
    staged. It short-circuits before any private root, retained control, owner
    route, admission, install, spawn or confirmation, so an absent request has
    no owner effect. The record is validated before it is written; an invalid
    record raises rather than reaching the tracked path.
    """
    record = _zero_effect_record(stage, "runtime.request-missing")
    if not validate_observation_record(record):
        raise ValueError("observation record violates the fixed schema")
    write_observation_document(record, record_path or OBSERVATION_PATH)
    return record


def render_observation_document(record: Mapping[str, Any]) -> str:
    if not validate_observation_record(record):
        raise ValueError("observation record violates the fixed schema")
    encoded = json.dumps(record, ensure_ascii=True, sort_keys=True, indent=2)
    return _JSON_PREFIX + encoded + "\n" + _JSON_SUFFIX


def read_observation_document(
    path: str | Path = OBSERVATION_PATH,
    *,
    validator: Callable[[Mapping[str, Any]], bool] | None = None,
) -> dict[str, Any] | None:
    target = Path(path)
    check = validator or validate_observation_record
    try:
        info = target.lstat()
        if not stat.S_ISREG(info.st_mode) or stat.S_ISLNK(info.st_mode) or info.st_size > 128 * 1024:
            return None
        text = target.read_text(encoding="utf-8", errors="strict")
        if not text.startswith(_JSON_PREFIX) or not text.endswith(_JSON_SUFFIX):
            return None
        encoded = text[len(_JSON_PREFIX) : -len(_JSON_SUFFIX)]
        if not encoded.endswith("\n"):
            return None
        record = json.loads(encoded)
        if not check(record) or render_observation_document(record) != text:
            return None
        return record
    except (OSError, UnicodeError, json.JSONDecodeError, ValueError, RecursionError):
        return None


def write_observation_document(record: Mapping[str, Any], path: str | Path = OBSERVATION_PATH) -> None:
    target = Path(path)
    target.parent.mkdir(mode=0o755, parents=True, exist_ok=True)
    data = render_observation_document(record).encode("utf-8")
    temp = target.with_name(target.name + f".tmp-{os.getpid()}")
    fd = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temp, target)
        parent_fd = os.open(target.parent, os.O_RDONLY)
        try:
            os.fsync(parent_fd)
        finally:
            os.close(parent_fd)
    except BaseException:
        try:
            temp.unlink()
        except OSError:
            pass
        raise


def _run_control(root: Path, name: str, argv: list[str], *, timeout: float) -> tuple[str, int]:
    log_dir = root / "logs"
    log_dir.mkdir(mode=0o700, parents=True, exist_ok=True)
    stdout_path, stderr_path = log_dir / f"{name}.stdout", log_dir / f"{name}.stderr"
    started = time.monotonic_ns()
    try:
        with stdout_path.open("wb") as stdout, stderr_path.open("wb") as stderr:
            result = subprocess.run(
                argv,
                cwd=REPO_ROOT,
                stdin=subprocess.DEVNULL,
                stdout=stdout,
                stderr=stderr,
                close_fds=True,
                timeout=timeout,
                check=False,
            )
        os.chmod(stdout_path, 0o600)
        os.chmod(stderr_path, 0o600)
    except (OSError, subprocess.TimeoutExpired):
        return "failed", max(0, (time.monotonic_ns() - started) // 1_000_000)
    return ("passed" if result.returncode == 0 else "failed"), max(
        0, (time.monotonic_ns() - started) // 1_000_000
    )


def run_retained_controls(root: Path) -> tuple[dict[str, str], dict[str, int]]:
    controls = {"transaction": "not-run", "sram_preflight": "not-run", "sram_case": "not-run", "candidate_prepare": "not-run", "libretro_contract": "not-run"}
    timings = {name: 0 for name in controls}
    checks = REPO_ROOT / "checks"
    controls["transaction"], timings["transaction"] = _run_control(
        root, "transaction-controls", ["/bin/bash", str(checks / "phase21-transaction-controls.sh")], timeout=90
    )
    controls["sram_preflight"], timings["sram_preflight"] = _run_control(
        root,
        "sram-preflight",
        ["/bin/bash", str(checks / "libretro-contract.sh"), "--preflight-sram-control"],
        timeout=120,
    )
    controls["sram_case"], timings["sram_case"] = _run_control(
        root,
        "sram-case",
        ["/bin/bash", str(checks / "libretro-contract.sh"), "--case", "sram"],
        timeout=180,
    )
    if controls["sram_preflight"] == "passed" and controls["sram_case"] == "passed":
        controls["candidate_prepare"], timings["candidate_prepare"] = _run_control(
            root,
            "candidate-prepare",
            ["/bin/bash", str(checks / "phase21-admission.sh"), "--prepare", str(root)],
            timeout=240,
        )
    controls["libretro_contract"], timings["libretro_contract"] = _run_control(
        root,
        "libretro-contract",
        ["/bin/bash", str(checks / "libretro-contract.sh")],
        timeout=240,
    )
    if not _restrict_private_tree_permissions(root):
        controls["candidate_prepare"] = "failed"
    return controls, timings


def _write_empty_scene(root: Path, request: Mapping[str, Any], snapshot: Mapping[str, Any], model_revision: str) -> dict[str, Any]:
    image_revision = str(request.get("image_revision", "unresolved"))
    identities = {
        "profile": request.get("profile"),
        "image_revision": image_revision,
        "image_identity": snapshot["sha256"],
        "image_size": snapshot["size"],
        "model_revision": model_revision,
        "source_identities": {},
        "checkout_marker": OWNER_MARKER,
    }
    manifest = {
        "image_revision": image_revision,
        "image_identity": snapshot["sha256"],
        "model_revision": model_revision,
        "evidence": [],
    }
    (root / "evidence.json").write_text(json.dumps(manifest, sort_keys=True) + "\n", encoding="utf-8")
    os.chmod(root / "evidence.json", 0o600)
    return identities


def _request_scene_receipts(
    root: Path,
    manifest: Mapping[str, Any],
    identities: Mapping[str, Any],
) -> dict[str, Any]:
    """Copy bounded, revision-matched owner evidence into private task scratch."""
    evidence_rows = manifest.get("evidence")
    scene_rows = manifest.get("scene")
    if not isinstance(evidence_rows, list) or not isinstance(scene_rows, list) or len(scene_rows) != len(AREAS):
        raise PrivateInputError("scene-receipt-invalid")
    source_root = REPO_ROOT.resolve(strict=True)
    source_identities: dict[str, str] = {}
    manifest_entries: list[dict[str, Any]] = []
    sources_dir = root / "evidence-sources"
    sources_dir.mkdir(mode=0o700)
    for raw in evidence_rows:
        if not isinstance(raw, dict):
            raise PrivateInputError("scene-receipt-invalid")
        entry = dict(raw)
        role = entry.get("role")
        if role in {"model", "absence"}:
            requested_path = entry.get("source_path")
            if not isinstance(requested_path, str) or not requested_path or Path(requested_path).is_absolute():
                raise PrivateInputError("scene-receipt-invalid")
            source_relative = Path(requested_path)
            if any(part in {"", ".", ".."} for part in source_relative.parts):
                raise PrivateInputError("scene-receipt-invalid")
            try:
                source = (source_root / source_relative).resolve(strict=True)
                if not source.is_relative_to(source_root):
                    raise PrivateInputError("scene-receipt-invalid")
                source_info = source.lstat()
                if not stat.S_ISREG(source_info.st_mode) or stat.S_ISLNK(source_info.st_mode):
                    raise PrivateInputError("scene-receipt-invalid")
                relative = source.relative_to(source_root).as_posix()
                tracked = subprocess.run(
                    ["git", "ls-files", "--error-unmatch", "--", relative],
                    cwd=source_root,
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.DEVNULL,
                    close_fds=True,
                    timeout=3,
                    check=False,
                )
                committed = subprocess.run(
                    ["git", "show", f"HEAD:{relative}"],
                    cwd=source_root,
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.DEVNULL,
                    close_fds=True,
                    timeout=3,
                    check=False,
                )
                current_bytes = source.read_bytes()
                if tracked.returncode != 0 or committed.returncode != 0 or current_bytes != committed.stdout:
                    raise PrivateInputError("scene-evidence-stale")
            except (OSError, subprocess.TimeoutExpired) as exc:
                raise PrivateInputError("scene-evidence-stale") from exc
            source_identity = _sha256(current_bytes)
            if entry.get("source_identity") != source_identity:
                raise PrivateInputError("scene-evidence-stale")
            try:
                lines = current_bytes.decode("utf-8", errors="strict").splitlines()
                start, end = entry.get("start"), entry.get("end")
                if type(start) is not int or type(end) is not int or start < 1 or end < start or end > len(lines):
                    raise PrivateInputError("scene-receipt-invalid")
                locator = entry.get("locator")
                locator_start = f"model@{relative}:{start}"
                locator_range = f"{locator_start}-{end}"
                if locator not in {locator_start, locator_range}:
                    raise PrivateInputError("scene-receipt-invalid")
            except UnicodeDecodeError as exc:
                raise PrivateInputError("scene-receipt-invalid") from exc
            evidence_id = entry.get("id")
            if not isinstance(evidence_id, str) or evidence_id in source_identities:
                raise PrivateInputError("scene-receipt-invalid")
            copied_path = sources_dir / f"source-{len(source_identities)}.txt"
            fd = os.open(copied_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            with os.fdopen(fd, "wb") as stream:
                stream.write(current_bytes)
                stream.flush()
                os.fsync(stream.fileno())
            entry["source_path"] = str(copied_path)
            source_identities[evidence_id] = source_identity
        elif role == "demand":
            if "source_path" in entry:
                raise PrivateInputError("scene-receipt-invalid")
        else:
            raise PrivateInputError("scene-receipt-invalid")
        manifest_entries.append(entry)

    normalized_rows: list[str] = []
    dispositions: list[str] = []
    for expected_area, raw in zip(AREAS, scene_rows, strict=True):
        if not isinstance(raw, dict) or set(raw) != {"area", "disposition", "demand", "support"}:
            raise PrivateInputError("scene-receipt-invalid")
        area, disposition = raw["area"], raw["disposition"]
        demand, support = raw["demand"], raw["support"]
        if area != expected_area or not isinstance(disposition, str):
            raise PrivateInputError("scene-receipt-invalid")
        if any(not isinstance(item, str) or len(item) > 1200 or any(ord(c) < 0x20 or ord(c) == 0x7f for c in item) for item in (demand, support)):
            raise PrivateInputError("scene-receipt-invalid")
        normalized_rows.append(f"{area}\t{disposition}\t{demand}\t{support}")
        dispositions.append(disposition)
    if not evidence_rows:
        raise PrivateInputError("scene-receipt-invalid")
    if "blocked" in dispositions:
        decision, reason = "blocked", "analysis-blocked"
    elif "unsupported" in dispositions:
        decision, reason = "refused", "unsupported-feature"
    elif "unknown" in dispositions:
        decision, reason = "unknown", "unknown-demand"
    elif all(value in {"supported", "not-needed"} for value in dispositions):
        decision, reason = "eligible", "none"
    else:
        raise PrivateInputError("scene-receipt-invalid")
    if reason != "none":
        normalized_rows.append(f"reason\t{reason}")
    normalized_rows.append(f"decision\t{decision}")
    manifest = {
        "image_revision": identities["image_revision"],
        "image_identity": identities["image_identity"],
        "model_revision": identities["model_revision"],
        "evidence": manifest_entries,
    }
    evidence_path = root / "evidence.json"
    evidence_path.write_text(json.dumps(manifest, sort_keys=True) + "\n", encoding="utf-8")
    os.chmod(evidence_path, 0o600)
    scene_path = root / "scene.tsv"
    scene_path.write_text("\n".join(normalized_rows) + "\n", encoding="utf-8")
    os.chmod(scene_path, 0o600)
    return dict(identities, source_identities=source_identities)


def _read_admission_summary(path: Path) -> dict[str, str]:
    _safe_regular_file(path, owner_only=True)
    text = path.read_text(encoding="utf-8", errors="strict")
    if len(text.encode("utf-8")) > 16 * 1024 or not text.endswith("\n"):
        raise PrivateInputError("runtime.inspection-failed")
    rows: dict[str, str] = {}
    for line in text[:-1].split("\n"):
        fields = line.split("\t")
        if len(fields) != 2 or not fields[0] or not fields[1] or fields[0] in rows:
            raise PrivateInputError("runtime.inspection-failed")
        rows[fields[0]] = fields[1]
    if rows.get("decision") not in {"admitted", "refused", "unknown", "blocked"}:
        raise PrivateInputError("runtime.inspection-failed")
    return rows


def _admission_status(
    root: Path,
    request: Mapping[str, Any],
    snapshot: Mapping[str, Any],
    evidence: Mapping[str, Any] | None = None,
) -> tuple[dict[str, Any], dict[str, str], str, str, dict[str, Any]]:
    model_revision = subprocess.run(
        ["git", "rev-parse", "--verify", "HEAD"], cwd=REPO_ROOT, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        stdin=subprocess.DEVNULL, close_fds=True, timeout=3, check=False,
    )
    if model_revision.returncode != 0:
        raise PrivateInputError("runtime.inspection-failed")
    try:
        revision = model_revision.stdout.decode("ascii", errors="strict").strip()
    except UnicodeDecodeError as exc:
        raise PrivateInputError("runtime.inspection-failed") from exc
    identities = _write_empty_scene(root, request, snapshot, "model@" + revision)
    with (root / "logs/admission.stdout").open("wb") as stdout, (root / "logs/admission.stderr").open("wb") as stderr:
        probe = subprocess.run(
            ["/bin/bash", str(REPO_ROOT / "checks/phase21-admission.sh"), "--probe", str(root), str(snapshot["path"])],
            cwd=REPO_ROOT,
            stdin=subprocess.DEVNULL,
            stdout=stdout,
            stderr=stderr,
            close_fds=True,
            timeout=60,
            check=False,
        )
    if probe.returncode not in {0, 1}:
        raise PrivateInputError("runtime.inspection-failed")
    admission = _read_admission_summary(root / "admission.tsv")
    if admission["decision"] == "admitted":
        if evidence is None:
            scene_lines = "".join(f"{area}\tunknown\t\t\n" for area in AREAS)
            scene_lines += "reason\tunknown-demand\ndecision\tunknown\n"
            (root / "scene.tsv").write_text(scene_lines, encoding="utf-8")
            os.chmod(root / "scene.tsv", 0o600)
            result = evaluate_receipts(root, identities)
            areas = {area: result.get("areas", {}).get(area, "not-assessed") for area in AREAS}
            return result, areas, "admitted", "none", identities
        try:
            request_identities = _request_scene_receipts(root, evidence, identities)
        except PrivateInputError as exc:
            if exc.reason not in {"scene-receipt-invalid", "scene-evidence-stale"}:
                raise
            invalid = {"decision": "invalid", "reason": exc.reason, "exit_code": 2, "areas": {}}
            return invalid, {area: "not-assessed" for area in AREAS}, "admitted", "none", identities
        identities = request_identities
        admission_status, admission_reason = "admitted", "none"
        result = evaluate_receipts(root, identities)
        areas = {area: result.get("areas", {}).get(area, "not-assessed") for area in AREAS}
        return result, areas, admission_status, admission_reason, identities
    else:
        scene_lines = "".join(f"{area}\tnot-assessed\t\t\n" for area in AREAS)
        scene_lines += f"reason\tadmission-{admission['decision']}\ndecision\t{admission['decision']}\n"
        admission_status, admission_reason = admission["decision"], admission.get("reason", "runtime.inspection-failed")
        (root / "scene.tsv").write_text(scene_lines, encoding="utf-8")
        os.chmod(root / "scene.tsv", 0o600)
        result = evaluate_receipts(root, identities)
        areas = {area: result.get("areas", {}).get(area, "not-assessed") for area in AREAS}
        return result, areas, admission_status, admission_reason, identities


def _rename_noreplace_at(directory_fd: int, source: str, destination: str) -> None:
    """Atomically rename one directory entry without replacing an existing name."""
    libc = ctypes.CDLL(None, use_errno=True)
    if sys.platform == "darwin":
        rename = getattr(libc, "renameatx_np", None)
        flags = 0x00000004  # RENAME_EXCL
    elif sys.platform.startswith("linux"):
        rename = getattr(libc, "renameat2", None)
        flags = 0x00000001  # RENAME_NOREPLACE
    else:
        rename = None
        flags = 0
    if rename is None:
        raise OSError(getattr(os, "ENOTSUP", 95), "no-replace rename is unavailable")
    rename.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
    rename.restype = ctypes.c_int
    result = rename(directory_fd, os.fsencode(source), directory_fd, os.fsencode(destination), flags)
    if result != 0:
        error_number = ctypes.get_errno()
        raise OSError(error_number or getattr(os, "EIO", 5), "no-replace rename failed")


@contextmanager
def _blocked_sigint():
    mask_signals = getattr(signal, "pthread_sigmask", None)
    if not callable(mask_signals):
        yield
        return
    prior = mask_signals(signal.SIG_BLOCK, {signal.SIGINT})
    try:
        yield
    finally:
        mask_signals(signal.SIG_SETMASK, prior)


_ROOT_CLEANUP_SCHEMA = "phase21-root-cleanup-v1"
_ROOT_CLEANUP_PHASES = {"active", "prepared", "renamed", "restored", "removing", "contents-removed", "complete"}


def _write_cleanup_binding(
    parent_fd: int,
    binding_name: str,
    binding_identity: list[tuple[int, int] | None],
    record: Mapping[str, Any],
    *,
    boundary: Callable[[str], None] | None = None,
) -> None:
    """Atomically publish a complete cleanup record while its parent is locked."""
    payload = json.dumps(record, sort_keys=True, separators=(",", ":")).encode("utf-8")
    if len(payload) > 4096:
        raise OSError("cleanup binding exceeded its fixed size")
    expected_identity = binding_identity[0]
    if expected_identity is None:
        try:
            os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
        except FileNotFoundError:
            pass
        else:
            raise OSError("cleanup binding appeared before its initial publish")
    else:
        current = os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
        if (
            not stat.S_ISREG(current.st_mode)
            or stat.S_ISLNK(current.st_mode)
            or current.st_uid != os.getuid()
            or stat.S_IMODE(current.st_mode) != 0o600
            or current.st_nlink != 1
            or (current.st_dev, current.st_ino) != expected_identity
        ):
            raise OSError("cleanup binding identity changed")

    temporary_name = f".{binding_name}.tmp-{uuid.uuid4().hex}"
    temporary_fd = -1
    temporary_identity: tuple[int, int] | None = None
    published = False
    phase = str(record.get("phase", "unknown"))

    def mark(boundary_name: str) -> None:
        if callable(boundary):
            boundary(f"cleanup-journal-{phase}-{boundary_name}")

    try:
        temporary_fd = os.open(
            temporary_name,
            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            0o600,
            dir_fd=parent_fd,
        )
        temporary_info = os.fstat(temporary_fd)
        temporary_identity = (temporary_info.st_dev, temporary_info.st_ino)
        if (
            not stat.S_ISREG(temporary_info.st_mode)
            or temporary_info.st_uid != os.getuid()
            or stat.S_IMODE(temporary_info.st_mode) != 0o600
            or temporary_info.st_nlink != 1
        ):
            raise OSError("temporary cleanup journal identity is unsafe")
        mark("before-write")
        offset = 0
        while offset < len(payload):
            written = os.write(temporary_fd, payload[offset:])
            if written <= 0:
                raise OSError("temporary cleanup journal write made no progress")
            offset += written
        mark("after-write")
        os.fsync(temporary_fd)
        mark("after-file-fsync")
        if expected_identity is None:
            try:
                os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
            except FileNotFoundError:
                pass
            else:
                raise OSError("cleanup binding appeared before atomic replace")
        else:
            current = os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
            if (current.st_dev, current.st_ino) != expected_identity:
                raise OSError("cleanup binding changed before atomic replace")
        mark("before-replace")
        with _blocked_sigint():
            os.replace(
                temporary_name,
                binding_name,
                src_dir_fd=parent_fd,
                dst_dir_fd=parent_fd,
            )
            binding_identity[0] = temporary_identity
            published = True
            mark("after-replace")
            os.fsync(parent_fd)
            mark("after-dir-fsync")
    except BaseException:
        if not published and temporary_fd >= 0 and temporary_identity is not None:
            try:
                current = os.stat(temporary_name, dir_fd=parent_fd, follow_symlinks=False)
                pinned = os.fstat(temporary_fd)
                if (
                    stat.S_ISREG(current.st_mode)
                    and (current.st_dev, current.st_ino) == temporary_identity
                    and (pinned.st_dev, pinned.st_ino) == temporary_identity
                ):
                    os.unlink(temporary_name, dir_fd=parent_fd)
                    os.fsync(parent_fd)
            except OSError:
                # The recognizable temporary name is a deliberate blocker for
                # the next recovery scan; never remove an inode we cannot pin.
                pass
        raise
    finally:
        if temporary_fd >= 0:
            try:
                os.close(temporary_fd)
            except OSError:
                pass


def _valid_cleanup_binding(record: Any, expected_root_name: str) -> bool:
    keys = {
        "schema", "root_name", "quarantine_name", "phase", "dev", "ino", "uid", "gid", "mode",
        "acl_sha256", "marker_dev", "marker_ino",
    }
    return (
        isinstance(record, dict)
        and set(record) == keys
        and record.get("schema") == _ROOT_CLEANUP_SCHEMA
        and record.get("root_name") == expected_root_name
        and isinstance(record.get("quarantine_name"), str)
        and Path(record["quarantine_name"]).name == record["quarantine_name"]
        and record["quarantine_name"].startswith(f".{expected_root_name}.cleanup-")
        and re.fullmatch(r"[a-f0-9]{32}", record["quarantine_name"][len(f".{expected_root_name}.cleanup-"):]) is not None
        and record.get("phase") in _ROOT_CLEANUP_PHASES
        and all(type(record.get(key)) is int and record[key] >= 0 for key in ("dev", "ino", "uid", "gid", "mode", "marker_dev", "marker_ino"))
        and record["uid"] == os.getuid()
        and record["mode"] == 0o700
        and isinstance(record.get("acl_sha256"), str)
        and re.fullmatch(r"[0-9a-f]{64}", record["acl_sha256"]) is not None
    )


def _cleanup_entry_state(
    parent_fd: int,
    entry_name: str,
    record: Mapping[str, Any],
) -> tuple[str, int]:
    """Open and pin the expected cleanup root entry without following links."""
    try:
        entry = os.stat(entry_name, dir_fd=parent_fd, follow_symlinks=False)
    except FileNotFoundError:
        return "missing", -1
    except OSError:
        return "unsafe", -1
    expected_identity = (record["dev"], record["ino"])
    if (
        not stat.S_ISDIR(entry.st_mode)
        or stat.S_ISLNK(entry.st_mode)
        or (entry.st_dev, entry.st_ino) != expected_identity
        or entry.st_uid != record["uid"]
        or entry.st_gid != record["gid"]
        or stat.S_IMODE(entry.st_mode) != record["mode"]
    ):
        return "unsafe", -1
    try:
        fd = os.open(
            entry_name,
            os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=parent_fd,
        )
    except OSError:
        return "unsafe", -1
    try:
        pinned = os.fstat(fd)
        if (
            (pinned.st_dev, pinned.st_ino) != expected_identity
            or pinned.st_uid != record["uid"]
            or pinned.st_gid != record["gid"]
            or stat.S_IMODE(pinned.st_mode) != record["mode"]
            or _directory_acl_fingerprint(fd) != record["acl_sha256"]
        ):
            os.close(fd)
            return "unsafe", -1
    except Exception:
        os.close(fd)
        return "unsafe", -1
    return "match", fd


def _remove_cleanup_binding_file(
    parent_fd: int,
    binding_name: str,
    binding_identity: list[tuple[int, int] | None],
) -> bool:
    try:
        current = os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
        expected_identity = binding_identity[0]
        if (
            expected_identity is None
            or not stat.S_ISREG(current.st_mode)
            or current.st_uid != os.getuid()
            or stat.S_IMODE(current.st_mode) != 0o600
            or current.st_nlink != 1
            or (current.st_dev, current.st_ino) != expected_identity
        ):
            return False
        os.unlink(binding_name, dir_fd=parent_fd)
        os.fsync(parent_fd)
        try:
            os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
            return False
        except FileNotFoundError:
            return True
    except OSError:
        return False


def _root_has_exact_owner_marker(parent_fd: int, root_name: str) -> bool:
    """Return true only for a pinned task root with the exact private marker."""
    try:
        entry = os.stat(root_name, dir_fd=parent_fd, follow_symlinks=False)
    except FileNotFoundError:
        return False
    if (
        not stat.S_ISDIR(entry.st_mode)
        or stat.S_ISLNK(entry.st_mode)
        or entry.st_uid != os.getuid()
        or stat.S_IMODE(entry.st_mode) != 0o700
    ):
        raise OSError("ambiguous fixed-prefix root entry")
    root_fd = os.open(
        root_name,
        os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
        dir_fd=parent_fd,
    )
    try:
        pinned_root = os.fstat(root_fd)
        if (pinned_root.st_dev, pinned_root.st_ino) != (entry.st_dev, entry.st_ino):
            raise OSError("fixed-prefix root changed while opening")
        _directory_acl_fingerprint(root_fd)
        try:
            marker_entry = os.stat("phase21-owner", dir_fd=root_fd, follow_symlinks=False)
        except FileNotFoundError:
            return False
        if (
            not stat.S_ISREG(marker_entry.st_mode)
            or stat.S_ISLNK(marker_entry.st_mode)
            or marker_entry.st_uid != os.getuid()
            or stat.S_IMODE(marker_entry.st_mode) != 0o600
            or marker_entry.st_nlink != 1
        ):
            raise OSError("ambiguous fixed-prefix owner marker")
        marker_fd = os.open(
            "phase21-owner",
            os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=root_fd,
        )
        try:
            pinned_marker = os.fstat(marker_fd)
            if (
                (pinned_marker.st_dev, pinned_marker.st_ino) != (marker_entry.st_dev, marker_entry.st_ino)
                or not stat.S_ISREG(pinned_marker.st_mode)
                or pinned_marker.st_uid != os.getuid()
                or stat.S_IMODE(pinned_marker.st_mode) != 0o600
                or pinned_marker.st_nlink != 1
            ):
                raise OSError("fixed-prefix owner marker changed while opening")
            marker_bytes = os.read(marker_fd, 257)
            if marker_bytes != (OWNER_MARKER + "\n").encode("utf-8"):
                raise OSError("fixed-prefix owner marker is malformed")
        finally:
            os.close(marker_fd)
        return True
    finally:
        os.close(root_fd)


def _remove_unbound_empty_root(
    parent: Path,
    parent_identity: Mapping[str, Any],
    parent_fd: int,
    root_name: str,
    *,
    boundary: Callable[[str], None] | None = None,
) -> bool:
    """Remove only a pinned, private, demonstrably empty pre-marker root."""
    root_fd = -1
    try:
        _check_private_directory(parent, parent_identity, parent_fd)
        try:
            entry = os.stat(root_name, dir_fd=parent_fd, follow_symlinks=False)
        except FileNotFoundError:
            return True
        if (
            not stat.S_ISDIR(entry.st_mode)
            or stat.S_ISLNK(entry.st_mode)
            or entry.st_uid != os.getuid()
            or stat.S_IMODE(entry.st_mode) != 0o700
        ):
            return False
        root = parent / root_name
        identity, root_fd = _open_private_directory(root)
        pinned = os.fstat(root_fd)
        if (
            (pinned.st_dev, pinned.st_ino, pinned.st_uid, pinned.st_gid, stat.S_IMODE(pinned.st_mode))
            != (entry.st_dev, entry.st_ino, os.getuid(), entry.st_gid, 0o700)
        ):
            return False
        _check_private_directory(root, identity, root_fd)
        if os.listdir(root_fd):
            return False
        _check_private_directory(parent, parent_identity, parent_fd)
        _check_private_directory(root, identity, root_fd)
        current = os.stat(root_name, dir_fd=parent_fd, follow_symlinks=False)
        pinned = os.fstat(root_fd)
        if (
            not stat.S_ISDIR(current.st_mode)
            or stat.S_ISLNK(current.st_mode)
            or (current.st_dev, current.st_ino) != (pinned.st_dev, pinned.st_ino)
            or os.listdir(root_fd)
        ):
            return False
        if callable(boundary):
            boundary("before-startup-orphan-root-rmdir")
        os.rmdir(root_name, dir_fd=parent_fd)
        if callable(boundary):
            boundary("after-startup-orphan-root-rmdir-before-parent-fsync")
        os.fsync(parent_fd)
        _check_private_directory(parent, parent_identity, parent_fd)
        try:
            os.stat(root_name, dir_fd=parent_fd, follow_symlinks=False)
            return False
        except FileNotFoundError:
            if callable(boundary):
                boundary("after-startup-orphan-root-absence-check")
            return True
    except Exception:
        return False
    finally:
        if root_fd >= 0:
            try:
                os.close(root_fd)
            except OSError:
                pass


def _assessment_has_unresolved_transaction_at(root_fd: int) -> bool:
    for name in (".phase21-journal.json", ".phase21-original-backup"):
        try:
            os.stat(name, dir_fd=root_fd, follow_symlinks=False)
        except FileNotFoundError:
            continue
        except OSError:
            return True
        return True
    try:
        fd = os.open(".phase21-attempt.json", os.O_RDONLY | os.O_NOFOLLOW, dir_fd=root_fd)
    except FileNotFoundError:
        return False
    except OSError:
        return True
    try:
        info = os.fstat(fd)
        if (
            not stat.S_ISREG(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) & 0o077
            or info.st_size > 4096
        ):
            return True
        payload = os.read(fd, 4097)
    except OSError:
        return True
    finally:
        os.close(fd)
    if len(payload) > 4096:
        return True
    try:
        value = json.loads(payload.decode("utf-8", errors="strict"))
    except (UnicodeDecodeError, json.JSONDecodeError, RecursionError):
        return True
    return not isinstance(value, dict) or value.get("state") not in {"completed", "consumed"}


def _private_tree_owned_and_nofollow(directory_fd: int) -> bool:
    """Require every cleanup entry to remain a private current-UID file or directory."""
    try:
        for name in os.listdir(directory_fd):
            info = os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
            if stat.S_ISLNK(info.st_mode) or info.st_uid != os.getuid() or stat.S_IMODE(info.st_mode) & 0o077:
                return False
            if stat.S_ISDIR(info.st_mode):
                child_fd = os.open(
                    name,
                    os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                    dir_fd=directory_fd,
                )
                try:
                    child_info = os.fstat(child_fd)
                    if (
                        (child_info.st_dev, child_info.st_ino) != (info.st_dev, info.st_ino)
                        or _directory_acl_fingerprint(child_fd)
                        != hashlib.sha256(b"phase21-no-extended-acl-v1").hexdigest()
                        or not _private_tree_owned_and_nofollow(child_fd)
                    ):
                        return False
                finally:
                    os.close(child_fd)
            elif not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
                return False
        return True
    except (OSError, RuntimeError, ValueError):
        return False


def _restrict_private_tree_permissions(root: Path) -> bool:
    """Pin and restrict generated assessment scratch before the guarded root cleanup."""
    root_fd = -1
    try:
        expected_identity, root_fd = _open_private_directory(root)
        root_info = os.fstat(root_fd)
        if (
            root_info.st_uid != os.getuid()
            or stat.S_IMODE(root_info.st_mode) != 0o700
            or _directory_acl_fingerprint(root_fd) != hashlib.sha256(b"phase21-no-extended-acl-v1").hexdigest()
        ):
            return False

        def restrict_directory(directory_fd: int) -> bool:
            for name in os.listdir(directory_fd):
                entry = os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
                if entry.st_uid != os.getuid():
                    return False
                if stat.S_ISDIR(entry.st_mode):
                    child_fd = os.open(
                        name,
                        os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                        dir_fd=directory_fd,
                    )
                    try:
                        child_info = os.fstat(child_fd)
                        if (
                            (child_info.st_dev, child_info.st_ino) != (entry.st_dev, entry.st_ino)
                            or child_info.st_uid != os.getuid()
                            or _directory_acl_fingerprint(child_fd)
                            != hashlib.sha256(b"phase21-no-extended-acl-v1").hexdigest()
                        ):
                            return False
                        if stat.S_IMODE(child_info.st_mode) != 0o700:
                            os.fchmod(child_fd, 0o700)
                        current_entry = os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
                        if (current_entry.st_dev, current_entry.st_ino) != (child_info.st_dev, child_info.st_ino):
                            return False
                        if not restrict_directory(child_fd):
                            return False
                    finally:
                        os.close(child_fd)
                elif stat.S_ISREG(entry.st_mode) and entry.st_nlink == 1:
                    child_fd = os.open(
                        name,
                        os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                        dir_fd=directory_fd,
                    )
                    try:
                        child_info = os.fstat(child_fd)
                        if (
                            not stat.S_ISREG(child_info.st_mode)
                            or child_info.st_uid != os.getuid()
                            or child_info.st_nlink != 1
                            or (child_info.st_dev, child_info.st_ino) != (entry.st_dev, entry.st_ino)
                        ):
                            return False
                        private_mode = (stat.S_IMODE(child_info.st_mode) & 0o700) | 0o600
                        if stat.S_IMODE(child_info.st_mode) != private_mode:
                            os.fchmod(child_fd, private_mode)
                        current_entry = os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
                        if (
                            (current_entry.st_dev, current_entry.st_ino) != (child_info.st_dev, child_info.st_ino)
                            or stat.S_IMODE(current_entry.st_mode) != private_mode
                        ):
                            return False
                    finally:
                        os.close(child_fd)
                else:
                    return False
            return True

        if not restrict_directory(root_fd) or not _private_tree_owned_and_nofollow(root_fd):
            return False
        current_identity = trusted_directory_identity(root, allow_sticky_shared=True)
        current_root = os.fstat(root_fd)
        return (
            current_identity == expected_identity
            and stat.S_IMODE(current_root.st_mode) == 0o700
            and _directory_acl_fingerprint(root_fd) == hashlib.sha256(b"phase21-no-extended-acl-v1").hexdigest()
        )
    except Exception:
        return False
    finally:
        if root_fd >= 0:
            try:
                os.close(root_fd)
            except OSError:
                pass


def _remove_private_tree_contents(
    directory_fd: int,
    *,
    boundary: Callable[[str], None] | None = None,
) -> bool:
    """Remove children through pinned directory descriptors, checking each inode edge."""
    try:
        for name in os.listdir(directory_fd):
            entry = os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
            if stat.S_ISLNK(entry.st_mode) or entry.st_uid != os.getuid() or stat.S_IMODE(entry.st_mode) & 0o077:
                return False
            if stat.S_ISDIR(entry.st_mode):
                child_fd = os.open(
                    name,
                    os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                    dir_fd=directory_fd,
                )
                try:
                    child = os.fstat(child_fd)
                    if (
                        (child.st_dev, child.st_ino) != (entry.st_dev, entry.st_ino)
                        or not stat.S_ISDIR(child.st_mode)
                        or child.st_uid != os.getuid()
                        or stat.S_IMODE(child.st_mode) & 0o077
                        or _directory_acl_fingerprint(child_fd)
                        != hashlib.sha256(b"phase21-no-extended-acl-v1").hexdigest()
                    ):
                        return False
                    if not _remove_private_tree_contents(child_fd, boundary=boundary):
                        return False
                    if callable(boundary):
                        boundary("before-private-directory-rmdir")
                    current = os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
                    pinned = os.fstat(child_fd)
                    if (
                        not stat.S_ISDIR(current.st_mode)
                        or (current.st_dev, current.st_ino) != (entry.st_dev, entry.st_ino)
                        or (pinned.st_dev, pinned.st_ino) != (entry.st_dev, entry.st_ino)
                    ):
                        return False
                    os.rmdir(name, dir_fd=directory_fd)
                    try:
                        os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
                        return False
                    except FileNotFoundError:
                        pass
                finally:
                    os.close(child_fd)
            elif stat.S_ISREG(entry.st_mode) and entry.st_nlink == 1:
                file_fd = os.open(
                    name,
                    os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                    dir_fd=directory_fd,
                )
                try:
                    pinned = os.fstat(file_fd)
                    if (
                        not stat.S_ISREG(pinned.st_mode)
                        or pinned.st_uid != os.getuid()
                        or stat.S_IMODE(pinned.st_mode) & 0o077
                        or pinned.st_nlink != 1
                        or (pinned.st_dev, pinned.st_ino) != (entry.st_dev, entry.st_ino)
                    ):
                        return False
                    if callable(boundary):
                        boundary("before-private-file-unlink")
                    current = os.stat(name, dir_fd=directory_fd, follow_symlinks=False)
                    pinned = os.fstat(file_fd)
                    if (
                        not stat.S_ISREG(current.st_mode)
                        or (current.st_dev, current.st_ino) != (entry.st_dev, entry.st_ino)
                        or (pinned.st_dev, pinned.st_ino) != (entry.st_dev, entry.st_ino)
                    ):
                        return False
                    os.unlink(name, dir_fd=directory_fd)
                    if callable(boundary):
                        boundary("after-private-file-unlink")
                finally:
                    os.close(file_fd)
            else:
                return False
        return not os.listdir(directory_fd)
    except (OSError, RuntimeError, ValueError):
        return False


def _persisted_root_cleanup(
    *,
    parent: Path,
    parent_identity: Mapping[str, Any],
    parent_fd: int,
    binding_name: str,
    binding_fd: int,
    binding_identity: list[tuple[int, int] | None],
    root_fd: int,
    record: dict[str, Any],
    boundary: Callable[[str], None] | None = None,
) -> bool:
    """Resume a parent-journaled cleanup only while its root inode is still pinned."""
    root_identity = (record["dev"], record["ino"])
    root_info = os.fstat(root_fd)
    if (
        (root_info.st_dev, root_info.st_ino) != root_identity
        or root_info.st_uid != record["uid"]
        or root_info.st_gid != record["gid"]
        or stat.S_IMODE(root_info.st_mode) != record["mode"]
        or _directory_acl_fingerprint(root_fd) != record["acl_sha256"]
    ):
        return False

    root_name = record["root_name"]
    quarantine = record["quarantine_name"]
    phase = record["phase"]

    def persist_phase(new_phase: str) -> None:
        record["phase"] = new_phase
        _write_cleanup_binding(parent_fd, binding_name, binding_identity, record, boundary=boundary)

    def names_state() -> tuple[tuple[str, int], tuple[str, int]]:
        original_state = _cleanup_entry_state(parent_fd, root_name, record)
        quarantine_state = _cleanup_entry_state(parent_fd, quarantine, record)
        return original_state, quarantine_state

    try:
        if phase == "complete":
            original_state, quarantine_state = names_state()
            if original_state[0] != "missing" or quarantine_state[0] != "missing":
                for _state, fd in (original_state, quarantine_state):
                    if fd >= 0:
                        os.close(fd)
                return False
            return _remove_cleanup_binding_file(parent_fd, binding_name, binding_identity)

        original_state, quarantine_state = names_state()
        for state, fd in (original_state, quarantine_state):
            if state[0] == "unsafe":
                for _other_state, other_fd in (original_state, quarantine_state):
                    if other_fd >= 0:
                        os.close(other_fd)
                return False
        if original_state[0] == "match" and quarantine_state[0] == "match":
            for _state, fd in (original_state, quarantine_state):
                if fd >= 0:
                    os.close(fd)
            return False
        if original_state[0] == "missing" and quarantine_state[0] == "missing":
            return False

        # A pre-removal interruption always restores the exact inode to its
        # registered name. A later recovery invocation may then restart the
        # quarantine sequence from that name.
        if phase in {"active", "prepared", "renamed", "restored"} and quarantine_state[0] == "match":
            if original_state[0] != "missing":
                os.close(quarantine_state[1])
                return False
            os.close(quarantine_state[1])
            with _blocked_sigint():
                _rename_noreplace_at(parent_fd, quarantine, root_name)
                os.fsync(parent_fd)
            persist_phase("restored")
            if callable(boundary):
                boundary("after-root-quarantine-restored")
            original_state, quarantine_state = names_state()
        for _state, fd in (original_state, quarantine_state):
            if fd >= 0:
                os.close(fd)

        # Ensure active deletion always uses the registered quarantine name.
        if quarantine_state[0] == "missing":
            if original_state[0] != "match":
                return False
            with _blocked_sigint():
                _rename_noreplace_at(parent_fd, root_name, quarantine)
                os.fsync(parent_fd)
            if callable(boundary):
                boundary("after-root-quarantine-rename")
            persist_phase("renamed")
            if callable(boundary):
                boundary("after-root-quarantine-bookkeeping")
                boundary("after-root-quarantine")
        elif quarantine_state[0] != "match" or original_state[0] != "missing":
            return False

        if record["phase"] not in {"removing", "contents-removed"}:
            persist_phase("removing")
            if callable(boundary):
                boundary("after-root-removal-bookkeeping")
        if record["phase"] == "removing":
            current_state, current_fd = _cleanup_entry_state(parent_fd, quarantine, record)
            if current_state != "match":
                if current_fd >= 0:
                    os.close(current_fd)
                return False
            os.close(current_fd)
            if not _remove_private_tree_contents(root_fd, boundary=boundary):
                return False
            if os.listdir(root_fd):
                return False
            persist_phase("contents-removed")
        if record["phase"] != "contents-removed" or os.listdir(root_fd):
            return False
        if callable(boundary):
            boundary("before-root-rmdir")
        with _blocked_sigint():
            final_state, final_fd = _cleanup_entry_state(parent_fd, quarantine, record)
            if final_state != "match":
                if final_fd >= 0:
                    os.close(final_fd)
                return False
            os.close(final_fd)
            final_pinned = os.fstat(root_fd)
            final_entry = os.stat(quarantine, dir_fd=parent_fd, follow_symlinks=False)
            if (final_entry.st_dev, final_entry.st_ino) != (final_pinned.st_dev, final_pinned.st_ino):
                return False
            os.rmdir(quarantine, dir_fd=parent_fd)
            if callable(boundary):
                boundary("after-root-rmdir-before-parent-fsync")
            os.fsync(parent_fd)
        if callable(boundary):
            boundary("after-root-parent-fsync")
            boundary("before-root-complete-record-write")
        persist_phase("complete")
        if callable(boundary):
            boundary("after-root-complete-record-write")
            boundary("after-root-rmdir")
        if not _remove_cleanup_binding_file(parent_fd, binding_name, binding_identity):
            return False
        _check_private_directory(parent, parent_identity, parent_fd)
        try:
            os.stat(root_name, dir_fd=parent_fd, follow_symlinks=False)
            return False
        except FileNotFoundError:
            pass
        try:
            os.stat(quarantine, dir_fd=parent_fd, follow_symlinks=False)
            return False
        except FileNotFoundError:
            pass
        try:
            os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
            return False
        except FileNotFoundError:
            return True
    except BaseException:
        raise


def _recover_pending_root_cleanups(
    parent: Path,
    parent_identity: Mapping[str, Any],
    parent_fd: int,
    *,
    parent_lock_held: bool = False,
    root_binding: dict[str, Any] | None = None,
    boundary: Callable[[str], None] | None = None,
) -> bool:
    """Resume only recognizable, locked task-root cleanup bindings in this pinned temp parent."""
    prefix = ".superfriendo-phase21-owner-"
    suffix = ".phase21-cleanup.json"
    parent_locked = False
    try:
        # A directory inode is stable across atomic journal replacement. Locking
        # it serializes recovery against cleanup writers without relying on a
        # journal inode that is intentionally replaced at every update.
        if not parent_lock_held:
            fcntl.flock(parent_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            parent_locked = True
        _check_private_directory(parent, parent_identity, parent_fd)
        entries = set(os.listdir(parent_fd))
        root_pattern = re.compile(r"superfriendo-phase21-owner-[0-9]+-[a-f0-9]{32}")
        for entry_name in entries:
            if re.fullmatch(r"\.\.superfriendo-phase21-owner-[0-9]+-[a-f0-9]{32}\.phase21-cleanup\.json\.tmp-[a-f0-9]{32}", entry_name):
                return False
            if entry_name.startswith(prefix) and entry_name.endswith(suffix):
                candidate_root = entry_name[1 : -len(suffix)]
                if root_pattern.fullmatch(candidate_root) is None:
                    return False
        for binding_name in sorted(entries):
            if not binding_name.startswith(prefix) or not binding_name.endswith(suffix):
                continue
            root_name = binding_name[1 : -len(suffix)]
            if re.fullmatch(r"superfriendo-phase21-owner-[0-9]+-[a-f0-9]{32}", root_name) is None:
                return False
            binding_fd = os.open(
                binding_name,
                os.O_RDWR | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                dir_fd=parent_fd,
            )
            try:
                info = os.fstat(binding_fd)
                if (
                    not stat.S_ISREG(info.st_mode)
                    or info.st_uid != os.getuid()
                    or stat.S_IMODE(info.st_mode) != 0o600
                    or info.st_nlink != 1
                    or info.st_size > 4096
                ):
                    return False
                try:
                    fcntl.flock(binding_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except BlockingIOError:
                    # A live assessment holds this exact active binding open.
                    return False
                payload = os.read(binding_fd, 4097)
                try:
                    record = json.loads(payload.decode("utf-8", errors="strict"))
                except (UnicodeDecodeError, json.JSONDecodeError, RecursionError):
                    return False
                if len(payload) > 4096 or not _valid_cleanup_binding(record, root_name):
                    return False
                binding_identity: list[tuple[int, int] | None] = [(info.st_dev, info.st_ino)]
                candidates = []
                for candidate in (record["root_name"], record["quarantine_name"]):
                    state, candidate_fd = _cleanup_entry_state(parent_fd, candidate, record)
                    if state == "unsafe":
                        for _candidate, candidate_fd2 in candidates:
                            os.close(candidate_fd2)
                        return False
                    if state == "match":
                        candidates.append((candidate, candidate_fd))
                if record["phase"] == "complete":
                    if candidates:
                        for _candidate, candidate_fd in candidates:
                            os.close(candidate_fd)
                        return False
                    if not _remove_cleanup_binding_file(parent_fd, binding_name, binding_identity):
                        return False
                    continue
                if record["phase"] == "contents-removed" and not candidates:
                    # The root was removed after the contents-removed state
                    # became durable. Finish the terminal record only after
                    # validating both names are absent under the pinned parent.
                    _check_private_directory(parent, parent_identity, parent_fd)
                    record["phase"] = "complete"
                    _write_cleanup_binding(
                        parent_fd,
                        binding_name,
                        binding_identity,
                        record,
                    )
                    if not _remove_cleanup_binding_file(parent_fd, binding_name, binding_identity):
                        return False
                    continue
                if len(candidates) != 1:
                    for _candidate, candidate_fd in candidates:
                        os.close(candidate_fd)
                    return False
                root_fd = candidates[0][1]
                try:
                    if record["phase"] == "active":
                        # An active assessment may have written recovery data
                        # before it crashed. Startup only auto-removes the
                        # freshly registered marker-only root; any lease,
                        # transaction journal, backup, or other payload stays
                        # preserved for explicit recovery.
                        names = os.listdir(root_fd)
                        marker_info = os.stat("phase21-owner", dir_fd=root_fd, follow_symlinks=False)
                        if (
                            candidates[0][0] != record["root_name"]
                            or names != ["phase21-owner"]
                            or (marker_info.st_dev, marker_info.st_ino)
                            != (record["marker_dev"], record["marker_ino"])
                            or not _root_has_exact_owner_marker(parent_fd, record["root_name"])
                        ):
                            return False
                    if not _persisted_root_cleanup(
                        parent=parent,
                        parent_identity=parent_identity,
                        parent_fd=parent_fd,
                        binding_name=binding_name,
                        binding_fd=binding_fd,
                        binding_identity=binding_identity,
                        root_fd=root_fd,
                        record=record,
                    ):
                        return False
                finally:
                    os.close(root_fd)
            finally:
                os.close(binding_fd)
        # Keep startup unresolved until the last no-binding roots have been
        # removed and the complete parent scan is verified. Mask SIGINT only
        # across this final cleanup/publication transition so a pending cancel
        # cannot turn durable cleanup into a false rollback-blocked result.
        with _blocked_sigint():
            if callable(boundary):
                boundary("before-startup-cleanup-final-scan")
            _check_private_directory(parent, parent_identity, parent_fd)
            remaining = set(os.listdir(parent_fd))
            if any(
                name.startswith(prefix) and name.endswith(suffix)
                or re.fullmatch(
                    r"\.\.superfriendo-phase21-owner-[0-9]+-[a-f0-9]{32}\.phase21-cleanup\.json\.tmp-[a-f0-9]{32}",
                    name,
                )
                for name in remaining
            ):
                return False
            for entry_name in sorted(remaining):
                if root_pattern.fullmatch(entry_name) is None:
                    continue
                if not _remove_unbound_empty_root(
                    parent,
                    parent_identity,
                    parent_fd,
                    entry_name,
                    boundary=boundary,
                ):
                    return False
            _check_private_directory(parent, parent_identity, parent_fd)
            final_entries = set(os.listdir(parent_fd))
            if any(
                name.startswith(prefix) and name.endswith(suffix)
                or re.fullmatch(
                    r"\.\.superfriendo-phase21-owner-[0-9]+-[a-f0-9]{32}\.phase21-cleanup\.json\.tmp-[a-f0-9]{32}",
                    name,
                )
                or root_pattern.fullmatch(name) is not None
                for name in final_entries
            ):
                return False
            if root_binding is not None:
                root_binding["pending_cleanup_result"] = "resolved"
            if callable(boundary):
                boundary("after-startup-cleanup-resolved")
            return True
    except Exception:
        return False
    finally:
        if parent_locked:
            try:
                fcntl.flock(parent_fd, fcntl.LOCK_UN)
            except OSError:
                pass


def _safe_remove_root(
    root: Path,
    *,
    binding: Mapping[str, Any] | None = None,
    boundary: Callable[[str], None] | None = None,
) -> bool:
    """Remove the assessment root via a durable parent-side cleanup binding."""
    if not isinstance(binding, Mapping) or binding.get("root") != root:
        return False
    parent_fd = binding.get("parent_fd", -1)
    root_fd = binding.get("root_fd", -1)
    parent = binding.get("parent")
    name = binding.get("name")
    parent_identity = binding.get("parent_identity")
    root_identity = binding.get("root_identity")
    marker_identity = binding.get("marker_identity")
    if (
        type(parent_fd) is not int
        or type(root_fd) is not int
        or parent_fd < 0
        or root_fd < 0
        or not isinstance(parent, Path)
        or not isinstance(name, str)
        or Path(name).name != name
        or not isinstance(parent_identity, Mapping)
        or not isinstance(root_identity, Mapping)
        or not isinstance(marker_identity, tuple)
    ):
        return False

    binding_name = binding.get("cleanup_binding_name")
    binding_fd = binding.get("cleanup_binding_fd", -1)
    binding_identity = binding.get("cleanup_binding_identity_state")
    record_value = binding.get("cleanup_record")
    if (
        not isinstance(binding_name, str)
        or binding_name != f".{name}.phase21-cleanup.json"
        or type(binding_fd) is not int
        or binding_fd < 0
        or not isinstance(binding_identity, list)
        or len(binding_identity) != 1
        or binding_identity[0] is None
        or not isinstance(record_value, dict)
    ):
        return False
    record: dict[str, Any] = record_value
    binding_record_durable = True
    marker_fd = -1
    parent_locked = False

    def root_fd_identity_ok() -> bool:
        try:
            info = os.fstat(root_fd)
            component = root_identity["components"][-1]
            return (
                (info.st_dev, info.st_ino, info.st_uid, info.st_gid, stat.S_IMODE(info.st_mode))
                == (component["dev"], component["ino"], component["uid"], component["gid"], component["mode"])
                and _directory_acl_fingerprint(root_fd) == component["acl_sha256"]
            )
        except (OSError, KeyError, IndexError, TypeError, RuntimeError, ValueError):
            return False

    def restore_before_removal() -> bool:
        if record is None or binding_fd < 0 or binding_identity[0] is None:
            return False
        root_name = record["root_name"]
        quarantine_name = record["quarantine_name"]
        try:
            original_state, original_fd = _cleanup_entry_state(parent_fd, root_name, record)
            quarantine_state, quarantine_fd = _cleanup_entry_state(parent_fd, quarantine_name, record)
            if original_fd >= 0:
                os.close(original_fd)
            if quarantine_state == "match" and quarantine_fd >= 0:
                os.close(quarantine_fd)
                if original_state != "missing":
                    return False
                with _blocked_sigint():
                    _rename_noreplace_at(parent_fd, quarantine_name, root_name)
                    os.fsync(parent_fd)
                record["phase"] = "restored"
                _write_cleanup_binding(parent_fd, binding_name, binding_identity, record, boundary=boundary)
                return True
            if quarantine_fd >= 0:
                os.close(quarantine_fd)
            if original_state == "match" and quarantine_state == "missing":
                record["phase"] = "restored"
                _write_cleanup_binding(parent_fd, binding_name, binding_identity, record, boundary=boundary)
                return True
        except (OSError, RuntimeError, ValueError, TypeError):
            return False
        return False

    try:
        fcntl.flock(parent_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        parent_locked = True
        if (
            not getattr(os, "O_NOFOLLOW", 0)
            or not getattr(os, "O_DIRECTORY", 0)
            or os.stat not in os.supports_dir_fd
            or os.open not in os.supports_dir_fd
            or os.unlink not in os.supports_dir_fd
            or os.rmdir not in os.supports_dir_fd
        ):
            return False
        _check_private_directory(parent, parent_identity, parent_fd)
        if not root_fd_identity_ok():
            return False
        if not _valid_cleanup_binding(record, name) or record.get("phase") != "active":
            return False
        cleanup_entry = os.stat(binding_name, dir_fd=parent_fd, follow_symlinks=False)
        cleanup_pinned = os.fstat(binding_fd)
        if (
            not stat.S_ISREG(cleanup_entry.st_mode)
            or cleanup_entry.st_uid != os.getuid()
            or stat.S_IMODE(cleanup_entry.st_mode) != 0o600
            or cleanup_entry.st_nlink != 1
            or (cleanup_entry.st_dev, cleanup_entry.st_ino) != binding_identity[0]
            or (cleanup_pinned.st_dev, cleanup_pinned.st_ino) != binding_identity[0]
        ):
            return False
        entry = os.stat(name, dir_fd=parent_fd, follow_symlinks=False)
        pinned_root = os.fstat(root_fd)
        if (
            not stat.S_ISDIR(entry.st_mode)
            or stat.S_ISLNK(entry.st_mode)
            or (entry.st_dev, entry.st_ino) != (pinned_root.st_dev, pinned_root.st_ino)
        ):
            return False
        marker_fd = os.open(
            "phase21-owner",
            os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=root_fd,
        )
        marker_info = os.fstat(marker_fd)
        marker_text = os.read(marker_fd, 256).decode("utf-8", errors="strict")
        if (
            not stat.S_ISREG(marker_info.st_mode)
            or marker_info.st_uid != os.getuid()
            or stat.S_IMODE(marker_info.st_mode) != 0o600
            or marker_info.st_nlink != 1
            or (marker_info.st_dev, marker_info.st_ino) != marker_identity
            or marker_text != OWNER_MARKER + "\n"
            or _assessment_has_unresolved_transaction_at(root_fd)
            or ".phase21-lease" in os.listdir(root_fd)
            or not _private_tree_owned_and_nofollow(root_fd)
        ):
            return False
        _check_private_directory(parent, parent_identity, parent_fd)
        record["phase"] = "prepared"
        _write_cleanup_binding(parent_fd, binding_name, binding_identity, record, boundary=boundary)
        if isinstance(binding, dict):
            binding["cleanup_binding_identity"] = binding_identity[0]
        if callable(boundary):
            boundary("after-cleanup-binding-persisted")
            boundary("before-root-quarantine")
        outcome = _persisted_root_cleanup(
            parent=parent,
            parent_identity=parent_identity,
            parent_fd=parent_fd,
            binding_name=binding_name,
            binding_fd=binding_fd,
            binding_identity=binding_identity,
            root_fd=root_fd,
            record=record,
            boundary=boundary,
        )
        if outcome:
            return True
        return False
    except BaseException:
        if binding_record_durable and record.get("phase") in {"active", "prepared", "renamed", "restored"}:
            restore_before_removal()
        return False
    finally:
        if marker_fd >= 0:
            try:
                os.close(marker_fd)
            except OSError:
                pass
        if parent_locked:
            try:
                fcntl.flock(parent_fd, fcntl.LOCK_UN)
            except OSError:
                pass


def _close_root_binding(binding: dict[str, Any]) -> None:
    for descriptor_name in ("root_fd", "parent_fd", "cleanup_binding_fd"):
        descriptor = binding.get(descriptor_name)
        if type(descriptor) is int and descriptor >= 0:
            try:
                os.close(descriptor)
            except OSError:
                pass
            binding[descriptor_name] = -1


def _controls_passed(controls: Mapping[str, str]) -> bool:
    return all(value == "passed" for value in controls.values())


def _record_fingerprint(record: Mapping[str, Any]) -> str:
    payload = json.dumps(record, ensure_ascii=True, sort_keys=True, separators=(",", ":")).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def _valid_cf_bundle_version(value: Any) -> bool:
    """Accept Apple's machine-readable one-to-three-integer build version format."""
    return type(value) is str and re.fullmatch(r"[0-9]+(?:\.[0-9]+){0,2}", value) is not None


def _valid_cf_bundle_short_version(value: Any) -> bool:
    """Accept exactly three numeric components for CFBundleShortVersionString."""
    return type(value) is str and re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", value) is not None


def _trusted_retroarch_application(raw_path: str, application: Any) -> bool:
    if not isinstance(application, Mapping):
        return False
    executable = Path(raw_path)
    bundle = Path(str(application.get("bundle_path", "")))
    architectures = application.get("architectures")
    plist_identity = application.get("info_plist_identity")
    if (
        application.get("executable") != raw_path
        or not bundle.is_absolute()
        or len(executable.parents) <= 2
        or executable.parents[2] != bundle
        or application.get("bundle_identifier") not in RETROARCH_BUNDLE_IDENTIFIERS
        or application.get("team_identifier") not in RETROARCH_TEAM_IDENTIFIERS
        or not isinstance(architectures, list)
        or "arm64" not in architectures
        or not _valid_cf_bundle_short_version(application.get("version"))
        or not _valid_cf_bundle_version(application.get("build"))
        or not isinstance(application.get("cdhash"), str)
        or re.fullmatch(r"[0-9a-f]{40}", application["cdhash"]) is None
        or not isinstance(plist_identity, Mapping)
        or plist_identity.get("path") != str(bundle / "Contents" / "Info.plist")
        or not isinstance(plist_identity.get("sha256"), str)
        or re.fullmatch(r"[0-9a-f]{64}", plist_identity["sha256"]) is None
    ):
        return False
    return True


def _handoff_target_identity(
    raw_path: Any, *, executable: bool, trusted_application: Mapping[str, Any] | None = None
) -> dict[str, Any]:
    if not isinstance(raw_path, str) or not Path(raw_path).is_absolute():
        raise PrivateInputError("runtime.route-unverified")
    path = Path(raw_path)
    try:
        resolved = path.resolve(strict=True)
        raw_info = path.lstat()
        if not stat.S_ISREG(raw_info.st_mode) or stat.S_ISLNK(raw_info.st_mode):
            raise PrivateInputError("runtime.identity-changed")
        fd = os.open(resolved, os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0))
    except (OSError, ValueError) as exc:
        raise PrivateInputError("runtime.identity-changed") from exc
    try:
        before = os.fstat(fd)
        trusted_system_executable = (
            executable
            and before.st_uid == 0
            and _trusted_retroarch_application(str(resolved), trusted_application)
        )
        if (
            not stat.S_ISREG(before.st_mode)
            or before.st_uid != os.getuid() and not trusted_system_executable
            or before.st_nlink != 1 and not executable
            or executable and before.st_mode & 0o111 == 0
        ):
            raise PrivateInputError("runtime.identity-changed")
        digest = hashlib.sha256()
        size = 0
        while True:
            block = os.read(fd, 1024 * 1024)
            if not block:
                break
            digest.update(block)
            size += len(block)
        after = os.fstat(fd)
        path_info = resolved.lstat()
        identity_fields = ("st_dev", "st_ino", "st_size", "st_mtime_ns", "st_ctime_ns", "st_uid", "st_gid", "st_mode", "st_nlink")
        if (
            any(getattr(before, name) != getattr(after, name) for name in identity_fields)
            or not stat.S_ISREG(path_info.st_mode)
            or stat.S_ISLNK(path_info.st_mode)
            or (raw_info.st_dev, raw_info.st_ino) != (after.st_dev, after.st_ino)
            or (path_info.st_dev, path_info.st_ino) != (after.st_dev, after.st_ino)
            or size != after.st_size
        ):
            raise PrivateInputError("runtime.identity-changed")
        return {
            "path": str(resolved),
            "dev": after.st_dev,
            "ino": after.st_ino,
            "size": size,
            "sha256": digest.hexdigest(),
            "mode": stat.S_IMODE(after.st_mode),
            "uid": after.st_uid,
            "gid": after.st_gid,
            "nlink": after.st_nlink,
            "mtime_ns": after.st_mtime_ns,
            "ctime_ns": after.st_ctime_ns,
        }
    finally:
        os.close(fd)


def _read_verified_regular_bytes(path: Path, *, limit: int, allowed_uids: set[int]) -> tuple[bytes, dict[str, Any]]:
    nofollow = getattr(os, "O_NOFOLLOW", 0)
    if not nofollow:
        raise PrivateInputError("runtime.identity-changed")
    fd = -1
    try:
        resolved = path.resolve(strict=True)
        if str(path) != str(resolved):
            raise PrivateInputError("runtime.identity-changed")
        path_info = path.lstat()
        if not stat.S_ISREG(path_info.st_mode) or path_info.st_uid not in allowed_uids or path_info.st_nlink != 1:
            raise PrivateInputError("runtime.identity-changed")
        fd = os.open(resolved, os.O_RDONLY | nofollow)
        before = os.fstat(fd)
        if (
            not stat.S_ISREG(before.st_mode)
            or before.st_uid not in allowed_uids
            or before.st_nlink != 1
            or (before.st_dev, before.st_ino) != (path_info.st_dev, path_info.st_ino)
            or before.st_size > limit
        ):
            raise PrivateInputError("runtime.identity-changed")
        chunks: list[bytes] = []
        remaining = limit + 1
        while remaining:
            block = os.read(fd, min(64 * 1024, remaining))
            if not block:
                break
            chunks.append(block)
            remaining -= len(block)
        data = b"".join(chunks)
        after = os.fstat(fd)
        final_path = resolved.lstat()
        fields = ("st_dev", "st_ino", "st_size", "st_mtime_ns", "st_ctime_ns", "st_uid", "st_gid", "st_mode", "st_nlink")
        if (
            len(data) > limit
            or any(getattr(before, field) != getattr(after, field) for field in fields)
            or (final_path.st_dev, final_path.st_ino) != (after.st_dev, after.st_ino)
            or len(data) != after.st_size
        ):
            raise PrivateInputError("runtime.identity-changed")
        return data, {
            "path": str(resolved),
            "dev": after.st_dev,
            "ino": after.st_ino,
            "size": after.st_size,
            "sha256": _sha256(data),
            "mode": stat.S_IMODE(after.st_mode),
            "uid": after.st_uid,
            "gid": after.st_gid,
            "mtime_ns": after.st_mtime_ns,
            "ctime_ns": after.st_ctime_ns,
        }
    except OSError as exc:
        raise PrivateInputError("runtime.identity-changed") from exc
    finally:
        if fd >= 0:
            os.close(fd)


def _read_screen_frame(
    path: str | Path,
    *,
    root: str | Path,
    deadline_at: float,
) -> dict[str, Any] | None:
    """Read the task-owned RGB565 export through a strict custody check.

    The reader returns a classifier payload on success and ``None`` for every
    defect, so the callable never raises into ``_classify_screen_frame`` and a
    missing, short, malformed, symlinked, loose-mode, multi-link, non-owned or
    out-of-root export becomes ``not-established`` (and therefore never reaches
    the confirmation prompt).
    """
    try:
        if time.monotonic() > deadline_at:
            return None
        candidate = Path(path)
        resolved_root = Path(root).resolve(strict=True)
        info = candidate.lstat()
        if (
            not stat.S_ISREG(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) != 0o600
            or info.st_nlink != 1
        ):
            return None
        resolved = candidate.resolve(strict=True)
        if str(candidate) != str(resolved):
            return None
        try:
            resolved.relative_to(resolved_root)
        except ValueError:
            return None
        nofollow = getattr(os, "O_NOFOLLOW", 0)
        if not nofollow:
            return None
        fd = os.open(resolved, os.O_RDONLY | nofollow)
        try:
            before = os.fstat(fd)
            if (
                not stat.S_ISREG(before.st_mode)
                or before.st_uid != os.getuid()
                or stat.S_IMODE(before.st_mode) != 0o600
                or before.st_nlink != 1
                or (before.st_dev, before.st_ino) != (info.st_dev, info.st_ino)
                or before.st_size != SCREEN_FRAME_EXPORT_TOTAL_BYTES
            ):
                return None
            chunks: list[bytes] = []
            remaining = SCREEN_FRAME_EXPORT_TOTAL_BYTES
            while remaining:
                block = os.read(fd, min(64 * 1024, remaining))
                if not block:
                    break
                chunks.append(block)
                remaining -= len(block)
            data = b"".join(chunks)
            after = os.fstat(fd)
            fields = (
                "st_dev",
                "st_ino",
                "st_size",
                "st_mtime_ns",
                "st_ctime_ns",
                "st_uid",
                "st_gid",
                "st_mode",
                "st_nlink",
            )
            if len(data) != SCREEN_FRAME_EXPORT_TOTAL_BYTES or any(
                getattr(before, field) != getattr(after, field) for field in fields
            ):
                return None
        finally:
            os.close(fd)
        if len(data) != SCREEN_FRAME_EXPORT_TOTAL_BYTES:
            return None
        magic, version, width, height, stride, pixel_format, backdrop = struct.unpack(
            "<8s6I", data[:SCREEN_FRAME_EXPORT_HEADER_BYTES]
        )
        payload = data[SCREEN_FRAME_EXPORT_HEADER_BYTES:]
        if (
            magic != SCREEN_FRAME_EXPORT_MAGIC
            or version != SCREEN_FRAME_EXPORT_VERSION
            or width != SCREEN_FRAME_EXPORT_WIDTH
            or height != SCREEN_FRAME_EXPORT_HEIGHT
            or stride != SCREEN_FRAME_EXPORT_STRIDE
            or pixel_format != SCREEN_FRAME_EXPORT_FORMAT
            or not 0 <= backdrop <= 0xFFFF
            or len(payload) != SCREEN_FRAME_EXPORT_PAYLOAD_BYTES
        ):
            return None
        return {
            "width": width,
            "height": height,
            "pixel_format": "rgb565",
            "frame": payload,
            "backdrop": backdrop,
            "forced_blank": None,
        }
    except Exception:
        return None


def _retroarch_bundle_identity(executable: str | Path) -> dict[str, Any]:
    """Verify a canonical, signed RetroArch macOS app bundle and its arm64 build identity."""
    if sys.platform != "darwin" or os.uname().machine.lower() not in {"arm64", "aarch64"}:
        raise PrivateInputError("runtime.route-unverified")
    path = Path(executable)
    try:
        resolved = path.resolve(strict=True)
        if str(path) != str(resolved) or resolved.parent.name != "MacOS" or resolved.parent.parent.name != "Contents":
            raise PrivateInputError("runtime.identity-changed")
        bundle = resolved.parents[2]
        if not bundle.name.startswith("RetroArch") or not bundle.name.endswith(".app"):
            raise PrivateInputError("runtime.route-unverified")
        if str(bundle.resolve(strict=True)) != str(bundle):
            raise PrivateInputError("runtime.identity-changed")
        plist_path = bundle / "Contents" / "Info.plist"
        plist_bytes, plist_identity = _read_verified_regular_bytes(
            plist_path, limit=256 * 1024, allowed_uids={0, os.getuid()}
        )
    except (OSError, ValueError) as exc:
        raise PrivateInputError("runtime.identity-changed") from exc
    try:
        info = plistlib.loads(plist_bytes)
    except Exception as exc:
        # The plist is external application metadata. Parser failures, including
        # malformed nested values, must be a fixed refusal rather than a traceback.
        raise PrivateInputError("runtime.route-unverified") from exc
    if not isinstance(info, dict):
        raise PrivateInputError("runtime.route-unverified")
    bundle_id = info.get("CFBundleIdentifier")
    executable_name = info.get("CFBundleExecutable")
    bundle_name = info.get("CFBundleName") or info.get("CFBundleDisplayName")
    version = info.get("CFBundleShortVersionString")
    build = info.get("CFBundleVersion")
    if (
        not isinstance(bundle_id, str)
        or bundle_id not in RETROARCH_BUNDLE_IDENTIFIERS
        or executable_name != resolved.name
        or not isinstance(bundle_name, str)
        or not bundle_name.startswith("RetroArch")
        or info.get("CFBundlePackageType") != "APPL"
        or not _valid_cf_bundle_short_version(version)
        or not _valid_cf_bundle_version(build)
    ):
        raise PrivateInputError("runtime.route-unverified")
    verify_code, _verify_out, _verify_err = _run_bounded(
        ["/usr/bin/codesign", "--verify", "--strict", str(bundle)], timeout=10, limit=64 * 1024
    )
    display_code, display_out, display_err = _run_bounded(
        ["/usr/bin/codesign", "--display", "--verbose=4", "--arch", "arm64", str(bundle)],
        timeout=10,
        limit=64 * 1024,
    )
    signature = (display_out + display_err).decode("utf-8", errors="strict")
    signature_fields: dict[str, str] = {}
    for line in signature.splitlines():
        key, separator, value = line.partition("=")
        if separator and key in {"Identifier", "TeamIdentifier", "CDHash"}:
            if key in signature_fields:
                raise PrivateInputError("runtime.route-unverified")
            signature_fields[key] = value.lower() if key == "CDHash" else value
    if (
        verify_code != 0
        or display_code != 0
        or signature_fields.get("Identifier") != bundle_id
        or signature_fields.get("TeamIdentifier") not in RETROARCH_TEAM_IDENTIFIERS
        or re.fullmatch(r"[0-9a-f]{40}", signature_fields.get("CDHash", "")) is None
    ):
        raise PrivateInputError("runtime.route-unverified")
    arch_code, arch_out, arch_err = _run_bounded(
        ["/usr/bin/lipo", "-archs", str(resolved)], timeout=10, limit=64 * 1024
    )
    try:
        arch_text = (arch_out + arch_err).decode("utf-8", errors="strict")
    except UnicodeDecodeError as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    architectures = sorted(set(re.findall(r"\b(?:arm64|x86_64|i386|arm64e)\b", arch_text)))
    if arch_code != 0 or "arm64" not in architectures:
        raise PrivateInputError("runtime.route-unverified")
    return {
        "executable": str(resolved),
        "bundle_path": str(bundle),
        "bundle_identifier": bundle_id,
        "version": version,
        "build": build,
        "architectures": architectures,
        "team_identifier": signature_fields["TeamIdentifier"],
        "cdhash": signature_fields["CDHash"],
        "info_plist_identity": plist_identity,
    }


def _configured_core_directory(owner_config: str | Path, application: Mapping[str, Any]) -> tuple[Path, dict[str, Any]]:
    """Read the live app's config and accept only the two fixed RetroArch core mappings."""
    config_path = Path(owner_config)
    try:
        config_bytes, config_identity = _read_verified_regular_bytes(
            config_path, limit=1024 * 1024, allowed_uids={os.getuid()}
        )
    except RuntimeError as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    try:
        config_text = config_bytes.decode("utf-8", errors="strict")
    except UnicodeDecodeError as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    configured: list[str] = []
    try:
        for line in config_text.splitlines():
            fields = shlex.split(line, comments=True, posix=True)
            if not fields or fields[0] != "libretro_directory":
                continue
            if len(fields) != 3 or fields[1] != "=" or not fields[2]:
                raise PrivateInputError("runtime.route-unverified")
            configured.append(fields[2])
    except ValueError as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    if len(configured) != 1 or not Path(configured[0]).is_absolute():
        raise PrivateInputError("runtime.route-unverified")
    try:
        configured_path = Path(configured[0])
        canonical = configured_path.resolve(strict=True)
        info = canonical.lstat()
    except (OSError, RuntimeError) as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    if (
        str(configured_path) != str(canonical)
        or not stat.S_ISDIR(info.st_mode)
        or stat.S_ISLNK(info.st_mode)
    ):
        raise PrivateInputError("runtime.route-unverified")

    try:
        home = Path(pwd.getpwuid(os.getuid()).pw_dir).resolve(strict=True)
        home_info = home.lstat()
    except (KeyError, OSError, RuntimeError) as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    if not stat.S_ISDIR(home_info.st_mode) or home_info.st_uid != os.getuid():
        raise PrivateInputError("runtime.route-unverified")
    bundle = Path(str(application.get("bundle_path", "")))
    try:
        canonical_bundle = bundle.resolve(strict=True)
    except (OSError, RuntimeError) as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    if not bundle.is_absolute() or str(canonical_bundle) != str(bundle):
        raise PrivateInputError("runtime.route-unverified")
    approved_candidates = (
        bundle / "Contents" / "Resources" / "cores",
        home / "Library" / "Application Support" / "RetroArch" / "cores",
    )
    approved: set[str] = set()
    for candidate in approved_candidates:
        try:
            resolved = candidate.resolve(strict=True)
            candidate_info = resolved.lstat()
        except (OSError, RuntimeError):
            continue
        if (
            str(candidate) == str(resolved)
            and stat.S_ISDIR(candidate_info.st_mode)
            and not stat.S_ISLNK(candidate_info.st_mode)
        ):
            approved.add(str(resolved))
    if str(canonical) not in approved:
        raise PrivateInputError("runtime.route-unverified")
    return canonical, config_identity


def _resolve_retroarch_app(route_expected: Mapping[str, Any], root: Path) -> dict[str, Any]:
    """Resolve the verified owner app and its fixed, Phase 19 core destination."""
    required = {"owner_pid", "owner_start", "owner_config", "owner_window"}
    if not isinstance(route_expected, Mapping) or set(route_expected) != required:
        raise PrivateInputError("runtime.route-unverified")
    helper = compile_window_helper(root)
    if helper is None:
        raise PrivateInputError("runtime.route-unverified")
    inventory = inventory_host(None, helper, process_ids=(route_expected["owner_pid"],))
    owner_rows = [row for row in inventory.get("processes", []) if row.get("pid") == route_expected["owner_pid"]]
    if len(owner_rows) != 1:
        raise PrivateInputError("runtime.route-unverified")
    owner = owner_rows[0]
    app = _retroarch_bundle_identity(owner.get("executable", ""))
    if not _process_cdhash_matches(owner, app.get("cdhash")):
        raise PrivateInputError("runtime.route-unverified")
    task_config = root / "retroarch-task.cfg"
    expected_route = {
        "task_executable": app["executable"],
        "task_config": str(task_config.resolve(strict=False)),
        "owner_cdhash": app["cdhash"],
        **dict(route_expected),
    }
    route = validate_owner_route(inventory, expected_route)
    if route.get("eligible") is not True:
        raise PrivateInputError(str(route.get("reason", "runtime.route-unverified")))
    executable_identity = _handoff_target_identity(
        app["executable"], executable=True, trusted_application=app
    )
    core_directory, config_identity = _configured_core_directory(route_expected["owner_config"], app)
    destination = core_directory / TESTED_MODULE_NAME
    destination_identity = _handoff_target_identity(str(destination), executable=False)
    try:
        destination_parent_identity = trusted_directory_identity(core_directory)
    except Exception as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    candidate = root / "candidate-retention" / "candidate" / TESTED_MODULE_NAME
    candidate_identity = _handoff_target_identity(str(candidate), executable=False)
    if candidate_identity["sha256"] != TESTED_MODULE_SHA256:
        raise PrivateInputError("runtime.candidate-invalid")
    return {
        "application": app,
        "executable": app["executable"],
        "executable_identity": executable_identity,
        "owner_config_identity": config_identity,
        "core_directory": str(core_directory),
        "destination": str(destination),
        "destination_identity": destination_identity,
        "destination_parent_identity": destination_parent_identity,
        "candidate_identity": candidate_identity,
        "helper": helper,
        "inventory": inventory,
        "expected_route": expected_route,
    }


def _assessment_binding(
    request: Mapping[str, Any],
    evidence: Mapping[str, Any] | None,
    identities: Mapping[str, Any],
    app_runtime: Mapping[str, Any],
) -> str:
    runtime = request.get("runtime")
    if not isinstance(runtime, Mapping) or set(runtime) != {"route_expected"}:
        raise PrivateInputError("runtime.route-unverified")
    route = runtime["route_expected"]
    if not isinstance(route, Mapping) or set(route) != {"owner_pid", "owner_start", "owner_config", "owner_window"}:
        raise PrivateInputError("runtime.route-unverified")
    try:
        executable_identity = _handoff_target_identity(
            app_runtime["executable_identity"]["path"],
            executable=True,
            trusted_application=app_runtime["application"],
        )
        destination_identity = _handoff_target_identity(
            app_runtime["destination_identity"]["path"], executable=False
        )
        destination_parent_identity = trusted_directory_identity(
            Path(app_runtime["destination_identity"]["path"]).parent
        )
        candidate_identity = _handoff_target_identity(
            app_runtime["candidate_identity"]["path"], executable=False
        )
        config_path = app_runtime["owner_config_identity"]["path"]
        _config_bytes, owner_config_identity = _read_verified_regular_bytes(
            Path(config_path), limit=1024 * 1024, allowed_uids={os.getuid()}
        )
    except PrivateInputError:
        raise
    except Exception as exc:
        raise PrivateInputError("runtime.identity-changed") from exc
    if candidate_identity["sha256"] != TESTED_MODULE_SHA256:
        raise PrivateInputError("runtime.candidate-invalid")
    if (
        executable_identity != app_runtime["executable_identity"]
        or destination_identity != app_runtime["destination_identity"]
        or destination_parent_identity != app_runtime["destination_parent_identity"]
        or candidate_identity != app_runtime["candidate_identity"]
        or owner_config_identity != app_runtime["owner_config_identity"]
        or config_path != route["owner_config"]
    ):
        raise PrivateInputError("runtime.identity-changed")
    payload = {
        "schema": "phase21-assessment-binding-v1",
        "request": request,
        "evidence": evidence,
        "image": {
            key: identities.get(key)
            for key in ("profile", "image_revision", "image_identity", "image_size", "model_revision", "source_identities")
        },
        "targets": {
            "application": app_runtime.get("application"),
            "executable": executable_identity,
            "owner_config": owner_config_identity,
            "core_directory": app_runtime.get("core_directory"),
            "destination": destination_identity,
            "destination_parent": destination_parent_identity,
            "candidate": candidate_identity,
        },
    }
    try:
        encoded = json.dumps(payload, ensure_ascii=True, sort_keys=True, separators=(",", ":")).encode("utf-8")
    except (TypeError, ValueError) as exc:
        raise PrivateInputError("runtime.route-unverified") from exc
    return hashlib.sha256(encoded).hexdigest()


def _validate_handoff_directory(store: Path) -> tuple[dict[str, Any], int]:
    store_fd = -1
    try:
        identity, store_fd = _open_private_directory(store)
        info = os.fstat(store_fd)
        _check_private_directory(store, identity, store_fd)
        marker_fd = os.open(
            "phase21-owner-handoff",
            os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            dir_fd=store_fd,
        )
        try:
            marker_info = os.fstat(marker_fd)
            marker = os.read(marker_fd, 256)
        finally:
            os.close(marker_fd)
        if (
            not stat.S_ISDIR(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) != 0o700
            or not stat.S_ISREG(marker_info.st_mode)
            or marker_info.st_uid != os.getuid()
            or stat.S_IMODE(marker_info.st_mode) != 0o600
            or marker_info.st_nlink != 1
            or marker != (OWNER_MARKER + "-handoff\n").encode("ascii")
        ):
            raise PrivateInputError("runtime.root-invalid")
        _check_private_directory(store, identity, store_fd)
        return identity, store_fd
    except PrivateInputError:
        if store_fd >= 0:
            os.close(store_fd)
        raise
    except Exception as exc:
        if store_fd >= 0:
            os.close(store_fd)
        raise PrivateInputError("runtime.root-invalid") from exc


def _owner_handoff_store(temp_parent: str | Path | None = None) -> Path:
    base = Path(temp_parent or tempfile.gettempdir()).resolve(strict=True)
    repo_id = hashlib.sha256(str(REPO_ROOT.resolve(strict=True)).encode("utf-8")).hexdigest()[:16]
    name = f"superfriendo-phase21-handoff-{os.getuid()}-{repo_id}"
    store = base / name
    parent_identity, parent_fd = _open_private_directory(base)
    store_fd = -1
    created = False
    successful = False
    try:
        _check_private_directory(base, parent_identity, parent_fd)
        try:
            os.mkdir(name, mode=0o700, dir_fd=parent_fd)
            created = True
        except FileExistsError:
            pass
        store_identity, store_fd = _open_private_directory(store)
        _check_private_directory(base, parent_identity, parent_fd)
        info = os.fstat(store_fd)
        if info.st_uid != os.getuid() or stat.S_IMODE(info.st_mode) != 0o700:
            raise PrivateInputError("runtime.root-invalid")
        marker_bytes = (OWNER_MARKER + "-handoff\n").encode("ascii")
        try:
            marker_fd = os.open(
                "phase21-owner-handoff",
                os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
                0o600,
                dir_fd=store_fd,
            )
        except FileExistsError:
            marker_fd = -1
        if marker_fd >= 0:
            try:
                os.fchmod(marker_fd, 0o600)
                offset = 0
                while offset < len(marker_bytes):
                    offset += os.write(marker_fd, marker_bytes[offset:])
                os.fsync(marker_fd)
            finally:
                os.close(marker_fd)
        _check_private_directory(store, store_identity, store_fd)
        os.fsync(store_fd)
        checked_identity, checked_fd = _validate_handoff_directory(store)
        try:
            _check_private_directory(store, checked_identity, checked_fd)
        finally:
            os.close(checked_fd)
        successful = True
        return store
    except PrivateInputError:
        raise
    except Exception as exc:
        raise PrivateInputError("runtime.root-invalid") from exc
    finally:
        if created and not successful:
            if store_fd >= 0:
                try:
                    os.unlink("phase21-owner-handoff", dir_fd=store_fd)
                except OSError:
                    pass
            try:
                os.rmdir(name, dir_fd=parent_fd)
                os.fsync(parent_fd)
            except OSError:
                pass
        if store_fd >= 0:
            os.close(store_fd)
        os.close(parent_fd)


def _acquire_handoff_lock() -> tuple[Path, int]:
    store = _owner_handoff_store()
    fd = -1
    store_identity, store_fd = _validate_handoff_directory(store)
    try:
        fd = os.open(
            "handoff.lock",
            os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0),
            0o600,
            dir_fd=store_fd,
        )
        info = os.fstat(fd)
        if (
            not stat.S_ISREG(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) != 0o600
            or info.st_nlink != 1
        ):
            os.close(fd)
            raise PrivateInputError("runtime.root-invalid")
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        _check_private_directory(store, store_identity, store_fd)
        return store, fd
    except BlockingIOError as exc:
        if fd >= 0:
            os.close(fd)
        raise PrivateInputError("runtime.concurrent-or-locked") from exc
    except OSError as exc:
        if fd >= 0:
            os.close(fd)
        raise PrivateInputError("runtime.root-invalid") from exc
    finally:
        os.close(store_fd)


def _release_handoff_lock(fd: int) -> None:
    try:
        fcntl.flock(fd, fcntl.LOCK_UN)
    finally:
        os.close(fd)


def _remove_handoff_locked(store: Path) -> None:
    identity, store_fd = _validate_handoff_directory(store)
    try:
        try:
            info = os.stat("handoff.json", dir_fd=store_fd, follow_symlinks=False)
        except FileNotFoundError:
            return
        if (
            not stat.S_ISREG(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) != 0o600
            or info.st_nlink != 1
        ):
            raise PrivateInputError("runtime.root-invalid")
        _check_private_directory(store, identity, store_fd)
        os.unlink("handoff.json", dir_fd=store_fd)
        os.fsync(store_fd)
        _check_private_directory(store, identity, store_fd)
    finally:
        os.close(store_fd)


def _publish_handoff_locked(store: Path, binding: str, record: Mapping[str, Any]) -> None:
    payload = {
        "schema": "phase21-owner-handoff-v1",
        "created_at_ns": time.time_ns(),
        "binding_sha256": binding,
        "record_sha256": _record_fingerprint(record),
    }
    encoded = (json.dumps(payload, ensure_ascii=True, sort_keys=True, separators=(",", ":")) + "\n").encode("utf-8")
    if len(encoded) > MAX_HANDOFF_BYTES or not re.fullmatch(r"[0-9a-f]{64}", binding):
        raise PrivateInputError("runtime.route-unverified")
    temp = ".handoff-" + uuid.uuid4().hex
    identity, store_fd = _validate_handoff_directory(store)
    try:
        fd = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600, dir_fd=store_fd)
        with os.fdopen(fd, "wb") as stream:
            stream.write(encoded)
            stream.flush()
            os.fsync(stream.fileno())
        _check_private_directory(store, identity, store_fd)
        os.replace(temp, "handoff.json", src_dir_fd=store_fd, dst_dir_fd=store_fd)
        os.fsync(store_fd)
        _check_private_directory(store, identity, store_fd)
    except OSError as exc:
        try:
            os.unlink(temp, dir_fd=store_fd)
        except OSError:
            pass
        raise PrivateInputError("runtime.route-unverified") from exc
    finally:
        os.close(store_fd)


def _consume_handoff_locked(store: Path, record: Mapping[str, Any]) -> str | None:
    identity, store_fd = _validate_handoff_directory(store)
    try:
        fd = os.open("handoff.json", os.O_RDONLY | os.O_NOFOLLOW, dir_fd=store_fd)
    except OSError:
        os.close(store_fd)
        return None
    payload = b""
    valid_file = False
    try:
        info = os.fstat(fd)
        if (
            stat.S_ISREG(info.st_mode)
            and info.st_uid == os.getuid()
            and stat.S_IMODE(info.st_mode) == 0o600
            and info.st_nlink == 1
            and info.st_size <= MAX_HANDOFF_BYTES
        ):
            payload = os.read(fd, MAX_HANDOFF_BYTES + 1)
            valid_file = len(payload) <= MAX_HANDOFF_BYTES and len(payload) == info.st_size
    finally:
        os.close(fd)
    try:
        path_info = os.stat("handoff.json", dir_fd=store_fd, follow_symlinks=False)
        valid_file = (
            valid_file
            and stat.S_ISREG(path_info.st_mode)
            and not stat.S_ISLNK(path_info.st_mode)
            and (path_info.st_dev, path_info.st_ino) == (info.st_dev, info.st_ino)
        )
    except OSError:
        valid_file = False
    _check_private_directory(store, identity, store_fd)
    os.close(store_fd)
    if not valid_file:
        _remove_handoff_locked(store)
        return None

    value: Any = None
    try:
        def no_duplicates(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
            result: dict[str, Any] = {}
            for key, item in pairs:
                if key in result:
                    raise ValueError("duplicate handoff field")
                result[key] = item
            return result

        value = json.loads(payload.decode("utf-8", errors="strict"), object_pairs_hook=no_duplicates)
    except (UnicodeDecodeError, json.JSONDecodeError, ValueError, RecursionError):
        value = None
    _remove_handoff_locked(store)
    if not isinstance(value, dict) or set(value) != {"schema", "created_at_ns", "binding_sha256", "record_sha256"}:
        return None
    created = value.get("created_at_ns")
    now = time.time_ns()
    if (
        value.get("schema") != "phase21-owner-handoff-v1"
        or type(created) is not int
        or created > now
        or now - created > HANDOFF_TTL_NS
        or not isinstance(value.get("binding_sha256"), str)
        or not re.fullmatch(r"[0-9a-f]{64}", value["binding_sha256"])
        or value.get("record_sha256") != _record_fingerprint(record)
    ):
        return None
    return value["binding_sha256"]


def _assessment_has_unresolved_transaction(root: Path) -> bool:
    """Detect task-owned recovery material before assessment cleanup can remove it."""
    for name in (".phase21-journal.json", ".phase21-original-backup"):
        path = root / name
        try:
            info = path.lstat()
        except FileNotFoundError:
            continue
        except OSError:
            return True
        if (
            not stat.S_ISREG(info.st_mode)
            or stat.S_ISLNK(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) & 0o077
        ):
            return True
        return True

    attempt = root / ".phase21-attempt.json"
    try:
        fd = os.open(attempt, os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0))
    except FileNotFoundError:
        return False
    except OSError:
        return True
    try:
        info = os.fstat(fd)
        if (
            not stat.S_ISREG(info.st_mode)
            or info.st_uid != os.getuid()
            or stat.S_IMODE(info.st_mode) & 0o077
            or info.st_size > 4096
        ):
            return True
        payload = os.read(fd, 4097)
    except OSError:
        return True
    finally:
        os.close(fd)
    if len(payload) > 4096:
        return True
    try:
        value = json.loads(payload.decode("utf-8", errors="strict"))
    except (UnicodeDecodeError, json.JSONDecodeError, RecursionError):
        return True
    return not isinstance(value, dict) or value.get("state") not in {"completed", "consumed"}


def _assess(
    request: Mapping[str, Any] | None,
    *,
    stage: str,
    execute: bool = False,
    evidence: Mapping[str, Any] | None = None,
    expected_handoff_binding: str | None = None,
    binding_capture: dict[str, str] | None = None,
    setup_boundary: Callable[[str], None] | None = None,
) -> dict[str, Any]:
    root: Path | None = None
    lease_owner = ""
    controls: dict[str, str] = {"transaction": "not-run", "sram_preflight": "not-run", "sram_case": "not-run", "candidate_prepare": "not-run", "libretro_contract": "not-run"}
    timings_ms = {name: 0 for name in controls}
    admission_status, admission_reason = "not-assessed", "runtime.request-missing"
    scene_status, scene_reason = "not-assessed", "runtime.request-missing"
    areas = {area: "not-assessed" for area in AREAS}
    status, reason = "blocked", "runtime.request-missing"
    attempt_state, attempt_count = "not-started", 0
    rollback_verified = False
    effects = {"install": 0, "launch": 0, "shutdown": 0, "restore": 0}
    signals = {name: "not-observed" for name in SIGNALS}
    cleanup = {"scratch_removed": True, "staging_removed": True, "child_reaped": True}
    preserve_root = False
    lease_release_failed = False
    root_binding: dict[str, Any] = {"pending_cleanup_result": "not-checked"}

    def preserve_unresolved_transaction() -> bool:
        nonlocal status, reason, preserve_root, attempt_state, attempt_count, rollback_verified, cleanup
        if root is None or not _assessment_has_unresolved_transaction(root):
            return False
        status, reason = "rollback-blocked", "runtime.rollback-incomplete"
        preserve_root = True
        attempt_state, attempt_count = "consumed", 1
        rollback_verified = False
        effects["install"] = max(effects["install"], 1)
        cleanup = {"scratch_removed": False, "staging_removed": False, "child_reaped": False}
        return True

    def preserve_after_lease_release_failure() -> None:
        nonlocal status, reason, preserve_root, cleanup, lease_release_failed, lease_owner
        lease_release_failed = True
        lease_owner = ""
        preserve_root = True
        status, reason = "rollback-blocked", "runtime.rollback-incomplete"
        cleanup = {"scratch_removed": False, "staging_removed": False, "child_reaped": True}

    try:
        def register_root_path(intended_root: Path) -> None:
            nonlocal root
            root = Path(intended_root)
            if callable(setup_boundary):
                setup_boundary("root-path-registered")

        root = Path(create_private_root(
            on_register=register_root_path,
            boundary=setup_boundary,
            root_binding=root_binding,
        ))
        lease_owner = acquire_task_lease(root, boundary=setup_boundary)
        controls, timings_ms = run_retained_controls(root)
        if not _controls_passed(controls):
            status, reason = "blocked", "runtime.inspection-failed"
            admission_reason = scene_reason = reason
        elif request is not None:
            snapshot = write_snapshot(request, root)
            admission, areas, admission_status, admission_reason, identities = _admission_status(
                root, request, snapshot, evidence
            )
            scene_status = admission.get("decision", "invalid")
            scene_reason = admission.get("reason", "scene-receipt-invalid")
            if admission.get("decision") == "eligible":
                status, reason = "eligible", "none"
                if stage == "assess" and binding_capture is not None:
                    try:
                        runtime = request.get("runtime")
                        if not isinstance(runtime, Mapping):
                            raise PrivateInputError("runtime.route-unverified")
                        app_runtime = _resolve_retroarch_app(runtime.get("route_expected"), root)
                        binding_capture["binding_sha256"] = _assessment_binding(
                            request, evidence, identities, app_runtime
                        )
                    except PrivateInputError as exc:
                        status, reason = "blocked", exc.reason
                if execute:
                    runtime = request.get("runtime")
                    if not isinstance(runtime, Mapping) or set(runtime) != {"route_expected"}:
                        status, reason = "blocked", "runtime.route-unverified"
                    else:
                        try:
                            app_runtime = _resolve_retroarch_app(runtime["route_expected"], root)
                            current_binding = _assessment_binding(
                                request, evidence, identities, app_runtime
                            )
                            if (
                                expected_handoff_binding is None
                                or current_binding != expected_handoff_binding
                            ):
                                raise PrivateInputError("runtime.identity-changed")
                            executable = Path(app_runtime["executable"]).resolve(strict=True)
                            destination = Path(str(app_runtime["destination"])).resolve(strict=True)
                            if not os.access(executable, os.X_OK) or not app_runtime["executable_identity"]["mode"] & 0o111:
                                raise PrivateInputError("runtime.identity-changed")
                            task_config = build_task_config(root)
                            helper = app_runtime["helper"]
                            expected_route = dict(app_runtime["expected_route"])
                            expected_route["task_config"] = str(task_config.resolve(strict=True))
                            candidate = root / "candidate-retention/candidate/superfriendo_libretro.dylib"
                            content = Path(str(snapshot["path"]))
                            child_argv = build_child_argv(executable, task_config, destination, content, root)
                            candidate_bytes = candidate.read_bytes()
                            config_bytes = task_config.read_bytes()
                            snapshot_bytes = content.read_bytes()
                            candidate_identity = {"size": len(candidate_bytes), "sha256": _sha256(candidate_bytes)}
                            candidate_file_identity = _handoff_target_identity(str(candidate), executable=False)
                            destination_identity = _handoff_target_identity(str(destination), executable=False)
                            destination_parent_identity = trusted_directory_identity(destination.parent)
                            executable_identity = _handoff_target_identity(
                                str(executable),
                                executable=True,
                                trusted_application=app_runtime["application"],
                            )
                            if candidate_identity["sha256"] != TESTED_MODULE_SHA256:
                                raise PrivateInputError("runtime.candidate-invalid")
                            if (
                                candidate_file_identity != app_runtime["candidate_identity"]
                                or candidate_identity != {
                                    "size": app_runtime["candidate_identity"]["size"],
                                    "sha256": app_runtime["candidate_identity"]["sha256"],
                                }
                                or destination_identity != app_runtime["destination_identity"]
                                or destination_parent_identity != app_runtime["destination_parent_identity"]
                                or executable_identity != app_runtime["executable_identity"]
                            ):
                                raise PrivateInputError("runtime.identity-changed")
                            inputs = {
                                "identities": dict(identities),
                                "candidate": str(candidate),
                                "candidate_identity": candidate_identity,
                                "destination": str(destination),
                                "destination_identity": {
                                    "size": destination_identity["size"],
                                    "sha256": destination_identity["sha256"],
                                    "uid": destination_identity["uid"],
                                    "gid": destination_identity["gid"],
                                    "mode": destination_identity["mode"],
                                },
                                "destination_parent_identity": destination_parent_identity,
                                "owner_config_path": str(expected_route["owner_config"]),
                                "owner_config_identity": dict(app_runtime["owner_config_identity"]),
                                "owner_core_directory": str(app_runtime["core_directory"]),
                                "image_snapshot": str(content),
                                "image_snapshot_identity": {
                                    "size": len(snapshot_bytes), "sha256": _sha256(snapshot_bytes)
                                },
                                "task_config": str(task_config),
                                "task_config_identity": {
                                    "size": len(config_bytes), "sha256": _sha256(config_bytes)
                                },
                                "executable": str(executable),
                                "executable_identity": {
                                    "size": executable_identity["size"],
                                    "sha256": executable_identity["sha256"],
                                },
                                "route_expected": expected_route,
                            }
                            # The shared transaction owns its own lease across effects and recovery.
                            try:
                                released = release_task_lease(root, lease_owner)
                            except KeyboardInterrupt:
                                preserve_after_lease_release_failure()
                                raise
                            if not released:
                                preserve_after_lease_release_failure()
                                raise PrivateInputError("runtime.lease-lost")
                            lease_owner = ""

                            def task_route_until(child: subprocess.Popen[bytes], deadline_at: float) -> bool:
                                if time.monotonic() >= deadline_at:
                                    return False
                                inventory = inventory_host(
                                    str(executable),
                                    helper,
                                    process_ids=(child.pid, expected_route["owner_pid"]),
                                    deadline_at=deadline_at,
                                )
                                if time.monotonic() >= deadline_at:
                                    return False
                                return _derive_spawned_route(
                                    child,
                                    str(executable),
                                    inventory,
                                    expected_route,
                                    deadline_at=deadline_at,
                                ) is not None and time.monotonic() < deadline_at

                            def child_identity_until(child: subprocess.Popen[bytes], deadline_at: float) -> bool:
                                return time.monotonic() < deadline_at and child_identity(
                                    child,
                                    str(executable),
                                    expected_cdhash=expected_route.get("owner_cdhash"),
                                ) and time.monotonic() < deadline_at

                            def installed_module_until(child: subprocess.Popen[bytes], deadline_at: float) -> bool:
                                return time.monotonic() < deadline_at and child_loaded_installed_module(
                                    child,
                                    executable=executable,
                                    destination=destination,
                                    candidate_identity=inputs["candidate_identity"],
                                ) and time.monotonic() < deadline_at

                            def observe_until(child: subprocess.Popen[bytes], deadline_at: float) -> dict[str, str]:
                                return observe_attributed_child(
                                    child,
                                    executable=str(executable),
                                    helper=helper,
                                    route_expected=expected_route,
                                    deadline_at=deadline_at,
                                    # The task-owned export is the only producer;
                                    # a missing or defective file fails closed
                                    # (not-observed) and never prompts.
                                    screen_frame=lambda: _read_screen_frame(export, root=root, deadline_at=deadline_at),
                                )

                            export = create_screen_export(root)
                            boundaries = {
                                "inventory": lambda: inventory_host(
                                    str(executable), helper, process_ids=(expected_route["owner_pid"],)
                                ),
                                "owner_config_guard": lambda config_path, config_identity, core_directory: (
                                    config_path == expected_route["owner_config"]
                                    and dict(config_identity) == app_runtime["owner_config_identity"]
                                    and core_directory == app_runtime["core_directory"]
                                    and _configured_core_directory(
                                        config_path, app_runtime["application"]
                                    )
                                    == (
                                        Path(app_runtime["core_directory"]),
                                        app_runtime["owner_config_identity"],
                                    )
                                    and Path(app_runtime["destination"]).parent
                                    == Path(app_runtime["core_directory"])
                                    and Path(app_runtime["destination"]).name == TESTED_MODULE_NAME
                                ),
                                "task_route": lambda child: _derive_spawned_route(
                                    child,
                                    str(executable),
                                    inventory_host(
                                        str(executable),
                                        helper,
                                        process_ids=(child.pid, expected_route["owner_pid"]),
                                    ),
                                    expected_route,
                                ) is not None,
                                "task_route_deadline": task_route_until,
                                "installed_module": lambda child: child_loaded_installed_module(
                                    child,
                                    executable=executable,
                                    destination=destination,
                                    candidate_identity=inputs["candidate_identity"],
                                ),
                                "installed_module_deadline": installed_module_until,
                                "replace": os.replace,
                                "restore": os.replace,
                                "spawn_registered": lambda register_child: spawn_direct_child(
                                    child_argv,
                                    root,
                                    on_spawned=register_child,
                                    extra_env={SCREEN_FRAME_EXPORT_ENV: str(export)},
                                ),
                                "child_identity": lambda child: child_identity(
                                    child,
                                    str(executable),
                                    expected_cdhash=expected_route.get("owner_cdhash"),
                                ),
                                "child_identity_deadline": child_identity_until,
                                "child_reaped": lambda child: isinstance(child, subprocess.Popen) and child.poll() is not None,
                                "observe_deadline": observe_until,
                                "shutdown": lambda child: stop_owned_child(
                                    child,
                                    executable=str(executable),
                                    expected_cdhash=expected_route.get("owner_cdhash"),
                                ),
                            }
                            transaction = run_shared_transaction(root, inputs, boundaries)
                            status, reason = transaction["status"], transaction["reason"]
                            attempt_state = (
                                "consumed" if transaction["spawn_calls"] or transaction["install_calls"] else "not-started"
                            )
                            attempt_count = 1 if attempt_state == "consumed" else 0
                            rollback_verified = transaction["rollback_verified"]
                            effects = {
                                "install": transaction["install_calls"],
                                "launch": transaction["spawn_calls"],
                                "shutdown": transaction["shutdown_calls"],
                                "restore": transaction["restore_calls"],
                            }
                            signals = dict(transaction["signals"])
                            if status == "rollback-blocked":
                                preserve_root = True
                                cleanup = {
                                    "scratch_removed": False,
                                    "staging_removed": False,
                                    "child_reaped": transaction["spawn_calls"] == 0,
                                }
                        except KeyboardInterrupt:
                            if not preserve_unresolved_transaction() and not lease_release_failed:
                                status, reason = "blocked", "runtime.cancelled"
                        except PrivateInputError as exc:
                            if not preserve_unresolved_transaction() and not lease_release_failed:
                                status, reason = "blocked", exc.reason
                        except (OSError, RuntimeError, ValueError, TypeError, KeyError, subprocess.TimeoutExpired):
                            if not preserve_unresolved_transaction():
                                status, reason = "blocked", "runtime.identity-changed"
            else:
                status, reason = admission.get("decision", "invalid"), admission.get("reason", "scene-receipt-invalid")
        else:
            status, reason = "blocked", "runtime.request-missing"
    except _LeaseAcquisitionInterrupted as exc:
        if not preserve_unresolved_transaction():
            status, reason = "blocked", "runtime.cancelled"
            if admission_status == "not-assessed":
                admission_reason = scene_reason = reason
            if not exc.cleanup_complete:
                preserve_root = True
                cleanup = {"scratch_removed": False, "staging_removed": False, "child_reaped": True}
    except KeyboardInterrupt:
        if not preserve_unresolved_transaction():
            status, reason = "blocked", "runtime.cancelled"
            if admission_status == "not-assessed":
                admission_reason = scene_reason = reason
    except PrivateInputError as exc:
        if exc.reason == "snes.size-over-cap" and admission_status == "not-assessed":
            status, reason = "refused", "admission-refused"
            admission_status, admission_reason = "refused", exc.reason
            scene_status, scene_reason = "refused", "admission-refused"
        else:
            status, reason = "blocked", exc.reason
            if admission_status == "not-assessed":
                admission_reason = scene_reason = exc.reason
    except (OSError, RuntimeError, ValueError, TypeError, KeyError, subprocess.TimeoutExpired):
        if not preserve_unresolved_transaction():
            status, reason = "blocked", "runtime.inspection-failed"
            if admission_status == "not-assessed":
                admission_reason = scene_reason = reason
    finally:
        if root is not None and lease_owner and not lease_release_failed:
            try:
                if not release_task_lease(root, lease_owner):
                    preserve_after_lease_release_failure()
            except KeyboardInterrupt:
                preserve_after_lease_release_failure()
    pending_cleanup_result = root_binding.get("pending_cleanup_result")
    if pending_cleanup_result == "unresolved":
        preserve_root = True
        cleanup_ok = False
        status, reason = "rollback-blocked", "runtime.rollback-incomplete"
        cleanup = {"scratch_removed": False, "staging_removed": False, "child_reaped": True}
    elif preserve_root:
        cleanup_ok = False
    elif root is None:
        cleanup_ok = pending_cleanup_result == "resolved"
        if not cleanup_ok:
            cleanup = {"scratch_removed": False, "staging_removed": False, "child_reaped": True}
    else:
        try:
            root.lstat()
            root_exists = True
        except FileNotFoundError:
            root_exists = False
        except OSError:
            root_exists = True
        cleanup_ok = _safe_remove_root(root, binding=root_binding) if root_exists else True
    if not preserve_root:
        cleanup = {"scratch_removed": cleanup_ok, "staging_removed": cleanup_ok, "child_reaped": True}
    if not cleanup_ok:
        if not preserve_root and root is not None:
            status, reason = "rollback-blocked", "runtime.rollback-incomplete"
    _close_root_binding(root_binding)
    record = build_observation_record(
        stage=stage,
        status=status,
        reason=reason,
        controls=controls,
        timings_ms=timings_ms,
        admission_status=admission_status,
        admission_reason=admission_reason,
        scene_status=scene_status,
        scene_reason=scene_reason,
        areas=areas,
        effects=effects,
        attempt_state=attempt_state,
        attempt_count=attempt_count,
        rollback_verified=rollback_verified,
        cleanup=cleanup,
        signals=signals,
    )
    return record


def _read_only_verify(path: str | None = None) -> bool:
    """Verify the archived v1 record by default, or a task-owned v2 record by path."""
    if path is None:
        return (
            read_observation_document(
                ARCHIVED_OBSERVATION_PATH, validator=validate_observation_record_v1
            )
            is not None
        )
    return (
        read_observation_document(path, validator=validate_observation_record_v2) is not None
    )


def _main() -> int:
    parser = argparse.ArgumentParser(add_help=True)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--assess", action="store_true")
    modes.add_argument("--run", action="store_true")
    modes.add_argument("--verify-record", action="store_true")
    parser.add_argument("--request-fd", type=int)
    parser.add_argument("--evidence-fd", type=int)
    # ``--record-path`` keeps its own destination (``write_path``) so it can never
    # share the positional ``record_path`` attribute: a shared default would let
    # the positional silently overwrite the option value.
    parser.add_argument("--record-path", dest="write_path", default=None)
    parser.add_argument("record_path", nargs="?")
    args = parser.parse_args()
    if args.verify_record:
        if args.request_fd is not None or args.evidence_fd is not None or args.write_path is not None:
            return 2
        if _read_only_verify(args.record_path):
            print("RECORD OK")
            return 0
        print("RECORD INVALID")
        return 2
    if args.record_path is not None:
        return 2
    write_path = args.write_path or OBSERVATION_PATH
    if args.request_fd is None:
        # Fail closed before any owner effect: no private root, retained control,
        # owner route, admission, transaction or confirmation runs when no owner
        # guarded request is staged.
        stage_name = "assess" if args.assess else "run"
        try:
            record = run_no_launch(stage_name, write_path)
        except ValueError:
            print("PHASE21 RECORD status=invalid reason=scene-receipt-invalid")
            return 2
        print(f"PHASE21 {record['stage'].upper()} status={record['status']} reason={record['decision_reason']}")
        return 0
    request = None
    if args.request_fd is not None:
        # Owner intake runs before the handoff lock, private root, admission,
        # owner-route resolution, install or spawn. A version-2 request whose
        # profile is not the battery profile fails closed here with zero effects.
        try:
            request = read_request_fd(args.request_fd)
        except PrivateInputError as exc:
            record = _zero_effect_record("assess" if args.assess else "run", exc.reason)
            if not validate_observation_record(record):
                return 2
            write_observation_document(record, write_path)
            print(f"PHASE21 {record['stage'].upper()} status={record['status']} reason={record['decision_reason']}")
            return 0
    try:
        handoff_store, handoff_lock = _acquire_handoff_lock()
    except PrivateInputError:
        print("PHASE21 RUN status=blocked reason=runtime.route-unverified")
        return 0
    try:
        if args.assess:
            _remove_handoff_locked(handoff_store)
        expected_binding = None
        if args.run:
            prior = read_observation_document()
            if prior is None or prior["stage"] != "assess" or prior["status"] != "eligible":
                print("PHASE21 RUN status=blocked reason=runtime.route-unverified")
                return 0
            expected_binding = _consume_handoff_locked(handoff_store, prior)
            if expected_binding is None:
                print("PHASE21 RUN status=blocked reason=runtime.route-unverified")
                return 0

        evidence = None
        if args.request_fd is not None:
            try:
                if args.evidence_fd is not None:
                    evidence = read_evidence_fd(args.evidence_fd)
                # The request JSON alone cannot authorize the run: a fresh
                # owner-originated terminal confirmation is a second, independent
                # input. The production path never supplies the test-only seam.
                read_owner_confirmation()
            except PrivateInputError as exc:
                record = _zero_effect_record("assess" if args.assess else "run", exc.reason)
                if not validate_observation_record(record):
                    return 2
                write_observation_document(record, write_path)
                print(f"PHASE21 {record['stage'].upper()} status={record['status']} reason={record['decision_reason']}")
                return 0

        binding_capture: dict[str, str] = {}
        record = _assess(
            request,
            stage="assess" if args.assess else "run",
            execute=args.run,
            evidence=evidence,
            expected_handoff_binding=expected_binding,
            binding_capture=binding_capture if args.assess else None,
        )
        if args.assess and record["status"] == "eligible" and "binding_sha256" not in binding_capture:
            record["status"] = "blocked"
            record["decision_reason"] = "runtime.route-unverified"
        if not validate_observation_record(record):
            print("PHASE21 RECORD status=invalid reason=scene-receipt-invalid")
            return 2
        write_observation_document(record, write_path)
        if args.assess and record["status"] == "eligible":
            try:
                _publish_handoff_locked(handoff_store, binding_capture["binding_sha256"], record)
            except PrivateInputError:
                _remove_handoff_locked(handoff_store)
                record["status"] = "blocked"
                record["decision_reason"] = "runtime.route-unverified"
                write_observation_document(record, write_path)
        print(f"PHASE21 {record['stage'].upper()} status={record['status']} reason={record['decision_reason']}")
        return 0
    except PrivateInputError as exc:
        stage_name = "assess" if args.assess else "run"
        print(f"PHASE21 {stage_name.upper()} status=blocked reason={exc.reason}")
        return 0
    finally:
        _release_handoff_lock(handoff_lock)


if __name__ == "__main__":
    raise SystemExit(_main())
