#!/usr/bin/env python3
"""Exercise the real installer in a disposable repo with original tiny bytes.

No production pin/record is edited. The copied script and synthetic authority
are deliberately rebound to this fixture; fake curl never contacts a network.
"""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def run(script, mode, env, wanted=None):
    result = subprocess.run(["/bin/bash", str(script), mode], env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if wanted is None:
        assert result.returncode == 0, result.stdout
    else:
        assert result.returncode != 0 and "wasm." + wanted in result.stdout, result.stdout
    return result.stdout


def main():
    source, archive, approved_record = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix="superfriendo-wasi-transaction-") as directory:
        root = Path(directory)
        (root / "scripts").mkdir()
        (root / "docs/decisions").mkdir(parents=True)
        (root / "fake-bin").mkdir()
        script = root / "scripts/wasm-toolchain.sh"
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        size = str(archive.stat().st_size)
        code = (source / "scripts/wasm-toolchain.sh").read_text()
        original_digest = next(line.split("=", 1)[1] for line in code.splitlines() if line.startswith("SDK_SHA256="))
        original_size = next(line.split("=", 1)[1] for line in code.splitlines() if line.startswith("SDK_BYTES="))
        code = code.replace("SDK_SHA256=" + original_digest, "SDK_SHA256=" + digest)
        code = code.replace("SDK_BYTES=" + original_size, "SDK_BYTES=" + size)
        script.write_text(code)
        shutil.copy2(source / "scripts/wasm-archive.py", root / "scripts/wasm-archive.py")
        shutil.copy2(source / "docs/decisions/phase4-wasi-license-basis.tsv", root / "docs/decisions/phase4-wasi-license-basis.tsv")
        record = root / "docs/decisions/phase4-second-target.md"
        baseline = approved_record.read_text().replace(original_digest, digest).replace("archive_bytes=" + original_size, "archive_bytes=" + size)
        record.write_text(baseline.replace("archive_notice_review_status=reviewed", "archive_notice_review_status=pending"))
        curl = root / "fake-bin/curl"
        curl.write_text('#!/bin/sh\nprintf "download\\n" >> "$SYNTHETIC_DOWNLOAD_MARKER"\nwhile [ "$#" -gt 0 ]; do\n if [ "$1" = --output ]; then shift; cp "$SYNTHETIC_ARCHIVE" "$1"; exit $?; fi\n shift\ndone\nexit 2\n')
        curl.chmod(0o755)
        env = dict(os.environ, PATH=str(curl.parent) + os.pathsep + os.environ["PATH"],
                   SYNTHETIC_ARCHIVE=str(archive), SYNTHETIC_DOWNLOAD_MARKER=str(root / "download-marker"),
                   SUPERFRIENDO_SYNTHETIC_MARKER=str(root / "tool-marker"))
        run(script, "--install-approved", env, "archive_notice_review_required")
        stage = root / ".tools/.wasi-sdk-27.0-review-pending"
        installed = root / ".tools/wasi-sdk-27.0"
        assert stage.is_dir() and not installed.exists() and not (root / "tool-marker").exists()
        assert (root / "download-marker").read_text() == "download\n"
        # The only changed field is the engineering review receipt. Owner scope
        # stays identical; resume must reuse the already verified archive. Drop
        # the extracted tree to reproduce an interrupted extraction/resume.
        shutil.rmtree(stage / "extract")
        record.write_text(baseline)
        output = run(script, "--install-approved", env)
        assert "VERSION wasi-ld=synthetic-wasm-ld" in output, output
        assert installed.is_dir() and not stage.exists() and (root / "tool-marker").exists()
        assert (root / "download-marker").read_text() == "download\n"
        run(script, "--validate-installed", env)
        (root / "tool-marker").unlink()
        header = installed / "share/wasi-sysroot/include/wasi/version.h"
        header.rename(header.with_name("renamed-version.h"))
        run(script, "--validate-installed", env, "provenance_tree_mismatch")
        assert not (root / "tool-marker").exists()
        # Rewriting the saved tree manifest cannot make changed contents match
        # the pinned retained archive.
        subprocess.run(["python3", str(root / "scripts/wasm-archive.py"), "inventory", str(installed),
                        "wasi-sdk-27.0-arm64-macos", "2147483648", str(installed / ".superfriendo-sdk-manifest.tsv"),
                        str(root / "notices.tsv")], check=True, stdout=subprocess.DEVNULL)
        run(script, "--validate-installed", env, "provenance_archive_manifest")
        assert not (root / "tool-marker").exists()
        print("CONTROL staged-notice-stop/resume: no promotion or tools before receipt; one synthetic download")
        print("CONTROL changed-path and rewritten-manifest: pinned archive mismatch refused before tools")


if __name__ == "__main__":
    main()
