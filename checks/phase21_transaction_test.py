"""Synthetic-only controls for the retained Phase 21 transaction."""

from __future__ import annotations

import hashlib
import json
import os
import tempfile
import unittest
from pathlib import Path

from phase21_transaction import evaluate_receipts, run_transaction


AREAS = ("cpu-bus", "interrupts-dma", "ppu", "apu", "sram", "controller")
IMAGE_ID = "a" * 64
MODEL_ID = "b" * 64


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def make_receipts(root: Path, *, unknown_area: str | None = None) -> dict[str, object]:
    """Create a complete private receipt set from synthetic facts only."""
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    owner_marker = root / "phase21-owner"
    owner_marker.write_text("synthetic-checkout\n", encoding="utf-8")
    owner_marker.chmod(0o600)
    (root / "admission.tsv").write_text(
        "profile\ts0-ntsc-lorom-sram\n"
        "sram-bytes\t8192\n"
        "bus-records\t0\n"
        "dma-bytes\t0\n"
        "decision\tadmitted\n",
        encoding="utf-8",
    )

    evidence: list[dict[str, object]] = []
    rows: list[str] = []
    source_identities: dict[str, str] = {}
    for area in AREAS:
        demand_id = f"demand-{area}"
        model_id = f"model-{area}"
        source = f"synthetic model evidence for {area}\n".encode()
        source_path = root / f"{model_id}.txt"
        source_path.write_bytes(source)
        source_sha = sha256(source)
        source_identities[model_id] = source_sha
        if area != unknown_area:
            evidence.extend(
                [
                    {
                        "id": demand_id,
                        "area": area,
                        "role": "demand",
                        "revision": "image-rev-1",
                        "source_kind": "image",
                        "locator": "image@10-20",
                        "start": 16,
                        "end": 32,
                        "source_identity": IMAGE_ID,
                        "finding": f"synthetic reset demand for {area}",
                    },
                    {
                        "id": model_id,
                        "area": area,
                        "role": "model",
                        "revision": "model-rev-7",
                        "source_kind": "repository",
                        "locator": f"model@src/{area}.c:10-12",
                        "start": 10,
                        "end": 12,
                        "source_identity": source_sha,
                        "source_path": str(source_path),
                        "finding": f"synthetic implementation support for {area}",
                    },
                ]
            )
        if area == unknown_area:
            rows.append(f"{area}\tunknown\t\t")
        else:
            rows.append(
                f"{area}\tsupported\t{demand_id} | synthetic reset demand for {area}"
                f"\t{model_id} | synthetic implementation support for {area}"
            )
    (root / "evidence.json").write_text(
        json.dumps(
            {
                "image_revision": "image-rev-1",
                "image_identity": IMAGE_ID,
                "model_revision": "model-rev-7",
                "evidence": evidence,
            },
            sort_keys=True,
        ),
        encoding="utf-8",
    )
    decision = "unknown" if unknown_area else "eligible"
    if unknown_area:
        rows.append("reason\tunknown-demand")
    rows.append(f"decision\t{decision}")
    (root / "scene.tsv").write_text("\n".join(rows) + "\n", encoding="utf-8")
    return {
        "image_revision": "image-rev-1",
        "image_identity": IMAGE_ID,
        "image_size": 32768,
        "model_revision": "model-rev-7",
        "source_identities": source_identities,
        "checkout_marker": "synthetic-checkout",
    }


class ReceiptTracerTests(unittest.TestCase):
    def test_complete_synthetic_receipt_is_eligible(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-receipt-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root)
            result = evaluate_receipts(root, identities)
            self.assertEqual(result["decision"], "eligible")
            self.assertEqual(result["reason"], "none")
            self.assertEqual(result["exit_code"], 0)
            self.assertEqual(tuple(result["areas"]), AREAS)

    def test_unsubstantiated_area_is_a_fixed_no_launch_result(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-receipt-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root, unknown_area="cpu-bus")
            result = evaluate_receipts(root, identities)
            self.assertEqual(result["decision"], "unknown")
            self.assertEqual(result["reason"], "unknown-demand")
            self.assertEqual(result["exit_code"], 1)
            self.assertEqual(result["areas"]["cpu-bus"], "unknown")


def identity(path: Path) -> dict[str, object]:
    data = path.read_bytes()
    return {"size": len(data), "sha256": sha256(data)}


def make_transaction(root: Path, *, unknown_area: str | None = None):
    identities = make_receipts(root, unknown_area=unknown_area)
    snapshot = root / "image.snapshot"
    snapshot.write_bytes(b"synthetic image snapshot\n")
    candidate = root / "candidate.module"
    candidate.write_bytes(b"synthetic tested module bytes\n")
    destination = root / "installed.module"
    destination.write_bytes(b"original synthetic module bytes\n")
    config = root / "task.cfg"
    config.write_text("synthetic task config\n", encoding="utf-8")
    executable = root / "frontend.bin"
    executable.write_bytes(b"synthetic executable identity\n")
    route_expected = {
        "task_pid": 4101,
        "task_start": "task-start-1",
        "task_executable": str(executable.resolve()),
        "task_parent_pid": os.getpid(),
        "task_config": str(config.resolve()),
        "task_window": "task-window-1",
        "owner_pid": 4100,
        "owner_start": "owner-start-1",
        "owner_config": "/synthetic/owner/config",
        "owner_window": "owner-window-1",
    }
    process_task = {
        "pid": 4101,
        "start": "task-start-1",
        "executable": str(executable.resolve()),
        "parent_pid": os.getpid(),
        "config": str(config.resolve()),
    }
    process_owner = {
        "pid": 4100,
        "start": "owner-start-1",
        "executable": "/synthetic/owner/frontend",
        "parent_pid": 1,
        "config": "/synthetic/owner/config",
    }
    inventory = {
        "complete": True,
        "processes": [process_task, process_owner],
        "windows": [
            {"id": "task-window-1", "pid": 4101},
            {"id": "owner-window-1", "pid": 4100},
        ],
    }
    inputs = {
        "identities": identities,
        "candidate": str(candidate),
        "candidate_identity": identity(candidate),
        "destination": str(destination),
        "destination_identity": identity(destination),
        "image_snapshot": str(snapshot),
        "image_snapshot_identity": identity(snapshot),
        "task_config": str(config),
        "task_config_identity": identity(config),
        "executable": str(executable),
        "executable_identity": identity(executable),
        "route_expected": route_expected,
    }
    effects = {"install": 0, "spawn": 0, "shutdown": 0}

    def replace(stage: str, target: str) -> None:
        effects["install"] += 1
        os.replace(stage, target)

    def spawn():
        effects["spawn"] += 1
        return {"pid": 4102, "start": "child-start-1", "parent_pid": os.getpid()}

    def observe(child):
        return {
            "callback_readiness": "observed",
            "guest_progress": "observed",
            "title_progress": "observed",
            "input": "not-observed",
            "video": "observed",
            "visible_screen": "observed",
            "audio_samples": "observed",
            "audible_output": "not-observed",
        }

    def shutdown(child):
        effects["shutdown"] += 1
        return True

    boundaries = {
        "inventory": lambda: inventory,
        "replace": replace,
        "spawn": spawn,
        "observe": observe,
        "shutdown": shutdown,
        "child_identity": lambda child: child == {
            "pid": 4102,
            "start": "child-start-1",
            "parent_pid": os.getpid(),
        },
    }
    return inputs, boundaries, effects, destination, candidate


class TransactionTracerTests(unittest.TestCase):
    def test_eligible_fixture_replaces_once_and_observes_one_owned_child(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-transaction-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, candidate = make_transaction(root)
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual(result["status"], "eligible")
            self.assertEqual(result["install_calls"], 1)
            self.assertEqual(result["spawn_calls"], 1)
            self.assertEqual(result["shutdown_calls"], 1)
            self.assertEqual(effects, {"install": 1, "spawn": 1, "shutdown": 1})
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertEqual(result["signals"]["visible_screen"], "observed")

    def test_unsubstantiated_fixture_never_installs_or_spawns(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-transaction-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(
                root, unknown_area="cpu-bus"
            )
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual(result["status"], "unknown")
            self.assertEqual(result["reason"], "unknown-demand")
            self.assertEqual(result["install_calls"], 0)
            self.assertEqual(result["spawn_calls"], 0)
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0})
            self.assertEqual(destination.read_bytes(), original)


if __name__ == "__main__":
    unittest.main(verbosity=2)
