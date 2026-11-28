#!/usr/bin/env python3
"""Apply the local component patches under firmware/voice/patches/.

The voice firmware pins `78/esp-wifi-connect` to 3.3.1 and carries a few
provisioning-performance patches for it (see firmware/voice/patches/README.md).
ESP-IDF's component manager downloads the pristine component into
`managed_components/`; this script applies the patches to it after dependency
resolution. `scripts/build.py` calls it automatically right after the CMake
reconfigure step, so the canonical build command keeps working on a clean
checkout. It is idempotent and safe to run repeatedly.

Standalone use: run it after `idf.py reconfigure` (or any build that resolved
dependencies) and before `idf.py build`.
"""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PROJECT_DIR = Path(__file__).resolve().parent.parent
PATCH_DIR = PROJECT_DIR / "patches"


def _patch_files() -> list[Path]:
    if not PATCH_DIR.is_dir():
        return []
    return sorted(PATCH_DIR.glob("*.patch"))


def _run_patch(
    patch: Path,
    extra_args: list[str],
    base_dir: Path = PROJECT_DIR,
) -> subprocess.CompletedProcess[bytes]:
    with patch.open("rb") as patch_file:
        return subprocess.run(
            ["patch", "-p1", *extra_args],
            cwd=base_dir,
            stdin=patch_file,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
        )


def _patch_targets(patch: Path) -> list[str]:
    """Return the project-relative target files of a patch (skip /dev/null)."""
    targets: list[str] = []
    for raw in patch.read_bytes().splitlines():
        if not raw.startswith(b"+++ "):
            continue
        name = raw[4:].split(b"\t", 1)[0].strip().decode(errors="replace")
        if name.startswith("b/"):
            name = name[2:]
        if name and name != "/dev/null":
            targets.append(name)
    return targets


def _patch_marker(patch: Path) -> bytes | None:
    """Return the longest added line that can serve as an "applied" marker.

    A line the patch adds is still present in the file once the patch has been
    applied.  This matters for patches that touch the same file as a later
    patch (01 and 03 both change wifi_configuration_ap.cc): the later patch
    alters the context of the earlier patch's hunks, so a reverse dry-run of
    the earlier patch no longer succeeds even though it is applied.
    """
    added: list[bytes] = []
    for raw in patch.read_bytes().splitlines():
        if not raw.startswith(b"+") or raw.startswith(b"+++ "):
            continue
        text = raw[1:].strip()
        if len(text) < 16 or text.startswith((b"//", b"/*", b"*")):
            continue
        added.append(text)
    return max(added, key=len) if added else None


def _already_applied_by_marker(patch: Path, base_dir: Path = PROJECT_DIR) -> bool:
    """Best-effort check that a patch is already applied by looking for its
    longest added line inside the patched files."""
    marker = _patch_marker(patch)
    if marker is None:
        return False
    for target in _patch_targets(patch):
        try:
            if marker in (base_dir / target).read_bytes():
                return True
        except OSError:
            continue
    return False


def _is_already_applied(patch: Path, base_dir: Path = PROJECT_DIR) -> bool:
    # A reverse dry-run succeeds exactly when every hunk (or the whole created
    # file) is present.  `-f` is required: without it `patch` detects an
    # "Unreversed patch" and silently auto-answers "Ignore -R? [y]" whenever
    # stdin is not a terminal (stdin is the patch file here), which would
    # report a pristine component as already patched.
    if _run_patch(patch, ["-R", "--dry-run", "-f"], base_dir).returncode == 0:
        return True
    return _already_applied_by_marker(patch, base_dir)


def _check_patch_order(patches: list[Path]) -> int:
    """Verify patches in a temporary copy of the files they touch.

    Patches are verified cumulatively, in filename order: 03 depends on 01
    having been applied to the same file, so checking each patch in isolation
    against the pristine tree would give a false error.
    """
    with tempfile.TemporaryDirectory(prefix="voice-patch-check-") as tmp:
        tmp_root = Path(tmp)
        for rel in {target for patch in patches for target in _patch_targets(patch)}:
            src = PROJECT_DIR / rel
            if not src.is_file():
                continue
            dst = tmp_root / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)

        for patch in patches:
            if _is_already_applied(patch, tmp_root):
                print(f"[patch] already applied: {patch.name}")
                continue
            check = _run_patch(patch, ["--dry-run", "-f"], tmp_root)
            if check.returncode != 0:
                print(
                    f"[patch] ERROR: {patch.name} does not apply cleanly:\n"
                    f"{check.stdout.decode(errors='replace')}",
                    file=sys.stderr,
                )
                return 1
            applied = _run_patch(patch, ["-N"], tmp_root)
            if applied.returncode != 0:
                print(
                    f"[patch] ERROR: failed to apply {patch.name}:\n"
                    f"{applied.stdout.decode(errors='replace')}",
                    file=sys.stderr,
                )
                return 1
            print(f"[patch] would apply: {patch.name}")
    return 0


def apply_patches(check_only: bool = False) -> int:
    patches = _patch_files()
    if not patches:
        print(f"[patch] no component patches in {PATCH_DIR}")
        return 0

    if check_only:
        return _check_patch_order(patches)

    applied = 0
    skipped = 0
    for patch in patches:
        if _is_already_applied(patch):
            print(f"[patch] already applied: {patch.name}")
            skipped += 1
            continue

        forward_check = _run_patch(patch, ["--dry-run", "-f"])
        if forward_check.returncode != 0:
            print(
                f"[patch] ERROR: {patch.name} does not apply cleanly:\n"
                f"{forward_check.stdout.decode(errors='replace')}",
                file=sys.stderr,
            )
            return 1

        result = _run_patch(patch, ["-N"])
        if result.returncode != 0:
            print(
                f"[patch] ERROR: failed to apply {patch.name}:\n"
                f"{result.stdout.decode(errors='replace')}",
                file=sys.stderr,
            )
            return 1
        print(f"[patch] applied: {patch.name}")
        applied += 1

    print(
        f"[patch] done: {applied} applied, {skipped} already applied "
        f"({len(patches)} total)"
    )
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check",
        action="store_true",
        help="only verify that every patch applies (or is already applied)",
    )
    args = parser.parse_args()
    return apply_patches(check_only=args.check)


if __name__ == "__main__":
    sys.exit(main())
