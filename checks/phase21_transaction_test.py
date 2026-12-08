"""Synthetic-only controls for the retained Phase 21 transaction."""

from __future__ import annotations

import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from phase21_transaction import evaluate_receipts


AREAS = ("cpu-bus", "interrupts-dma", "ppu", "apu", "sram", "controller")
IMAGE_ID = "a" * 64
MODEL_ID = "b" * 64


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def make_receipts(root: Path, *, unknown_area: str | None = None) -> dict[str, object]:
    """Create a complete private receipt set from synthetic facts only."""
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    (root / "phase21-owner").write_text("synthetic-checkout\n", encoding="utf-8")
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
                f"{area}\tsupported\t{demand_id} | reset path uses {area}"
                f"\t{model_id} | current model supports {area}"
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
    rows.extend([f"decision\t{decision}"])
    if unknown_area:
        rows.append("reason\tunknown-demand")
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


if __name__ == "__main__":
    unittest.main(verbosity=2)
