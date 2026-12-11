#!/usr/bin/env python3
"""Task-owned decoy rehearsal for the Phase 25 guarded transaction.

The rehearsal never receives the owner's real paths or process.  It builds a
fake core directory and a fake candidate under one task-owned root, copies the
installed RetroArch bundle into task-owned scratch and launches that copy, and
runs the shared transaction with synthetic receipts and a synthetic owner
confirmation.  The owner's real core, config and save paths are only stat'ed
(metadata-only) and a read-only process snapshot is taken; an open-path audit
proves the transaction opened none of them.

Exit codes:
  0  expected outcome observed
  3  the injected control mutation was not detected
  1  the rehearsal itself failed
  2  environment prerequisite is absent
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Any, Callable, Mapping
from unittest.mock import patch

CHECKS_DIR = Path(__file__).resolve().parent
REPO_ROOT = CHECKS_DIR.parent
sys.path.insert(0, str(CHECKS_DIR))

import phase21_transaction as transaction_module  # noqa: E402
from phase21_transaction_test import identity, make_receipts  # noqa: E402

REQUIRED_CONTROLS = ("transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract")
SIGNAL_NAMES = tuple(transaction_module.SIGNALS)
OWNER_REAL_PREFIXES: list[Path] = []
AUDIT_ACTIVE = False
AUDIT_HITS: list[str] = []


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _fail(reason: str) -> "NoReturn":
    print(f"FAIL-REASON: {reason}", file=sys.stderr)
    raise SystemExit(1)


def _owner_paths() -> list[Path]:
    base = Path.home() / "Library" / "Application Support" / "RetroArch"
    return [
        base / "cores",
        base / "config" / "retroarch.cfg",
        base / "saves",
        base / "states",
    ]


def _owner_metadata() -> dict[str, tuple[int, int, int, int, int, int] | None]:
    """Metadata-only fingerprint: size, mtime_ns, inode, mode, uid, gid."""
    result: dict[str, tuple[int, int, int, int, int, int] | None] = {}
    for path in _owner_paths():
        try:
            info = path.lstat()
        except FileNotFoundError:
            result[str(path)] = None
            continue
        except OSError:
            result[str(path)] = None
            continue
        result[str(path)] = (
            info.st_size,
            info.st_mtime_ns,
            info.st_ino,
            stat.S_IMODE(info.st_mode),
            info.st_uid,
            info.st_gid,
        )
    return result


def _owner_processes() -> list[tuple[int, str, str]]:
    """Read-only process snapshot of any owner RetroArch process."""
    try:
        completed = subprocess.run(
            ["pgrep", "-x", "RetroArch"], capture_output=True, text=True, timeout=5
        )
    except (OSError, subprocess.TimeoutExpired):
        return []
    if completed.returncode not in (0, 1):
        return []
    rows: list[tuple[int, str, str]] = []
    for line in completed.stdout.splitlines():
        try:
            pid = int(line.strip())
        except ValueError:
            continue
        try:
            detail = subprocess.run(
                ["ps", "-p", str(pid), "-o", "lstart=,comm="],
                capture_output=True,
                text=True,
                timeout=5,
            )
        except (OSError, subprocess.TimeoutExpired):
            rows.append((pid, "", ""))
            continue
        text = " ".join(detail.stdout.split())
        rows.append((pid, text, ""))
    return sorted(rows)


def _audit_hook(event: str, args: tuple[Any, ...]) -> None:
    if not AUDIT_ACTIVE or event not in {"open", "os.open"}:
        return
    if not args:
        return
    value = args[0]
    if isinstance(value, bytes):
        try:
            value = value.decode("utf-8", errors="strict")
        except UnicodeDecodeError:
            return
    if not isinstance(value, str):
        return
    try:
        candidate = Path(value).resolve(strict=False)
    except (OSError, RuntimeError):
        return
    for prefix in OWNER_REAL_PREFIXES:
        if candidate == prefix or prefix in candidate.parents:
            AUDIT_HITS.append(str(candidate))


class OpenPathAudit:
    def __enter__(self) -> "OpenPathAudit":
        global AUDIT_ACTIVE
        AUDIT_HITS.clear()
        AUDIT_ACTIVE = True
        return self

    def __exit__(self, *exc: object) -> None:
        global AUDIT_ACTIVE
        AUDIT_ACTIVE = False


def _tree_fingerprint(root: Path) -> list[tuple[str, int, int, str]]:
    rows: list[tuple[str, int, int, str]] = []
    for path in sorted(root.rglob("*")):
        info = path.lstat()
        digest = _sha256(path.read_bytes()) if stat.S_ISREG(info.st_mode) else ""
        rows.append((str(path.relative_to(root)), stat.S_IMODE(info.st_mode), info.st_size, digest))
    return rows


def _spawn_owner() -> subprocess.Popen[bytes]:
    return subprocess.Popen(
        [sys.executable, "-B", "-c", "import time; time.sleep(300)"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        close_fds=True,
    )


def _spawn_app(app_executable: Path) -> subprocess.Popen[bytes]:
    return subprocess.Popen(
        [str(app_executable), "--version"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        close_fds=True,
    )


class Rehearsal:
    def __init__(self, root: Path, module: Path, app: Path) -> None:
        self.root = root
        self.module = module
        self.app = app
        self.app_executable = app / "Contents" / "MacOS" / "RetroArch"
        self.owner_process: subprocess.Popen[bytes] | None = None
        self.child: dict[str, Any] | None = None
        self.executable = self.app_executable

    def setup(self) -> None:
        self.root.mkdir(mode=0o700, parents=True, exist_ok=False)
        self.root = self.root.resolve(strict=True)
        identities = make_receipts(self.root)
        self.identities = identities
        self.fake_cores = self.root / "fake-cores"
        self.fake_cores.mkdir(mode=0o700)
        self.destination = self.fake_cores / "superfriendo_libretro.dylib"
        self.original = b"phase25 fake installed module bytes\n"
        self.destination.write_bytes(self.original)
        self.destination.chmod(0o600)
        self.candidate = self.root / "candidate-retention" / "candidate" / "superfriendo_libretro.dylib"
        self.candidate.parent.mkdir(mode=0o700, parents=True)
        self.module_bytes = self.module.read_bytes()
        self.candidate.write_bytes(self.module_bytes)
        self.candidate.chmod(0o600)
        self.snapshot = self.root / "image.snapshot"
        self.snapshot.write_bytes(b"phase25 synthetic image snapshot\n")
        self.snapshot.chmod(0o600)
        self.task_config = self.root / "task.cfg"
        self.task_config.write_text("synthetic task config\n", encoding="utf-8")
        self.task_config.chmod(0o600)
        self.owner_config = self.root / "owner.cfg"
        self.owner_config.write_text("synthetic owner config\n", encoding="utf-8")
        self.owner_config.chmod(0o600)
        self.owner_process = _spawn_owner()
        time.sleep(0.05)
        if self.owner_process.poll() is not None:
            _fail("phase25.rehearsal-owner-process")

    def inputs(self) -> dict[str, Any]:
        assert self.owner_process is not None
        route_expected = {
            "task_executable": str(self.executable),
            "task_config": str(self.task_config.resolve()),
            "owner_pid": self.owner_process.pid,
            "owner_start": "owner-start-1",
            "owner_config": str(self.owner_config.resolve()),
            "owner_window": "owner-window-1",
        }
        return {
            "identities": dict(self.identities),
            "candidate": str(self.candidate.resolve()),
            "candidate_identity": identity(self.candidate),
            "destination": str(self.destination.resolve()),
            "destination_identity": identity(self.destination),
            "destination_parent_identity": transaction_module.trusted_directory_identity(self.fake_cores),
            "image_snapshot": str(self.snapshot.resolve()),
            "image_snapshot_identity": identity(self.snapshot),
            "task_config": str(self.task_config.resolve()),
            "task_config_identity": identity(self.task_config),
            "executable": str(self.executable),
            "executable_identity": identity(self.executable),
            "route_expected": route_expected,
        }

    def inventory(self) -> dict[str, Any]:
        assert self.owner_process is not None
        route = self.inputs()["route_expected"]
        return {
            "complete": True,
            "processes": [
                {
                    "pid": route["owner_pid"],
                    "start": route["owner_start"],
                    "executable": route["task_executable"],
                    "parent_pid": os.getpid(),
                    "config": route["owner_config"],
                }
            ],
            "windows": [{"id": route["owner_window"], "pid": route["owner_pid"]}],
        }

    def boundaries(self, *, skip_restore: bool = False) -> dict[str, Any]:
        inputs = self.inputs()

        def spawn() -> dict[str, Any]:
            process = _spawn_app(self.app_executable)
            self.child = {
                "pid": process.pid,
                "process": process,
                "executable": str(self.app_executable),
            }
            return self.child

        def child_identity(child: Any) -> bool:
            return (
                isinstance(child, Mapping)
                and child.get("pid") == getattr(child.get("process"), "pid", None)
                and child.get("executable") == str(self.app_executable)
            )

        def task_route(child: Any) -> bool:
            return child_identity(child) and self.child is not None

        def installed_module(child: Any) -> bool:
            return child_identity(child) and self.destination.read_bytes() == self.module_bytes

        def observe(child: Any) -> dict[str, str]:
            signals = {name: "not-observed" for name in SIGNAL_NAMES}
            signals["visible_screen"] = "not-established"
            return signals

        def shutdown(child: Any) -> bool:
            process = child.get("process")
            if process is None:
                return False
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=2)
            return process.poll() is not None

        def child_reaped(child: Any) -> bool:
            process = child.get("process")
            return process is not None and process.poll() is not None

        def restore(stage: str, target: str) -> None:
            if skip_restore:
                return
            os.replace(stage, target)

        boundaries = {
            "inventory": lambda: self.inventory(),
            "spawn": spawn,
            "child_identity": child_identity,
            "task_route": task_route,
            "installed_module": installed_module,
            "observe": observe,
            "shutdown": shutdown,
            "child_reaped": child_reaped,
            "replace": os.replace,
            "restore": restore,
        }
        return boundaries

    def assert_transaction_paths(self, inputs: Mapping[str, Any]) -> None:
        task_owned = Path(tempfile.gettempdir()).resolve(strict=True)
        values = [
            inputs["candidate"],
            inputs["destination"],
            inputs["image_snapshot"],
            inputs["task_config"],
            inputs["executable"],
            inputs["route_expected"]["task_executable"],
            inputs["route_expected"]["task_config"],
            inputs["route_expected"]["owner_config"],
        ]
        for value in values:
            path = Path(value)
            if not (path == task_owned or task_owned in path.parents):
                _fail("phase25.rehearsal-owner-path")

    def cleanup(self) -> None:
        if self.owner_process is not None and self.owner_process.poll() is None:
            self.owner_process.terminate()
            try:
                self.owner_process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.owner_process.kill()
                self.owner_process.wait(timeout=2)
        if self.child is not None:
            process = self.child.get("process")
            if process is not None and process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=2)


def _run_normal(rehearsal: Rehearsal) -> tuple[dict[str, Any], list[tuple[str, int, int, str]]]:
    before = _tree_fingerprint(rehearsal.fake_cores)
    inputs = rehearsal.inputs()
    rehearsal.assert_transaction_paths(inputs)
    with OpenPathAudit():
        result = transaction_module.run_transaction(
            rehearsal.root, inputs, rehearsal.boundaries()
        )
    after = _tree_fingerprint(rehearsal.fake_cores)
    if (result["status"], result["reason"]) != ("recovered", "runtime.deadline"):
        _fail("phase25.rehearsal-outcome")
    if not result["rollback_verified"] or result["restore_calls"] != 1:
        _fail("phase25.rehearsal-rollback-unverified")
    if (result["install_calls"], result["spawn_calls"]) != (1, 1):
        _fail("phase25.rehearsal-effects")
    if rehearsal.destination.read_bytes() != rehearsal.original:
        _fail("phase25.rehearsal-restore-bytes")
    if _sha256(rehearsal.destination.read_bytes()) != _sha256(rehearsal.original):
        _fail("phase25.rehearsal-restore-hash")
    if before != after:
        _fail("phase25.rehearsal-tree-not-identical")
    if (rehearsal.root / ".phase21-journal.json").exists() or (rehearsal.root / ".phase21-original-backup").exists():
        _fail("phase25.rehearsal-recovery-material")
    if (rehearsal.root / ".phase21-lease").exists():
        _fail("phase25.rehearsal-lease")
    attempt = json.loads((rehearsal.root / ".phase21-attempt.json").read_text(encoding="utf-8"))
    if attempt.get("state") != "consumed":
        _fail("phase25.rehearsal-attempt-state")
    return result, before


def _run_rollback_mutation(rehearsal: Rehearsal) -> dict[str, Any]:
    inputs = rehearsal.inputs()
    rehearsal.assert_transaction_paths(inputs)
    result = transaction_module.run_transaction(
        rehearsal.root, inputs, rehearsal.boundaries(skip_restore=True)
    )
    if (result["status"], result["reason"]) != ("rollback-blocked", "runtime.rollback-failed"):
        return {"detected": False, "result": result}
    if result["rollback_verified"]:
        return {"detected": False, "result": result}
    if rehearsal.destination.read_bytes() != rehearsal.module_bytes:
        return {"detected": False, "result": result}
    if not (rehearsal.root / ".phase21-journal.json").exists():
        return {"detected": False, "result": result}
    if not (rehearsal.root / ".phase21-original-backup").exists():
        return {"detected": False, "result": result}
    return {"detected": True, "result": result}


def _run_install_permission(rehearsal: Rehearsal) -> dict[str, Any]:
    inputs = rehearsal.inputs()
    rehearsal.assert_transaction_paths(inputs)
    with patch.object(
        transaction_module.os, "fchown", side_effect=PermissionError("synthetic denial")
    ):
        result = transaction_module.run_transaction(
            rehearsal.root, inputs, rehearsal.boundaries()
        )
    detected = (
        (result["status"], result["reason"]) == ("blocked", "runtime.install-failed")
        and (result["install_calls"], result["spawn_calls"], result["restore_calls"]) == (0, 0, 0)
        and not result["rollback_verified"]
        and rehearsal.destination.read_bytes() == rehearsal.original
        and not (rehearsal.root / ".phase21-journal.json").exists()
        and not (rehearsal.root / ".phase21-original-backup").exists()
    )
    return {"detected": detected, "result": result}


def _run_rollback_blocked(rehearsal: Rehearsal) -> dict[str, Any]:
    inputs = rehearsal.inputs()
    rehearsal.assert_transaction_paths(inputs)
    result = transaction_module.run_transaction(
        rehearsal.root, inputs, rehearsal.boundaries(skip_restore=True)
    )
    detected = (
        (result["status"], result["reason"]) == ("rollback-blocked", "runtime.rollback-failed")
        and not result["rollback_verified"]
        and rehearsal.destination.read_bytes() == rehearsal.module_bytes
        and (rehearsal.root / ".phase21-journal.json").exists()
        and (rehearsal.root / ".phase21-original-backup").exists()
        and (rehearsal.root / ".phase21-original-backup").read_bytes() == rehearsal.original
        and (rehearsal.root / ".phase21-attempt.json").read_text(encoding="utf-8") == "started\n"
    )
    return {"detected": detected, "result": result}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--module", required=True)
    parser.add_argument("--app", required=True)
    parser.add_argument("--root", required=True)
    parser.add_argument(
        "--case",
        choices=("normal", "rollback-mutation", "install-permission", "rollback-blocked"),
        default="normal",
    )
    args = parser.parse_args()

    global OWNER_REAL_PREFIXES
    OWNER_REAL_PREFIXES = [path.resolve(strict=False) for path in _owner_paths()]
    sys.addaudithook(_audit_hook)

    module = Path(args.module).resolve(strict=True)
    app = Path(args.app).resolve(strict=True)
    app_executable = app / "Contents" / "MacOS" / "RetroArch"
    if not app_executable.is_file():
        _fail("phase25.rehearsal-app-copy")

    before_metadata = _owner_metadata()
    before_processes = _owner_processes()

    rehearsal = Rehearsal(Path(args.root), module, app)
    try:
        rehearsal.setup()
        if args.case == "normal":
            result, _before = _run_normal(rehearsal)
            print(f"REHEARSAL: outcome=recovered reason={result['reason']} rollback-verified=true")
            print(f"REHEARSAL: install={result['install_calls']} launch={result['spawn_calls']} restore={result['restore_calls']}")
        else:
            runner = {
                "rollback-mutation": _run_rollback_mutation,
                "install-permission": _run_install_permission,
                "rollback-blocked": _run_rollback_blocked,
            }[args.case]
            outcome = runner(rehearsal)
            result = outcome["result"]
            print(
                f"REHEARSAL: control={args.case} "
                f"detected={'true' if outcome['detected'] else 'false'} "
                f"status={result['status']} reason={result['reason']}"
            )
            if not outcome["detected"]:
                return 3
    finally:
        rehearsal.cleanup()

    if rehearsal.child is not None:
        process = rehearsal.child.get("process")
        if process is not None and process.poll() is None:
            _fail("phase25.rehearsal-child-remains")
    if rehearsal.owner_process is not None and rehearsal.owner_process.poll() is None:
        _fail("phase25.rehearsal-owner-process-remains")

    after_metadata = _owner_metadata()
    after_processes = _owner_processes()
    if before_metadata != after_metadata:
        _fail("phase25.rehearsal-owner-metadata-changed")
    if before_processes != after_processes:
        _fail("phase25.rehearsal-owner-process-changed")
    if AUDIT_HITS:
        _fail("phase25.rehearsal-owner-path-opened")

    print(f"REHEARSAL: app-copy={app}")
    print(f"REHEARSAL: module-sha256={_sha256(module.read_bytes())}")
    print("REHEARSAL: owner-metadata=unchanged owner-process=unchanged open-path-audit=no-owner-path")
    print("REHEARSAL: synthetic-owner-confirmation=injected (not a real owner run)")
    print("CLAIM: synthetic-rehearsal-only; no owner image, core, config, save or process was used")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
