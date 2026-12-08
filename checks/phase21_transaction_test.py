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


def make_receipts(
    root: Path,
    *,
    unknown_area: str | None = None,
    dispositions: dict[str, str] | None = None,
) -> dict[str, object]:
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
    status_by_area = {area: "supported" for area in AREAS}
    if dispositions:
        status_by_area.update(dispositions)
    if unknown_area:
        status_by_area[unknown_area] = "unknown"
    for area in AREAS:
        demand_id = f"demand-{area}"
        model_id = f"model-{area}"
        disposition = status_by_area[area]
        role = "absence" if disposition == "not-needed" else "model"
        source = f"synthetic {role} evidence for {area}\n".encode()
        source_path = root / f"{model_id}.txt"
        source_path.write_bytes(source)
        source_sha = sha256(source)
        source_identities[model_id] = source_sha
        if disposition in {"supported", "not-needed"}:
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
                        "role": role,
                        "revision": "model-rev-7",
                        "source_kind": "repository",
                        "locator": f"model@review/{area}.md:10-12",
                        "start": 10,
                        "end": 12,
                        "source_identity": source_sha,
                        "source_path": str(source_path),
                        "finding": (
                            f"synthetic scoped pre-screen absence for {area}"
                            if role == "absence"
                            else f"synthetic implementation support for {area}"
                        ),
                    },
                ]
            )
        if disposition not in {"supported", "not-needed"}:
            rows.append(f"{area}\t{disposition}\t\t")
        else:
            support_finding = (
                f"synthetic scoped pre-screen absence for {area}"
                if role == "absence"
                else f"synthetic implementation support for {area}"
            )
            rows.append(
                f"{area}\t{disposition}\t{demand_id} | synthetic reset demand for {area}"
                f"\t{model_id} | {support_finding}"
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
    if "blocked" in status_by_area.values():
        decision, reason = "blocked", "analysis-blocked"
    elif "unsupported" in status_by_area.values():
        decision, reason = "refused", "unsupported-feature"
    elif "unknown" in status_by_area.values():
        decision, reason = "unknown", "unknown-demand"
    else:
        decision, reason = "eligible", "none"
    if reason != "none":
        rows.append(f"reason\t{reason}")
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


class SceneControlTests(unittest.TestCase):
    def test_each_area_blocks_missing_unknown_unsupported_blocked_malformed_and_stale(self) -> None:
        expected = {
            "missing": ("invalid", "scene-receipt-invalid", 2),
            "unknown": ("unknown", "unknown-demand", 1),
            "unsupported": ("refused", "unsupported-feature", 1),
            "blocked": ("blocked", "analysis-blocked", 1),
            "malformed": ("invalid", "scene-receipt-invalid", 2),
            "stale": ("invalid", "scene-evidence-stale", 2),
        }
        for area in AREAS:
            for mutation, expected_result in expected.items():
                with self.subTest(area=area, mutation=mutation), tempfile.TemporaryDirectory(
                    prefix="phase21-scene-matrix-"
                ) as directory:
                    root = Path(directory) / "task"
                    disposition = {
                        "unknown": "unknown",
                        "unsupported": "unsupported",
                        "blocked": "blocked",
                        "malformed": "supported",
                        "stale": "supported",
                        "missing": "supported",
                    }[mutation]
                    identities = make_receipts(root, dispositions={area: disposition})
                    scene_path = root / "scene.tsv"
                    scene_lines = scene_path.read_text(encoding="utf-8").splitlines()
                    if mutation == "missing":
                        scene_lines = [line for line in scene_lines if not line.startswith(f"{area}\t")]
                    elif mutation == "malformed":
                        scene_lines = [
                            f"{area}\tmalformed-disposition\t\t" if line.startswith(f"{area}\t") else line
                            for line in scene_lines
                        ]
                    elif mutation == "stale":
                        manifest_path = root / "evidence.json"
                        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
                        model = next(item for item in manifest["evidence"] if item["id"] == f"model-{area}")
                        model["revision"] = "model-rev-6"
                        manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
                    scene_path.write_text("\n".join(scene_lines) + "\n", encoding="utf-8")
                    result = evaluate_receipts(root, identities)
                    self.assertEqual(
                        (result["decision"], result["reason"], result["exit_code"]), expected_result
                    )
                    inputs, boundaries, effects, destination, _candidate = make_transaction_from_root(
                        root, identities
                    )
                    original = destination.read_bytes()
                    transaction = run_transaction(root, inputs, boundaries)
                    expected_status, expected_reason, _expected_exit = expected_result
                    self.assertEqual((transaction["status"], transaction["reason"]), (expected_status, expected_reason))
                    self.assertEqual(transaction["install_calls"], 0)
                    self.assertEqual(transaction["spawn_calls"], 0)
                    self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0})
                    self.assertEqual(destination.read_bytes(), original)

    def test_positive_supported_and_not_needed_mix_has_bound_evidence(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-scene-mix-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root, dispositions={"apu": "not-needed", "sram": "not-needed"})
            result = evaluate_receipts(root, identities)
            self.assertEqual((result["decision"], result["reason"], result["exit_code"]), ("eligible", "none", 0))
            self.assertEqual(result["areas"]["apu"], "not-needed")
            self.assertEqual(result["areas"]["sram"], "not-needed")

    def test_admission_precedence_metadata_and_source_binding_controls(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-scene-invalid-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root, dispositions={"ppu": "unknown", "apu": "unsupported", "sram": "blocked"})
            result = evaluate_receipts(root, identities)
            self.assertEqual((result["decision"], result["reason"]), ("blocked", "analysis-blocked"))

            def invalidates(label: str, mutate) -> None:
                with self.subTest(control=label), tempfile.TemporaryDirectory(
                    prefix="phase21-scene-negative-"
                ) as control_dir:
                    control_root = Path(control_dir) / "task"
                    control_ids = make_receipts(control_root)
                    mutate(control_root, control_ids)
                    invalid = evaluate_receipts(control_root, control_ids)
                    self.assertEqual(invalid["decision"], "invalid")
                    self.assertEqual(invalid["exit_code"], 2)
                    self.assertIn(invalid["reason"], {"scene-receipt-invalid", "scene-evidence-stale"})

            invalidates(
                "duplicate-area",
                lambda path, _ids: (path / "scene.tsv").write_text(
                    (path / "scene.tsv").read_text() + (path / "scene.tsv").read_text().splitlines()[0] + "\n",
                    encoding="utf-8",
                ),
            )
            invalidates(
                "extra-area",
                lambda path, _ids: (path / "scene.tsv").write_text(
                    (path / "scene.tsv").read_text().replace("decision\teligible\n", "ghost\tsupported\t\t\ndecision\teligible\n"),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "stale-model-revision",
                lambda path, _ids: (path / "evidence.json").write_text(
                    (path / "evidence.json").read_text().replace('"model_revision": "model-rev-7"', '"model_revision": "old"'),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "changed-source-bytes",
                lambda path, _ids: (path / "model-cpu-bus.txt").write_text("changed bytes\n", encoding="utf-8"),
            )
            invalidates(
                "placeholder-finding",
                lambda path, _ids: (path / "evidence.json").write_text(
                    (path / "evidence.json").read_text().replace("synthetic reset demand for cpu-bus", "placeholder"),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "cross-area-reference",
                lambda path, _ids: (path / "scene.tsv").write_text(
                    (path / "scene.tsv").read_text().replace("demand-cpu-bus |", "demand-ppu |", 1),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "cross-role-reference",
                lambda path, _ids: (path / "scene.tsv").write_text(
                    (path / "scene.tsv").read_text().replace("demand-cpu-bus |", "model-cpu-bus |", 1),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "decision-mismatch",
                lambda path, _ids: (path / "scene.tsv").write_text(
                    (path / "scene.tsv").read_text().replace("decision\teligible", "decision\tunknown"),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "extra-column",
                lambda path, _ids: (path / "scene.tsv").write_text(
                    (path / "scene.tsv").read_text().replace("cpu-bus\tsupported", "cpu-bus\tsupported\textra", 1),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "nonzero-bus-counter",
                lambda path, _ids: (path / "admission.tsv").write_text(
                    (path / "admission.tsv").read_text().replace("bus-records\t0", "bus-records\t1"),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "nonzero-dma-counter",
                lambda path, _ids: (path / "admission.tsv").write_text(
                    (path / "admission.tsv").read_text().replace("dma-bytes\t0", "dma-bytes\t1"),
                    encoding="utf-8",
                ),
            )
            invalidates(
                "invalid-utf8",
                lambda path, _ids: (path / "scene.tsv").write_bytes((path / "scene.tsv").read_bytes() + b"\xff"),
            )
            invalidates(
                "control-character",
                lambda path, _ids: (path / "scene.tsv").write_text(
                    (path / "scene.tsv").read_text().replace("eligible", "eligible\x01", 1), encoding="utf-8"
                ),
            )

    def test_typed_admission_refusal_requires_six_not_assessed_rows(self) -> None:
        cases = (
            ("refused", "snes.sram-type-mismatch", "admission-refused"),
            ("unknown", "phase20.image-unresolved", "admission-unknown"),
            ("blocked", "phase20.probe-failed", "admission-blocked"),
        )
        for outcome, admission_reason, scene_reason in cases:
            with self.subTest(outcome=outcome), tempfile.TemporaryDirectory(prefix="phase21-admission-") as directory:
                root = Path(directory) / "task"
                identities = make_receipts(root, dispositions={area: "not-assessed" for area in AREAS})
                (root / "evidence.json").unlink()
                (root / "admission.tsv").write_text(
                    f"reason\t{admission_reason}\ndecision\t{outcome}\n", encoding="utf-8"
                )
                scene_lines = [f"{area}\tnot-assessed\t\t" for area in AREAS]
                scene_lines.extend([f"reason\t{scene_reason}", f"decision\t{outcome}"])
                (root / "scene.tsv").write_text("\n".join(scene_lines) + "\n", encoding="utf-8")
                result = evaluate_receipts(root, identities)
                # Scene metadata is consistently typed; non-eligible admissions exit 1.
                self.assertEqual((result["decision"], result["reason"], result["exit_code"]), (outcome, scene_reason, 1))


def identity(path: Path) -> dict[str, object]:
    data = path.read_bytes()
    return {"size": len(data), "sha256": sha256(data)}


def make_transaction(root: Path, *, unknown_area: str | None = None, dispositions: dict[str, str] | None = None):
    identities = make_receipts(root, unknown_area=unknown_area, dispositions=dispositions)
    return make_transaction_from_root(root, identities)


def make_transaction_from_root(root: Path, identities: dict[str, object]):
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
