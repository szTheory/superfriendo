#!/usr/bin/env python3
"""Inspect and verify a pinned WASI SDK tree without executing SDK content.

Only Python's standard library is used. This helper is scoped to local SDK
archive inspection and provenance checks; it is not an emulator/runtime tool.
"""

import argparse
import contextlib
import hashlib
import io
import os
import re
import stat
import sys
import tarfile
import tempfile


SAFE_NAME = re.compile(r"^[A-Za-z0-9._+/-]+$")
RESERVED = {
    ".superfriendo-install-provenance",
    ".superfriendo-sdk-manifest.tsv",
    ".superfriendo-sdk-archive.tar.gz",
}


class InspectionError(Exception):
    def __init__(self, reason):
        super().__init__(reason)
        self.reason = reason


def reject(reason):
    raise InspectionError(reason)


def safe_member_name(name, root):
    if len(name) > 4096 or len(name.split("/")) > 64:
        reject("archive_path")
    if not name or "\\" in name or ":" in name or not SAFE_NAME.fullmatch(name):
        reject("archive_path")
    if name.startswith("/") or name.startswith("./"):
        reject("archive_path")
    normalized = name[:-1] if name.endswith("/") else name
    parts = normalized.split("/")
    if not normalized or any(part in ("", ".", "..") for part in parts):
        reject("archive_path")
    if parts[0] != root or (len(parts) == 1 and normalized != root):
        reject("archive_path")
    if any(part in RESERVED for part in parts):
        reject("archive_reserved_member")
    return normalized


def safe_link_target(parent, target, root):
    if len(target) > 4096 or len(target.split("/")) > 64:
        reject("archive_link_escape")
    if not target or target.startswith("/") or "\\" in target or ":" in target:
        reject("archive_link_escape")
    if not SAFE_NAME.fullmatch(target):
        reject("archive_link_escape")
    parts = parent.split("/") + target.split("/")
    if parts[0] != root:
        reject("archive_link_escape")
    # Preserve parent components until resolve_path has followed intermediate
    # aliases. Lexically folding a/link/../.. first can conceal a root escape.
    return parts


def resolve_path(parts, entries, root, seen=None):
    if seen is None:
        seen = set()
    stack = []
    for index, component in enumerate(parts):
        if component in ("", "."):
            continue
        if component == "..":
            if len(stack) <= 1:
                reject("archive_link_escape")
            stack.pop()
            continue
        stack.append(component)
        if not stack or stack[0] != root:
            reject("archive_link_escape")
        name = "/".join(stack)
        entry = entries.get(name)
        if entry is None:
            reject("archive_link_missing_target")
        if entry and entry[0] == "L":
            if name in seen:
                reject("archive_link_cycle")
            if len(seen) >= 64:
                reject("archive_link_depth")
            target_parts = safe_link_target("/".join(stack[:-1]), entry[4], root)
            return resolve_path(
                target_parts + parts[index + 1 :], entries, root, seen | {name}
            )
        if entry[0] != "D" and index < len(parts) - 1:
            reject("archive_link_target_type")
    return stack


def add_implicit_directories(entries, root):
    entries.setdefault(root, ("D", 0, "-", "-", "-"))
    for name in list(entries):
        parts = name.split("/")
        for index in range(1, len(parts)):
            parent = "/".join(parts[:index])
            if parent not in entries:
                entries[parent] = ("D", 0, "-", "-", "-")
            elif entries[parent][0] != "D":
                reject("archive_path")
    for name, entry in entries.items():
        if name == root:
            if entry[0] != "D":
                reject("archive_path")
            continue
        parent = name.rsplit("/", 1)[0]
        if entries[parent][0] != "D":
            reject("archive_link_ancestor")


def validate_links(entries, root):
    for name, entry in entries.items():
        if entry[0] != "L":
            continue
        target = safe_link_target(name.rsplit("/", 1)[0], entry[4], root)
        resolved = resolve_path(target, entries, root, {name})
        target_name = "/".join(resolved)
        if target_name not in entries:
            reject("archive_link_missing_target")


def is_notice_path(name, kind):
    if kind not in ("F", "L"):
        return False
    for part in name.split("/")[1:]:
        lowered = part.lower()
        if lowered.startswith(("license", "notice", "copying", "copyright")):
            return True
    return False


def validate_notice_inventory(entries, root, allow_empty_notices):
    license_entry = entries.get(root + "/LICENSE")
    if license_entry and license_entry[0] == "F":
        return
    has_notice_file = any(is_notice_path(name, entry[0]) for name, entry in entries.items())
    if allow_empty_notices and not has_notice_file:
        return
    reject("archive_notice")


def render_manifest(entries):
    lines = []
    notice_lines = []
    for name in sorted(entries):
        entry = entries[name]
        line = "\t".join(str(value) for value in (entry[0], name, entry[1], entry[2], entry[4]))
        lines.append(line)
        if is_notice_path(name, entry[0]):
            notice_lines.append(line)
    content = ("\n".join(lines) + "\n").encode("ascii")
    notice_content = ("\n".join(notice_lines) + "\n").encode("ascii") if notice_lines else b""
    return content, notice_content


def write_outputs(manifest_path, notice_path, entries):
    content, notice_content = render_manifest(entries)
    with open(manifest_path, "wb") as output:
        output.write(content)
    with open(notice_path, "wb") as output:
        output.write(notice_content)
    print("MANIFEST_SHA256=" + hashlib.sha256(content).hexdigest())
    print("NOTICE_INVENTORY_SHA256=" + hashlib.sha256(notice_content).hexdigest())
    print("NOTICE_INVENTORY_ENTRIES=" + str(0 if not notice_content else len(notice_content.splitlines())))
    print("NOTICE_INVENTORY_PATH=" + notice_path)


def inspect_archive(archive_path, root, ceiling, manifest_path, notice_path,
                    allow_empty_notices=False):
    archive_size = os.path.getsize(archive_path)
    if archive_size > ceiling:
        reject("archive_footprint")
    entries = {}
    expanded_size = 0
    try:
        archive = tarfile.open(archive_path, mode="r|gz")
    except (OSError, tarfile.TarError):
        reject("archive_read")
    with archive:
        for index, member in enumerate(archive):
            if index >= 50000:
                reject("archive_footprint")
            name = safe_member_name(member.name, root)
            if name in entries:
                reject("archive_duplicate_member")
            if member.isdir():
                entries[name] = ("D", 0, "-", "-", "-")
            elif member.isfile():
                expanded_size += member.size
                if member.size < 0 or expanded_size > ceiling:
                    reject("archive_footprint")
                stream = archive.extractfile(member)
                if stream is None:
                    reject("archive_read")
                digest = hashlib.sha256()
                seen = 0
                with stream:
                    while True:
                        block = stream.read(1024 * 1024)
                        if not block:
                            break
                        seen += len(block)
                        if seen > member.size:
                            reject("archive_metadata")
                        digest.update(block)
                if seen != member.size:
                    reject("archive_metadata")
                entries[name] = ("F", member.size, digest.hexdigest(), "-", "-")
            elif member.issym():
                target = member.linkname
                safe_link_target(name.rsplit("/", 1)[0], target, root)
                encoded = target.encode("ascii")
                entries[name] = ("L", len(encoded), hashlib.sha256(encoded).hexdigest(), "-", target)
            elif member.islnk():
                reject("archive_link_or_special")
            else:
                reject("archive_link_or_special")
        if not entries:
            reject("archive_empty")
        add_implicit_directories(entries, root)
        validate_links(entries, root)
        expanded_size += sum(entry[1] for entry in entries.values() if entry[0] == "L")
        if len(entries) > 50000 or archive_size + expanded_size + len(entries) * 4096 > ceiling:
            reject("archive_footprint")
        validate_notice_inventory(entries, root, allow_empty_notices)
        if any(name == root + "/.superfriendo-install-provenance" for name in entries):
            reject("archive_reserved_member")
    write_outputs(manifest_path, notice_path, entries)


def tree_entries(root_path, archive_root, exclude_metadata=True):
    if os.path.islink(root_path) or not os.path.isdir(root_path):
        reject("tree_root")
    entries = {archive_root: ("D", 0, "-", "-", "-")}
    for directory, dirnames, filenames in os.walk(root_path, topdown=True, followlinks=False):
        dirnames.sort()
        filenames.sort()
        current_rel = os.path.relpath(directory, root_path)
        current_parts = [] if current_rel == "." else current_rel.split(os.sep)
        current_archive = "/".join([archive_root] + current_parts)
        for name in list(dirnames):
            full = os.path.join(directory, name)
            relative = "/".join([current_archive, name])
            if exclude_metadata and relative == archive_root + "/.superfriendo-sdk-manifest.tsv":
                dirnames.remove(name)
                reject("provenance_type")
            metadata = os.lstat(full)
            if stat.S_ISLNK(metadata.st_mode):
                target = os.readlink(full)
                if not target.isascii():
                    reject("archive_link_escape")
                safe_member_name(relative, archive_root)
                safe_link_target(current_archive, target, archive_root)
                encoded = target.encode("ascii")
                entries[relative] = ("L", len(encoded), hashlib.sha256(encoded).hexdigest(), "-", target)
                dirnames.remove(name)
            elif stat.S_ISDIR(metadata.st_mode):
                safe_member_name(relative, archive_root)
                entries[relative] = ("D", 0, "-", "-", "-")
            else:
                reject("archive_link_or_special")
        for name in filenames:
            full = os.path.join(directory, name)
            relative = "/".join([current_archive, name])
            if exclude_metadata and relative in {archive_root + "/" + value for value in RESERVED}:
                if os.path.islink(full) or not os.path.isfile(full):
                    reject("provenance_type")
                continue
            safe_member_name(relative, archive_root)
            metadata = os.lstat(full)
            if stat.S_ISLNK(metadata.st_mode):
                target = os.readlink(full)
                if not target.isascii():
                    reject("archive_link_escape")
                safe_link_target(current_archive, target, archive_root)
                encoded = target.encode("ascii")
                entries[relative] = ("L", len(encoded), hashlib.sha256(encoded).hexdigest(), "-", target)
            elif stat.S_ISREG(metadata.st_mode):
                if metadata.st_nlink > 1:
                    reject("archive_link_or_special")
                digest = hashlib.sha256()
                with open(full, "rb") as source:
                    while True:
                        block = source.read(1024 * 1024)
                        if not block:
                            break
                        digest.update(block)
                entries[relative] = ("F", metadata.st_size, digest.hexdigest(), "-", "-")
            else:
                reject("archive_link_or_special")
    add_implicit_directories(entries, archive_root)
    validate_links(entries, archive_root)
    return entries


def inventory_tree(root_path, archive_root, ceiling, manifest_path, notice_path,
                   allow_empty_notices=False):
    entries = tree_entries(root_path, archive_root)
    total = sum(entry[1] for entry in entries.values() if entry[0] in ("F", "L"))
    if total + len(entries) * 4096 > ceiling:
        reject("archive_footprint")
    validate_notice_inventory(entries, archive_root, allow_empty_notices)
    write_outputs(manifest_path, notice_path, entries)


def verify_tree(root_path, archive_root, ceiling, manifest_path,
                allow_empty_notices=False):
    if os.path.islink(manifest_path) or not os.path.isfile(manifest_path):
        reject("provenance_manifest")
    with tempfile.TemporaryDirectory(prefix="superfriendo-wasi-verify-") as scratch:
        actual_manifest = os.path.join(scratch, "manifest.tsv")
        actual_notice = os.path.join(scratch, "notice.tsv")
        with contextlib.redirect_stdout(io.StringIO()):
            inventory_tree(root_path, archive_root, ceiling, actual_manifest, actual_notice,
                           allow_empty_notices)
        with open(manifest_path, "rb") as expected, open(actual_manifest, "rb") as actual:
            if expected.read() != actual.read():
                reject("provenance_tree_mismatch")
        with open(actual_notice, "rb") as notices:
            notice_bytes = notices.read()
    manifest_hash = hashlib.sha256(open(manifest_path, "rb").read()).hexdigest()
    print("MANIFEST_SHA256=" + manifest_hash)
    print("NOTICE_INVENTORY_SHA256=" + hashlib.sha256(notice_bytes).hexdigest())
    print("NOTICE_INVENTORY_ENTRIES=" + str(len(notice_bytes.splitlines())))


def resolve_tool(root_path, archive_root, relative_path):
    # Full archive/tree verification precedes this call. Resolve only this path
    # here so two aliases do not each hash the entire SDK again.
    safe_member_name(archive_root + "/" + relative_path, archive_root)
    if os.path.islink(root_path) or not os.path.isdir(root_path):
        reject("tree_root")
    if relative_path.startswith("/") or "\\" in relative_path:
        reject("tool_path")
    real_root = os.path.realpath(root_path)
    physical = os.path.realpath(os.path.join(root_path, *relative_path.split("/")))
    if physical != real_root and not physical.startswith(real_root + os.sep):
        reject("tool_path")
    if not os.path.isfile(physical) or not os.access(physical, os.X_OK):
        reject("tool_not_executable")
    print(physical)


def verify_bundle(root_path, archive_root, ceiling, manifest_path, archive_path,
                  allow_empty_notices=False):
    # Do not trust a locally rewritten manifest as proof of the pinned archive.
    with tempfile.TemporaryDirectory(prefix="superfriendo-wasi-archive-") as scratch:
        expected = os.path.join(scratch, "manifest.tsv")
        notices = os.path.join(scratch, "notices.tsv")
        with contextlib.redirect_stdout(io.StringIO()):
            inspect_archive(archive_path, archive_root, ceiling, expected, notices,
                            allow_empty_notices)
        with open(expected, "rb") as source, open(manifest_path, "rb") as saved:
            if source.read() != saved.read():
                reject("provenance_archive_manifest")
    verify_tree(root_path, archive_root, ceiling, manifest_path, allow_empty_notices)


def run(args):
    if args.command == "inspect":
        inspect_archive(args.archive, args.archive_root, args.ceiling, args.manifest,
                        args.notices, args.allow_empty_notices)
    elif args.command == "inventory":
        inventory_tree(args.root, args.archive_root, args.ceiling, args.manifest,
                       args.notices, args.allow_empty_notices)
    elif args.command == "verify":
        verify_tree(args.root, args.archive_root, args.ceiling, args.manifest,
                    args.allow_empty_notices)
    elif args.command == "resolve-tool":
        resolve_tool(args.root, args.archive_root, args.relative)
    elif args.command == "verify-bundle":
        verify_bundle(args.root, args.archive_root, args.ceiling, args.manifest,
                      args.archive, args.allow_empty_notices)
    else:
        reject("command")


def parser():
    result = argparse.ArgumentParser(description=__doc__)
    sub = result.add_subparsers(dest="command", required=True)
    inspect = sub.add_parser("inspect")
    inspect.add_argument("archive")
    inspect.add_argument("archive_root")
    inspect.add_argument("ceiling", type=int)
    inspect.add_argument("manifest")
    inspect.add_argument("notices")
    inspect.add_argument("--allow-empty-notices", action="store_true")
    inventory = sub.add_parser("inventory")
    inventory.add_argument("root")
    inventory.add_argument("archive_root")
    inventory.add_argument("ceiling", type=int)
    inventory.add_argument("manifest")
    inventory.add_argument("notices")
    inventory.add_argument("--allow-empty-notices", action="store_true")
    verify = sub.add_parser("verify")
    verify.add_argument("root")
    verify.add_argument("archive_root")
    verify.add_argument("ceiling", type=int)
    verify.add_argument("manifest")
    verify.add_argument("--allow-empty-notices", action="store_true")
    tool = sub.add_parser("resolve-tool")
    tool.add_argument("root")
    tool.add_argument("archive_root")
    tool.add_argument("relative")
    bundle = sub.add_parser("verify-bundle")
    bundle.add_argument("root")
    bundle.add_argument("archive_root")
    bundle.add_argument("ceiling", type=int)
    bundle.add_argument("manifest")
    bundle.add_argument("archive")
    bundle.add_argument("--allow-empty-notices", action="store_true")
    return result


def main():
    args = parser().parse_args()
    try:
        run(args)
    except InspectionError as error:
        print("FAIL-REASON: wasm." + error.reason, file=sys.stderr)
        return 1
    except (OSError, tarfile.TarError, UnicodeError, ValueError) as error:
        print("FAIL-REASON: wasm.archive_read", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
