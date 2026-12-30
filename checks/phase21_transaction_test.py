"""Synthetic-only controls for the retained Phase 21 transaction."""

from __future__ import annotations

import contextlib
import fcntl
import hashlib
import inspect
import io
import json
import multiprocessing
import os
import plistlib
import re
import signal
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from types import SimpleNamespace
from unittest.mock import patch
from pathlib import Path

from phase21_transaction import evaluate_receipts, run_transaction, validate_record, validate_route
import phase21_transaction as transaction_module
import phase21_owner_smoke as owner_module
from phase21_owner_smoke import (
    build_child_argv,
    build_task_config,
    parse_adapter_observations,
    parse_process_snapshot,
    parse_window_snapshot,
    render_observation_document,
    run_shared_transaction,
    validate_host_route,
)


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
        "profile": "s0-ntsc-lorom-sram",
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

    def test_battery_route_refusal_preserves_phase20_and_phase21_reasons(self) -> None:
        for reason in ("phase20.battery-route-required", "phase21.battery-route-required"):
            with self.subTest(reason=reason), tempfile.TemporaryDirectory(prefix="phase21-admission-") as directory:
                root = Path(directory) / "task"
                identities = make_receipts(root)
                (root / "admission.tsv").write_text(
                    f"reason\t{reason}\ndecision\trefused\n", encoding="utf-8"
                )
                (root / "evidence.json").write_text(
                    json.dumps(
                        {
                            "image_revision": "image-rev-1",
                            "image_identity": IMAGE_ID,
                            "model_revision": "model-rev-7",
                            "evidence": [],
                        }
                    ),
                    encoding="utf-8",
                )
                (root / "scene.tsv").write_text(
                    "".join(f"{area}\tnot-assessed\t\t\n" for area in AREAS)
                    + "reason\tadmission-refused\ndecision\trefused\n",
                    encoding="utf-8",
                )
                result = evaluate_receipts(root, identities)
                self.assertEqual(
                    (result["decision"], result["reason"], result["exit_code"]),
                    ("refused", "admission-refused", 1),
                )

    def test_admission_snapshot_identity_must_match_receipt_identities(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-admission-identity-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root)
            admission = (
                "profile\ts0-ntsc-lorom-sram\n"
                "sram-bytes\t8192\n"
                "bus-records\t0\n"
                "dma-bytes\t0\n"
                "input-size\t32768\n"
                f"input-sha256\t{IMAGE_ID}\n"
                "decision\tadmitted\n"
            )
            (root / "admission.tsv").write_text(admission, encoding="utf-8")
            result = evaluate_receipts(root, identities)
            self.assertEqual((result["decision"], result["reason"]), ("eligible", "none"))

            (root / "admission.tsv").write_text(admission.replace(IMAGE_ID, "c" * 64), encoding="utf-8")
            stale = evaluate_receipts(root, identities)
            self.assertEqual((stale["decision"], stale["reason"]), ("invalid", "scene-evidence-stale"))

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
                    self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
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

    def _screen_child(self, directory: Path):
        class FinishedChild:
            pid = 4101

            def poll(self):
                return 0

        stdout = directory / "stdout.log"
        stderr = directory / "stderr.log"
        stdout.write_text("superfriendo:video run=1 mode=real width=256 height=224 stride=512 format=1 field=0 region=0 time=100 bytes=114688\n", encoding="utf-8")
        stderr.write_text("", encoding="utf-8")
        stdout.chmod(0o600)
        stderr.chmod(0o600)
        child = FinishedChild()
        child._phase21_log_paths = (stdout, stderr)
        return child

    def _screen_route(self) -> dict[str, object]:
        return {
            "owner_pid": 4100,
            "owner_start": "owner-start",
            "owner_config": "/synthetic/owner.cfg",
            "owner_window": "owner-window",
            "task_executable": os.path.realpath("/synthetic/RetroArch"),
            "task_config": "/synthetic/task.cfg",
        }

    def _screen_inventory(self, windows: list[dict[str, object]]) -> dict[str, object]:
        return {
            "complete": True,
            "processes": [
                {
                    "pid": 4100,
                    "start": "owner-start",
                    "executable": os.path.realpath("/synthetic/RetroArch"),
                    "parent_pid": 1,
                    "config": "/synthetic/owner.cfg",
                },
                {
                    "pid": 4101,
                    "start": "task-start",
                    "parent_pid": os.getpid(),
                    "executable": os.path.realpath("/synthetic/RetroArch"),
                    "config": "/synthetic/task.cfg",
                },
            ],
            "windows": windows,
        }

    def _screen_export_payload(self) -> bytes:
        """A 256x224 little-endian RGB565 payload that classifies game-authored.

        Sixteen hand-derived values (the backdrop plus fifteen authored bands)
        repeat to fill 114,688 bytes, so the distinct-count floor is met.
        """
        width = owner_module.SCREEN_FRAME_EXPORT_WIDTH
        height = owner_module.SCREEN_FRAME_EXPORT_HEIGHT
        values = (
            0x5525, 0x2188, 0xFFE0, 0xF81F, 0x4438, 0x552C, 0x5531, 0x5528,
            0x5526, 0x5527, 0x5529, 0x552A, 0x552B, 0x552D, 0x552E, 0x552F,
        )
        repeats = (width * height) // len(values)
        return b"".join(value.to_bytes(2, "little") for value in values) * repeats

    def _screen_export_header(self, **overrides: object) -> bytes:
        fields = {
            "magic": owner_module.SCREEN_FRAME_EXPORT_MAGIC,
            "version": owner_module.SCREEN_FRAME_EXPORT_VERSION,
            "width": owner_module.SCREEN_FRAME_EXPORT_WIDTH,
            "height": owner_module.SCREEN_FRAME_EXPORT_HEIGHT,
            "stride": owner_module.SCREEN_FRAME_EXPORT_STRIDE,
            "format": owner_module.SCREEN_FRAME_EXPORT_FORMAT,
            "backdrop": 0x4438,
        }
        fields.update(overrides)
        return struct.pack(
            "<8s6I",
            fields["magic"],
            fields["version"],
            fields["width"],
            fields["height"],
            fields["stride"],
            fields["format"],
            fields["backdrop"],
        )

    def _write_screen_export(
        self,
        root: Path,
        *,
        payload: bytes | None = None,
        header: bytes | None = None,
        mode: int = 0o600,
    ) -> Path:
        output = Path(root) / "output"
        output.mkdir(mode=0o700, parents=True, exist_ok=True)
        path = output / "screen-frame.rgb565"
        if header is None:
            header = self._screen_export_header()
        if payload is None:
            payload = self._screen_export_payload()
        path.write_bytes(header + payload)
        path.chmod(mode)
        return path

    def test_first_screen_predicate_rejects_vacuous_frames_and_accepts_model_frame(self) -> None:
        width, height = 4, 2
        backdrop = 0x0421
        forced_blank = (0).to_bytes(2, "little") * (width * height)
        all_backdrop = backdrop.to_bytes(2, "little") * (width * height)
        flat = (0x001F).to_bytes(2, "little") * (width * height)
        model = b"".join(
            value.to_bytes(2, "little")
            for value in (0x001F, 0x03E0, 0x7C00, 0x7FFF, 0x1234, 0x5678, 0x0F0F, 0x0FF0)
        )
        common = dict(
            width=width,
            height=height,
            pixel_format="rgb565",
            backdrop=backdrop,
            forced_blank=forced_blank,
        )
        self.assertEqual(owner_module.classify_first_screen(frame=forced_blank, **common), "blank")
        self.assertEqual(owner_module.classify_first_screen(frame=all_backdrop, **common), "backdrop")
        self.assertEqual(owner_module.classify_first_screen(frame=b"", **common), "not-established")
        self.assertEqual(owner_module.classify_first_screen(frame=model[:-1], **common), "not-established")
        self.assertEqual(owner_module.classify_first_screen(frame=flat, **common), "blank")
        self.assertEqual(owner_module.classify_first_screen(frame=model, **common), "game-authored")
        # A success-shaped record built from a blank classification cannot observe
        # a screen, so the success gate refuses it.
        controls = {name: "passed" for name in (
            "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
        )}
        signals = {name: "not-observed" for name in transaction_module.SIGNALS}
        signals["visible_screen"] = "observed"
        record = owner_module.build_observation_record(
            stage="run",
            status="eligible",
            reason="none",
            controls=controls,
            admission_status="admitted",
            admission_reason="none",
            scene_status="eligible",
            scene_reason="none",
            areas={area: "supported" for area in AREAS},
            effects={"install": 1, "launch": 1, "shutdown": 1, "restore": 0},
            attempt_state="consumed",
            attempt_count=1,
            signals=signals,
            screen_classification="blank",
        )
        self.assertEqual(record["signals"]["visible_screen"], "not-observed")
        self.assertEqual(record["perceptual"], {"owner_confirmed": False, "screen_kind": "blank"})
        self.assertFalse(transaction_module.validate_observation_record_v2(record))

    def test_boot_frame_classifies_game_authored_with_boundaries(self) -> None:
        # The boot envelope is 256x224 little-endian RGB565: 256*224*2 = 114688 bytes.
        width, height = 256, 224
        frame_bytes = width * height * 2
        self.assertEqual(frame_bytes, 114688)
        self.assertEqual(owner_module.FIRST_SCREEN_MIN_DISTINCT_PIXELS, 8)
        # Backdrop raw shadow $7E:1F4A = 0x6208 -> RGB565 0x4438:
        # r5 = (0x6208 >> 0) & 31 = 8; g6 = (0x6208 >> 5) & 63 = 33; b5 = (0x6208 >> 10) & 31 = 24;
        # word = (8 << 11) | (33 << 5) | 24 = 0x4438.
        backdrop = 0x4438
        forced_blank = b"\x00" * frame_bytes
        # Hand-derived RGB565 values from the authored 15-bit scene, word = (r5 << 11) | (g6 << 5) | b5:
        # 0x5525 BG1 (raw 0x168a), 0x2188 BG2 (raw 0x20c4), 0xFFE0 BG3 (raw 0x03ff),
        # 0xF81F OBJ (raw 0x7c1f), 0x4438 backdrop (raw 0x6208), 0x552C gradient mid (raw 0x328a),
        # 0x5531 gradient end (raw 0x468a), 0x5528 and 0x5526 authored bands.
        hand_derived = (0x5525, 0x2188, 0xFFE0, 0xF81F, backdrop, 0x552C, 0x5531, 0x5528, 0x5526)
        # The base frame carries 16 distinct values: eight hand-derived non-backdrop values plus
        # seven more authored bands, and the backdrop.
        extra = (0x5527, 0x5529, 0x552A, 0x552B, 0x552D, 0x552E, 0x552F)
        model_values = hand_derived + extra
        self.assertEqual(len(model_values), 16)
        repeats = (width * height) // len(model_values)
        model = b"".join(value.to_bytes(2, "little") for value in model_values) * repeats
        self.assertEqual(len(model), frame_bytes)
        # Exactly eight distinct non-backdrop values plus the backdrop passes the floor; seven does not.
        eight = (0x5525, 0x2188, 0xFFE0, 0xF81F, 0x552C, 0x5531, 0x5528, 0x5526)
        threshold = bytearray(backdrop.to_bytes(2, "little") * (width * height))
        for index, value in enumerate(eight):
            threshold[index * 2 : index * 2 + 2] = value.to_bytes(2, "little")
        below = bytearray(backdrop.to_bytes(2, "little") * (width * height))
        for index, value in enumerate(eight[:7]):
            below[index * 2 : index * 2 + 2] = value.to_bytes(2, "little")
        all_backdrop = backdrop.to_bytes(2, "little") * (width * height)
        flat = (0x001F).to_bytes(2, "little") * (width * height)
        common = dict(
            width=width,
            height=height,
            pixel_format="rgb565",
            backdrop=backdrop,
            forced_blank=forced_blank,
        )
        with self.subTest(case="boot-envelope-16-distinct"):
            self.assertEqual(owner_module.classify_first_screen(frame=model, **common), "game-authored")
        with self.subTest(case="eight-distinct-passes-floor"):
            self.assertEqual(owner_module.classify_first_screen(frame=bytes(threshold), **common), "game-authored")
        with self.subTest(case="seven-distinct-is-blank"):
            self.assertEqual(owner_module.classify_first_screen(frame=bytes(below), **common), "blank")
        with self.subTest(case="all-backdrop"):
            self.assertEqual(owner_module.classify_first_screen(frame=all_backdrop, **common), "backdrop")
        with self.subTest(case="uniform-non-backdrop"):
            self.assertEqual(owner_module.classify_first_screen(frame=flat, **common), "blank")
        with self.subTest(case="forced-blank"):
            self.assertEqual(owner_module.classify_first_screen(frame=forced_blank, **common), "blank")
        with self.subTest(case="one-byte-short"):
            self.assertEqual(len(model[:-1]), 114687)
            self.assertEqual(owner_module.classify_first_screen(frame=model[:-1], **common), "not-established")

    def test_owner_window_decoy_never_yields_visible_screen(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-owner-window-decoy-") as directory:
            child = self._screen_child(Path(directory))
            inventory = self._screen_inventory([{"id": "owner-window", "pid": 4100}])
            with patch.object(owner_module, "child_identity", return_value=True), patch.object(
                owner_module, "inventory_host", return_value=inventory
            ), patch.object(owner_module, "confirm_visible_screen", return_value=True) as confirm:
                signals = owner_module.observe_attributed_child(
                    child,
                    executable="/synthetic/RetroArch",
                    helper="/synthetic/window-helper",
                    route_expected=self._screen_route(),
                    deadline_at=130.0,
                    clock=lambda: 100.0,
                )
            self.assertEqual(signals["visible_screen"], "not-observed")
            confirm.assert_not_called()

    def test_blank_or_backdrop_frame_cannot_reach_visible_screen(self) -> None:
        width, height = 4, 2
        backdrop = 0x0421
        forced_blank = (0).to_bytes(2, "little") * (width * height)
        model = b"".join(
            value.to_bytes(2, "little")
            for value in (0x001F, 0x03E0, 0x7C00, 0x7FFF, 0x1234, 0x5678, 0x0F0F, 0x0FF0)
        )
        frames = {
            "forced-blank": (forced_blank, False),
            "backdrop": (backdrop.to_bytes(2, "little") * (width * height), False),
            "model": (model, True),
        }
        for label, (frame, visible) in frames.items():
            with self.subTest(frame=label), tempfile.TemporaryDirectory(
                prefix="phase21-screen-frame-"
            ) as directory:
                child = self._screen_child(Path(directory))
                payload = {
                    "width": width,
                    "height": height,
                    "pixel_format": "rgb565",
                    "frame": frame,
                    "backdrop": backdrop,
                    "forced_blank": forced_blank,
                }
                inventory = self._screen_inventory(
                    [{"id": "owner-window", "pid": 4100}, {"id": "task-window", "pid": 4101}]
                )
                with patch.object(owner_module, "child_identity", return_value=True), patch.object(
                    owner_module, "inventory_host", return_value=inventory
                ), patch.object(owner_module, "confirm_visible_screen", return_value=True) as confirm:
                    signals = owner_module.observe_attributed_child(
                        child,
                        executable="/synthetic/RetroArch",
                        helper="/synthetic/window-helper",
                        route_expected=self._screen_route(),
                        deadline_at=130.0,
                        clock=lambda: 100.0,
                        screen_frame=payload,
                    )
                if visible:
                    self.assertEqual(signals["visible_screen"], "observed")
                    confirm.assert_called_once()
                else:
                    self.assertEqual(signals["visible_screen"], "not-observed")
                    confirm.assert_not_called()

    def test_read_screen_frame_accepts_a_valid_task_owned_export(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-export-valid-") as directory:
            root = Path(directory).resolve()
            path = self._write_screen_export(root)
            payload = owner_module._read_screen_frame(
                path, root=root, deadline_at=time.monotonic() + 5.0
            )
            self.assertIsNotNone(payload)
            assert payload is not None
            self.assertEqual(payload["width"], 256)
            self.assertEqual(payload["height"], 224)
            self.assertEqual(payload["pixel_format"], "rgb565")
            self.assertEqual(len(payload["frame"]), 114688)
            self.assertEqual(payload["backdrop"], 0x4438)
            self.assertIsNone(payload["forced_blank"])
            self.assertEqual(owner_module.classify_first_screen(**payload), "game-authored")

    def test_read_screen_frame_rejects_size_and_header_defects(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-export-defects-") as directory:
            root = Path(directory).resolve()
            deadline = time.monotonic() + 5.0
            missing = root / "output" / "missing.rgb565"
            self.assertIsNone(
                owner_module._read_screen_frame(missing, root=root, deadline_at=deadline)
            )
            base_payload = self._screen_export_payload()
            self.assertEqual(len(base_payload), 114688)
            cases = {
                "one-byte-short": (self._screen_export_header(), base_payload[:-1]),
                "one-byte-long": (self._screen_export_header(), base_payload + b"\x00"),
                "bad-magic": (self._screen_export_header(magic=b"BADMAGIC"), base_payload),
                "version-2": (self._screen_export_header(version=2), base_payload),
                "width-255": (self._screen_export_header(width=255), base_payload),
                "height-225": (self._screen_export_header(height=225), base_payload),
                "stride-510": (self._screen_export_header(stride=510), base_payload),
                "format-2": (self._screen_export_header(format=2), base_payload),
            }
            for label, (header, payload) in cases.items():
                with self.subTest(case=label):
                    path = self._write_screen_export(root, header=header, payload=payload)
                    self.assertIsNone(
                        owner_module._read_screen_frame(path, root=root, deadline_at=deadline)
                    )

    def test_read_screen_frame_rejects_symlink_loose_mode_and_multi_link(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-export-custody-") as directory:
            root = Path(directory).resolve()
            deadline = time.monotonic() + 5.0
            valid = self._write_screen_export(root)
            valid.chmod(0o644)
            self.assertIsNone(
                owner_module._read_screen_frame(valid, root=root, deadline_at=deadline)
            )
            valid.chmod(0o600)
            hardlink = valid.with_name("screen-frame.hardlink")
            os.link(valid, hardlink)
            try:
                self.assertIsNone(
                    owner_module._read_screen_frame(valid, root=root, deadline_at=deadline)
                )
            finally:
                os.unlink(hardlink)
            symlink = root / "output" / "screen-frame-symlink.rgb565"
            os.symlink(valid, symlink)
            self.assertIsNone(
                owner_module._read_screen_frame(symlink, root=root, deadline_at=deadline)
            )

    def test_read_screen_frame_rejects_paths_outside_the_task_root(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-export-root-") as directory:
            root = Path(directory).resolve() / "task"
            root.mkdir(mode=0o700)
            deadline = time.monotonic() + 5.0
            with tempfile.TemporaryDirectory(prefix="phase21-export-outside-") as outside:
                outside_path = self._write_screen_export(Path(outside).resolve())
                self.assertIsNone(
                    owner_module._read_screen_frame(outside_path, root=root, deadline_at=deadline)
                )
            # A valid export inside the repository is still outside the task root.
            # The context manager owns removal; never write directly under REPO_ROOT.
            with tempfile.TemporaryDirectory(
                dir=owner_module.REPO_ROOT, prefix="phase21-export-repo-"
            ) as repo_dir:
                repo_path = self._write_screen_export(Path(repo_dir).resolve())
                self.assertIsNone(
                    owner_module._read_screen_frame(repo_path, root=root, deadline_at=deadline)
                )

    def test_read_screen_frame_rejects_a_non_owned_export(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-export-owner-") as directory:
            root = Path(directory).resolve()
            path = self._write_screen_export(root)
            with patch.object(owner_module.os, "getuid", return_value=os.getuid() + 1):
                self.assertIsNone(
                    owner_module._read_screen_frame(
                        path, root=root, deadline_at=time.monotonic() + 5.0
                    )
                )

    def test_spawn_direct_child_passes_the_export_only_through_the_child_environment(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-child-env-") as directory:
            base = Path(directory).resolve()
            explicit_root = base / "explicit"
            explicit_root.mkdir(mode=0o700)
            default_root = base / "default"
            default_root.mkdir(mode=0o700)
            export = explicit_root / "output" / "screen-frame.rgb565"
            program = (
                "import os; "
                "print(os.environ.get('SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565', '<unset>'))"
            )
            child = owner_module.spawn_direct_child(
                [sys.executable, "-c", program],
                explicit_root,
                extra_env={owner_module.SCREEN_FRAME_EXPORT_ENV: str(export)},
            )
            try:
                owner_module.observe_child(child, deadline=3)
                stdout, _stderr = child._phase21_log_paths
                self.assertIn(str(export), stdout.read_text(encoding="utf-8"))
            finally:
                if child.poll() is None:
                    child.kill()
                    child.wait(timeout=2)
                owner_module.stop_owned_child(child, executable=sys.executable)
            self.assertNotIn(owner_module.SCREEN_FRAME_EXPORT_ENV, os.environ)
            default_child = owner_module.spawn_direct_child(
                [sys.executable, "-c", program], default_root
            )
            try:
                owner_module.observe_child(default_child, deadline=3)
                default_stdout, _default_stderr = default_child._phase21_log_paths
                self.assertIn("<unset>", default_stdout.read_text(encoding="utf-8"))
            finally:
                if default_child.poll() is None:
                    default_child.kill()
                    default_child.wait(timeout=2)
                owner_module.stop_owned_child(default_child, executable=sys.executable)

    def test_valid_export_reaches_observed_with_one_confirmation(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-export-observe-") as directory:
            root = Path(directory).resolve()
            export = self._write_screen_export(root)
            inventory = self._screen_inventory(
                [{"id": "owner-window", "pid": 4100}, {"id": "task-window", "pid": 4101}]
            )
            child = self._screen_child(root)
            with patch.object(owner_module, "child_identity", return_value=True), patch.object(
                owner_module, "inventory_host", return_value=inventory
            ), patch.object(owner_module, "confirm_visible_screen", return_value=True) as confirm:
                signals = owner_module.observe_attributed_child(
                    child,
                    executable="/synthetic/RetroArch",
                    helper="/synthetic/window-helper",
                    route_expected=self._screen_route(),
                    deadline_at=130.0,
                    clock=lambda: 100.0,
                    screen_frame=lambda: owner_module._read_screen_frame(
                        export, root=root, deadline_at=time.monotonic() + 5.0
                    ),
                )
            self.assertEqual(signals["visible_screen"], "observed")
            confirm.assert_called_once()

    def test_missing_or_defective_export_stays_not_observed_without_prompt(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-export-failclosed-") as directory:
            root = Path(directory).resolve()
            malformed = self._write_screen_export(
                root, header=self._screen_export_header(width=255)
            )
            inventory = self._screen_inventory(
                [{"id": "owner-window", "pid": 4100}, {"id": "task-window", "pid": 4101}]
            )
            providers = {
                "missing": lambda: None,
                "malformed-mapping": lambda: {
                    "width": 256,
                    "height": 224,
                    "pixel_format": "bgr565",
                    "frame": self._screen_export_payload(),
                    "backdrop": 0x4438,
                    "forced_blank": None,
                },
                "short-payload": lambda: {
                    "width": 256,
                    "height": 224,
                    "pixel_format": "rgb565",
                    "frame": b"",
                    "backdrop": 0x4438,
                    "forced_blank": None,
                },
                "reader-defect": lambda: owner_module._read_screen_frame(
                    malformed, root=root, deadline_at=time.monotonic() + 5.0
                ),
            }
            for label, provider in providers.items():
                with self.subTest(case=label), patch.object(
                    owner_module, "child_identity", return_value=True
                ), patch.object(
                    owner_module, "inventory_host", return_value=inventory
                ), patch.object(
                    owner_module, "confirm_visible_screen", return_value=True
                ) as confirm:
                    child = self._screen_child(root)
                    signals = owner_module.observe_attributed_child(
                        child,
                        executable="/synthetic/RetroArch",
                        helper="/synthetic/window-helper",
                        route_expected=self._screen_route(),
                        deadline_at=130.0,
                        clock=lambda: 100.0,
                        screen_frame=provider,
                    )
                self.assertEqual(signals["visible_screen"], "not-observed")
                confirm.assert_not_called()

    def test_v2_observation_record_carries_no_frame_bytes(self) -> None:
        controls = {
            name: "passed"
            for name in (
                "transaction",
                "sram_preflight",
                "sram_case",
                "candidate_prepare",
                "libretro_contract",
            )
        }
        signals = {name: "not-observed" for name in transaction_module.SIGNALS}
        signals["visible_screen"] = "observed"
        signals["video"] = "observed"
        signals["guest_progress"] = "observed"
        record = owner_module.build_observation_record(
            stage="run",
            status="eligible",
            reason="none",
            controls=controls,
            admission_status="admitted",
            admission_reason="none",
            scene_status="eligible",
            scene_reason="none",
            areas={area: "supported" for area in AREAS},
            effects={"install": 1, "launch": 1, "shutdown": 1, "restore": 0},
            attempt_state="consumed",
            attempt_count=1,
            signals=signals,
            screen_classification="game-authored",
        )
        self.assertTrue(transaction_module.validate_observation_record_v2(record))
        self.assertEqual(set(record), transaction_module._OBSERVATION_KEYS_V2)
        self.assertEqual(
            record["perceptual"],
            {"owner_confirmed": True, "screen_kind": "game-authored"},
        )
        for extra in ("frame", "frame_sha256"):
            with self.subTest(extra=extra):
                mutated = dict(record)
                mutated[extra] = b"\x00" * 8 if extra == "frame" else "0" * 64
                self.assertFalse(
                    transaction_module.validate_observation_record_v2(mutated)
                )

    def test_production_source_uses_the_export_callable_and_not_the_former_provider(
        self,
    ) -> None:
        source = inspect.getsource(owner_module)
        self.assertIn("screen_frame=lambda: _read_screen_frame(export", source)
        self.assertNotIn('screen_frame=inputs.get("screen_frame")', source)
        self.assertNotIn("os.environ[", source)
        self.assertNotIn("os.environ.update(", source)

    def test_neutral_input_keeps_input_and_guest_response_not_established(self) -> None:
        neutral = "\n".join(
            [
                "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1",
                "superfriendo:progress run=1 ticks=100 delta=100 reported=100 frames=1 frame-delta=1 requested=100 events=0",
                "superfriendo:input at=0 mask=0x0000",
                "superfriendo:video run=1 mode=real width=256 height=224 stride=512 format=1 field=0 region=0 time=100 bytes=114688",
                "superfriendo:audio run=1 format=1 channels=2 rate=32000 samples=4 bytes=16 offered=4 accepted=4",
            ]
        )
        signals = owner_module.parse_adapter_observations(neutral)
        self.assertEqual(signals["input"], "not-established")
        self.assertEqual(signals["guest_response"], "not-established")
        self.assertEqual(signals["visible_screen"], "not-observed")
        unchanged = neutral + "\nsuperfriendo:input at=100 mask=0x0000"
        self.assertEqual(owner_module.parse_adapter_observations(unchanged)["input"], "not-established")


def identity(path: Path) -> dict[str, object]:
    data = path.read_bytes()
    return {"size": len(data), "sha256": sha256(data)}


def game_authored_screen_frame() -> dict[str, object]:
    """A synthetic non-vacuous rgb565 model frame that classifies game-authored."""
    width, height = 4, 2
    backdrop = 0x0421
    forced_blank = (0).to_bytes(2, "little") * (width * height)
    model = b"".join(
        value.to_bytes(2, "little")
        for value in (0x001F, 0x03E0, 0x7C00, 0x7FFF, 0x1234, 0x5678, 0x0F0F, 0x0FF0)
    )
    return {
        "width": width,
        "height": height,
        "pixel_format": "rgb565",
        "frame": model,
        "backdrop": backdrop,
        "forced_blank": forced_blank,
    }


def make_transaction(
    root: Path,
    *,
    unknown_area: str | None = None,
    dispositions: dict[str, str] | None = None,
    boundary_overrides: dict[str, object] | None = None,
):
    identities = make_receipts(root, unknown_area=unknown_area, dispositions=dispositions)
    return make_transaction_from_root(root, identities, boundary_overrides=boundary_overrides)


def make_transaction_from_root(
    root: Path,
    identities: dict[str, object],
    *,
    boundary_overrides: dict[str, object] | None = None,
):
    snapshot = root / "image.snapshot"
    snapshot.write_bytes(b"synthetic image snapshot\n")
    candidate = root / "candidate.module"
    candidate.write_bytes(b"synthetic tested module bytes\n")
    destination = root / "installed.module"
    destination.write_bytes(b"original synthetic module bytes\n")
    destination = destination.resolve(strict=True)
    config = root / "task.cfg"
    config.write_text("synthetic task config\n", encoding="utf-8")
    executable = root / "frontend.bin"
    executable.write_bytes(b"synthetic executable identity\n")
    executable.chmod(0o700)
    route_expected = {
        "task_executable": str(executable.resolve()),
        "task_config": str(config.resolve()),
        "owner_pid": 4100,
        "owner_start": "owner-start-1",
        "owner_config": "/synthetic/owner/config",
        "owner_window": "owner-window-1",
    }
    full_route_expected = {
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
        "executable": str(executable.resolve()),
        "parent_pid": 1,
        "config": "/synthetic/owner/config",
    }
    inventory = {
        "complete": True,
        "processes": [process_owner],
        "windows": [{"id": "owner-window-1", "pid": 4100}],
    }
    task_inventory = {
        "complete": True,
        "processes": [process_task, process_owner],
        "windows": [{"id": "task-window-1", "pid": 4101}, {"id": "owner-window-1", "pid": 4100}],
    }
    inputs = {
        "identities": identities,
        "candidate": str(candidate),
        "candidate_identity": identity(candidate),
        "destination": str(destination),
        "destination_identity": identity(destination),
        "destination_parent_identity": transaction_module.trusted_directory_identity(destination.parent),
        "image_snapshot": str(snapshot),
        "image_snapshot_identity": identity(snapshot),
        "task_config": str(config),
        "task_config_identity": identity(config),
        "executable": str(executable.resolve()),
        "executable_identity": identity(executable),
        "route_expected": route_expected,
    }
    effects = {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0}

    def replace(stage: str, target: str) -> None:
        effects["install"] += 1
        os.replace(stage, target)

    def restore(stage: str, target: str) -> None:
        effects["restore"] += 1
        os.replace(stage, target)

    def spawn():
        effects["spawn"] += 1
        process = subprocess.Popen(
            [sys.executable, "-B", "-c", "import time; time.sleep(30)"],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            close_fds=True,
        )
        return {
            "pid": process.pid,
            "start": "child-start-1",
            "parent_pid": os.getpid(),
            "module": str(destination.resolve()),
            "process": process,
        }

    def observe(child):
        return {
            "callback_readiness": "observed",
            "guest_progress": "observed",
            "title_progress": "observed",
            "input": "not-observed",
            "guest_response": "not-established",
            "video": "observed",
            "visible_screen": "observed",
            "audio_samples": "observed",
            "audible_output": "not-observed",
        }

    def shutdown(child):
        effects["shutdown"] += 1
        process = child["process"]
        if process.poll() is None:
            process.terminate()
        try:
            process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=2)
        return process.poll() is not None

    def task_route(_child) -> bool:
        return effects["spawn"] == 1 and validate_route(task_inventory, full_route_expected)["eligible"]

    def installed_module(child) -> bool:
        return (
            child.get("module") == str(destination.resolve())
            and identity(destination) == inputs["candidate_identity"]
        )

    boundaries = {
        "inventory": lambda: inventory,
        "task_inventory": task_inventory,
        "task_route": task_route,
        "installed_module": installed_module,
        "replace": replace,
        "restore": restore,
        "spawn": spawn,
        "observe": observe,
        "shutdown": shutdown,
        "child_reaped": lambda child: isinstance(child, dict)
        and isinstance(child.get("process"), subprocess.Popen)
        and child["process"].poll() is not None,
        "child_identity": lambda child: isinstance(child, dict)
        and isinstance(child.get("process"), subprocess.Popen)
        and child.get("pid") == child["process"].pid
        and child.get("start") == "child-start-1"
        and child.get("parent_pid") == os.getpid()
        and child["process"].poll() is None,
    }
    if boundary_overrides:
        boundaries.update(boundary_overrides)
    return inputs, boundaries, effects, destination, candidate


class AssessmentTests(unittest.TestCase):
    """Six-area dispositions, all-six eligibility and the evidence-only boundary."""

    def test_all_six_supported_or_not_needed_is_eligible(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase26-assess-eligible-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root, dispositions={"apu": "not-needed", "sram": "not-needed"})
            result = evaluate_receipts(root, identities)
            self.assertEqual(
                (result["decision"], result["reason"], result["exit_code"]), ("eligible", "none", 0)
            )
            self.assertEqual(set(result["areas"]), set(AREAS))
            self.assertEqual(result["areas"]["apu"], "not-needed")

    def test_each_ineligible_disposition_is_fixed_with_zero_effects(self) -> None:
        expected = {
            "unsupported": ("refused", "unsupported-feature"),
            "unknown": ("unknown", "unknown-demand"),
            "blocked": ("blocked", "analysis-blocked"),
            "not-assessed": ("invalid", "scene-receipt-invalid"),
        }
        for disposition, (status, reason) in expected.items():
            with self.subTest(disposition=disposition), tempfile.TemporaryDirectory(
                prefix="phase26-assess-negative-"
            ) as directory:
                root = Path(directory) / "task"
                identities = make_receipts(root, dispositions={"ppu": disposition})
                result = evaluate_receipts(root, identities)
                self.assertEqual((result["decision"], result["reason"]), (status, reason))
                inputs, boundaries, _declared, destination, _candidate = make_transaction_from_root(
                    root, identities
                )
                original = destination.read_bytes()
                transaction = run_transaction(root, inputs, boundaries)
                self.assertEqual((transaction["status"], transaction["reason"]), (status, reason))
                self.assertEqual(transaction["install_calls"], 0)
                self.assertEqual(transaction["spawn_calls"], 0)
                self.assertEqual(transaction["restore_calls"], 0)
                self.assertEqual(transaction["shutdown_calls"], 0)
                self.assertEqual(destination.read_bytes(), original)

    def test_unbound_area_and_wrong_support_role_are_invalid(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase26-assess-unbound-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root)
            lines = [
                "cpu-bus\tsupported\t\t" if line.startswith("cpu-bus\t") else line
                for line in (root / "scene.tsv").read_text(encoding="utf-8").splitlines()
            ]
            (root / "scene.tsv").write_text("\n".join(lines) + "\n", encoding="utf-8")
            self.assertEqual(evaluate_receipts(root, identities)["reason"], "scene-receipt-invalid")
        with tempfile.TemporaryDirectory(prefix="phase26-assess-role-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root, dispositions={"apu": "not-needed"})
            manifest_path = root / "evidence.json"
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
            for entry in manifest["evidence"]:
                if entry["id"] == "model-apu":
                    entry["role"] = "model"
            manifest_path.write_text(json.dumps(manifest, sort_keys=True), encoding="utf-8")
            self.assertEqual(evaluate_receipts(root, identities)["reason"], "scene-receipt-invalid")

    def test_assessment_reads_evidence_without_executing_or_replaying_the_image(self) -> None:
        # The assessment reads tracked evidence through git and (in production)
        # the bounded `phase21-admission.sh --probe`. It never executes,
        # disassembles or replays the owner image, and never enters the shared
        # transaction or spawns a child. Only git reads are permitted here.
        with tempfile.TemporaryDirectory(prefix="phase26-assess-spy-") as directory:
            scratch = Path(directory) / "scratch"
            scratch.mkdir(mode=0o700)
            model_root = Path(directory) / "model"
            source = model_root / "synthetic/model.md"
            source.parent.mkdir(parents=True)
            source_bytes = b"synthetic model evidence\nsecond line\n"
            source.write_bytes(source_bytes)
            source_identity = hashlib.sha256(source_bytes).hexdigest()
            image_identity = "a" * 64
            image_revision = "image-rev-1"
            model_revision = "model@" + "c" * 40
            evidence = []
            scene = []
            for area in AREAS:
                demand_id, model_id = f"demand-{area}", f"model-{area}"
                demand_finding = f"synthetic image demand for {area}"
                model_finding = f"synthetic model support for {area}"
                evidence.extend(
                    [
                        {
                            "id": demand_id, "area": area, "role": "demand",
                            "revision": image_revision, "source_kind": "image",
                            "locator": "image@10-20", "start": 16, "end": 32,
                            "source_identity": image_identity, "finding": demand_finding,
                        },
                        {
                            "id": model_id, "area": area, "role": "model",
                            "revision": model_revision, "source_kind": "repository",
                            "locator": "model@synthetic/model.md:1-2", "start": 1, "end": 2,
                            "source_identity": source_identity,
                            "source_path": "synthetic/model.md", "finding": model_finding,
                        },
                    ]
                )
                scene.append(
                    {
                        "area": area, "disposition": "supported",
                        "demand": f"{demand_id} | {demand_finding}",
                        "support": f"{model_id} | {model_finding}",
                    }
                )
            manifest = {"evidence": evidence, "scene": scene}
            identities = {
                "profile": "s0-ntsc-lorom-sram",
                "image_revision": image_revision,
                "image_identity": image_identity,
                "image_size": 32768,
                "model_revision": model_revision,
                "source_identities": {},
                "checkout_marker": owner_module.OWNER_MARKER,
            }
            calls: list[list[str]] = []

            def reading_run(argv, **_kwargs):
                calls.append(list(argv))
                if argv[:2] == ["git", "ls-files"]:
                    return SimpleNamespace(returncode=0, stdout=b"synthetic/model.md\n")
                if argv[:2] == ["git", "show"]:
                    return SimpleNamespace(returncode=0, stdout=source_bytes)
                raise AssertionError(f"assessment executed an unexpected process: {argv!r}")

            with (
                patch.object(owner_module, "REPO_ROOT", model_root),
                patch.object(owner_module.subprocess, "run", side_effect=reading_run),
                patch.object(
                    owner_module, "run_shared_transaction", side_effect=AssertionError("transaction reached")
                ),
                patch.object(
                    owner_module, "spawn_direct_child", side_effect=AssertionError("spawn reached")
                ),
            ):
                updated = owner_module._request_scene_receipts(scratch, manifest, identities)
                (scratch / "admission.tsv").write_text(
                    "profile\ts0-ntsc-lorom-sram\nsram-bytes\t8192\nbus-records\t0\n"
                    "dma-bytes\t0\ndecision\tadmitted\n",
                    encoding="utf-8",
                )
                result = evaluate_receipts(scratch, updated)
            self.assertEqual((result["decision"], result["reason"]), ("eligible", "none"))
            self.assertTrue(calls)
            for argv in calls:
                joined = " ".join(argv)
                self.assertEqual(argv[0], "git")
                self.assertNotIn("advance", joined)
                self.assertNotIn("replay", joined)
                self.assertNotIn("retroarch", joined.lower())


class TransactionTracerTests(unittest.TestCase):
    def test_eligible_fixture_replaces_once_and_observes_one_owned_child(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-transaction-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, candidate = make_transaction(root)
            self.assertEqual([row["pid"] for row in boundaries["inventory"]()["processes"]], [4100])
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual(result["status"], "eligible")
            self.assertEqual(result["install_calls"], 1)
            self.assertEqual(result["spawn_calls"], 1)
            self.assertEqual(result["shutdown_calls"], 1)
            self.assertEqual(effects, {"install": 1, "spawn": 1, "shutdown": 1, "restore": 0})
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertEqual(result["signals"]["visible_screen"], "observed")

    def test_owner_config_change_between_guards_blocks_install_before_spawn(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-owner-config-guard-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            bundle = root / "SyntheticRetroArch.app"
            core_directory = bundle / "Contents" / "Resources" / "cores"
            core_directory.mkdir(parents=True)
            unapproved = root / "unapproved-cores"
            owner_config = root / "owner.cfg"
            owner_config.write_text(f'libretro_directory = "{core_directory.resolve()}"\n', encoding="utf-8")
            approved_core, owner_config_identity = owner_module._configured_core_directory(
                owner_config.resolve(), {"bundle_path": str(bundle.resolve())}
            )
            inputs.update(
                {
                    "owner_config_path": str(owner_config.resolve()),
                    "owner_config_identity": owner_config_identity,
                    "owner_core_directory": str(approved_core),
                }
            )

            def config_guard(config_path, expected_identity, expected_core):
                try:
                    current_core, current_identity = owner_module._configured_core_directory(
                        config_path, {"bundle_path": str(bundle.resolve())}
                    )
                except owner_module.PrivateInputError:
                    return False
                return current_identity == expected_identity and str(current_core) == expected_core

            def mutate_before_install():
                owner_config.write_text(f'libretro_directory = "{unapproved}"\n', encoding="utf-8")

            boundaries["owner_config_guard"] = config_guard
            boundaries["before_install"] = mutate_before_install
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)

            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.identity-changed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"]), (0, 0))
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertEqual(destination.read_bytes(), original)

    def test_installed_module_must_still_match_after_observation(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-installed-module-identity-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            checks = []

            def changed_after_observation(_child):
                checks.append(True)
                return len(checks) == 1

            boundaries["installed_module"] = changed_after_observation
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.identity-changed"))
            self.assertEqual(destination.read_bytes(), original)
            self.assertTrue(result["rollback_verified"])
            self.assertEqual(result["restore_calls"], 1)
            self.assertEqual(len(checks), 2)
            self.assertEqual(effects, {"install": 1, "spawn": 1, "shutdown": 1, "restore": 1})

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
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertEqual(destination.read_bytes(), original)


class TransactionRecoveryTests(unittest.TestCase):
    def assert_original_restored(self, root: Path, destination: Path, original: bytes, result) -> None:
        self.assertEqual(destination.read_bytes(), original)
        self.assertEqual(result["rollback_verified"], True)
        self.assertEqual(result["restore_calls"], 1)
        self.assertFalse((root / ".phase21-journal.json").exists())
        self.assertFalse((root / ".phase21-original-backup").exists())
        self.assertFalse((root / ".phase21-lease").exists())
        self.assertEqual(list(root.glob(".phase21-stage-*")), [])
        self.assertEqual(json.loads((root / ".phase21-attempt.json").read_text())["state"], "consumed")

    def test_restore_and_recovery_file_removal_are_directory_durable(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-durable-rollback-") as directory:
            parent = Path(directory).resolve(strict=True)
            root = parent / "task-root"
            root.mkdir(mode=0o700)
            destination = parent / "installed.module"
            original = b"synthetic original module"
            destination.write_bytes(original)
            destination.chmod(0o600)
            _path, _data, metadata = transaction_module._file_identity(destination)
            backup, journal = transaction_module._preserve_backup(root, destination, original, metadata)
            destination.write_bytes(b"synthetic failed candidate")
            sync_events = []
            real_fsync = os.fsync

            def record_sync(fd):
                sync_events.append(transaction_module.stat.S_ISDIR(os.fstat(fd).st_mode))
                return real_fsync(fd)

            with patch.object(transaction_module.os, "fsync", side_effect=record_sync):
                self.assertTrue(transaction_module._restore_backup(backup, journal, destination, {}))
            self.assertEqual(destination.read_bytes(), original)
            self.assertEqual(sync_events[-2:], [False, True], "restored file must be synced before its directory")

            cleanup_events = []

            def record_cleanup_sync(fd):
                cleanup_events.append(
                    (transaction_module.stat.S_ISDIR(os.fstat(fd).st_mode), backup.exists(), journal.exists())
                )
                return real_fsync(fd)

            with patch.object(transaction_module.os, "fsync", side_effect=record_cleanup_sync):
                self.assertTrue(
                    transaction_module._cleanup_journal(
                        backup,
                        journal,
                        destination,
                        terminal_state="restored-original",
                        expected_parent_identity=transaction_module.trusted_directory_identity(destination.parent),
                        expected_destination={"size": len(original), "sha256": sha256(original)},
                    )
                )
            self.assertEqual(
                [event for event in cleanup_events if event[0]],
                [(True, True, True), (True, False, True), (True, False, False)],
            )

    def test_journal_cleanup_resumes_after_every_durable_boundary(self) -> None:
        boundaries = (
            "after-terminal-persist",
            "after-backup-unlink",
            "after-backup-fsync",
            "after-journal-unlink",
            "after-journal-fsync",
        )
        for interrupted_at in boundaries:
            with self.subTest(boundary=interrupted_at), tempfile.TemporaryDirectory(
                prefix="phase21-cleanup-resume-"
            ) as directory:
                root = Path(directory) / "task"
                inputs, callbacks, effects, destination, candidate = make_transaction(root)
                fired = False

                def interrupt_cleanup(name):
                    nonlocal fired
                    if name == interrupted_at and not fired:
                        fired = True
                        raise KeyboardInterrupt

                callbacks["cleanup_boundary"] = interrupt_cleanup
                result = run_transaction(root, inputs, callbacks)
                self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
                self.assertTrue(fired)
                self.assertEqual(destination.read_bytes(), candidate.read_bytes())
                journal = root / ".phase21-journal.json"
                backup = root / ".phase21-original-backup"
                if interrupted_at in {"after-journal-unlink", "after-journal-fsync"}:
                    self.assertFalse(journal.exists())
                    self.assertFalse(backup.exists())
                else:
                    self.assertTrue(journal.exists())
                    if interrupted_at == "after-terminal-persist":
                        self.assertTrue(backup.exists())
                        self.assertEqual(
                            json.loads(journal.read_text(encoding="utf-8"))["terminal"]["state"],
                            "installed-candidate",
                        )
                    else:
                        self.assertFalse(backup.exists())
                        self.assertEqual(
                            json.loads(journal.read_text(encoding="utf-8"))["terminal"]["state"],
                            "installed-candidate",
                        )
                callbacks.pop("cleanup_boundary")
                recovery = run_transaction(root, inputs, callbacks)
                self.assertEqual((recovery["status"], recovery["reason"]), ("blocked", "runtime.attempt-consumed"))
                self.assertEqual(destination.read_bytes(), candidate.read_bytes())
                self.assertFalse(journal.exists())
                self.assertFalse(backup.exists())
                self.assertEqual((effects["install"], effects["spawn"]), (1, 1))

    def test_terminal_cleanup_preserves_journal_when_destination_changes(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-cleanup-destination-change-") as directory:
            root = Path(directory) / "task"
            inputs, callbacks, _effects, destination, candidate = make_transaction(root)
            interrupt_once = {"pending": True}

            def interrupt_after_backup_unlink(name):
                if name == "after-backup-unlink" and interrupt_once["pending"]:
                    interrupt_once["pending"] = False
                    raise KeyboardInterrupt

            callbacks["cleanup_boundary"] = interrupt_after_backup_unlink
            result = run_transaction(root, inputs, callbacks)
            self.assertEqual(result["status"], "rollback-blocked")
            journal = root / ".phase21-journal.json"
            backup = root / ".phase21-original-backup"
            self.assertTrue(journal.exists())
            self.assertFalse(backup.exists())
            destination.write_bytes(b"different synthetic destination")
            callbacks.pop("cleanup_boundary")
            recovery = run_transaction(root, inputs, callbacks)
            self.assertEqual((recovery["status"], recovery["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertTrue(journal.exists())
            self.assertFalse(backup.exists())
            self.assertEqual(destination.read_bytes(), b"different synthetic destination")

    def test_restore_applies_saved_group_before_replacing_destination(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-restore-group-") as directory:
            parent = Path(directory).resolve(strict=True)
            root = parent / "task-root"
            root.mkdir(mode=0o700)
            destination = parent / "installed.module"
            original = b"synthetic original with saved group"
            destination.write_bytes(original)
            destination.chmod(0o640)
            _path, _data, metadata = transaction_module._file_identity(destination)
            backup, journal = transaction_module._preserve_backup(root, destination, original, metadata)
            destination.write_bytes(b"synthetic candidate")
            events = []
            real_chown = os.fchown

            def record_chown(fd, uid, gid):
                events.append(("chown", uid, gid))
                return real_chown(fd, uid, gid)

            def restore(stage, target):
                stage_info = Path(stage).lstat()
                events.append(("replace", stage_info.st_uid, stage_info.st_gid, stage_info.st_mode & 0o777))
                os.replace(stage, target)

            with patch.object(transaction_module.os, "fchown", side_effect=record_chown):
                self.assertTrue(transaction_module._restore_backup(backup, journal, destination, {"restore": restore}))
            self.assertEqual(events[0], ("chown", metadata["uid"], metadata["gid"]))
            self.assertEqual(events[1][0], "replace")
            self.assertEqual(events[1][1:], (metadata["uid"], metadata["gid"], metadata["mode"]))
            self.assertEqual(destination.read_bytes(), original)

    def test_candidate_group_preflight_failure_keeps_destination_untouched(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-candidate-group-") as directory:
            root = Path(directory) / "task-root"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            before = destination.lstat()
            with patch.object(transaction_module.os, "fchown", side_effect=PermissionError("synthetic group denial")):
                result = run_transaction(root, inputs, boundaries)
            after = destination.lstat()
            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.install-failed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"]), (0, 0))
            self.assertEqual(effects["spawn"], 0)
            self.assertEqual(destination.read_bytes(), original)
            self.assertEqual(
                (after.st_uid, after.st_gid, after.st_mode, after.st_mtime_ns),
                (before.st_uid, before.st_gid, before.st_mode, before.st_mtime_ns),
            )
            self.assertFalse((root / ".phase21-journal.json").exists())
            self.assertFalse((root / ".phase21-original-backup").exists())

    def test_cancellation_after_backup_has_no_install_and_cleans_journal(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-cancel-backup-") as directory:
            root = Path(directory) / "task"

            def cancel():
                raise InterruptedError("synthetic cancellation after backup")

            inputs, boundaries, effects, destination, _candidate = make_transaction(
                root, boundary_overrides={"after_backup": cancel}
            )
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.cancelled"))
            self.assertEqual((result["install_calls"], result["spawn_calls"], result["restore_calls"]), (0, 0, 0))
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertEqual(destination.read_bytes(), original)
            self.assertFalse((root / ".phase21-journal.json").exists())
            self.assertFalse((root / ".phase21-original-backup").exists())

    def test_install_cancellation_rolls_back_exact_bytes_metadata_and_consumes_attempt(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-cancel-install-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            before = destination.stat()
            replace = boundaries["replace"]

            def replace_then_cancel(stage: str, target: str) -> None:
                replace(stage, target)
                raise InterruptedError("synthetic interrupted replacement")

            boundaries["replace"] = replace_then_cancel
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.cancelled"))
            self.assert_original_restored(root, destination, original, result)
            after = destination.stat()
            self.assertEqual((after.st_mode, after.st_uid, after.st_gid, after.st_mtime_ns),
                             (before.st_mode, before.st_uid, before.st_gid, before.st_mtime_ns))
            self.assertEqual(effects, {"install": 1, "spawn": 0, "shutdown": 0, "restore": 1})

    def test_startup_failure_child_failure_timeout_and_cancellation_restore(self) -> None:
        failures = (
            ("spawn", "runtime.spawn-failed", lambda _child: None, OSError("synthetic startup failure")),
            ("child", "runtime.observation-failed", lambda _child: (_ for _ in ()).throw(RuntimeError("child failed")), None),
            ("timeout", "runtime.timeout", lambda _child: (_ for _ in ()).throw(TimeoutError("bounded wait")), None),
            ("cancel-child", "runtime.cancelled", lambda _child: (_ for _ in ()).throw(InterruptedError("cancelled")), None),
        )
        for label, reason, observer, spawn_failure in failures:
            with self.subTest(failure=label), tempfile.TemporaryDirectory(prefix="phase21-failure-") as directory:
                root = Path(directory) / "task"
                overrides: dict[str, object] = {"observe": observer}
                if spawn_failure is not None:
                    def fail_spawn():
                        raise spawn_failure
                    overrides["spawn"] = fail_spawn
                inputs, boundaries, effects, destination, _candidate = make_transaction(
                    root, boundary_overrides=overrides
                )
                original = destination.read_bytes()
                result = run_transaction(root, inputs, boundaries)
                self.assertEqual((result["status"], result["reason"]), ("recovered", reason))
                self.assert_original_restored(root, destination, original, result)
                self.assertEqual(effects["install"], 1)
                self.assertEqual(effects["restore"], 1)
                if label != "spawn":
                    self.assertEqual(effects["shutdown"], 1)

    def test_keyboard_interrupt_after_install_restores_without_spawning(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-cancel-after-install-") as directory:
            root = Path(directory) / "task"

            def interrupt_install():
                raise KeyboardInterrupt

            inputs, boundaries, effects, destination, _candidate = make_transaction(
                root, boundary_overrides={"after_install": interrupt_install}
            )
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.cancelled"))
            self.assert_original_restored(root, destination, original, result)
            self.assertEqual(effects, {"install": 1, "spawn": 0, "shutdown": 0, "restore": 1})

    def test_keyboard_interrupt_during_observation_reaps_child_and_restores(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-cancel-observer-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(
                root, boundary_overrides={"observe": lambda _child: (_ for _ in ()).throw(KeyboardInterrupt())}
            )
            original = destination.read_bytes()
            spawned = []
            real_spawn = boundaries["spawn"]

            def capture_spawn():
                child = real_spawn()
                spawned.append(child)
                return child

            boundaries["spawn"] = capture_spawn
            try:
                result = run_transaction(root, inputs, boundaries)
                self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.cancelled"))
                self.assert_original_restored(root, destination, original, result)
                self.assertEqual(effects["shutdown"], 1)
                self.assertTrue(all(child["process"].poll() is not None for child in spawned))
            finally:
                for child in spawned:
                    process = child["process"]
                    if process.poll() is None:
                        process.kill()
                    process.wait(timeout=2)

    def test_keyboard_interrupt_with_failed_cleanup_or_restore_preserves_recovery(self) -> None:
        for failure in ("shutdown", "restore"):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory(prefix="phase21-cancel-blocked-") as directory:
                root = Path(directory) / "task"
                overrides: dict[str, object] = {
                    "observe": lambda _child: (_ for _ in ()).throw(KeyboardInterrupt())
                }
                if failure == "shutdown":
                    overrides["shutdown"] = lambda _child: False
                else:
                    def fail_restore(_stage, _destination):
                        raise KeyboardInterrupt
                    overrides["restore"] = fail_restore
                inputs, boundaries, _effects, destination, candidate = make_transaction(
                    root, boundary_overrides=overrides
                )
                original = destination.read_bytes()
                spawned = []
                real_spawn = boundaries["spawn"]

                def capture_spawn():
                    child = real_spawn()
                    spawned.append(child)
                    return child

                boundaries["spawn"] = capture_spawn
                try:
                    result = run_transaction(root, inputs, boundaries)
                    self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
                    self.assertFalse(result["rollback_verified"])
                    self.assertTrue((root / ".phase21-journal.json").is_file())
                    self.assertTrue((root / ".phase21-original-backup").is_file())
                    if failure == "shutdown":
                        self.assertEqual(destination.read_bytes(), candidate.read_bytes())
                        self.assertEqual(result["restore_calls"], 0)
                    else:
                        self.assertNotEqual(destination.read_bytes(), original)
                        self.assertEqual(result["restore_calls"], 1)
                finally:
                    for child in spawned:
                        process = child["process"]
                        if process.poll() is None:
                            process.kill()
                        process.wait(timeout=2)

    def test_registered_direct_child_is_reaped_before_restore_at_every_startup_boundary(self) -> None:
        boundaries_to_interrupt = (
            "registration-callback",
            "after-spawn-registration",
            "after-log-fd-registration",
            "after-log-path-registration",
            "before-starter-return",
        )
        for interrupted_at in boundaries_to_interrupt:
            with self.subTest(boundary=interrupted_at), tempfile.TemporaryDirectory(
                prefix="phase21-child-registration-"
            ) as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()
                events: list[str] = []
                children: list[subprocess.Popen[bytes]] = []

                def interrupt(boundary_name: str) -> None:
                    if boundary_name == interrupted_at:
                        raise KeyboardInterrupt

                def registered_starter(register_child):
                    effects["spawn"] += 1

                    def remember(child):
                        children.append(child)
                        if interrupted_at == "registration-callback":
                            raise KeyboardInterrupt
                        register_child(child)

                    return owner_module.spawn_direct_child(
                        [sys.executable, "-B", "-c", "import time; time.sleep(30)"],
                        root,
                        on_spawned=remember,
                        boundary=interrupt,
                    )

                def child_identity(child):
                    return isinstance(child, subprocess.Popen) and child.poll() is None

                def child_reaped(child):
                    reaped = isinstance(child, subprocess.Popen) and child.poll() is not None
                    if reaped and "child-reaped" not in events:
                        events.append("child-reaped")
                    return reaped

                def shutdown(child):
                    effects["shutdown"] += 1
                    if child.poll() is None:
                        child.terminate()
                    try:
                        child.wait(timeout=2)
                    except subprocess.TimeoutExpired:
                        child.kill()
                        child.wait(timeout=2)
                    return child.poll() is not None

                restore = boundaries["restore"]

                def record_restore(stage, target):
                    events.append("restore")
                    restore(stage, target)

                boundaries.update({
                    "spawn_registered": registered_starter,
                    "child_identity": child_identity,
                    "child_reaped": child_reaped,
                    "shutdown": shutdown,
                    "restore": record_restore,
                    "task_route": lambda _child: True,
                    "installed_module": lambda _child: True,
                })
                result = run_transaction(root, inputs, boundaries)

                self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.cancelled"))
                self.assert_original_restored(root, destination, original, result)
                self.assertEqual(effects["spawn"], 1)
                self.assertLess(events.index("child-reaped"), events.index("restore"))
                self.assertTrue(children)
                self.assertTrue(all(child.poll() is not None for child in children))

    def test_unconfirmed_registered_child_blocks_restore_and_preserves_recovery(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-child-not-reaped-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, _effects, destination, candidate = make_transaction(root)
            restore = boundaries["restore"]
            restore_calls = []

            def registered_starter(register_child):
                child = {"synthetic-direct-child": True}
                register_child(child)
                raise KeyboardInterrupt

            boundaries.update({
                "spawn_registered": registered_starter,
                "child_identity": lambda child: child == {"synthetic-direct-child": True},
                "child_reaped": lambda _child: False,
                "shutdown": lambda _child: False,
                "restore": lambda *args: (restore_calls.append(args), restore(*args)),
            })
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual(restore_calls, [])
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertTrue((root / ".phase21-journal.json").is_file())
            self.assertTrue((root / ".phase21-original-backup").is_file())

    def test_spawn_masks_sigint_until_the_child_handle_is_registered(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-sigint-mask-order-") as directory:
            root = Path(directory) / "task"
            root.mkdir(mode=0o700)
            events: list[str] = []
            real_popen = subprocess.Popen

            def signal_mask(how, mask):
                events.append("block" if how == signal.SIG_BLOCK else "unblock")
                return set()

            def popen(*args, **kwargs):
                events.append("popen")
                return real_popen(*args, **kwargs)

            def register(_child):
                events.append("registered")

            with patch.object(owner_module.signal, "pthread_sigmask", side_effect=signal_mask), patch.object(
                subprocess, "Popen", side_effect=popen
            ):
                child = owner_module.spawn_direct_child(
                    [sys.executable, "-B", "-c", "raise SystemExit(0)"],
                    root,
                    on_spawned=register,
                )
            self.assertEqual(events[:4], ["block", "popen", "registered", "unblock"])
            self.assertEqual(child.wait(timeout=2), 0)
            owner_module._close_child_outputs(child)

    def test_keyboard_interrupt_before_effects_returns_fixed_refusal(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-cancel-before-effect-") as directory:
            root = Path(directory) / "task"

            def interrupt_barrier():
                raise KeyboardInterrupt

            inputs, boundaries, effects, _destination, _candidate = make_transaction(
                root, boundary_overrides={"lease_barrier": interrupt_barrier}
            )
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.cancelled"))
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertFalse((root / ".phase21-original-backup").exists())

    def test_missing_first_screen_at_deadline_restores_exact_module_and_reaps_child(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-screen-deadline-") as directory:
            root = Path(directory) / "task"
            no_screen = {signal: "not-observed" for signal in transaction_module.SIGNALS}
            inputs, boundaries, effects, destination, _candidate = make_transaction(
                root, boundary_overrides={"observe": lambda _child: no_screen}
            )
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.deadline"))
            self.assert_original_restored(root, destination, original, result)
            self.assertEqual(effects["shutdown"], 1)

    def test_post_replace_path_loop_restores_once_or_preserves_recovery(self) -> None:
        for persistent in (False, True):
            with self.subTest(persistent=persistent), tempfile.TemporaryDirectory(prefix="phase21-post-replace-loop-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()
                real_resolve = Path.resolve
                loop_seen = False

                def injected_resolve(path, *args, **kwargs):
                    nonlocal loop_seen
                    if path == destination.parent and effects["install"]:
                        if persistent or not loop_seen:
                            loop_seen = True
                            raise RuntimeError("synthetic symlink loop after replacement")
                    return real_resolve(path, *args, **kwargs)

                with patch.object(transaction_module.Path, "resolve", injected_resolve):
                    result = run_transaction(root, inputs, boundaries)
                self.assertTrue(loop_seen)
                if persistent:
                    self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
                    self.assertFalse(result["rollback_verified"])
                    self.assertTrue((root / ".phase21-journal.json").is_file())
                    self.assertTrue((root / ".phase21-original-backup").is_file())
                else:
                    self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.identity-changed"))
                    self.assertTrue(result["rollback_verified"])
                    self.assertEqual(destination.read_bytes(), original)
                    self.assertFalse((root / ".phase21-journal.json").exists())
                    self.assertFalse((root / ".phase21-original-backup").exists())

    def test_assessment_preserves_recovery_material_after_unexpected_transaction_error(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-assess-recovery-") as directory:
            root = Path(directory) / "task"
            root.mkdir(mode=0o700)

            def fail_after_effect(_root):
                (root / ".phase21-journal.json").write_text("synthetic journal\n", encoding="utf-8")
                (root / ".phase21-journal.json").chmod(0o600)
                (root / ".phase21-original-backup").write_bytes(b"synthetic exact backup")
                (root / ".phase21-original-backup").chmod(0o600)
                raise RuntimeError("synthetic post-install path loop")

            with (
                patch.object(owner_module, "create_private_root", return_value=root),
                patch.object(owner_module, "acquire_task_lease", return_value="synthetic-lease"),
                patch.object(owner_module, "release_task_lease", return_value=True),
                patch.object(owner_module, "run_retained_controls", side_effect=fail_after_effect),
                patch.object(owner_module, "_safe_remove_root") as remove_root,
            ):
                record = owner_module._assess(None, stage="assess")

            self.assertEqual((record["status"], record["decision_reason"]), ("rollback-blocked", "runtime.rollback-incomplete"))
            self.assertEqual(record["effects"]["install"], 1)
            self.assertEqual(record["cleanup"], {"scratch_removed": False, "staging_removed": False, "child_reaped": False})
            self.assertTrue((root / ".phase21-journal.json").exists())
            self.assertTrue((root / ".phase21-original-backup").exists())
            remove_root.assert_not_called()

    def test_assessment_cleans_cmake_outputs_with_broad_default_modes(self) -> None:
        with tempfile.TemporaryDirectory(prefix="superfriendo-phase21-assess-modes-") as directory:
            temp_root = Path(directory)
            control_names: list[str] = []

            def synthetic_control(root: Path, name: str, _argv: list[str], *, timeout: float) -> tuple[str, int]:
                control_names.append(name)
                if name == "candidate-prepare":
                    for relative in (
                        "screen/build/CMakeFiles/4.4.3/CMakeSystem.cmake",
                        "candidate-retention/candidate/identity.tsv",
                    ):
                        output = root / relative
                        output.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
                        output.write_text("generated private control output\n", encoding="utf-8")
                        output.chmod(0o644)
                return "passed", 1

            with (
                patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                patch.object(owner_module, "_run_control", side_effect=synthetic_control),
            ):
                record = owner_module._assess(None, stage="assess")

            self.assertEqual(
                control_names,
                ["transaction-controls", "sram-preflight", "sram-case", "candidate-prepare", "libretro-contract"],
            )
            self.assertEqual((record["status"], record["decision_reason"]), ("blocked", "runtime.request-missing"))
            self.assertEqual(record["cleanup"], {"scratch_removed": True, "staging_removed": True, "child_reaped": True})
            self.assertEqual(list(temp_root.iterdir()), [], "assessment must remove its private CMake outputs")

    def test_assessment_reports_unresolved_startup_root_cleanup_as_rollback_blocked(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-assess-pending-cleanup-") as directory:
            temp_root = Path(directory)
            root_name = f"superfriendo-phase21-owner-{os.getpid()}-{('a' * 32)}"
            sidecar = temp_root / f".{root_name}.phase21-cleanup.json"
            sidecar.write_bytes(b"not a cleanup record")
            sidecar.chmod(0o600)
            retained_runner = unittest.mock.Mock()

            with (
                patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                patch.object(owner_module, "run_retained_controls", retained_runner),
            ):
                record = owner_module._assess(None, stage="assess")

            self.assertEqual(
                (record["status"], record["decision_reason"]),
                ("rollback-blocked", "runtime.rollback-incomplete"),
            )
            self.assertFalse(record["cleanup"]["scratch_removed"])
            self.assertFalse(record["cleanup"]["staging_removed"])
            self.assertEqual(sidecar.read_bytes(), b"not a cleanup record")
            self.assertEqual(
                [path.name for path in temp_root.iterdir()],
                [sidecar.name],
                "assessment must not register a new root or continue controls while prior cleanup is unresolved",
            )
            retained_runner.assert_not_called()

    def test_assessment_records_pre_effect_keyboard_interrupt_safely(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-assess-cancel-before-effect-") as directory:
            root = Path(directory) / "task"
            root.mkdir(mode=0o700)
            controls = {name: "passed" for name in (
                "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
            )}
            timings = {name: 1 for name in controls}
            with (
                patch.object(owner_module, "create_private_root", return_value=root),
                patch.object(owner_module, "acquire_task_lease", return_value="synthetic-lease"),
                patch.object(owner_module, "release_task_lease", return_value=True),
                patch.object(owner_module, "run_retained_controls", return_value=(controls, timings)),
                patch.object(owner_module, "write_snapshot", side_effect=KeyboardInterrupt),
                patch.object(owner_module, "_safe_remove_root", return_value=True) as remove_root,
            ):
                record = owner_module._assess({"synthetic": True}, stage="assess")

            self.assertEqual((record["status"], record["decision_reason"]), ("blocked", "runtime.cancelled"))
            self.assertEqual(record["effects"], {"install": 0, "launch": 0, "shutdown": 0, "restore": 0})
            self.assertNotIn(str(root), json.dumps(record))
            remove_root.assert_called_once_with(root, binding={"pending_cleanup_result": "not-checked"})

    def test_marker_open_failure_reports_accurate_pre_marker_cleanup(self) -> None:
        for fail_parent_fsync in (False, True):
            with self.subTest(parent_fsync_fails=fail_parent_fsync), tempfile.TemporaryDirectory(
                prefix="phase21-marker-open-failure-"
            ) as directory:
                temp_root = Path(directory).resolve(strict=True)
                real_open = os.open
                real_fsync = os.fsync

                def fail_marker_open(path, *args, **kwargs):
                    if path == "phase21-owner":
                        raise OSError(getattr(os, "EIO", 5), "synthetic marker-open failure")
                    return real_open(path, *args, **kwargs)

                def maybe_fail_fsync(fd: int) -> None:
                    if fail_parent_fsync:
                        raise OSError(getattr(os, "EIO", 5), "synthetic parent-fsync failure")
                    real_fsync(fd)

                retained = unittest.mock.Mock()
                patchers = [
                    patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                    patch.object(owner_module.os, "open", side_effect=fail_marker_open),
                    patch.object(owner_module, "run_retained_controls", retained),
                ]
                if fail_parent_fsync:
                    patchers.append(patch.object(owner_module.os, "fsync", side_effect=maybe_fail_fsync))
                with contextlib.ExitStack() as stack:
                    for patcher in patchers:
                        stack.enter_context(patcher)
                    record = owner_module._assess(None, stage="assess")

                if fail_parent_fsync:
                    self.assertEqual(
                        (record["status"], record["decision_reason"]),
                        ("rollback-blocked", "runtime.rollback-incomplete"),
                    )
                    self.assertFalse(record["cleanup"]["scratch_removed"])
                    self.assertFalse(record["cleanup"]["staging_removed"])
                else:
                    self.assertEqual(
                        (record["status"], record["decision_reason"]),
                        ("blocked", "runtime.root-invalid"),
                    )
                    self.assertTrue(record["cleanup"]["scratch_removed"])
                    self.assertTrue(record["cleanup"]["staging_removed"])
                self.assertEqual(list(temp_root.iterdir()), [], "the failed marker open must not leave a root")
                retained.assert_not_called()

    def test_interrupt_at_pre_marker_cleanup_boundary_preserves_accurate_result(self) -> None:
        cases = (
            (
                "after-pre-marker-root-removal",
                ("rollback-blocked", "runtime.rollback-incomplete"),
                False,
            ),
            (
                "after-pre-marker-cleanup-resolved",
                ("blocked", "runtime.cancelled"),
                True,
            ),
        )
        for target_boundary, expected_result, expected_cleanup in cases:
            with self.subTest(boundary=target_boundary), tempfile.TemporaryDirectory(
                prefix="phase21-pre-marker-interrupt-"
            ) as directory:
                temp_root = Path(directory).resolve(strict=True)
                real_open = os.open

                def fail_marker_open(path, *args, **kwargs):
                    if path == "phase21-owner":
                        raise OSError(getattr(os, "EIO", 5), "synthetic marker-open failure")
                    return real_open(path, *args, **kwargs)

                def interrupt_at_boundary(name: str) -> None:
                    if name == target_boundary:
                        raise KeyboardInterrupt

                with (
                    patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                    patch.object(owner_module.os, "open", side_effect=fail_marker_open),
                ):
                    record = owner_module._assess(
                        None,
                        stage="assess",
                        setup_boundary=interrupt_at_boundary,
                    )

                self.assertEqual(
                    (record["status"], record["decision_reason"]),
                    expected_result,
                )
                self.assertEqual(record["cleanup"]["scratch_removed"], expected_cleanup)
                self.assertEqual(record["cleanup"]["staging_removed"], expected_cleanup)
                self.assertEqual(list(temp_root.iterdir()), [])

    def test_assessment_preserves_root_when_lease_marker_ownership_changes(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-assess-lease-owner-change-") as directory:
            temp_root = Path(directory)
            observed_roots: list[Path] = []
            controls = {name: "passed" for name in (
                "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
            )}
            timings = {name: 1 for name in controls}

            def capture_root(boundary: str) -> None:
                if boundary == "after-root-mkdir":
                    observed_roots.extend(temp_root.glob("superfriendo-phase21-owner-*"))

            def alter_lease(_root: Path) -> tuple[dict[str, str], dict[str, int]]:
                roots = list(temp_root.glob("superfriendo-phase21-owner-*"))
                self.assertEqual(len(roots), 1)
                (roots[0] / ".phase21-lease" / "owner").write_text("foreign-owner\n", encoding="ascii")
                return controls, timings

            with (
                patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                patch.object(owner_module, "run_retained_controls", side_effect=alter_lease),
                patch.object(owner_module, "_safe_remove_root", wraps=owner_module._safe_remove_root) as remove_root,
            ):
                record = owner_module._assess(None, stage="assess", setup_boundary=capture_root)

            self.assertEqual((record["status"], record["decision_reason"]), ("rollback-blocked", "runtime.rollback-incomplete"))
            self.assertFalse(record["cleanup"]["scratch_removed"])
            self.assertFalse(record["cleanup"]["staging_removed"])
            self.assertEqual(len(observed_roots), 1)
            lease_marker = observed_roots[0] / ".phase21-lease" / "owner"
            self.assertEqual(lease_marker.read_text(encoding="ascii"), "foreign-owner\n")
            remove_root.assert_not_called()

    def test_assessment_preserves_root_when_lease_rmdir_fails_after_marker_unlink(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-assess-lease-rmdir-fail-") as directory:
            temp_root = Path(directory)
            observed_roots: list[Path] = []
            controls = {name: "passed" for name in (
                "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
            )}
            timings = {name: 1 for name in controls}
            real_rmdir = os.rmdir

            def fail_lease_rmdir(path, *args, **kwargs):
                if path == ".phase21-lease":
                    lease_fd = os.open(
                        path,
                        os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW,
                        dir_fd=kwargs["dir_fd"],
                    )
                    try:
                        extra_fd = os.open(
                            "foreign-entry",
                            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                            0o600,
                            dir_fd=lease_fd,
                        )
                        try:
                            os.write(extra_fd, b"preserve")
                        finally:
                            os.close(extra_fd)
                    finally:
                        os.close(lease_fd)
                return real_rmdir(path, *args, **kwargs)

            def capture_root(boundary: str) -> None:
                if boundary == "after-root-mkdir":
                    observed_roots.extend(temp_root.glob("superfriendo-phase21-owner-*"))

            with (
                patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                patch.object(owner_module.os, "rmdir", side_effect=fail_lease_rmdir),
                patch.object(owner_module, "run_retained_controls", return_value=(controls, timings)),
                patch.object(owner_module, "_safe_remove_root", wraps=owner_module._safe_remove_root) as remove_root,
            ):
                record = owner_module._assess(None, stage="assess", setup_boundary=capture_root)

            self.assertEqual((record["status"], record["decision_reason"]), ("rollback-blocked", "runtime.rollback-incomplete"))
            self.assertFalse(record["cleanup"]["scratch_removed"])
            self.assertEqual(len(observed_roots), 1)
            lease = observed_roots[0] / ".phase21-lease"
            self.assertEqual((lease / "foreign-entry").read_bytes(), b"preserve")
            self.assertTrue((lease / "owner").read_text(encoding="ascii").endswith("\n"))
            remove_root.assert_not_called()

    def test_assessment_lease_acquisition_interrupt_removes_only_owned_partial_state(self) -> None:
        for interrupted_at in (
            "root-path-registered",
            "before-root-mkdir",
            "after-root-mkdir",
            "after-lease-directory",
            "after-lease-marker-created",
        ):
            with self.subTest(boundary=interrupted_at), tempfile.TemporaryDirectory(
                prefix="phase21-assess-lease-cancel-"
            ) as directory:
                temp_root = Path(directory)

                def interrupt(boundary):
                    if boundary == interrupted_at:
                        raise KeyboardInterrupt

                with (
                    patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                    patch.object(owner_module, "run_retained_controls") as retained,
                ):
                    record = owner_module._assess(
                        None,
                        stage="assess",
                        setup_boundary=interrupt,
                    )

                self.assertEqual((record["status"], record["decision_reason"]), ("blocked", "runtime.cancelled"))
                self.assertEqual(record["effects"], {"install": 0, "launch": 0, "shutdown": 0, "restore": 0})
                self.assertTrue(record["cleanup"]["scratch_removed"])
                self.assertEqual(list(temp_root.iterdir()), [])
                retained.assert_not_called()

    def test_interrupt_inside_mkdir_preserves_ambiguous_root_and_reports_cleanup_failure(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-root-mkdir-race-") as directory:
            temp_root = Path(directory)
            real_mkdir = os.mkdir

            def mkdir_then_interrupt(path, *args, **kwargs):
                result = real_mkdir(path, *args, **kwargs)
                if isinstance(path, str) and path.startswith("superfriendo-phase21-owner-"):
                    raise KeyboardInterrupt
                return result

            with (
                patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)),
                patch.object(owner_module.os, "mkdir", side_effect=mkdir_then_interrupt),
            ):
                record = owner_module._assess(None, stage="assess")

            retained = list(temp_root.glob("superfriendo-phase21-owner-*"))
            self.assertEqual((record["status"], record["decision_reason"]), ("rollback-blocked", "runtime.rollback-incomplete"))
            self.assertFalse(record["cleanup"]["scratch_removed"])
            self.assertEqual(len(retained), 1)
            self.assertEqual(list(retained[0].iterdir()), [])

    def test_assessment_preserves_unowned_partial_lease_entry_on_interrupt(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-assess-lease-unowned-") as directory:
            temp_root = Path(directory)
            observed_root: list[Path] = []

            def interrupt(boundary):
                if boundary == "root-path-registered":
                    roots = list(temp_root.glob("superfriendo-phase21-owner-*"))
                    observed_root.extend(roots)
                if boundary == "after-root-mkdir":
                    roots = list(temp_root.glob("superfriendo-phase21-owner-*"))
                    observed_root.extend(roots)
                if boundary == "after-lease-directory":
                    lease_dirs = list(temp_root.glob("superfriendo-phase21-owner-*/.phase21-lease"))
                    (lease_dirs[0] / "unowned-synthetic-entry").write_text("keep", encoding="ascii")
                    raise KeyboardInterrupt

            with patch.object(owner_module.tempfile, "gettempdir", return_value=str(temp_root)):
                record = owner_module._assess(None, stage="assess", setup_boundary=interrupt)

            self.assertEqual((record["status"], record["decision_reason"]), ("blocked", "runtime.cancelled"))
            self.assertFalse(record["cleanup"]["scratch_removed"])
            self.assertEqual(len(observed_root), 1)
            self.assertEqual(
                (observed_root[0] / ".phase21-lease" / "unowned-synthetic-entry").read_text(encoding="ascii"),
                "keep",
            )
            self.assertNotIn(str(observed_root[0]), json.dumps(record))

    def test_spawn_deadline_is_one_absolute_value_across_transaction_steps(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-single-deadline-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, _effects, _destination, _candidate = make_transaction(root)
            fake_now = [100.0]
            seen: list[tuple[str, float]] = []
            boundaries["monotonic"] = lambda: fake_now[0]

            for name in ("child_identity", "task_route", "installed_module", "observe"):
                original = boundaries[name]

                def timed(child, deadline_at, *, _name=name, _original=original):
                    seen.append((_name, deadline_at))
                    return _original(child)

                boundaries[name + "_deadline"] = timed

            result = run_transaction(root, inputs, boundaries)
            self.assertEqual(result["status"], "eligible")
            self.assertEqual(
                [name for name, _deadline in seen],
                ["child_identity", "task_route", "installed_module", "observe", "child_identity", "installed_module"],
            )
            self.assertEqual({deadline for _name, deadline in seen}, {130.0})

    def test_fake_clock_expiry_stops_child_and_restores_exact_module(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-fake-deadline-expiry-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            fake_now = [500.0]
            boundaries["monotonic"] = lambda: fake_now[0]
            observed_deadline: list[float] = []

            def expire_route(_child, deadline_at):
                observed_deadline.append(deadline_at)
                fake_now[0] = deadline_at
                return True

            boundaries["task_route_deadline"] = expire_route
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.deadline"))
            self.assertEqual(observed_deadline, [530.0])
            self.assert_original_restored(root, destination, original, result)
            self.assertEqual(effects["shutdown"], 1)
            self.assertEqual(result["shutdown_calls"], 1)

    def test_slow_starter_consumes_the_spawn_time_deadline_and_restores(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-slow-starter-deadline-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, _effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            fake_now = [100.0]
            clock_reads: list[float] = []
            calls: list[str] = []
            child = {"synthetic-child": 1}
            child_state = {"exited": False}

            def fake_clock():
                clock_reads.append(fake_now[0])
                return fake_now[0]

            def slow_starter():
                calls.append("spawn")
                self.assertEqual(clock_reads[-1], 100.0)
                fake_now[0] = 131.0
                return child

            def stop_synthetic_child(candidate_child):
                self.assertIs(candidate_child, child)
                calls.append("shutdown")
                child_state["exited"] = True
                return True

            boundaries.update(
                {
                    "monotonic": fake_clock,
                    "spawn": slow_starter,
                    "child_identity": lambda candidate_child: candidate_child is child,
                    "child_reaped": lambda candidate_child: (
                        candidate_child is child and child_state["exited"]
                    ),
                    "shutdown": stop_synthetic_child,
                    "observe": lambda _child: calls.append("observe"),
                }
            )

            result = run_transaction(root, inputs, boundaries)

            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.deadline"))
            self.assertEqual(clock_reads, [100.0, 131.0])
            self.assertEqual(calls, ["spawn", "shutdown"])
            self.assertEqual((result["spawn_calls"], result["shutdown_calls"], result["restore_calls"]), (1, 1, 1))
            self.assert_original_restored(root, destination, original, result)

    def test_failed_child_cleanup_blocks_recovery_and_preserves_backup(self) -> None:
        for failure in ("identity", "shutdown"):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory(prefix="phase21-child-cleanup-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, candidate = make_transaction(root)
                original = destination.read_bytes()
                spawned = []
                real_spawn = boundaries["spawn"]

                def capture_spawn():
                    child = real_spawn()
                    spawned.append(child)
                    return child

                boundaries["spawn"] = capture_spawn
                if failure == "identity":
                    boundaries["child_identity"] = lambda _child: False
                else:
                    boundaries["shutdown"] = lambda _child: False
                try:
                    result = run_transaction(root, inputs, boundaries)
                    self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
                    self.assertFalse(result["rollback_verified"])
                    self.assertEqual(destination.read_bytes(), candidate.read_bytes())
                    self.assertTrue((root / ".phase21-journal.json").exists())
                    self.assertTrue((root / ".phase21-original-backup").exists())
                    self.assertEqual(result["shutdown_calls"], 0 if failure == "identity" else 1)
                    self.assertEqual(effects["restore"], 0)
                finally:
                    for child in spawned:
                        process = child["process"]
                        if process.poll() is None:
                            process.kill()
                        process.wait(timeout=2)

    def test_preinstall_scene_candidate_and_config_mutations_block_without_effects(self) -> None:
        for target in ("scene", "candidate", "config", "image-snapshot", "executable"):
            with self.subTest(target=target), tempfile.TemporaryDirectory(prefix="phase21-preinstall-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()

                def change_before_install(target=target):
                    if target == "scene":
                        scene = root / "scene.tsv"
                        scene.write_text(scene.read_text().replace("decision\teligible", "decision\tunknown"), encoding="utf-8")
                    elif target == "candidate":
                        Path(inputs["candidate"]).write_bytes(b"changed candidate before install\n")
                    elif target == "image-snapshot":
                        Path(inputs["image_snapshot"]).write_bytes(b"changed image before install\n")
                    elif target == "executable":
                        Path(inputs["executable"]).write_bytes(b"changed executable before install\n")
                    else:
                        Path(inputs["task_config"]).write_text("changed task config\n", encoding="utf-8")

                boundaries["before_install"] = change_before_install
                result = run_transaction(root, inputs, boundaries)
                self.assertNotEqual(result["status"], "eligible")
                self.assertEqual(result["install_calls"], 0)
                self.assertEqual(result["spawn_calls"], 0)
                self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
                self.assertEqual(destination.read_bytes(), original)
                self.assertFalse((root / ".phase21-journal.json").exists())
                self.assertFalse((root / ".phase21-original-backup").exists())

    def test_postinstall_receipt_candidate_and_config_tampering_roll_back_before_spawn(self) -> None:
        for target in ("scene", "candidate", "config", "image-snapshot", "executable", "destination"):
            with self.subTest(target=target), tempfile.TemporaryDirectory(prefix="phase21-postinstall-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()

                def change_after_install(target=target):
                    if target == "scene":
                        scene = root / "scene.tsv"
                        scene.write_text(scene.read_text().replace("decision\teligible", "decision\tunknown"), encoding="utf-8")
                    elif target == "candidate":
                        Path(inputs["candidate"]).write_bytes(b"changed candidate before spawn\n")
                    elif target == "image-snapshot":
                        Path(inputs["image_snapshot"]).write_bytes(b"changed image before spawn\n")
                    elif target == "executable":
                        Path(inputs["executable"]).write_bytes(b"changed executable before spawn\n")
                    elif target == "destination":
                        destination.write_bytes(b"foreign replacement before spawn\n")
                    else:
                        Path(inputs["task_config"]).write_text("changed task config\n", encoding="utf-8")

                boundaries["after_install"] = change_after_install
                result = run_transaction(root, inputs, boundaries)
                self.assertNotEqual(result["status"], "eligible")
                self.assertEqual(result["spawn_calls"], 0)
                self.assert_original_restored(root, destination, original, result)
                self.assertEqual(effects, {"install": 1, "spawn": 0, "shutdown": 0, "restore": 1})

    def test_interrupted_journal_recovers_only_bound_destination_and_blocks_replay(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-journal-recovery-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, _effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            before = destination.stat()
            (root / ".phase21-original-backup").write_bytes(original)
            (root / ".phase21-original-backup").chmod(0o600)
            current = b"interrupted synthetic install\n"
            destination.write_bytes(current)
            journal = {
                "version": 1,
                "destination": str(destination),
                "backup": ".phase21-original-backup",
                "size": len(original),
                "sha256": sha256(original),
                "mode": before.st_mode & 0o777,
                "uid": before.st_uid,
                "gid": before.st_gid,
                "atime_ns": before.st_atime_ns,
                "mtime_ns": before.st_mtime_ns,
            }
            (root / ".phase21-journal.json").write_text(json.dumps(journal), encoding="utf-8")
            (root / ".phase21-journal.json").chmod(0o600)
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual(result["reason"], "runtime.attempt-consumed")
            self.assertEqual(destination.read_bytes(), original)
            self.assertEqual(json.loads((root / ".phase21-attempt.json").read_text())["state"], "consumed")
            self.assertFalse((root / ".phase21-journal.json").exists())
            self.assertFalse((root / ".phase21-original-backup").exists())
            self.assertEqual(_effects_from_result(result), (0, 0))

    def test_consumed_attempt_cannot_install_or_spawn_twice(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-attempt-once-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, _destination, _candidate = make_transaction(root)
            first = run_transaction(root, inputs, boundaries)
            self.assertEqual(first["status"], "eligible")
            before = dict(effects)
            second = run_transaction(root, inputs, boundaries)
            self.assertEqual((second["status"], second["reason"]), ("blocked", "runtime.attempt-consumed"))
            self.assertEqual(effects, before)
            self.assertTrue(validate_record(second))

    def test_consumed_attempt_refuses_before_transaction_entry(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-attempt-entry-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            attempt = root / ".phase21-attempt.json"
            attempt.write_text('{"state": "consumed", "version": 1}\n', encoding="utf-8")
            attempt.chmod(0o600)
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.attempt-consumed"))
            self.assertEqual(
                (result["install_calls"], result["spawn_calls"], result["restore_calls"]), (0, 0, 0)
            )
            self.assertFalse(result["rollback_verified"])
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertEqual(destination.read_bytes(), original)
            self.assertTrue(validate_record(result))

    def test_owner_absent_mid_run_consumes_attempt_and_never_retries(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-owner-absent-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            owner_present = {"value": True}
            base_inventory = boundaries["inventory"]

            def inventory_after_install():
                if owner_present["value"]:
                    return base_inventory()
                return {"complete": True, "processes": [], "windows": []}

            def owner_disappears_after_install() -> None:
                owner_present["value"] = False

            boundaries["inventory"] = inventory_after_install
            boundaries["after_install"] = owner_disappears_after_install
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.attempt-consumed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"], result["restore_calls"]), (1, 0, 1))
            self.assertTrue(result["rollback_verified"])
            self.assertTrue(validate_record(result))
            self.assertEqual(destination.read_bytes(), original)
            self.assertFalse((root / ".phase21-journal.json").exists())
            self.assertFalse((root / ".phase21-original-backup").exists())
            self.assertEqual(json.loads((root / ".phase21-attempt.json").read_text())["state"], "consumed")
            before = dict(effects)
            second = run_transaction(root, inputs, boundaries)
            self.assertEqual((second["status"], second["reason"]), ("blocked", "runtime.attempt-consumed"))
            self.assertEqual(effects, before)
            self.assertEqual(destination.read_bytes(), original)
            self.assertTrue(validate_record(second))

    def test_install_permission_failure_leaves_destination_unchanged(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-install-permission-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            before = destination.lstat()
            with patch.object(transaction_module.os, "fchown", side_effect=PermissionError("synthetic denial")):
                result = run_transaction(root, inputs, boundaries)
            after = destination.lstat()
            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.install-failed"))
            self.assertEqual(
                (result["install_calls"], result["spawn_calls"], result["restore_calls"]), (0, 0, 0)
            )
            self.assertFalse(result["rollback_verified"])
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertEqual(destination.read_bytes(), original)
            self.assertEqual(
                (after.st_uid, after.st_gid, after.st_mode, after.st_mtime_ns),
                (before.st_uid, before.st_gid, before.st_mode, before.st_mtime_ns),
            )
            self.assertFalse((root / ".phase21-journal.json").exists())
            self.assertFalse((root / ".phase21-original-backup").exists())
            self.assertTrue(validate_record(result))

    def test_rollback_blocked_retains_exact_recovery_material(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-rollback-blocked-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, candidate = make_transaction(root)
            original = destination.read_bytes()

            def skip_restore(_stage: str, _target: str) -> None:
                return None

            def unobserved_screen(child):
                signals = dict(boundaries["observe"](child))
                signals["visible_screen"] = "not-established"
                return signals

            boundaries["observe"] = unobserved_screen
            boundaries["restore"] = skip_restore
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertFalse(result["rollback_verified"])
            self.assertEqual(result["install_calls"], 1)
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertNotEqual(destination.read_bytes(), original)
            self.assertTrue((root / ".phase21-journal.json").exists())
            self.assertTrue((root / ".phase21-original-backup").exists())
            self.assertEqual((root / ".phase21-original-backup").read_bytes(), original)
            self.assertEqual((root / ".phase21-attempt.json").read_text(encoding="utf-8"), "started\n")
            self.assertTrue(validate_record(result))
            self.assertEqual(effects["install"], 1)

    def test_stale_or_ambiguous_recovery_journal_preserves_private_recovery_material(self) -> None:
        for kind in ("malformed", "missing-backup", "corrupt-backup", "wrong-destination"):
            with self.subTest(journal=kind), tempfile.TemporaryDirectory(prefix="phase21-stale-journal-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()
                prior = destination.stat()
                backup = root / ".phase21-original-backup"
                journal_path = root / ".phase21-journal.json"
                backup.write_bytes(b"wrong backup" if kind == "corrupt-backup" else original)
                backup.chmod(0o600)
                journal_destination = destination
                if kind == "wrong-destination":
                    journal_destination = root / "other-destination"
                    journal_destination.write_bytes(original)
                journal = {
                    "version": 1,
                    "destination": str(journal_destination),
                    "backup": backup.name,
                    "size": len(original),
                    "sha256": sha256(original),
                    "mode": prior.st_mode & 0o777,
                    "uid": prior.st_uid,
                    "gid": prior.st_gid,
                    "atime_ns": prior.st_atime_ns,
                    "mtime_ns": prior.st_mtime_ns,
                }
                if kind == "malformed":
                    journal_path.write_text("{invalid\n", encoding="utf-8")
                else:
                    journal_path.write_text(json.dumps(journal), encoding="utf-8")
                    journal_path.chmod(0o600)
                if kind == "missing-backup":
                    backup.unlink()
                result = run_transaction(root, inputs, boundaries)
                self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
                self.assertEqual((result["install_calls"], result["spawn_calls"]), (0, 0))
                self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
                self.assertTrue(journal_path.exists())
                if kind != "missing-backup":
                    self.assertTrue(backup.exists())
                self.assertEqual(destination.read_bytes(), original)

    def test_deeply_nested_recovery_journal_returns_rollback_blocked_and_preserves_backup(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-deep-journal-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            backup = root / ".phase21-original-backup"
            journal = root / ".phase21-journal.json"
            original = destination.read_bytes()
            backup.write_bytes(original)
            backup.chmod(0o600)
            journal.write_bytes(b"[" * 2000 + b"]" * 2000)
            journal.chmod(0o600)

            result = run_transaction(root, inputs, boundaries)

            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"]), (0, 0))
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertTrue(backup.exists())
            self.assertTrue(journal.exists())
            self.assertEqual(destination.read_bytes(), original)

    def test_recovery_journal_numeric_metadata_refuses_before_ownership_syscalls(self) -> None:
        invalid_values = (
            ("uid", 1 << 100), ("uid", True), ("uid", -1),
            ("gid", 1 << 100), ("gid", True), ("gid", -1),
            ("mode", 1 << 16), ("mode", True), ("mode", -1),
            ("size", 1 << 100), ("size", True), ("size", -1),
            ("atime_ns", 1 << 100), ("mtime_ns", True), ("version", True),
        )
        for field, value in invalid_values:
            with self.subTest(field=field, value=repr(value)), tempfile.TemporaryDirectory(
                prefix="phase21-invalid-journal-number-"
            ) as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()
                prior = destination.stat()
                backup = root / ".phase21-original-backup"
                journal_path = root / ".phase21-journal.json"
                backup.write_bytes(original)
                backup.chmod(0o600)
                journal = {
                    "version": 1,
                    "destination": str(destination),
                    "backup": backup.name,
                    "size": len(original),
                    "sha256": sha256(original),
                    "mode": prior.st_mode & 0o777,
                    "uid": prior.st_uid,
                    "gid": prior.st_gid,
                    "atime_ns": prior.st_atime_ns,
                    "mtime_ns": prior.st_mtime_ns,
                }
                journal[field] = value
                journal_path.write_text(json.dumps(journal), encoding="utf-8")
                journal_path.chmod(0o600)
                with (
                    patch.object(transaction_module.os, "fchown") as fchown,
                    patch.object(transaction_module.os, "fchmod") as fchmod,
                ):
                    result = run_transaction(root, inputs, boundaries)
                self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
                self.assertEqual((result["install_calls"], result["spawn_calls"]), (0, 0))
                self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
                self.assertFalse(fchown.called)
                self.assertFalse(fchmod.called)
                self.assertEqual(destination.read_bytes(), original)
                self.assertTrue(journal_path.exists())
                self.assertTrue(backup.exists())

    def test_recovery_journal_accepts_supported_numeric_boundaries(self) -> None:
        uid_max = (1 << (transaction_module.ctypes.sizeof(transaction_module.ctypes.c_uint32) * 8)) - 2
        signed_min = -(1 << (transaction_module.ctypes.sizeof(transaction_module.ctypes.c_int64) * 8 - 1))
        signed_max = (1 << (transaction_module.ctypes.sizeof(transaction_module.ctypes.c_int64) * 8 - 1)) - 1
        backup = Path(".phase21-original-backup")
        destination = Path("/synthetic/approved/cores/module.dylib")
        entry = {
            "version": 1,
            "destination": str(destination),
            "backup": backup.name,
            "size": signed_max,
            "sha256": "a" * 64,
            "mode": 0o7777,
            "uid": uid_max,
            "gid": uid_max,
            "atime_ns": signed_min,
            "mtime_ns": signed_max,
        }
        self.assertTrue(transaction_module._valid_recovery_journal(entry, backup, destination))

    def test_restore_overflow_returns_blocked_and_preserves_recovery_files(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-restore-overflow-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            prior = destination.stat()
            backup = root / ".phase21-original-backup"
            journal_path = root / ".phase21-journal.json"
            backup.write_bytes(original)
            backup.chmod(0o600)
            journal_path.write_text(
                json.dumps(
                    {
                        "version": 1,
                        "destination": str(destination),
                        "backup": backup.name,
                        "size": len(original),
                        "sha256": sha256(original),
                        "mode": prior.st_mode & 0o777,
                        "uid": prior.st_uid,
                        "gid": prior.st_gid,
                        "atime_ns": prior.st_atime_ns,
                        "mtime_ns": prior.st_mtime_ns,
                    }
                ),
                encoding="utf-8",
            )
            journal_path.chmod(0o600)
            with patch.object(transaction_module.os, "fchown", side_effect=OverflowError("synthetic overflow")):
                result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"]), (0, 0))
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertEqual(destination.read_bytes(), original)
            self.assertTrue(journal_path.exists())
            self.assertTrue(backup.exists())


    def test_empty_and_refused_content_yield_zero_effects_and_no_signal(self) -> None:
        cases = (
            ("empty-image", "phase20.image-unresolved", "unknown"),
            ("refused-admission", "snes.size-too-small", "refused"),
        )
        for label, admission_reason, decision in cases:
            with self.subTest(case=label), tempfile.TemporaryDirectory(
                prefix="phase21-zero-content-"
            ) as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                (root / "evidence.json").unlink()
                (root / "admission.tsv").write_text(
                    f"reason\t{admission_reason}\ndecision\t{decision}\n", encoding="utf-8"
                )
                scene_lines = [f"{area}\tnot-assessed\t\t" for area in AREAS]
                scene_lines.extend([f"reason\tadmission-{decision}", f"decision\t{decision}"])
                (root / "scene.tsv").write_text("\n".join(scene_lines) + "\n", encoding="utf-8")
                original = destination.read_bytes()
                result = run_transaction(root, inputs, boundaries)
                self.assertEqual(
                    (result["status"], result["reason"]), (decision, f"admission-{decision}")
                )
                self.assertEqual(result["install_calls"], 0)
                self.assertEqual(result["spawn_calls"], 0)
                self.assertEqual(result["shutdown_calls"], 0)
                self.assertEqual(result["restore_calls"], 0)
                self.assertFalse(result["rollback_verified"])
                self.assertEqual(set(result["signals"].values()), {"not-observed"})
                self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
                self.assertEqual(destination.read_bytes(), original)
                for name in (
                    ".phase21-attempt.json",
                    ".phase21-journal.json",
                    ".phase21-original-backup",
                    ".phase21-lease",
                ):
                    self.assertFalse((root / name).exists(), name)

        # A literally empty image is refused before any admission effect.
        with tempfile.TemporaryDirectory(prefix="phase21-empty-image-") as directory:
            root = Path(directory) / "task"
            root.mkdir(mode=0o700)
            empty = root / "empty.sfc"
            empty.write_bytes(b"")
            with self.assertRaises(owner_module.PrivateInputError) as caught:
                owner_module.write_snapshot({"locator": str(empty)}, root)
            self.assertEqual(caught.exception.reason, "runtime.image-unresolved")
            self.assertEqual(list(root.iterdir()), [empty])


class RootAndLeaseControlTests(unittest.TestCase):
    def test_destination_directory_chain_rejects_writable_ancestors_and_symlinks(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-directory-chain-") as directory:
            parent = Path(directory).resolve(strict=True)
            core_dir = parent / "approved-cores"
            core_dir.mkdir(mode=0o700)
            safe_identity = transaction_module.trusted_directory_identity(core_dir)
            self.assertEqual(safe_identity["path"], str(core_dir))
            (parent / "core-alias").symlink_to(core_dir, target_is_directory=True)
            with self.assertRaises(transaction_module._TransactionFailure):
                transaction_module.trusted_directory_identity(parent / "core-alias")

            parent.chmod(0o777)
            try:
                with self.assertRaises(transaction_module._TransactionFailure):
                    transaction_module.trusted_directory_identity(core_dir)
            finally:
                parent.chmod(0o700)

    def test_destination_directory_acl_policy_accepts_only_readable_absence(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-directory-acl-") as directory:
            root = Path(directory).resolve(strict=True)
            approved = root / "approved-cores"
            approved.mkdir(mode=0o700)
            clean_fingerprint = hashlib.sha256(b"phase21-no-extended-acl-v1").hexdigest()
            with patch.object(transaction_module, "_native_directory_acl_present", return_value=False):
                identity = transaction_module.trusted_directory_identity(approved)
            self.assertTrue(all(component["acl_sha256"] == clean_fingerprint for component in identity["components"]))

            with patch.object(transaction_module, "_native_directory_acl_present", return_value=True):
                with self.assertRaises(transaction_module._TransactionFailure):
                    transaction_module.trusted_directory_identity(approved)
            with patch.object(
                transaction_module,
                "_native_directory_acl_present",
                side_effect=OSError(getattr(os, "EIO", 5), "synthetic ACL read failure"),
            ):
                with self.assertRaises(transaction_module._TransactionFailure):
                    transaction_module.trusted_directory_identity(approved)

    def test_pinned_destination_directory_rechecks_acl_fingerprint(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-pinned-acl-") as directory:
            approved = Path(directory).resolve(strict=True) / "approved-cores"
            approved.mkdir(mode=0o700)
            with patch.object(transaction_module, "_native_directory_acl_present", return_value=False):
                identity = transaction_module.trusted_directory_identity(approved)
                directory_fd = transaction_module._open_trusted_directory(approved, identity)
            try:
                with patch.object(transaction_module, "_native_directory_acl_present", return_value=True):
                    with self.assertRaises(transaction_module._TransactionFailure):
                        transaction_module._check_pinned_directory(approved, identity, directory_fd)
            finally:
                os.close(directory_fd)

    def test_world_writable_destination_ancestor_blocks_before_effects(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-writable-core-chain-") as directory:
            parent = Path(directory).resolve(strict=True)
            root = parent / "task"
            inputs, boundaries, effects, _task_destination, _candidate = make_transaction(root)
            destination_parent = parent / "approved-cores"
            destination_parent.mkdir(mode=0o700)
            destination = destination_parent / "installed.module"
            destination.write_bytes(b"synthetic destination under approved mapping")
            inputs["destination"] = str(destination)
            inputs["destination_identity"] = identity(destination)
            inputs["destination_parent_identity"] = transaction_module.trusted_directory_identity(destination_parent)
            original = destination.read_bytes()
            destination_parent.chmod(0o777)
            try:
                result = run_transaction(root, inputs, boundaries)
            finally:
                destination_parent.chmod(0o700)
            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.identity-changed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"]), (0, 0))
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertEqual(destination.read_bytes(), original)

    def test_replaced_destination_directory_is_pinned_and_blocks_spawn_and_restore(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-replaced-core-chain-") as directory:
            parent = Path(directory).resolve(strict=True)
            root = parent / "task"
            inputs, boundaries, effects, _in_root_destination, _candidate = make_transaction(root)
            core_dir = parent / "approved-cores"
            core_dir.mkdir(mode=0o700)
            destination = core_dir / "installed.module"
            destination.write_bytes(b"synthetic original core")
            inputs["destination"] = str(destination)
            inputs["destination_identity"] = identity(destination)
            inputs["destination_parent_identity"] = transaction_module.trusted_directory_identity(core_dir)
            replacement_bytes = b"replacement path must remain untouched"
            moved = parent / "approved-cores-pinned"

            def replace_directory_before_spawn() -> None:
                os.rename(core_dir, moved)
                core_dir.mkdir(mode=0o700)
                (core_dir / destination.name).write_bytes(replacement_bytes)

            boundaries["before_spawn"] = replace_directory_before_spawn
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"]), (1, 0))
            self.assertEqual(effects["spawn"], 0)
            self.assertEqual((core_dir / destination.name).read_bytes(), replacement_bytes)
            self.assertTrue((root / ".phase21-original-backup").exists())
            self.assertTrue((root / ".phase21-journal.json").exists())

    def test_exact_executable_outside_private_root_is_identity_bound(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-host-executable-") as directory:
            parent = Path(directory)
            root = parent / "task"
            inputs, _boundaries, _effects, _destination, _candidate = make_transaction(root)
            host_executable = parent / "RetroArch"
            host_executable.write_bytes(b"synthetic host executable")
            host_executable.chmod(0o700)
            inputs["executable"] = str(host_executable.resolve())
            inputs["executable_identity"] = identity(host_executable)
            inputs["route_expected"]["task_executable"] = str(host_executable.resolve())

            paths = transaction_module._validate_root_and_inputs(root, inputs)
            self.assertEqual(paths["executable"][0], host_executable.resolve())

            host_executable.write_bytes(b"replaced synthetic host executable")
            with self.assertRaises(transaction_module._TransactionFailure) as changed:
                transaction_module._validate_root_and_inputs(root, inputs)
            self.assertEqual(changed.exception.reason, "runtime.identity-changed")

    def test_root_marker_mode_symlink_and_destination_symlink_refuse(self) -> None:
        cases = ("wrong-marker", "root-mode", "marker-mode", "root-symlink", "marker-symlink", "destination-symlink")
        for kind in cases:
            with self.subTest(root=kind), tempfile.TemporaryDirectory(prefix="phase21-root-guard-") as directory:
                parent = Path(directory)
                root = parent / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()
                root_argument = root
                if kind == "wrong-marker":
                    (root / "phase21-owner").write_text("different-checkout\n", encoding="utf-8")
                    (root / "phase21-owner").chmod(0o600)
                elif kind == "root-mode":
                    root.chmod(0o755)
                elif kind == "marker-mode":
                    (root / "phase21-owner").chmod(0o644)
                elif kind == "root-symlink":
                    root_argument = parent / "linked-task"
                    root_argument.symlink_to(root, target_is_directory=True)
                elif kind == "marker-symlink":
                    (root / "phase21-owner").unlink()
                    (root / "phase21-owner").symlink_to(root / "candidate.module")
                else:
                    real_destination = root / "real-installed.module"
                    destination.rename(real_destination)
                    destination.symlink_to(real_destination)
                result = run_transaction(root_argument, inputs, boundaries)
                self.assertIn(result["status"], {"invalid", "blocked"})
                self.assertEqual(result["install_calls"], 0)
                self.assertEqual(result["spawn_calls"], 0)
                self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
                if kind != "destination-symlink":
                    self.assertEqual(destination.read_bytes(), original)
                else:
                    self.assertEqual((root / "real-installed.module").read_bytes(), original)

    def test_existing_or_replaced_lease_is_never_removed_by_nonowner(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-lease-ownership-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            lease = root / ".phase21-lease"
            lease.mkdir(mode=0o700)
            owner = lease / "owner"
            owner.write_text("not-this-transaction\n", encoding="ascii")
            owner.chmod(0o600)
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("blocked", "runtime.concurrent-or-locked"))
            self.assertTrue(lease.exists())
            self.assertEqual(owner.read_text(encoding="ascii"), "not-this-transaction\n")
            self.assertEqual(destination.read_bytes(), original)
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            shutil.rmtree(lease)

    def test_lease_loss_blocks_and_preserves_recovery_material(self) -> None:
        for stage in ("before_install", "after_install"):
            with self.subTest(stage=stage), tempfile.TemporaryDirectory(prefix="phase21-lease-loss-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                original = destination.read_bytes()

                def lose_lease():
                    lease = root / ".phase21-lease"
                    (lease / "owner").unlink()
                    lease.rmdir()

                boundaries[stage] = lose_lease
                result = run_transaction(root, inputs, boundaries)
                self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
                self.assertEqual(result["spawn_calls"], 0)
                self.assertTrue((root / ".phase21-journal.json").exists())
                self.assertTrue((root / ".phase21-original-backup").exists())
                if stage == "before_install":
                    self.assertEqual(result["install_calls"], 0)
                    self.assertEqual(effects["install"], 0)
                    self.assertEqual(effects["restore"], 0)
                else:
                    self.assertEqual(result["install_calls"], 1)
                    self.assertEqual(effects["install"], 1)
                    self.assertEqual(effects["restore"], 0)
                    self.assertFalse(result["rollback_verified"])

    def test_lease_loss_during_final_guard_blocks_before_started_marker_and_spawn(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-final-guard-lease-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            inventory = boundaries["inventory"]
            checks = {"count": 0}

            def lose_lease_during_final_guard():
                checks["count"] += 1
                result = inventory()
                if checks["count"] == 3:
                    lease = root / ".phase21-lease"
                    (lease / "owner").unlink()
                    lease.rmdir()
                return result

            boundaries["inventory"] = lose_lease_during_final_guard
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual((result["install_calls"], result["spawn_calls"], result["restore_calls"]), (1, 0, 0))
            self.assertEqual(effects["spawn"], 0)
            self.assertNotEqual(destination.read_bytes(), original)
            self.assertFalse((root / ".phase21-attempt.json").exists())
            self.assertTrue((root / ".phase21-journal.json").exists())
            self.assertTrue((root / ".phase21-original-backup").exists())

    def test_failed_final_lease_release_is_blocked_and_completed_attempt_recovers_cleanup(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-final-release-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, candidate = make_transaction(root)

            def replace_lease_owner():
                lease = root / ".phase21-lease"
                (lease / "owner").unlink()
                owner = lease / "owner"
                owner.write_text("synthetic competing owner\n", encoding="ascii")
                owner.chmod(0o600)

            boundaries["before_lease_release"] = replace_lease_owner
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual(effects["spawn"], 1)
            self.assertEqual(effects["shutdown"], 1)
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertEqual(json.loads((root / ".phase21-attempt.json").read_text())["state"], "completed")
            self.assertTrue((root / ".phase21-journal.json").exists())
            self.assertTrue((root / ".phase21-original-backup").exists())

            shutil.rmtree(root / ".phase21-lease")
            recovery = run_transaction(root, inputs, boundaries)
            self.assertEqual((recovery["status"], recovery["reason"]), ("blocked", "runtime.attempt-consumed"))
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertFalse((root / ".phase21-journal.json").exists())
            self.assertFalse((root / ".phase21-original-backup").exists())

    def test_non_ascii_lease_owner_is_a_blocked_release_not_an_exception(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-nonascii-lease-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, candidate = make_transaction(root)

            def corrupt_lease_owner():
                owner = root / ".phase21-lease/owner"
                owner.unlink()
                owner.write_bytes(b"\xff\n")
                owner.chmod(0o600)

            boundaries["before_lease_release"] = corrupt_lease_owner
            result = run_transaction(root, inputs, boundaries)

            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual(effects["spawn"], 1)
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertTrue((root / ".phase21-attempt.json").is_file())
            self.assertTrue((root / ".phase21-journal.json").is_file())
            self.assertTrue((root / ".phase21-original-backup").is_file())
            self.assertEqual((root / ".phase21-lease/owner").read_bytes(), b"\xff\n")

    def test_replaced_lease_is_preserved_when_transaction_loses_ownership(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-lease-replaced-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()

            def replace_lease():
                lease = root / ".phase21-lease"
                (lease / "owner").unlink()
                lease.rmdir()
                lease.mkdir(mode=0o700)
                (lease / "owner").write_text("another-owner\n", encoding="ascii")
                (lease / "owner").chmod(0o600)

            boundaries["before_install"] = replace_lease
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual(result["install_calls"], 0)
            self.assertEqual(result["spawn_calls"], 0)
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
            self.assertTrue((root / ".phase21-journal.json").exists())
            self.assertTrue((root / ".phase21-original-backup").exists())
            self.assertTrue((root / ".phase21-lease").is_dir())
            self.assertEqual((root / ".phase21-lease" / "owner").read_text(encoding="ascii"), "another-owner\n")
            self.assertEqual(destination.read_bytes(), original)
            shutil.rmtree(root / ".phase21-lease")



class RouteControlTests(unittest.TestCase):
    def test_process_start_parent_executable_window_and_config_mismatches_refuse(self) -> None:
        mutations = (
            ("start", lambda inventory: inventory["processes"][0].update(start="recycled-process")),
            ("parent", lambda inventory: inventory["processes"][0].update(parent_pid=999999)),
            ("executable", lambda inventory: inventory["processes"][0].update(executable="/synthetic/other")),
            ("task-window-owner", lambda inventory: inventory["windows"][0].update(pid=4100)),
            ("owner-window-owner", lambda inventory: inventory["windows"][1].update(pid=4101)),
            ("duplicate-pid", lambda inventory: inventory["processes"].append(dict(inventory["processes"][0]))),
            ("crossed-config", lambda inventory: inventory["processes"][0].update(config="/synthetic/task/alternate.cfg")),
        )
        for label, mutate in mutations:
            with self.subTest(route=label), tempfile.TemporaryDirectory(prefix="phase21-route-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                inventory = boundaries["task_inventory"]
                mutate(inventory)
                original = destination.read_bytes()
                result = run_transaction(root, inputs, boundaries)
                self.assertNotEqual(result["status"], "eligible")
                self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.route-unverified"))
                self.assertEqual(result["install_calls"], 1)
                self.assertEqual(result["spawn_calls"], 1)
                self.assertEqual(effects, {"install": 1, "spawn": 1, "shutdown": 1, "restore": 1})
                self.assertEqual(destination.read_bytes(), original)

    def test_failed_empty_and_ambiguous_inventory_have_fixed_refusals(self) -> None:
        cases = (
            ("failure", lambda: (_ for _ in ()).throw(RuntimeError("synthetic inventory failure")), "runtime.inventory-unavailable"),
            ("missing", lambda: None, "runtime.inventory-unavailable"),
            ("empty", lambda: {"complete": True, "processes": [], "windows": []}, "runtime.route-unverified"),
            ("incomplete", lambda: {"complete": False, "processes": [], "windows": []}, "runtime.inventory-unavailable"),
        )
        for label, inventory_source, reason in cases:
            with self.subTest(inventory=label), tempfile.TemporaryDirectory(prefix="phase21-inventory-") as directory:
                root = Path(directory) / "task"
                inputs, boundaries, effects, destination, _candidate = make_transaction(root)
                boundaries["inventory"] = inventory_source
                result = run_transaction(root, inputs, boundaries)
                self.assertEqual((result["status"], result["reason"]), ("blocked", reason))
                self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})
                self.assertEqual(result["install_calls"], 0)
                self.assertEqual(result["spawn_calls"], 0)
                self.assertTrue(validate_record(result))

    def test_config_identity_cannot_be_crossed_even_with_consistent_inventory(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-config-crossing-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            inventory = boundaries["task_inventory"]
            alternate = str((root / "alternate.cfg").resolve())
            inventory["processes"][0]["config"] = alternate
            inputs["route_expected"]["task_config"] = alternate
            inputs["task_config_identity"] = identity(Path(inputs["task_config"]))
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual(result["reason"], "runtime.identity-changed")
            self.assertEqual(result["install_calls"], 0)
            self.assertEqual(result["spawn_calls"], 0)
            self.assertEqual(destination.read_bytes(), original)
            self.assertEqual(effects, {"install": 0, "spawn": 0, "shutdown": 0, "restore": 0})

    def test_nonchild_or_recycled_pid_is_never_signaled(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-child-identity-") as directory:
            root = Path(directory) / "task"
            state = {"checks": 0}
            inputs, boundaries, effects, destination, candidate = make_transaction(root)
            original = destination.read_bytes()

            child_holder = {}

            def short_lived_spawn():
                effects["spawn"] += 1
                process = subprocess.Popen(
                    [sys.executable, "-B", "-c", "import time; time.sleep(0.3)"],
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                    close_fds=True,
                )
                child = {
                    "pid": process.pid,
                    "start": "child-start-1",
                    "parent_pid": os.getpid(),
                    "process": process,
                }
                child_holder["child"] = child
                return child

            def identity_changes_before_signal(child) -> bool:
                state["checks"] += 1
                return state["checks"] == 1

            boundaries["child_identity"] = identity_changes_before_signal
            boundaries["spawn"] = short_lived_spawn
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("rollback-blocked", "runtime.rollback-failed"))
            self.assertEqual(effects["shutdown"], 0)
            self.assertEqual(effects["restore"], 0)
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            self.assertEqual(result["shutdown_calls"], 0)
            self.assertFalse(result["rollback_verified"])
            self.assertTrue((root / ".phase21-journal.json").exists())
            self.assertTrue((root / ".phase21-original-backup").exists())
            self.assertEqual((root / ".phase21-attempt.json").read_text(), "started\n")
            child_holder["child"]["process"].wait(timeout=2)


def _effects_from_result(record) -> tuple[int, int]:
    return record["install_calls"], record["spawn_calls"]


def _append_synthetic_effect(path: str, name: str) -> None:
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o600)
    try:
        os.write(fd, (name + "\n").encode("ascii"))
    finally:
        os.close(fd)


def _concurrent_transaction_worker(label: str, root_string: str, inputs: dict, barrier, effects_file: str) -> None:
    root = Path(root_string)
    local_inputs = dict(inputs)
    expected = dict(local_inputs["route_expected"])
    owner_pid = os.getppid()
    expected.update(
        {
            "owner_pid": owner_pid,
            "owner_start": "synthetic-owner-start",
            "owner_window": "owner-window",
        }
    )
    local_inputs["route_expected"] = expected
    owner_process = {
        "pid": owner_pid,
        "start": expected["owner_start"],
        "executable": expected["task_executable"],
        "parent_pid": 1,
        "config": expected["owner_config"],
    }
    inventory = {
        "complete": True,
        "processes": [owner_process],
        "windows": [{"id": expected["owner_window"], "pid": owner_pid}],
    }
    child_processes: list[subprocess.Popen] = []

    def lease_barrier() -> None:
        _append_synthetic_effect(effects_file, "barrier-enter")
        barrier.wait(timeout=8)

    def replace(stage: str, target: str) -> None:
        _append_synthetic_effect(effects_file, "install")
        os.replace(stage, target)

    def restore(stage: str, target: str) -> None:
        _append_synthetic_effect(effects_file, "restore")
        os.replace(stage, target)

    def spawn():
        _append_synthetic_effect(effects_file, "spawn")
        process = subprocess.Popen(
            [sys.executable, "-B", "-c", "import time; time.sleep(30)"],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            close_fds=True,
        )
        child_processes.append(process)
        _append_synthetic_effect(effects_file, f"child:{process.pid}")
        return {
            "pid": process.pid,
            "start": f"child-start-{process.pid}",
            "parent_pid": os.getpid(),
            "module": str(Path(local_inputs["destination"]).resolve()),
            "process": process,
        }

    def child_identity(child) -> bool:
        process = child.get("process")
        return (
            isinstance(process, subprocess.Popen)
            and child.get("pid") == process.pid
            and child.get("parent_pid") == os.getpid()
            and child.get("start") == f"child-start-{process.pid}"
            and process.poll() is None
        )

    def observe(_child):
        signals = {signal: "not-observed" for signal in (
            "callback_readiness", "guest_progress", "title_progress", "input",
            "guest_response", "video", "visible_screen", "audio_samples", "audible_output"
        )}
        signals["visible_screen"] = "observed"
        signals["video"] = "observed"
        signals["guest_progress"] = "observed"
        return signals

    def shutdown(child) -> bool:
        _append_synthetic_effect(effects_file, "shutdown")
        process = child["process"]
        if process.poll() is None:
            process.terminate()
        try:
            process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=2)
        _append_synthetic_effect(effects_file, f"reaped:{process.pid}")
        return process.poll() is not None

    boundaries = {
        "inventory": lambda: inventory,
        "task_route": lambda _child: True,
        "installed_module": lambda child: (
            child.get("module") == str(Path(local_inputs["destination"]).resolve())
            and identity(Path(local_inputs["destination"])) == local_inputs["candidate_identity"]
        ),
        "lease_barrier": lease_barrier,
        "replace": replace,
        "restore": restore,
        "spawn": spawn,
        "observe": observe,
        "shutdown": shutdown,
        "child_reaped": lambda child: child["process"].poll() is not None,
        "child_identity": child_identity,
    }
    result = run_transaction(root, local_inputs, boundaries)
    result_path = root / f"result-{label}.json"
    result_path.write_text(json.dumps(result, sort_keys=True) + "\n", encoding="utf-8")
    for process in child_processes:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=2)


class ConcurrencyControlTests(unittest.TestCase):
    def test_two_contenders_share_one_barrier_one_lease_and_one_spawn(self) -> None:
        context = multiprocessing.get_context("fork")
        with tempfile.TemporaryDirectory(prefix="phase21-concurrency-") as directory:
            root = Path(directory) / "task"
            inputs, _boundaries, _effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            effects_path = root / "effects.txt"
            barrier = context.Barrier(2)
            workers = [
                context.Process(
                    target=_concurrent_transaction_worker,
                    args=(label, str(root), inputs, barrier, str(effects_path)),
                )
                for label in ("a", "b")
            ]
            for worker in workers:
                worker.start()
            for worker in workers:
                worker.join(timeout=12)
            for worker in workers:
                if worker.is_alive():
                    worker.terminate()
                    worker.join(timeout=2)
            self.assertTrue(all(not worker.is_alive() for worker in workers))
            self.assertEqual([worker.exitcode for worker in workers], [0, 0])
            effects = effects_path.read_text(encoding="ascii").splitlines()
            self.assertEqual(effects.count("barrier-enter"), 2)
            self.assertEqual(effects.count("install"), 1)
            self.assertEqual(effects.count("spawn"), 1)
            self.assertEqual(effects.count("shutdown"), 1)
            self.assertEqual(sum(line.startswith("reaped:") for line in effects), 1)
            results = [json.loads((root / f"result-{label}.json").read_text()) for label in ("a", "b")]
            self.assertEqual(sum(result["status"] == "eligible" for result in results), 1)
            self.assertEqual(
                sum(result["reason"] in {"runtime.concurrent-or-locked", "runtime.attempt-consumed"} for result in results),
                1,
            )
            self.assertFalse((root / ".phase21-lease").exists())
            self.assertFalse((root / ".phase21-journal.json").exists())
            self.assertFalse((root / ".phase21-original-backup").exists())
            self.assertEqual(list(root.glob(".phase21-stage-*")), [])
            self.assertEqual(destination.read_bytes() != original, True)


class RecordTests(unittest.TestCase):
    def valid_record(self) -> dict[str, object]:
        return {
            "status": "unknown",
            "reason": "unknown-demand",
            "install_calls": 0,
            "spawn_calls": 0,
            "shutdown_calls": 0,
            "restore_calls": 0,
            "rollback_verified": False,
            "signals": {signal: "not-observed" for signal in (
                "callback_readiness", "guest_progress", "title_progress", "input",
                "guest_response", "video", "visible_screen", "audio_samples", "audible_output"
            )},
        }

    def test_fixed_schema_accepts_sanitized_result(self) -> None:
        self.assertTrue(validate_record(self.valid_record()))

    def test_fixed_schema_rejects_private_fields_missing_signals_and_contradictions(self) -> None:
        invalid = []
        path = self.valid_record()
        path["private_path"] = "/private/task"
        invalid.append(path)
        digest = self.valid_record()
        digest["module_sha256"] = "a" * 64
        invalid.append(digest)
        raw = self.valid_record()
        raw["raw_log"] = "private output"
        invalid.append(raw)
        missing = self.valid_record()
        del missing["signals"]["audio_samples"]
        invalid.append(missing)
        extra_signal = self.valid_record()
        extra_signal["signals"]["raw_video"] = "observed"
        invalid.append(extra_signal)
        path_signal = self.valid_record()
        path_signal["signals"]["visible_screen"] = "/tmp/frame.png"
        invalid.append(path_signal)
        contradiction = self.valid_record()
        contradiction["reason"] = "unsupported-feature"
        invalid.append(contradiction)
        contradictory_effect = self.valid_record()
        contradictory_effect["install_calls"] = 1
        invalid.append(contradictory_effect)
        for index, record in enumerate(invalid):
            with self.subTest(record=index):
                self.assertFalse(validate_record(record))

    def v2_eligible(self, **overrides) -> dict[str, object]:
        controls = {name: "passed" for name in (
            "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
        )}
        signals = {signal: "not-observed" for signal in transaction_module.SIGNALS}
        signals["visible_screen"] = "observed"
        signals["video"] = "observed"
        signals["guest_progress"] = "observed"
        values = dict(
            stage="run",
            status="eligible",
            reason="none",
            controls=controls,
            admission_status="admitted",
            admission_reason="none",
            scene_status="eligible",
            scene_reason="none",
            areas={area: "supported" for area in AREAS},
            effects={"install": 1, "launch": 1, "shutdown": 1, "restore": 0},
            attempt_state="consumed",
            attempt_count=1,
            signals=signals,
            perceptual={"owner_confirmed": True, "screen_kind": "game-authored"},
        )
        values.update(overrides)
        return owner_module.build_observation_record(**values)

    def test_v2_record_accepts_a_valid_perceptual_object(self) -> None:
        record = self.v2_eligible()
        self.assertEqual(record["schema"], "phase25-owner-observation-v2")
        self.assertEqual(record["perceptual"], {"owner_confirmed": True, "screen_kind": "game-authored"})
        self.assertTrue(transaction_module.validate_observation_record_v2(record))
        self.assertTrue(transaction_module.validate_observation_record(record))
        self.assertFalse(transaction_module.validate_observation_record_v1(record))

    def test_v2_record_rejects_each_perceptual_invariant_violation(self) -> None:
        invisible = {signal: "not-observed" for signal in transaction_module.SIGNALS}
        invalid = []
        # owner_confirmed=true requires an observed visible screen and a game-authored screen.
        invalid.append(self.v2_eligible(signals=invisible))
        invalid.append(
            self.v2_eligible(perceptual={"owner_confirmed": True, "screen_kind": "blank"})
        )
        # screen_kind=game-authored requires an observed visible screen.
        invalid.append(
            self.v2_eligible(
                signals=invisible,
                perceptual={"owner_confirmed": False, "screen_kind": "game-authored"},
            )
        )
        # A no-launch record must be owner_confirmed=false / not-established.
        no_launch = owner_module._zero_effect_record("assess", "runtime.request-missing")
        invalid.append(dict(no_launch, perceptual={"owner_confirmed": True, "screen_kind": "not-established"}))
        invalid.append(dict(no_launch, perceptual={"owner_confirmed": False, "screen_kind": "blank"}))
        # Private or malformed perceptual values are refused by the same allowlist.
        invalid.append(dict(self.v2_eligible(), perceptual={"owner_confirmed": True, "screen_kind": "game-authored", "image": "/private"}))
        invalid.append(dict(self.v2_eligible(), perceptual={"owner_confirmed": "yes", "screen_kind": "game-authored"}))
        invalid.append(dict(self.v2_eligible(), perceptual={"owner_confirmed": True, "screen_kind": "visible"}))
        for index, record in enumerate(invalid):
            with self.subTest(record=index):
                self.assertFalse(transaction_module.validate_observation_record_v2(record))
                self.assertFalse(transaction_module.validate_observation_record(record))

    def test_consumed_attempt_zero_effect_record_is_representable_and_retry_is_rejected(self) -> None:
        controls = {name: "not-run" for name in (
            "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
        )}
        consumed = owner_module.build_observation_record(
            stage="run",
            status="blocked",
            reason="runtime.attempt-consumed",
            controls=controls,
            admission_status="not-assessed",
            admission_reason="runtime.attempt-consumed",
            scene_status="not-assessed",
            scene_reason="runtime.attempt-consumed",
            areas={area: "not-assessed" for area in AREAS},
            attempt_state="consumed",
            attempt_count=1,
        )
        self.assertTrue(transaction_module.validate_observation_record_v2(consumed))
        self.assertEqual(consumed["effects"], {"install": 0, "launch": 0, "shutdown": 0, "restore": 0})
        # A consumed attempt paired with an install or spawn is a retry and is invalid.
        for effects in (
            {"install": 1, "launch": 0, "shutdown": 0, "restore": 0},
            {"install": 0, "launch": 1, "shutdown": 0, "restore": 0},
            {"install": 1, "launch": 1, "shutdown": 1, "restore": 0},
            {"install": 2, "launch": 0, "shutdown": 0, "restore": 0},
        ):
            with self.subTest(effects=effects):
                self.assertFalse(
                    transaction_module.validate_observation_record_v2(dict(consumed, effects=effects))
                )
        # A second attempt count is not representable.
        self.assertFalse(
            transaction_module.validate_observation_record_v2(dict(consumed, attempt_count=2))
        )

    def test_archived_v1_record_verifies_unchanged_and_synthetic_v2_verifies(self) -> None:
        archive = owner_module.ARCHIVED_OBSERVATION_PATH
        before = archive.read_bytes()
        self.assertTrue(owner_module._read_only_verify())
        self.assertEqual(archive.read_bytes(), before)
        record = self.v2_eligible()
        with tempfile.TemporaryDirectory(prefix="phase25-v2-record-") as directory:
            path = Path(directory) / "25-OBSERVATION.md"
            path.write_text(owner_module.render_observation_document(record), encoding="utf-8")
            self.assertTrue(owner_module._read_only_verify(str(path)))
            invalid = dict(record, perceptual={"owner_confirmed": True, "screen_kind": "blank"})
            path.write_text(
                owner_module._JSON_PREFIX
                + json.dumps(invalid, ensure_ascii=True, sort_keys=True, indent=2)
                + "\n"
                + owner_module._JSON_SUFFIX,
                encoding="utf-8",
            )
            self.assertFalse(owner_module._read_only_verify(str(path)))


class RequestIntakeTests(unittest.TestCase):
    def owner_request(self) -> dict[str, object]:
        return {
            "version": 2,
            "locator": "/synthetic/owner-content.sfc",
            "image_revision": "owner-rev-1",
            "profile": "s0-ntsc-lorom-sram",
        }

    def pipe(self, value) -> int:
        read_fd, write_fd = os.pipe()
        os.write(write_fd, json.dumps(value).encode("utf-8"))
        os.close(write_fd)
        return read_fd

    def assert_request_refused(self, value, reason: str) -> None:
        fd = self.pipe(value)
        try:
            with self.assertRaises(owner_module.PrivateInputError) as refused:
                owner_module.read_request_fd(fd)
        finally:
            os.close(fd)
        self.assertEqual(refused.exception.reason, reason)

    def test_request_fd_accepts_only_owner_request_keys(self) -> None:
        request = self.owner_request()
        fd = self.pipe(request)
        try:
            self.assertEqual(owner_module.read_request_fd(fd), request)
        finally:
            os.close(fd)
        for key in ("evidence", "scene", "confirmation", "owner_confirmation", "confirm", "nonce"):
            with self.subTest(key=key):
                self.assert_request_refused(dict(request, **{key: []}), "runtime.request-missing")
        duplicate = (
            '{"version":2,"locator":"/synthetic/owner-content.sfc",'
            '"image_revision":"owner-rev-1","profile":"s0-ntsc-lorom-sram",'
            '"locator":"/synthetic/other.sfc"}'
        )
        read_fd, write_fd = os.pipe()
        os.write(write_fd, duplicate.encode("utf-8"))
        os.close(write_fd)
        try:
            with self.assertRaises(owner_module.PrivateInputError) as refused:
                owner_module.read_request_fd(read_fd)
        finally:
            os.close(read_fd)
        self.assertEqual(refused.exception.reason, "runtime.request-missing")
        self.assert_request_refused(dict(request, locator="relative/path.sfc"), "runtime.image-unresolved")
        self.assert_request_refused(
            dict(request, runtime={"route_expected": {"owner_pid": 0}}),
            "runtime.route-unverified",
        )

    def test_profile_is_a_required_battery_input_and_version_is_exactly_two(self) -> None:
        request = self.owner_request()
        fd = self.pipe(request)
        try:
            self.assertEqual(owner_module.read_request_fd(fd), request)
        finally:
            os.close(fd)
        # A missing profile is a fixed profile refusal, not a malformed request.
        without_profile = {key: value for key, value in request.items() if key != "profile"}
        self.assert_request_refused(without_profile, "runtime.profile-unsupported")
        for bad_profile in ("s0-pal-lorom-sram", "", "s0-ntsc-hirom", 2, None):
            with self.subTest(profile=bad_profile):
                self.assert_request_refused(dict(request, profile=bad_profile), "runtime.profile-unsupported")
        # Any version other than the integer 2 refuses as a malformed request,
        # even when the profile is the battery value.
        for bad_version in (1, 3, True, 2.0, "2"):
            with self.subTest(version=bad_version):
                self.assert_request_refused(dict(request, version=bad_version), "runtime.request-missing")

    def test_non_battery_profile_refuses_before_handoff_and_records_zero_effects(self) -> None:
        request = dict(self.owner_request(), profile="s0-pal-lorom-sram")
        read_fd = self.pipe(request)
        output = io.StringIO()
        try:
            with tempfile.TemporaryDirectory(prefix="phase26-profile-intake-") as directory:
                with (
                    patch.object(owner_module.tempfile, "gettempdir", return_value=directory),
                    patch.object(
                        owner_module, "_acquire_handoff_lock", side_effect=AssertionError("handoff reached")
                    ) as handoff,
                    patch.object(
                        owner_module, "_admission_status", side_effect=AssertionError("admission reached")
                    ),
                    patch.object(
                        owner_module, "read_owner_confirmation", side_effect=AssertionError("confirmation reached")
                    ),
                    patch.object(
                        owner_module, "run_shared_transaction", side_effect=AssertionError("transaction reached")
                    ),
                    patch.object(
                        owner_module, "spawn_direct_child", side_effect=AssertionError("spawn reached")
                    ),
                    patch.object(owner_module, "write_observation_document") as write_record,
                    patch.object(
                        owner_module.sys,
                        "argv",
                        ["phase21_owner_smoke.py", "--run", "--request-fd", str(read_fd)],
                    ),
                    contextlib.redirect_stdout(output),
                ):
                    self.assertEqual(owner_module._main(), 0)
        finally:
            os.close(read_fd)
        handoff.assert_not_called()
        record = write_record.call_args.args[0]
        self.assertTrue(transaction_module.validate_observation_record(record))
        self.assertEqual((record["status"], record["decision_reason"]), ("blocked", "runtime.profile-unsupported"))
        self.assertEqual(record["effects"], {"install": 0, "launch": 0, "shutdown": 0, "restore": 0})
        self.assertEqual((record["attempt_state"], record["attempt_count"]), ("not-started", 0))
        self.assertEqual(output.getvalue(), "PHASE21 RUN status=blocked reason=runtime.profile-unsupported\n")

    def test_admission_profile_is_compared_with_the_request_profile_not_coerced(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase26-profile-binding-") as directory:
            root = Path(directory) / "task"
            identities = make_receipts(root)
            # A request-bound identity without the profile can never be admitted.
            missing = {key: value for key, value in identities.items() if key != "profile"}
            self.assertEqual(evaluate_receipts(root, missing)["reason"], "scene-receipt-invalid")
            # A non-battery admission profile is a mismatch, not a coercion into
            # the request profile.
            (root / "admission.tsv").write_text(
                "profile\ts0-pal-lorom\nsram-bytes\t8192\nbus-records\t0\ndma-bytes\t0\ndecision\tadmitted\n",
                encoding="utf-8",
            )
            result = evaluate_receipts(root, identities)
            self.assertEqual((result["decision"], result["reason"]), ("invalid", "scene-receipt-invalid"))

    def test_agent_synthesized_request_without_confirmation_is_refused_before_effects(self) -> None:
        request = self.owner_request()
        read_fd = self.pipe(request)
        output = io.StringIO()
        try:
            with tempfile.TemporaryDirectory(prefix="phase25-request-intake-") as directory:
                with (
                    patch.object(owner_module.tempfile, "gettempdir", return_value=directory),
                    patch.object(
                        owner_module,
                        "read_owner_confirmation",
                        side_effect=owner_module.PrivateInputError("runtime.request-missing"),
                    ) as confirmation,
                    patch.object(
                        owner_module, "_assess", side_effect=AssertionError("admission reached")
                    ) as assess,
                    patch.object(
                        owner_module, "spawn_direct_child", side_effect=AssertionError("spawn reached")
                    ) as spawn,
                    patch.object(
                        owner_module.os, "replace", side_effect=AssertionError("install reached")
                    ) as replace,
                    patch.object(owner_module, "write_observation_document") as write_record,
                    patch.object(
                        owner_module.sys,
                        "argv",
                        ["phase21_owner_smoke.py", "--assess", "--request-fd", str(read_fd)],
                    ),
                    contextlib.redirect_stdout(output),
                ):
                    self.assertEqual(owner_module._main(), 0)
        finally:
            os.close(read_fd)
        record = write_record.call_args.args[0]
        self.assertEqual(record["schema"], "phase25-owner-observation-v2")
        self.assertEqual((record["status"], record["decision_reason"]), ("blocked", "runtime.request-missing"))
        self.assertEqual(record["effects"], {"install": 0, "launch": 0, "shutdown": 0, "restore": 0})
        self.assertEqual(record["attempt_count"], 0)
        self.assertEqual(record["perceptual"], {"owner_confirmed": False, "screen_kind": "not-established"})
        self.assertEqual(confirmation.call_args.kwargs, {})
        assess.assert_not_called()
        spawn.assert_not_called()
        replace.assert_not_called()
        self.assertEqual(output.getvalue(), "PHASE21 ASSESS status=blocked reason=runtime.request-missing\n")

    def test_synthetic_owner_confirmation_is_a_test_only_seam_and_reaches_admission(self) -> None:
        request = self.owner_request()
        read_fd = self.pipe(request)
        sentinel = owner_module._zero_effect_record("assess", "runtime.request-missing")
        real_reader = owner_module.read_owner_confirmation

        def synthetic_confirmation(**kwargs):
            self.assertEqual(kwargs, {})
            return real_reader(confirmation_source=lambda phrase: phrase)

        try:
            with tempfile.TemporaryDirectory(prefix="phase25-request-confirmed-") as directory:
                with (
                    patch.object(owner_module.tempfile, "gettempdir", return_value=directory),
                    patch.object(
                        owner_module, "read_owner_confirmation", side_effect=synthetic_confirmation
                    ) as confirmation,
                    patch.object(owner_module, "_assess", return_value=sentinel) as assess,
                    patch.object(owner_module, "write_observation_document") as write_record,
                    patch.object(
                        owner_module.sys,
                        "argv",
                        ["phase21_owner_smoke.py", "--assess", "--request-fd", str(read_fd)],
                    ),
                    contextlib.redirect_stdout(io.StringIO()),
                ):
                    self.assertEqual(owner_module._main(), 0)
        finally:
            os.close(read_fd)
        self.assertEqual(confirmation.call_count, 1)
        self.assertEqual(assess.call_count, 1)
        self.assertEqual(assess.call_args.args[0], request)
        self.assertIsNone(assess.call_args.kwargs["evidence"])
        self.assertEqual(write_record.call_args.args[0], sentinel)

    def test_production_path_and_request_fd_reject_confirmation_material(self) -> None:
        source = inspect.getsource(owner_module._main)
        self.assertNotIn("confirmation_source", source)
        self.assertNotIn("environ", source)
        with patch.object(
            owner_module,
            "_open_controlling_terminal",
            side_effect=owner_module.PrivateInputError("runtime.request-missing"),
        ):
            with self.assertRaises(owner_module.PrivateInputError) as missing:
                owner_module.read_owner_confirmation()
        self.assertEqual(missing.exception.reason, "runtime.request-missing")
        with self.assertRaises(owner_module.PrivateInputError) as mismatched:
            owner_module.read_owner_confirmation(confirmation_source=lambda phrase: "not-the-phrase")
        self.assertEqual(mismatched.exception.reason, "runtime.request-missing")
        self.assertTrue(owner_module.read_owner_confirmation(confirmation_source=lambda phrase: phrase))

    def test_bad_evidence_manifest_emits_only_the_fixed_reasons(self) -> None:
        scene = [
            {"area": area, "disposition": "supported", "demand": "d", "support": "s"}
            for area in AREAS
        ]
        for value in (
            {"evidence": [], "scene": scene, "unknown": True},
            {"evidence": []},
            {"evidence": [], "scene": []},
            {"evidence": "not-a-list", "scene": scene},
        ):
            fd = self.pipe(value)
            try:
                with self.assertRaises(owner_module.PrivateInputError) as refused:
                    owner_module.read_evidence_fd(fd)
            finally:
                os.close(fd)
            self.assertEqual(refused.exception.reason, "scene-receipt-invalid")
        read_fd, write_fd = os.pipe()
        os.write(write_fd, b'{"evidence":[],"scene":[],"evidence":[]}')
        os.close(write_fd)
        try:
            with self.assertRaises(owner_module.PrivateInputError) as duplicate:
                owner_module.read_evidence_fd(read_fd)
        finally:
            os.close(read_fd)
        self.assertEqual(duplicate.exception.reason, "scene-receipt-invalid")

        with tempfile.TemporaryDirectory(prefix="phase25-stale-evidence-") as directory:
            model_root = Path(directory) / "model"
            (model_root / "synthetic").mkdir(parents=True)
            source = model_root / "synthetic/model.md"
            source.write_bytes(b"line1\nline2\n")
            scratch = Path(directory) / "scratch"
            scratch.mkdir(mode=0o700)
            manifest = {
                "evidence": [
                    {
                        "id": "model-1",
                        "role": "model",
                        "source_path": "synthetic/model.md",
                        "source_identity": "0" * 64,
                        "start": 1,
                        "end": 2,
                        "locator": "model@synthetic/model.md:1-2",
                    }
                ],
                "scene": scene,
            }
            identities = {
                "image_revision": "owner-rev-1",
                "image_identity": "a" * 64,
                "model_revision": "model@" + "c" * 40,
            }

            def git_run(argv, **_kwargs):
                if argv[:2] == ["git", "ls-files"]:
                    return SimpleNamespace(returncode=0, stdout=b"synthetic/model.md\n")
                if argv[:2] == ["git", "show"]:
                    return SimpleNamespace(returncode=0, stdout=b"line1\nline2\n")
                raise AssertionError(f"unexpected synthetic git request: {argv!r}")

            with (
                patch.object(owner_module, "REPO_ROOT", model_root),
                patch.object(owner_module.subprocess, "run", side_effect=git_run),
            ):
                with self.assertRaises(owner_module.PrivateInputError) as stale:
                    owner_module._request_scene_receipts(scratch, manifest, identities)
            self.assertEqual(stale.exception.reason, "scene-evidence-stale")


class NoLaunchTests(unittest.TestCase):
    """Controls for the fail-closed ``runtime.request-missing`` no-launch path."""

    def test_run_no_launch_writes_zero_effect_request_missing_record(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase26-no-launch-") as directory:
            path = Path(directory) / "26-OBSERVATION.md"
            record = owner_module.run_no_launch("assess", path)
            self.assertTrue(transaction_module.validate_observation_record_v2(record))
            self.assertEqual(record["schema"], "phase25-owner-observation-v2")
            self.assertEqual(record["decision_reason"], "runtime.request-missing")
            self.assertEqual(record["effects"], {"install": 0, "launch": 0, "shutdown": 0, "restore": 0})
            self.assertEqual((record["attempt_state"], record["attempt_count"]), ("not-started", 0))
            self.assertTrue(all(value == "not-run" for value in record["controls"].values()))
            self.assertTrue(all(value == 0 for value in record["timings_ms"].values()))
            self.assertTrue(all(record["cleanup"].values()))
            self.assertTrue(all(value == "not-observed" for value in record["signals"].values()))
            self.assertEqual(
                record["perceptual"], {"owner_confirmed": False, "screen_kind": "not-established"}
            )
            # The record path is the only file the no-launch write creates.
            self.assertEqual([entry.name for entry in Path(directory).iterdir()], [path.name])
            self.assertTrue(owner_module._read_only_verify(str(path)))

    def test_no_request_cli_short_circuits_before_any_owner_effect(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase26-no-request-cli-") as directory:
            path = Path(directory) / "26-OBSERVATION.md"
            output = io.StringIO()
            with (
                patch.object(owner_module, "_acquire_handoff_lock", side_effect=AssertionError("handoff reached")),
                patch.object(owner_module, "create_private_root", side_effect=AssertionError("private root reached")),
                patch.object(owner_module, "_admission_status", side_effect=AssertionError("admission reached")),
                patch.object(owner_module, "run_shared_transaction", side_effect=AssertionError("transaction reached")),
                patch.object(owner_module, "read_owner_confirmation", side_effect=AssertionError("confirmation reached")),
                patch.object(owner_module, "_assess", side_effect=AssertionError("assess reached")),
                patch.object(
                    owner_module.sys,
                    "argv",
                    ["phase21_owner_smoke.py", "--assess", "--record-path", str(path)],
                ),
                contextlib.redirect_stdout(output),
            ):
                self.assertEqual(owner_module._main(), 0)
            self.assertEqual(
                output.getvalue(), "PHASE21 ASSESS status=blocked reason=runtime.request-missing\n"
            )
            self.assertTrue(path.is_file())
            self.assertEqual([entry.name for entry in Path(directory).iterdir()], [path.name])

    def test_no_request_run_short_circuits_before_handoff(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase26-no-request-run-") as directory:
            path = Path(directory) / "26-OBSERVATION.md"
            output = io.StringIO()
            with (
                patch.object(owner_module, "_acquire_handoff_lock", side_effect=AssertionError("handoff reached")),
                patch.object(owner_module, "run_shared_transaction", side_effect=AssertionError("transaction reached")),
                patch.object(owner_module, "read_owner_confirmation", side_effect=AssertionError("confirmation reached")),
                patch.object(owner_module, "_assess", side_effect=AssertionError("assess reached")),
                patch.object(
                    owner_module.sys,
                    "argv",
                    ["phase21_owner_smoke.py", "--run", "--record-path", str(path)],
                ),
                contextlib.redirect_stdout(output),
            ):
                self.assertEqual(owner_module._main(), 0)
            self.assertEqual(
                output.getvalue(), "PHASE21 RUN status=blocked reason=runtime.request-missing\n"
            )
            self.assertTrue(path.is_file())

    def test_record_path_is_rejected_with_verify_record(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase26-record-path-verify-") as directory:
            path = Path(directory) / "26-OBSERVATION.md"
            with patch.object(
                owner_module.sys,
                "argv",
                ["phase21_owner_smoke.py", "--verify-record", "--record-path", str(path)],
            ):
                self.assertEqual(owner_module._main(), 2)


    def test_mutations_with_any_effect_or_confirmation_are_rejected(self) -> None:
        base = owner_module._zero_effect_record("assess", "runtime.request-missing")
        self.assertTrue(transaction_module.validate_observation_record_v2(base))
        mutations = (
            {"effects": dict(base["effects"], install=1)},
            {"effects": dict(base["effects"], launch=1)},
            {"effects": dict(base["effects"], restore=1)},
            {"attempt_count": 1},
            {"perceptual": {"owner_confirmed": True, "screen_kind": "game-authored"}},
            {"perceptual": {"owner_confirmed": False, "screen_kind": "game-authored"}},
            {"admission": {"status": "admitted", "reason": "none"}},
            {"scene": {"status": "eligible", "reason": "none"}},
        )
        for mutation in mutations:
            with self.subTest(mutation=mutation):
                self.assertFalse(
                    transaction_module.validate_observation_record_v2(dict(base, **mutation))
                )

    def test_record_rejects_private_keys_and_signal_set_changes(self) -> None:
        base = owner_module._zero_effect_record("assess", "runtime.request-missing")
        for extra in (
            {"image_sha256": "a" * 64},
            {"image_path": "/private/content.sfc"},
            {"backup_name": "module.bak"},
        ):
            with self.subTest(extra=extra):
                self.assertFalse(
                    transaction_module.validate_observation_record_v2(dict(base, **extra))
                )
        missing_signal = dict(
            base, signals={key: value for key, value in base["signals"].items() if key != "video"}
        )
        self.assertFalse(transaction_module.validate_observation_record_v2(missing_signal))
        extra_signal = dict(base, signals=dict(base["signals"], unknown="not-observed"))
        self.assertFalse(transaction_module.validate_observation_record_v2(extra_signal))

    def test_no_launch_opens_only_the_task_owned_record_path(self) -> None:
        opened: list[str] = []
        active = {"on": False}

        def audit(event: str, args: tuple[object, ...]) -> None:
            if not active["on"] or event not in {"open", "os.open"} or not args:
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
                opened.append(os.path.realpath(value))
            except (OSError, RuntimeError):
                return

        sys.addaudithook(audit)
        with tempfile.TemporaryDirectory(prefix="phase26-no-launch-audit-") as directory:
            root = os.path.realpath(directory)
            path = Path(directory) / "26-OBSERVATION.md"
            active["on"] = True
            try:
                owner_module.run_no_launch("assess", path)
            finally:
                active["on"] = False
            self.assertTrue(opened, "the audit did not observe any open")
            for candidate in opened:
                with self.subTest(candidate=candidate):
                    self.assertTrue(
                        candidate == root or candidate.startswith(root + os.sep),
                        f"no-launch opened a path outside task scratch: {candidate}",
                    )

    def test_tracked_record_carries_no_forbidden_value_class(self) -> None:
        # The v1.5 milestone archive moved the tracked Phase 26 record; read the archived copy when the
        # unarchived write default is absent (mirrors the v1.3 ARCHIVED_OBSERVATION_PATH handling).
        path = owner_module.OBSERVATION_PATH
        if not path.exists():
            path = owner_module.ARCHIVED_PHASE26_OBSERVATION_PATH
        text = path.read_text(encoding="utf-8", errors="strict")
        self.assertIsNone(re.search(r"[0-9a-fA-F]{64}", text), "a 64-hex identity value leaked")
        record = owner_module.read_observation_document(path)
        self.assertIsNotNone(record)
        allowed = {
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
            "perceptual",
        }
        self.assertEqual(set(record), allowed)
        for key, value in record.items():
            if isinstance(value, str):
                self.assertFalse(value.startswith("/"), f"{key} carries an absolute path")


class OwnerSmokeBridgeTests(unittest.TestCase):
    def test_atomic_cleanup_journal_publication_preserves_a_valid_record_at_each_boundary(self) -> None:
        events = (
            "before-write",
            "after-write",
            "after-file-fsync",
            "before-replace",
            "after-replace",
            "after-dir-fsync",
        )
        for event in events:
            with self.subTest(boundary=event), tempfile.TemporaryDirectory(
                prefix="phase21-atomic-cleanup-journal-"
            ) as directory:
                parent = Path(directory)
                parent_fd = os.open(parent, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
                binding_name = ".synthetic.phase21-cleanup.json"
                prior_record = {"phase": "prior-valid"}
                next_record = {"phase": "next-valid"}
                binding_path = parent / binding_name
                binding_path.write_text(json.dumps(prior_record), encoding="utf-8")
                binding_path.chmod(0o600)
                original_info = binding_path.stat(follow_symlinks=False)
                identity: list[tuple[int, int] | None] = [(original_info.st_dev, original_info.st_ino)]
                fcntl.flock(parent_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)

                def inject(boundary: str) -> None:
                    if boundary == f"cleanup-journal-next-valid-{event}":
                        raise OSError(getattr(os, "EIO", 5), "synthetic journal publication failure")

                try:
                    with self.assertRaises(OSError):
                        owner_module._write_cleanup_binding(
                            parent_fd,
                            binding_name,
                            identity,
                            next_record,
                            boundary=inject,
                        )
                    persisted = json.loads(binding_path.read_text(encoding="utf-8"))
                    expected = next_record if event in {"after-replace", "after-dir-fsync"} else prior_record
                    self.assertEqual(persisted, expected)
                    self.assertEqual(list(parent.iterdir()), [binding_path], "temporary journal names must not be mistaken for state")
                    self.assertEqual(identity[0] == (original_info.st_dev, original_info.st_ino), event not in {"after-replace", "after-dir-fsync"})
                finally:
                    fcntl.flock(parent_fd, fcntl.LOCK_UN)
                    os.close(parent_fd)

    def test_atomic_journal_faults_remain_restartable_at_each_publish_boundary(self) -> None:
        events = (
            "before-write",
            "after-write",
            "after-file-fsync",
            "before-replace",
            "after-replace",
            "after-dir-fsync",
        )
        for event in events:
            with self.subTest(boundary=event), tempfile.TemporaryDirectory(
                prefix="phase21-atomic-journal-restart-"
            ) as directory:
                parent = Path(directory).resolve(strict=True)
                root_binding: dict[str, object] = {}
                root = owner_module.create_private_root(parent, root_binding=root_binding)
                root_name = str(root_binding["name"])
                sidecar = parent / f".{root_name}.phase21-cleanup.json"

                def interrupt(boundary: str) -> None:
                    if boundary == f"cleanup-journal-renamed-{event}":
                        raise OSError(getattr(os, "EIO", 5), "synthetic atomic journal fault")

                self.assertFalse(owner_module._safe_remove_root(root, binding=root_binding, boundary=interrupt))
                self.assertTrue(sidecar.is_file(), "the last cleanup record must remain discoverable")
                persisted = json.loads(sidecar.read_text(encoding="utf-8"))
                self.assertTrue(owner_module._valid_cleanup_binding(persisted, root_name))
                owner_module._close_root_binding(root_binding)

                recovered_binding: dict[str, object] = {}
                recovered_root = owner_module.create_private_root(parent, root_binding=recovered_binding)
                self.assertFalse(root.exists(), "startup recovery must finish the exact interrupted root cleanup")
                self.assertFalse(sidecar.exists(), "startup recovery must remove the completed binding")
                self.assertTrue(owner_module._safe_remove_root(recovered_root, binding=recovered_binding))
                owner_module._close_root_binding(recovered_binding)

    def test_private_root_and_handoff_store_fail_closed_on_acl_changes(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-private-acl-") as directory:
            parent = Path(directory).resolve(strict=True)
            with patch.object(transaction_module, "_native_directory_acl_present", return_value=False):
                root_binding: dict[str, object] = {}
                root = owner_module.create_private_root(parent, root_binding=root_binding)
                self.assertTrue((root / "phase21-owner").is_file())
                with patch.object(transaction_module, "_native_directory_acl_present", return_value=True):
                    self.assertFalse(owner_module._safe_remove_root(root, binding=root_binding))
                    self.assertTrue(root.exists(), "ACL refusal must preserve private recovery data")
                self.assertTrue(owner_module._safe_remove_root(root, binding=root_binding))
                owner_module._close_root_binding(root_binding)

            for acl_source in (
                patch.object(transaction_module, "_native_directory_acl_present", return_value=True),
                patch.object(
                    transaction_module,
                    "_native_directory_acl_present",
                    side_effect=OSError(getattr(os, "EIO", 5), "synthetic ACL unreadable"),
                ),
            ):
                with acl_source, self.assertRaises(owner_module.PrivateInputError):
                    owner_module.create_private_root(parent, root_binding={})
                self.assertFalse(any(path.name.startswith("superfriendo-phase21-owner-") for path in parent.iterdir()))

            state = {"mutating": False}
            check_private = owner_module._check_private_directory

            def dynamic_acl(_fd: int) -> bool:
                return state["mutating"]

            def mutate_after_root_pin(path_value, identity, fd):
                check_private(path_value, identity, fd)
                if Path(path_value).name.startswith("superfriendo-phase21-owner-"):
                    state["mutating"] = True

            with (
                patch.object(transaction_module, "_native_directory_acl_present", side_effect=dynamic_acl),
                patch.object(owner_module, "_check_private_directory", side_effect=mutate_after_root_pin),
                self.assertRaises(owner_module.PrivateInputError),
            ):
                owner_module.create_private_root(parent, root_binding={})
            retained = [path for path in parent.iterdir() if path.name.startswith("superfriendo-phase21-owner-")]
            self.assertEqual(len(retained), 1, "cleanup must preserve a root whose ACL state changed")
            state["mutating"] = False
            self.assertEqual(list(retained[0].iterdir()), [])
            retained[0].rmdir()

            with patch.object(transaction_module, "_native_directory_acl_present", return_value=False):
                store = owner_module._owner_handoff_store(parent)
                identity, store_fd = owner_module._validate_handoff_directory(store)
                try:
                    owner_module._check_private_directory(store, identity, store_fd)
                finally:
                    os.close(store_fd)
            try:
                for acl_source in (
                    patch.object(transaction_module, "_native_directory_acl_present", return_value=True),
                    patch.object(
                        transaction_module,
                        "_native_directory_acl_present",
                        side_effect=OSError(getattr(os, "EIO", 5), "synthetic ACL unreadable"),
                    ),
                ):
                    with acl_source, self.assertRaises(owner_module.PrivateInputError):
                        owner_module._validate_handoff_directory(store)
            finally:
                shutil.rmtree(store)

    def test_root_cleanup_restores_replaced_symlink_without_touching_target_task_root(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-root-cleanup-symlink-race-") as directory:
            parent = Path(directory).resolve(strict=True)
            first_parent = parent / "first"
            second_parent = parent / "second"
            first_parent.mkdir(mode=0o700)
            second_parent.mkdir(mode=0o700)
            first_binding: dict[str, object] = {}
            second_binding: dict[str, object] = {}
            first = owner_module.create_private_root(first_parent, root_binding=first_binding)
            second = owner_module.create_private_root(second_parent, root_binding=second_binding)
            lease = second / ".phase21-lease"
            lease.mkdir(mode=0o700)
            (lease / "owner").write_text("synthetic-live-lease\n", encoding="ascii")
            (lease / "owner").chmod(0o600)
            journal = second / ".phase21-journal.json"
            journal.write_bytes(b"synthetic recovery journal")
            journal.chmod(0o600)
            backup = second / ".phase21-original-backup"
            backup.write_bytes(b"synthetic exact backup")
            backup.chmod(0o600)
            before = {
                "marker": (second / "phase21-owner").read_bytes(),
                "lease": (lease / "owner").read_bytes(),
                "journal": journal.read_bytes(),
                "backup": backup.read_bytes(),
            }

            def replace_registered_root(boundary: str) -> None:
                if boundary != "before-root-quarantine":
                    return
                (first / "phase21-owner").unlink()
                first.rmdir()
                first.symlink_to(second, target_is_directory=True)

            try:
                self.assertFalse(
                    owner_module._safe_remove_root(
                        first,
                        binding=first_binding,
                        boundary=replace_registered_root,
                    )
                )
                self.assertTrue(first.is_symlink(), "the replacement entry must be restored without following it")
                self.assertEqual((second / "phase21-owner").read_bytes(), before["marker"])
                self.assertEqual((lease / "owner").read_bytes(), before["lease"])
                self.assertEqual(journal.read_bytes(), before["journal"])
                self.assertEqual(backup.read_bytes(), before["backup"])
            finally:
                owner_module._close_root_binding(first_binding)
                owner_module._close_root_binding(second_binding)

    def test_quarantine_swap_does_not_traverse_replacement_task_root(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-quarantine-swap-") as directory:
            parent = Path(directory).resolve(strict=True)
            first_parent = parent / "first"
            second_parent = parent / "second"
            first_parent.mkdir(mode=0o700)
            second_parent.mkdir(mode=0o700)
            first_binding: dict[str, object] = {}
            second_binding: dict[str, object] = {}
            first = owner_module.create_private_root(first_parent, root_binding=first_binding)
            second = owner_module.create_private_root(second_parent, root_binding=second_binding)
            first_payload = first / "task-owned.txt"
            first_payload.write_text("task-owned", encoding="ascii")
            first_payload.chmod(0o600)
            lease = second / ".phase21-lease"
            lease.mkdir(mode=0o700)
            (lease / "owner").write_text("synthetic-live-lease\n", encoding="ascii")
            (lease / "owner").chmod(0o600)
            journal = second / ".phase21-journal.json"
            journal.write_bytes(b"synthetic journal")
            journal.chmod(0o600)
            backup = second / ".phase21-original-backup"
            backup.write_bytes(b"synthetic backup")
            backup.chmod(0o600)
            before = {
                "marker": (second / "phase21-owner").read_bytes(),
                "lease": (lease / "owner").read_bytes(),
                "journal": journal.read_bytes(),
                "backup": backup.read_bytes(),
            }
            moved_original = first_parent / "synthetic-original-root"

            def replace_quarantine(boundary: str) -> None:
                if boundary != "after-root-quarantine":
                    return
                cleanup_record = first_binding["cleanup_record"]
                quarantine = first_parent / str(cleanup_record["quarantine_name"])
                quarantine.rename(moved_original)
                quarantine.symlink_to(second, target_is_directory=True)

            try:
                self.assertFalse(
                    owner_module._safe_remove_root(
                        first,
                        binding=first_binding,
                        boundary=replace_quarantine,
                    )
                )
                cleanup_record = first_binding["cleanup_record"]
                quarantine = first_parent / str(cleanup_record["quarantine_name"])
                self.assertTrue(quarantine.is_symlink())
                self.assertEqual((second / "phase21-owner").read_bytes(), before["marker"])
                self.assertEqual((lease / "owner").read_bytes(), before["lease"])
                self.assertEqual(journal.read_bytes(), before["journal"])
                self.assertEqual(backup.read_bytes(), before["backup"])
                self.assertTrue(
                    (moved_original / "phase21-owner").exists(),
                    "a renamed pinned root must be preserved when the quarantine entry is substituted",
                )
            finally:
                owner_module._close_root_binding(first_binding)
                owner_module._close_root_binding(second_binding)

    def test_persisted_root_cleanup_recovers_interruptions_at_each_boundary(self) -> None:
        for interrupted_at in (
            "after-cleanup-binding-persisted",
            "after-root-quarantine-rename",
            "after-root-quarantine-bookkeeping",
            "after-root-removal-bookkeeping",
            "after-private-file-unlink",
            "before-root-rmdir",
            "after-root-rmdir",
        ):
            with self.subTest(boundary=interrupted_at), tempfile.TemporaryDirectory(
                prefix="phase21-root-cleanup-recovery-"
            ) as directory:
                parent = Path(directory).resolve(strict=True)
                root_binding: dict[str, object] = {}
                root = owner_module.create_private_root(parent, root_binding=root_binding)
                (root / "synthetic-payload.txt").write_text("task-owned", encoding="ascii")
                (root / "synthetic-payload.txt").chmod(0o600)
                binding_name = f".{root_binding['name']}.phase21-cleanup.json"

                def interrupt(boundary: str) -> None:
                    if boundary == interrupted_at:
                        raise KeyboardInterrupt

                self.assertFalse(
                    owner_module._safe_remove_root(
                        root,
                        binding=root_binding,
                        boundary=interrupt,
                    )
                )
                self.assertTrue((parent / binding_name).is_file())
                owner_module._close_root_binding(root_binding)

                recovered_binding: dict[str, object] = {}
                recovered_root = owner_module.create_private_root(parent, root_binding=recovered_binding)
                self.assertFalse(root.exists(), "startup recovery must finish the interrupted task-owned cleanup")
                self.assertFalse((parent / binding_name).exists(), "cleanup is not complete while its binding remains")
                self.assertEqual(
                    len([path for path in parent.iterdir() if path.name.startswith("superfriendo-phase21-owner-")]),
                    1,
                )
                self.assertTrue(owner_module._safe_remove_root(recovered_root, binding=recovered_binding))
                owner_module._close_root_binding(recovered_binding)

    def test_initial_journal_faults_keep_roots_discoverable_and_block_or_recover(self) -> None:
        boundaries = (
            "cleanup-journal-active-before-write",
            "cleanup-journal-active-after-write",
            "cleanup-journal-active-after-file-fsync",
            "cleanup-journal-active-before-replace",
            "cleanup-journal-active-after-replace",
            "cleanup-journal-active-after-dir-fsync",
            "after-cleanup-sidecar-initial-write",
            "after-cleanup-sidecar-open",
            "after-cleanup-sidecar-lock",
            "after-cleanup-sidecar-fstat",
        )
        for interrupted_at in boundaries:
            for fault_kind in ("interrupt", "io"):
                with self.subTest(boundary=interrupted_at, fault=fault_kind), tempfile.TemporaryDirectory(
                    prefix="phase21-sidecar-setup-fault-"
                ) as directory:
                    parent = Path(directory).resolve(strict=True)
                    root_binding: dict[str, object] = {}
                    intended_roots: list[Path] = []

                    def register(path: Path) -> None:
                        intended_roots.append(path)

                    def inject(boundary: str) -> None:
                        if boundary != interrupted_at:
                            return
                        if fault_kind == "interrupt":
                            raise KeyboardInterrupt
                        raise OSError(getattr(os, "EIO", 5), "synthetic initial journal failure")

                    try:
                        owner_module.create_private_root(
                            parent,
                            on_register=register,
                            boundary=inject,
                            root_binding=root_binding,
                        )
                        self.fail("injected initial-journal failure did not interrupt root creation")
                    except KeyboardInterrupt:
                        if fault_kind != "interrupt":
                            raise
                    except owner_module.PrivateInputError:
                        if fault_kind != "io":
                            raise

                    self.assertEqual(len(intended_roots), 1)
                    root = intended_roots[0]
                    root_name = root.name
                    sidecar = parent / f".{root_name}.phase21-cleanup.json"
                    self.assertTrue(root.exists(), "failed binding setup must preserve its registered private root")
                    self.assertEqual(
                        (root / "phase21-owner").read_bytes(),
                        (owner_module.OWNER_MARKER + "\n").encode("utf-8"),
                    )
                    if sidecar.exists():
                        payload = json.loads(sidecar.read_text(encoding="utf-8"))
                        self.assertTrue(owner_module._valid_cleanup_binding(payload, root_name))

                    if interrupted_at in {
                        "cleanup-journal-active-after-replace",
                        "cleanup-journal-active-after-dir-fsync",
                        "after-cleanup-sidecar-initial-write",
                        "after-cleanup-sidecar-open",
                        "after-cleanup-sidecar-lock",
                        "after-cleanup-sidecar-fstat",
                    }:
                        recovered_binding: dict[str, object] = {}
                        recovered_root = owner_module.create_private_root(parent, root_binding=recovered_binding)
                        self.assertFalse(root.exists(), "a fully published active journal is restartable")
                        self.assertFalse(sidecar.exists(), "startup recovery must durably finish the stale root cleanup")
                        self.assertTrue(owner_module._safe_remove_root(recovered_root, binding=recovered_binding))
                        owner_module._close_root_binding(recovered_binding)
                    else:
                        with self.assertRaises(owner_module.PrivateInputError):
                            owner_module.create_private_root(parent, root_binding={})
                        self.assertTrue(root.exists(), "an unbound marker root remains a visible blocker")

    def test_failed_temporary_journal_removal_leaves_a_visible_blocker(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-journal-temp-blocker-") as directory:
            parent = Path(directory).resolve(strict=True)
            intended_roots: list[Path] = []
            real_unlink = os.unlink

            def fail_temp_unlink(path, *args, **kwargs):
                if isinstance(path, str) and ".phase21-cleanup.json.tmp-" in path:
                    raise OSError(getattr(os, "EIO", 5), "synthetic temp removal failure")
                return real_unlink(path, *args, **kwargs)

            def interrupt(boundary: str) -> None:
                if boundary == "cleanup-journal-active-after-write":
                    raise OSError(getattr(os, "EIO", 5), "synthetic initial write failure")

            try:
                with patch.object(owner_module.os, "unlink", side_effect=fail_temp_unlink):
                    with self.assertRaises(owner_module.PrivateInputError):
                        owner_module.create_private_root(
                            parent,
                            on_register=intended_roots.append,
                            boundary=interrupt,
                            root_binding={},
                        )
            finally:
                # TemporaryDirectory owns these synthetic paths; unpatch before its teardown.
                pass
            self.assertEqual(len(intended_roots), 1)
            root = intended_roots[0]
            self.assertTrue(root.exists())
            self.assertTrue((root / "phase21-owner").is_file())
            self.assertTrue(any(".phase21-cleanup.json.tmp-" in entry.name for entry in parent.iterdir()))
            with self.assertRaises(owner_module.PrivateInputError):
                owner_module.create_private_root(parent, root_binding={})
            self.assertTrue(root.exists(), "startup must preserve the exact root behind the blocking temp name")

    def test_assessment_blocks_on_an_unbound_exact_owner_marker(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-unbound-marker-assessment-") as directory:
            parent = Path(directory).resolve(strict=True)
            root = parent / f"superfriendo-phase21-owner-{os.getpid()}-{'c' * 32}"
            root.mkdir(mode=0o700)
            marker = root / "phase21-owner"
            marker.write_text(owner_module.OWNER_MARKER + "\n", encoding="utf-8")
            marker.chmod(0o600)
            retained_runner = unittest.mock.Mock()

            with (
                patch.object(owner_module.tempfile, "gettempdir", return_value=str(parent)),
                patch.object(owner_module, "run_retained_controls", retained_runner),
            ):
                record = owner_module._assess(None, stage="assess")

            self.assertEqual(
                (record["status"], record["decision_reason"]),
                ("rollback-blocked", "runtime.rollback-incomplete"),
            )
            self.assertFalse(record["cleanup"]["scratch_removed"])
            self.assertFalse(record["cleanup"]["staging_removed"])
            self.assertEqual(marker.read_text(encoding="utf-8"), owner_module.OWNER_MARKER + "\n")
            self.assertEqual([entry.name for entry in parent.iterdir()], [root.name])
            retained_runner.assert_not_called()

    def test_startup_recovers_empty_fixed_prefix_root_left_before_marker_creation(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-empty-orphan-recovery-") as directory:
            parent = Path(directory).resolve(strict=True)
            orphan = parent / f"superfriendo-phase21-owner-{os.getpid()}-{'d' * 32}"
            orphan.mkdir(mode=0o700)

            root_binding: dict[str, object] = {}
            root = owner_module.create_private_root(parent, root_binding=root_binding)

            self.assertFalse(orphan.exists(), "restart must remove only the verified empty pre-marker root")
            self.assertTrue((root / "phase21-owner").is_file())
            self.assertTrue(owner_module._safe_remove_root(root, binding=root_binding))
            owner_module._close_root_binding(root_binding)

    def test_startup_orphan_interrupt_preserves_accurate_cleanup_result(self) -> None:
        cases = (
            (
                "after-startup-orphan-root-rmdir-before-parent-fsync",
                ("rollback-blocked", "runtime.rollback-incomplete"),
                False,
            ),
            (
                "after-startup-cleanup-resolved",
                ("blocked", "runtime.cancelled"),
                True,
            ),
        )
        for target_boundary, expected_result, expected_cleanup in cases:
            with self.subTest(boundary=target_boundary), tempfile.TemporaryDirectory(
                prefix="phase21-startup-orphan-interrupt-"
            ) as directory:
                parent = Path(directory).resolve(strict=True)
                orphan = parent / f"superfriendo-phase21-owner-{os.getpid()}-{'f' * 32}"
                orphan.mkdir(mode=0o700)
                retained_runner = unittest.mock.Mock()

                def interrupt_at_boundary(name: str) -> None:
                    if name == target_boundary:
                        raise KeyboardInterrupt

                with (
                    patch.object(owner_module.tempfile, "gettempdir", return_value=str(parent)),
                    patch.object(owner_module, "run_retained_controls", retained_runner),
                ):
                    record = owner_module._assess(
                        None,
                        stage="assess",
                        setup_boundary=interrupt_at_boundary,
                    )

                self.assertEqual(
                    (record["status"], record["decision_reason"]),
                    expected_result,
                )
                self.assertEqual(record["cleanup"]["scratch_removed"], expected_cleanup)
                self.assertEqual(record["cleanup"]["staging_removed"], expected_cleanup)
                self.assertEqual(list(parent.iterdir()), [])
                retained_runner.assert_not_called()

    def test_unbound_nonempty_fixed_prefix_root_without_marker_is_preserved(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-nonempty-orphan-root-") as directory:
            parent = Path(directory).resolve(strict=True)
            orphan = parent / f"superfriendo-phase21-owner-{os.getpid()}-{'e' * 32}"
            orphan.mkdir(mode=0o700)
            payload = orphan / "synthetic-payload"
            payload.write_text("task-owned recovery content", encoding="ascii")
            payload.chmod(0o600)

            with self.assertRaises(owner_module.PrivateInputError):
                owner_module.create_private_root(parent, root_binding={})

            self.assertEqual(payload.read_text(encoding="ascii"), "task-owned recovery content")

    def test_active_root_recovery_preserves_transaction_recovery_material(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-active-root-recovery-") as directory:
            parent = Path(directory).resolve(strict=True)
            root_binding: dict[str, object] = {}
            root = owner_module.create_private_root(parent, root_binding=root_binding)
            journal = root / ".phase21-journal.json"
            backup = root / ".phase21-original-backup"
            journal.write_bytes(b"synthetic journal")
            journal.chmod(0o600)
            backup.write_bytes(b"synthetic exact backup")
            backup.chmod(0o600)
            owner_module._close_root_binding(root_binding)

            with self.assertRaises(owner_module.PrivateInputError):
                owner_module.create_private_root(parent, root_binding={})

            self.assertEqual(journal.read_bytes(), b"synthetic journal")
            self.assertEqual(backup.read_bytes(), b"synthetic exact backup")
            self.assertEqual((root / "phase21-owner").read_text(encoding="utf-8"), owner_module.OWNER_MARKER + "\n")

    def test_contents_removed_cleanup_recovers_when_final_root_name_is_absent(self) -> None:
        fault_cases = (
            "after-root-rmdir-before-parent-fsync",
            "after-root-parent-fsync",
            "before-root-complete-record-write",
            "after-root-complete-record-write",
            "after-root-rmdir",
        )
        for interrupted_at in fault_cases:
            with self.subTest(boundary=interrupted_at), tempfile.TemporaryDirectory(
                prefix="phase21-terminal-root-cleanup-"
            ) as directory:
                parent = Path(directory).resolve(strict=True)
                root_binding: dict[str, object] = {}
                root = owner_module.create_private_root(parent, root_binding=root_binding)
                root_name = str(root_binding["name"])
                sidecar = parent / f".{root_name}.phase21-cleanup.json"

                def interrupt(boundary: str) -> None:
                    if boundary == interrupted_at:
                        raise OSError(getattr(os, "EIO", 5), "synthetic final-cleanup boundary")

                self.assertFalse(
                    owner_module._safe_remove_root(root, binding=root_binding, boundary=interrupt)
                )
                self.assertFalse(root.exists())
                self.assertTrue(sidecar.is_file())
                record = json.loads(sidecar.read_text(encoding="utf-8"))
                self.assertIn(record["phase"], {"contents-removed", "complete"})
                owner_module._close_root_binding(root_binding)

                recovered_binding: dict[str, object] = {}
                recovered_root = owner_module.create_private_root(parent, root_binding=recovered_binding)
                self.assertFalse(sidecar.exists(), "restart must finish terminal cleanup and remove its sidecar")
                self.assertTrue(owner_module._safe_remove_root(recovered_root, binding=recovered_binding))
                owner_module._close_root_binding(recovered_binding)

    def test_private_root_creation_refuses_a_cleanup_binding_locked_by_another_operation(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-root-cleanup-active-binding-") as directory:
            parent = Path(directory).resolve(strict=True)
            root_binding: dict[str, object] = {}
            root = owner_module.create_private_root(parent, root_binding=root_binding)
            with self.assertRaises(owner_module.PrivateInputError):
                owner_module.create_private_root(parent, root_binding={})
            self.assertTrue(root.exists(), "a live active binding must block startup recovery without removing the root")
            checked = False

            def attempt_nested_root(boundary: str) -> None:
                nonlocal checked
                if boundary != "after-cleanup-binding-persisted":
                    return
                checked = True
                with self.assertRaises(owner_module.PrivateInputError):
                    owner_module.create_private_root(parent, root_binding={})

            self.assertTrue(
                owner_module._safe_remove_root(
                    root,
                    binding=root_binding,
                    boundary=attempt_nested_root,
                )
            )
            self.assertTrue(checked)
            self.assertFalse(root.exists())
            owner_module._close_root_binding(root_binding)

    def test_configured_core_symlink_loop_is_fixed_route_refusal(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-config-loop-") as directory:
            root = Path(directory)
            bundle = root / "RetroArch.app"
            cores = bundle / "Contents" / "Resources" / "cores"
            cores.mkdir(parents=True)
            loop = root / "core-loop"
            loop.symlink_to(loop)
            config = root / "owner.cfg"
            config.write_text(f'libretro_directory = "{loop}"\n', encoding="utf-8")
            original_resolve = Path.resolve

            def injected_loop(path, *args, **kwargs):
                if path == loop:
                    raise RuntimeError("synthetic symlink loop")
                return original_resolve(path, *args, **kwargs)

            with (
                patch.object(owner_module.Path, "resolve", injected_loop),
                self.assertRaises(owner_module.PrivateInputError) as refused,
            ):
                owner_module._configured_core_directory(
                    config.resolve(), {"bundle_path": str(bundle.resolve())}
                )
            self.assertEqual(refused.exception.reason, "runtime.route-unverified")

    def test_deeply_nested_request_returns_the_fixed_refusal_record(self) -> None:
        controls = {name: "passed" for name in (
            "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
        )}
        refusal = owner_module.build_observation_record(
            stage="assess",
            status="blocked",
            reason="runtime.request-missing",
            controls=controls,
            admission_status="not-assessed",
            admission_reason="runtime.request-missing",
            scene_status="not-assessed",
            scene_reason="runtime.request-missing",
            areas={area: "not-assessed" for area in AREAS},
        )
        with tempfile.TemporaryDirectory(prefix="phase21-deep-request-") as directory:
            with patch.object(owner_module.tempfile, "gettempdir", return_value=directory):
                read_fd, write_fd = os.pipe()
                os.write(write_fd, b"[" * 2000 + b"]" * 2000)
                os.close(write_fd)
                output = io.StringIO()
                try:
                    with (
                        patch.object(
                            owner_module.sys,
                            "argv",
                            ["phase21_owner_smoke.py", "--assess", "--request-fd", str(read_fd)],
                        ),
                        patch.object(owner_module, "_assess", return_value=refusal),
                        patch.object(owner_module, "write_observation_document") as write_record,
                        contextlib.redirect_stdout(output),
                    ):
                        self.assertEqual(owner_module._main(), 0)
                    self.assertEqual(write_record.call_args.args[0]["decision_reason"], "runtime.request-missing")
                    self.assertEqual(output.getvalue(), "PHASE21 ASSESS status=blocked reason=runtime.request-missing\n")
                finally:
                    os.close(read_fd)

    def test_deeply_nested_observation_document_returns_fixed_invalid(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-deep-observation-") as directory:
            path = Path(directory) / "observation.md"
            nested = "[" * 2000 + "]" * 2000
            path.write_text(
                owner_module._JSON_PREFIX + nested + "\n" + owner_module._JSON_SUFFIX,
                encoding="utf-8",
            )
            self.assertIsNone(owner_module.read_observation_document(path))

    def test_assessment_binding_covers_request_evidence_and_runtime_targets(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-handoff-binding-") as directory:
            executable = Path(directory) / "synthetic-retroarch"
            destination = Path(directory) / "synthetic-core"
            executable.write_bytes(b"synthetic executable")
            executable.chmod(0o700)
            destination.write_bytes(b"synthetic destination")
            candidate = Path(directory) / "synthetic-candidate"
            candidate.write_bytes(b"synthetic tested candidate")
            owner_config = Path(directory) / "synthetic-owner.cfg"
            owner_config.write_text("libretro_directory = /synthetic/approved/cores\n", encoding="utf-8")
            owner_config_identity = owner_module._read_verified_regular_bytes(
                owner_config.resolve(), limit=1024 * 1024, allowed_uids={os.getuid()}
            )[1]
            request = {
                "version": 2,
                "locator": "/synthetic/image.sfc",
                "image_revision": "image-rev-a",
                "profile": "s0-ntsc-lorom-sram",
                "runtime": {
                    "route_expected": {
                        "owner_pid": 4100,
                        "owner_start": "owner-start",
                        "owner_config": str(owner_config.resolve()),
                        "owner_window": "owner-window",
                    },
                },
            }
            evidence = {
                "scene": [{"area": "cpu-bus", "disposition": "supported"}],
                "evidence": [{"id": "synthetic-evidence", "source_identity": "a" * 64}],
            }
            identities = {
                "profile": "s0-ntsc-lorom-sram",
                "image_revision": "image-rev-a",
                "image_identity": "b" * 64,
                "image_size": 1024,
                "model_revision": "model@" + "c" * 40,
                "source_identities": {"synthetic-evidence": "a" * 64},
            }
            app_runtime = {
                "application": {
                    "executable": str(executable.resolve()),
                    "bundle_identifier": "com.libretro.RetroArch",
                    "version": "1.22.2",
                    "build": "1.22.2",
                    "architectures": ["arm64"],
                    "team_identifier": "UK699V5ZS8",
                    "cdhash": "a" * 40,
                },
                "executable_identity": owner_module._handoff_target_identity(str(executable), executable=True),
                "owner_config_identity": owner_config_identity,
                "core_directory": "/synthetic/approved/cores",
                "destination_identity": owner_module._handoff_target_identity(str(destination), executable=False),
                "destination_parent_identity": transaction_module.trusted_directory_identity(destination.resolve().parent),
                "candidate_identity": owner_module._handoff_target_identity(str(candidate), executable=False),
            }
            with patch.object(owner_module, "TESTED_MODULE_SHA256", sha256(candidate.read_bytes())):
                original = owner_module._assessment_binding(request, evidence, identities, app_runtime)
                changed_request = dict(request, image_revision="image-rev-b")
                self.assertNotEqual(
                    original,
                    owner_module._assessment_binding(changed_request, evidence, identities, app_runtime),
                )
                changed_evidence = dict(evidence, evidence=[{"id": "synthetic-evidence", "source_identity": "d" * 64}])
                self.assertNotEqual(
                    original,
                    owner_module._assessment_binding(request, changed_evidence, identities, app_runtime),
                )
                changed_app = dict(app_runtime, application=dict(app_runtime["application"], build="different"))
                self.assertNotEqual(
                    original,
                    owner_module._assessment_binding(request, evidence, identities, changed_app),
                )
                destination.write_bytes(b"changed synthetic destination")
                with self.assertRaises(owner_module.PrivateInputError):
                    owner_module._assessment_binding(request, evidence, identities, app_runtime)

    def test_retroarch_bundle_identity_requires_signed_product_and_architecture(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-retroarch-bundle-") as directory:
            bundle = Path(directory) / "RetroArch.app"
            contents = bundle / "Contents"
            macos = contents / "MacOS"
            macos.mkdir(parents=True)
            executable = macos / "RetroArch"
            executable.write_bytes(b"synthetic signed application binary")
            executable.chmod(0o700)
            info_path = contents / "Info.plist"

            def write_info(
                bundle_identifier: object,
                build_value: object = "1.22.2",
                version_value: object = "1.22.2",
            ) -> None:
                with info_path.open("wb") as stream:
                    plistlib.dump(
                        {
                            "CFBundleIdentifier": bundle_identifier,
                            "CFBundleExecutable": "RetroArch",
                            "CFBundleName": "RetroArch",
                            "CFBundlePackageType": "APPL",
                            "CFBundleShortVersionString": version_value,
                            "CFBundleVersion": build_value,
                        },
                        stream,
                    )

            write_info("com.libretro.RetroArch")
            command_results = [
                (0, b"", b""),
                (0, b"", b"Identifier=com.libretro.RetroArch\nTeamIdentifier=UK699V5ZS8\nCDHash=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n"),
                (0, b"arm64 x86_64\n", b""),
            ]
            with (
                patch.object(owner_module.sys, "platform", "darwin"),
                patch.object(owner_module.os, "uname", return_value=type("Uname", (), {"machine": "arm64"})()),
                patch.object(owner_module, "_run_bounded", side_effect=command_results),
            ):
                identity = owner_module._retroarch_bundle_identity(executable.resolve())
                self.assertEqual(identity["bundle_identifier"], "com.libretro.RetroArch")
                self.assertEqual(identity["version"], "1.22.2")
                self.assertEqual(identity["architectures"], ["arm64", "x86_64"])
                self.assertEqual(identity["cdhash"], "a" * 40)
                write_info("com.example.Unrelated")
                with self.assertRaises(owner_module.PrivateInputError):
                    owner_module._retroarch_bundle_identity(executable.resolve())
                write_info(["com.libretro.RetroArch"])
                with self.assertRaises(owner_module.PrivateInputError) as malformed_id:
                    owner_module._retroarch_bundle_identity(executable.resolve())
                self.assertEqual(malformed_id.exception.reason, "runtime.route-unverified")
                write_info("com.libretro.RetroArch")
                with patch.object(owner_module.plistlib, "loads", side_effect=RecursionError("synthetic nesting")):
                    with self.assertRaises(owner_module.PrivateInputError) as nested_plist:
                        owner_module._retroarch_bundle_identity(executable.resolve())
                self.assertEqual(nested_plist.exception.reason, "runtime.route-unverified")
                for malformed_build in (True, 1, "", "synthetic-build", "1.2.3.4", "1..2"):
                    write_info("com.libretro.RetroArch", malformed_build)
                    with self.assertRaises(owner_module.PrivateInputError) as invalid_build:
                        owner_module._retroarch_bundle_identity(executable.resolve())
                    self.assertEqual(invalid_build.exception.reason, "runtime.route-unverified")
                for valid_build in ("1", "1.22", "1.22.2"):
                    self.assertTrue(owner_module._valid_cf_bundle_version(valid_build))
                for malformed_version in (True, 1, "1.22", "1.22.2-beta", "1.22.2.3", "1..2", "1.22."):
                    write_info("com.libretro.RetroArch", version_value=malformed_version)
                    with self.assertRaises(owner_module.PrivateInputError) as invalid_version:
                        owner_module._retroarch_bundle_identity(executable.resolve())
                    self.assertEqual(invalid_version.exception.reason, "runtime.route-unverified")
                self.assertTrue(owner_module._valid_cf_bundle_short_version("1.22.2"))

    def test_system_owned_executable_requires_trusted_retroarch_identity(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-system-retroarch-") as directory:
            executable = Path(directory) / "RetroArch.app" / "Contents" / "MacOS" / "RetroArch"
            executable.parent.mkdir(parents=True)
            executable.write_bytes(b"synthetic system application binary")
            executable.chmod(0o755)
            bundle = executable.resolve().parents[2]
            info_path = bundle / "Contents" / "Info.plist"
            trusted_application = {
                "executable": str(executable.resolve()),
                "bundle_path": str(bundle),
                "bundle_identifier": "com.libretro.RetroArch",
                "version": "1.22.2",
                "build": "1.22.2",
                "architectures": ["arm64"],
                "team_identifier": "UK699V5ZS8",
                "cdhash": "a" * 40,
                "info_plist_identity": {"path": str(info_path), "sha256": "a" * 64},
            }
            real_fstat = os.fstat
            executable_inode = executable.stat().st_ino

            for malformed_build in (True, 1, "", "synthetic-build", "1.2.3.4"):
                self.assertFalse(
                    owner_module._trusted_retroarch_application(
                        str(executable.resolve()), dict(trusted_application, build=malformed_build)
                    )
                )
            for malformed_version in (True, 1, "1.22", "1.22.2-beta", "1.22.2.3"):
                self.assertFalse(
                    owner_module._trusted_retroarch_application(
                        str(executable.resolve()), dict(trusted_application, version=malformed_version)
                    )
                )

            def report_system_owner(fd: int):
                actual = real_fstat(fd)
                if actual.st_ino != executable_inode:
                    return actual
                values = (
                    actual.st_mode,
                    actual.st_ino,
                    actual.st_dev,
                    actual.st_nlink,
                    0,
                    actual.st_gid,
                    actual.st_size,
                    actual.st_atime,
                    actual.st_mtime,
                    actual.st_ctime,
                )
                return os.stat_result(values)

            with patch.object(owner_module.os, "fstat", side_effect=report_system_owner):
                identity = owner_module._handoff_target_identity(
                    str(executable.resolve()), executable=True, trusted_application=trusted_application
                )
                self.assertEqual(identity["uid"], 0)
                with self.assertRaises(owner_module.PrivateInputError):
                    owner_module._handoff_target_identity(str(executable.resolve()), executable=True)
                with self.assertRaises(owner_module.PrivateInputError):
                    owner_module._handoff_target_identity(
                        str(executable.resolve()), executable=False, trusted_application=trusted_application
                    )
                untrusted = dict(trusted_application, team_identifier="com.example.untrusted")
                with self.assertRaises(owner_module.PrivateInputError):
                    owner_module._handoff_target_identity(
                        str(executable.resolve()), executable=True, trusted_application=untrusted
                    )

    def test_retroarch_resolution_uses_verified_owner_process_executable(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-retroarch-route-") as directory:
            executable = Path(directory) / "RetroArch.app" / "Contents" / "MacOS" / "RetroArch"
            executable.parent.mkdir(parents=True)
            executable.write_bytes(b"synthetic executable")
            executable.chmod(0o700)
            bundle = executable.resolve().parents[2]
            core_directory = bundle / "Contents" / "Resources" / "cores"
            core_directory.mkdir(parents=True)
            destination = core_directory / owner_module.TESTED_MODULE_NAME
            candidate = Path(directory) / "candidate-retention" / "candidate" / owner_module.TESTED_MODULE_NAME
            candidate.parent.mkdir(parents=True)
            candidate_bytes = b"synthetic Phase 25 module fixture"
            destination.write_bytes(candidate_bytes)
            candidate.write_bytes(candidate_bytes)
            owner_config = Path(directory) / "synthetic-owner.cfg"
            owner_config.write_text(f'libretro_directory = "{core_directory.resolve()}"\n', encoding="utf-8")
            route_expected = {
                "owner_pid": 4100,
                "owner_start": "owner-start",
                "owner_config": str(owner_config.resolve()),
                "owner_window": "owner-window",
            }
            inventory = {
                "complete": True,
                "processes": [{
                    "pid": 4100,
                    "start": "owner-start",
                    "executable": str(executable.resolve()),
                    "parent_pid": 1,
                    "config": str(owner_config.resolve()),
                    "cdhash": "a" * 40,
                }],
                "windows": [{"id": "owner-window", "pid": 4100}],
            }
            application = {
                "executable": str(executable.resolve()),
                "bundle_path": str(bundle),
                "bundle_identifier": "com.libretro.RetroArch",
                "version": "1.22.2",
                "build": "1.22.2",
                "architectures": ["arm64"],
                "team_identifier": "UK699V5ZS8",
                "cdhash": "a" * 40,
            }
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application) as verify_app,
                patch.object(owner_module, "TESTED_MODULE_SHA256", sha256(candidate_bytes)),
            ):
                resolved = owner_module._resolve_retroarch_app(route_expected, Path(directory))
            verify_app.assert_called_once_with(str(executable.resolve()),)
            self.assertEqual(resolved["executable"], str(executable.resolve()))
            self.assertEqual(resolved["expected_route"]["owner_pid"], 4100)
            self.assertEqual(resolved["application"]["bundle_identifier"], "com.libretro.RetroArch")
            self.assertEqual(resolved["destination"], str(destination.resolve()))
            self.assertEqual(resolved["candidate_identity"]["sha256"], sha256(candidate_bytes))
            stale_phase19 = "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase19)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase19),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate.exception.reason, "runtime.candidate-invalid")
            stale_phase25 = "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase25)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase25),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase25,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase25.exception.reason, "runtime.candidate-invalid")
            stale_phase29 = "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase29)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase29),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase29,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase29.exception.reason, "runtime.candidate-invalid")
            stale_phase33 = "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase33)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase33),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase33,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase33.exception.reason, "runtime.candidate-invalid")
            stale_phase38 = "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase38)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase38),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase38,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase38.exception.reason, "runtime.candidate-invalid")
            stale_phase48 = "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase48)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase48),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase48,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase48.exception.reason, "runtime.candidate-invalid")
            stale_phase52 = "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase52)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase52),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase52,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase52.exception.reason, "runtime.candidate-invalid")
            stale_phase57 = "7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase57)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase57),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase57,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase57.exception.reason, "runtime.candidate-invalid")
            stale_phase62 = "c434f9faf8a5279b46214224a0f75641689aeee1f5dffd3785857917184ae9e7"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase62)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase62),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase62,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase62.exception.reason, "runtime.candidate-invalid")
            stale_phase65 = "f50e3e6705527de84586ab29d54933923e4fb8365ba0be4ef0cb2b62d8e84bed"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase65)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase65),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase65,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase65.exception.reason, "runtime.candidate-invalid")
            stale_phase72 = "9e3d3f4129fa3fa0a8c085d84dc064de927bf10c504f33a9057c6263c238a065"
            self.assertNotEqual(sha256(candidate_bytes), stale_phase72)
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", stale_phase72),
                self.assertRaises(owner_module.PrivateInputError) as stale_candidate_phase72,
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            self.assertEqual(stale_candidate_phase72.exception.reason, "runtime.candidate-invalid")
            for process_cdhash in ("b" * 40, None):
                bad_inventory = dict(
                    inventory,
                    processes=[dict(inventory["processes"][0], cdhash=process_cdhash)],
                )
                with (
                    patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                    patch.object(owner_module, "inventory_host", return_value=bad_inventory),
                    patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                    patch.object(owner_module, "TESTED_MODULE_SHA256", sha256(candidate_bytes)),
                    self.assertRaises(owner_module.PrivateInputError) as mismatch,
                ):
                    owner_module._resolve_retroarch_app(route_expected, Path(directory))
                self.assertEqual(mismatch.exception.reason, "runtime.route-unverified")
            owner_config.write_text(
                f'libretro_directory = "{Path(directory).resolve()}"\n', encoding="utf-8"
            )
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", sha256(candidate_bytes)),
                self.assertRaises(owner_module.PrivateInputError),
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))
            owner_config.write_text(
                f'libretro_directory = "{core_directory.resolve()}"\n'
                f'libretro_directory = "{core_directory.resolve()}"\n',
                encoding="utf-8",
            )
            with (
                patch.object(owner_module, "compile_window_helper", return_value=Path(directory) / "helper"),
                patch.object(owner_module, "inventory_host", return_value=inventory),
                patch.object(owner_module, "_retroarch_bundle_identity", return_value=application),
                patch.object(owner_module, "TESTED_MODULE_SHA256", sha256(candidate_bytes)),
                self.assertRaises(owner_module.PrivateInputError),
            ):
                owner_module._resolve_retroarch_app(route_expected, Path(directory))

    def test_phase25_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/phase25-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # The Phase 25 document is frozen at its own recorded module. After the
        # Phase 29 re-pin the live TESTED_MODULE_SHA256 is the new Phase 29 hash,
        # which is absent from this document; the Phase 29 pin is asserted only
        # by test_phase29_module_repin_provenance_matches_the_pin.
        self.assertIn("168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221", document)
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertNotEqual(
            owner_module.TESTED_MODULE_SHA256,
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        )

    def test_phase29_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/phase29-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # The Phase 29 document is frozen at its own recorded module. After the
        # Phase 33 re-pin the live TESTED_MODULE_SHA256 is the new Phase 33 hash,
        # which is absent from this document; the live pin is asserted only by the
        # Phase 33 provenance test (added in 33-06). This mirrors the Phase 25 fix.
        self.assertIn(
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            document,
        )
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        # The frozen Phase 29 literal supersedes the stale Phase 25 and Phase 19
        # hashes; these non-equality checks record the supersession chain.
        self.assertNotEqual(
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
        )
        self.assertNotEqual(
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        )

    def test_phase33_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/phase33-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # Frozen to the Phase 33 literal. A later re-pin moves the live
        # TESTED_MODULE_SHA256, which only test_phase38_module_repin_provenance_matches_the_pin
        # reads; this test keeps asserting the Phase 33 record's own identity.
        self.assertIn(
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1", document
        )
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        # The Phase 33 pin supersedes the Phase 29, Phase 25 and Phase 19 hashes.
        self.assertNotEqual(
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
        )
        self.assertNotEqual(
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
        )
        self.assertNotEqual(
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        )

    def test_phase38_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/phase38-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # Frozen to the Phase 38 literal. A later re-pin moves the live
        # TESTED_MODULE_SHA256, which only
        # test_phase48_module_repin_provenance_matches_the_pin reads; this test
        # keeps asserting the Phase 38 record's own identity.
        self.assertIn(
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867", document
        )
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        # The record names the W-1 live coverage and the previous Phase 33 identity.
        self.assertIn("boot-live", document)
        self.assertIn(
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1", document
        )
        # The Phase 38 pin supersedes the Phase 33, Phase 29, Phase 25 and Phase 19 hashes.
        for stale in (
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(
                "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867", stale
            )

    def test_phase48_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/phase48-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # Frozen to the Phase 48 literal. A later re-pin moves the live
        # TESTED_MODULE_SHA256, which only
        # test_phase65_module_repin_provenance_matches_the_pin asserts against a
        # provenance record (the Phase 25 test keeps a deliberate live-pin
        # non-equality check); this test keeps asserting the Phase 48 record's
        # own identity.
        phase48 = "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c"
        self.assertIn(phase48, document)
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertIn(
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867", document
        )
        # The Phase 48 pin supersedes the Phase 38, Phase 33, Phase 29, Phase 25
        # and Phase 19 hashes.
        for stale in (
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867",
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(phase48, stale)

    def test_phase52_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/phase52-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # Frozen to the Phase 52 literal. A later re-pin moves the live
        # TESTED_MODULE_SHA256, which only
        # test_phase65_module_repin_provenance_matches_the_pin asserts against a
        # provenance record (the Phase 25 test keeps a deliberate live-pin
        # non-equality check); this test keeps asserting the Phase 52 record's
        # own identity.
        phase52 = "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac"
        self.assertIn(phase52, document)
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertIn(
            "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c", document
        )
        # The Phase 52 pin supersedes the Phase 48, Phase 38, Phase 33, Phase 29,
        # Phase 25 and Phase 19 hashes.
        for stale in (
            "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c",
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867",
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(phase52, stale)

    def test_phase57_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/phase57-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # Frozen to the Phase 57 literal. A later re-pin moves the live
        # TESTED_MODULE_SHA256, which only
        # test_phase65_module_repin_provenance_matches_the_pin asserts against a
        # provenance record (the Phase 25 test keeps a deliberate live-pin
        # non-equality check); this test keeps asserting the Phase 57 record's
        # own identity.
        phase57 = "7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623"
        self.assertIn(phase57, document)
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertIn(
            "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac", document
        )
        # The Phase 57 pin supersedes the Phase 52, Phase 48, Phase 38, Phase 33,
        # Phase 29, Phase 25 and Phase 19 hashes.
        for stale in (
            "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac",
            "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c",
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867",
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(phase57, stale)

    def test_phase62_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/v1.13-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # Frozen to the Phase 62 literal. After the Phase 65 re-pin only
        # test_phase65_module_repin_provenance_matches_the_pin asserts the live
        # TESTED_MODULE_SHA256 against a provenance record (the Phase 25 test
        # keeps a deliberate live-pin non-equality check); this test keeps
        # asserting the Phase 62 record's own identity. The pin must be a full
        # 64-hex value and appear as the exact module_sha256 field of the
        # ARTIFACT-IDENTITY line, not merely as a substring of the document.
        phase62 = "c434f9faf8a5279b46214224a0f75641689aeee1f5dffd3785857917184ae9e7"
        self.assertRegex(phase62, r"^[0-9a-f]{64}$")
        artifact_identity = re.search(r"^ARTIFACT-IDENTITY: .*$", document, re.MULTILINE)
        self.assertIsNotNone(
            artifact_identity, "provenance must record the ARTIFACT-IDENTITY line"
        )
        self.assertIn(
            f"module_sha256={phase62}",
            artifact_identity.group(0),
        )
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertIn(
            "7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623", document
        )
        # The Phase 62 pin supersedes the Phase 57, Phase 52, Phase 48, Phase 38,
        # Phase 33, Phase 29, Phase 25 and Phase 19 hashes.
        for stale in (
            "7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623",
            "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac",
            "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c",
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867",
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(phase62, stale)

    def test_phase72_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/v1.16-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # This test is frozen to the superseded v1.16 literal;
        # test_phase81_module_repin_provenance_matches_the_pin ties the live pin
        # to the Phase 81 re-pin record. The frozen literal must be a full 64-hex
        # value and appear as the exact module_sha256 field of the
        # ARTIFACT-IDENTITY line, not merely as a substring of the document.
        phase72 = "9e3d3f4129fa3fa0a8c085d84dc064de927bf10c504f33a9057c6263c238a065"
        self.assertRegex(phase72, r"^[0-9a-f]{64}$")
        artifact_identity = re.search(r"^ARTIFACT-IDENTITY: .*$", document, re.MULTILINE)
        self.assertIsNotNone(
            artifact_identity, "provenance must record the ARTIFACT-IDENTITY line"
        )
        self.assertIn(
            f"module_sha256={phase72}",
            artifact_identity.group(0),
        )
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertIn(
            "f50e3e6705527de84586ab29d54933923e4fb8365ba0be4ef0cb2b62d8e84bed", document
        )
        # The Phase 72 pin supersedes the Phase 65, Phase 62, Phase 57, Phase 52,
        # Phase 48, Phase 38, Phase 33, Phase 29, Phase 25 and Phase 19 hashes.
        for stale in (
            "f50e3e6705527de84586ab29d54933923e4fb8365ba0be4ef0cb2b62d8e84bed",
            "c434f9faf8a5279b46214224a0f75641689aeee1f5dffd3785857917184ae9e7",
            "7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623",
            "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac",
            "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c",
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867",
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(phase72, stale)

    def test_phase81_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/v1.18-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # The Phase 81 record carries the live pin and the superseded v1.16
        # literal. The pin must be a full 64-hex value and appear as the exact
        # module_sha256 field of the ARTIFACT-IDENTITY line, not merely as a
        # substring of the document.
        self.assertRegex(owner_module.TESTED_MODULE_SHA256, r"^[0-9a-f]{64}$")
        artifact_identity = re.search(r"^ARTIFACT-IDENTITY: .*$", document, re.MULTILINE)
        self.assertIsNotNone(
            artifact_identity, "provenance must record the ARTIFACT-IDENTITY line"
        )
        self.assertIn(
            f"module_sha256={owner_module.TESTED_MODULE_SHA256}",
            artifact_identity.group(0),
        )
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertIn(
            "9e3d3f4129fa3fa0a8c085d84dc064de927bf10c504f33a9057c6263c238a065", document
        )
        # The live pin supersedes the Phase 72, Phase 65, Phase 62, Phase 57,
        # Phase 52, Phase 48, Phase 38, Phase 33, Phase 29, Phase 25 and Phase 19
        # hashes.
        for stale in (
            "9e3d3f4129fa3fa0a8c085d84dc064de927bf10c504f33a9057c6263c238a065",
            "f50e3e6705527de84586ab29d54933923e4fb8365ba0be4ef0cb2b62d8e84bed",
            "c434f9faf8a5279b46214224a0f75641689aeee1f5dffd3785857917184ae9e7",
            "7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623",
            "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac",
            "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c",
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867",
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(owner_module.TESTED_MODULE_SHA256, stale)

    def test_phase65_module_repin_provenance_matches_the_pin(self) -> None:
        document = (
            owner_module.REPO_ROOT / "docs/evidence/v1.14-module-repin.md"
        ).read_text(encoding="utf-8")
        commit = re.search(r"^- source commit: `([0-9a-f]{40})`$", document, re.MULTILINE)
        self.assertIsNotNone(commit, "provenance must record the exact source commit")
        self.assertIn("- command: `/bin/bash checks/libretro-contract.sh --case sram`", document)
        # This test is frozen to the superseded v1.14 literal: the frozen value
        # records the superseded v1.14 pin, and
        # test_phase81_module_repin_provenance_matches_the_pin ties the live pin
        # to the Phase 81 re-pin record. It is not the sole live-pin reader; the
        # smoke script's candidate-identity gate still reads the live pin. The
        # frozen literal must be a full 64-hex value and appear as the exact
        # module_sha256 field of the ARTIFACT-IDENTITY line, not merely as a
        # substring of the document.
        phase65 = "f50e3e6705527de84586ab29d54933923e4fb8365ba0be4ef0cb2b62d8e84bed"
        self.assertRegex(phase65, r"^[0-9a-f]{64}$")
        artifact_identity = re.search(r"^ARTIFACT-IDENTITY: .*$", document, re.MULTILINE)
        self.assertIsNotNone(
            artifact_identity, "provenance must record the ARTIFACT-IDENTITY line"
        )
        self.assertIn(
            f"module_sha256={phase65}",
            artifact_identity.group(0),
        )
        self.assertIn("package_manifest_sha256", document)
        self.assertRegex(document, r"package_manifest_sha256`? \| `[0-9a-f]{64}`")
        self.assertIn(
            "c434f9faf8a5279b46214224a0f75641689aeee1f5dffd3785857917184ae9e7", document
        )
        # The Phase 65 pin supersedes the Phase 62, Phase 57, Phase 52, Phase 48,
        # Phase 38, Phase 33, Phase 29, Phase 25 and Phase 19 hashes.
        for stale in (
            "c434f9faf8a5279b46214224a0f75641689aeee1f5dffd3785857917184ae9e7",
            "7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623",
            "ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac",
            "17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c",
            "3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867",
            "5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1",
            "4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f",
            "168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221",
            "ee49f723c1f5d5a76cc4cf7205b17e8e3783fe80d6ef456d72962c0e92031d61",
        ):
            self.assertNotEqual(phase65, stale)

    def test_private_handoff_is_record_bound_and_consumed_once(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-handoff-store-") as directory:
            with patch.object(owner_module.tempfile, "gettempdir", return_value=directory):
                store, lock_fd = owner_module._acquire_handoff_lock()
                try:
                    record = {"schema": "synthetic-observation", "stage": "assess", "status": "eligible"}
                    owner_module._publish_handoff_locked(store, "d" * 64, record)
                    self.assertEqual(owner_module._consume_handoff_locked(store, record), "d" * 64)
                    self.assertIsNone(owner_module._consume_handoff_locked(store, record))

                    owner_module._publish_handoff_locked(store, "e" * 64, record)
                    changed_record = dict(record, status="blocked")
                    self.assertIsNone(owner_module._consume_handoff_locked(store, changed_record))
                    self.assertIsNone(owner_module._consume_handoff_locked(store, record))
                finally:
                    owner_module._release_handoff_lock(lock_fd)

    def test_run_cli_consumes_handoff_before_revalidating(self) -> None:
        controls = {name: "passed" for name in (
            "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
        )}
        prior = owner_module.build_observation_record(
            stage="assess",
            status="eligible",
            reason="none",
            controls=controls,
            admission_status="admitted",
            admission_reason="none",
            scene_status="eligible",
            scene_reason="none",
            areas={area: "supported" for area in AREAS},
        )
        run_record = owner_module.build_observation_record(
            stage="run",
            status="blocked",
            reason="runtime.request-missing",
            controls=controls,
            admission_status="not-assessed",
            admission_reason="runtime.request-missing",
            scene_status="not-assessed",
            scene_reason="runtime.request-missing",
            areas={area: "not-assessed" for area in AREAS},
        )
        with tempfile.TemporaryDirectory(prefix="phase21-main-handoff-") as directory:
            with patch.object(owner_module.tempfile, "gettempdir", return_value=directory):
                store, lock_fd = owner_module._acquire_handoff_lock()
                try:
                    owner_module._publish_handoff_locked(store, "f" * 64, prior)
                finally:
                    owner_module._release_handoff_lock(lock_fd)
                with (
                    patch.object(
                        owner_module.sys,
                        "argv",
                        ["phase21_owner_smoke.py", "--run", "--request-fd", "0"],
                    ),
                    patch.object(owner_module, "read_observation_document", return_value=prior),
                    patch.object(
                        owner_module,
                        "read_request_fd",
                        return_value={
                            "version": 2,
                            "locator": "/synthetic/content.sfc",
                            "image_revision": "synthetic-revision",
                            "profile": "s0-ntsc-lorom-sram",
                        },
                    ),
                    patch.object(owner_module, "read_owner_confirmation", return_value=True),
                    patch.object(owner_module, "_assess", return_value=run_record) as assess,
                    patch.object(owner_module, "write_observation_document") as write_record,
                ):
                    self.assertEqual(owner_module._main(), 0)
                self.assertEqual(assess.call_args.kwargs["expected_handoff_binding"], "f" * 64)
                self.assertEqual(write_record.call_count, 1)
                store, lock_fd = owner_module._acquire_handoff_lock()
                try:
                    self.assertIsNone(owner_module._consume_handoff_locked(store, prior))
                finally:
                    owner_module._release_handoff_lock(lock_fd)

    def test_run_request_names_only_the_existing_owner_route_before_spawn(self) -> None:
        request = {
            "version": 2,
            "locator": "/synthetic/content.sfc",
            "image_revision": "synthetic-revision",
            "profile": "s0-ntsc-lorom-sram",
            "runtime": {
                "route_expected": {
                    "owner_pid": 4100,
                    "owner_start": "owner-start",
                    "owner_config": "/synthetic/owner.cfg",
                    "owner_window": "owner-window",
                },
            },
        }

        def read_payload(value):
            read_fd, write_fd = os.pipe()
            os.write(write_fd, json.dumps(value).encode("utf-8"))
            os.close(write_fd)
            try:
                return owner_module.read_request_fd(read_fd)
            finally:
                os.close(read_fd)

        self.assertEqual(read_payload(request), request)
        for non_integer_version in (True, 1.0):
            malformed_version = dict(request, version=non_integer_version)
            with self.assertRaises(owner_module.PrivateInputError) as version_refusal:
                read_payload(malformed_version)
            self.assertEqual(version_refusal.exception.reason, "runtime.request-missing")
        arbitrary_executable = json.loads(json.dumps(request))
        arbitrary_executable["runtime"]["executable"] = "/synthetic/unrelated-owner-binary"
        with self.assertRaises(owner_module.PrivateInputError) as executable_refusal:
            read_payload(arbitrary_executable)
        self.assertEqual(executable_refusal.exception.reason, "runtime.route-unverified")
        arbitrary_destination = json.loads(json.dumps(request))
        arbitrary_destination["runtime"]["destination"] = "/synthetic/arbitrary-owner-file"
        with self.assertRaises(owner_module.PrivateInputError) as destination_refusal:
            read_payload(arbitrary_destination)
        self.assertEqual(destination_refusal.exception.reason, "runtime.route-unverified")
        request["runtime"]["route_expected"]["task_pid"] = 4101
        with self.assertRaises(owner_module.PrivateInputError) as malformed:
            read_payload(request)
        self.assertEqual(malformed.exception.reason, "runtime.route-unverified")

    def test_over_cap_synthetic_snapshot_returns_typed_admission_refusal(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-oversize-snapshot-") as directory:
            image = Path(directory) / "synthetic-oversize.sfc"
            image.write_bytes(b"S" * (owner_module.MAX_IMAGE_BYTES + 1))
            controls = {
                "transaction": "passed",
                "sram_preflight": "passed",
                "sram_case": "passed",
                "candidate_prepare": "passed",
                "libretro_contract": "passed",
            }
            with patch.object(owner_module, "run_retained_controls", return_value=(controls, {key: 1 for key in controls})):
                record = owner_module._assess({"locator": str(image)}, stage="assess")

        self.assertEqual((record["status"], record["decision_reason"]), ("refused", "admission-refused"))
        self.assertEqual(record["admission"], {"status": "refused", "reason": "snes.size-over-cap"})
        self.assertEqual(record["scene"], {"status": "refused", "reason": "admission-refused"})
        self.assertTrue(all(value == "not-assessed" for value in record["areas"].values()))
        self.assertTrue(transaction_module.validate_observation_record(record))

    def test_private_request_evidence_builds_a_revision_bound_six_area_receipt(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-request-evidence-") as directory:
            scratch = Path(directory) / "scratch"
            scratch.mkdir(mode=0o700)
            model_root = Path(directory) / "model"
            source = model_root / "synthetic/model.md"
            source.parent.mkdir(parents=True)
            source_bytes = b"synthetic model evidence source\nsecond synthetic line\n"
            source.write_bytes(source_bytes)
            source_identity = hashlib.sha256(source_bytes).hexdigest()
            image_identity = "a" * 64
            image_revision = "synthetic-image-revision"
            model_revision = "model@" + "c" * 40
            evidence = []
            scene = []
            for area in AREAS:
                demand_id = f"demand-{area}"
                model_id = f"model-{area}"
                demand_finding = f"synthetic image demand for {area}"
                model_finding = f"synthetic model support for {area}"
                evidence.extend(
                    [
                        {
                            "id": demand_id,
                            "area": area,
                            "role": "demand",
                            "revision": image_revision,
                            "source_kind": "image",
                            "locator": "image@10-20",
                            "start": 16,
                            "end": 32,
                            "source_identity": image_identity,
                            "finding": demand_finding,
                        },
                        {
                            "id": model_id,
                            "area": area,
                            "role": "model",
                            "revision": model_revision,
                            "source_kind": "repository",
                            "locator": "model@synthetic/model.md:1-2",
                            "start": 1,
                            "end": 2,
                            "source_identity": source_identity,
                            "source_path": "synthetic/model.md",
                            "finding": model_finding,
                        },
                    ]
                )
                scene.append(
                    {
                        "area": area,
                        "disposition": "supported",
                        "demand": f"{demand_id} | {demand_finding}",
                        "support": f"{model_id} | {model_finding}",
                    }
                )
            request = {
                "version": 2,
                "locator": str(Path(directory) / "synthetic-image.sfc"),
                "image_revision": image_revision,
                "profile": "s0-ntsc-lorom-sram",
            }
            manifest = {"evidence": evidence, "scene": scene}
            read_fd, write_fd = os.pipe()
            os.write(write_fd, json.dumps(request).encode("utf-8"))
            os.close(write_fd)
            try:
                parsed_request = owner_module.read_request_fd(read_fd)
            finally:
                os.close(read_fd)
            self.assertEqual(parsed_request, request)
            evidence_fd, evidence_write_fd = os.pipe()
            os.write(evidence_write_fd, json.dumps(manifest).encode("utf-8"))
            os.close(evidence_write_fd)
            try:
                parsed_manifest = owner_module.read_evidence_fd(evidence_fd)
            finally:
                os.close(evidence_fd)
            self.assertEqual(parsed_manifest, manifest)

            def git_run(argv, **_kwargs):
                if argv[:2] == ["git", "ls-files"]:
                    return SimpleNamespace(returncode=0, stdout=b"synthetic/model.md\n")
                if argv[:2] == ["git", "show"]:
                    return SimpleNamespace(returncode=0, stdout=source_bytes)
                raise AssertionError(f"unexpected synthetic git request: {argv!r}")

            identities = {
                "profile": "s0-ntsc-lorom-sram",
                "image_revision": image_revision,
                "image_identity": image_identity,
                "image_size": 32768,
                "model_revision": model_revision,
                "source_identities": {},
                "checkout_marker": owner_module.OWNER_MARKER,
            }
            with patch.object(owner_module, "REPO_ROOT", model_root), patch.object(
                owner_module.subprocess, "run", side_effect=git_run
            ):
                updated = owner_module._request_scene_receipts(scratch, manifest, identities)
            self.assertIsNotNone(updated)
            (scratch / "admission.tsv").write_text(
                "profile\ts0-ntsc-lorom-sram\nsram-bytes\t8192\nbus-records\t0\ndma-bytes\t0\ndecision\tadmitted\n",
                encoding="utf-8",
            )
            result = evaluate_receipts(scratch, updated)
            self.assertEqual((result["decision"], result["reason"]), ("eligible", "none"))
            self.assertEqual(set(updated["source_identities"]), {f"model-{area}" for area in AREAS})

            source.write_bytes(source_bytes + b"changed after request\n")
            stale_scratch = Path(directory) / "stale-scratch"
            stale_scratch.mkdir(mode=0o700)
            with patch.object(owner_module, "REPO_ROOT", model_root), patch.object(
                owner_module.subprocess, "run", side_effect=git_run
            ), self.assertRaises(owner_module.PrivateInputError) as stale:
                owner_module._request_scene_receipts(stale_scratch, manifest, identities)
            self.assertEqual(stale.exception.reason, "scene-evidence-stale")

    def test_run_mode_revalidates_then_dispatches_to_shared_transaction(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-run-bridge-") as directory:
            executable = Path(directory) / "synthetic-retroarch"
            destination = Path(directory) / "synthetic-installed-core"
            executable.write_bytes(b"synthetic executable")
            executable.chmod(0o700)
            destination.write_bytes(b"synthetic prior core")
            candidate_bytes = b"synthetic tested candidate"
            expected_route = {
                "owner_pid": 4100,
                "owner_start": "owner-start",
                "owner_config": "/synthetic/owner.cfg",
                "owner_window": "owner-window",
            }
            request = {
                "version": 2,
                "locator": str(Path(directory) / "synthetic-image.sfc"),
                "image_revision": "synthetic-image-rev",
                "profile": "s0-ntsc-lorom-sram",
                "runtime": {
                    "route_expected": expected_route,
                },
            }
            request["locator"] = str(executable)
            identities = {
                "checkout_marker": owner_module.OWNER_MARKER,
                "profile": "s0-ntsc-lorom-sram",
                "image_revision": "synthetic-image-rev",
                "image_identity": "a" * 64,
                "image_size": 15,
                "model_revision": "model@" + "b" * 40,
                "source_identities": {},
            }
            binding = "d" * 64
            transaction_result = {
                "status": "eligible",
                "reason": "none",
                "install_calls": 1,
                "spawn_calls": 1,
                "shutdown_calls": 1,
                "restore_calls": 0,
                "rollback_verified": False,
                "signals": {name: "not-observed" for name in transaction_module.SIGNALS},
            }
            transaction_result["signals"]["visible_screen"] = "observed"
            transaction_result["signals"]["video"] = "observed"
            transaction_result["signals"]["guest_progress"] = "observed"

            def controls(task_root: Path):
                candidate = task_root / "candidate-retention/candidate/superfriendo_libretro.dylib"
                # Create every level explicitly at 0700 so the private-tree cleanup
                # invariant does not depend on the ambient umask (the real
                # run_retained_controls restricts the tree; this mock must match).
                candidate.parent.parent.mkdir(mode=0o700, exist_ok=True)
                candidate.parent.mkdir(mode=0o700, exist_ok=True)
                candidate.write_bytes(candidate_bytes)
                candidate.chmod(0o600)
                return ({name: "passed" for name in (
                    "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
                )}, {name: 1 for name in (
                    "transaction", "sram_preflight", "sram_case", "candidate_prepare", "libretro_contract"
                )})

            def snapshot(req, task_root: Path):
                path = task_root / "screened/content.sfc"
                path.parent.mkdir(mode=0o700)
                path.write_bytes(b"synthetic image")
                path.chmod(0o600)
                return {"path": str(path), "size": 15, "sha256": "a" * 64}

            def resolve_runtime(route, task_root: Path):
                candidate = task_root / "candidate-retention/candidate/superfriendo_libretro.dylib"
                return {
                    "application": {
                        "executable": str(executable.resolve()),
                        "bundle_path": str(Path(directory).resolve() / "RetroArch.app"),
                        "bundle_identifier": "com.libretro.RetroArch",
                        "version": "1.22.2",
                        "build": "1.22.2",
                        "architectures": ["arm64"],
                        "team_identifier": "UK699V5ZS8",
                        "cdhash": "a" * 40,
                    },
                    "executable": str(executable.resolve()),
                    "executable_identity": owner_module._handoff_target_identity(str(executable), executable=True),
                    "owner_config_identity": {"path": route["owner_config"], "sha256": "c" * 64},
                    "core_directory": str(Path(directory).resolve()),
                    "destination": str(destination.resolve()),
                    "destination_identity": owner_module._handoff_target_identity(str(destination), executable=False),
                    "destination_parent_identity": transaction_module.trusted_directory_identity(destination.resolve().parent),
                    "candidate_identity": owner_module._handoff_target_identity(str(candidate), executable=False),
                    "helper": Path(directory) / "fake-helper",
                    "expected_route": {
                        "task_executable": str(executable.resolve()),
                        "task_config": str(Path(directory) / "retroarch-task.cfg"),
                        **expected_route,
                    },
                }

            with (
                patch.object(owner_module, "run_retained_controls", side_effect=controls),
                patch.object(owner_module, "write_snapshot", side_effect=snapshot),
                patch.object(owner_module, "_admission_status", return_value=(
                    {"decision": "eligible", "reason": "none"},
                    {area: "supported" for area in AREAS},
                    "admitted",
                    "none",
                    identities,
                )),
                patch.object(owner_module, "TESTED_MODULE_SHA256", sha256(candidate_bytes)),
                patch.object(owner_module, "_resolve_retroarch_app", side_effect=resolve_runtime),
                patch.object(owner_module, "_assessment_binding", return_value=binding),
                patch.object(owner_module, "run_shared_transaction", return_value=transaction_result) as run_shared,
            ):
                record = owner_module._assess(
                    request,
                    stage="run",
                    execute=True,
                    expected_handoff_binding=binding,
                )
                mismatched = owner_module._assess(
                    request,
                    stage="run",
                    execute=True,
                    expected_handoff_binding="0" * 64,
                )
                with patch.object(owner_module, "TESTED_MODULE_SHA256", "f" * 64):
                    wrong_candidate = owner_module._assess(
                        request,
                        stage="run",
                        execute=True,
                        expected_handoff_binding=binding,
                    )

            self.assertEqual(record["status"], "eligible")
            self.assertEqual(record["effects"], {"install": 1, "launch": 1, "shutdown": 1, "restore": 0})
            self.assertEqual(run_shared.call_count, 1)
            self.assertTrue(run_shared.call_args.args[0].name.startswith("superfriendo-phase21-owner-"))
            self.assertTrue(transaction_module.validate_observation_record(record))
            self.assertEqual((mismatched["status"], mismatched["decision_reason"]), ("blocked", "runtime.identity-changed"))
            self.assertEqual(
                (wrong_candidate["status"], wrong_candidate["decision_reason"]),
                ("blocked", "runtime.candidate-invalid"),
            )
            self.assertEqual(
                wrong_candidate["effects"], {"install": 0, "launch": 0, "shutdown": 0, "restore": 0}
            )
            self.assertEqual(wrong_candidate["attempt_count"], 0)
            self.assertEqual(run_shared.call_count, 1)

    def test_public_record_validator_enforces_sanitized_no_launch_contract(self) -> None:
        validator = getattr(transaction_module, "validate_observation_record", None)
        self.assertTrue(callable(validator), "the owner observation validator must be available")
        record = {
            "schema": "phase21-owner-observation-v1",
            "stage": "assess",
            "status": "blocked",
            "decision_reason": "runtime.request-missing",
            "attempt_state": "not-started",
            "attempt_count": 0,
            "controls": {
                "transaction": "passed",
                "sram_preflight": "passed",
                "sram_case": "passed",
                "candidate_prepare": "passed",
                "libretro_contract": "passed",
            },
            "timings_ms": {
                "transaction": 1,
                "sram_preflight": 1,
                "sram_case": 1,
                "candidate_prepare": 1,
                "libretro_contract": 1,
            },
            "admission": {"status": "not-assessed", "reason": "runtime.request-missing"},
            "scene": {"status": "not-assessed", "reason": "runtime.request-missing"},
            "areas": {area: "not-assessed" for area in AREAS},
            "effects": {"install": 0, "launch": 0, "shutdown": 0, "restore": 0},
            "rollback_verified": False,
            "cleanup": {"scratch_removed": True, "staging_removed": True, "child_reaped": True},
            "signals": {signal: "not-observed" for signal in (
                "callback_readiness", "guest_progress", "title_progress", "input",
                "guest_response", "video", "visible_screen", "audio_samples", "audible_output"
            )},
        }
        self.assertTrue(validator(record))

        private = dict(record, owner_path="/private/owner/content")
        self.assertFalse(validator(private))
        contradictory = dict(record, effects=dict(record["effects"], install=1))
        self.assertFalse(validator(contradictory))
        eligible = dict(record)
        eligible.update(
            {
                "stage": "run",
                "status": "eligible",
                "decision_reason": "none",
                "attempt_state": "consumed",
                "attempt_count": 1,
                "admission": {"status": "admitted", "reason": "none"},
                "scene": {"status": "eligible", "reason": "none"},
                "areas": {area: "supported" for area in AREAS},
                "effects": {"install": 1, "launch": 1, "shutdown": 1, "restore": 0},
                "signals": dict(
                    record["signals"],
                    visible_screen="observed",
                    video="observed",
                    guest_progress="observed",
                ),
            }
        )
        self.assertTrue(validator(eligible))
        # A success gate requires the machine-progress and video signals; dropping
        # either one makes the otherwise eligible record invalid.
        no_video = dict(eligible, signals=dict(eligible["signals"], video="not-observed"))
        self.assertFalse(validator(no_video))
        no_progress = dict(
            eligible, signals=dict(eligible["signals"], guest_progress="not-observed")
        )
        self.assertFalse(validator(no_progress))
        eligible["signals"] = dict(record["signals"])
        self.assertFalse(validator(eligible))

        contradictory = dict(eligible)
        contradictory.update(
            {
                "status": "unknown",
                "decision_reason": "unsupported-feature",
                "attempt_state": "not-started",
                "attempt_count": 0,
                "effects": {"install": 0, "launch": 0, "shutdown": 0, "restore": 0},
            }
        )
        self.assertFalse(validator(contradictory))

        failed_control = dict(eligible)
        failed_control["controls"] = dict(eligible["controls"], sram_case="failed")
        self.assertFalse(validator(failed_control))

        admission_refusal = dict(record)
        admission_refusal.update(
            {
                "status": "refused",
                "decision_reason": "admission-refused",
                "admission": {"status": "refused", "reason": "snes.size-too-small"},
                "scene": {"status": "refused", "reason": "admission-refused"},
            }
        )
        self.assertTrue(validator(admission_refusal))

    def test_shared_host_route_parser_requires_distinct_pid_owned_windows(self) -> None:
        executable = "/Applications/RetroArch"
        process_records = [
            {
                "pid": 4101,
                "parent_pid": 100,
                "start": "Mon Dec 8 09:00:00 2026",
                "executable": executable,
                "argv": ["RetroArch", "--config", "/tmp/task.cfg"],
                "cdhash": "a" * 40,
            },
            {
                "pid": 4100,
                "parent_pid": 1,
                "start": "Mon Dec 8 08:00:00 2026",
                "executable": executable,
                "argv": ["RetroArch", "--config", "/tmp/owner.cfg"],
                "cdhash": "a" * 40,
            },
        ]
        inventory = parse_process_snapshot(process_records, executable)
        self.assertTrue(inventory["complete"])
        inventory["windows"] = parse_window_snapshot('[{"id":"task-window","pid":4101},{"id":"owner-window","pid":4100}]')
        expected = {
            "task_pid": 4101,
            "task_start": "Mon Dec 8 09:00:00 2026",
            "task_executable": executable,
            "task_parent_pid": 100,
            "task_config": os.path.realpath("/tmp/task.cfg"),
            "task_window": "task-window",
            "owner_pid": 4100,
            "owner_start": "Mon Dec 8 08:00:00 2026",
            "owner_config": os.path.realpath("/tmp/owner.cfg"),
            "owner_window": "owner-window",
        }
        self.assertEqual(validate_host_route(inventory, expected), {"eligible": True, "reason": "none"})

        crossed = dict(inventory, windows=[{"id": "task-window", "pid": 4100}, {"id": "owner-window", "pid": 4100}])
        self.assertFalse(validate_host_route(crossed, expected)["eligible"])
        self.assertIsNone(parse_window_snapshot('[{"id":"same","pid":4100},{"id":"same","pid":4101}]'))

    def test_procargs2_preserves_argument_boundaries_independently_of_process_path(self) -> None:
        executable = "/Applications/RetroArch.app/Contents/MacOS/RetroArch"
        argv = [executable, "--config", "/tmp/owner config.cfg"]
        payload = (
            owner_module.struct.pack("=i", len(argv))
            + executable.encode()
            + b"\0\0"
            + b"\0".join(arg.encode() for arg in argv)
            + b"\0HOME=/synthetic\0"
        )
        self.assertEqual(owner_module._parse_procargs2(payload), (executable, argv))
        legacy_comm_and_args = parse_process_snapshot(
            "4100 1 Mon Dec 8 08:00:00 2026 RetroArch /Applications/RetroArch --config /tmp/owner.cfg",
            executable,
        )
        self.assertFalse(legacy_comm_and_args["complete"])

    def test_inventory_host_accepts_injected_process_source_without_ps_rows(self) -> None:
        executable = "/Applications/RetroArch.app/Contents/MacOS/RetroArch"
        row = {
            "pid": 4100,
            "parent_pid": 1,
            "start": "Mon Dec 8 08:00:00 2026",
            "executable": executable,
            "argv": ["RetroArch", "--config", "/tmp/owner config.cfg"],
            "cdhash": "a" * 40,
        }
        calls: list[tuple[tuple[int, ...], str | None]] = []

        def synthetic_source(process_ids, expected_executable):
            calls.append((tuple(process_ids), expected_executable))
            return [row]

        fake_clock = lambda: 100.0
        with patch.object(owner_module, "_run_bounded", return_value=(0, b"[]", b"")) as run:
            inventory = owner_module.inventory_host(
                executable,
                "/synthetic/window-helper",
                process_ids=(4100,),
                process_source=synthetic_source,
                deadline_at=107.0,
                clock=fake_clock,
            )
        self.assertEqual(calls, [((4100,), executable)])
        self.assertEqual(run.call_count, 1)
        run.assert_called_once_with(
            ["/synthetic/window-helper"],
            timeout=3.0,
            deadline_at=107.0,
            clock=fake_clock,
            limit=owner_module.MAX_WINDOW_BYTES,
        )
        self.assertTrue(inventory["complete"])
        self.assertEqual(inventory["processes"][0]["config"], os.path.realpath("/tmp/owner config.cfg"))

    def test_process_source_binds_pid_to_injected_signer_and_refuses_missing_cdhash(self) -> None:
        executable = "/Applications/RetroArch.app/Contents/MacOS/RetroArch"
        signer_pids: list[int] = []
        identity = {"pid": 4100, "parent_pid": 1, "start": "kernel-start-1"}

        def signer(pid: int) -> str | None:
            signer_pids.append(pid)
            return "a" * 40

        with (
            patch.object(owner_module.sys, "platform", "darwin"),
            patch.object(owner_module, "_darwin_proc_pidpath", return_value=executable),
            patch.object(
                owner_module,
                "_darwin_proc_pidargv",
                return_value=(executable, ["RetroArch", "--config", "/tmp/owner.cfg"]),
            ),
        ):
            records = owner_module._darwin_process_source(
                (4100,), executable, process_signer=signer,
                process_identity=lambda _pid: dict(identity),
            )
            missing = owner_module._darwin_process_source(
                (4100,), executable, process_signer=lambda _pid: None,
                process_identity=lambda _pid: dict(identity),
            )
        self.assertEqual(signer_pids, [4100])
        self.assertEqual(records[0]["cdhash"], "a" * 40)
        self.assertIsNone(missing)
        self.assertTrue(owner_module._process_cdhash_matches(records[0], "a" * 40))
        self.assertFalse(owner_module._process_cdhash_matches(records[0], "b" * 40))
        self.assertFalse(owner_module._process_cdhash_matches({"pid": 4100}, "a" * 40))

    def test_process_source_refuses_pid_reuse_during_fact_collection(self) -> None:
        executable = "/Applications/RetroArch.app/Contents/MacOS/RetroArch"
        identities = iter((
            {"pid": 4100, "parent_pid": 1, "start": "kernel-start-old"},
            {"pid": 4100, "parent_pid": 1, "start": "kernel-start-new"},
        ))
        with (
            patch.object(owner_module.sys, "platform", "darwin"),
            patch.object(owner_module, "_darwin_proc_pidpath", return_value=executable),
            patch.object(
                owner_module,
                "_darwin_proc_pidargv",
                return_value=(executable, ["RetroArch", "--config", "/tmp/owner.cfg"]),
            ),
        ):
            records = owner_module._darwin_process_source(
                (4100,), executable,
                process_signer=lambda _pid: "a" * 40,
                process_identity=lambda _pid: next(identities),
            )
        self.assertIsNone(records)

    def test_process_source_stops_collecting_at_the_shared_deadline(self) -> None:
        executable = "/Applications/RetroArch.app/Contents/MacOS/RetroArch"
        fake_now = [100.0]
        identity = {"pid": 4100, "parent_pid": 1, "start": "kernel-start-1"}

        def signer(_pid):
            fake_now[0] = 110.0
            return "a" * 40

        with (
            patch.object(owner_module.sys, "platform", "darwin"),
            patch.object(owner_module, "_darwin_proc_pidpath", return_value=executable),
            patch.object(owner_module, "_darwin_proc_pidargv") as argv,
        ):
            records = owner_module._darwin_process_source(
                (4100,),
                executable,
                process_signer=signer,
                process_identity=lambda _pid: dict(identity),
                deadline_at=110.0,
                clock=lambda: fake_now[0],
            )
        self.assertIsNone(records)
        argv.assert_not_called()

    def test_child_identity_uses_injected_direct_pid_and_immutable_argv(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-child-process-source-") as directory:
            config = Path(directory) / "task config.cfg"
            config.write_text("synthetic task config\n", encoding="utf-8")
            child = subprocess.Popen(
                [sys.executable, "-c", "import time; time.sleep(10)", "--config", str(config.resolve())],
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                close_fds=True,
            )
            try:
                executable = str(Path(sys.executable).resolve())

                def synthetic_source(process_ids, expected_executable):
                    self.assertEqual(tuple(process_ids), (child.pid,))
                    self.assertEqual(expected_executable, executable)
                    return [{
                        "pid": child.pid,
                        "parent_pid": os.getpid(),
                        "start": "synthetic-child-start",
                        "executable": executable,
                        "argv": list(child.args),
                        "cdhash": "a" * 40,
                    }]

                with patch.object(owner_module.sys, "platform", "darwin"):
                    self.assertTrue(owner_module.child_identity(
                        child, executable, process_source=synthetic_source, expected_cdhash="a" * 40
                    ))
                    self.assertFalse(owner_module.child_identity(
                        child,
                        executable,
                        parent_pid=child.pid + 1,
                        process_source=synthetic_source,
                        expected_cdhash="a" * 40,
                    ))
            finally:
                if child.poll() is None:
                    child.terminate()
                child.wait(timeout=2)

    def test_task_config_and_argv_route_only_to_task_owned_paths(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-owner-config-") as directory:
            root = Path(directory) / "task"
            root.mkdir(mode=0o700)
            config = build_task_config(root)
            config_text = config.read_text(encoding="utf-8")
            self.assertIn('video_fullscreen = "false"', config_text)
            self.assertIn('config_save_on_exit = "false"', config_text)
            self.assertIn('input_driver = "null"', config_text)
            self.assertIn('auto_load_state = "false"', config_text)
            self.assertIn('replay_auto_index = "false"', config_text)
            for path in (root / "output").rglob("*"):
                if path.is_dir():
                    self.assertTrue(path.resolve().is_relative_to(root.resolve()))
            executable = root / "RetroArch"
            module = root / "candidate.dylib"
            content = root / "content.sfc"
            for path in (executable, module, content):
                path.write_bytes(b"synthetic")
            argv = build_child_argv(executable, config, module, content, root)
            self.assertEqual(argv[0], str(executable.resolve()))
            self.assertEqual(argv[1:3], ["--config", str(config.resolve())])
            self.assertEqual(argv[argv.index("-L") + 1], str(module.resolve()))
            self.assertEqual(argv[-1], str(content.resolve()))
            self.assertNotIn("--play-replay", argv)
            self.assertNotIn("--fullscreen", argv)
            self.assertNotIn("--log-file", argv)

    def test_child_invocation_and_installed_bytes_match_the_destination(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-installed-module-argv-") as directory:
            root = Path(directory)
            destination = root / "superfriendo_libretro.dylib"
            destination.write_bytes(b"synthetic phase19 module identity")
            executable = str(Path(sys.executable).resolve())
            argv = [
                executable,
                "-B",
                "-c",
                "pass",
                "-L",
                str(destination.resolve()),
                "synthetic-content.sfc",
            ]
            child = subprocess.Popen(
                argv,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                close_fds=True,
            )
            try:
                self.assertTrue(
                    owner_module.child_loaded_installed_module(
                        child,
                        executable=executable,
                        destination=destination,
                        candidate_identity=identity(destination),
                    )
                )
                changed = dict(identity(destination), sha256="0" * 64)
                self.assertFalse(
                    owner_module.child_loaded_installed_module(
                        child,
                        executable=executable,
                        destination=destination,
                        candidate_identity=changed,
                    )
                )
            finally:
                if child.poll() is None:
                    child.terminate()
                child.wait(timeout=2)

    def test_adapter_markers_keep_machine_input_video_audio_and_perception_separate(self) -> None:
        markers = "\n".join(
            [
                "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1",
                "superfriendo:input at=0 mask=0x0000",
                "superfriendo:progress run=1 ticks=100 delta=100 reported=100 frames=1 frame-delta=1 requested=100 events=0",
                "superfriendo:input at=100 mask=0x0001",
                "superfriendo:video run=1 mode=real width=256 height=224 stride=512 format=1 field=0 region=0 time=100 bytes=114688",
                "superfriendo:audio run=1 format=1 channels=2 rate=32000 samples=4 bytes=16 offered=4 accepted=4 pending=0 nonzero=1",
            ]
        )
        signals = parse_adapter_observations(markers)
        self.assertEqual(signals["callback_readiness"], "observed")
        self.assertEqual(signals["guest_progress"], "observed")
        self.assertEqual(signals["title_progress"], "not-established")
        self.assertEqual(signals["input"], "observed")
        self.assertEqual(signals["guest_response"], "not-established")
        self.assertEqual(signals["video"], "observed")
        self.assertEqual(signals["audio_samples"], "observed")
        self.assertEqual(signals["visible_screen"], "not-observed")
        self.assertEqual(signals["audible_output"], "not-observed")
        unrelated = parse_adapter_observations("other:progress run=1 ticks=100 frames=1\nother:video run=1 mode=real")
        self.assertEqual(unrelated["guest_progress"], "not-observed")
        self.assertEqual(unrelated["video"], "not-observed")

    def test_visible_screen_requires_confirmation_for_the_child_owned_window(self) -> None:
        class FinishedChild:
            pid = 4101

            def poll(self):
                return 0

        with tempfile.TemporaryDirectory(prefix="phase21-visible-confirmation-") as directory:
            stdout = Path(directory) / "stdout.log"
            stderr = Path(directory) / "stderr.log"
            stdout.write_text("superfriendo:video run=1 mode=real width=256 height=224 stride=512 format=1 field=0 region=0 time=100 bytes=114688\n", encoding="utf-8")
            stderr.write_text("", encoding="utf-8")
            stdout.chmod(0o600)
            stderr.chmod(0o600)
            child = FinishedChild()
            child._phase21_log_paths = (stdout, stderr)
            expected = {
                "owner_pid": 4100,
                "owner_start": "owner-start",
                "owner_config": "/synthetic/owner.cfg",
                "owner_window": "owner-window",
                "task_executable": os.path.realpath("/synthetic/RetroArch"),
                "task_config": "/synthetic/task.cfg",
            }
            inventory = {
                "complete": True,
                "processes": [
                    {
                        "pid": 4100,
                        "start": "owner-start",
                        "executable": os.path.realpath("/synthetic/RetroArch"),
                        "parent_pid": 1,
                        "config": "/synthetic/owner.cfg",
                    },
                    {
                        "pid": 4101,
                        "start": "task-start",
                        "parent_pid": os.getpid(),
                        "executable": os.path.realpath("/synthetic/RetroArch"),
                        "config": "/synthetic/task.cfg",
                    },
                ],
                "windows": [
                    {"id": "owner-window", "pid": 4100},
                    {"id": "task-window", "pid": 4101},
                ],
            }
            fake_clock = lambda: 100.0
            absolute_deadline = 130.0
            with patch.object(owner_module, "child_identity", return_value=True), patch.object(
                owner_module, "observe_child", wraps=owner_module.observe_child
            ) as drain, patch.object(owner_module, "inventory_host", return_value=inventory) as inventory_source, patch.object(
                owner_module, "confirm_visible_screen", return_value=True
            ) as confirm:
                signals = owner_module.observe_attributed_child(
                    child,
                    executable="/synthetic/RetroArch",
                    helper="/synthetic/window-helper",
                    route_expected=expected,
                    deadline_at=absolute_deadline,
                    clock=fake_clock,
                    screen_frame=game_authored_screen_frame(),
                )
            self.assertEqual(signals["visible_screen"], "observed")
            confirm.assert_called_once_with("task-window", deadline_at=absolute_deadline, clock=fake_clock)
            drain.assert_called_once_with(child, deadline_at=115.0, clock=fake_clock)
            inventory_source.assert_called_once_with(
                "/synthetic/RetroArch",
                "/synthetic/window-helper",
                process_ids=(child.pid, expected["owner_pid"]),
                deadline_at=absolute_deadline,
                clock=fake_clock,
            )

            wrong_window_inventory = dict(inventory, windows=[{"id": "owner-window", "pid": 4100}])
            with patch.object(owner_module, "child_identity", return_value=True), patch.object(
                owner_module, "inventory_host", return_value=wrong_window_inventory
            ), patch.object(owner_module, "confirm_visible_screen", return_value=True) as confirm:
                signals = owner_module.observe_attributed_child(
                    child,
                    executable="/synthetic/RetroArch",
                    helper="/synthetic/window-helper",
                    route_expected=expected,
                    deadline_at=absolute_deadline,
                    clock=fake_clock,
                )
            self.assertEqual(signals["visible_screen"], "not-observed")
            confirm.assert_not_called()

    def test_visible_screen_confirmation_uses_only_remaining_absolute_time(self) -> None:
        class SyntheticInput:
            def isatty(self):
                return True

            def fileno(self):
                return 17

        clock_value = [105.0]
        fake_clock = lambda: clock_value[0]
        with (
            patch.object(owner_module.sys, "stdin", SyntheticInput()),
            patch.object(owner_module.select, "select", return_value=([17], [], [])) as wait,
            patch.object(owner_module.os, "read", return_value=b"y"),
        ):
            self.assertTrue(owner_module.confirm_visible_screen("synthetic-window", deadline_at=110.0, clock=fake_clock))
        self.assertEqual(wait.call_args.args[3], 5.0)

        def expire_during_wait(_read, _write, _exceptional, _timeout):
            clock_value[0] = 110.0
            return [17], [], []

        clock_value[0] = 105.0
        with (
            patch.object(owner_module.sys, "stdin", SyntheticInput()),
            patch.object(owner_module.select, "select", side_effect=expire_during_wait),
            patch.object(owner_module.os, "read") as read,
        ):
            self.assertFalse(owner_module.confirm_visible_screen("synthetic-window", deadline_at=110.0, clock=fake_clock))
        read.assert_not_called()

    def test_keyboard_interrupt_in_screen_prompt_propagates_to_transaction_recovery(self) -> None:
        class SyntheticInput:
            def isatty(self):
                return True

            def fileno(self):
                return 17

        with (
            patch.object(owner_module.sys, "stdin", SyntheticInput()),
            patch.object(owner_module.select, "select", side_effect=KeyboardInterrupt),
        ):
            with self.assertRaises(KeyboardInterrupt):
                owner_module.confirm_visible_screen(
                    "synthetic-window", deadline_at=130.0, clock=lambda: 100.0
                )

    def test_continuously_open_child_pipes_leave_time_for_attribution_and_confirmation(self) -> None:
        class AdvancingClockSelector:
            def __init__(self):
                self.registered = {}

            def register(self, fd, _events, data=None):
                self.registered[fd] = data

            def get_map(self):
                return self.registered

            def select(self, timeout):
                fake_now[0] += timeout
                return ()

            def close(self):
                return None

        with tempfile.TemporaryDirectory(prefix="phase21-open-pipes-reserve-") as directory:
            root = Path(directory)
            log_paths = (root / "stdout.log", root / "stderr.log")
            log_fds = tuple(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600) for path in log_paths)
            pipe_pairs = (os.pipe(), os.pipe())
            read_streams = tuple(os.fdopen(read_fd, "rb", buffering=0) for read_fd, _write_fd in pipe_pairs)
            write_fds = tuple(write_fd for _read_fd, write_fd in pipe_pairs)
            fake_now = [100.0]
            fake_clock = lambda: fake_now[0]
            child = SimpleNamespace(
                pid=4101,
                stdout=read_streams[0],
                stderr=read_streams[1],
                poll=lambda: None,
                _phase21_log_fds=log_fds,
                _phase21_log_paths=log_paths,
            )
            events: list[tuple[str, float]] = []

            def inventory(*_args, **kwargs):
                events.append(("inventory", fake_now[0]))
                self.assertEqual(kwargs["deadline_at"], 130.0)
                return {"complete": True, "processes": [], "windows": []}

            def confirm(window_id, *, deadline_at, clock):
                events.append(("confirm", clock()))
                self.assertEqual(window_id, "task-window")
                self.assertEqual(deadline_at, 130.0)
                self.assertLess(clock(), deadline_at)
                return True

            try:
                with patch.object(owner_module.selectors, "DefaultSelector", AdvancingClockSelector), patch.object(
                    owner_module, "observe_child", wraps=owner_module.observe_child
                ) as drain, patch.object(owner_module, "inventory_host", side_effect=inventory), patch.object(
                    owner_module, "_derive_spawned_route", return_value=({}, "task-window")
                ), patch.object(owner_module, "confirm_visible_screen", side_effect=confirm):
                    signals = owner_module.observe_attributed_child(
                        child,
                        executable="/synthetic/RetroArch",
                        helper="/synthetic/window-helper",
                        route_expected={"owner_pid": 4100},
                        deadline_at=130.0,
                        clock=fake_clock,
                        screen_frame=game_authored_screen_frame(),
                    )
                self.assertEqual(signals["visible_screen"], "observed")
                self.assertEqual(events[0][0], "inventory")
                self.assertEqual(events[1][0], "confirm")
                self.assertGreaterEqual(events[0][1], 114.9)
                self.assertLess(events[1][1], 130.0)
                drain.assert_called_once_with(child, deadline_at=115.0, clock=fake_clock)
            finally:
                for stream in read_streams:
                    stream.close()
                for fd in (*write_fds, *log_fds):
                    os.close(fd)

    def test_synthetic_child_pipes_are_drained_with_a_cap_on_both_logs(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-bounded-child-logs-") as directory:
            root = Path(directory) / "task"
            root.mkdir(mode=0o700)
            program = "import os; os.write(1, b'x' * 32768); os.write(2, b'y' * 32768)"
            with patch.object(owner_module, "MAX_LOG_BYTES", 2048):
                child = owner_module.spawn_direct_child([sys.executable, "-c", program], root)
                try:
                    signals = owner_module.observe_child(child, deadline=3)
                    stdout, stderr = child._phase21_log_paths
                    self.assertEqual((stdout.stat().st_size, stderr.stat().st_size), (2048, 2048))
                    self.assertEqual(signals["callback_readiness"], "not-observed")
                finally:
                    if child.poll() is None:
                        child.kill()
                        child.wait(timeout=2)
                    owner_module.stop_owned_child(child, executable=sys.executable)

    def test_child_log_creation_and_fallback_reads_refuse_symlinks(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-no-follow-logs-") as directory:
            base = Path(directory)
            root = base / "task"
            (root / "output/log").mkdir(mode=0o700, parents=True)
            outside = base / "outside.log"
            outside.write_text("superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n", encoding="utf-8")
            outside.chmod(0o600)
            (root / "output/log/stdout.log").symlink_to(outside)
            with self.assertRaises(OSError):
                owner_module.spawn_direct_child([sys.executable, "-c", "raise SystemExit(99)"], root)
            self.assertEqual(outside.read_text(encoding="utf-8").startswith("superfriendo:readiness"), True)

            stdout = base / "synthetic-stdout.log"
            stderr = base / "synthetic-stderr.log"
            stdout.write_text("", encoding="utf-8")
            stdout.chmod(0o600)
            stderr.symlink_to(outside)

            class FinishedChild:
                def poll(self):
                    return 0

            child = FinishedChild()
            child._phase21_log_paths = (stdout, stderr)
            signals = owner_module.observe_child(child, deadline=0.01)
            self.assertEqual(signals["callback_readiness"], "not-observed")
            self.assertEqual(signals["audio_samples"], "not-observed")
            self.assertTrue(stderr.is_symlink())

    def test_observation_document_serializes_only_the_validated_allowlist(self) -> None:
        record = {
            "schema": "phase21-owner-observation-v1",
            "stage": "assess",
            "status": "blocked",
            "decision_reason": "runtime.request-missing",
            "attempt_state": "not-started",
            "attempt_count": 0,
            "controls": {
                "transaction": "passed",
                "sram_preflight": "passed",
                "sram_case": "passed",
                "candidate_prepare": "passed",
                "libretro_contract": "passed",
            },
            "timings_ms": {
                "transaction": 1,
                "sram_preflight": 1,
                "sram_case": 1,
                "candidate_prepare": 1,
                "libretro_contract": 1,
            },
            "admission": {"status": "not-assessed", "reason": "runtime.request-missing"},
            "scene": {"status": "not-assessed", "reason": "runtime.request-missing"},
            "areas": {area: "not-assessed" for area in AREAS},
            "effects": {"install": 0, "launch": 0, "shutdown": 0, "restore": 0},
            "rollback_verified": False,
            "cleanup": {"scratch_removed": True, "staging_removed": True, "child_reaped": True},
            "signals": {signal: "not-observed" for signal in transaction_module.SIGNALS},
        }
        document = render_observation_document(record)
        self.assertIn('"decision_reason": "runtime.request-missing"', document)
        self.assertNotIn("owner_path", document)
        self.assertNotIn("module_sha256", document)
        with self.assertRaises(ValueError):
            render_observation_document(dict(record, private_path="/private/owner/content"))

    def test_shared_transaction_bridge_exercises_the_retained_custody_path(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-owner-bridge-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, _candidate = make_transaction(root)
            original = destination.read_bytes()
            result = run_shared_transaction(root, inputs, boundaries)
            self.assertEqual(result["status"], "eligible")
            self.assertEqual((result["install_calls"], result["spawn_calls"], result["shutdown_calls"]), (1, 1, 1))
            self.assertEqual(effects["install"], 1)
            self.assertEqual(effects["spawn"], 1)
            self.assertEqual(destination.read_bytes(), _candidate.read_bytes())
            self.assertNotEqual(destination.read_bytes(), original)

    def test_neutral_input_parser_keeps_input_and_guest_response_not_established(self) -> None:
        neutral = "\n".join(
            [
                "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1",
                "superfriendo:progress run=1 ticks=100 delta=100 reported=100 frames=1 frame-delta=1 requested=100 events=0",
                "superfriendo:input at=0 mask=0x0000",
                "superfriendo:video run=1 mode=real width=256 height=224 stride=512 format=1 field=0 region=0 time=100 bytes=114688",
                "superfriendo:audio run=1 format=1 channels=2 rate=32000 samples=4 bytes=16 offered=4 accepted=4",
            ]
        )
        signals = parse_adapter_observations(neutral)
        self.assertEqual(signals["input"], "not-established")
        self.assertEqual(signals["guest_response"], "not-established")
        repeated = neutral + "\nsuperfriendo:input at=100 mask=0x0000"
        self.assertEqual(parse_adapter_observations(repeated)["input"], "not-established")

    def test_parser_mutation_control_fails_its_intended_assertion(self) -> None:
        neutral = "superfriendo:input at=0 mask=0x0000\n"
        wrong_readiness = "superfriendo:readiness first-run video=1 input-poll=0 input-state=0 audio-batch=0\n"

        def mutated_input_parser(text):
            signals = parse_adapter_observations(text)
            if any(line.startswith("superfriendo:input ") for line in text.splitlines()):
                signals["input"] = "observed"
            return signals

        def mutated_readiness_parser(text):
            signals = parse_adapter_observations(text)
            signals["callback_readiness"] = "observed"
            return signals

        def assert_neutral_is_not_established(parser):
            signals = parser(neutral)
            self.assertEqual(signals["input"], "not-established")
            self.assertEqual(signals["guest_response"], "not-established")

        def assert_wrong_readiness_is_not_established(parser):
            self.assertEqual(parser(wrong_readiness)["callback_readiness"], "not-established")

        # The real parser satisfies both controls; each task-owned mutation makes
        # the same control fail, so the control is non-vacuous.
        assert_neutral_is_not_established(parse_adapter_observations)
        assert_wrong_readiness_is_not_established(parse_adapter_observations)
        with self.assertRaises(AssertionError):
            assert_neutral_is_not_established(mutated_input_parser)
        with self.assertRaises(AssertionError):
            assert_wrong_readiness_is_not_established(mutated_readiness_parser)


class AttemptGateTests(unittest.TestCase):
    """One guarded launch, the tightened success gate and explicit proxy negatives."""

    CONTROL_NAMES = (
        "transaction",
        "sram_preflight",
        "sram_case",
        "candidate_prepare",
        "libretro_contract",
    )

    def _signals(self) -> dict[str, str]:
        return {signal: "not-observed" for signal in transaction_module.SIGNALS}

    def _success_signals(self) -> dict[str, str]:
        signals = self._signals()
        signals["visible_screen"] = "observed"
        signals["video"] = "observed"
        signals["guest_progress"] = "observed"
        return signals

    def _record(self, signals, *, perceptual=None, **overrides):
        controls = {name: "passed" for name in self.CONTROL_NAMES}
        values = dict(
            stage="run",
            status="eligible",
            reason="none",
            controls=controls,
            admission_status="admitted",
            admission_reason="none",
            scene_status="eligible",
            scene_reason="none",
            areas={area: "supported" for area in AREAS},
            effects={"install": 1, "launch": 1, "shutdown": 1, "restore": 0},
            attempt_state="consumed",
            attempt_count=1,
            signals=signals,
            perceptual=perceptual
            or {"owner_confirmed": True, "screen_kind": "game-authored"},
        )
        values.update(overrides)
        return owner_module.build_observation_record(**values)

    def test_complete_eligible_record_is_the_non_vacuous_positive_control(self) -> None:
        record = self._record(self._success_signals())
        self.assertTrue(transaction_module.validate_observation_record_v2(record))
        self.assertEqual(
            record["perceptual"], {"owner_confirmed": True, "screen_kind": "game-authored"}
        )

    def test_eligible_fixture_launches_once_with_no_gameplay_input(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-attempt-once-") as directory:
            root = Path(directory) / "task"
            inputs, boundaries, effects, destination, candidate = make_transaction(root)
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual(result["status"], "eligible")
            self.assertEqual(
                (result["install_calls"], result["spawn_calls"], result["shutdown_calls"]),
                (1, 1, 1),
            )
            self.assertEqual(effects, {"install": 1, "spawn": 1, "shutdown": 1, "restore": 0})
            self.assertTrue(validate_record(result))
            self.assertEqual(destination.read_bytes(), candidate.read_bytes())
            # A second attempt after the consumed attempt is refused, not retried.
            before = dict(effects)
            second = run_transaction(root, inputs, boundaries)
            self.assertEqual((second["status"], second["reason"]), ("blocked", "runtime.attempt-consumed"))
            self.assertEqual(effects, before)

    def test_child_argv_refuses_injected_replay_or_input_and_uses_devnull_stdin(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-attempt-input-") as directory:
            root = Path(directory)
            root.mkdir(mode=0o700, exist_ok=True)
            executable = root / "RetroArch"
            config = root / "retroarch.cfg"
            module = root / "superfriendo_libretro.dylib"
            content = root / "content.sfc"
            for path in (executable, config, module, content):
                path.write_bytes(b"synthetic")
            argv = build_child_argv(executable, config, module, content, root)
            for forbidden in ("--replay", "--appendconfig", "--input", "--bsv", "--record"):
                self.assertFalse(any(arg.startswith(forbidden) for arg in argv))
            # A direct child never receives gameplay input on stdin.
            direct = owner_module.spawn_direct_child([sys.executable, "-B", "-c", "pass"], root)
            try:
                self.assertIsNone(direct.stdin)
            finally:
                direct.wait(timeout=5)
            # An injected replay/appendconfig option is refused by the argv check.
            injected = subprocess.Popen(
                [
                    str(Path(sys.executable).resolve()),
                    "--appendconfig=/tmp/synthetic.cfg",
                    "-L",
                    str(module.resolve()),
                    str(content.resolve()),
                ],
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                close_fds=True,
            )
            try:
                self.assertFalse(
                    owner_module.child_loaded_installed_module(
                        injected,
                        executable=str(Path(sys.executable).resolve()),
                        destination=module,
                        candidate_identity=identity(module),
                    )
                )
            finally:
                injected.terminate()
                injected.wait(timeout=5)

    def test_missing_model_frame_provider_cannot_succeed_or_prompt(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-attempt-no-frame-") as directory:
            root = Path(directory)
            stdout = root / "stdout.log"
            stderr = root / "stderr.log"
            stdout.write_text(
                "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n"
                "superfriendo:progress run=1 ticks=100 delta=100 reported=100 frames=1 frame-delta=1 requested=100 events=0\n"
                "superfriendo:video run=1 mode=real width=256 height=224 bytes=114688\n",
                encoding="utf-8",
            )
            stderr.write_text("", encoding="utf-8")
            for path in (stdout, stderr):
                path.chmod(0o600)

            class FinishedChild:
                pid = 4101

                def poll(self):
                    return 0

            child = FinishedChild()
            child._phase21_log_paths = (stdout, stderr)
            with patch.object(owner_module, "inventory_host", side_effect=AssertionError("observed")), patch.object(
                owner_module, "confirm_visible_screen", side_effect=AssertionError("prompted")
            ):
                signals = owner_module.observe_attributed_child(
                    child,
                    executable="/synthetic/RetroArch",
                    helper="/synthetic/window-helper",
                    route_expected={"owner_pid": 4100},
                    deadline_at=130.0,
                    clock=lambda: 100.0,
                )
            self.assertEqual(signals["visible_screen"], "not-observed")

    def test_deadline_stop_restores_the_exact_backup_and_reaps_the_child(self) -> None:
        with tempfile.TemporaryDirectory(prefix="phase21-attempt-deadline-") as directory:
            root = Path(directory) / "task"
            no_screen = self._signals()
            no_screen["video"] = "observed"
            no_screen["guest_progress"] = "observed"
            inputs, boundaries, effects, destination, _candidate = make_transaction(
                root, boundary_overrides={"observe": lambda _child: no_screen}
            )
            original = destination.read_bytes()
            result = run_transaction(root, inputs, boundaries)
            self.assertEqual((result["status"], result["reason"]), ("recovered", "runtime.deadline"))
            self.assertTrue(result["rollback_verified"])
            self.assertEqual(destination.read_bytes(), original)
            self.assertEqual(effects["shutdown"], 1)

    def test_success_requires_video_and_machine_progress(self) -> None:
        # A visible screen with confirmation but without video progress is invalid.
        signals = self._signals()
        signals["visible_screen"] = "observed"
        record = self._record(signals)
        self.assertFalse(transaction_module.validate_observation_record_v2(record))
        # Likewise a visible screen without machine progress is invalid.
        signals = self._signals()
        signals["visible_screen"] = "observed"
        signals["video"] = "observed"
        self.assertFalse(
            transaction_module.validate_observation_record_v2(self._record(signals))
        )
        # And an eligible run without an owner-confirmed game-authored frame fails.
        self.assertFalse(
            transaction_module.validate_observation_record_v2(
                self._record(
                    self._success_signals(),
                    perceptual={"owner_confirmed": False, "screen_kind": "game-authored"},
                )
            )
        )
        self.assertFalse(
            transaction_module.validate_observation_record_v2(
                self._record(
                    self._success_signals(),
                    perceptual={"owner_confirmed": True, "screen_kind": "blank"},
                )
            )
        )

    def test_each_proxy_alone_is_not_success(self) -> None:
        proxies = {
            "callback_readiness": "observed",
            "guest_progress": "observed",
            "title_progress": "observed",
            "input": "observed",
            "guest_response": "observed",
            "video": "observed",
            "visible_screen": "observed",
            "audio_samples": "observed",
            "audible_output": "observed",
        }
        for signal, value in proxies.items():
            with self.subTest(proxy=signal):
                signals = self._signals()
                signals[signal] = value
                record = self._record(
                    signals, perceptual={"owner_confirmed": False, "screen_kind": "not-established"}
                )
                self.assertFalse(transaction_module.validate_observation_record_v2(record))

    def test_exit_marker_hash_and_screenshot_alone_are_not_signals(self) -> None:
        # A clean exit or load marker parses to no observed success signal.
        signals = parse_adapter_observations("loaded ok\n")
        self.assertEqual(signals["visible_screen"], "not-observed")
        self.assertEqual(signals["video"], "not-observed")
        self.assertEqual(signals["guest_progress"], "not-observed")
        # A frame hash or screenshot is not a tracked field and cannot be success.
        base = self._record(self._success_signals())
        for extra in (
            {"frame_sha256": "a" * 64},
            {"screenshot": "/tmp/frame.png"},
            {"frame_bytes": "00" * 16},
            {"raw_log": "private output"},
        ):
            with self.subTest(extra=extra):
                self.assertFalse(transaction_module.validate_observation_record_v2(dict(base, **extra)))

    def test_video_requires_real_mode_256x224_and_positive_bytes(self) -> None:
        readiness = "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n"
        accepted = readiness + "superfriendo:video run=1 mode=real width=256 height=224 bytes=114688\n"
        self.assertEqual(parse_adapter_observations(accepted)["video"], "observed")
        rejected = {
            "512x448": readiness + "superfriendo:video run=1 mode=real width=512 height=448 bytes=114688\n",
            "zero-width": readiness + "superfriendo:video run=1 mode=real width=0 height=224 bytes=114688\n",
            "non-real": readiness + "superfriendo:video run=1 mode=dupe width=256 height=224 bytes=114688\n",
            "missing-bytes": readiness + "superfriendo:video run=1 mode=real width=256 height=224\n",
            "zero-bytes": readiness + "superfriendo:video run=1 mode=real width=256 height=224 bytes=0\n",
        }
        for label, text in rejected.items():
            with self.subTest(case=label):
                self.assertEqual(parse_adapter_observations(text)["video"], "not-observed")

    def test_all_nine_signals_are_required_and_separate(self) -> None:
        base = self._record(self._success_signals())
        self.assertTrue(transaction_module.validate_observation_record_v2(base))
        for signal in transaction_module.SIGNALS:
            with self.subTest(missing=signal):
                signals = dict(base["signals"])
                del signals[signal]
                self.assertFalse(
                    transaction_module.validate_observation_record_v2(dict(base, signals=signals))
                )
        self.assertFalse(
            transaction_module.validate_observation_record_v2(
                dict(base, signals=dict(base["signals"], unknown="observed"))
            )
        )

    def test_readiness_all_ones_alone_is_not_success(self) -> None:
        readiness = "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n"
        signals = parse_adapter_observations(readiness)
        self.assertEqual(signals["callback_readiness"], "observed")
        for signal in ("video", "guest_progress", "visible_screen"):
            self.assertEqual(signals[signal], "not-observed")
        record = self._record(
            dict(signals), perceptual={"owner_confirmed": False, "screen_kind": "not-established"}
        )
        self.assertFalse(transaction_module.validate_observation_record_v2(record))

    def test_signals_are_not_inferred_from_each_other(self) -> None:
        readiness = "superfriendo:readiness first-run video=1 input-poll=1 input-state=1 audio-batch=1\n"
        progress = (
            "superfriendo:progress run=1 ticks=100 delta=100 reported=100 frames=1 frame-delta=1"
            " requested=100 events=0\n"
        )
        video = "superfriendo:video run=1 mode=real width=256 height=224 bytes=114688\n"
        full = parse_adapter_observations(readiness + progress + video)
        self.assertEqual(full["video"], "observed")
        self.assertEqual(full["guest_progress"], "observed")
        # Dropping the video line removes only video; progress stays observed.
        without_video = parse_adapter_observations(readiness + progress)
        self.assertEqual(without_video["video"], "not-observed")
        self.assertEqual(without_video["guest_progress"], "observed")
        # Dropping the progress line removes only progress; video stays observed.
        without_progress = parse_adapter_observations(readiness + video)
        self.assertEqual(without_progress["guest_progress"], "not-observed")
        self.assertEqual(without_progress["video"], "observed")
        # A visible screen and guest response are never inferred from callbacks.
        self.assertEqual(full["visible_screen"], "not-observed")
        self.assertEqual(full["guest_response"], "not-established")


if __name__ == "__main__":
    unittest.main(verbosity=2)
