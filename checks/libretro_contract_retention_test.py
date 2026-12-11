"""Focused contract for retaining the exact tested Libretro SRAM candidate."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class RetainedSramCandidateTests(unittest.TestCase):
    def test_retained_candidate_is_published_after_sram_contract(self):
        environment = os.environ.copy()
        environment["PYTHONDONTWRITEBYTECODE"] = "1"
        with tempfile.TemporaryDirectory(prefix="superfriendo-phase21-02-retain-") as temporary:
            retention_root = Path(temporary) / "retention"
            retention_root.mkdir(mode=0o700)
            os.chmod(retention_root, 0o700)

            result = subprocess.run(
                [
                    "/bin/bash",
                    str(ROOT / "checks/libretro-contract.sh"),
                    "--case",
                    "sram",
                    "--retain-tested",
                    str(retention_root.resolve()),
                ],
                cwd=ROOT,
                env=environment,
                capture_output=True,
                text=True,
                check=False,
            )
            candidate = retention_root / "candidate"
            self.assertEqual(result.returncode, 0, result.stderr or result.stdout)
            self.assertTrue((candidate / "superfriendo_libretro.dylib").is_file())
            self.assertTrue((candidate / "moved-prefix/share/superfriendo/package.sha256").is_file())
            self.assertTrue((candidate / "identity.tsv").is_file())


if __name__ == "__main__":
    unittest.main(verbosity=2)
